#include "sourcejs/Log.h"

// General
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#define SOURCEJS_DEFINED_WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#define SOURCEJS_DEFINED_NOMINMAX
#endif
#include <Windows.h>
#if defined(SOURCEJS_DEFINED_NOMINMAX)
#undef NOMINMAX
#undef SOURCEJS_DEFINED_NOMINMAX
#endif
#if defined(SOURCEJS_DEFINED_WIN32_LEAN_AND_MEAN)
#undef WIN32_LEAN_AND_MEAN
#undef SOURCEJS_DEFINED_WIN32_LEAN_AND_MEAN
#endif
#else
#include <dlfcn.h>
#endif
#include "eiface.h"
#if __has_include("game/server/iplayerinfo.h")
#include "game/server/iplayerinfo.h"
#elif __has_include("dlls/iplayerinfo.h")
#include "dlls/iplayerinfo.h"
#else
#include "iplayerinfo.h"
#endif
#include "icvar.h"

// C
#if defined(_WIN32)
#include <share.h>
#endif

// C++
#include <cerrno>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <ctime>

// STL
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

// Project
#include "sourcejs/Application.h"
#include "sourcejs/RuntimePaths.h"

// ================================================================
// Log
// ================================================================

namespace SourceJS {

	namespace {

		using fnSourceSpew = void(*)(char const* const pszFormat, ...);

		enum class LogDestination {
			Standard = 0,
			ServerConsole,
			JavaScriptException,
		};

		constexpr std::size_t kLogBufferSize = 2048;
		constexpr std::size_t kErrorBufferSize = 128;
		constexpr std::size_t kTimestampSize = 32;
		constexpr std::size_t kUTCTimestampLength = 20;
		constexpr std::size_t kUTCDateLength = 10;
		constexpr char kInfoLogPrefix[] = "[SourceJS] [INFO] ";
		constexpr char kWarningLogPrefix[] = "[SourceJS] [WARNING] ";
		constexpr char kErrorLogPrefix[] = "[SourceJS] [ERROR] ";

		thread_local int g_nConsoleLogClientIndex = 0;

		// The file, directory, and rotation date share this lock.
		std::mutex g_FileLogMutex;
		std::FILE* g_pLogFile = nullptr;

		std::filesystem::path& GetFileLogDirectory() {
			static std::filesystem::path s_PathDirectory {};
			return s_PathDirectory;
		}

		std::string& GetFileLogAttemptDate() {
			static std::string s_strDate {};
			return s_strDate;
		}

#if defined(_WIN32)
		fnSourceSpew ResolveWindowsSourceSpew(HMODULE const hModule, char const* const pszFunctionName) noexcept {
			if (!hModule || !pszFunctionName) {
				return nullptr;
			}

			fnSourceSpew const ResolvedSpew = reinterpret_cast<fnSourceSpew>(GetProcAddress(hModule, pszFunctionName));
			if (ResolvedSpew) {
				return ResolvedSpew;
			}

			char const* pszDecoratedName = nullptr;
			if (std::strcmp(pszFunctionName, "ConMsg") == 0) {
#if defined(_WIN64)
				pszDecoratedName = "?ConMsg@@YAXPEBDZZ";
#else
				pszDecoratedName = "?ConMsg@@YAXPBDZZ";
#endif
			} else if (std::strcmp(pszFunctionName, "Msg") == 0) {
#if defined(_WIN64)
				pszDecoratedName = "?Msg@@YAXPEBDZZ";
#else
				pszDecoratedName = "?Msg@@YAXPBDZZ";
#endif
			} else if (std::strcmp(pszFunctionName, "Warning") == 0) {
#if defined(_WIN64)
				pszDecoratedName = "?Warning@@YAXPEBDZZ";
#else
				pszDecoratedName = "?Warning@@YAXPBDZZ";
#endif
			}

			return pszDecoratedName ? reinterpret_cast<fnSourceSpew>(GetProcAddress(hModule, pszDecoratedName)) : nullptr;
		}
#else
		fnSourceSpew ResolveLinuxSourceSpew(char const* const pszFunctionName) noexcept {
			if (!pszFunctionName) {
				return nullptr;
			}

			fnSourceSpew const ResolvedSpew = reinterpret_cast<fnSourceSpew>(dlsym(RTLD_DEFAULT, pszFunctionName));
			if (ResolvedSpew) {
				return ResolvedSpew;
			}

			char const* pszMangledName = nullptr;
			if (std::strcmp(pszFunctionName, "ConMsg") == 0) {
				pszMangledName = "_Z6ConMsgPKcz";
			} else if (std::strcmp(pszFunctionName, "Msg") == 0) {
				pszMangledName = "_Z3MsgPKcz";
			} else if (std::strcmp(pszFunctionName, "Warning") == 0) {
				pszMangledName = "_Z7WarningPKcz";
			}

			return pszMangledName ? reinterpret_cast<fnSourceSpew>(dlsym(RTLD_DEFAULT, pszMangledName)) : nullptr;
		}
#endif

		fnSourceSpew ResolveSourceSpew(char const* const pszFunctionName) noexcept {
			if (!pszFunctionName) {
				return nullptr;
			}

#if defined(_WIN32)
			HMODULE const hModule = GetModuleHandleA("tier0.dll");

			return hModule ? ResolveWindowsSourceSpew(hModule, pszFunctionName) : nullptr;
#else
			return ResolveLinuxSourceSpew(pszFunctionName);
#endif
		}

		bool WriteSourceSpew(char const* const pszFunctionName, char const* const pszLine) noexcept {
			if (!pszFunctionName || !pszLine) {
				return false;
			}

			fnSourceSpew const Spew = ResolveSourceSpew(pszFunctionName);
			if (!Spew) {
				return false;
			}

			Spew("%s", pszLine);

			return true;
		}

		bool WriteEngineLog(char const* const pszLine) noexcept {
			if (!pszLine) {
				return false;
			}

			auto* const pEngine = g_Application.GetEngineInterfaces().GetEngine();
			if (!pEngine) {
				return false;
			}

			pEngine->LogPrint(pszLine);

			return true;
		}

		template <typename TCVar>
		bool WriteCVarConsolePrint(TCVar* const pCVar, char const* const pszLine) noexcept {
			if (!pCVar || !pszLine) {
				return false;
			}

			if constexpr (requires(TCVar* const pCVarInterface) { pCVarInterface->ConsolePrintf("%s", pszLine); }) {
				pCVar->ConsolePrintf("%s", pszLine);
				return true;
			} else {
				return false;
			}
		}

		bool WriteConsolePrint(char const* const pszLine) noexcept {
			if (!pszLine) {
				return false;
			}

			auto* const pCVar = g_Application.GetEngineInterfaces().GetCVar();
			if (!pCVar) {
				return false;
			}

			return WriteCVarConsolePrint(pCVar, pszLine);
		}

		bool WriteClientConsolePrint(char const* const pszLine) noexcept {
			if (!pszLine || (g_nConsoleLogClientIndex <= 0)) {
				return false;
			}

			EngineInterfaces& EngineInterfacesInstance = g_Application.GetEngineInterfaces();
			auto* const pEngine = EngineInterfacesInstance.GetEngine();
			auto* const pClientEdict = EngineInterfacesInstance.GetEdict(g_nConsoleLogClientIndex);
			if (!pEngine || !pClientEdict || pClientEdict->IsFree()) {
				return false;
			}

			auto* const pPlayerInformationManager = EngineInterfacesInstance.GetPlayerInformationManager();
			auto* const pPlayerInformation = pPlayerInformationManager ? pPlayerInformationManager->GetPlayerInfo(pClientEdict) : nullptr;
			if (!pPlayerInformation || !pPlayerInformation->IsConnected() || pPlayerInformation->IsFakeClient()) {
				return false;
			}

			pEngine->ClientPrintf(pClientEdict, pszLine);

			return true;
		}

		void WriteFallback(std::FILE* const pOutputFile, char const* const pszPrefix, char const* const pszMessage) noexcept {
			if (!pOutputFile || !pszPrefix) {
				return;
			}

			std::fprintf(pOutputFile, "%s%s\n", pszPrefix, pszMessage ? pszMessage : "");
			// Last-resort best-effort sink: no further reliable destination exists for a write/flush failure.
			std::fflush(pOutputFile);
		}

		bool FormatUTCTimestamp(char (&szTimestampOut)[kTimestampSize]) noexcept {
			const std::time_t nNow = std::time(nullptr);
			if (nNow == static_cast<std::time_t>(-1)) {
				return false;
			}

			std::tm UTCCalendarTime {};
#if defined(_WIN32)
			const bool bTimestampReady = gmtime_s(&UTCCalendarTime, &nNow) == 0;
#else
			const bool bTimestampReady = gmtime_r(&nNow, &UTCCalendarTime) != nullptr;
#endif
			return bTimestampReady && (std::strftime(szTimestampOut, sizeof(szTimestampOut), "%Y-%m-%dT%H:%M:%SZ", &UTCCalendarTime) == kUTCTimestampLength);
		}

		std::filesystem::path GetDailyLogPath(std::filesystem::path const& PathDirectory, std::string_view const strvDate, char const* const pszPrefix = "SourceJS-") {
			return PathDirectory / (pszPrefix + std::string(strvDate) + ".log");
		}

		std::FILE* OpenAppendFile(std::filesystem::path const& Path) noexcept {
#if defined(_WIN32)
			// Diagnostics can be read while the server is still appending.
			return _wfsopen(Path.c_str(), L"ab", _SH_DENYNO);
#else
			return std::fopen(Path.c_str(), "ab");
#endif
		}

		void CloseFileLogLocked() noexcept {
			if (g_pLogFile) {
				std::fclose(g_pLogFile);
				g_pLogFile = nullptr;
			}
		}

		int OpenDailyFileLocked(std::filesystem::path const& Path, std::string_view const strvDate) {
			// Do not retry a failed open on every log message; the next UTC date can recover.
			GetFileLogAttemptDate().assign(strvDate);

			std::FILE* const pFile = OpenAppendFile(Path);
			if (!pFile) {
				const int nError = errno;
				return nError ? nError : EIO;
			}

			std::unique_ptr<std::FILE, int(*)(std::FILE*)> File(pFile, std::fclose);
			CloseFileLogLocked();
			g_pLogFile = File.release();

			return 0;
		}

		int WriteJavaScriptExceptionFile(std::filesystem::path const& PathDirectory, char const* const pszTimestamp, char const* const pszLine) {
			std::string_view const strvDate(pszTimestamp, kUTCDateLength);
			std::filesystem::path const Path = GetDailyLogPath(PathDirectory, strvDate, "SourceJS-JavaScriptExceptions-");
			std::FILE* const pFile = OpenAppendFile(Path);
			if (!pFile) {
				const int nError = errno;
				return nError ? nError : EIO;
			}

			const int nWriteResult = std::fprintf(pFile, "[%s] %s", pszTimestamp, pszLine);
			const int nWriteError = (nWriteResult < 0) ? errno : 0;
			if (std::fclose(pFile) != 0) {
				const int nCloseError = errno;
				return nWriteError ? nWriteError : (nCloseError ? nCloseError : EIO);
			}

			return (nWriteResult < 0) ? (nWriteError ? nWriteError : EIO) : 0;
		}

		int WriteFileRecord(char const* const pszLine, const bool bJavaScriptException, int& nExceptionErrorOut) noexcept try {
			// Protect file state and I/O. Engine sinks run outside this lock.
			std::lock_guard<std::mutex> Lock(g_FileLogMutex);
			if (GetFileLogDirectory().empty()) {
				return 0;
			}

			char szTimestamp[kTimestampSize] {};
			const bool bTimestampReady = FormatUTCTimestamp(szTimestamp);
			if (bJavaScriptException) {
				try {
					nExceptionErrorOut = bTimestampReady ? WriteJavaScriptExceptionFile(GetFileLogDirectory(), szTimestamp, pszLine) : EIO;
				} catch (...) {
					nExceptionErrorOut = EIO;
				}
			}

			if (bTimestampReady) {
				std::string_view const strvDate(szTimestamp, kUTCDateLength);
				if (strvDate != GetFileLogAttemptDate()) {
					const int nError = OpenDailyFileLocked(GetDailyLogPath(GetFileLogDirectory(), strvDate), strvDate);
					if (nError != 0) {
						CloseFileLogLocked();
						return nError;
					}
				}
			}

			if (!g_pLogFile) {
				return 0;
			}

			if ((std::fprintf(g_pLogFile, "[%s] %s", bTimestampReady ? szTimestamp : "Time unavailable", pszLine) >= 0) && (std::fflush(g_pLogFile) == 0)) {
				return 0;
			}

			const int nError = errno;
			CloseFileLogLocked();

			return nError ? nError : EIO;
		} catch (...) {
			return EIO;
		}

		void WriteLog(std::FILE* const pOutputFile, char const* const pszSpewFunction, char const* const pszPrefix, char const* const pszMessage, const LogDestination Destination) noexcept {
			if (!pOutputFile || !pszSpewFunction || !pszPrefix) {
				return;
			}

			std::string strLine {};
			try {
				strLine = pszPrefix;
				strLine += pszMessage ? pszMessage : "";
				strLine += '\n';
			} catch (...) {
				// Preserve the complete record even when constructing an engine-compatible line cannot allocate.
				WriteFallback(pOutputFile, pszPrefix, pszMessage);
				return;
			}

			if (Destination != LogDestination::ServerConsole) {
				int nExceptionFileError = 0;
				const int nFileError = WriteFileRecord(strLine.c_str(), Destination == LogDestination::JavaScriptException, nExceptionFileError);
				if (nFileError != 0) {
					std::fprintf(stderr, "%sWriteFileLog failed Error=0x%08X\n", kWarningLogPrefix, static_cast<unsigned int>(nFileError));
					std::fflush(stderr);
				}

				if (nExceptionFileError != 0) {
					std::fprintf(stderr, "%sWriteJavaScriptExceptionLog failed Error=0x%08X\n", kWarningLogPrefix, static_cast<unsigned int>(nExceptionFileError));
					std::fflush(stderr);
				}
			}

			if (Destination == LogDestination::JavaScriptException) {
				// Temporarily terminate each console line in place so splitting cannot allocate.
				char* const pszLogLine = strLine.data();
				std::size_t unOffset = 0;
				while (unOffset < strLine.size()) {
					const std::size_t unLineBreak = strLine.find('\n', unOffset);
					const std::size_t unNext = (unLineBreak == std::string::npos) ? strLine.size() : (unLineBreak + 1);
					const char chNext = pszLogLine[unNext];
					pszLogLine[unNext] = '\0';

					char const* const pszLinePart = pszLogLine + unOffset;
					if (!WriteSourceSpew(pszSpewFunction, pszLinePart) && !WriteConsolePrint(pszLinePart) && !WriteEngineLog(pszLinePart)) {
						std::fputs(pszLinePart, pOutputFile);
						std::fflush(pOutputFile);
					}

					pszLogLine[unNext] = chNext;
					unOffset = unNext;
				}

				return;
			}

			if (Destination == LogDestination::Standard) {
				WriteClientConsolePrint(strLine.c_str());
			}

			if (!WriteSourceSpew(pszSpewFunction, strLine.c_str()) && !WriteConsolePrint(strLine.c_str()) && !WriteEngineLog(strLine.c_str())) {
				WriteFallback(pOutputFile, pszPrefix, pszMessage);
			}
		}

		void WriteFormattingFailure(const int nError, const LogDestination Destination) noexcept {
			const LogDestination ErrorDestination = (Destination == LogDestination::ServerConsole) ? LogDestination::ServerConsole : LogDestination::Standard;
			char szErrorMessage[kErrorBufferSize] {};
			const int nErrorLength = std::snprintf(szErrorMessage, sizeof(szErrorMessage), "FormatLogMessage failed Error=0x%08X", static_cast<unsigned int>(nError));
			if ((nErrorLength < 0) || (static_cast<std::size_t>(nErrorLength) >= sizeof(szErrorMessage))) {
				WriteLog(stderr, "Warning", kErrorLogPrefix, "FormatLogMessage failed.", ErrorDestination);
				return;
			}

			WriteLog(stderr, "Warning", kErrorLogPrefix, szErrorMessage, ErrorDestination);
		}

		int FormatLogMessage(char* const pchBufferOut, const std::size_t unBufferSize, char const* const pszFormat, std::va_list ArgumentList, int& nErrorOut) noexcept {
			std::va_list FormatArguments;
			va_copy(FormatArguments, ArgumentList);
			const int nFormattedLength = std::vsnprintf(pchBufferOut, unBufferSize, pszFormat, FormatArguments);
			nErrorOut = (nFormattedLength < 0) ? errno : 0;
			va_end(FormatArguments);

			return nFormattedLength;
		}

		void WriteFormattedLog(std::FILE* const pOutputFile, char const* const pszSpewFunction, char const* const pszPrefix, char const* const pszFormat, std::va_list ArgumentList, const LogDestination Destination = LogDestination::Standard) noexcept {
			if (!pszFormat) {
				WriteLog(pOutputFile, pszSpewFunction, pszPrefix, "", Destination);
				return;
			}

			char szBuffer[kLogBufferSize] {};
			int nFormatError = 0;
			const int nFormattedLength = FormatLogMessage(szBuffer, sizeof(szBuffer), pszFormat, ArgumentList, nFormatError);
			if (nFormattedLength < 0) {
				WriteFormattingFailure(nFormatError, Destination);
				return;
			}

			if (static_cast<std::size_t>(nFormattedLength) < sizeof(szBuffer)) {
				if (std::memchr(szBuffer, '\0', static_cast<std::size_t>(nFormattedLength))) {
					WriteFormattingFailure(EILSEQ, Destination);
					return;
				}

				WriteLog(pOutputFile, pszSpewFunction, pszPrefix, szBuffer, Destination);
				return;
			}

			try {
				// vsnprintf returns an int; its nonnegative length plus the terminator fits size_t on supported x86/x64 targets.
				std::vector<char> vecBuffer(static_cast<std::size_t>(nFormattedLength) + 1);
				const int nFullLength = FormatLogMessage(vecBuffer.data(), vecBuffer.size(), pszFormat, ArgumentList, nFormatError);
				if (nFullLength < 0) {
					WriteFormattingFailure(nFormatError, Destination);
					return;
				}

				if (static_cast<std::size_t>(nFullLength) >= vecBuffer.size()) {
					WriteFormattingFailure(ERANGE, Destination);
					return;
				}

				if (std::memchr(vecBuffer.data(), '\0', static_cast<std::size_t>(nFullLength))) {
					WriteFormattingFailure(EILSEQ, Destination);
					return;
				}

				WriteLog(pOutputFile, pszSpewFunction, pszPrefix, vecBuffer.data(), Destination);
			} catch (...) {
				// Allocation/extent failures cannot escape this logger's noexcept boundary or report a truncated success.
				WriteFormattingFailure(ENOMEM, Destination);
			}
		}
	} // namespace

	ClientConsoleLogScope::ClientConsoleLogScope(const int nClientIndex) noexcept {
		m_nPreviousClientIndex = g_nConsoleLogClientIndex;
		g_nConsoleLogClientIndex = (nClientIndex > 0) ? nClientIndex : 0;
	}

	ClientConsoleLogScope::~ClientConsoleLogScope() noexcept {
		g_nConsoleLogClientIndex = m_nPreviousClientIndex;
	}

	void ShutdownFileLog() noexcept try {
		std::lock_guard<std::mutex> Lock(g_FileLogMutex);
		CloseFileLogLocked();
		GetFileLogDirectory().clear();
		GetFileLogAttemptDate().clear();
	} catch (...) {
		WriteFallback(stderr, kWarningLogPrefix, "CloseFileLog failed.");
	}

	void InitializeFileLog(std::filesystem::path const& PathAddonRoot) noexcept try {
		ShutdownFileLog();

		char szTimestamp[kTimestampSize] {};
		if (!FormatUTCTimestamp(szTimestamp)) {
			LogWarning("InitializeFileLog failed: UTC date is unavailable.");
			return;
		}

		std::filesystem::path const PathDirectory = PathAddonRoot / "logs";
		std::error_code DirectoryError {};
		std::filesystem::create_directories(PathDirectory, DirectoryError);
		if (DirectoryError) {
			std::string const strDirectoryPath = EncodePathAsUTF8(PathDirectory);
			LogWarning("CreateFileLogDirectory failed Path=\"%s\" Error=0x%08X", strDirectoryPath.c_str(), static_cast<unsigned int>(DirectoryError.value()));
			return;
		}

		std::string_view const strvDate(szTimestamp, kUTCDateLength);
		std::filesystem::path const Path = GetDailyLogPath(PathDirectory, strvDate);
		std::string const strPath = EncodePathAsUTF8(Path);
		int nError = 0;
		{
			std::lock_guard<std::mutex> Lock(g_FileLogMutex);
			GetFileLogDirectory() = PathDirectory;
			nError = OpenDailyFileLocked(Path, strvDate);
		}

		if (nError != 0) {
			LogWarning("OpenFileLog failed Path=\"%s\" Error=0x%08X", strPath.c_str(), static_cast<unsigned int>(nError));
			return;
		}

		LogInfo("File log opened Path=\"%s\"", strPath.c_str());
	} catch (...) {
		LogWarning("File log initialization failed.");
	}

	void PrintServerConsole(char const* const pszFormat, ...) noexcept {
		std::va_list ArgumentList;
		va_start(ArgumentList, pszFormat);
		WriteFormattedLog(stdout, "ConMsg", kInfoLogPrefix, pszFormat, ArgumentList, LogDestination::ServerConsole);
		va_end(ArgumentList);
	}

	void LogInfo(char const* const pszFormat, ...) noexcept {
		std::va_list ArgumentList;
		va_start(ArgumentList, pszFormat);
		WriteFormattedLog(stdout, "ConMsg", kInfoLogPrefix, pszFormat, ArgumentList);
		va_end(ArgumentList);
	}

	void LogWarning(char const* const pszFormat, ...) noexcept {
		std::va_list ArgumentList;
		va_start(ArgumentList, pszFormat);
		WriteFormattedLog(stderr, "Warning", kWarningLogPrefix, pszFormat, ArgumentList);
		va_end(ArgumentList);
	}

	void LogError(char const* const pszFormat, ...) noexcept {
		std::va_list ArgumentList;
		va_start(ArgumentList, pszFormat);
		WriteFormattedLog(stderr, "Warning", kErrorLogPrefix, pszFormat, ArgumentList);
		va_end(ArgumentList);
	}

	void LogJavaScriptException(char const* const pszFormat, ...) noexcept {
		std::va_list ArgumentList;
		va_start(ArgumentList, pszFormat);
		WriteFormattedLog(stderr, "Warning", kErrorLogPrefix, pszFormat, ArgumentList, LogDestination::JavaScriptException);
		va_end(ArgumentList);
	}
} // namespace SourceJS
