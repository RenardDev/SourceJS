#include "sourcejs/Profiler.h"

// C++
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <utility>

// STL
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <memory>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#if defined(SOURCEJS_HAS_TRACY)
// Third-party
#include <tracy/TracyC.h>
#endif

// Project
#include "sourcejs/Log.h"

namespace SourceJS {
	namespace {

		using Clock = std::chrono::steady_clock;
		using Duration = std::chrono::nanoseconds;

		enum class ProfilerSort {
			Total = 0,
			Self,
			Percentile,
			Maximum,
			Calls,
		};

		constexpr unsigned int kDefaultDurationSeconds = 15;
		constexpr unsigned int kMaximumDurationSeconds = 300;
		constexpr std::size_t kMaximumSamples = 32'768;
		constexpr std::size_t kMaximumNameLength = 128;
		constexpr std::size_t kMaximumSourcePathLength = 1024;
		constexpr std::size_t kMaximumExportNameLength = 64;
		constexpr std::uint64_t kInvalidCaptureGeneration = 0;

		struct ProfilerSample {
			std::string m_strPluginName;
			std::string m_strZoneName;
			std::string m_strSourcePath;
			Duration m_StartedAt;
			Duration m_Elapsed;
			Duration m_SelfElapsed;
			std::uint32_t m_unSourceLine;
			bool m_bPluginEntry;
		};

		struct ProfilerExport {
			ProfilerExport();
			~ProfilerExport();

			std::atomic<bool> m_bFinished;
			bool m_bSuccessful;
			std::atomic<bool> m_bHasResult;
			std::string m_strFormat;
			std::string m_strMessage;
			std::thread m_Worker;
		};

		struct ProfilerSummary {
			std::string m_strName;
			std::vector<Duration> m_vecDurations;
			Duration m_Total;
			Duration m_SelfTotal;
			Duration m_Percentile;
			Duration m_Maximum;
		};

		thread_local bool g_bProfilerThread = false;
		ProfilerScope* g_pCurrentScope = nullptr;
		std::filesystem::path const* g_pSourceJSDataPath = nullptr;

		// The inactive fast path reads this flag before checking thread ownership.
		constinit std::atomic<bool> g_bCaptureActive = false;
		bool g_bCPUCaptureActive = false;
		bool g_bTracyStopping = false;
		std::uint64_t g_unCaptureGeneration = 0;
		std::uint64_t g_unCompletedCaptureGeneration = 0;
		std::size_t g_unDroppedSamples = 0;
		std::size_t g_unCompletedDroppedSamples = 0;
		Clock::time_point g_CaptureStart {};
		Clock::time_point g_CaptureDeadline {};

		ProfilerExport::ProfilerExport() {
			m_bFinished = false;
			m_bSuccessful = false;
			m_bHasResult = false;
		}

		ProfilerExport::~ProfilerExport() {
			if (m_Worker.joinable()) {
				m_Worker.join();
			}
		}

		std::vector<ProfilerSample>& GetActiveSamples() {
			static std::vector<ProfilerSample> s_vecActive {};
			return s_vecActive;
		}

		std::shared_ptr<std::vector<ProfilerSample> const>& GetCompletedSamples() {
			static std::shared_ptr<std::vector<ProfilerSample> const> s_pCompleted {};
			return s_pCompleted;
		}

		std::shared_ptr<CPUProfile const>& GetCompletedCPUProfile() {
			static std::shared_ptr<CPUProfile const> s_pCompleted {};
			return s_pCompleted;
		}

		ProfilerExport& GetExport() {
			static ProfilerExport s_Export {};
			return s_Export;
		}

		std::string& GetPluginFilter() {
			static std::string s_strPluginName {};
			return s_strPluginName;
		}

		std::string_view BoundUTF8(std::string_view const strvText, std::size_t unLimit) noexcept {
			constexpr unsigned char kContinuationByteMask = 0xC0;
			constexpr unsigned char kContinuationBytePattern = 0x80;

			if (strvText.size() <= unLimit) {
				return strvText;
			}

			while ((unLimit > 0) && ((static_cast<unsigned char>(strvText[unLimit]) & kContinuationByteMask) == kContinuationBytePattern)) {
				--unLimit;
			}

			return strvText.substr(0, unLimit);
		}

		bool IsTracyEnabled() noexcept {
#if defined(SOURCEJS_HAS_TRACY)
			return TracyCIsStarted != 0;
#else
			return false;
#endif
		}

		bool IsTracyConnectedOnProfilerThread() noexcept {
#if defined(SOURCEJS_HAS_TRACY)
			return !g_bTracyStopping && TracyCIsConnected;
#else
			return false;
#endif
		}

		void StopTracyIfSafe() {
#if defined(SOURCEJS_HAS_TRACY)
			if (g_bTracyStopping && !g_pCurrentScope && IsTracyEnabled()) {
				___tracy_shutdown_profiler();
				g_bTracyStopping = false;
			}
#endif
		}

		void FinishCapture() {
			g_bCaptureActive = false;

			try {
				GetCompletedSamples() = std::make_shared<std::vector<ProfilerSample>>(std::move(GetActiveSamples()));
			} catch (...) {
				GetActiveSamples().clear();
				LogWarning("Profiler could not retain the new capture.");
				return;
			}

			g_unCompletedDroppedSamples = g_unDroppedSamples;
			g_unCompletedCaptureGeneration = g_unCaptureGeneration;
		}

		void FinishExpiredCapture() {
			if (g_bCaptureActive && (Clock::now() >= g_CaptureDeadline)) {
				FinishCapture();
			}
		}

		bool ParseDuration(std::string_view const strvDuration, unsigned int& unDurationOut) noexcept {
			if (strvDuration.empty()) {
				return false;
			}

			unsigned int unDuration = 0;
			char const* const pchBegin = strvDuration.data();
			char const* const pchEnd = pchBegin + strvDuration.size();
			std::from_chars_result const Result = std::from_chars(pchBegin, pchEnd, unDuration);
			if ((Result.ec != std::errc()) || (Result.ptr != pchEnd) || (unDuration == 0) || (unDuration > kMaximumDurationSeconds)) {
				return false;
			}

			unDurationOut = unDuration;

			return true;
		}

		bool ParseSort(std::span<std::string const> const spnArguments, const bool bAllowSelf, ProfilerSort& SortOut) noexcept {
			if (spnArguments.empty()) {
				return true;
			}

			if ((spnArguments.size() != 2) || (spnArguments[0] != "--sort")) {
				return false;
			}

			std::string_view const strvSort = spnArguments[1];
			if (strvSort == "total") {
				SortOut = ProfilerSort::Total;
			} else if (bAllowSelf && (strvSort == "self")) {
				SortOut = ProfilerSort::Self;
			} else if (strvSort == "p95") {
				SortOut = ProfilerSort::Percentile;
			} else if (strvSort == "max") {
				SortOut = ProfilerSort::Maximum;
			} else if (strvSort == "calls") {
				SortOut = ProfilerSort::Calls;
			} else {
				return false;
			}

			return true;
		}

		Duration ReadSortValue(ProfilerSummary const& Summary, const ProfilerSort Sort) noexcept {
			switch (Sort) {
				case ProfilerSort::Self:
					return Summary.m_SelfTotal;

				case ProfilerSort::Percentile:
					return Summary.m_Percentile;

				case ProfilerSort::Maximum:
					return Summary.m_Maximum;

				case ProfilerSort::Calls:
					return Duration(static_cast<Duration::rep>(Summary.m_vecDurations.size()));

				default:
					return Summary.m_Total;
			}
		}

		double ToMilliseconds(Duration const Elapsed) noexcept {
			return std::chrono::duration<double, std::milli>(Elapsed).count();
		}

		void WriteJSONString(std::ostream& Stream, std::string_view const strvValue) {
			constexpr char kHexDigits[] = "0123456789ABCDEF";
			constexpr unsigned char kMinimumUnescapedByte = 0x20;
			constexpr unsigned char kLowNibbleMask = 0x0F;
			constexpr unsigned int kNibbleWidth = 4;

			std::size_t unRunStart = 0;
			auto WriteRun = [&Stream, strvValue, &unRunStart](const std::size_t unRunEnd) {
				constexpr std::size_t kMaximumWriteSize = static_cast<std::size_t>(std::min<std::uintmax_t>(std::numeric_limits<std::streamsize>::max(), std::numeric_limits<std::size_t>::max()));

				while (unRunStart < unRunEnd) {
					const std::size_t unWriteSize = std::min(unRunEnd - unRunStart, kMaximumWriteSize);
					Stream.write(strvValue.data() + unRunStart, static_cast<std::streamsize>(unWriteSize));
					unRunStart += unWriteSize;
				}
			};

			Stream.put('"');

			for (std::size_t unIndex = 0; unIndex < strvValue.size(); ++unIndex) {
				const char chValue = strvValue[unIndex];
				const unsigned char unByte = static_cast<unsigned char>(chValue);
				if ((chValue != '"') && (chValue != '\\') && (unByte >= kMinimumUnescapedByte)) {
					continue;
				}

				WriteRun(unIndex);

				if (unByte < kMinimumUnescapedByte) {
					char const arrEscape[] = { '\\', 'u', '0', '0', kHexDigits[unByte >> kNibbleWidth], kHexDigits[unByte & kLowNibbleMask] };
					Stream.write(arrEscape, sizeof(arrEscape));
				} else {
					char const arrEscape[] = { '\\', chValue };
					Stream.write(arrEscape, sizeof(arrEscape));
				}

				unRunStart = unIndex + 1;
			}

			WriteRun(strvValue.size());
			Stream.put('"');
		}

		std::string MakePerfettoTrace(std::vector<ProfilerSample> const& vecSamples, const std::size_t unDroppedSamples) {
			std::vector<ProfilerSample const*> vecOrderedSamples {};
			vecOrderedSamples.reserve(vecSamples.size());
			for (auto const& Sample : vecSamples) {
				vecOrderedSamples.push_back(&Sample);
			}

			std::stable_sort(vecOrderedSamples.begin(), vecOrderedSamples.end(), [](ProfilerSample const* const pFirst, ProfilerSample const* const pSecond) {
				return (pFirst->m_StartedAt == pSecond->m_StartedAt) ? (pFirst->m_Elapsed > pSecond->m_Elapsed) : (pFirst->m_StartedAt < pSecond->m_StartedAt);
			});

			std::ostringstream Stream {};

			Stream.imbue(std::locale::classic());
			Stream << std::fixed << std::setprecision(3);
			Stream << "{\"traceEvents\":[{\"name\":\"thread_name\",\"ph\":\"M\",\"pid\":1,\"tid\":1,\"args\":{\"name\":\"SourceJS game thread\"}}";

			for (auto const& pSample : vecOrderedSamples) {
				Stream << ",\n{\"name\":";
				WriteJSONString(Stream, pSample->m_strZoneName);
				Stream << ",\"cat\":";
				WriteJSONString(Stream, pSample->m_strPluginName.empty() ? std::string_view("SourceJS") : std::string_view(pSample->m_strPluginName));
				Stream << ",\"ph\":\"X\",\"pid\":1,\"tid\":1";
				Stream << ",\"ts\":" << std::chrono::duration<double, std::micro>(pSample->m_StartedAt).count();
				Stream << ",\"dur\":" << std::chrono::duration<double, std::micro>(pSample->m_Elapsed).count();
				Stream << ",\"args\":{\"SelfNanoseconds\":" << pSample->m_SelfElapsed.count();

				if (!pSample->m_strSourcePath.empty()) {
					Stream << ",\"Source\":";
					WriteJSONString(Stream, pSample->m_strSourcePath);
					Stream << ",\"Line\":" << pSample->m_unSourceLine;
				}

				Stream << "}}";
			}

			Stream << "\n],\"otherData\":{\"DroppedEvents\":" << unDroppedSamples << "}}\n";

			return std::move(Stream).str();
		}

		std::string GetExportPathText(std::filesystem::path const& Path) {
			std::u8string const strPath = Path.u8string();

			return std::string(reinterpret_cast<char const*>(strPath.data()), strPath.size());
		}

		template <typename TValue>
		void WriteJSONArray(std::ostream& Stream, std::vector<TValue> const& vecValues) {
			Stream << '[';

			for (auto itValue = vecValues.begin(); itValue != vecValues.end(); ++itValue) {
				if (itValue != vecValues.begin()) {
					Stream << ',';
				}

				Stream << *itValue;
			}

			Stream << ']';
		}

		std::string MakeCPUProfile(CPUProfile const& Profile) {
			std::ostringstream Stream {};

			Stream.imbue(std::locale::classic());
			Stream << "{\"nodes\":[";

			for (auto itNode = Profile.m_vecNodes.begin(); itNode != Profile.m_vecNodes.end(); ++itNode) {
				if (itNode != Profile.m_vecNodes.begin()) {
					Stream << ',';
				}

				Stream << "{\"id\":" << itNode->m_unID << ",\"hitCount\":" << itNode->m_unHitCount << ",\"callFrame\":{\"functionName\":";
				WriteJSONString(Stream, itNode->m_strFunctionName);
				Stream << ",\"scriptId\":\"" << itNode->m_nScriptID << "\",\"url\":";
				WriteJSONString(Stream, itNode->m_strURL);
				Stream << ",\"lineNumber\":" << itNode->m_nLine << ",\"columnNumber\":" << itNode->m_nColumn << '}';

				if (!itNode->m_vecChildren.empty()) {
					Stream << ",\"children\":";
					WriteJSONArray(Stream, itNode->m_vecChildren);
				}

				Stream << '}';
			}

			Stream << "],\"startTime\":" << Profile.m_nStartTime << ",\"endTime\":" << Profile.m_nEndTime << ",\"samples\":";
			WriteJSONArray(Stream, Profile.m_vecSamples);
			Stream << ",\"timeDeltas\":";
			WriteJSONArray(Stream, Profile.m_vecTimeDeltas);
			Stream << "}\n";

			return std::move(Stream).str();
		}

		void SaveProfileExport(std::filesystem::path const& Path, std::string const& strProfile) {
			std::filesystem::create_directories(Path.parent_path());
#if defined(_WIN32)
			std::FILE* pFile = nullptr;
			const int nOpenError = _wfopen_s(&pFile, Path.c_str(), L"wbx");
#else
			std::FILE* const pFile = std::fopen(Path.c_str(), "wbx");
			const int nOpenError = pFile ? 0 : errno;
#endif

			if (!pFile) {
				throw std::system_error(nOpenError, std::generic_category(), "Could not create profile (existing files are preserved)");
			}

			const std::size_t unWritten = std::fwrite(strProfile.data(), 1, strProfile.size(), pFile);
			const int nWriteError = (unWritten == strProfile.size()) ? 0 : errno;
			// Close explicitly so a buffered write failure is reported.
			const int nCloseResult = std::fclose(pFile);
			const int nCloseError = (nCloseResult == 0) ? 0 : errno;

			if ((unWritten != strProfile.size()) || (nCloseResult != 0)) {
				std::error_code RemovalError {};
				std::filesystem::remove(Path, RemovalError);
				throw std::system_error(nWriteError ? nWriteError : (nCloseError ? nCloseError : EIO), std::generic_category(), "Profile write failed");
			}
		}

		bool IsExportNameValid(std::string_view const strvName) noexcept {
			if (strvName.empty() || (strvName.size() > kMaximumExportNameLength)) {
				return false;
			}

			for (auto const& chName : strvName) {
				if (!((chName >= 'A') && (chName <= 'Z')) && !((chName >= 'a') && (chName <= 'z')) &&
					!((chName >= '0') && (chName <= '9')) && (chName != '_') && (chName != '-')) {
					return false;
				}
			}

			return true;
		}

		void ReapExport(const bool bWait = false) {
			ProfilerExport& Export = GetExport();
			if (!Export.m_Worker.joinable() || (!bWait && !Export.m_bFinished)) {
				return;
			}

			Export.m_Worker.join();

			if (Export.m_bSuccessful) {
				LogInfo("Profiler exported Path=\"%s\"", Export.m_strMessage.c_str());
			} else {
				LogWarning("Profiler export failed: %s", Export.m_strMessage.empty() ? "Unknown error." : Export.m_strMessage.c_str());
			}
		}

		template <typename TBuildProfile>
		bool StartProfileExport(std::string_view const strvExportName, char const* const pszFormat, char const* const pszPrefix, char const* const pszSuffix, const std::int64_t nCaptureID, TBuildProfile BuildProfile) {
			if (!g_pSourceJSDataPath || g_pSourceJSDataPath->empty()) {
				LogWarning("Profiler export directory is unavailable.");
				return false;
			}

			ProfilerExport& Export = GetExport();
			if (Export.m_Worker.joinable()) {
				LogWarning("Profiler already has a pending export.");
				return false;
			}

			std::string strName(strvExportName);
			if (strName.empty()) {
				std::chrono::seconds const Timestamp = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch());
				strName = "Capture-" + std::to_string(Timestamp.count()) + "-" + std::to_string(nCaptureID);
			}

			std::filesystem::path const Path = *g_pSourceJSDataPath / "profiles" / (pszPrefix + strName + pszSuffix);

			Export.m_bFinished = false;
			Export.m_bSuccessful = false;
			Export.m_bHasResult = false;
			Export.m_strFormat = pszFormat;
			Export.m_strMessage.clear();

			Export.m_Worker = std::thread([&Export, Path, BuildProfile = std::move(BuildProfile)]() noexcept {
				try {
					Export.m_strMessage = GetExportPathText(Path);
					SaveProfileExport(Path, BuildProfile());
					Export.m_bSuccessful = true;
				} catch (std::exception const& Failure) {
					try {
						Export.m_strMessage = Failure.what();
					} catch (...) {
						Export.m_strMessage.clear();
					}
				} catch (...) {
					Export.m_strMessage.clear();
				}

				Export.m_bHasResult = true;
				Export.m_bFinished = true;
			});

			LogInfo("Profiler export queued Format=%s.", pszFormat);

			return true;
		}

		bool StartPerfettoExport(std::string_view const strvExportName) {
			if (!GetCompletedSamples()) {
				LogWarning("Profiler has no completed capture to export.");
				return false;
			}

			return StartProfileExport(
				strvExportName, "perfetto", "Trace-", ".perfetto.json", static_cast<std::int64_t>(g_unCompletedCaptureGeneration),
				[pSamples = GetCompletedSamples(), unDroppedSamples = g_unCompletedDroppedSamples] {
					return MakePerfettoTrace(*pSamples, unDroppedSamples);
				});
		}

		bool StartCPUProfileExport(std::string_view const strvExportName) {
			if (!GetCompletedCPUProfile()) {
				LogWarning("Profiler has no completed V8 CPU capture to export.");
				return false;
			}

			return StartProfileExport(
				strvExportName, "cpuprofile", "CPU-", ".cpuprofile", GetCompletedCPUProfile()->m_nStartTime,
				[pProfile = GetCompletedCPUProfile()] {
					return MakeCPUProfile(*pProfile);
				});
		}

		void PrintReport(std::string_view const strvPluginName, const ProfilerSort Sort) {
			constexpr std::size_t kMaximumReportRows = 30;
			constexpr std::size_t kPercentile = 95;
			constexpr std::size_t kPercentageScale = 100;

			if (!GetCompletedSamples()) {
				LogInfo("Profiler has no completed capture.");
				return;
			}

			std::map<std::string, ProfilerSummary> mapSummaries {};
			for (auto const& Sample : *GetCompletedSamples()) {
				if (strvPluginName.empty() ? (!Sample.m_bPluginEntry || Sample.m_strPluginName.empty()) : (Sample.m_strPluginName != strvPluginName)) {
					continue;
				}

				std::string const& strName = strvPluginName.empty() ? Sample.m_strPluginName : Sample.m_strZoneName;
				ProfilerSummary& Summary = mapSummaries[strName];
				Summary.m_strName = strName;
				Summary.m_vecDurations.push_back(Sample.m_Elapsed);
				Summary.m_Total += Sample.m_Elapsed;
				Summary.m_SelfTotal += Sample.m_SelfElapsed;
			}

			std::vector<ProfilerSummary*> vecSummaries {};
			for (auto& NamedSummary : mapSummaries) {
				ProfilerSummary& Summary = NamedSummary.second;
				std::sort(Summary.m_vecDurations.begin(), Summary.m_vecDurations.end());

				const std::size_t unPercentileIndex = (Summary.m_vecDurations.size() * kPercentile + (kPercentageScale - 1)) / kPercentageScale - 1;
				Summary.m_Percentile = Summary.m_vecDurations[unPercentileIndex];
				Summary.m_Maximum = Summary.m_vecDurations.back();
				vecSummaries.push_back(&Summary);
			}

			std::stable_sort(vecSummaries.begin(), vecSummaries.end(), [Sort](ProfilerSummary const* const pFirst, ProfilerSummary const* const pSecond) {
				return ReadSortValue(*pFirst, Sort) > ReadSortValue(*pSecond, Sort);
			});

			LogInfo("Profiler completed capture Samples=%zu DroppedEvents=%zu Rows=%zu", GetCompletedSamples()->size(), g_unCompletedDroppedSamples, vecSummaries.size());

			if (vecSummaries.empty()) {
				LogInfo("Profiler found no matching samples.");
				return;
			}

			const std::size_t unReportCount = std::min(vecSummaries.size(), kMaximumReportRows);
			for (std::size_t unIndex = 0; unIndex < unReportCount; ++unIndex) {
				ProfilerSummary const& Summary = *vecSummaries[unIndex];
				LogInfo("Profiler Name=\"%s\" Calls=%zu TotalMilliseconds=%.3f SelfMilliseconds=%.3f P95Milliseconds=%.3f MaximumMilliseconds=%.3f", Summary.m_strName.c_str(), Summary.m_vecDurations.size(), ToMilliseconds(Summary.m_Total), ToMilliseconds(Summary.m_SelfTotal), ToMilliseconds(Summary.m_Percentile), ToMilliseconds(Summary.m_Maximum));
			}
		}

		void PrintHelp() {
			LogInfo("sjs profiler [status|help|stop|reset]");
			LogInfo("sjs profiler start [<Seconds>] [--plugin <Name>]");
			LogInfo("sjs profiler top [--sort <total|p95|max|calls>]");
			LogInfo("sjs profiler show <Plugin> [--sort <total|self|p95|max|calls>]");
			LogInfo("sjs profiler tracy [status|enable|disable]");
			LogInfo("sjs profiler v8 [status|stop] | v8 start <Plugin> [<Seconds>]");
			LogInfo("sjs profiler export <perfetto|cpuprofile> [<Name>]");
		}

		void StartCapture(std::span<std::string const> spnArguments) {
			unsigned int unDurationSeconds = kDefaultDurationSeconds;
			if (!spnArguments.empty() && (spnArguments.front() != "--plugin")) {
				if (!ParseDuration(spnArguments.front(), unDurationSeconds)) {
					LogWarning("Profiler duration must be between 1 and %u seconds.", kMaximumDurationSeconds);
					return;
				}

				spnArguments = spnArguments.subspan(1);
			}

			if (!spnArguments.empty() &&
				((spnArguments.size() != 2) || (spnArguments[0] != "--plugin") || spnArguments[1].empty() || (spnArguments[1].size() > kMaximumNameLength))) {
				PrintHelp();
				return;
			}

			if (g_bCaptureActive) {
				LogWarning("Profiler already has an active capture.");
				return;
			}

			GetActiveSamples().clear();
			GetActiveSamples().reserve(kMaximumSamples);
			GetPluginFilter() = spnArguments.empty() ? std::string() : spnArguments[1];

			g_unDroppedSamples = 0;
			++g_unCaptureGeneration;
			g_CaptureStart = Clock::now();
			g_CaptureDeadline = g_CaptureStart + std::chrono::seconds(unDurationSeconds);
			g_bCaptureActive = true;

			LogInfo("Profiler started DurationSeconds=%u", unDurationSeconds);
		}

		void DispatchTracyCommand(std::span<std::string const> const spnArguments) {
			if (spnArguments.empty() || ((spnArguments.size() == 1) && (spnArguments[0] == "status"))) {
#if defined(SOURCEJS_HAS_TRACY)
				LogInfo("Tracy Available=true Enabled=%s Connected=%s", IsTracyEnabled() ? "true" : "false", IsTracyConnected() ? "true" : "false");
#else
				LogInfo("Tracy Available=false Enabled=false Connected=false");
#endif
				return;
			}

			if ((spnArguments.size() != 1) || ((spnArguments[0] != "enable") && (spnArguments[0] != "disable"))) {
				PrintHelp();
				return;
			}

#if defined(SOURCEJS_HAS_TRACY)
			if (spnArguments[0] == "enable") {
				if (!IsTracyEnabled()) {
					___tracy_startup_profiler();
				}

				g_bTracyStopping = false;
				LogInfo("Tracy enabled on the loopback interface.");
				return;
			}

			g_bTracyStopping = IsTracyEnabled();
			StopTracyIfSafe();

			LogInfo("Tracy %s.", g_bTracyStopping ? "will stop when active zones close" : "disabled");
#else
			LogWarning("Tracy is not included in this build.");
#endif
		}

	} // namespace

	ProfilerScope::ProfilerScope(std::string_view const strvPluginName, std::string_view const strvZoneName, std::string_view const strvSourcePath, const std::uint32_t unSourceLine) noexcept :
		m_strvPluginName(BoundUTF8(strvPluginName, kMaximumNameLength)),
		m_strvZoneName(BoundUTF8(strvZoneName, kMaximumNameLength)),
		m_strvSourcePath(BoundUTF8(strvSourcePath, kMaximumSourcePathLength)),
		m_unSourceLine(unSourceLine)
	{
		m_pParent = nullptr;
		m_ChildElapsed = Duration::zero();
		m_unCaptureGeneration = kInvalidCaptureGeneration;
		m_unTracyConnectionID = 0;
		m_unTracyZoneID = 0;
		m_bTracyZoneActive = false;
		m_bActive = false;

		const bool bCapture = g_bCaptureActive.load();
		const bool bTracyEnabled = IsTracyEnabled();
		if ((!bCapture && !bTracyEnabled) || !g_bProfilerThread) {
			return;
		}

		const bool bTrace = bTracyEnabled && IsTracyConnectedOnProfilerThread();
		if (!bCapture && !bTrace) {
			return;
		}

		m_pParent = g_pCurrentScope;
		if (m_strvPluginName.empty() && m_pParent) {
			m_strvPluginName = m_pParent->m_strvPluginName;
		}

		g_pCurrentScope = this;
		m_bActive = true;
		m_Start = Clock::now();

		if (bCapture) {
			m_unCaptureGeneration = g_unCaptureGeneration;
		}

#if defined(SOURCEJS_HAS_TRACY)
		if (bTrace) {
			std::string_view const strvFunction = m_strvPluginName.empty() ? std::string_view("SourceJS") : m_strvPluginName;
			const std::uint64_t unLocation = ___tracy_alloc_srcloc_name(m_unSourceLine, m_strvSourcePath.empty() ? "" : m_strvSourcePath.data(), m_strvSourcePath.size(), strvFunction.data(), strvFunction.size(), m_strvZoneName.data(), m_strvZoneName.size(), 0);
			TracyCZoneCtx const Zone = ___tracy_emit_zone_begin_alloc(unLocation, 1);
			m_unTracyZoneID = Zone.id;
			m_unTracyConnectionID = Zone.connectionId;
			m_bTracyZoneActive = Zone.active != 0;
		}
#endif
	}

	ProfilerScope::~ProfilerScope() {
		if (!m_bActive) {
			return;
		}

		Duration const Elapsed = std::chrono::duration_cast<Duration>(Clock::now() - m_Start);
#if defined(SOURCEJS_HAS_TRACY)
		if (m_bTracyZoneActive) {
			TracyCZoneCtx const Zone = { m_unTracyZoneID, 1, m_unTracyConnectionID };
			___tracy_emit_zone_end(Zone);
		}
#endif

		g_pCurrentScope = m_pParent;

		if (m_pParent) {
			m_pParent->m_ChildElapsed += Elapsed;
		}

		if (g_bCaptureActive && (m_unCaptureGeneration == g_unCaptureGeneration) &&
			(GetPluginFilter().empty() || (GetPluginFilter() == m_strvPluginName))) {
			std::vector<ProfilerSample>& vecSamples = GetActiveSamples();
			if (vecSamples.size() >= kMaximumSamples) {
				++g_unDroppedSamples;

			} else {
				ProfilerScope const* pAncestor = m_pParent;
				while (pAncestor && (pAncestor->m_strvPluginName != m_strvPluginName)) {
					pAncestor = pAncestor->m_pParent;
				}

				try {
					vecSamples.push_back({
						std::string(m_strvPluginName),
						std::string(m_strvZoneName),
						std::string(m_strvSourcePath),
						std::chrono::duration_cast<Duration>(m_Start - g_CaptureStart),
						Elapsed,
						std::max(Duration::zero(), Elapsed - m_ChildElapsed),
						m_unSourceLine,
						pAncestor == nullptr,
					});
				} catch (...) {
					++g_unDroppedSamples;
				}
			}
		}

		StopTracyIfSafe();
	}

	void InitializeProfiler(std::filesystem::path const& PathSourceJSData) noexcept {
		g_pSourceJSDataPath = &PathSourceJSData;
		g_bProfilerThread = true;
	}

	void ShutdownProfiler() {
		g_bCaptureActive = false;
		g_bCPUCaptureActive = false;

		ReapExport(true);

		GetActiveSamples().clear();
		GetCompletedSamples().reset();
		GetCompletedCPUProfile().reset();
		GetPluginFilter().clear();

		g_bTracyStopping = IsTracyEnabled();
		StopTracyIfSafe();

		g_pSourceJSDataPath = nullptr;
		g_bProfilerThread = false;
	}

	void AdvanceProfilerFrame() {
		FinishExpiredCapture();
		ReapExport();
		StopTracyIfSafe();
#if defined(SOURCEJS_HAS_TRACY)
		if (IsTracyConnected()) {
			TracyCFrameMarkNamed("SourceJS");
		}
#endif
	}

	bool IsProfilerRecording() noexcept {
		return g_bCaptureActive.load() && g_bProfilerThread;
	}

	bool IsTracyConnected() noexcept {
		return IsTracyEnabled() && g_bProfilerThread && IsTracyConnectedOnProfilerThread();
	}

	bool IsTracyEnabledForMCP() noexcept {
		return IsTracyEnabled();
	}

	bool EnableTracyForMCP() noexcept try {
#if defined(SOURCEJS_HAS_TRACY)
		if (!IsTracyEnabled()) {
			___tracy_startup_profiler();
		}

		g_bTracyStopping = false;

		return IsTracyEnabled();
#else
		return false;
#endif
	} catch (...) {
		return false;
	}

	bool DisableTracyForMCP() noexcept try {
#if defined(SOURCEJS_HAS_TRACY)
		g_bTracyStopping = IsTracyEnabled();
		StopTracyIfSafe();

		return !IsTracyEnabled();
#else
		return false;
#endif
	} catch (...) {
		return false;
	}

	void SetCPUProfilerRecording(const bool bRecording) noexcept {
		g_bCPUCaptureActive = bRecording;
	}

	void PublishCPUProfile(CPUProfile&& Profile) {
		if (g_bProfilerThread && !Profile.m_vecSamples.empty()) {
			GetCompletedCPUProfile() = std::make_shared<CPUProfile const>(std::move(Profile));
		}
	}

	std::size_t GetCompletedCPUProfileSampleCount() noexcept {
		return GetCompletedCPUProfile() ? GetCompletedCPUProfile()->m_vecSamples.size() : 0;
	}

	bool BuildProfilerReport(std::string_view const strvPluginName, std::string_view const strvSort, std::size_t unLimit, std::vector<ProfilerReportRow>& vecRowsOut, std::size_t& unSampleCountOut, std::size_t& unDroppedSamplesOut) noexcept try {
		constexpr std::size_t kMaximumReportRows = 30;
		constexpr std::size_t kPercentile = 95;
		constexpr std::size_t kPercentageScale = 100;

		vecRowsOut.clear();
		unSampleCountOut = 0;
		unDroppedSamplesOut = 0;

		std::shared_ptr<std::vector<ProfilerSample> const> const& pCompleted = GetCompletedSamples();
		if (!pCompleted) {
			return false;
		}

		ProfilerSort Sort = ProfilerSort::Total;
		if (!strvSort.empty()) {
			if (strvSort == "total") {
				Sort = ProfilerSort::Total;
			} else if (strvSort == "self") {
				Sort = ProfilerSort::Self;
			} else if (strvSort == "p95") {
				Sort = ProfilerSort::Percentile;
			} else if (strvSort == "max") {
				Sort = ProfilerSort::Maximum;
			} else if (strvSort == "calls") {
				Sort = ProfilerSort::Calls;
			} else {
				return false;
			}
		}

		std::map<std::string, ProfilerSummary> mapSummaries {};
		for (auto const& Sample : *pCompleted) {
			if (strvPluginName.empty() ? (!Sample.m_bPluginEntry || Sample.m_strPluginName.empty()) : (Sample.m_strPluginName != strvPluginName)) {
				continue;
			}

			std::string const& strName = strvPluginName.empty() ? Sample.m_strPluginName : Sample.m_strZoneName;
			ProfilerSummary& Summary = mapSummaries[strName];
			Summary.m_strName = strName;
			Summary.m_vecDurations.push_back(Sample.m_Elapsed);
			Summary.m_Total += Sample.m_Elapsed;
			Summary.m_SelfTotal += Sample.m_SelfElapsed;
		}

		std::vector<ProfilerSummary*> vecSummaries {};
		vecSummaries.reserve(mapSummaries.size());
		for (auto& NamedSummary : mapSummaries) {
			ProfilerSummary& Summary = NamedSummary.second;
			std::sort(Summary.m_vecDurations.begin(), Summary.m_vecDurations.end());

			const std::size_t unPercentileIndex = (Summary.m_vecDurations.size() * kPercentile + (kPercentageScale - 1)) / kPercentageScale - 1;
			Summary.m_Percentile = Summary.m_vecDurations[unPercentileIndex];
			Summary.m_Maximum = Summary.m_vecDurations.back();
			vecSummaries.push_back(&Summary);
		}

		std::stable_sort(vecSummaries.begin(), vecSummaries.end(), [Sort](ProfilerSummary const* const pFirst, ProfilerSummary const* const pSecond) {
			return ReadSortValue(*pFirst, Sort) > ReadSortValue(*pSecond, Sort);
		});

		const std::size_t unMaximumRows = (unLimit == 0) ? kMaximumReportRows : std::min(unLimit, kMaximumReportRows);
		const std::size_t unRowCount = std::min(vecSummaries.size(), unMaximumRows);
		vecRowsOut.reserve(unRowCount);
		for (std::size_t unIndex = 0; unIndex < unRowCount; ++unIndex) {
			ProfilerSummary const& Summary = *vecSummaries[unIndex];
			vecRowsOut.push_back({
				Summary.m_strName,
				Summary.m_vecDurations.size(),
				ToMilliseconds(Summary.m_Total),
				ToMilliseconds(Summary.m_SelfTotal),
				ToMilliseconds(Summary.m_Percentile),
				ToMilliseconds(Summary.m_Maximum),
			});
		}

		unSampleCountOut = pCompleted->size();
		unDroppedSamplesOut = g_unCompletedDroppedSamples;

		return true;
	} catch (...) {
		vecRowsOut.clear();
		unSampleCountOut = 0;
		unDroppedSamplesOut = 0;
		return false;
	}

	bool QueueProfilerExport(std::string_view const strvFormat, std::string_view const strvName) noexcept try {
		ReapExport();

		if (!strvName.empty() && !IsExportNameValid(strvName)) {
			return false;
		}

		if (strvFormat == "perfetto") {
			return StartPerfettoExport(strvName);
		}

		if (strvFormat == "cpuprofile") {
			return StartCPUProfileExport(strvName);
		}

		return false;
	} catch (...) {
		return false;
	}

	ProfilerExportStatus GetProfilerExportStatus() noexcept try {
		ReapExport();

		ProfilerExport const& Export = GetExport();
		ProfilerExportStatus Status {};
		Status.m_bPending = Export.m_Worker.joinable();
		Status.m_strFormat = Export.m_strFormat;

		if (!Status.m_bPending) {
			Status.m_bFinished = Export.m_bHasResult;
			Status.m_bSuccessful = Export.m_bSuccessful;
			Status.m_strMessage = Export.m_strMessage;
		}

		return Status;
	} catch (...) {
		return {};
	}

	void DispatchProfilerCommand(std::span<std::string const> const spnArguments) try {
		if (!g_bProfilerThread) {
			LogWarning("Profiler commands require the game thread.");
			return;
		}

		FinishExpiredCapture();
		ReapExport();

		std::string_view const strvAction = spnArguments.empty() ? std::string_view("status") : std::string_view(spnArguments.front());
		std::span<std::string const> const spnOptions = spnArguments.empty() ? spnArguments : spnArguments.subspan(1);

		if (strvAction == "tracy") {
			DispatchTracyCommand(spnOptions);
			return;
		}

		if (strvAction == "start") {
			StartCapture(spnOptions);
			return;
		}

		if (strvAction == "export") {
			if (spnOptions.empty() || (spnOptions.size() > 2) || ((spnOptions.size() == 2) && !IsExportNameValid(spnOptions[1]))) {
				PrintHelp();
				return;
			}

			std::string_view const strvName = (spnOptions.size() == 2) ? std::string_view(spnOptions[1]) : std::string_view {};
			if (spnOptions[0] == "perfetto") {
				StartPerfettoExport(strvName);
			} else if (spnOptions[0] == "cpuprofile") {
				StartCPUProfileExport(strvName);
			} else {
				PrintHelp();
			}

			return;
		}

		if ((strvAction == "top") || (strvAction == "show")) {
			const bool bShow = strvAction == "show";
			ProfilerSort Sort = ProfilerSort::Total;
			if ((bShow && spnOptions.empty()) || !ParseSort(bShow ? spnOptions.subspan(1) : spnOptions, bShow, Sort)) {
				PrintHelp();
				return;
			}

			PrintReport(bShow ? std::string_view(spnOptions[0]) : std::string_view {}, Sort);
			return;
		}

		if (!spnOptions.empty()) {
			PrintHelp();
			return;
		}

		if (strvAction == "status") {
			Clock::duration const Remaining = g_bCaptureActive ? (g_CaptureDeadline - Clock::now()) : Clock::duration::zero();
			const std::size_t unLastSamples = GetCompletedSamples() ? GetCompletedSamples()->size() : 0;
			LogInfo(
				"Profiler Status=%s RemainingMilliseconds=%.3f LastSamples=%zu V8Status=%s V8LastSamples=%zu TracyEnabled=%s ExportPending=%s",
				g_bCaptureActive ? "RECORDING" : "IDLE", ToMilliseconds(std::chrono::duration_cast<Duration>(Remaining)), unLastSamples,
				g_bCPUCaptureActive ? "RECORDING" : "IDLE", GetCompletedCPUProfileSampleCount(),
				IsTracyEnabled() ? "true" : "false", GetExport().m_Worker.joinable() ? "true" : "false");

		} else if (strvAction == "stop") {
			if (g_bCaptureActive) {
				FinishCapture();
				LogInfo("Profiler capture stopped.");
			} else {
				LogInfo("Profiler is not recording.");
			}

		} else if (strvAction == "reset") {
			if (g_bCaptureActive || g_bCPUCaptureActive) {
				LogWarning("Profiler cannot reset while recording.");
				return;
			}

			GetCompletedSamples().reset();
			GetCompletedCPUProfile().reset();
			LogInfo("Profiler capture cleared.");

		} else {
			PrintHelp();
		}
	} catch (...) {
		LogError("Profiler command failed.");
	}

} // namespace SourceJS
