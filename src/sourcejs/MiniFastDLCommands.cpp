#include "sourcejs/MiniFastDL.h"

// General
#if defined(ENGINE_LEFT4DEAD)
// The SDK's inline allocator and console methods require this include order.
#include "tier0/commonmacros.h"
#include "tier0/memalloc.h"
#endif
#include "icvar.h"
#include "tier1/convar.h"

// C++
#include <cstring>
#include <utility>

// STL
#include <atomic>
#include <charconv>
#include <memory>
#include <string_view>
#include <thread>

// Third-party
#include <curl/curl.h>

// Project
#include "sourcejs/Application.h"
#include "sourcejs/Log.h"
#include "sourcejs/modules/ModuleBindings.h"

namespace SourceJS {

	namespace {

		constexpr std::uint16_t kDefaultMiniFastDLPort = 8298;
		constexpr char kDownloadURLName[] = "sv_downloadurl";

		constexpr std::string_view kUnspecifiedIPv4 = "0.0.0.0";
		constexpr char kPublicIPEndpoint[] = "https://api.ipify.org/";
		constexpr std::size_t kMaximumIPResponseBytes = 64;
		constexpr long kPublicIPTimeoutMilliseconds = 3'000;

		// The command thread owns the lookup thread and joins it before consuming its result.
		struct DownloadCommandState {
			DownloadCommandState() noexcept;
			~DownloadCommandState() noexcept;

			void CancelPublicLookup() noexcept;

			std::string m_strBindAddress;
			std::string m_strPublishedURL;
			std::string m_strPreviousURL;
			std::string m_strPublicResult;
			std::thread m_PublicLookup;
			std::atomic<bool> m_bCancelPublicLookup;
			std::atomic<bool> m_bPublicLookupComplete;
			std::uint16_t m_unPort;
			bool m_bBzip2;
			bool m_bUsePublicAddress;
			bool m_bWritingURL;
		};

		DownloadCommandState::DownloadCommandState() noexcept {
			m_unPort = kDefaultMiniFastDLPort;
			m_bBzip2 = false;
			m_bUsePublicAddress = false;
			m_bWritingURL = false;
		}

		DownloadCommandState::~DownloadCommandState() noexcept {
			CancelPublicLookup();
		}

		void DownloadCommandState::CancelPublicLookup() noexcept {
			if (!m_PublicLookup.joinable()) {
				return;
			}

			m_bCancelPublicLookup.store(true);
			m_PublicLookup.join();
		}

		DownloadCommandState& GetCommandState() noexcept {
			static DownloadCommandState s_State {};

			return s_State;
		}

		ConVar* FindMiniFastDLConVar(char const* const pszName) {
			auto* const pCVar = g_Application.GetEngineInterfaces().GetCVar();

			return pCVar ? pCVar->FindVar(pszName) : nullptr;
		}

		bool IsIPv4(std::string_view strvAddress) noexcept {
			constexpr std::size_t kComponentCount = 4;
			constexpr std::size_t kMaximumComponentDigits = 3;
			constexpr unsigned int kMaximumComponentValue = 255;

			for (std::size_t unComponentIndex = 0; unComponentIndex < kComponentCount; ++unComponentIndex) {
				const std::size_t unSeparator = strvAddress.find('.');
				if ((unSeparator == std::string_view::npos) != (unComponentIndex == (kComponentCount - 1))) {
					return false;
				}

				std::string_view const strvComponent = strvAddress.substr(0, unSeparator);
				if (strvComponent.empty() || (strvComponent.size() > kMaximumComponentDigits) || ((strvComponent.size() > 1) && (strvComponent.front() == '0'))) {
					return false;
				}

				char const* const pchEnd = strvComponent.data() + strvComponent.size();
				unsigned int unValue = 0;
				const std::from_chars_result Result = std::from_chars(strvComponent.data(), pchEnd, unValue);
				if ((Result.ec != std::errc {}) || (Result.ptr != pchEnd) || (unValue > kMaximumComponentValue)) {
					return false;
				}

				if (unSeparator != std::string_view::npos) {
					strvAddress.remove_prefix(unSeparator + 1);
				}
			}

			return true;
		}

		std::string ResolveGameAddress() {
			constexpr unsigned int kComponentBits = 8;
			constexpr std::uint32_t kComponentMask = 0xFF;

			auto* const pBind = FindMiniFastDLConVar("ip");
			char const* const pszBind = pBind ? pBind->GetString() : nullptr;
			std::string_view const strvBind = pszBind ? pszBind : "";
			if (IsIPv4(strvBind) && (strvBind != kUnspecifiedIPv4)) {
				return std::string(strvBind);
			}

			if (!strvBind.empty() && (strvBind != "localhost") && (strvBind != kUnspecifiedIPv4)) {
				return {};
			}

			auto* const pHostIP = FindMiniFastDLConVar("hostip");
			const std::uint32_t unAddress = pHostIP ? static_cast<std::uint32_t>(pHostIP->GetInt()) : 0;
			if (unAddress == 0) {
				return {};
			}

			return std::to_string(unAddress >> (3 * kComponentBits)) + "." + std::to_string((unAddress >> (2 * kComponentBits)) & kComponentMask) + "." +
				std::to_string((unAddress >> kComponentBits) & kComponentMask) + "." + std::to_string(unAddress & kComponentMask);
		}

		std::size_t ReceivePublicIP(char* const pchBytes, const std::size_t unElementSize, const std::size_t unElementCount, void* const pData) noexcept {
			if (!pchBytes || !pData || (unElementSize != 1)) {
				return 0;
			}

			std::string& strResponse = *static_cast<std::string*>(pData);
			if ((strResponse.size() > kMaximumIPResponseBytes) || (unElementCount > (kMaximumIPResponseBytes - strResponse.size()))) {
				return 0;
			}

			try {
				strResponse.append(pchBytes, unElementCount);

				return unElementCount;
			} catch (...) {
				return 0;
			}
		}

		int CheckPublicIPCancellation(void* const pData, curl_off_t, curl_off_t, curl_off_t, curl_off_t) noexcept {
			return static_cast<std::atomic<bool> const*>(pData)->load() ? 1 : 0;
		}

		std::string ResolvePublicAddress(std::atomic<bool>& bCancel) {
			constexpr long kDisableSignals = 1;
			constexpr long kEnableProgress = 0;
			constexpr long kHTTPStatusOK = 200;

			std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> pRequest(curl_easy_init(), curl_easy_cleanup);
			if (!pRequest) {
				return {};
			}

			std::string strResponse {};
			if ((curl_easy_setopt(pRequest.get(), CURLOPT_URL, kPublicIPEndpoint) != CURLE_OK) ||
				(curl_easy_setopt(pRequest.get(), CURLOPT_PROTOCOLS_STR, "https") != CURLE_OK) ||
				(curl_easy_setopt(pRequest.get(), CURLOPT_NOSIGNAL, kDisableSignals) != CURLE_OK) ||
				(curl_easy_setopt(pRequest.get(), CURLOPT_IPRESOLVE, CURL_IPRESOLVE_V4) != CURLE_OK) ||
				(curl_easy_setopt(pRequest.get(), CURLOPT_TIMEOUT_MS, kPublicIPTimeoutMilliseconds) != CURLE_OK) ||
				(curl_easy_setopt(pRequest.get(), CURLOPT_CONNECTTIMEOUT_MS, kPublicIPTimeoutMilliseconds) != CURLE_OK) ||
				(curl_easy_setopt(pRequest.get(), CURLOPT_WRITEFUNCTION, ReceivePublicIP) != CURLE_OK) ||
				(curl_easy_setopt(pRequest.get(), CURLOPT_WRITEDATA, static_cast<void*>(&strResponse)) != CURLE_OK) ||
				(curl_easy_setopt(pRequest.get(), CURLOPT_NOPROGRESS, kEnableProgress) != CURLE_OK) ||
				(curl_easy_setopt(pRequest.get(), CURLOPT_XFERINFOFUNCTION, CheckPublicIPCancellation) != CURLE_OK) ||
				(curl_easy_setopt(pRequest.get(), CURLOPT_XFERINFODATA, static_cast<void*>(&bCancel)) != CURLE_OK)) {
				return {};
			}

			if (curl_easy_perform(pRequest.get()) != CURLE_OK) {
				return {};
			}

			long nResponseCode = 0;
			if ((curl_easy_getinfo(pRequest.get(), CURLINFO_RESPONSE_CODE, &nResponseCode) != CURLE_OK) || (nResponseCode != kHTTPStatusOK)) {
				return {};
			}

			const std::size_t unLastCharacter = strResponse.find_last_not_of(" \t\r\n");
			if (unLastCharacter == std::string::npos) {
				return {};
			}

			strResponse.resize(unLastCharacter + 1);

			if (!IsIPv4(strResponse) || (strResponse == kUnspecifiedIPv4) || strResponse.starts_with("127.")) {
				return {};
			}

			return strResponse;
		}

		void PrintMiniFastDLUsage() {
			PrintServerConsole("  sjs minifastdl");
			PrintServerConsole("  sjs minifastdl status");
			PrintServerConsole("  sjs minifastdl enable [--enable-bz2] [--public] [--port <port>]");
			PrintServerConsole("  sjs minifastdl disable");
		}

		void PrintMiniFastDLStatus(DownloadCommandState const& State) {
			if (State.m_PublicLookup.joinable()) {
				PrintServerConsole("MiniFastDL is resolving the public IPv4 address.");
				return;
			}

			if (State.m_strPublishedURL.empty()) {
				PrintServerConsole("MiniFastDL is disabled.");
				return;
			}

			const std::size_t unAssetCount = GetMiniFastDLAssetPaths().size();
			PrintServerConsole("MiniFastDL is enabled. URL=\"%s\" Bind=\"%s:%u\" Bzip2=%s Public=%s Assets=%zu", State.m_strPublishedURL.c_str(), State.m_strBindAddress.c_str(), static_cast<unsigned int>(State.m_unPort), State.m_bBzip2 ? "yes" : "no", State.m_bUsePublicAddress ? "yes" : "no", unAssetCount);
		}

		bool WriteDownloadURL(DownloadCommandState& State, ConVar& Variable, char const* const pszURL) noexcept {
			// The ConVar change callback can synchronously re-enter the URL restore hook.
			const bool bPreviousWrite = std::exchange(State.m_bWritingURL, true);
			try {
				Variable.SetValue(pszURL);
			} catch (...) {
				State.m_bWritingURL = bPreviousWrite;
				LogWarning("MiniFastDL could not update sv_downloadurl.");
				return false;
			}

			State.m_bWritingURL = bPreviousWrite;

			return true;
		}

		bool EnableWithAddress(DownloadCommandState& State, std::string const& strAddress) {
			auto* const pDownloadURL = FindMiniFastDLConVar(kDownloadURLName);
			if (!pDownloadURL) {
				LogWarning("MiniFastDL could not find sv_downloadurl.");
				return false;
			}

			char const* const pszPrevious = pDownloadURL->GetString();
			std::string strPreviousURL = pszPrevious ? pszPrevious : "";
			std::string strURL = "http://" + strAddress + ":" + std::to_string(State.m_unPort);

			if (!StartMiniFastDLHTTP(State.m_strBindAddress, State.m_unPort, State.m_bBzip2)) {
				LogWarning("MiniFastDL could not listen on Address=\"%s\" Port=%u.", State.m_strBindAddress.c_str(), static_cast<unsigned int>(State.m_unPort));
				return false;
			}

			State.m_strPreviousURL = std::move(strPreviousURL);
			State.m_strPublishedURL = std::move(strURL);

			if (!WriteDownloadURL(State, *pDownloadURL, State.m_strPublishedURL.c_str())) {
				ShutdownMiniFastDL();
				return false;
			}

			PublishMiniFastDLDownloadables();
			PrintMiniFastDLStatus(State);

			return true;
		}

		bool ReadEnableOptions(std::span<std::string const> const spnOptions, bool& bBzip2Out, bool& bPublicOut, std::uint16_t& unPortOut) {
			bool bBzip2 = false;
			bool bPublic = false;
			bool bPortSpecified = false;
			std::uint16_t unPort = kDefaultMiniFastDLPort;

			for (std::size_t unOptionIndex = 0; unOptionIndex < spnOptions.size(); ++unOptionIndex) {
				std::string const& strOption = spnOptions[unOptionIndex];
				if ((strOption == "--enable-bz2") && !bBzip2) {
					bBzip2 = true;
				} else if ((strOption == "--public") && !bPublic) {
					bPublic = true;

				} else if ((strOption == "--port") && !bPortSpecified && ((unOptionIndex + 1) < spnOptions.size())) {
					++unOptionIndex;
					std::string const& strPort = spnOptions[unOptionIndex];
					char const* const pchEnd = strPort.data() + strPort.size();
					const std::from_chars_result Result = std::from_chars(strPort.data(), pchEnd, unPort);
					if ((Result.ec != std::errc {}) || (Result.ptr != pchEnd) || (unPort == 0)) {
						return false;
					}

					bPortSpecified = true;

				} else {
					return false;
				}
			}

			bBzip2Out = bBzip2;
			bPublicOut = bPublic;
			unPortOut = unPort;

			return true;
		}

	} // namespace

	void AdvanceMiniFastDL() {
		DownloadCommandState& State = GetCommandState();
		if (!State.m_PublicLookup.joinable() || !State.m_bPublicLookupComplete.load()) {
			return;
		}

		State.m_PublicLookup.join();
		std::string const strAddress = std::move(State.m_strPublicResult);
		if (strAddress.empty()) {
			LogWarning("MiniFastDL could not resolve a public IPv4 address; sv_downloadurl was not changed.");
			return;
		}

		EnableWithAddress(State, strAddress);
	}

	bool IsMiniFastDLEnabled() noexcept {
		return !GetCommandState().m_strPublishedURL.empty();
	}

	bool RestoreMiniFastDLDownloadURL(char const* const pszName) {
		DownloadCommandState& State = GetCommandState();
		if (!pszName || State.m_bWritingURL || State.m_strPublishedURL.empty() || (std::strcmp(pszName, kDownloadURLName) != 0)) {
			return false;
		}

		auto* const pVariable = FindMiniFastDLConVar(kDownloadURLName);
		char const* const pszCurrentURL = pVariable ? pVariable->GetString() : nullptr;
		if (!pVariable || (pszCurrentURL && (State.m_strPublishedURL == pszCurrentURL))) {
			return false;
		}

		return WriteDownloadURL(State, *pVariable, State.m_strPublishedURL.c_str());
	}

	void ShutdownMiniFastDL() noexcept {
		DownloadCommandState& State = GetCommandState();
		State.CancelPublicLookup();

		if (State.m_strPublishedURL.empty()) {
			return;
		}

		State.m_strPublishedURL.clear();
		auto* const pDownloadURL = FindMiniFastDLConVar(kDownloadURLName);
		if (pDownloadURL) {
			WriteDownloadURL(State, *pDownloadURL, State.m_strPreviousURL.c_str());
		}

		StopMiniFastDLHTTP();
		State.m_strPreviousURL.clear();
	}

	void DispatchMiniFastDLCommand(std::span<std::string const> const spnArguments) {
		if (spnArguments.empty()) {
			PrintMiniFastDLUsage();
			return;
		}

		DownloadCommandState& State = GetCommandState();
		std::string const& strAction = spnArguments.front();
		if ((strAction == "status") && (spnArguments.size() == 1)) {
			AdvanceMiniFastDL();
			PrintMiniFastDLStatus(State);
			return;
		}

		if ((strAction == "disable") && (spnArguments.size() == 1)) {
			const bool bWasEnabled = IsMiniFastDLEnabled();
			ShutdownMiniFastDL();
			PrintServerConsole("MiniFastDL is disabled.");

			if (bWasEnabled) {
				PrintServerConsole("Change the map to remove the plugin files from the current download table.");
			}

			return;
		}

		bool bBzip2 = false;
		bool bPublic = false;
		std::uint16_t unPort = kDefaultMiniFastDLPort;
		if ((strAction != "enable") || !ReadEnableOptions(spnArguments.subspan(1), bBzip2, bPublic, unPort)) {
			PrintMiniFastDLUsage();
			return;
		}

		AdvanceMiniFastDL();

		if (State.m_PublicLookup.joinable() || IsMiniFastDLEnabled()) {
			PrintMiniFastDLStatus(State);
			return;
		}

		std::string strBindAddress = ResolveGameAddress();
		if (strBindAddress.empty()) {
			LogWarning("MiniFastDL could not determine the game server's listening IPv4 address.");
			return;
		}

		if (bPublic && strBindAddress.starts_with("127.")) {
			LogWarning("MiniFastDL cannot expose a public URL while the game server listens on loopback.");
			return;
		}

		State.m_strBindAddress = std::move(strBindAddress);
		State.m_bBzip2 = bBzip2;
		State.m_bUsePublicAddress = bPublic;
		State.m_unPort = unPort;

		if (!bPublic) {
			EnableWithAddress(State, State.m_strBindAddress);
			return;
		}

		// MSVC's stop-token implementation links the address-wait API into the DLL.
		State.m_bCancelPublicLookup.store(false);
		State.m_bPublicLookupComplete.store(false);

		try {
			State.m_PublicLookup = std::thread([&State]() noexcept {
				try {
					State.m_strPublicResult = ResolvePublicAddress(State.m_bCancelPublicLookup);
				} catch (...) {
					State.m_strPublicResult.clear();
				}

				State.m_bPublicLookupComplete.store(true);
			});
		} catch (...) {
			LogWarning("MiniFastDL could not start the public IPv4 lookup; sv_downloadurl was not changed.");
			return;
		}

		PrintMiniFastDLStatus(State);
	}
} // namespace SourceJS
