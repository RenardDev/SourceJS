#include "sourcejs/Application.h"

// General
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#define SOURCEJS_UNDEFINE_WIN32_LEAN_AND_MEAN 1
#endif
#ifndef NOMINMAX
#define NOMINMAX
#define SOURCEJS_UNDEFINE_NOMINMAX 1
#endif
#include <Windows.h>
#ifdef SOURCEJS_UNDEFINE_NOMINMAX
#undef NOMINMAX
#undef SOURCEJS_UNDEFINE_NOMINMAX
#endif
#ifdef SOURCEJS_UNDEFINE_WIN32_LEAN_AND_MEAN
#undef WIN32_LEAN_AND_MEAN
#undef SOURCEJS_UNDEFINE_WIN32_LEAN_AND_MEAN
#endif
#else
#include <dlfcn.h>
#endif
#include "eiface.h"
#if __has_include("icvar.h") && __has_include("tier1/iconvar.h")
#include "icvar.h"
#endif
#if __has_include("tier0/logging.h")
#include "tier0/logging.h"
#define SOURCEJS_HAS_TIER0_LOGGING 1
#else
#define SOURCEJS_HAS_TIER0_LOGGING 0
#endif
#include "tier1/KeyValues.h"

// C++
#include <cstddef>
#include <cstdio>
#include <ctime>

// STL
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <vector>

// Third-party
#include <rapidjson/document.h>

// Project
#include "sourcejs/ListenerPayload.h"
#include "sourcejs/Log.h"
#include "sourcejs/MiniFastDL.h"
#include "sourcejs/Profiler.h"
#include "sourcejs/SourceSDKKeyValues.h"
#include "sourcejs/SourceModGameData.h"
#include "sourcejs/modules/ModuleBindings.h"

// ================================================================
// Application
// ================================================================

namespace SourceJS {

	namespace {

#if SOURCEJS_HAS_TIER0_LOGGING
		using fnLoggingSystemRegisterLoggingListener = void(*)(ILoggingListener*);
		// SDK branches differ in the clear-state parameter; preserve the selected declaration.
		using fnLoggingSystemPushLoggingState = decltype(&LoggingSystem_PushLoggingState);
		using fnLoggingSystemPopLoggingState = void(*)(bool);
		using fnLoggingSystemLogDirect = LoggingResponse_t(*)(LoggingChannelID_t, LoggingSeverity_t, Color, char const*);

		constexpr char kServerOutputCallbackErrorMessage[] = "[SourceJS] [ERROR] ServerOutput callback failed.\n";

		struct ServerOutputLoggingFunctions {
			ServerOutputLoggingFunctions() noexcept;

			bool IsValid() const noexcept;

			fnLoggingSystemRegisterLoggingListener m_RegisterLoggingListener;
			fnLoggingSystemPushLoggingState m_PushLoggingState;
			fnLoggingSystemPopLoggingState m_PopLoggingState;
			fnLoggingSystemLogDirect m_LogDirect;
		};

		ServerOutputLoggingFunctions::ServerOutputLoggingFunctions() noexcept {
			m_RegisterLoggingListener = nullptr;
			m_PushLoggingState = nullptr;
			m_PopLoggingState = nullptr;
			m_LogDirect = nullptr;
		}

		bool ServerOutputLoggingFunctions::IsValid() const noexcept {
			return m_RegisterLoggingListener && m_PushLoggingState && m_PopLoggingState && m_LogDirect;
		}

		template <typename TFunction>
		void PushServerOutputLoggingState(TFunction const PushLoggingState) {
			if constexpr (std::is_invocable_v<TFunction, bool, bool>) {
				PushLoggingState(false, true);
			} else {
				static_assert(std::is_invocable_v<TFunction, bool>, "Unsupported Tier0 logging push signature");
				PushLoggingState(false);
			}
		}

		// Preserve lookup argument order; name only the fallback used by this platform.
		template <typename TFunction>
#if defined(_WIN64)
		TFunction ResolveTier0Function(char const* const pszPrimaryName, char const*, char const* const pszWindowsX64Name, char const*) noexcept {
#elif defined(_WIN32)
		TFunction ResolveTier0Function(char const* const pszPrimaryName, char const* const pszWindowsX86Name, char const*, char const*) noexcept {
#else
		TFunction ResolveTier0Function(char const* const pszPrimaryName, char const*, char const*, char const* const pszLinuxName) noexcept {
#endif
			if (!pszPrimaryName || !*pszPrimaryName) {
				return nullptr;
			}

#if defined(_WIN32)
			HMODULE const hModule = GetModuleHandleA("tier0.dll");
			if (!hModule) {
				return nullptr;
			}

			FARPROC ResolvedFunction = GetProcAddress(hModule, pszPrimaryName);
			if (ResolvedFunction) {
				return reinterpret_cast<TFunction>(ResolvedFunction);
			}

#if defined(_WIN64)
			if (pszWindowsX64Name && *pszWindowsX64Name) {
				ResolvedFunction = GetProcAddress(hModule, pszWindowsX64Name);
			}
#else
			if (pszWindowsX86Name && *pszWindowsX86Name) {
				ResolvedFunction = GetProcAddress(hModule, pszWindowsX86Name);
			}
#endif

			return reinterpret_cast<TFunction>(ResolvedFunction);
#else
			void* pResolvedFunction = dlsym(RTLD_DEFAULT, pszPrimaryName);
			if (pResolvedFunction) {
				return reinterpret_cast<TFunction>(pResolvedFunction);
			}

			if (pszLinuxName && *pszLinuxName) {
				pResolvedFunction = dlsym(RTLD_DEFAULT, pszLinuxName);
			}

			return reinterpret_cast<TFunction>(pResolvedFunction);
#endif
		}

		ServerOutputLoggingFunctions ResolveServerOutputLoggingFunctions() noexcept {
			constexpr bool kPushAcceptsClearState = std::is_invocable_v<fnLoggingSystemPushLoggingState, bool, bool>;
			constexpr char const* kPushLoggingStateWindowsName = kPushAcceptsClearState ? "?LoggingSystem_PushLoggingState@@YAX_N0@Z" : "?LoggingSystem_PushLoggingState@@YAX_N@Z";
			constexpr char const* kPushLoggingStateLinuxName = kPushAcceptsClearState ? "_Z30LoggingSystem_PushLoggingStatebb" : "_Z30LoggingSystem_PushLoggingStateb";

			ServerOutputLoggingFunctions ServerOutputLoggingFunctionSet {};
			ServerOutputLoggingFunctionSet.m_RegisterLoggingListener = ResolveTier0Function<fnLoggingSystemRegisterLoggingListener>("LoggingSystem_RegisterLoggingListener", "?LoggingSystem_RegisterLoggingListener@@YAXPAVILoggingListener@@@Z", "?LoggingSystem_RegisterLoggingListener@@YAXPEAVILoggingListener@@@Z", "_Z37LoggingSystem_RegisterLoggingListenerP16ILoggingListener");
			ServerOutputLoggingFunctionSet.m_PushLoggingState = ResolveTier0Function<fnLoggingSystemPushLoggingState>("LoggingSystem_PushLoggingState", kPushLoggingStateWindowsName, kPushLoggingStateWindowsName, kPushLoggingStateLinuxName);
			ServerOutputLoggingFunctionSet.m_PopLoggingState = ResolveTier0Function<fnLoggingSystemPopLoggingState>("LoggingSystem_PopLoggingState", "?LoggingSystem_PopLoggingState@@YAX_N@Z", "?LoggingSystem_PopLoggingState@@YAX_N@Z", "_Z29LoggingSystem_PopLoggingStateb");
			ServerOutputLoggingFunctionSet.m_LogDirect = ResolveTier0Function<fnLoggingSystemLogDirect>("LoggingSystem_LogDirect", "?LoggingSystem_LogDirect@@YA?AW4LoggingResponse_t@@HW4LoggingSeverity_t@@VColor@@PBD@Z", "?LoggingSystem_LogDirect@@YA?AW4LoggingResponse_t@@HW4LoggingSeverity_t@@VColor@@PEBD@Z", "_Z23LoggingSystem_LogDirecti17LoggingSeverity_t5ColorPKc");

			return ServerOutputLoggingFunctionSet;
		}

		ServerOutputLoggingFunctions const& GetServerOutputLoggingFunctions() noexcept {
			static ServerOutputLoggingFunctions const s_ServerOutputLoggingFunctions = ResolveServerOutputLoggingFunctions();

			return s_ServerOutputLoggingFunctions;
		}

		std::string ConvertServerOutputMessage(tchar const* const pszMessage) {
			if (!pszMessage) {
				return {};
			}

#if defined(UNICODE) || defined(_UNICODE)
			std::string strMessage {};
			for (tchar const* pszCurrent = pszMessage; *pszCurrent; ++pszCurrent) {
				const wchar_t wchValue = static_cast<wchar_t>(*pszCurrent);
				strMessage.push_back((wchValue <= L'\x7F') ? static_cast<char>(wchValue) : '?');
			}

			return strMessage;
#else
			return pszMessage;
#endif
		}

		class ServerOutputLoggingListener : public ILoggingListener {
		public:
			constexpr ServerOutputLoggingListener() noexcept;

			void Log(LoggingContext_t const* const pContext, tchar const* const pszMessage) override;
			void SetEnabled(const bool bEnabled);

		private:
			void Dispatch(LoggingContext_t const* const pContext, tchar const* const pszMessage);
			void SetLoggingStatePushed(const bool bPushed);

			bool m_bEnabled;
			bool m_bDispatching;
			bool m_bStatePushed;
		};

		constexpr ServerOutputLoggingListener::ServerOutputLoggingListener() noexcept {
			m_bEnabled = false;
			m_bDispatching = false;
			m_bStatePushed = false;
		}

		void ServerOutputLoggingListener::Log(LoggingContext_t const* const pContext, tchar const* const pszMessage) {
			if (m_bDispatching) {
				return;
			}

			m_bDispatching = true;
			try {
				// Restore ordinary listeners before user code: its logging must not reenter JavaScript.
				SetLoggingStatePushed(false);
				Dispatch(pContext, pszMessage);
			} catch (...) {
				// Engine-backed logging can reenter this callback; use the non-recursive emergency sink.
				std::fputs(kServerOutputCallbackErrorMessage, stderr);
				std::fflush(stderr);
			}

			m_bDispatching = false;

			try {
				// Apply the final request even after callback failure or a change during ordinary logging.
				SetLoggingStatePushed(m_bEnabled);
			} catch (...) {
				std::fputs(kServerOutputCallbackErrorMessage, stderr);
				std::fflush(stderr);
			}
		}

		void ServerOutputLoggingListener::SetEnabled(const bool bEnabled) {
			m_bEnabled = bEnabled;

			if (!m_bDispatching) {
				SetLoggingStatePushed(bEnabled);
			}
		}

		void ServerOutputLoggingListener::Dispatch(LoggingContext_t const* const pContext, tchar const* const pszMessage) {
			std::string const strMessage = ConvertServerOutputMessage(pszMessage);
			const int nSeverity = pContext ? static_cast<int>(pContext->m_Severity) : 0;
			if (g_Application.EmitServerOutput(nSeverity, strMessage.c_str())) {
				return;
			}

			if (!pContext) {
				return;
			}

			ServerOutputLoggingFunctions const& ServerOutputLoggingFunctionSet = GetServerOutputLoggingFunctions();
			if (!ServerOutputLoggingFunctionSet.IsValid()) {
				return;
			}

			// Construct the by-value ABI argument without the SDK's deprecated implicit Color copy.
			ServerOutputLoggingFunctionSet.m_LogDirect(
				pContext->m_ChannelID, pContext->m_Severity,
				Color(pContext->m_Color.r(), pContext->m_Color.g(), pContext->m_Color.b(), pContext->m_Color.a()), strMessage.c_str());
		}

		void ServerOutputLoggingListener::SetLoggingStatePushed(const bool bPushed) {
			if (m_bStatePushed == bPushed) {
				return;
			}

			ServerOutputLoggingFunctions const& ServerOutputLoggingFunctionSet = GetServerOutputLoggingFunctions();
			if (!ServerOutputLoggingFunctionSet.IsValid()) {
				return;
			}

			if (bPushed) {
				PushServerOutputLoggingState(ServerOutputLoggingFunctionSet.m_PushLoggingState);
				m_bStatePushed = true;
				ServerOutputLoggingFunctionSet.m_RegisterLoggingListener(this);
				return;
			}

			ServerOutputLoggingFunctionSet.m_PopLoggingState(false);
			m_bStatePushed = false;
		}

		// The SDK retains this listener's address; constant initialization preserves process lifetime.
		constinit ServerOutputLoggingListener g_ServerOutputLoggingListener;
#endif

#if __has_include("icvar.h") && __has_include("tier1/iconvar.h")
		// V8 is game-thread confined. Never dispatch from callbacks on other engine threads.
		constinit thread_local bool g_bConVarChangeCallbackInstalled = false;

		void ObserveConVarChange(IConVar* const pConVar, char const* const pszOldValue, const float flOldValue) noexcept {
			if (!g_bConVarChangeCallbackInstalled || !pConVar) {
				return;
			}

			try {
				if (RestoreMiniFastDLDownloadURL(pConVar->GetName())) {
					return;
				}

				if (pConVar->IsFlagSet(FCVAR_PROTECTED)) {
					return;
				}

				std::string const strOldValue = pszOldValue ? std::string(pszOldValue) : std::to_string(flOldValue);
				g_Application.ConVarChanged(pConVar->GetName(), strOldValue);
			} catch (...) {
				LogWarning("ConVarChanged dispatch failed.");
			}
		}

		template <typename TCVar>
		void SetConVarChangeCallback(TCVar* const pCVar, const bool bEnable) {
			if constexpr (requires { pCVar->InstallGlobalChangeCallback(ObserveConVarChange); pCVar->RemoveGlobalChangeCallback(ObserveConVarChange); }) {
				if (!pCVar || (g_bConVarChangeCallbackInstalled == bEnable)) {
					return;
				}

				if (bEnable) {
					pCVar->InstallGlobalChangeCallback(ObserveConVarChange);
					g_bConVarChangeCallbackInstalled = true;
					return;
				}

				g_bConVarChangeCallbackInstalled = false;
				pCVar->RemoveGlobalChangeCallback(ObserveConVarChange);
			}
		}
#endif

		std::filesystem::path ResolveGameRootPath(EngineInterfaces const& EngineInterfaceSet) {
			constexpr int kGameDirectoryBufferSize = 260;

			auto* const pEngine = EngineInterfaceSet.GetEngine();
			if (!pEngine) {
				return std::filesystem::current_path();
			}

			char szGameDirectory[kGameDirectoryBufferSize] {};
			pEngine->GetGameDir(szGameDirectory, kGameDirectoryBufferSize);

			if (!szGameDirectory[0]) {
				return std::filesystem::current_path();
			}

			return std::filesystem::path(szGameDirectory);
		}

		struct SelfCheckEntry {
			bool m_bPassed;
			std::string m_strCheck;
			std::string m_strDetails;
		};

		struct SelfCheckSummary {
			std::size_t m_unCheckedFiles;
			std::size_t m_unSignatureDefinitions;
			std::size_t m_unOffsetDefinitions;
			std::size_t m_unMethodDefinitions;
		};

		struct SelfCheckKeyValuesDeleter {
			void operator()(KeyValues* const pKeyValues) const noexcept {
				if (pKeyValues) {
					pKeyValues->deleteThis();
				}
			}
		};

		using SelfCheckKeyValuesOwner = std::unique_ptr<KeyValues, SelfCheckKeyValuesDeleter>;

		void AddSelfCheckEntry(std::vector<SelfCheckEntry>& vecEntries, const bool bPassed, std::string const& strCheck, std::string const& strDetails) {
			vecEntries.push_back({ bPassed, strCheck, strDetails });
		}

		std::string GetSelfCheckDate() {
			constexpr std::size_t kExpectedDateLength = sizeof("0000-00-00") - 1;

			const std::time_t nNow = std::time(nullptr);
			if (nNow == static_cast<std::time_t>(-1)) {
				return "unknown-date";
			}

			std::tm UTC {};
#if defined(_WIN32)
			if (gmtime_s(&UTC, &nNow) != 0) {
				return "unknown-date";
			}
#else
			if (!gmtime_r(&nNow, &UTC)) {
				return "unknown-date";
			}
#endif

			char szDate[kExpectedDateLength + 1] {};

			return (std::strftime(szDate, sizeof(szDate), "%Y-%m-%d", &UTC) == kExpectedDateLength) ? std::string(szDate) : "unknown-date";
		}

		bool ReadSelfCheckFile(std::filesystem::path const& PathFile, std::string& strContentsOut, std::string& strErrorOut) {
			std::ifstream InputStream(PathFile, std::ios::binary);
			if (!InputStream.is_open()) {
				strErrorOut = "could not open the file";
				return false;
			}

			std::ostringstream OutputStream {};

			OutputStream << InputStream.rdbuf();

			if (InputStream.bad()) {
				strErrorOut = "read failed";
				return false;
			}

			strContentsOut = OutputStream.str();

			return true;
		}

		void ValidateSelfCheckJSON(rapidjson::Value const& Value, std::string const& strPath, std::vector<SelfCheckEntry>& vecEntries, SelfCheckSummary& Summary) {
			if (Value.IsObject()) {
				for (auto itMember = Value.MemberBegin(); itMember != Value.MemberEnd(); ++itMember) {
					std::string const strName = itMember->name.GetString();
					std::string const strMemberPath = strPath + "." + strName;
					rapidjson::Value const& MemberValue = itMember->value;

					if (strName == "Signatures") {
						if (!MemberValue.IsObject()) {
							AddSelfCheckEntry(vecEntries, false, "GameData.Signatures", strMemberPath + " must be an object.");
						} else {
							Summary.m_unSignatureDefinitions += MemberValue.MemberCount();
						}
					}

					if (strName == "Offsets") {
						if (!MemberValue.IsObject()) {
							AddSelfCheckEntry(vecEntries, false, "GameData.Offsets", strMemberPath + " must be an object.");
						} else {
							Summary.m_unOffsetDefinitions += MemberValue.MemberCount();
						}
					}

					if (strName == "Methods") {
						if (!MemberValue.IsObject()) {
							AddSelfCheckEntry(vecEntries, false, "GameData.Methods", strMemberPath + " must be an object.");
						} else {
							Summary.m_unMethodDefinitions += MemberValue.MemberCount();
						}
					}

					if ((strName == "Signature") || (strName == "Symbol") || (strName == "Identifier") || (strName == "Library") || (strName == "Binary")) {
						const bool bValidText = MemberValue.IsString() && (MemberValue.GetStringLength() > 0);
						const bool bStructuredValue = MemberValue.IsObject();
						if (!bValidText && !bStructuredValue) {
							AddSelfCheckEntry(vecEntries, false, "GameData identifier", strMemberPath + " must be a non-empty string or object.");
						}
					}

					if ((strName == "Slot") || (strName == "Offset") || (strName == "Index")) {
						const bool bValidNumber = MemberValue.IsInt() || MemberValue.IsUint() || MemberValue.IsInt64() || MemberValue.IsUint64();
						const bool bValidText = MemberValue.IsString() && (MemberValue.GetStringLength() > 0);
						if (!bValidNumber && !bValidText) {
							AddSelfCheckEntry(vecEntries, false, "GameData numeric definition", strMemberPath + " must be an integer or non-empty numeric text.");
						}
					}

					ValidateSelfCheckJSON(MemberValue, strMemberPath, vecEntries, Summary);
				}

			} else if (Value.IsArray()) {
				for (rapidjson::SizeType unIndex = 0; unIndex < Value.Size(); ++unIndex) {
					ValidateSelfCheckJSON(Value[unIndex], strPath + "[" + std::to_string(unIndex) + "]", vecEntries, Summary);
				}
			}
		}

		void CheckSelfCheckDataFile(std::filesystem::path const& PathFile, std::filesystem::path const& PathRoot, const bool bSourceModGameData, IFileSystem* const pFileSystem, std::vector<SelfCheckEntry>& vecEntries, SelfCheckSummary& Summary) {
			constexpr std::string_view kUTF8ByteOrderMark = "\xEF\xBB\xBF";

			if (PathFile.filename() == ".keep") {
				return;
			}

			std::string strContents {};
			std::string strReadError {};
			std::string const strRelativePath = PathFile.lexically_relative(PathRoot).generic_string();
			if (!ReadSelfCheckFile(PathFile, strContents, strReadError)) {
				AddSelfCheckEntry(vecEntries, false, "GameData file", strRelativePath + ": " + strReadError + ".");
				return;
			}

			++Summary.m_unCheckedFiles;

			if (strContents.empty() || (strContents.find_first_not_of(" \t\r\n") == std::string::npos)) {
				AddSelfCheckEntry(vecEntries, false, "GameData file", strRelativePath + ": file is empty.");
				return;
			}

			if (strContents.find('\0') != std::string::npos) {
				AddSelfCheckEntry(vecEntries, false, "GameData file", strRelativePath + ": file contains an embedded NUL byte.");
				return;
			}

			std::string const strExtension = PathFile.extension().string();
			if (strExtension == ".json") {
				if (strContents.starts_with(kUTF8ByteOrderMark)) {
					strContents.erase(0, kUTF8ByteOrderMark.size());
				}

				rapidjson::Document Document {};
				Document.Parse(strContents.c_str(), strContents.size());
				if (Document.HasParseError()) {
					AddSelfCheckEntry(vecEntries, false, "GameData JSON", strRelativePath + ": parse error at byte " + std::to_string(Document.GetErrorOffset()) + ".");
					return;
				}

				rapidjson::Value const* pSelectedValue = &Document;
				if (Document.IsObject() && Document.HasMember(SOURCEJS_TARGET_PLATFORM)) {
					pSelectedValue = &Document[SOURCEJS_TARGET_PLATFORM];
					if (!pSelectedValue->IsObject() || !pSelectedValue->HasMember(SOURCEJS_TARGET_ARCH)) {
						AddSelfCheckEntry(vecEntries, false, "GameData runtime branch", strRelativePath + ": missing architecture branch for the active platform.");
						return;
					}

					pSelectedValue = &(*pSelectedValue)[SOURCEJS_TARGET_ARCH];
					if (!pSelectedValue->IsObject() || !pSelectedValue->HasMember(SOURCEJS_SDK_BRANCH)) {
						AddSelfCheckEntry(vecEntries, false, "GameData runtime branch", strRelativePath + ": missing SDK branch for the active architecture.");
						return;
					}

					pSelectedValue = &(*pSelectedValue)[SOURCEJS_SDK_BRANCH];
				}

				ValidateSelfCheckJSON(*pSelectedValue, strRelativePath, vecEntries, Summary);
				AddSelfCheckEntry(vecEntries, true, "GameData JSON", strRelativePath + ": parsed successfully.");
				return;
			}

			if ((strExtension == ".txt") || (strExtension == ".ini")) {
				if (!pFileSystem) {
					AddSelfCheckEntry(vecEntries, false, "GameData KeyValues", strRelativePath + ": IFileSystem is unavailable for parsing.");
					return;
				}

				if (bSourceModGameData) {
					strContents = StripSourceModGameDataComments(strContents);
				}

				SelfCheckKeyValuesOwner const pKeyValues(new KeyValues("SourceJS SelfCheck"));
				if (!LoadSourceSDKKeyValuesFromBuffer(pKeyValues.get(), pFileSystem, strContents, false)) {
					AddSelfCheckEntry(vecEntries, false, "GameData KeyValues", strRelativePath + ": parse failed.");
					return;
				}

				AddSelfCheckEntry(vecEntries, true, "GameData KeyValues", strRelativePath + ": parsed successfully.");
				return;
			}

			AddSelfCheckEntry(vecEntries, true, "GameData text", strRelativePath + ": readable.");
		}

		bool IsRelevantSelfCheckGameDataFile(std::filesystem::path const& PathFile, std::string const& strCurrentGameName) {
			std::string const strFileName = PathFile.filename().string();
			if ((strFileName == "master.games.txt") || (strFileName == "common.games.txt")) {
				return true;
			}

			if (strFileName.starts_with("game.")) {
				return strFileName == ("game." + strCurrentGameName + ".txt");
			}

			if (strFileName.starts_with("engine.")) {
				return strFileName == ("engine." + strCurrentGameName + ".txt");
			}

			return true;
		}

		void CheckSelfCheckDataRoot(std::filesystem::path const& PathRoot, std::string const& strRootName, std::string const& strCurrentGameName, const bool bSourceModGameData, IFileSystem* const pFileSystem, std::vector<SelfCheckEntry>& vecEntries, SelfCheckSummary& Summary) {
			std::error_code ErrorCode {};
			if (!std::filesystem::exists(PathRoot, ErrorCode)) {
				AddSelfCheckEntry(vecEntries, false, "GameData root", strRootName + " is missing: " + PathRoot.generic_string() + ".");
				return;
			}

			if (!std::filesystem::is_directory(PathRoot, ErrorCode)) {
				AddSelfCheckEntry(vecEntries, false, "GameData root", strRootName + " is not a directory: " + PathRoot.generic_string() + ".");
				return;
			}

			std::size_t unFileCount = 0;
			auto itFile = std::filesystem::recursive_directory_iterator(PathRoot, std::filesystem::directory_options::skip_permission_denied, ErrorCode);
			auto const itEnd = std::filesystem::recursive_directory_iterator {};
			for (; !ErrorCode && (itFile != itEnd); itFile.increment(ErrorCode)) {
				std::error_code FileErrorCode {};
				if (!itFile->is_regular_file(FileErrorCode)) {
					continue;
				}

				if (bSourceModGameData && !IsRelevantSelfCheckGameDataFile(itFile->path(), strCurrentGameName)) {
					continue;
				}

				++unFileCount;
				CheckSelfCheckDataFile(itFile->path(), PathRoot, bSourceModGameData, pFileSystem, vecEntries, Summary);
			}

			if (ErrorCode) {
				AddSelfCheckEntry(vecEntries, false, "GameData traversal", strRootName + ": " + ErrorCode.message() + ".");
				return;
			}

			if (!unFileCount) {
				AddSelfCheckEntry(vecEntries, false, "GameData root", strRootName + " contains no regular files.");
				return;
			}

			AddSelfCheckEntry(vecEntries, true, "GameData root", strRootName + " contains " + std::to_string(unFileCount) + " regular file(s).");
		}

		std::string EscapeSelfCheckHTML(std::string const& strValue) {
			std::string strEscaped {};
			for (auto chCharacter : strValue) {
				switch (chCharacter) {
					case '&':
						strEscaped += "&amp;";
						break;

					case '<':
						strEscaped += "&lt;";
						break;

					case '>':
						strEscaped += "&gt;";
						break;

					case '"':
						strEscaped += "&quot;";
						break;

					default:
						strEscaped += chCharacter;
						break;
				}
			}

			return strEscaped;
		}

		void WriteSelfCheckReports(std::filesystem::path const& PathLogDirectory, std::string const& strDate, std::vector<SelfCheckEntry> const& vecEntries, SelfCheckSummary const& Summary, const std::size_t unIssueCount) {
			std::error_code ErrorCode {};
			std::filesystem::create_directories(PathLogDirectory, ErrorCode);
			if (ErrorCode) {
				LogError("SelfCheck report directory creation failed Path=\"%s\" Error=\"%s\"", PathLogDirectory.string().c_str(), ErrorCode.message().c_str());
				return;
			}

			std::filesystem::path const PathTextReport = PathLogDirectory / ("selfcheck-" + strDate + ".log");
			std::filesystem::path const PathHTMLReport = PathLogDirectory / ("selfcheck-" + strDate + ".html");

			std::ofstream TextReport(PathTextReport, std::ios::binary | std::ios::trunc);
			std::ofstream HTMLReport(PathHTMLReport, std::ios::binary | std::ios::trunc);
			if (!TextReport.is_open() || !HTMLReport.is_open()) {
				LogError("SelfCheck report open failed LogPath=\"%s\" HTMLPath=\"%s\"", PathTextReport.string().c_str(), PathHTMLReport.string().c_str());
				return;
			}

			TextReport
				<< "SourceJS selfcheck\n"
				<< "Date (UTC): " << strDate << "\n"
				<< "Status: FAILED\n"
				<< "Checked files: " << Summary.m_unCheckedFiles << "\n"
				<< "Signature definitions: " << Summary.m_unSignatureDefinitions << "\n"
				<< "Offset definitions: " << Summary.m_unOffsetDefinitions << "\n"
				<< "Method definitions: " << Summary.m_unMethodDefinitions << "\n"
				<< "Issues: " << unIssueCount << "\n\n";

			for (auto const& Entry : vecEntries) {
				TextReport << (Entry.m_bPassed ? "[OK] " : "[ERROR] ") << Entry.m_strCheck << ": " << Entry.m_strDetails << "\n";
			}

			HTMLReport
				<< "<!doctype html>\n"
				<< "<html lang=\"en\"><head><meta charset=\"utf-8\"><title>SourceJS selfcheck " << EscapeSelfCheckHTML(strDate) << "</title>"
				<< "<style>"
				<< "body{font-family:system-ui,sans-serif;background:#10141c;color:#e8edf5;margin:2rem}"
				<< "main{max-width:1100px;margin:auto}"
				<< "h1{color:#8bd5ff}"
				<< "table{border-collapse:collapse;width:100%;background:#171d28}"
				<< "th,td{border:1px solid #354052;padding:.55rem;text-align:left;vertical-align:top}"
				<< "th{background:#263347}"
				<< ".ok{color:#7ee787}"
				<< ".error{color:#ff7b72}"
				<< "code{color:#c9d1d9}"
				<< "</style></head><body><main>"
				<< "<h1>SourceJS selfcheck</h1><p><strong>Date (UTC):</strong> " << EscapeSelfCheckHTML(strDate) << "</p><p><strong>Status:</strong> <span class=\"error\">FAILED</span></p>"
				<< "<p>Checked files: " << Summary.m_unCheckedFiles
				<< "; signature definitions: " << Summary.m_unSignatureDefinitions
				<< "; offset definitions: " << Summary.m_unOffsetDefinitions
				<< "; method definitions: " << Summary.m_unMethodDefinitions
				<< "; issues: " << unIssueCount << "</p><table><thead><tr><th>Status</th><th>Check</th><th>Details</th></tr></thead><tbody>";

			for (auto const& Entry : vecEntries) {
				char const* const pszStatusClass = Entry.m_bPassed ? "ok" : "error";
				char const* const pszStatusText = Entry.m_bPassed ? "OK" : "ERROR";

				HTMLReport
					<< "<tr><td class=\"" << pszStatusClass << "\">" << pszStatusText << "</td>"
					<< "<td>" << EscapeSelfCheckHTML(Entry.m_strCheck) << "</td>"
					<< "<td><code>" << EscapeSelfCheckHTML(Entry.m_strDetails) << "</code></td></tr>";
			}

			HTMLReport << "</tbody></table></main></body></html>\n";

			TextReport.close();
			HTMLReport.close();

			if (!TextReport.good() || !HTMLReport.good()) {
				LogError("SelfCheck report write failed LogPath=\"%s\" HTMLPath=\"%s\"", PathTextReport.string().c_str(), PathHTMLReport.string().c_str());
				return;
			}

			LogWarning("SelfCheck found Issues=%zu LogPath=\"%s\" HTMLPath=\"%s\"", unIssueCount, PathTextReport.string().c_str(), PathHTMLReport.string().c_str());
		}
	} // namespace

	// Engine callback singleton; dependencies are connected explicitly by Load().
	Application g_Application;

	Application::Application() {
		m_bLoaded = false;
		m_bPaused = false;
		m_bLevelInitialized = false;
		m_bServerOutputHooked = false;
	}

	bool Application::RunSelfCheck() {
		std::vector<SelfCheckEntry> vecEntries {};
		SelfCheckSummary Summary {};
		std::filesystem::path const PathLogDirectory = m_RuntimePaths.GetAddonRootPath() / "logs";
		std::string const strDate = GetSelfCheckDate();
		std::size_t unNativeGameDataChecks = 0;

		try {
			const bool bEngineConnected = m_EngineInterfaces.IsConnected();
			AddSelfCheckEntry(vecEntries, bEngineConnected, "Engine interfaces", bEngineConnected ? "connected" : "not connected");
			AddSelfCheckEntry(vecEntries, m_EngineInterfaces.GetEngine() != nullptr, "IVEngineServer", m_EngineInterfaces.GetEngine() ? "available" : "missing");
			AddSelfCheckEntry(vecEntries, m_EngineInterfaces.GetCVar() != nullptr, "ICvar", m_EngineInterfaces.GetCVar() ? "available" : "missing");
			AddSelfCheckEntry(vecEntries, m_EngineInterfaces.GetFileSystem() != nullptr, "IFileSystem", m_EngineInterfaces.GetFileSystem() ? "available" : "missing");
			AddSelfCheckEntry(vecEntries, m_Runtime.IsInitialized(), "V8 runtime", m_Runtime.IsInitialized() ? "initialized" : "not initialized");
			AddSelfCheckEntry(vecEntries, !m_ModuleRegistry.GetPublicPackages().empty(), "Public package registry", std::to_string(m_ModuleRegistry.GetPublicPackages().size()) + " package(s)");

			std::vector<std::string> vecNativeGameDataIssues {};
			const bool bNativeGameDataResolved = RunNativeGameDataSelfCheck(vecNativeGameDataIssues, unNativeGameDataChecks);
			if (bNativeGameDataResolved) {
				AddSelfCheckEntry(vecEntries, true, "Native GameData resolution", std::to_string(unNativeGameDataChecks) + " selected slots, symbols and VirtualMethodPatches checks passed");
			} else {
				for (auto const& strIssue : vecNativeGameDataIssues) {
					AddSelfCheckEntry(vecEntries, false, "Native GameData resolution", strIssue);
				}
			}

			std::filesystem::path const PathGameDataRoot = m_RuntimePaths.GetAddonRootPath() / "gamedata";
			std::filesystem::path const PathGameRoot = m_RuntimePaths.GetGameRootPath();
			std::string const strCurrentGameName = PathGameRoot.filename().string();
			CheckSelfCheckDataRoot(PathGameDataRoot / "main", "project GameData", strCurrentGameName, false, m_EngineInterfaces.GetFileSystem(), vecEntries, Summary);

			std::filesystem::path const PathActiveGameDataRoot = GetSourceModGameDataRoot(PathGameDataRoot);
			if (PathActiveGameDataRoot.empty()) {
				AddSelfCheckEntry(vecEntries, false, "Active GameData snapshot", "no active SourceMod GameData root was selected");
			} else {
				CheckSelfCheckDataRoot(PathActiveGameDataRoot, "active GameData snapshot", strCurrentGameName, true, m_EngineInterfaces.GetFileSystem(), vecEntries, Summary);
			}
		} catch (std::exception const& Exception) {
			AddSelfCheckEntry(vecEntries, false, "SelfCheck execution", Exception.what());
		} catch (...) {
			AddSelfCheckEntry(vecEntries, false, "SelfCheck execution", "unknown exception");
		}

		std::size_t unIssueCount = 0;
		for (auto const& Entry : vecEntries) {
			if (!Entry.m_bPassed) {
				++unIssueCount;
			}
		}

		if (unIssueCount == 0) {
			std::error_code ErrorCode {};
			std::filesystem::remove(PathLogDirectory / ("selfcheck-" + strDate + ".log"), ErrorCode);
			ErrorCode.clear();
			std::filesystem::remove(PathLogDirectory / ("selfcheck-" + strDate + ".html"), ErrorCode);
			LogInfo("SelfCheck passed CheckedFiles=%zu Signatures=%zu Offsets=%zu Methods=%zu NativeChecks=%zu", Summary.m_unCheckedFiles, Summary.m_unSignatureDefinitions, Summary.m_unOffsetDefinitions, Summary.m_unMethodDefinitions, unNativeGameDataChecks);
			return true;
		}

		WriteSelfCheckReports(PathLogDirectory, strDate, vecEntries, Summary, unIssueCount);

		return false;
	}

	bool Application::Load(CreateInterfaceFn const InterfaceFactory, CreateInterfaceFn const GameServerFactory) {
		if (m_bLoaded) {
			return true;
		}

		if (!InterfaceFactory || !GameServerFactory) {
			return false;
		}

		if (!m_EngineInterfaces.Connect(InterfaceFactory, GameServerFactory)) {
			return false;
		}

		m_RuntimePaths.Initialize(ResolveGameRootPath(m_EngineInterfaces));
		InitializeFileLog(m_RuntimePaths.GetAddonRootPath());
		LogInfo("Load resolved game root Path=\"%s\"", m_RuntimePaths.GetGameRootPath().string().c_str());

		RefreshSourceModGameData(m_RuntimePaths.GetAddonRootPath() / "gamedata");

		if (!m_Runtime.Initialize(m_RuntimePaths)) {
			ClearCreatedConVarRegistrations();
			m_EngineInterfaces.Disconnect();
			ShutdownFileLog();
			return false;
		}

		m_HookManager.Initialize(&m_Runtime);
		EnableJavaScriptExceptionLogging(m_Runtime.GetIsolate());
		RefreshSourceJSAuthentication(m_Runtime);

		m_MemoryHookManager.Initialize(&m_Runtime);
		SetSendPropertyGameThread(true);
		SetPlayerCommandGameThread(true);

		auto InvalidateExtensionModules = [](void* const pRuntime, std::string const& strExtensionName) {
			static_cast<V8Runtime*>(pRuntime)->InvalidateExtensionModules(strExtensionName);
		};
		m_ExtensionManager.Initialize(&m_RuntimePaths, m_Runtime.GetPlatform(), InvalidateExtensionModules, &m_Runtime);
		m_PluginManager.Initialize(&m_RuntimePaths, &m_Runtime);
		m_MCPServer.Initialize(&m_EngineInterfaces);
		m_CommandDispatcher.Initialize(&m_PluginManager, &m_ExtensionManager, &m_ModuleRegistry, &m_Runtime);

		m_bLoaded = true;
		m_bPaused = false;
#if __has_include("icvar.h") && __has_include("tier1/iconvar.h")
		SetConVarChangeCallback(m_EngineInterfaces.GetCVar(), true);
#endif

		InitializeProfiler(m_RuntimePaths.GetSourceJSDataPath());

		try {
			std::filesystem::path const PathInitialization = m_RuntimePaths.GetPackageRootPath() / "sourcejs" / "index.js";
			if (!m_Runtime.ExecuteStartupFile(PathInitialization)) {
				LogWarning("SourceJS initialization failed.");
			}
		} catch (...) {
			LogWarning("SourceJS initialization failed.");
		}

		StartNativeGameListeners();

		if (!RunSelfCheck()) {
			LogWarning("SourceJS startup selfcheck detected issues.");
		}

		LogInfo("Load succeeded.");

		return true;
	}

	void Application::Unload() {
		m_MCPServer.Shutdown();
		ShutdownMiniFastDL();
		ClearDelayedEntityInputs();

		// A failed Load may own an initialized runtime before the final loaded flag.
		if (!m_bLoaded && !m_Runtime.IsInitialized()) {
			ClearCreatedConVarRegistrations();
			m_EngineInterfaces.Disconnect();
			m_bPaused = false;
			m_bLevelInitialized = false;
			ShutdownFileLog();
			return;
		}

		LogInfo("Unload started.");

		StopNativeGameListeners();
		StopEntityLifecycleListeners();
#if __has_include("icvar.h") && __has_include("tier1/iconvar.h")
		SetConVarChangeCallback(m_EngineInterfaces.GetCVar(), false);
#endif

		SetServerOutputHookEnabled(false);
		ShutdownProfiler();
		m_CommandDispatcher.Shutdown();
		m_PluginManager.Shutdown();
		m_ExtensionManager.Shutdown();
		if (!m_ExtensionManager.GetExtensions().empty()) {
			LogError("Unload failed: native extensions are still active; V8 runtime retained.");
			return;
		}

		m_MemoryHookManager.Shutdown();
		if (m_MemoryHookManager.IsInitialized()) {
			LogError("Unload failed: memory hooks remain initialized; V8 runtime retained.");
			return;
		}

		SetSendPropertyGameThread(false);
		SetPlayerCommandGameThread(false);
		m_HookManager.Shutdown();
		m_Runtime.Shutdown();
		ClearDelayedEntityInputs();
		ClearCreatedConVarRegistrations();
		m_EngineInterfaces.Disconnect();

		m_bLoaded = false;
		m_bPaused = false;
		m_bLevelInitialized = false;

		LogInfo("Unload succeeded.");
		ShutdownFileLog();
	}

	void Application::Pause() {
		m_bPaused = true;
		SetPlayerCommandGameThread(false);

		LogInfo("Pause succeeded.");
	}

	void Application::Unpause() {
		m_bPaused = false;
		SetPlayerCommandGameThread(m_bLoaded);

		LogInfo("Unpause succeeded.");
	}

	void Application::LevelInitialize(char const* const pszMapName) {
		if (!m_bLoaded || m_bPaused) {
			return;
		}

		RefreshSourceJSAuthentication(m_Runtime);

		ListenerPayloadBuilder LevelInitializePayloadBuilder {};
		LevelInitializePayloadBuilder.AddString(pszMapName ? pszMapName : "");

		m_bLevelInitialized = true;

		std::string const strLevelInitializePayload = LevelInitializePayloadBuilder.Build();
		m_HookManager.Emit("LevelInitialize", strLevelInitializePayload);
		m_HookManager.Emit("LevelInit", strLevelInitializePayload);
	}

	void Application::ServerActivate(const int nEdictCount, const int nMaximumClients) {
		if (!m_bLoaded || m_bPaused) {
			return;
		}

		PublishMiniFastDLDownloadables();
		MarkPlayerCommandRosterChanged();

		std::vector<int> vecEdictIndices {};
		if (nEdictCount > 0) {
			vecEdictIndices.reserve(static_cast<std::size_t>(nEdictCount));

			for (int nEdictIndex = 0; nEdictIndex < nEdictCount; ++nEdictIndex) {
				vecEdictIndices.push_back(nEdictIndex);
			}
		}

		ListenerPayloadBuilder ServerActivatePayloadBuilder {};
		ServerActivatePayloadBuilder.AddIntegerArray(vecEdictIndices);
		ServerActivatePayloadBuilder.AddInteger(nEdictCount);
		ServerActivatePayloadBuilder.AddInteger(nMaximumClients);
		m_HookManager.Emit("ServerActivate", ServerActivatePayloadBuilder.Build());
	}

	void Application::GameFrame(const bool bSimulating) {
		if (!m_bLoaded) {
			return;
		}

		m_MCPServer.Advance();

		if (m_bPaused) {
			return;
		}

		AdvanceProfilerFrame();
		m_Runtime.AdvanceCPUProfiler();
		ProfilerScope FrameScope({}, "SourceJS frame");
		m_Runtime.ProcessAsyncRequests();
		ProcessNativeGameListeners();
		AdvanceMiniFastDL();

		if (!bSimulating) {
			return;
		}

		ProcessDelayedEntityInputs();
		UpdatePlayerCommandListeners();

		ProfilerScope TickScope({}, "Tick dispatch");
		m_HookManager.EmitTick();
	}

	void Application::LevelShutdown() {
		if (m_bLoaded) {
			ResetNativeGameListenersForLevel();
		}

		if (!m_bLoaded || m_bPaused) {
			ClearDelayedEntityInputs();
			return;
		}

		ListenerPayloadBuilder LevelShutdownPayloadBuilder {};
		std::string const strLevelShutdownPayload = LevelShutdownPayloadBuilder.Build();
		m_HookManager.Emit("LevelShutdown", strLevelShutdownPayload);

		if (m_bLevelInitialized) {
			m_HookManager.Emit("LevelEnd", strLevelShutdownPayload);
			m_bLevelInitialized = false;
		}

		ClearDelayedEntityInputs();
	}

	bool Application::ClientConnect(const int nEntityIndex, char const* const pszPlayerName, char const* const pszClientAddress, char* const pszRejectOut, const int nMaximumRejectLength) {
		if (!m_bLoaded || m_bPaused) {
			return true;
		}

		ListenerPayloadBuilder ClientConnectPayloadBuilder {};
		ClientConnectPayloadBuilder.AddInteger(nEntityIndex);
		ClientConnectPayloadBuilder.AddString(pszPlayerName ? pszPlayerName : "");
		ClientConnectPayloadBuilder.AddString(pszClientAddress ? pszClientAddress : "");
		ClientConnectPayloadBuilder.AddInteger(nMaximumRejectLength);

		std::string strRejectMessage {};
		const bool bConnectionAllowed = m_Runtime.IsEventEmissionAllowed("ClientConnect", ClientConnectPayloadBuilder.Build(), strRejectMessage);
		if (bConnectionAllowed) {
			return true;
		}

		if (pszRejectOut && (nMaximumRejectLength > 0)) {
			std::string const strEffectiveRejectMessage = strRejectMessage.empty() ? "Connection rejected by SourceJS." : strRejectMessage;
			const int nFormattedLength = std::snprintf(pszRejectOut, static_cast<std::size_t>(nMaximumRejectLength), "%s", strEffectiveRejectMessage.c_str());
			pszRejectOut[nMaximumRejectLength - 1] = '\0';

			if (nFormattedLength < 0) {
				pszRejectOut[0] = '\0';
			}
		}

		return false;
	}

	void Application::ClientActive(const int nEntityIndex) {
		if (!m_bLoaded || m_bPaused) {
			return;
		}

		MarkPlayerCommandRosterChanged();

		ListenerPayloadBuilder ClientActivePayloadBuilder {};
		ClientActivePayloadBuilder.AddInteger(nEntityIndex);
		m_HookManager.Emit("ClientActive", ClientActivePayloadBuilder.Build());
	}

	void Application::ClientDisconnect(const int nEntityIndex) {
		if (!m_bLoaded || m_bPaused) {
			return;
		}

		MarkPlayerCommandRosterChanged();

		ListenerPayloadBuilder ClientDisconnectPayloadBuilder {};
		ClientDisconnectPayloadBuilder.AddInteger(nEntityIndex);
		m_HookManager.Emit("ClientDisconnect", ClientDisconnectPayloadBuilder.Build());
	}

	void Application::ClientPutInServer(const int nEntityIndex, char const* const pszPlayerName) {
		if (!m_bLoaded || m_bPaused) {
			return;
		}

		MarkPlayerCommandRosterChanged();

		ListenerPayloadBuilder ClientPutInServerPayloadBuilder {};
		ClientPutInServerPayloadBuilder.AddInteger(nEntityIndex);
		ClientPutInServerPayloadBuilder.AddString(pszPlayerName ? pszPlayerName : "");
		m_HookManager.Emit("ClientPutInServer", ClientPutInServerPayloadBuilder.Build());
	}

	void Application::ClientSettingsChanged(const int nEntityIndex) {
		if (!m_bLoaded || m_bPaused) {
			return;
		}

		ListenerPayloadBuilder ClientSettingsChangedPayloadBuilder {};
		ClientSettingsChangedPayloadBuilder.AddInteger(nEntityIndex);
		m_HookManager.Emit("ClientSettingsChanged", ClientSettingsChangedPayloadBuilder.Build());
	}

	void Application::ClientFullyConnect(const int nEntityIndex) {
		if (!m_bLoaded || m_bPaused) {
			return;
		}

		ListenerPayloadBuilder ClientFullyConnectPayloadBuilder {};
		ClientFullyConnectPayloadBuilder.AddInteger(nEntityIndex);
		m_HookManager.Emit("ClientFullyConnect", ClientFullyConnectPayloadBuilder.Build());
	}

	void Application::ConVarChanged(char const* const pszName, std::string const& strOldValue) {
		if (!m_bLoaded || m_bPaused || !pszName || !*pszName) {
			return;
		}

		ListenerPayloadBuilder PayloadBuilder {};
		PayloadBuilder.AddString(pszName);
		PayloadBuilder.AddString(strOldValue);
		m_HookManager.Emit("ConVarChanged", PayloadBuilder.Build());
	}

	void Application::EdictAllocated(const int nEdictIndex) {
		if (!m_bLoaded || m_bPaused || !m_Runtime.HasEventCallbacks("EdictAllocated")) {
			return;
		}

		ListenerPayloadBuilder EdictAllocatedPayloadBuilder {};
		EdictAllocatedPayloadBuilder.AddInteger(nEdictIndex);
		m_HookManager.Emit("EdictAllocated", EdictAllocatedPayloadBuilder.Build());
	}

	void Application::EdictFreed(void const* const pEdict) {
		if (!m_bLoaded || m_bPaused || !m_Runtime.HasEventCallbacks("EdictFreed")) {
			return;
		}

		ListenerPayloadBuilder EdictFreedPayloadBuilder {};
		EdictFreedPayloadBuilder.AddAddress(pEdict);
		m_HookManager.Emit("EdictFreed", EdictFreedPayloadBuilder.Build());
	}

	void Application::NetworkIDValidated(char const* const pszUserName, char const* const pszNetworkID) {
		if (!m_bLoaded || m_bPaused) {
			return;
		}

		ListenerPayloadBuilder NetworkIDValidatedPayloadBuilder {};
		NetworkIDValidatedPayloadBuilder.AddString(pszUserName ? pszUserName : "");
		NetworkIDValidatedPayloadBuilder.AddString(pszNetworkID ? pszNetworkID : "");
		m_HookManager.Emit("NetworkIDValidated", NetworkIDValidatedPayloadBuilder.Build());
	}

	void Application::QueryCVarValueFinished(const int nQueryCookie, const int nEntityIndex, const int nQueryStatus, char const* const pszCVarName, char const* const pszCVarValue) {
		if (!m_bLoaded || m_bPaused) {
			return;
		}

		ListenerPayloadBuilder QueryCVarValueFinishedPayloadBuilder {};
		QueryCVarValueFinishedPayloadBuilder.AddInteger(nQueryCookie);
		QueryCVarValueFinishedPayloadBuilder.AddInteger(nEntityIndex);
		QueryCVarValueFinishedPayloadBuilder.AddInteger(nQueryStatus);
		QueryCVarValueFinishedPayloadBuilder.AddString(pszCVarName ? pszCVarName : "");
		QueryCVarValueFinishedPayloadBuilder.AddString(pszCVarValue ? pszCVarValue : "");
		m_HookManager.Emit("QueryCVarValueFinished", QueryCVarValueFinishedPayloadBuilder.Build());
	}

	void Application::SetServerOutputHookEnabled(const bool bEnabled) {
		if (m_bServerOutputHooked == bEnabled) {
			return;
		}

#if SOURCEJS_HAS_TIER0_LOGGING
		ServerOutputLoggingFunctions const& ServerOutputLoggingFunctionSet = GetServerOutputLoggingFunctions();
		if (!ServerOutputLoggingFunctionSet.IsValid()) {
			m_bServerOutputHooked = false;
			return;
		}

		g_ServerOutputLoggingListener.SetEnabled(bEnabled);
		m_bServerOutputHooked = bEnabled;
#else
		m_bServerOutputHooked = false;
#endif
#undef SOURCEJS_HAS_TIER0_LOGGING
	}

	bool Application::EmitServerOutput(const int nSeverity, char const* const pszMessage) {
		constexpr int kDefaultResult = 1;
		constexpr int kBlockResult = 0;

		if (!m_bLoaded || !m_Runtime.IsInitialized()) {
			return false;
		}

		ListenerPayloadBuilder ServerOutputPayloadBuilder {};
		ServerOutputPayloadBuilder.AddInteger(nSeverity);
		ServerOutputPayloadBuilder.AddString(pszMessage ? pszMessage : "");

		return m_Runtime.EmitEventResult("ServerOutput", ServerOutputPayloadBuilder.Build(), kDefaultResult, kBlockResult) == kBlockResult;
	}

	bool Application::IsLoaded() const noexcept {
		return m_bLoaded;
	}

	CommandDispatcher& Application::GetCommandDispatcher() noexcept {
		return m_CommandDispatcher;
	}

	EngineInterfaces& Application::GetEngineInterfaces() noexcept {
		return m_EngineInterfaces;
	}

	ExtensionManager& Application::GetExtensionManager() noexcept {
		return m_ExtensionManager;
	}

	HookManager& Application::GetHookManager() noexcept {
		return m_HookManager;
	}

	MemoryHookManager& Application::GetMemoryHookManager() noexcept {
		return m_MemoryHookManager;
	}

	MCPServer& Application::GetMCPServer() noexcept {
		return m_MCPServer;
	}

	ModuleRegistry& Application::GetModuleRegistry() noexcept {
		return m_ModuleRegistry;
	}

	PluginManager& Application::GetPluginManager() noexcept {
		return m_PluginManager;
	}

	RuntimePaths& Application::GetRuntimePaths() noexcept {
		return m_RuntimePaths;
	}

	V8Runtime& Application::GetRuntime() noexcept {
		return m_Runtime;
	}
} // namespace SourceJS
