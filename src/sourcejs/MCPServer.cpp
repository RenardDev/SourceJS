#include "sourcejs/MCPServer.h"

// General
#if defined(_WIN32)
#include <WinSock2.h>
#endif
#include "edict.h"
#include "eiface.h"
#include "filesystem.h"
#if __has_include("game/server/iplayerinfo.h")
#include "game/server/iplayerinfo.h"
#else
#include "dlls/iplayerinfo.h"
#endif
#include "icvar.h"
#include "networkstringtabledefs.h"
#include "toolframework/itoolentity.h"

// C++
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <utility>

// STL
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <memory>
#include <mutex>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

// Third-party
#include <event2/buffer.h>
#include <event2/event.h>
#include <event2/http.h>
#include <event2/thread.h>
#if defined(SOURCEJS_HAS_OPENSSL_JWT)
#include <openssl/evp.h>
#include <openssl/hmac.h>
#endif
#include <rapidjson/document.h>
// Blade's SDK defines schema as a marker in its headers.
#pragma push_macro("schema")
#undef schema
#include <rapidjson/schema.h>
#pragma pop_macro("schema")
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

// Project
#include "sourcejs/Application.h"
#include "sourcejs/EngineInterfaces.h"
#include "sourcejs/Log.h"
#include "sourcejs/MiniFastDL.h"
#include "sourcejs/Profiler.h"
#include "sourcejs/V8Runtime.h"
#include "sourcejs/modules/ModuleBindings.h"

// Garry's Mod mathlib exposes clamp as a macro.
#if defined(clamp)
#undef clamp
#endif

namespace SourceJS {

	namespace {

		enum class EventRetentionClass {
			Default = 0,
			Player,
			Entity,
			Plugin,
			Extension
		};

		constexpr std::uint16_t kDefaultPort = 8310;
		constexpr std::uint16_t kDefaultMiniFastDLPort = 8298;
		constexpr std::size_t kMaximumBodyBytes = 1024 * 1024;
		constexpr std::size_t kDefaultMaximumResponseBytes = 4 * 1024 * 1024;
		constexpr std::size_t kMaximumResponseLimitBytes = 16 * 1024 * 1024;
		constexpr std::size_t kMaximumPendingRequests = 128;
		constexpr int kMaximumHTTPConnections = 256;
		constexpr int kHTTPTimeoutSeconds = 30;
		constexpr char kMCPEndpoint[] = "/mcp";
		constexpr char kProtocolVersion[] = "2025-11-25";
		constexpr std::size_t kDefaultEventRetention = 256;
		constexpr std::size_t kMaximumEventRetention = 4096;
		constexpr std::size_t kDefaultEventSampleRate = 1;
		constexpr std::size_t kMaximumEventSampleRate = 1024;
		constexpr std::uint64_t kMaximumEventDebounceMilliseconds = 60'000;
		constexpr std::size_t kDefaultRateLimitRequests = 120;
		constexpr std::size_t kMaximumRateLimitRequests = 4096;
		constexpr std::uint64_t kDefaultRateLimitWindowSeconds = 60;
		constexpr std::uint64_t kMaximumRateLimitWindowSeconds = 3600;

		std::size_t ReadBoundedUnsignedEnvironment(char const* const pszName, const std::size_t unFallback, const std::size_t unMaximum, const std::size_t unMinimum = 1) noexcept {
			char const* const pszValue = std::getenv(pszName);
			if (!pszValue || !*pszValue) {
				return unFallback;
			}

			char const* pszFirst = pszValue;
			while (std::isspace(static_cast<unsigned char>(*pszFirst))) {
				++pszFirst;
			}

			if (*pszFirst == '-') {
				return unFallback;
			}

			char* pszParseEnd = nullptr;
			errno = 0;
			const unsigned long unValue = std::strtoul(pszValue, &pszParseEnd, 10);
			const int nParseError = errno;
			if ((nParseError != 0) || (pszParseEnd == pszValue) || *pszParseEnd || (unValue < unMinimum) || (unValue > unMaximum)) {
				return unFallback;
			}

			return static_cast<std::size_t>(unValue);
		}

		std::size_t ReadEventRetentionEnvironment(char const* const pszName, const std::size_t unFallback = kDefaultEventRetention) noexcept {
			return ReadBoundedUnsignedEnvironment(pszName, unFallback, kMaximumEventRetention, 0);
		}

		std::size_t ReadEventSampleRateEnvironment() noexcept {
			return ReadBoundedUnsignedEnvironment("SOURCEJS_MCP_EVENT_SAMPLE_RATE", kDefaultEventSampleRate, kMaximumEventSampleRate);
		}

		std::uint64_t ReadEventDebounceEnvironment() noexcept {
			return ReadBoundedUnsignedEnvironment("SOURCEJS_MCP_EVENT_DEBOUNCE_MS", 0, static_cast<std::size_t>(kMaximumEventDebounceMilliseconds), 0);
		}

		EventRetentionClass GetEventRetentionClass(std::string_view strvTopic) noexcept {
			if (strvTopic.starts_with("player.")) {
				return EventRetentionClass::Player;
			}

			if (strvTopic.starts_with("entity.")) {
				return EventRetentionClass::Entity;
			}

			if (strvTopic.starts_with("plugin.")) {
				return EventRetentionClass::Plugin;
			}

			if (strvTopic.starts_with("extension.")) {
				return EventRetentionClass::Extension;
			}

			return EventRetentionClass::Default;
		}

		int GetLibeventThreadInitializationStatus() noexcept {
			static const int s_nStatus = []() {
#if defined(_WIN32)
				return evthread_use_windows_threads();
#else
				return evthread_use_pthreads();
#endif
			}();

			return s_nStatus;
		}

#if defined(_WIN32)
		class SocketInitialization {
		public:
			SocketInitialization() noexcept {
				WSADATA Information {};
				m_bReady = WSAStartup(MAKEWORD(2, 2), &Information) == 0;
			}

			~SocketInitialization() noexcept {
				if (m_bReady) {
					WSACleanup();
				}
			}

			SocketInitialization(SocketInitialization const&) = delete;
			SocketInitialization& operator=(SocketInitialization const&) = delete;

			void Keep() noexcept {
				m_bReady = false;
			}

			bool IsReady() const noexcept {
				return m_bReady;
			}

		private:
			bool m_bReady;
		};
#endif

		using MCPJSONWriterBase = rapidjson::Writer<rapidjson::StringBuffer>;

		class MCPJSONWriter : public MCPJSONWriterBase {
		public:
			using MCPJSONWriterBase::MCPJSONWriterBase;

			bool Double(const double dblValue) {
				return std::isfinite(dblValue) ? MCPJSONWriterBase::Double(dblValue) : Null();
			}
		};

		std::string SerializeJSON(rapidjson::Document const& Document) {
			rapidjson::StringBuffer Buffer {};
			MCPJSONWriter Writer(Buffer);
			if (!Document.Accept(Writer) || !Writer.IsComplete()) {
				throw std::runtime_error("MCP JSON serialization failed.");
			}

			return std::string(Buffer.GetString(), Buffer.GetSize());
		}

		std::string SerializeJSONValue(rapidjson::Value const& Value) {
			rapidjson::Document Document {};
			Document.CopyFrom(Value, Document.GetAllocator());

			return SerializeJSON(Document);
		}

		std::string SerializeJSONString(std::string const& strValue) {
			if (strValue.size() > std::numeric_limits<rapidjson::SizeType>::max()) {
				throw std::length_error("MCP JSON string exceeds the supported size.");
			}

			rapidjson::Document Document {};
			Document.SetString(strValue.c_str(), static_cast<rapidjson::SizeType>(strValue.size()), Document.GetAllocator());

			return SerializeJSON(Document);
		}

		bool CallRuntimeModuleFunctionJSON(V8Runtime& Runtime, std::string const& strModule, std::string const& strExport, std::vector<std::string> const& vecArguments, std::string& strResultOut, const std::size_t unUndefinedArgumentIndex = std::numeric_limits<std::size_t>::max()) {
			if (!Runtime.IsInitialized() || (vecArguments.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))) {
				return false;
			}

			v8::Isolate* const pIsolate = Runtime.GetIsolate();
			if (!pIsolate) {
				return false;
			}

			v8::Local<v8::Context> const LocalContext = Runtime.GetContext(pIsolate);
			if (LocalContext.IsEmpty()) {
				return false;
			}

			v8::Isolate::Scope IsolateScope(pIsolate);
			v8::HandleScope HandleScope(pIsolate);
			v8::Context::Scope ContextScope(LocalContext);
			v8::TryCatch Failure(pIsolate);
			v8::Local<v8::Value> LocalModule {};
			if (!Runtime.RequirePackageModule(strModule, LocalModule) || LocalModule.IsEmpty() || !LocalModule->IsObject()) {
				return false;
			}

			v8::Local<v8::String> LocalExportName {};
			v8::Local<v8::Value> LocalExportValue {};
			if (!v8::String::NewFromUtf8(pIsolate, strExport.c_str(), v8::NewStringType::kNormal).ToLocal(&LocalExportName)
				|| !LocalModule.As<v8::Object>()->Get(LocalContext, LocalExportName).ToLocal(&LocalExportValue)
				|| !LocalExportValue->IsFunction()) {
				return false;
			}

			std::vector<v8::Local<v8::Value>> vecLocalArguments {};
			vecLocalArguments.reserve(vecArguments.size());
			for (auto const& strArgument : vecArguments) {
				if (vecLocalArguments.size() == unUndefinedArgumentIndex) {
					vecLocalArguments.push_back(v8::Undefined(pIsolate));
					continue;
				}

				v8::Local<v8::String> LocalArgumentText {};
				v8::Local<v8::Value> LocalArgumentValue {};
				if (!v8::String::NewFromUtf8(pIsolate, strArgument.c_str(), v8::NewStringType::kNormal).ToLocal(&LocalArgumentText)
					|| !v8::JSON::Parse(LocalContext, LocalArgumentText).ToLocal(&LocalArgumentValue)) {
					return false;
				}

				vecLocalArguments.push_back(LocalArgumentValue);
			}

			v8::Local<v8::Value> LocalResult {};
			if (!LocalExportValue.As<v8::Function>()->Call(LocalContext, LocalModule, static_cast<int>(vecLocalArguments.size()), vecLocalArguments.data()).ToLocal(&LocalResult)) {
				return false;
			}

			v8::Local<v8::String> LocalJSON {};
			if (!v8::JSON::Stringify(LocalContext, LocalResult).ToLocal(&LocalJSON) || Failure.HasCaught()) {
				return false;
			}

			v8::String::Utf8Value JSONText(pIsolate, LocalJSON);
			if (!*JSONText) {
				return false;
			}

			strResultOut.assign(*JSONText, static_cast<std::size_t>(JSONText.length()));

			return true;
		}

		bool CreateMCPTemporaryEntity(V8Runtime& Runtime, std::string const& strName, rapidjson::Value const& Fields, rapidjson::Value const* const pRecipients, const double dblDelaySeconds, const bool bReliable) {
			constexpr std::size_t kRecipientsArgumentIndex = 2;

			std::vector<std::string> const vecArguments {
				SerializeJSONString(strName),
				SerializeJSONValue(Fields),
				pRecipients ? SerializeJSONValue(*pRecipients) : "null",
				SerializeJSONValue(rapidjson::Value(dblDelaySeconds)),
				bReliable ? "true" : "false",
			};
			// Effects hooks distinguish omitted recipients from an explicit null value.
			const std::size_t unUndefinedArgumentIndex = pRecipients ? std::numeric_limits<std::size_t>::max() : kRecipientsArgumentIndex;
			std::string strResultJSON {};

			return CallRuntimeModuleFunctionJSON(Runtime, "effects", "CreateTemporaryEntity", vecArguments, strResultJSON, unUndefinedArgumentIndex) && (strResultJSON == "true");
		}

		std::uint64_t GetUnixMilliseconds() noexcept {
			return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
		}

		void AddResponseID(rapidjson::Document& Response, rapidjson::Value const* const pRequestID) {
			rapidjson::Document::AllocatorType& Allocator = Response.GetAllocator();
			if (pRequestID) {
				rapidjson::Value IDValue {};
				IDValue.CopyFrom(*pRequestID, Allocator);
				Response.AddMember("id", IDValue, Allocator);
				return;
			}

			Response.AddMember("id", rapidjson::Value().SetNull(), Allocator);
		}

		rapidjson::Document MakeResponse(rapidjson::Value const* const pRequestID) {
			rapidjson::Document Response {};
			Response.SetObject();
			rapidjson::Document::AllocatorType& Allocator = Response.GetAllocator();
			Response.AddMember("jsonrpc", rapidjson::Value("2.0", Allocator), Allocator);
			AddResponseID(Response, pRequestID);

			return Response;
		}

		void AddErrorResponse(rapidjson::Document& Response, const int nCode, char const* const pszMessage) {
			rapidjson::Document::AllocatorType& Allocator = Response.GetAllocator();
			rapidjson::Value Error(rapidjson::kObjectType);
			Error.AddMember("code", nCode, Allocator);
			Error.AddMember("message", rapidjson::Value(pszMessage ? pszMessage : "MCP request failed", Allocator), Allocator);
			Response.AddMember("error", Error, Allocator);
		}

		std::string BuildRequestErrorResponse(std::string const& strBody, const int nCode, char const* const pszMessage) {
			rapidjson::Document Request {};
			Request.Parse(strBody.data(), strBody.size());
			rapidjson::Value const* pRequestID = nullptr;
			if (!Request.HasParseError() && Request.IsObject() && Request.HasMember("id")) {
				pRequestID = &Request["id"];
			}

			rapidjson::Document Response = MakeResponse(pRequestID);
			AddErrorResponse(Response, nCode, pszMessage);

			return SerializeJSON(Response);
		}

		std::string BuildTimeoutResponse(std::string const& strBody) {
			return BuildRequestErrorResponse(strBody, -32002, "The MCP request exceeded its deadline.");
		}

		std::string BuildCancelledResponse(std::string const& strBody) {
			return BuildRequestErrorResponse(strBody, -32800, "The MCP request was cancelled.");
		}

		std::string SerializeRequestID(std::string const& strBody) {
			rapidjson::Document Request {};
			if (Request.Parse(strBody.data(), strBody.size()).HasParseError() || !Request.IsObject() || !Request.HasMember("id")) {
				return {};
			}

			return SerializeJSONValue(Request["id"]);
		}

		std::string BuildResponseLimitResponse(std::string const& strBody) {
			return BuildRequestErrorResponse(strBody, -32007, "The MCP response exceeds the configured size limit.");
		}

		std::string AttachOperationID(std::string const& strResponse, const std::uint64_t unOperationID) {
			if (unOperationID == 0) {
				return strResponse;
			}

			rapidjson::Document Response {};
			if (Response.Parse(strResponse.data(), strResponse.size()).HasParseError() || !Response.IsObject()) {
				return strResponse;
			}

			rapidjson::Document::AllocatorType& Allocator = Response.GetAllocator();
			std::string const strOperationID = std::to_string(unOperationID);
			Response.AddMember("operation_id", rapidjson::Value(strOperationID.c_str(), Allocator), Allocator);

			if (Response.HasMember("result") && Response["result"].IsObject()) {
				rapidjson::Value& Result = Response["result"];
				Result.AddMember("operation_id", rapidjson::Value(strOperationID.c_str(), Allocator), Allocator);

				if (Result.HasMember("structuredContent") && Result["structuredContent"].IsObject()) {
					Result["structuredContent"].AddMember("operation_id", rapidjson::Value(strOperationID.c_str(), Allocator), Allocator);
				}
			}

			return SerializeJSON(Response);
		}

		void SendHTTPResponse(evhttp_request* const pRequest, const int nStatusCode, std::string const& strBody) {
			if (!pRequest) {
				return;
			}

			evkeyvalq* const pHeaders = evhttp_request_get_output_headers(pRequest);
			if (!pHeaders
				|| (evhttp_add_header(pHeaders, "Content-Type", "application/json; charset=utf-8") != 0)
				|| (evhttp_add_header(pHeaders, "MCP-Protocol-Version", kProtocolVersion) != 0)
				|| (evhttp_add_header(pHeaders, "Connection", "close") != 0)) {
				evhttp_send_error(pRequest, HTTP_SERVUNAVAIL, nullptr);
				return;
			}

			evbuffer* const pOutput = evhttp_request_get_output_buffer(pRequest);
			if (!pOutput || evbuffer_add(pOutput, strBody.data(), strBody.size()) != 0) {
				evhttp_send_error(pRequest, HTTP_SERVUNAVAIL, nullptr);
				return;
			}

			evhttp_send_reply(pRequest, nStatusCode, nullptr, nullptr);
		}

		std::string ReadHTTPBody(evhttp_request* const pRequest, bool& bSuccessOut) {
			bSuccessOut = false;
			if (!pRequest) {
				return {};
			}

			evbuffer* const pInput = evhttp_request_get_input_buffer(pRequest);
			if (!pInput) {
				return {};
			}

			const std::size_t unBodySize = evbuffer_get_length(pInput);
			if (unBodySize > kMaximumBodyBytes) {
				return {};
			}

			std::string strBody(unBodySize, '\0');
			if ((unBodySize != 0) && (evbuffer_copyout(pInput, strBody.data(), unBodySize) != static_cast<ev_ssize_t>(unBodySize))) {
				return {};
			}

			bSuccessOut = true;

			return strBody;
		}

		bool ConstantTimeEquals(std::string_view strvLeft, std::string_view strvRight) noexcept {
			std::size_t unDifference = strvLeft.size() ^ strvRight.size();
			const std::size_t unCompareSize = std::min(strvLeft.size(), strvRight.size());
			for (std::size_t unIndex = 0; unIndex < unCompareSize; ++unIndex) {
				unDifference |= static_cast<unsigned char>(strvLeft[unIndex]) ^ static_cast<unsigned char>(strvRight[unIndex]);
			}

			return unDifference == 0;
		}

		std::string HashAuditInput(std::string_view strvInput) {
			constexpr std::uint64_t kInitialAuditHash = 1'469'598'103'934'665'603;
			constexpr std::uint64_t kAuditHashMultiplier = 1'099'511'628'211;

			std::uint64_t unHash = kInitialAuditHash;
			for (auto const& chCharacter : strvInput) {
				unHash ^= static_cast<unsigned char>(chCharacter);
				unHash *= kAuditHashMultiplier;
			}

			return std::to_string(unHash);
		}

		std::string GenerateBearerToken() noexcept try {
			constexpr char kHexDigits[] = "0123456789abcdef";
			constexpr std::size_t kTokenByteCount = 32;
			constexpr unsigned int kByteMask = 0xFF;
			constexpr unsigned int kHexDigitMask = 0x0F;
			constexpr unsigned int kBitsPerHexDigit = 4;

			std::random_device RandomDevice {};
			std::string strToken {};
			strToken.reserve(kTokenByteCount * 2);
			for (std::size_t unByteIndex = 0; unByteIndex < kTokenByteCount; ++unByteIndex) {
				const unsigned int unByte = RandomDevice() & kByteMask;
				strToken.push_back(kHexDigits[(unByte >> kBitsPerHexDigit) & kHexDigitMask]);
				strToken.push_back(kHexDigits[unByte & kHexDigitMask]);
			}

			return strToken;
		} catch (...) {
			return {};
		}

		std::string EscapeConsoleArgument(std::string_view strvValue) {
			std::string strEscaped {};
			strEscaped.reserve(strvValue.size());
			for (auto const& chCharacter : strvValue) {
				if ((chCharacter == '\\') || (chCharacter == '"')) {
					strEscaped.push_back('\\');
				}

				if ((chCharacter != '\r') && (chCharacter != '\n')) {
					strEscaped.push_back(chCharacter);
				}
			}

			return strEscaped;
		}

		std::string GetClientID(evhttp_request* const pRequest) {
			if (!pRequest) {
				return "local";
			}

			evkeyvalq* const pHeaders = evhttp_request_get_input_headers(pRequest);
			if (!pHeaders) {
				return "local";
			}

			char const* const pszClientID = evhttp_find_header(pHeaders, "MCP-Client-ID");
			if (pszClientID && *pszClientID) {
				return pszClientID;
			}

			char const* const pszSessionID = evhttp_find_header(pHeaders, "MCP-Session-Id");
			if (pszSessionID && *pszSessionID) {
				return pszSessionID;
			}

			char const* const pszAuthorization = evhttp_find_header(pHeaders, "Authorization");
			if (pszAuthorization && *pszAuthorization) {
				return "token-" + HashAuditInput(pszAuthorization);
			}

			return "local";
		}

		bool ScopeListContains(std::string_view strvScopes, std::string_view strvRequired) noexcept {
			std::size_t unBegin = 0;
			while (unBegin < strvScopes.size()) {
				while ((unBegin < strvScopes.size()) && ((strvScopes[unBegin] == ',') || (strvScopes[unBegin] == ' '))) {
					++unBegin;
				}

				const std::size_t unEnd = strvScopes.find_first_of(", ", unBegin);
				const std::size_t unTokenEnd = (unEnd == std::string_view::npos) ? strvScopes.size() : unEnd;
				if (strvScopes.substr(unBegin, unTokenEnd - unBegin) == strvRequired) {
					return true;
				}

				if (unEnd == std::string_view::npos) {
					break;
				}

				unBegin = unEnd + 1;
			}

			return false;
		}

#if defined(SOURCEJS_HAS_OPENSSL_JWT)
		bool DecodeBase64URL(std::string_view strvInput, std::string& strDecodedOut) {
			constexpr std::size_t kEncodedBlockSize = 4;
			constexpr std::size_t kDecodedBlockSize = 3;
			constexpr std::size_t kMaximumPadding = kEncodedBlockSize - 1;
			constexpr std::size_t kMaximumInputSize = static_cast<std::size_t>(std::numeric_limits<int>::max()) - kMaximumPadding;

			if (strvInput.size() > kMaximumInputSize) {
				return false;
			}

			std::string strEncoded {};
			strEncoded.reserve(strvInput.size() + kMaximumPadding);
			for (auto const& chCharacter : strvInput) {
				if (chCharacter == '-') {
					strEncoded.push_back('+');
				} else if (chCharacter == '_') {
					strEncoded.push_back('/');
				} else {
					strEncoded.push_back(chCharacter);
				}
			}

			while ((strEncoded.size() % kEncodedBlockSize) != 0) {
				strEncoded.push_back('=');
			}

			std::string strDecoded((strEncoded.size() / kEncodedBlockSize) * kDecodedBlockSize, '\0');
			const int nWritten = EVP_DecodeBlock(reinterpret_cast<unsigned char*>(strDecoded.data()), reinterpret_cast<unsigned char const*>(strEncoded.data()), static_cast<int>(strEncoded.size()));
			if ((nWritten < 0) || (static_cast<std::size_t>(nWritten) > strDecoded.size())) {
				return false;
			}

			std::size_t unPadding = 0;
			if (!strEncoded.empty() && (strEncoded.back() == '=')) {
				++unPadding;
			}

			if ((strEncoded.size() > 1) && (strEncoded[strEncoded.size() - 2] == '=')) {
				++unPadding;
			}

			const std::size_t unDecodedLength = static_cast<std::size_t>(nWritten);
			if (unPadding > unDecodedLength) {
				return false;
			}

			strDecoded.resize(unDecodedLength - unPadding);
			strDecodedOut = std::move(strDecoded);

			return true;
		}

		constexpr std::size_t kSHA256DigestSize = 32;
		using SHA256Digest = std::array<unsigned char, kSHA256DigestSize>;

		bool ComputeHMACSHA256Digest(std::string_view strvSecret, std::string_view strvMessage, SHA256Digest& arrDigestOut) noexcept {
			if (strvSecret.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
				return false;
			}

			SHA256Digest arrDigest {};
			unsigned int unDigestLength = 0;
			if (!HMAC(EVP_sha256(), strvSecret.data(), static_cast<int>(strvSecret.size()), reinterpret_cast<unsigned char const*>(strvMessage.data()), strvMessage.size(), arrDigest.data(), &unDigestLength)
				|| (unDigestLength != arrDigest.size())) {
				return false;
			}

			arrDigestOut = arrDigest;

			return true;
		}

		std::string_view GetJSONStringView(rapidjson::Value const& Value) noexcept {
			return Value.IsString() ? std::string_view(Value.GetString(), Value.GetStringLength()) : std::string_view {};
		}

		bool ValidateJWT(std::string_view strvToken, std::string_view strvSecret, std::string_view strvAudience, std::string_view strvIssuer, std::string& strScopesOut) {
			const std::size_t unHeaderEnd = strvToken.find('.');
			const std::size_t unPayloadEnd = (unHeaderEnd == std::string_view::npos) ? std::string_view::npos : strvToken.find('.', unHeaderEnd + 1);
			if ((unHeaderEnd == std::string_view::npos) || (unPayloadEnd == std::string_view::npos) || (strvToken.find('.', unPayloadEnd + 1) != std::string_view::npos)) {
				return false;
			}

			std::string strHeader {};
			std::string strPayload {};
			std::string strSignature {};
			if (!DecodeBase64URL(strvToken.substr(0, unHeaderEnd), strHeader)
				|| !DecodeBase64URL(strvToken.substr(unHeaderEnd + 1, unPayloadEnd - unHeaderEnd - 1), strPayload)
				|| !DecodeBase64URL(strvToken.substr(unPayloadEnd + 1), strSignature)
				|| (strHeader.find('\0') != std::string::npos)
				|| (strPayload.find('\0') != std::string::npos)) {
				return false;
			}

			rapidjson::Document Header {};
			rapidjson::Document Payload {};
			if (Header.Parse(strHeader.data(), strHeader.size()).HasParseError()
				|| Payload.Parse(strPayload.data(), strPayload.size()).HasParseError()
				|| !Header.IsObject() || !Payload.IsObject()
				|| !Header.HasMember("alg") || (GetJSONStringView(Header["alg"]) != "HS256")) {
				return false;
			}

			const std::uint64_t unNow = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
			if (!Payload.HasMember("exp") || !Payload["exp"].IsUint64() || (Payload["exp"].GetUint64() <= unNow)) {
				return false;
			}

			if (Payload.HasMember("nbf") && (!Payload["nbf"].IsUint64() || (Payload["nbf"].GetUint64() > unNow))) {
				return false;
			}

			if (!strvAudience.empty()) {
				auto itAudience = Payload.FindMember("aud");
				if (itAudience == Payload.MemberEnd()) {
					return false;
				}

				rapidjson::Value const& AudienceClaim = itAudience->value;
				bool bAudienceMatches = GetJSONStringView(AudienceClaim) == strvAudience;
				if (AudienceClaim.IsArray()) {
					for (auto const& Audience : AudienceClaim.GetArray()) {
						if (GetJSONStringView(Audience) == strvAudience) {
							bAudienceMatches = true;
							break;
						}
					}
				}

				if (!bAudienceMatches) {
					return false;
				}
			}

			if (!strvIssuer.empty() && (!Payload.HasMember("iss") || (GetJSONStringView(Payload["iss"]) != strvIssuer))) {
				return false;
			}

			SHA256Digest arrDigest {};
			std::string_view const strvSigningInput = strvToken.substr(0, unPayloadEnd);
			if (!ComputeHMACSHA256Digest(strvSecret, strvSigningInput, arrDigest)
				|| !ConstantTimeEquals(std::string_view(reinterpret_cast<char const*>(arrDigest.data()), arrDigest.size()), strSignature)) {
				return false;
			}

			std::string strScopes {};
			if (Payload.HasMember("scope") && Payload["scope"].IsString()) {
				strScopes = GetJSONStringView(Payload["scope"]);

			} else if (Payload.HasMember("scopes") && Payload["scopes"].IsArray()) {
				for (auto const& Scope : Payload["scopes"].GetArray()) {
					if (!Scope.IsString()) {
						continue;
					}

					if (!strScopes.empty()) {
						strScopes.push_back(' ');
					}

					strScopes += GetJSONStringView(Scope);
				}
			}

			if (strScopes.empty()) {
				strScopes = "sourcejs.read";
			}

			strScopesOut = std::move(strScopes);

			return true;
		}

		bool ComputeHMACSHA256Hex(std::string_view strvSecret, std::string_view strvMessage, std::string& strHexOut) noexcept try {
			constexpr char kHexDigits[] = "0123456789abcdef";
			constexpr unsigned int kHexDigitMask = 0x0F;
			constexpr unsigned int kBitsPerHexDigit = 4;

			SHA256Digest arrDigest {};
			if (!ComputeHMACSHA256Digest(strvSecret, strvMessage, arrDigest)) {
				return false;
			}

			std::string strHex {};
			strHex.reserve(arrDigest.size() * 2);
			for (auto const& chByte : arrDigest) {
				strHex.push_back(kHexDigits[(chByte >> kBitsPerHexDigit) & kHexDigitMask]);
				strHex.push_back(kHexDigits[chByte & kHexDigitMask]);
			}

			strHexOut = std::move(strHex);

			return true;
		} catch (...) {
			return false;
		}
#endif

		bool IsMemoryHookArgumentType(std::string_view strvType) noexcept {
			constexpr std::array<std::string_view, 15> kTypes {
				"bool", "char", "uchar", "short", "ushort", "int", "uint", "long",
				"ulong", "longlong", "ulonglong", "float", "double", "address", "string"
			};

			return std::find(kTypes.begin(), kTypes.end(), strvType) != kTypes.end();
		}

		bool IsMemoryDataType(std::string_view strvType) noexcept {
			return IsMemoryHookArgumentType(strvType) || (strvType == "stringaddress") || (strvType == "stringarray");
		}

		bool IsMemoryHookReturnType(std::string_view strvType) noexcept {
			return (strvType == "void") || IsMemoryHookArgumentType(strvType);
		}

		bool IsMemoryCallingConvention(std::string_view strvConvention) noexcept {
			return (strvConvention == "cdecl") || (strvConvention == "thiscall") || (strvConvention == "stdcall") || (strvConvention == "fastcall");
		}

		bool IsMCPPathWithin(std::filesystem::path const& PathRoot, std::filesystem::path const& PathCandidate) {
			std::error_code ErrorCode {};
			std::filesystem::path const PathRelative = std::filesystem::relative(PathCandidate, PathRoot, ErrorCode);
			if (ErrorCode || PathRelative.empty() || (PathRelative == ".")) {
				return !ErrorCode && (PathRelative == ".");
			}

			for (auto const& PathComponent : PathRelative) {
				if (PathComponent == "..") {
					return false;
				}
			}

			return true;
		}

		bool ResolveMCPFileRoot(std::string_view strvRoot, std::filesystem::path& PathRootOut, bool& bWritableOut) {
			RuntimePaths const& RuntimePathSet = g_Application.GetRuntimePaths();
			std::filesystem::path PathRoot {};
			bool bWritable = false;
			if (strvRoot == "addon") {
				PathRoot = RuntimePathSet.GetAddonRootPath();
			} else if (strvRoot == "config") {
				PathRoot = RuntimePathSet.GetAddonRootPath() / "configs";
				bWritable = true;
			} else if (strvRoot == "data") {
				PathRoot = RuntimePathSet.GetDataPath();
				bWritable = true;
			} else if (strvRoot == "logs") {
				PathRoot = RuntimePathSet.GetAddonRootPath() / "logs";
				bWritable = true;
			} else if (strvRoot == "game") {
				PathRoot = RuntimePathSet.GetGameRootPath();
			} else {
				return false;
			}

			PathRoot = PathRoot.lexically_normal();
			if (PathRoot.empty()) {
				return false;
			}

			PathRootOut = std::move(PathRoot);
			bWritableOut = bWritable;

			return true;
		}

		bool ResolveMCPFilePath(std::string_view strvRoot, std::string_view strvPath, const bool bAllowMissing, std::filesystem::path& PathOut, bool& bWritableOut) {
			if (strvPath.empty() || (strvPath.find('\0') != std::string_view::npos)) {
				return false;
			}

			std::filesystem::path PathRoot {};
			bool bWritable = false;
			if (!ResolveMCPFileRoot(strvRoot, PathRoot, bWritable)) {
				return false;
			}

			std::filesystem::path const RequestedPath(strvPath);
			if (RequestedPath.empty() || RequestedPath.is_absolute()) {
				return false;
			}

			for (auto const& PathComponent : RequestedPath) {
				if ((PathComponent == "..") || (PathComponent == ".")) {
					return false;
				}
			}

			std::filesystem::path PathCandidate = (PathRoot / RequestedPath).lexically_normal();
			std::error_code ErrorCode {};
			std::filesystem::path const PathCanonicalRoot = std::filesystem::weakly_canonical(PathRoot, ErrorCode);
			if (ErrorCode) {
				return false;
			}

			std::filesystem::path PathCanonicalCandidate = std::filesystem::weakly_canonical(PathCandidate, ErrorCode);
			if (ErrorCode) {
				if (!bAllowMissing) {
					return false;
				}

				ErrorCode.clear();
				std::filesystem::path const PathParent = std::filesystem::weakly_canonical(PathCandidate.parent_path(), ErrorCode);
				if (ErrorCode) {
					return false;
				}

				PathCanonicalCandidate = PathParent / PathCandidate.filename();
			}

			if (!IsMCPPathWithin(PathCanonicalRoot, PathCanonicalCandidate)) {
				return false;
			}

			PathOut = std::move(PathCandidate);
			bWritableOut = bWritable;

			return true;
		}

		struct MCPFileStagingCleanup {
			std::filesystem::path const& m_PathDirectory;
			std::filesystem::path const& m_PathFile;

			~MCPFileStagingCleanup() noexcept try {
				std::error_code ErrorCode {};
				std::filesystem::remove(m_PathFile, ErrorCode);
				std::filesystem::remove(m_PathDirectory, ErrorCode);
			} catch (...) {
				LogWarning("MCP staged file cleanup failed.");
			}
		};

		bool ReadMCPFileText(std::filesystem::path const& PathFile, std::string& strTextOut) {
			std::ifstream InputFile(PathFile, std::ios::binary);
			if (!InputFile) {
				return false;
			}

			InputFile.seekg(0, std::ios::end);
			const std::streamoff nLength = InputFile.tellg();
			if ((nLength < 0) || (nLength > static_cast<std::streamoff>(kMaximumBodyBytes))) {
				return false;
			}

			std::string strText(static_cast<std::size_t>(nLength), '\0');
			InputFile.seekg(0, std::ios::beg);
			if (!InputFile.read(strText.data(), static_cast<std::streamsize>(strText.size()))) {
				return false;
			}

			strTextOut = std::move(strText);

			return true;
		}

		bool WriteMCPFileContents(std::filesystem::path const& PathFile, std::string_view strvText) {
			std::ofstream OutputFile(PathFile, std::ios::binary | std::ios::trunc);
			if (!OutputFile) {
				return false;
			}

			OutputFile.write(strvText.data(), static_cast<std::streamsize>(strvText.size()));
			OutputFile.close();

			return OutputFile.good();
		}

		bool WriteMCPFileText(std::filesystem::path const& PathFile, std::string_view strvText, const bool bAtomic) {
			if (strvText.size() > kMaximumBodyBytes) {
				return false;
			}

			std::error_code ErrorCode {};
			std::filesystem::create_directories(PathFile.parent_path(), ErrorCode);
			if (ErrorCode) {
				return false;
			}

			if (!bAtomic) {
				return WriteMCPFileContents(PathFile, strvText);
			}

			std::filesystem::path PathTemporaryDirectory = PathFile;
			PathTemporaryDirectory += ".mcp.tmp";

			std::filesystem::path const PathTemporaryFile = PathTemporaryDirectory / PathFile.filename();
			if (!std::filesystem::create_directory(PathTemporaryDirectory, ErrorCode)) {
				return false;
			}

			MCPFileStagingCleanup Cleanup { PathTemporaryDirectory, PathTemporaryFile };
			if (!WriteMCPFileContents(PathTemporaryFile, strvText)) {
				return false;
			}

#if defined(_WIN32)
			return MoveFileExW(PathTemporaryFile.c_str(), PathFile.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
			std::filesystem::rename(PathTemporaryFile, PathFile, ErrorCode);

			return !ErrorCode;
#endif
		}

		std::string BuildMCPFileListJSON(std::string const& strRoot, std::string const& strPath, const bool bRecursive, const std::size_t unLimit, const std::size_t unCursor) {
			std::filesystem::path PathRoot {};
			bool bWritable = false;
			if (!ResolveMCPFileRoot(strRoot, PathRoot, bWritable)) {
				return {};
			}

			std::filesystem::path PathDirectory = PathRoot;
			if (!strPath.empty() && !ResolveMCPFilePath(strRoot, strPath, false, PathDirectory, bWritable)) {
				return {};
			}

			std::error_code ErrorCode {};
			if (!std::filesystem::is_directory(PathDirectory, ErrorCode) || ErrorCode) {
				return {};
			}

			std::vector<std::filesystem::directory_entry> vecEntries {};
			if (bRecursive) {
				auto itEntry = std::filesystem::recursive_directory_iterator(PathDirectory, ErrorCode);
				auto const itEnd = std::filesystem::recursive_directory_iterator {};
				for (; !ErrorCode && (itEntry != itEnd); itEntry.increment(ErrorCode)) {
					vecEntries.push_back(*itEntry);
				}

			} else {
				auto itEntry = std::filesystem::directory_iterator(PathDirectory, ErrorCode);
				auto const itEnd = std::filesystem::directory_iterator {};
				for (; !ErrorCode && (itEntry != itEnd); itEntry.increment(ErrorCode)) {
					vecEntries.push_back(*itEntry);
				}
			}

			if (ErrorCode) {
				return {};
			}

			std::sort(vecEntries.begin(), vecEntries.end(), [](std::filesystem::directory_entry const& Left, std::filesystem::directory_entry const& Right) {
				return Left.path().generic_string() < Right.path().generic_string();
			});

			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("root", rapidjson::Value(strRoot.c_str(), Allocator), Allocator);
			Result.AddMember("path", rapidjson::Value(strPath.c_str(), Allocator), Allocator);

			const std::size_t unEntryCount = vecEntries.size();
			const std::size_t unPageBegin = std::min(unCursor, unEntryCount);
			const std::size_t unPageEnd = unPageBegin + std::min(unLimit, unEntryCount - unPageBegin);
			rapidjson::Value Entries(rapidjson::kArrayType);
			for (std::size_t unEntryIndex = unPageBegin; unEntryIndex < unPageEnd; ++unEntryIndex) {
				std::filesystem::directory_entry const& Entry = vecEntries[unEntryIndex];
				std::filesystem::path const RelativePath = std::filesystem::relative(Entry.path(), PathRoot, ErrorCode);
				if (ErrorCode) {
					continue;
				}

				rapidjson::Value Record(rapidjson::kObjectType);
				std::string const strRelative = RelativePath.generic_string();
				const bool bDirectory = Entry.is_directory(ErrorCode);
				Record.AddMember("path", rapidjson::Value(strRelative.c_str(), Allocator), Allocator);
				Record.AddMember("directory", bDirectory, Allocator);

				std::uint64_t unSize = 0;
				if (!bDirectory) {
					const std::uintmax_t unEntrySize = Entry.file_size(ErrorCode);
					if (!ErrorCode) {
						unSize = static_cast<std::uint64_t>(std::min<std::uintmax_t>(unEntrySize, kMaximumBodyBytes));
					}
				}

				Record.AddMember("size", unSize, Allocator);
				Entries.PushBack(Record, Allocator);
			}

			const bool bHasNextPage = (unLimit != 0) && (unPageEnd < unEntryCount);
			Result.AddMember("entries", Entries, Allocator);
			Result.AddMember("next_cursor", bHasNextPage ? rapidjson::Value().SetUint64(unPageEnd) : rapidjson::Value().SetNull(), Allocator);

			return SerializeJSON(Result);
		}

		std::string BuildMCPFileReadJSON(std::string const& strRoot, std::string const& strPath, const std::size_t unOffset, const std::size_t unLength) {
			std::filesystem::path PathFile {};
			bool bWritable = false;
			if (!ResolveMCPFilePath(strRoot, strPath, false, PathFile, bWritable)) {
				return {};
			}

			std::string strText {};
			if (!ReadMCPFileText(PathFile, strText) || (unOffset > strText.size())) {
				return {};
			}

			const std::size_t unAvailable = strText.size() - unOffset;
			const std::size_t unReadLength = std::min(unLength, unAvailable);
			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("root", rapidjson::Value(strRoot.c_str(), Allocator), Allocator);
			Result.AddMember("path", rapidjson::Value(strPath.c_str(), Allocator), Allocator);
			Result.AddMember("offset", rapidjson::Value().SetUint64(unOffset), Allocator);
			Result.AddMember("length", rapidjson::Value().SetUint64(unReadLength), Allocator);
			Result.AddMember("content", rapidjson::Value(strText.data() + unOffset, static_cast<rapidjson::SizeType>(unReadLength), Allocator), Allocator);

			return SerializeJSON(Result);
		}

		bool ReadMCPConfigJSON(std::string const& strSection, rapidjson::Document& DocumentOut, std::filesystem::path* const pPathOut = nullptr) {
			std::filesystem::path PathFile {};
			bool bWritable = false;
			if (!ResolveMCPFilePath("config", strSection, false, PathFile, bWritable)) {
				return false;
			}

			std::string strText {};
			if (!ReadMCPFileText(PathFile, strText) || (strText.find('\0') != std::string::npos)) {
				return false;
			}

			rapidjson::Document Document {};
			if (Document.Parse(strText.data(), strText.size()).HasParseError() || !Document.IsObject()) {
				return false;
			}

			if (pPathOut) {
				*pPathOut = std::move(PathFile);
			}

			DocumentOut.Swap(Document);

			return true;
		}

		std::string BuildMCPConfigGetJSON(std::string const& strSection, std::string const& strKey) {
			if (strKey.size() > std::numeric_limits<rapidjson::SizeType>::max()) {
				return {};
			}

			rapidjson::Document Document {};
			if (!ReadMCPConfigJSON(strSection, Document)) {
				return {};
			}

			rapidjson::Value const* pValue = &Document;
			std::string_view strvRemainingKey = strKey;
			while (pValue) {
				const std::size_t unSeparator = strvRemainingKey.find('.');
				std::string_view const strvPart = strvRemainingKey.substr(0, unSeparator);
				if (strvPart.empty() || !pValue->IsObject()) {
					pValue = nullptr;
					break;
				}

				rapidjson::Value const PartName(rapidjson::StringRef(strvPart.data(), static_cast<rapidjson::SizeType>(strvPart.size())));
				auto const itMember = pValue->FindMember(PartName);
				if (itMember == pValue->MemberEnd()) {
					pValue = nullptr;
					break;
				}

				pValue = &itMember->value;
				if (unSeparator == std::string_view::npos) {
					break;
				}

				strvRemainingKey.remove_prefix(unSeparator + 1);
			}

			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("section", rapidjson::Value(strSection.c_str(), Allocator), Allocator);
			Result.AddMember("key", rapidjson::Value(strKey.data(), static_cast<rapidjson::SizeType>(strKey.size()), Allocator), Allocator);
			Result.AddMember("found", pValue != nullptr, Allocator);

			rapidjson::Value ValueCopy {};
			if (pValue) {
				ValueCopy.CopyFrom(*pValue, Allocator);
			}

			Result.AddMember("value", ValueCopy, Allocator);

			return SerializeJSON(Result);
		}

		bool SetMCPConfigJSON(std::string const& strSection, std::string const& strKey, rapidjson::Value const& NewValue) {
			if (strKey.size() > std::numeric_limits<rapidjson::SizeType>::max()) {
				return false;
			}

			std::filesystem::path PathFile {};
			bool bWritable = false;
			if (!ResolveMCPFilePath("config", strSection, true, PathFile, bWritable)) {
				return false;
			}

			std::error_code ErrorCode {};
			const bool bExists = std::filesystem::exists(PathFile, ErrorCode);
			if (ErrorCode) {
				return false;
			}

			rapidjson::Document Document(rapidjson::kObjectType);
			if (bExists && !ReadMCPConfigJSON(strSection, Document)) {
				return false;
			}

			rapidjson::Document::AllocatorType& Allocator = Document.GetAllocator();
			rapidjson::Value* pValue = &Document;
			std::string_view strvRemainingKey = strKey;
			for (;;) {
				const std::size_t unSeparator = strvRemainingKey.find('.');
				std::string_view const strvPart = strvRemainingKey.substr(0, unSeparator);
				if (strvPart.empty() || !pValue->IsObject()) {
					return false;
				}

				rapidjson::Value const PartName(rapidjson::StringRef(strvPart.data(), static_cast<rapidjson::SizeType>(strvPart.size())));
				auto itMember = pValue->FindMember(PartName);
				if (itMember == pValue->MemberEnd()) {
					pValue->AddMember(rapidjson::Value(PartName.GetString(), PartName.GetStringLength(), Allocator), rapidjson::Value(rapidjson::kObjectType), Allocator);
					itMember = pValue->MemberEnd() - 1;
				}

				if (unSeparator == std::string_view::npos) {
					itMember->value.CopyFrom(NewValue, Allocator);
					break;
				}

				pValue = &itMember->value;
				strvRemainingKey.remove_prefix(unSeparator + 1);
			}

			std::string const strText = SerializeJSON(Document);

			return WriteMCPFileText(PathFile, strText, true);
		}

		bool ValidateMCPConfigSection(std::string const& strSection) {
			std::filesystem::path PathTarget {};
			bool bWritable = false;
			if (!ResolveMCPFilePath("config", strSection, false, PathTarget, bWritable)) {
				return false;
			}

			std::error_code ErrorCode {};
			std::filesystem::file_status const TargetStatus = std::filesystem::status(PathTarget, ErrorCode);
			if (ErrorCode) {
				return false;
			}

			if (std::filesystem::is_regular_file(TargetStatus)) {
				rapidjson::Document Document {};
				return ReadMCPConfigJSON(strSection, Document);
			}

			if (!std::filesystem::is_directory(TargetStatus)) {
				return false;
			}

			std::filesystem::path PathRoot {};
			if (!ResolveMCPFileRoot("config", PathRoot, bWritable)) {
				return false;
			}

			std::filesystem::path const PathCanonicalRoot = std::filesystem::canonical(PathRoot, ErrorCode);
			if (ErrorCode) {
				return false;
			}

			bool bFound = false;
			auto itEntry = std::filesystem::recursive_directory_iterator(PathTarget, ErrorCode);
			auto const itEnd = std::filesystem::recursive_directory_iterator {};
			for (; !ErrorCode && (itEntry != itEnd); itEntry.increment(ErrorCode)) {
				if (itEntry->path().extension() != ".json") {
					continue;
				}

				const bool bRegularFile = itEntry->is_regular_file(ErrorCode);
				if (ErrorCode) {
					return false;
				}

				if (!bRegularFile) {
					continue;
				}

				std::filesystem::path const PathFile = std::filesystem::canonical(itEntry->path(), ErrorCode);
				if (ErrorCode || !IsMCPPathWithin(PathCanonicalRoot, PathFile)) {
					return false;
				}

				std::string strText {};
				if (!ReadMCPFileText(PathFile, strText) || (strText.find('\0') != std::string::npos)) {
					return false;
				}

				rapidjson::Document Document {};
				if (Document.Parse(strText.data(), strText.size()).HasParseError() || !Document.IsObject()) {
					return false;
				}

				bFound = true;
			}

			return !ErrorCode && bFound;
		}

		constexpr int kMaximumMCPFilePathLength = 512;
		constexpr int kMaximumMCPFileListPageEntries = 256;
		constexpr int kMaximumMCPFileListCursor = 4096;

		rapidjson::Value MakeTypedMCPProperty(rapidjson::Document::AllocatorType& Allocator, char const* const pszType, char const* const pszDescription = nullptr) {
			rapidjson::Value Property(rapidjson::kObjectType);
			Property.AddMember("type", rapidjson::Value(pszType, Allocator), Allocator);

			if (pszDescription) {
				Property.AddMember("description", rapidjson::Value(pszDescription, Allocator), Allocator);
			}

			return Property;
		}

		rapidjson::Value MakeBoundedMCPIntegerProperty(rapidjson::Document::AllocatorType& Allocator, const int nMinimum, const int nMaximum) {
			rapidjson::Value Property = MakeTypedMCPProperty(Allocator, "integer");
			Property.AddMember("minimum", nMinimum, Allocator);
			Property.AddMember("maximum", nMaximum, Allocator);

			return Property;
		}

		rapidjson::Value MakeEmptyObjectSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Schema = MakeTypedMCPProperty(Allocator, "object");
			Schema.AddMember("additionalProperties", false, Allocator);

			return Schema;
		}

		rapidjson::Value MakeNameObjectSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("name", MakeTypedMCPProperty(Allocator, "string", "Plugin or extension selector."), Allocator);
			Properties.AddMember("dry_run", MakeTypedMCPProperty(Allocator, "boolean", "Validate the operation without applying the change."), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string", "Confirmation token for a policy-protected mutation."), Allocator);
			Properties.AddMember("idempotency_key", MakeTypedMCPProperty(Allocator, "string", "Client key used to avoid replaying a mutation."), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("name", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeFileRootProperty(rapidjson::Document::AllocatorType& Allocator, const bool bWritable) {
			rapidjson::Value AllowedRoots(rapidjson::kArrayType);
			for (auto const& pszRoot : { "addon", "config", "data", "logs", "game" }) {
				AllowedRoots.PushBack(rapidjson::Value(pszRoot, Allocator), Allocator);
			}

			char const* const pszDescription = bWritable ? "Allowlisted writable SourceJS root." : "Allowlisted read-only SourceJS root.";
			rapidjson::Value Root = MakeTypedMCPProperty(Allocator, "string");
			Root.AddMember("enum", AllowedRoots, Allocator);
			Root.AddMember("description", rapidjson::Value(pszDescription, Allocator), Allocator);

			return Root;
		}

		rapidjson::Value MakeFileListInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Path = MakeTypedMCPProperty(Allocator, "string");
			Path.AddMember("maxLength", kMaximumMCPFilePathLength, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("root", MakeFileRootProperty(Allocator, false), Allocator);
			Properties.AddMember("path", Path, Allocator);
			Properties.AddMember("recursive", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("limit", MakeBoundedMCPIntegerProperty(Allocator, 1, kMaximumMCPFileListPageEntries), Allocator);
			Properties.AddMember("cursor", MakeBoundedMCPIntegerProperty(Allocator, 0, kMaximumMCPFileListCursor), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("root", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeFileReadInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Path = MakeTypedMCPProperty(Allocator, "string");
			Path.AddMember("minLength", 1, Allocator);
			Path.AddMember("maxLength", kMaximumMCPFilePathLength, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("root", MakeFileRootProperty(Allocator, false), Allocator);
			Properties.AddMember("path", Path, Allocator);
			Properties.AddMember("offset", MakeBoundedMCPIntegerProperty(Allocator, 0, static_cast<int>(kMaximumBodyBytes)), Allocator);
			Properties.AddMember("length", MakeBoundedMCPIntegerProperty(Allocator, 1, static_cast<int>(kMaximumBodyBytes)), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("root", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("path", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		constexpr int kMaximumMCPConfigurationSelectorLength = 256;

		rapidjson::Value MakeBoundedMCPStringProperty(rapidjson::Document::AllocatorType& Allocator, const int nMinimumLength, const int nMaximumLength) {
			rapidjson::Value Property = MakeTypedMCPProperty(Allocator, "string");
			Property.AddMember("minLength", nMinimumLength, Allocator);
			Property.AddMember("maxLength", nMaximumLength, Allocator);

			return Property;
		}

		rapidjson::Value MakeFileWriteInputSchema(rapidjson::Document::AllocatorType& Allocator, const bool bDelete) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("root", MakeFileRootProperty(Allocator, true), Allocator);
			Properties.AddMember("path", MakeBoundedMCPStringProperty(Allocator, 1, kMaximumMCPFilePathLength), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("root", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("path", Allocator), Allocator);

			if (!bDelete) {
				rapidjson::Value Content = MakeTypedMCPProperty(Allocator, "string");
				Content.AddMember("maxLength", static_cast<std::uint64_t>(kMaximumBodyBytes), Allocator);
				Properties.AddMember("content", Content, Allocator);
				Properties.AddMember("atomic", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
				Required.PushBack(rapidjson::Value("content", Allocator), Allocator);
			}

			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeConfigListInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Section = MakeTypedMCPProperty(Allocator, "string");
			Section.AddMember("maxLength", kMaximumMCPConfigurationSelectorLength, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("limit", MakeBoundedMCPIntegerProperty(Allocator, 1, kMaximumMCPFileListPageEntries), Allocator);
			Properties.AddMember("cursor", MakeBoundedMCPIntegerProperty(Allocator, 0, kMaximumMCPFileListCursor), Allocator);
			Properties.AddMember("section", Section, Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeConfigGetInputSchema(rapidjson::Document::AllocatorType& Allocator, const bool bMutation) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("section", MakeBoundedMCPStringProperty(Allocator, 1, kMaximumMCPConfigurationSelectorLength), Allocator);
			Properties.AddMember("key", MakeBoundedMCPStringProperty(Allocator, 1, kMaximumMCPConfigurationSelectorLength), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("section", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("key", Allocator), Allocator);

			if (bMutation) {
				rapidjson::Value Value(rapidjson::kObjectType);
				Value.AddMember("description", rapidjson::Value("Any JSON value.", Allocator), Allocator);
				Properties.AddMember("value", Value, Allocator);
				Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);
				Required.PushBack(rapidjson::Value("value", Allocator), Allocator);
			}

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeConfigReloadInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("section", MakeBoundedMCPStringProperty(Allocator, 1, kMaximumMCPConfigurationSelectorLength), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("section", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeEvaluateInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumTimeoutMilliseconds = 30'000;

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("code", MakeTypedMCPProperty(Allocator, "string", "JavaScript source executed in the SourceJS V8 runtime."), Allocator);
			Properties.AddMember("timeout_ms", MakeBoundedMCPIntegerProperty(Allocator, 1, kMaximumTimeoutMilliseconds), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("code", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeRuntimeCallInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("module", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("export", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("arguments", MakeTypedMCPProperty(Allocator, "array"), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("module", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("export", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeRuntimeGCInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Modes(rapidjson::kArrayType);
			Modes.PushBack(rapidjson::Value("low_memory", Allocator), Allocator);

			rapidjson::Value Mode = MakeTypedMCPProperty(Allocator, "string");
			Mode.AddMember("enum", Modes, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("mode", Mode, Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeHookDisableInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value HookID = MakeTypedMCPProperty(Allocator, "integer");
			HookID.AddMember("minimum", 1, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("hook_id", HookID, Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("hook_id", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		constexpr int kMaximumMCPGameDataSelectorLength = 256;

		rapidjson::Value MakeGameDataListInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumPageEntries = 256;

			rapidjson::Value Filter = MakeTypedMCPProperty(Allocator, "string");
			Filter.AddMember("maxLength", kMaximumMCPGameDataSelectorLength, Allocator);

			rapidjson::Value Cursor = MakeTypedMCPProperty(Allocator, "integer");
			Cursor.AddMember("minimum", 0, Allocator);
			Cursor.AddMember("maximum", std::numeric_limits<rapidjson::SizeType>::max(), Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("filter", Filter, Allocator);
			Properties.AddMember("limit", MakeBoundedMCPIntegerProperty(Allocator, 0, kMaximumPageEntries), Allocator);
			Properties.AddMember("cursor", Cursor, Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeGameDataResolveInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			for (auto const& pszName : { "name", "platform", "branch" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeBoundedMCPStringProperty(Allocator, 1, kMaximumMCPGameDataSelectorLength), Allocator);
			}

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("name", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeMemoryAddressIssueInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("file", MakeBoundedMCPStringProperty(Allocator, 1, kMaximumMCPGameDataSelectorLength), Allocator);
			Properties.AddMember("address_name", MakeBoundedMCPStringProperty(Allocator, 1, kMaximumMCPGameDataSelectorLength), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("file", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("address_name", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeNonEmptyMCPStringProperty(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Property = MakeTypedMCPProperty(Allocator, "string");
			Property.AddMember("minLength", 1, Allocator);

			return Property;
		}

		rapidjson::Value MakeMCPMemoryFormatList(rapidjson::Document::AllocatorType& Allocator, const bool bIncludeExtendedReturnTypes) {
			rapidjson::Value Formats(rapidjson::kArrayType);
			if (bIncludeExtendedReturnTypes) {
				Formats.PushBack(rapidjson::Value("void", Allocator), Allocator);
			}

			for (auto const& pszFormat : { "bool", "char", "uchar", "short", "ushort", "int", "uint", "long", "ulong", "longlong", "ulonglong", "float", "double", "address", "string" }) {
				Formats.PushBack(rapidjson::Value(pszFormat, Allocator), Allocator);
			}

			if (bIncludeExtendedReturnTypes) {
				Formats.PushBack(rapidjson::Value("stringaddress", Allocator), Allocator);
				Formats.PushBack(rapidjson::Value("stringarray", Allocator), Allocator);
			}

			return Formats;
		}

		rapidjson::Value MakeMemoryReadInputSchema(rapidjson::Document::AllocatorType& Allocator, const bool bWrite) {
			constexpr int kMaximumAbsoluteOffset = 4096;
			constexpr int kMaximumReadLength = 4096;

			rapidjson::Value Format = MakeTypedMCPProperty(Allocator, "string");
			Format.AddMember("enum", MakeMCPMemoryFormatList(Allocator, false), Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("address_ref", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("offset", MakeBoundedMCPIntegerProperty(Allocator, -kMaximumAbsoluteOffset, kMaximumAbsoluteOffset), Allocator);
			Properties.AddMember("format", Format, Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("address_ref", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("format", Allocator), Allocator);

			if (bWrite) {
				rapidjson::Value Value(rapidjson::kObjectType);
				Value.AddMember("description", rapidjson::Value("JSON value converted by the SourceJS memory helper.", Allocator), Allocator);
				Properties.AddMember("value", Value, Allocator);
				Required.PushBack(rapidjson::Value("value", Allocator), Allocator);

			} else {
				Properties.AddMember("length", MakeBoundedMCPIntegerProperty(Allocator, 1, kMaximumReadLength), Allocator);
				Required.PushBack(rapidjson::Value("length", Allocator), Allocator);
			}

			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeMemoryCallInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumArguments = 16;

			rapidjson::Value CallingConventions(rapidjson::kArrayType);
			for (auto const& pszConvention : { "cdecl", "thiscall", "stdcall", "fastcall" }) {
				CallingConventions.PushBack(rapidjson::Value(pszConvention, Allocator), Allocator);
			}

			rapidjson::Value CallingConvention = MakeNonEmptyMCPStringProperty(Allocator);
			CallingConvention.AddMember("enum", CallingConventions, Allocator);

			rapidjson::Value ReturnType = MakeNonEmptyMCPStringProperty(Allocator);
			ReturnType.AddMember("enum", MakeMCPMemoryFormatList(Allocator, true), Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("address_ref", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("calling_convention", CallingConvention, Allocator);
			Properties.AddMember("return_type", ReturnType, Allocator);
			for (auto const& pszName : { "argument_types", "arguments" }) {
				rapidjson::Value Array = MakeTypedMCPProperty(Allocator, "array");
				Array.AddMember("maxItems", kMaximumArguments, Allocator);
				Properties.AddMember(rapidjson::StringRef(pszName), Array, Allocator);
			}

			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			for (auto const& pszName : { "address_ref", "calling_convention", "argument_types", "arguments", "return_type" }) {
				Required.PushBack(rapidjson::Value(pszName, Allocator), Allocator);
			}

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeMemoryHookTypeProperty(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value HookTypes(rapidjson::kArrayType);
			HookTypes.PushBack(rapidjson::Value("pre", Allocator), Allocator);
			HookTypes.PushBack(rapidjson::Value("post", Allocator), Allocator);

			rapidjson::Value HookType = MakeTypedMCPProperty(Allocator, "string");
			HookType.AddMember("enum", HookTypes, Allocator);

			return HookType;
		}

		rapidjson::Value MakeMemoryHookCreateInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumArguments = 16;

			rapidjson::Value CallingConventions(rapidjson::kArrayType);
			for (auto const& pszConvention : { "cdecl", "thiscall", "stdcall", "fastcall" }) {
				CallingConventions.PushBack(rapidjson::Value(pszConvention, Allocator), Allocator);
			}

			rapidjson::Value CallingConvention = MakeTypedMCPProperty(Allocator, "string");
			CallingConvention.AddMember("enum", CallingConventions, Allocator);

			rapidjson::Value Formats = MakeMCPMemoryFormatList(Allocator, false);
			rapidjson::Value ReturnTypes(rapidjson::kArrayType);
			ReturnTypes.PushBack(rapidjson::Value("void", Allocator), Allocator);
			for (auto const& Format : Formats.GetArray()) {
				ReturnTypes.PushBack(rapidjson::Value(Format, Allocator), Allocator);
			}

			rapidjson::Value ReturnType = MakeTypedMCPProperty(Allocator, "string");
			ReturnType.AddMember("enum", ReturnTypes, Allocator);

			rapidjson::Value ArgumentType = MakeTypedMCPProperty(Allocator, "string");
			ArgumentType.AddMember("enum", Formats, Allocator);
			rapidjson::Value ArgumentTypes = MakeTypedMCPProperty(Allocator, "array");
			ArgumentTypes.AddMember("maxItems", kMaximumArguments, Allocator);
			ArgumentTypes.AddMember("items", ArgumentType, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("address_ref", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("calling_convention", CallingConvention, Allocator);
			Properties.AddMember("return_type", ReturnType, Allocator);
			Properties.AddMember("hook_type", MakeMemoryHookTypeProperty(Allocator), Allocator);
			Properties.AddMember("argument_types", ArgumentTypes, Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			for (auto const& pszName : { "address_ref", "hook_type", "calling_convention", "argument_types", "return_type" }) {
				Required.PushBack(rapidjson::Value(pszName, Allocator), Allocator);
			}

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeMemoryHookOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value ID = MakeTypedMCPProperty(Allocator, "integer");
			ID.AddMember("minimum", 1, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("id", ID, Allocator);
			for (auto const& pszName : { "address", "trampoline_address", "callback_mode" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "string"), Allocator);
			}

			Properties.AddMember("hook_type", MakeMemoryHookTypeProperty(Allocator), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			for (auto const& pszName : { "id", "address", "trampoline_address", "hook_type", "callback_mode" }) {
				Required.PushBack(rapidjson::Value(pszName, Allocator), Allocator);
			}

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeHookEnableInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			return MakeHookDisableInputSchema(Allocator);
		}

		rapidjson::Value MakeNativeHandleIssueInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			rapidjson::Value Required(rapidjson::kArrayType);
			for (auto const& pszName : { "entity_index", "serial" }) {
				rapidjson::Value Property = MakeTypedMCPProperty(Allocator, "integer");
				Property.AddMember("minimum", 0, Allocator);
				Properties.AddMember(rapidjson::StringRef(pszName), Property, Allocator);
				Required.PushBack(rapidjson::Value(pszName, Allocator), Allocator);
			}

			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeNativeHandleValidateInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("handle", MakeNonEmptyMCPStringProperty(Allocator), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("handle", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeNativeHandleOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			for (auto const& pszName : { "handle", "address_ref", "kind" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "string"), Allocator);
			}

			for (auto const& pszName : { "entity_index", "serial", "server_generation", "map_generation" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "integer"), Allocator);
			}

			Properties.AddMember("valid", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeNativeHandleListOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Handles = MakeTypedMCPProperty(Allocator, "array");
			Handles.AddMember("items", MakeNativeHandleOutputSchema(Allocator), Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("handles", Handles, Allocator);
			for (auto const& pszName : { "server_generation", "map_generation" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "integer"), Allocator);
			}

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeMinimumMCPIntegerProperty(rapidjson::Document::AllocatorType& Allocator, const int nMinimum) {
			rapidjson::Value Property = MakeTypedMCPProperty(Allocator, "integer");
			Property.AddMember("minimum", nMinimum, Allocator);

			return Property;
		}

		rapidjson::Value MakeStatusOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumPort = std::numeric_limits<std::uint16_t>::max();

			rapidjson::Value Properties(rapidjson::kObjectType);
			for (auto const& pszName : { "enabled", "public", "runtime_enabled", "native_enabled", "sourcejs_permissions_enabled" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			}

			for (auto const& pszName : { "bind", "endpoint", "authentication", "transport", "protocol_version" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "string"), Allocator);
			}

			Properties.AddMember("port", MakeBoundedMCPIntegerProperty(Allocator, 0, kMaximumPort), Allocator);
			for (auto const& pszName : { "queue_depth", "active_operations", "response_limit_bytes" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);
			}

			for (auto const& pszName : { "server_generation", "map_generation" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeMinimumMCPIntegerProperty(Allocator, 1), Allocator);
			}

			rapidjson::Value RateLimitProperties(rapidjson::kObjectType);
			for (auto const& pszName : { "requests", "window_seconds" }) {
				RateLimitProperties.AddMember(rapidjson::StringRef(pszName), MakeMinimumMCPIntegerProperty(Allocator, 1), Allocator);
			}

			rapidjson::Value RateLimit = MakeTypedMCPProperty(Allocator, "object");
			RateLimit.AddMember("properties", RateLimitProperties, Allocator);
			Properties.AddMember("rate_limit", RateLimit, Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeCVarGetInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Schema = MakeNameObjectSchema(Allocator);
			Schema["properties"]["name"]["description"].SetString("Engine console variable name.", Allocator);

			return Schema;
		}

		rapidjson::Value MakeCVarListInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumPageEntries = 256;

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("limit", MakeBoundedMCPIntegerProperty(Allocator, 1, kMaximumPageEntries), Allocator);
			Properties.AddMember("filter", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("cursor", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeCVarSetInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			rapidjson::Value Required(rapidjson::kArrayType);
			for (auto const& pszName : { "name", "value" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeNonEmptyMCPStringProperty(Allocator), Allocator);
				Required.PushBack(rapidjson::Value(pszName, Allocator), Allocator);
			}

			Properties.AddMember("last_error", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeConsoleExecuteInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Command = MakeNonEmptyMCPStringProperty(Allocator);
			Command.AddMember("description", rapidjson::Value("Complete Source Engine server command line.", Allocator), Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("command", Command, Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("command", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeMapChangeInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumDelaySeconds = 3600;

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("map", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("landmark", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("delay_seconds", MakeBoundedMCPIntegerProperty(Allocator, 0, kMaximumDelaySeconds), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("map", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeMapCycleFileInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("file", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("file", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeCVarOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			for (auto const& pszName : { "name", "value", "old_value", "help" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "string"), Allocator);
			}

			Properties.AddMember("changed", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("operation_id", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeVersionOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			for (auto const& pszName : { "version", "platform", "arch", "sdk", "runtime" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "string"), Allocator);
			}

			Properties.AddMember("loaded", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeServerStatusOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("connected", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			for (auto const& pszName : { "map", "game_dir" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "string"), Allocator);
			}

			for (auto const& pszName : { "max_clients", "max_entities", "tickcount" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "integer"), Allocator);
			}

			for (auto const& pszName : { "curtime", "interval_per_tick" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "number"), Allocator);
			}

			for (auto const& pszName : { "server_generation", "map_generation" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeMinimumMCPIntegerProperty(Allocator, 1), Allocator);
			}

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeRoundStatusOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Schema = MakeServerStatusOutputSchema(Allocator);
			rapidjson::Value& Properties = Schema["properties"];
			for (auto const& pszName : { "round_state", "pause_state" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "string"), Allocator);
			}

			for (auto const& pszName : { "restart_supported", "pause_supported" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			}

			return Schema;
		}

		rapidjson::Value MakeMapCurrentOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("map", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			for (auto const& pszName : { "server_generation", "map_generation" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeMinimumMCPIntegerProperty(Allocator, 1), Allocator);
			}

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeBooleanOutputSchema(rapidjson::Document::AllocatorType& Allocator, char const* const pszFieldName) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember(rapidjson::StringRef(pszFieldName), MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("operation_id", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeListOutputSchema(rapidjson::Document::AllocatorType& Allocator, char const* const pszFieldName) {
			rapidjson::Value ItemSchema = MakeTypedMCPProperty(Allocator, "object");
			ItemSchema.AddMember("additionalProperties", true, Allocator);

			rapidjson::Value Items = MakeTypedMCPProperty(Allocator, "array");
			Items.AddMember("items", ItemSchema, Allocator);

			rapidjson::Value CursorTypes(rapidjson::kArrayType);
			CursorTypes.PushBack(rapidjson::Value("integer", Allocator), Allocator);
			CursorTypes.PushBack(rapidjson::Value("null", Allocator), Allocator);

			rapidjson::Value NextCursor(rapidjson::kObjectType);
			NextCursor.AddMember("type", CursorTypes, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember(rapidjson::StringRef(pszFieldName), Items, Allocator);
			Properties.AddMember("next_cursor", NextCursor, Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeStringListOutputSchema(rapidjson::Document::AllocatorType& Allocator, char const* const pszFieldName) {
			rapidjson::Value Items = MakeTypedMCPProperty(Allocator, "array");
			Items.AddMember("items", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember(rapidjson::StringRef(pszFieldName), Items, Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakePolicyOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("public_requires_bearer", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("local_auth", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("scopes", MakeTypedMCPProperty(Allocator, "array"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeAuthStatusOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("configured", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("mode", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("source", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Scopes = MakeTypedMCPProperty(Allocator, "array");
			Scopes.AddMember("items", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("scopes", Scopes, Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeSourceJSAuthStatusOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("runtime_initialized", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("backend", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeMiniFastDLStatusOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("enabled", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("asset_count", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);
			Properties.AddMember("transport", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeProfilerStatusOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			for (auto const& pszName : { "recording", "tracy_connected", "export_pending", "export_finished", "export_successful" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			}

			for (auto const& pszName : { "export_format", "export_message" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "string"), Allocator);
			}

			Properties.AddMember("completed_samples", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeProfilerReportInputSchema(rapidjson::Document::AllocatorType& Allocator, const bool bRequireName) {
			constexpr int kMaximumReportRows = 30;

			rapidjson::Value SortMetrics(rapidjson::kArrayType);
			for (auto const& pszMetric : { "total", "self", "p95", "max", "calls" }) {
				SortMetrics.PushBack(rapidjson::Value(pszMetric, Allocator), Allocator);
			}

			rapidjson::Value Sort = MakeTypedMCPProperty(Allocator, "string");
			Sort.AddMember("enum", SortMetrics, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			if (bRequireName) {
				Properties.AddMember("name", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			}

			Properties.AddMember("sort", Sort, Allocator);
			Properties.AddMember("limit", MakeBoundedMCPIntegerProperty(Allocator, 1, kMaximumReportRows), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			if (bRequireName) {
				rapidjson::Value Required(rapidjson::kArrayType);
				Required.PushBack(rapidjson::Value("name", Allocator), Allocator);
				Schema.AddMember("required", Required, Allocator);
			}

			return Schema;
		}

		rapidjson::Value MakeProfilerReportOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value RowProperties(rapidjson::kObjectType);
			RowProperties.AddMember("name", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			RowProperties.AddMember("calls", MakeTypedMCPProperty(Allocator, "integer"), Allocator);
			for (auto const& pszMetric : { "total_ms", "self_ms", "p95_ms", "max_ms" }) {
				RowProperties.AddMember(rapidjson::StringRef(pszMetric), MakeTypedMCPProperty(Allocator, "number"), Allocator);
			}

			rapidjson::Value Row = MakeTypedMCPProperty(Allocator, "object");
			Row.AddMember("properties", RowProperties, Allocator);

			rapidjson::Value Rows = MakeTypedMCPProperty(Allocator, "array");
			Rows.AddMember("items", Row, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("capture_available", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("sample_count", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);
			Properties.AddMember("dropped_samples", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);
			Properties.AddMember("rows", Rows, Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeProfilerExportInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr char kExportNamePattern[] = "^[A-Za-z0-9_-]{1,64}$";

			rapidjson::Value Formats(rapidjson::kArrayType);
			Formats.PushBack(rapidjson::Value("perfetto", Allocator), Allocator);
			Formats.PushBack(rapidjson::Value("cpuprofile", Allocator), Allocator);

			rapidjson::Value Format = MakeTypedMCPProperty(Allocator, "string");
			Format.AddMember("enum", Formats, Allocator);

			rapidjson::Value Name = MakeTypedMCPProperty(Allocator, "string");
			Name.AddMember("pattern", rapidjson::Value(kExportNamePattern, Allocator), Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("format", Format, Allocator);
			Properties.AddMember("name", Name, Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("format", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeProfilerExportOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			for (auto const& pszName : { "queued", "pending", "finished", "successful" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			}

			Properties.AddMember("format", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("message", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeV8ProfilerStartInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumDurationSeconds = 300;

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("plugin", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("duration_seconds", MakeBoundedMCPIntegerProperty(Allocator, 1, kMaximumDurationSeconds), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("plugin", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeV8ProfilerStatusOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("recording", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("runtime_initialized", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("plugin", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("completed_samples", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeTracyStatusOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			for (auto const& pszName : { "available", "enabled", "connected" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			}

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeProfilerStartInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumDurationSeconds = 300;

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("duration_seconds", MakeBoundedMCPIntegerProperty(Allocator, 1, kMaximumDurationSeconds), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeMiniFastDLEnableInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumPort = std::numeric_limits<std::uint16_t>::max();

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("port", MakeBoundedMCPIntegerProperty(Allocator, 1, kMaximumPort), Allocator);
			Properties.AddMember("public", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("enable_bz2", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeLimitInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumPageEntries = 256;

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("limit", MakeBoundedMCPIntegerProperty(Allocator, 1, kMaximumPageEntries), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeMapListInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Sources(rapidjson::kArrayType);
			Sources.PushBack(rapidjson::Value("GAME", Allocator), Allocator);

			rapidjson::Value Source = MakeTypedMCPProperty(Allocator, "string");
			Source.AddMember("enum", Sources, Allocator);

			rapidjson::Value Schema = MakeLimitInputSchema(Allocator);
			rapidjson::Value& Properties = Schema["properties"];
			Properties.AddMember("source", Source, Allocator);
			Properties.AddMember("filter", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("cursor", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);

			return Schema;
		}

		rapidjson::Value MakeMapListOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value CursorTypes(rapidjson::kArrayType);
			CursorTypes.PushBack(rapidjson::Value("integer", Allocator), Allocator);
			CursorTypes.PushBack(rapidjson::Value("null", Allocator), Allocator);

			rapidjson::Value NextCursor(rapidjson::kObjectType);
			NextCursor.AddMember("type", CursorTypes, Allocator);

			rapidjson::Value Schema = MakeStringListOutputSchema(Allocator, "maps");
			Schema["properties"].AddMember("next_cursor", NextCursor, Allocator);

			return Schema;
		}

		rapidjson::Value MakeLimitCursorInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Schema = MakeLimitInputSchema(Allocator);
			Schema["properties"].AddMember("cursor", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);

			return Schema;
		}

		rapidjson::Value MakeAuditQueryInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMinimumHTTPStatusCode = 100;
			constexpr int kMaximumHTTPStatusCode = 599;

			rapidjson::Value Schema = MakeLimitCursorInputSchema(Allocator);
			rapidjson::Value& Properties = Schema["properties"];
			Properties.AddMember("principal", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("operation", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("status", MakeBoundedMCPIntegerProperty(Allocator, kMinimumHTTPStatusCode, kMaximumHTTPStatusCode), Allocator);

			return Schema;
		}

		rapidjson::Value MakeEventQueryInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumFilterLength = 256;

			rapidjson::Value Filter = MakeTypedMCPProperty(Allocator, "string");
			Filter.AddMember("maxLength", kMaximumFilterLength, Allocator);

			rapidjson::Value Schema = MakeLimitCursorInputSchema(Allocator);
			rapidjson::Value& Properties = Schema["properties"];
			Properties.AddMember("topic", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("filter", Filter, Allocator);
			Properties.AddMember("from", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);
			Properties.AddMember("to", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);

			return Schema;
		}

		rapidjson::Value MakeEventReplayInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumRateLimit = 1000;

			rapidjson::Value Schema = MakeEventQueryInputSchema(Allocator);
			Schema["properties"].AddMember("rate_limit", MakeBoundedMCPIntegerProperty(Allocator, 1, kMaximumRateLimit), Allocator);

			return Schema;
		}

		rapidjson::Value MakeEventEmitInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("topic", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("payload", MakeTypedMCPProperty(Allocator, "object"), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("topic", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("payload", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeStringTableListInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumPageEntries = 256;

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("filter", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("limit", MakeBoundedMCPIntegerProperty(Allocator, 1, kMaximumPageEntries), Allocator);
			Properties.AddMember("cursor", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeStringTableGetInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Index = MakeMinimumMCPIntegerProperty(Allocator, 0);
			Index.AddMember("description", rapidjson::Value("Entry index. Supply index or a nonempty key.", Allocator), Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("table", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("index", Index, Allocator);
			Properties.AddMember("key", MakeTypedMCPProperty(Allocator, "string", "Entry key. Supply a nonempty key or index."), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("table", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeStringTableAddInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			rapidjson::Value Required(rapidjson::kArrayType);
			for (auto const& pszName : { "table", "value" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeNonEmptyMCPStringProperty(Allocator), Allocator);
				Required.PushBack(rapidjson::Value(pszName, Allocator), Allocator);
			}

			Properties.AddMember("userdata", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeConsoleHistoryInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			return MakeLimitCursorInputSchema(Allocator);
		}

		rapidjson::Value MakeClientGetInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("client_id", MakeNonEmptyMCPStringProperty(Allocator), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("client_id", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeClientRevokeInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Schema = MakeClientGetInputSchema(Allocator);
			rapidjson::Value& Properties = Schema["properties"];
			Properties.AddMember("reason", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			return Schema;
		}

		rapidjson::Value MakeConfirmOnlyInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeAuthNamedMutationInputSchema(rapidjson::Document::AllocatorType& Allocator, char const* const pszSubjectFieldName, char const* const pszTargetFieldName) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			rapidjson::Value Required(rapidjson::kArrayType);
			for (auto const& pszName : { pszSubjectFieldName, pszTargetFieldName }) {
				Properties.AddMember(rapidjson::Value(pszName, Allocator), MakeNonEmptyMCPStringProperty(Allocator), Allocator);
				Required.PushBack(rapidjson::Value(pszName, Allocator), Allocator);
			}

			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeAuthPlayerPermissionInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			return MakeAuthNamedMutationInputSchema(Allocator, "network_id", "permission");
		}

		rapidjson::Value MakeAuthPlayerParentInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			return MakeAuthNamedMutationInputSchema(Allocator, "network_id", "parent");
		}

		rapidjson::Value MakeAuthParentPermissionInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			return MakeAuthNamedMutationInputSchema(Allocator, "parent", "permission");
		}

		rapidjson::Value MakeAuthParentParentInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			return MakeAuthNamedMutationInputSchema(Allocator, "parent", "inherited_parent");
		}

		constexpr int kMaximumMCPAuthListPageEntries = 256;

		rapidjson::Value MakeAuthPlayerListInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("network_id", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("permission", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("limit", MakeBoundedMCPIntegerProperty(Allocator, 1, kMaximumMCPAuthListPageEntries), Allocator);
			Properties.AddMember("cursor", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeAuthParentListInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("parent", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("limit", MakeBoundedMCPIntegerProperty(Allocator, 1, kMaximumMCPAuthListPageEntries), Allocator);
			Properties.AddMember("cursor", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeOperationGetInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("operation_id", MakeNonEmptyMCPStringProperty(Allocator), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("operation_id", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeOperationOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumProgressPercent = 100;

			rapidjson::Value Properties(rapidjson::kObjectType);
			for (auto const& pszName : { "operation_id", "tool", "state", "phase" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "string"), Allocator);
			}

			Properties.AddMember("status", MakeTypedMCPProperty(Allocator, "integer"), Allocator);
			Properties.AddMember("progress", MakeBoundedMCPIntegerProperty(Allocator, 0, kMaximumProgressPercent), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeCommandExecuteInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Arguments = MakeTypedMCPProperty(Allocator, "array");
			Arguments.AddMember("items", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("name", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("arguments", Arguments, Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("name", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeCommandDescribeOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("found", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("name", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("help", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakePlayerReferenceInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("entity_index", MakeMinimumMCPIntegerProperty(Allocator, 1), Allocator);
			Properties.AddMember("serial", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("entity_index", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakePlayerFindInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("query", MakeNonEmptyMCPStringProperty(Allocator), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("query", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakePlayerActionInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Schema = MakePlayerReferenceInputSchema(Allocator);
			Schema["properties"].AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			return Schema;
		}

		rapidjson::Value MakePlayerOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("found", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			for (auto const& pszName : { "entity_index", "serial", "user_id", "team", "health", "max_health", "server_generation", "map_generation" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "integer"), Allocator);
			}

			Properties.AddMember("name", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("network_id", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("fake_client", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("dead", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeEntityReferenceInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("entity_index", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);
			Properties.AddMember("serial", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("entity_index", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeEntityFindInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Schema = MakeLimitInputSchema(Allocator);
			rapidjson::Value& Properties = Schema["properties"];
			Properties.AddMember("class_name", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("filter", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			return Schema;
		}

		rapidjson::Value MakeEntityRemoveInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Schema = MakeEntityReferenceInputSchema(Allocator);
			rapidjson::Value& Properties = Schema["properties"];
			Properties.AddMember("reason", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			return Schema;
		}

		rapidjson::Value MakeEntitySpawnInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("class_name", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("class_name", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeEntityReadPropertyInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Schema = MakeEntityReferenceInputSchema(Allocator);
			Schema["properties"].AddMember("property", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Schema["required"].PushBack(rapidjson::Value("property", Allocator), Allocator);

			return Schema;
		}

		rapidjson::Value MakeEntityWritePropertyInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Schema = MakeEntityReadPropertyInputSchema(Allocator);
			rapidjson::Value& Properties = Schema["properties"];
			Properties.AddMember("value", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Schema["required"].PushBack(rapidjson::Value("value", Allocator), Allocator);

			return Schema;
		}

		rapidjson::Value MakeEntityInputInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumDelaySeconds = 3600;

			rapidjson::Value Delay = MakeTypedMCPProperty(Allocator, "number");
			Delay.AddMember("minimum", 0, Allocator);
			Delay.AddMember("maximum", kMaximumDelaySeconds, Allocator);

			rapidjson::Value Schema = MakeEntityReferenceInputSchema(Allocator);
			rapidjson::Value& Properties = Schema["properties"];
			Properties.AddMember("input", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("value", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("delay_seconds", Delay, Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Schema["required"].PushBack(rapidjson::Value("input", Allocator), Allocator);

			return Schema;
		}

		rapidjson::Value MakeEntityDataMapWriteInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value DataTypes(rapidjson::kArrayType);
			for (auto const& pszType : { "int", "float", "string", "bool" }) {
				DataTypes.PushBack(rapidjson::Value(pszType, Allocator), Allocator);
			}

			rapidjson::Value Type = MakeTypedMCPProperty(Allocator, "string");
			Type.AddMember("enum", DataTypes, Allocator);

			rapidjson::Value Schema = MakeEntityReferenceInputSchema(Allocator);
			rapidjson::Value& Properties = Schema["properties"];
			Properties.AddMember("property", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("value", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("type", Type, Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value& Required = Schema["required"];
			Required.PushBack(rapidjson::Value("property", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("value", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("type", Allocator), Allocator);

			return Schema;
		}

		rapidjson::Value MakeSoundPlayInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumPitch = 255;
			constexpr int kMaximumRecipients = 64;

			rapidjson::Value Volume = MakeTypedMCPProperty(Allocator, "number");
			Volume.AddMember("minimum", 0.0, Allocator);
			Volume.AddMember("maximum", 1.0, Allocator);

			rapidjson::Value Recipients = MakeTypedMCPProperty(Allocator, "array");
			Recipients.AddMember("maxItems", kMaximumRecipients, Allocator);
			Recipients.AddMember("items", MakeMinimumMCPIntegerProperty(Allocator, 1), Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("sample", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("entity_index", MakeMinimumMCPIntegerProperty(Allocator, -1), Allocator);
			Properties.AddMember("volume", Volume, Allocator);
			Properties.AddMember("pitch", MakeBoundedMCPIntegerProperty(Allocator, 0, kMaximumPitch), Allocator);
			Properties.AddMember("recipients", Recipients, Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("sample", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeMCPTransformVectorProperty(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			rapidjson::Value Required(rapidjson::kArrayType);
			for (auto const& pszComponent : { "X", "Y", "Z" }) {
				Properties.AddMember(rapidjson::StringRef(pszComponent), MakeTypedMCPProperty(Allocator, "number"), Allocator);
				Required.PushBack(rapidjson::Value(pszComponent, Allocator), Allocator);
			}

			rapidjson::Value Vector = MakeEmptyObjectSchema(Allocator);
			Vector.AddMember("properties", Properties, Allocator);
			Vector.AddMember("required", Required, Allocator);

			return Vector;
		}

		rapidjson::Value MakeEntityTeleportInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Schema = MakeEntityReferenceInputSchema(Allocator);
			rapidjson::Value& Properties = Schema["properties"];
			for (auto const& pszName : { "origin", "angles", "velocity" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeMCPTransformVectorProperty(Allocator), Allocator);
			}

			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Schema.AddMember("description", rapidjson::Value("Supply at least one of origin, angles, or velocity.", Allocator), Allocator);

			return Schema;
		}

		rapidjson::Value MakeEntityFireOutputInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumDelaySeconds = 3600;

			rapidjson::Value Delay = MakeTypedMCPProperty(Allocator, "number");
			Delay.AddMember("minimum", 0, Allocator);
			Delay.AddMember("maximum", kMaximumDelaySeconds, Allocator);

			rapidjson::Value Schema = MakeEntityReferenceInputSchema(Allocator);
			rapidjson::Value& Properties = Schema["properties"];
			Properties.AddMember("output", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("value", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("delay_seconds", Delay, Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Schema["required"].PushBack(rapidjson::Value("output", Allocator), Allocator);

			return Schema;
		}

		rapidjson::Value MakeEffectPlayerIndexesProperty(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumRecipients = 64;

			rapidjson::Value Players = MakeTypedMCPProperty(Allocator, "array");
			Players.AddMember("maxItems", kMaximumRecipients, Allocator);
			Players.AddMember("items", MakeMinimumMCPIntegerProperty(Allocator, 1), Allocator);

			return Players;
		}

		void AddEffectInputOptions(rapidjson::Value& Properties, rapidjson::Document::AllocatorType& Allocator) {
			constexpr double kMaximumDelaySeconds = 3600.0;

			rapidjson::Value Delay = MakeTypedMCPProperty(Allocator, "number");
			Delay.AddMember("minimum", 0.0, Allocator);
			Delay.AddMember("maximum", kMaximumDelaySeconds, Allocator);

			Properties.AddMember("delay_seconds", Delay, Allocator);
			Properties.AddMember("reliable", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);
		}

		rapidjson::Value MakeTemporaryEntityInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Fields = MakeTypedMCPProperty(Allocator, "object");
			Fields.AddMember("additionalProperties", true, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("type", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("fields", Fields, Allocator);
			Properties.AddMember("recipients", MakeEffectPlayerIndexesProperty(Allocator), Allocator);
			AddEffectInputOptions(Properties, Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("type", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeParticleEffectInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumEffectNameLength = 256;

			rapidjson::Value Fields = MakeTypedMCPProperty(Allocator, "object");
			Fields.AddMember("additionalProperties", true, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("effect", MakeBoundedMCPStringProperty(Allocator, 1, kMaximumEffectNameLength), Allocator);
			Properties.AddMember("origin", MakeMCPTransformVectorProperty(Allocator), Allocator);
			Properties.AddMember("angles", MakeMCPTransformVectorProperty(Allocator), Allocator);
			Properties.AddMember("targets", MakeEffectPlayerIndexesProperty(Allocator), Allocator);
			Properties.AddMember("fields", Fields, Allocator);
			AddEffectInputOptions(Properties, Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("effect", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakePrecacheAddInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value ResourceTypes(rapidjson::kArrayType);
			for (auto const& pszType : { "model", "generic", "decal", "sound" }) {
				ResourceTypes.PushBack(rapidjson::Value(pszType, Allocator), Allocator);
			}

			rapidjson::Value ResourceType = MakeTypedMCPProperty(Allocator, "string");
			ResourceType.AddMember("enum", ResourceTypes, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("resource_type", ResourceType, Allocator);
			Properties.AddMember("path", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("preload", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("ui_sound", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("resource_type", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("path", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakePlayerMessageInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("entity_index", MakeMinimumMCPIntegerProperty(Allocator, 1), Allocator);
			Properties.AddMember("message", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("entity_index", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("message", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakePlayerManyMessageInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumRecipients = 64;

			rapidjson::Value EntityIndexes = MakeTypedMCPProperty(Allocator, "array");
			EntityIndexes.AddMember("minItems", 1, Allocator);
			EntityIndexes.AddMember("maxItems", kMaximumRecipients, Allocator);
			EntityIndexes.AddMember("items", MakeMinimumMCPIntegerProperty(Allocator, 1), Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("entity_indices", EntityIndexes, Allocator);
			Properties.AddMember("message", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("entity_indices", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("message", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeMessageSendInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumRecipients = 64;
			constexpr int kMaximumMessageLength = 1024;

			rapidjson::Value MessageTypes(rapidjson::kArrayType);
			for (auto const& pszType : { "say_text", "say_text2", "client_console" }) {
				MessageTypes.PushBack(rapidjson::Value(pszType, Allocator), Allocator);
			}

			rapidjson::Value MessageType = MakeTypedMCPProperty(Allocator, "string");
			MessageType.AddMember("enum", MessageTypes, Allocator);

			rapidjson::Value RecipientIndexes = MakeTypedMCPProperty(Allocator, "array");
			RecipientIndexes.AddMember("minItems", 1, Allocator);
			RecipientIndexes.AddMember("maxItems", kMaximumRecipients, Allocator);
			RecipientIndexes.AddMember("items", MakeMinimumMCPIntegerProperty(Allocator, 1), Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("message_type", MessageType, Allocator);
			Properties.AddMember("recipient_indices", RecipientIndexes, Allocator);
			Properties.AddMember("message", MakeBoundedMCPStringProperty(Allocator, 1, kMaximumMessageLength), Allocator);
			Properties.AddMember("sender_index", MakeMinimumMCPIntegerProperty(Allocator, 0), Allocator);
			Properties.AddMember("chat", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("message_type", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("recipient_indices", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("message", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakePlayerSlapInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumDamage = 1000;

			rapidjson::Value Schema = MakePlayerActionInputSchema(Allocator);
			Schema["properties"].AddMember("damage", MakeBoundedMCPIntegerProperty(Allocator, 0, kMaximumDamage), Allocator);

			return Schema;
		}

		rapidjson::Value MakePlayerVoiceTargetSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			rapidjson::Value Required(rapidjson::kArrayType);
			for (auto const& pszName : { "receiver_index", "sender_index" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeMinimumMCPIntegerProperty(Allocator, 1), Allocator);
				Required.PushBack(rapidjson::Value(pszName, Allocator), Allocator);
			}

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakePlayerVoiceInputSchema(rapidjson::Document::AllocatorType& Allocator, const bool bProximity) {
			rapidjson::Value Schema = MakePlayerVoiceTargetSchema(Allocator);
			rapidjson::Value& Properties = Schema["properties"];
			char const* const pszStateName = bProximity ? "proximity" : "listen";
			Properties.AddMember(rapidjson::StringRef(pszStateName), MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			return Schema;
		}

		rapidjson::Value MakePlayerVoiceActionInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumTargets = 64;

			rapidjson::Value Targets = MakeTypedMCPProperty(Allocator, "array");
			Targets.AddMember("minItems", 1, Allocator);
			Targets.AddMember("maxItems", kMaximumTargets, Allocator);
			Targets.AddMember("items", MakePlayerVoiceTargetSchema(Allocator), Allocator);

			rapidjson::Value Actions(rapidjson::kArrayType);
			for (auto const& pszAction : { "listen", "mute", "proximity_on", "proximity_off" }) {
				Actions.PushBack(rapidjson::Value(pszAction, Allocator), Allocator);
			}

			rapidjson::Value Action = MakeTypedMCPProperty(Allocator, "string");
			Action.AddMember("enum", Actions, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("targets", Targets, Allocator);
			Properties.AddMember("action", Action, Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("targets", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("action", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeListenerRemoveInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMinimumListenerIDLength = 7;

			rapidjson::Value ListenerID = MakeTypedMCPProperty(Allocator, "string");
			ListenerID.AddMember("minLength", kMinimumListenerIDLength, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("listener_id", ListenerID, Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("listener_id", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		constexpr int kMaximumMCPBanDurationSeconds = 31'536'000;

		rapidjson::Value MakePlayerModerationInputSchema(rapidjson::Document::AllocatorType& Allocator, const bool bMultiplePlayers) {
			constexpr int kMaximumTargets = 64;

			char const* const pszTargetFieldName = bMultiplePlayers ? "entity_indices" : "entity_index";
			rapidjson::Value Target = MakeMinimumMCPIntegerProperty(Allocator, 1);
			if (bMultiplePlayers) {
				rapidjson::Value Targets = MakeTypedMCPProperty(Allocator, "array");
				Targets.AddMember("minItems", 1, Allocator);
				Targets.AddMember("maxItems", kMaximumTargets, Allocator);
				Targets.AddMember("items", Target, Allocator);
				Target = std::move(Targets);
			}

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember(rapidjson::StringRef(pszTargetFieldName), Target, Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("reason", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value(pszTargetFieldName, Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakePlayerManyKickInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			return MakePlayerModerationInputSchema(Allocator, true);
		}

		rapidjson::Value MakePlayerManyBanInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Schema = MakePlayerManyKickInputSchema(Allocator);
			Schema["properties"].AddMember("duration_seconds", MakeBoundedMCPIntegerProperty(Allocator, 0, kMaximumMCPBanDurationSeconds), Allocator);

			return Schema;
		}

		rapidjson::Value MakePlayerKickInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			return MakePlayerModerationInputSchema(Allocator, false);
		}

		rapidjson::Value MakePlayerBanInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Schema = MakePlayerKickInputSchema(Allocator);
			Schema["properties"].AddMember("duration_seconds", MakeBoundedMCPIntegerProperty(Allocator, 0, kMaximumMCPBanDurationSeconds), Allocator);

			return Schema;
		}

		rapidjson::Value MakePlayerUnbanInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("network_id", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("reason", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("network_id", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakePlayerRenameInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("entity_index", MakeMinimumMCPIntegerProperty(Allocator, 1), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("name", MakeNonEmptyMCPStringProperty(Allocator), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("entity_index", Allocator), Allocator);
			Required.PushBack(rapidjson::Value("name", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakePlayerChatInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Schema = MakePlayerMessageInputSchema(Allocator);
			Schema["properties"].AddMember("public", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);

			return Schema;
		}

		rapidjson::Value MakeDelayInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumDelaySeconds = 3600;

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("delay_seconds", MakeBoundedMCPIntegerProperty(Allocator, 0, kMaximumDelaySeconds), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeDurationInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumDurationSeconds = 3600;

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("duration_seconds", MakeBoundedMCPIntegerProperty(Allocator, 0, kMaximumDurationSeconds), Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeEntityOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("found", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("stale", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			for (auto const& pszName : { "entity_index", "serial", "server_generation", "map_generation" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "integer"), Allocator);
			}

			Properties.AddMember("classname", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeRuntimeInspectInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumDepth = 8;

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("module", MakeNonEmptyMCPStringProperty(Allocator), Allocator);
			Properties.AddMember("export", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			Properties.AddMember("depth", MakeBoundedMCPIntegerProperty(Allocator, 0, kMaximumDepth), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("module", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeRuntimeInspectOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			for (auto const& pszName : { "module", "export", "type" }) {
				Properties.AddMember(rapidjson::StringRef(pszName), MakeTypedMCPProperty(Allocator, "string"), Allocator);
			}

			Properties.AddMember("found", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);

			rapidjson::Value Schema = MakeTypedMCPProperty(Allocator, "object");
			Schema.AddMember("additionalProperties", true, Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeCapabilitiesInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("include_optional", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("include_permissions", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		constexpr int kMaximumMCPAPISelectorLength = 256;

		rapidjson::Value MakeAPISearchInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumResults = 256;

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("query", MakeBoundedMCPStringProperty(Allocator, 1, kMaximumMCPAPISelectorLength), Allocator);
			for (auto const& pszName : { "module", "kind" }) {
				rapidjson::Value Filter = MakeTypedMCPProperty(Allocator, "string");
				Filter.AddMember("maxLength", kMaximumMCPAPISelectorLength, Allocator);
				Properties.AddMember(rapidjson::StringRef(pszName), Filter, Allocator);
			}

			Properties.AddMember("limit", MakeBoundedMCPIntegerProperty(Allocator, 1, kMaximumResults), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("query", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeAPIReadInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("module", MakeBoundedMCPStringProperty(Allocator, 1, kMaximumMCPAPISelectorLength), Allocator);
			Properties.AddMember("section", MakeBoundedMCPStringProperty(Allocator, 1, kMaximumMCPAPISelectorLength), Allocator);
			Properties.AddMember("include_examples", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);

			rapidjson::Value Required(rapidjson::kArrayType);
			Required.PushBack(rapidjson::Value("module", Allocator), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);
			Schema.AddMember("required", Required, Allocator);

			return Schema;
		}

		rapidjson::Value MakeOperationCancelInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumReasonLength = 256;

			rapidjson::Value Reason = MakeTypedMCPProperty(Allocator, "string");
			Reason.AddMember("maxLength", kMaximumReasonLength, Allocator);

			rapidjson::Value Schema = MakeOperationGetInputSchema(Allocator);
			rapidjson::Value& Properties = Schema["properties"];
			Properties.AddMember("reason", Reason, Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			return Schema;
		}

		rapidjson::Value MakeRuntimeSnapshotInputSchema(rapidjson::Document::AllocatorType& Allocator) {
			constexpr int kMaximumDestinationLength = 256;

			rapidjson::Value Destination = MakeTypedMCPProperty(Allocator, "string");
			Destination.AddMember("maxLength", kMaximumDestinationLength, Allocator);

			rapidjson::Value Properties(rapidjson::kObjectType);
			Properties.AddMember("include_modules", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("include_plugins", MakeTypedMCPProperty(Allocator, "boolean"), Allocator);
			Properties.AddMember("destination", Destination, Allocator);
			Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);

			rapidjson::Value Schema = MakeEmptyObjectSchema(Allocator);
			Schema.AddMember("properties", Properties, Allocator);

			return Schema;
		}

		rapidjson::Value MakeRecordOutputSchema(rapidjson::Document::AllocatorType& Allocator) {
			rapidjson::Value Schema = MakeTypedMCPProperty(Allocator, "object");
			Schema.AddMember("additionalProperties", true, Allocator);

			return Schema;
		}

		char const* GetMCPToolCatalogScope(std::string_view strvName, const bool bReadOnly) noexcept {
			constexpr std::array<std::string_view, 14> kAdministrativeTools {
				"mcp.clients.list", "mcp.clients.get", "mcp.clients.revoke", "mcp.policy.get", "mcp.policy.reload", "mcp.auth.rotate",
				"mcp.audit.query", "sourcejs.auth.players.list", "sourcejs.auth.parents.list", "sourcejs.files.list", "sourcejs.files.read",
				"sourcejs.files.write", "sourcejs.files.delete", "sourcejs.listeners.remove"
			};
			constexpr std::array<std::string_view, 12> kAdministrativeMutations {
				"sourcejs.selfcheck", "sourcejs.runtime.gc", "sourcejs.runtime.snapshot", "sourcejs.profiler.stop", "sourcejs.profiler.reset",
				"sourcejs.profiler.export", "sourcejs.profiler.v8.start", "sourcejs.profiler.v8.stop", "sourcejs.profiler.tracy.enable",
				"sourcejs.profiler.tracy.disable", "sourcejs.config.set", "sourcejs.config.reload"
			};
			constexpr std::array<std::string_view, 21> kObserveTools {
				"sourcejs.logs.read", "sourcejs.errors.read", "sourcejs.operations.get", "sourcejs.listeners.list", "sourcejs.events.query",
				"sourcejs.events.replay", "sourcejs.profiler.status", "sourcejs.profiler.top", "sourcejs.profiler.show", "sourcejs.profiler.v8.status",
				"sourcejs.profiler.tracy.status", "engine.console.history", "engine.map.history", "engine.players.list", "engine.players.get",
				"engine.players.find", "engine.entities.list", "engine.entities.get", "engine.entities.find", "engine.entities.details",
				"engine.entities.read_prop"
			};
			constexpr std::array<std::string_view, 19> kControlTools {
				"sourcejs.operations.cancel", "sourcejs.commands.execute", "sourcejs.events.emit", "engine.console.execute", "engine.cvars.set",
				"engine.cvars.reset", "engine.round.restart", "engine.server.pause", "engine.server.unpause", "engine.stringtables.add",
				"engine.entities.remove", "engine.entities.spawn", "engine.entities.write_prop", "engine.entities.input",
				"engine.entities.write_datamap", "engine.sound.play", "engine.effects.particle", "engine.effects.temp_entity", "engine.precache.add"
			};
			constexpr std::array<std::string_view, 6> kNativeTools {
				"sourcejs.gamedata.list", "sourcejs.gamedata.resolve", "sourcejs.hooks.list", "sourcejs.hooks.create", "sourcejs.hooks.enable",
				"sourcejs.hooks.disable"
			};

			if (strvName == "sourcejs.files.delete") {
				return "sourcejs.root";
			}

			auto IsListed = [strvName](auto const& arrTools) {
				return std::find(arrTools.begin(), arrTools.end(), strvName) != arrTools.end();
			};
			if (IsListed(kAdministrativeTools)) {
				return "sourcejs.admin";
			}

			if (!bReadOnly) {
				const bool bAdministrativeNamespaceMutation =
					(strvName.starts_with("sourcejs.auth.") && (strvName != "sourcejs.auth.status") && !strvName.ends_with(".list"))
					|| strvName.starts_with("sourcejs.minifastdl.")
					|| strvName.starts_with("sourcejs.profiler.start")
					|| ((strvName.starts_with("sourcejs.plugins.") || strvName.starts_with("sourcejs.extensions.")) && !strvName.ends_with(".list"));
				if (bAdministrativeNamespaceMutation || IsListed(kAdministrativeMutations)) {
					return "sourcejs.admin";
				}

				if (strvName.starts_with("engine.players.")) {
					return "sourcejs.moderate";
				}

				if (strvName.starts_with("engine.map.") || IsListed(kControlTools)) {
					return "sourcejs.control";
				}

			} else if (IsListed(kObserveTools)) {
				return "sourcejs.observe";
			}

			const bool bNativeTool = strvName.starts_with("sourcejs.memory.") || strvName.starts_with("sourcejs.native.") || IsListed(kNativeTools);
			if (bNativeTool) {
				return "sourcejs.native";
			}

			return bReadOnly ? "sourcejs.read" : "sourcejs.root";
		}

		void AddMCPToolWithScope(rapidjson::Value& Tools, rapidjson::Document::AllocatorType& Allocator, char const* const pszName, char const* const pszDescription, rapidjson::Value InputSchema, rapidjson::Value OutputSchema, char const* const pszRequiredScope, const bool bReadOnly) {
			rapidjson::Value Tool(rapidjson::kObjectType);
			Tool.AddMember("name", rapidjson::Value(pszName, Allocator), Allocator);
			Tool.AddMember("description", rapidjson::Value(pszDescription, Allocator), Allocator);
			Tool.AddMember("inputSchema", InputSchema, Allocator);
			Tool.AddMember("outputSchema", OutputSchema, Allocator);
			Tool.AddMember("requiredScope", rapidjson::Value(pszRequiredScope, Allocator), Allocator);

			rapidjson::Value Annotations(rapidjson::kObjectType);
			Annotations.AddMember("readOnlyHint", bReadOnly, Allocator);
			Annotations.AddMember("destructiveHint", !bReadOnly, Allocator);
			Annotations.AddMember("idempotentHint", bReadOnly, Allocator);
			Tool.AddMember("annotations", Annotations, Allocator);

			Tools.PushBack(Tool, Allocator);
		}

		void AddTool(rapidjson::Value& Tools, rapidjson::Document::AllocatorType& Allocator, char const* const pszName, char const* const pszDescription, rapidjson::Value InputSchema, rapidjson::Value OutputSchema, const bool bReadOnly) {
			char const* const pszRequiredScope = GetMCPToolCatalogScope(pszName, bReadOnly);
			AddMCPToolWithScope(Tools, Allocator, pszName, pszDescription, std::move(InputSchema), std::move(OutputSchema), pszRequiredScope, bReadOnly);
		}

		template <typename TDynamicToolRecord>
		void AddDynamicTool(rapidjson::Value& Tools, rapidjson::Document::AllocatorType& Allocator, TDynamicToolRecord const& Record) {
			rapidjson::Document InputSchema {};
			if (InputSchema.Parse(Record.m_strInputSchema.data(), Record.m_strInputSchema.size()).HasParseError() || !InputSchema.IsObject()) {
				return;
			}

			rapidjson::Document OutputSchema {};
			if (OutputSchema.Parse(Record.m_strOutputSchema.data(), Record.m_strOutputSchema.size()).HasParseError() || !OutputSchema.IsObject()) {
				return;
			}

			rapidjson::Value InputValue {};
			InputValue.CopyFrom(InputSchema, Allocator);
			rapidjson::Value OutputValue {};
			OutputValue.CopyFrom(OutputSchema, Allocator);

			AddMCPToolWithScope(Tools, Allocator, Record.m_strName.c_str(), Record.m_strDescription.c_str(), std::move(InputValue), std::move(OutputValue), Record.m_strRequiredScope.c_str(), Record.m_bReadOnly);
		}

		void AddResource(rapidjson::Value& Resources, rapidjson::Document::AllocatorType& Allocator, char const* const pszURI, char const* const pszName, char const* const pszMimeType) {
			rapidjson::Value Resource(rapidjson::kObjectType);
			Resource.AddMember("uri", rapidjson::Value(pszURI, Allocator), Allocator);
			Resource.AddMember("name", rapidjson::Value(pszName, Allocator), Allocator);
			Resource.AddMember("mimeType", rapidjson::Value(pszMimeType, Allocator), Allocator);

			Resources.PushBack(Resource, Allocator);
		}

		void AddResourceTemplate(rapidjson::Value& Templates, rapidjson::Document::AllocatorType& Allocator, char const* const pszURITemplate, char const* const pszName, char const* const pszDescription, char const* const pszMimeType) {
			rapidjson::Value ResourceTemplate(rapidjson::kObjectType);
			ResourceTemplate.AddMember("uriTemplate", rapidjson::Value(pszURITemplate, Allocator), Allocator);
			ResourceTemplate.AddMember("name", rapidjson::Value(pszName, Allocator), Allocator);
			ResourceTemplate.AddMember("description", rapidjson::Value(pszDescription, Allocator), Allocator);
			ResourceTemplate.AddMember("mimeType", rapidjson::Value(pszMimeType, Allocator), Allocator);

			Templates.PushBack(ResourceTemplate, Allocator);
		}

		char const* GetMCPPromptCatalogScope(std::string_view strvName) noexcept {
			if ((strvName == "sourcejs.diagnose_runtime") || (strvName == "sourcejs.investigate_player") || (strvName == "sourcejs.inspect_entity")) {
				return "sourcejs.observe";
			}

			if ((strvName == "sourcejs.plan_plugin_reload")
				|| (strvName == "sourcejs.plan_extension_reload")
				|| (strvName == "sourcejs.review_permissions")
				|| (strvName == "sourcejs.review_mcp_access")
				|| (strvName == "sourcejs.build_incident_report")) {
				return "sourcejs.admin";
			}

			if ((strvName == "sourcejs.plan_map_change") || (strvName == "sourcejs.tune_cvar")) {
				return "sourcejs.control";
			}

			return "sourcejs.read";
		}

		void AddPrompt(rapidjson::Value& Prompts, rapidjson::Document::AllocatorType& Allocator, char const* const pszName, char const* const pszDescription, std::initializer_list<char const*> const ArgumentNames) {
			rapidjson::Value Arguments(rapidjson::kArrayType);
			for (auto const& pszArgumentName : ArgumentNames) {
				rapidjson::Value Argument(rapidjson::kObjectType);
				Argument.AddMember("name", rapidjson::Value(pszArgumentName, Allocator), Allocator);
				Argument.AddMember("required", false, Allocator);
				Arguments.PushBack(Argument, Allocator);
			}

			char const* const pszRequiredScope = GetMCPPromptCatalogScope(pszName);
			rapidjson::Value Prompt(rapidjson::kObjectType);
			Prompt.AddMember("name", rapidjson::Value(pszName, Allocator), Allocator);
			Prompt.AddMember("description", rapidjson::Value(pszDescription, Allocator), Allocator);
			Prompt.AddMember("arguments", Arguments, Allocator);
			Prompt.AddMember("requiredScope", rapidjson::Value(pszRequiredScope, Allocator), Allocator);

			Prompts.PushBack(Prompt, Allocator);
		}

		void AddTextResult(rapidjson::Document& Response, char const* const pszText, const bool bIsError = false) {
			rapidjson::Document::AllocatorType& Allocator = Response.GetAllocator();
			rapidjson::Value Text(rapidjson::kObjectType);
			Text.AddMember("type", rapidjson::Value("text", Allocator), Allocator);
			Text.AddMember("text", rapidjson::Value(pszText ? pszText : "", Allocator), Allocator);

			rapidjson::Value Content(rapidjson::kArrayType);
			Content.PushBack(Text, Allocator);

			rapidjson::Value Result(rapidjson::kObjectType);
			Result.AddMember("content", Content, Allocator);
			Result.AddMember("isError", bIsError, Allocator);

			if (pszText) {
				rapidjson::Document StructuredContent {};
				if (!StructuredContent.Parse(pszText).HasParseError() && StructuredContent.IsObject()) {
					rapidjson::Value StructuredValue {};
					StructuredValue.CopyFrom(StructuredContent, Allocator);
					Result.AddMember("structuredContent", StructuredValue, Allocator);
				}
			}

			Response.AddMember("result", Result, Allocator);
		}

		bool ParsePositiveUnsigned16(std::string_view strvValue, std::uint16_t& unValueOut) noexcept {
			if (strvValue.empty()) {
				return false;
			}

			unsigned int unValue = 0;
			char const* const pchValueBegin = strvValue.data();
			char const* const pchValueEnd = pchValueBegin + strvValue.size();
			std::from_chars_result const ParseResult = std::from_chars(pchValueBegin, pchValueEnd, unValue);
			if ((ParseResult.ec != std::errc {}) || (ParseResult.ptr != pchValueEnd) || (unValue == 0) || (unValue > std::numeric_limits<std::uint16_t>::max())) {
				return false;
			}

			unValueOut = static_cast<std::uint16_t>(unValue);

			return true;
		}

		std::string ResolvePublicBindAddress(EngineInterfaces* const pEngineInterfaces) {
			constexpr unsigned int kBitsPerOctet = 8;
			constexpr std::uint32_t kOctetMask = 0xFF;

			ICvar* const pCVar = pEngineInterfaces ? pEngineInterfaces->GetCVar() : nullptr;
			if (!pCVar) {
				return {};
			}

			ConVar* const pIP = pCVar->FindVar("ip");
			if (pIP) {
				char const* const pszIP = pIP->GetString();
				std::string_view const strvIP = pszIP ? pszIP : "";
				if (!strvIP.empty() && (strvIP != "0.0.0.0") && (strvIP != "localhost")) {
					return std::string(strvIP);
				}
			}

			ConVar* const pHostIP = pCVar->FindVar("hostip");
			const std::uint32_t unHostIP = pHostIP ? static_cast<std::uint32_t>(pHostIP->GetInt()) : 0;
			if (unHostIP == 0) {
				return {};
			}

			const std::uint32_t unFirstOctet = unHostIP >> (3 * kBitsPerOctet);
			const std::uint32_t unSecondOctet = (unHostIP >> (2 * kBitsPerOctet)) & kOctetMask;
			const std::uint32_t unThirdOctet = (unHostIP >> kBitsPerOctet) & kOctetMask;
			const std::uint32_t unFourthOctet = unHostIP & kOctetMask;

			return std::to_string(unFirstOctet) + "." + std::to_string(unSecondOctet) + "." + std::to_string(unThirdOctet) + "." + std::to_string(unFourthOctet);
		}

		template <typename TEngineServer>
		constexpr bool HasEnginePauseAPI() noexcept {
			return requires(TEngineServer& Engine) {
				Engine.Pause(true, true);
			};
		}

		template <typename TEngineServer>
		bool SetEnginePauseState(TEngineServer& Engine, EngineInterfaces const& Interfaces, const bool bPaused) {
			if constexpr (HasEnginePauseAPI<TEngineServer>()) {
				try {
					Engine.Pause(bPaused, true);
					return true;
				} catch (...) {
					// The engine's console command remains available on some branches.
				}
			}

			char const* const pszCommandName = bPaused ? "setpause" : "unpause";
			if (!Interfaces.FindCommandBase(pszCommandName)) {
				return false;
			}

			Engine.ServerCommand(bPaused ? "setpause\n" : "unpause\n");
			Engine.ServerExecute();

			return true;
		}

		bool SetMCPServerPaused(EngineInterfaces const* const pEngineInterfaces, const bool bPaused) {
			IVEngineServer* const pEngine = pEngineInterfaces ? pEngineInterfaces->GetEngine() : nullptr;

			return pEngine && SetEnginePauseState(*pEngine, *pEngineInterfaces, bPaused);
		}

	} // namespace

	class MCPServer::Impl {
	public:
		struct PendingRequest {
			evhttp_request* m_pRequest;
			std::string m_strBody;
			std::string m_strClientID;
			std::string m_strRequestID;
			bool m_bReadAuthenticated;
			bool m_bObserveAuthenticated;
			bool m_bAdministratorAuthenticated;
			bool m_bControlAuthenticated;
			bool m_bModerateAuthenticated;
			bool m_bNativeAuthenticated;
			bool m_bRootAuthenticated;
			std::chrono::steady_clock::time_point m_Deadline;
			bool m_bExpired;
			bool m_bCancelled;
		};

		struct PendingResponse {
			evhttp_request* m_pRequest;
			std::string m_strBody;
			int m_nStatusCode;
		};

		struct AuditRecord {
			std::uint64_t m_unID;
			std::uint64_t m_unTimestamp;
			std::uint64_t m_unServerGeneration;
			std::uint64_t m_unMapGeneration;
			std::uint64_t m_unDurationMilliseconds;
			std::string m_strOperation;
			std::string m_strPrincipal;
			std::string m_strArgumentHash;
			std::string m_strDenialReason;
			int m_nStatusCode;
			bool m_bSuccess;
		};

		struct EventRecord {
			std::uint64_t m_unID;
			std::uint64_t m_unTimestamp;
			std::uint64_t m_unServerGeneration;
			std::uint64_t m_unMapGeneration;
			std::string m_strTopic;
			std::string m_strSource;
			std::string m_strPayload;
		};

		struct ClientRecord {
			std::string m_strID;
			std::uint64_t m_unLastActivity;
			bool m_bRevoked;
		};

		struct OperationRecord {
			std::uint64_t m_unID;
			std::string m_strTool;
			std::string m_strState;
			std::string m_strPhase;
			unsigned int m_unProgress;
			int m_nStatusCode;
		};

		struct MapHistoryRecord {
			std::string m_strMap;
			std::uint64_t m_unGeneration;
		};

		struct DynamicToolRecord {
			std::string m_strOwner;
			std::string m_strName;
			std::string m_strDescription;
			std::string m_strInputSchema;
			std::string m_strOutputSchema;
			std::string m_strRequiredScope;
			bool m_bReadOnly;
			std::shared_ptr<DynamicToolCallback> m_pCallback;
		};

		struct NativeHandleRecord {
			std::string m_strHandle;
			std::string m_strKind;
			int m_nEntityIndex;
			unsigned int m_unSerial;
			std::uint64_t m_unServerGeneration;
			std::uint64_t m_unMapGeneration;
			std::uint64_t m_unAddress;
		};

		Impl();

		bool Start(std::string const& strBindAddress, const std::uint16_t unPort, const bool bPublic);
		void Stop(const unsigned int unGraceSeconds = 0) noexcept;

		static void HandleHTTP(evhttp_request* const pRequest, void* const pData);
		static void SendPendingResponse(evutil_socket_t, const short, void* const pData);
		static void CloseEventStream(evutil_socket_t, const short, void* const pData);
		static void FinishEventStreamShutdown(evutil_socket_t, const short, void* const pData);
		static void SendEventStream(evutil_socket_t, const short, void* const pData);
		static void OnEventStreamClosed(evhttp_connection* const pConnection, void* const pData) noexcept;
		static void CompleteEventStream(evhttp_request* const pRequest, void* const pData);

		void ProcessRequest(std::unique_ptr<PendingRequest> pPendingRequest) noexcept;
		std::string BuildResponse(std::string const& strBody, std::string const& strClientID, int& nStatusCodeOut, const bool bReadAuthenticated, const bool bObserveAuthenticated, const bool bAdministratorAuthenticated, const bool bControlAuthenticated, const bool bModerateAuthenticated, const bool bNativeAuthenticated, const bool bRootAuthenticated) noexcept;
		std::string BuildResourceResponse(rapidjson::Document const& Request, rapidjson::Value const* const pRequestID, int& nStatusCodeOut, const bool bReadAuthenticated, const bool bObserveAuthenticated, const bool bAdministratorAuthenticated, const bool bNativeAuthenticated) const;
		std::string BuildToolCallResponse(rapidjson::Document const& Request, std::string const& strClientID, rapidjson::Value const* const pRequestID, int& nStatusCodeOut, const bool bReadAuthenticated, const bool bObserveAuthenticated, const bool bAdministratorAuthenticated, const bool bControlAuthenticated, const bool bModerateAuthenticated, const bool bNativeAuthenticated, const bool bRootAuthenticated);
		std::string BuildPromptResponse(rapidjson::Document const& Request, rapidjson::Value const* const pRequestID, int& nStatusCodeOut, const bool bReadAuthenticated, const bool bObserveAuthenticated, const bool bAdministratorAuthenticated, const bool bControlAuthenticated) const;

		bool IsAdministratorTool(std::string_view strvName) const noexcept;
		bool IsObserveTool(std::string_view strvName) const noexcept;
		bool IsControlTool(std::string_view strvName) const noexcept;
		bool IsModerationTool(std::string_view strvName) const noexcept;
		bool IsNativeTool(std::string_view strvName) const noexcept;
		bool IsRootTool(std::string_view strvName) const noexcept;
		bool IsMutationTool(std::string_view strvName) const noexcept;

		bool ValidateToolArguments(std::string_view strvName, rapidjson::Document const& Request, rapidjson::Document& Response) const;
		bool HasConfirmationToken(rapidjson::Document const& Request, std::string const& strClientID, std::string_view strvToolName) noexcept;

		static constexpr std::size_t kDefaultResultLimit = 256;

		std::string BuildStatusText() const;
		std::string BuildSourceJSStatusText() const;
		std::string BuildVersionText() const;
		std::string BuildModuleListText(std::size_t unLimit = kDefaultResultLimit, std::size_t unCursor = 0) const;
		std::string BuildCommandListText(std::size_t unLimit = kDefaultResultLimit, std::size_t unCursor = 0) const;

		std::string BuildPlayerListText(std::size_t unLimit = kDefaultResultLimit, std::size_t unCursor = 0) const;
		std::string BuildPlayerText(int nEntityIndex, unsigned int unExpectedSerial = 0) const;
		std::string BuildPlayerFindText(std::string const& strQuery) const;

		std::string BuildEntityListText(std::size_t unLimit = kDefaultResultLimit, std::size_t unCursor = 0) const;
		std::string BuildEntityText(int nEntityIndex, unsigned int unExpectedSerial = 0) const;
		std::string BuildEntityDetailsText(int nEntityIndex, unsigned int unExpectedSerial = 0) const;
		std::string BuildEntityFindText(std::string const& strClassName, std::string const& strFilter, std::size_t unLimit = kDefaultResultLimit) const;

		std::string BuildRuntimeInspectText(std::string const& strModule, std::string const& strExport) const;
		std::string BuildEventCatalogText() const;
		std::string BuildEventRecentText(const std::size_t unLimit = kDefaultResultLimit, const std::size_t unCursor = 0, std::string const& strTopic = {}, std::string const& strFilter = {}, const std::uint64_t unFrom = 0, const std::uint64_t unTo = 0) const;
		std::string BuildErrorText() const;
		std::string BuildLogText(const std::size_t unLimit = kDefaultResultLimit) const;

		std::string BuildStringTableListText(std::string const& strFilter, std::size_t unLimit, std::size_t unCursor) const;
		std::string BuildStringTableGetText(std::string const& strTableName, int nIndex, std::string const& strKey) const;
		std::string BuildDownloadListText(std::string const& strFilter, std::size_t unLimit, std::size_t unCursor) const;
		std::string BuildConsoleHistoryText(std::size_t unLimit, std::size_t unCursor) const;

		std::string BuildAuthRecordsText(char const* const pszExportName, char const* const pszFieldName, std::string const& strSelector, std::string const& strPermission, std::size_t unLimit, std::size_t unCursor) const;
		std::string BuildHookListText() const;
		std::string BuildNativeHandleListText() const;

		std::string BuildCVarListText(std::string const& strFilter = {}, const std::size_t unLimit = kDefaultResultLimit, const std::size_t unCursor = 0) const;
		std::string BuildCVarGetText(std::string const& strName) const;
		static std::string SetCVarValueAndBuildResultText(ConVar& Variable, std::string const& strName, std::string const& strValue);

		std::string BuildServerStatusText() const;
		std::string BuildRoundStatusText() const;
		std::string BuildCurrentMapText() const;
		std::string BuildMapListText(const std::size_t unLimit = kDefaultResultLimit, std::string const& strFilter = {}, const std::size_t unCursor = 0) const;
		std::string BuildMapHistoryText(const std::size_t unLimit = kDefaultResultLimit, const std::size_t unCursor = 0) const;

		std::string BuildPluginListText(std::size_t unLimit = kDefaultResultLimit, std::size_t unCursor = 0) const;
		std::string BuildPluginText(std::string const& strName) const;
		std::string BuildExtensionListText(std::size_t unLimit = kDefaultResultLimit, std::size_t unCursor = 0) const;
		std::string BuildExtensionText(std::string const& strName) const;

		std::string BuildClientListText(std::size_t unLimit = kDefaultResultLimit, std::size_t unCursor = 0) const;
		std::string BuildClientText(std::string const& strClientID) const;

		std::string BuildPolicyText() const;
		std::string BuildAuthStatusText() const;
		std::string BuildSourceJSAuthStatusText() const;
		std::string BuildMiniFastDLStatusText() const;
		std::string BuildProfilerStatusText() const;
		std::string BuildAuditText(const std::size_t unLimit = kDefaultResultLimit, const std::size_t unCursor = 0, std::string const& strPrincipal = {}, std::string const& strOperation = {}, const int nStatus = 0) const;

		bool RegisterClient(std::string const& strClientID) noexcept;
		bool IsClientRevoked(std::string const& strClientID) const noexcept;
		bool RevokeClient(std::string const& strClientID) noexcept;

		std::uint64_t BeginOperation(std::string const& strTool) noexcept;
		bool CancelOperation(std::uint64_t unOperationID, std::string const& strReason) noexcept;
		void UpdateOperationProgress(std::uint64_t unOperationID, const unsigned int unProgress, std::string strPhase) noexcept;
		void CompleteOperation(std::uint64_t unOperationID, const int nStatusCode) noexcept;
		std::string BuildOperationText(std::uint64_t unOperationID) const;

		void RecordAudit(std::string strOperation, std::string strPrincipal, std::string strArgumentHash, const int nStatusCode, const std::uint64_t unDurationMilliseconds, std::string strDenialReason) noexcept;
		void LoadAuditFile() noexcept;

		void RecordEvent(std::string strTopic, std::string strSource, std::string strPayload) noexcept;
		std::size_t GetEventRetentionLimit(EventRetentionClass Class) const noexcept;
		void QueueSSEEvent(std::string strEvent, const bool bRequiresSubscription = true) noexcept;

		void RefreshGenerations() noexcept;
		void SetError(std::string strError) noexcept;

		void RefreshAuthentication() noexcept;
		std::string RotateAuthentication() noexcept;
		bool HasAuthentication() const noexcept;
		bool IsAuthorized(evhttp_request* const pRequest) const noexcept;
		std::string GetAuthenticatedScopeList(evhttp_request* const pRequest) const noexcept;

		bool IsAllowedOrigin(evhttp_request* const pRequest) const noexcept;
		bool ConsumeRateLimit(std::string const& strClientID) noexcept;
		bool IsRuntimeAllowed() const noexcept;
		bool IsNativeAllowed() const noexcept;
		bool IsSourceJSPermissionRequired(std::string_view strvTool) const noexcept;
		bool HasSourceJSPermission(std::string_view strvPermission) const noexcept;

		DynamicToolRecord const* FindDynamicTool(std::string_view strvName) const noexcept;
		bool ResolveNativeAddressHandle(std::string const& strHandle, std::uint64_t& unAddressOut) const noexcept;
		void ClearDynamicTools() noexcept;

		mutable std::mutex m_Mutex;

		std::deque<std::unique_ptr<PendingRequest>> m_deqRequests;
		std::deque<AuditRecord> m_deqAudit;
		std::deque<EventRecord> m_deqEvents;
		std::deque<OperationRecord> m_deqOperations;
		std::deque<MapHistoryRecord> m_deqMapHistory;
		std::deque<std::string> m_deqSSEEvents;
		std::deque<std::string> m_deqConsoleHistory;
		std::vector<ClientRecord> m_vecClients;
		std::vector<DynamicToolRecord> m_vecDynamicTools;
		std::vector<NativeHandleRecord> m_vecNativeHandles;
		std::unordered_map<std::string, std::string> m_umapToolInputSchemas;
		std::unordered_map<std::string, std::uint64_t> m_umapUsedConfirmationTokens;

		std::uint64_t m_unNextAuditID;
		std::uint64_t m_unNextEventID;
		std::uint64_t m_unNextOperationID;
		std::uint64_t m_unNextNativeHandleID;
		std::uint64_t m_unClientActivity;
		std::uint64_t m_unServerGeneration;
		std::uint64_t m_unMapGeneration;

		std::size_t m_unEventRetentionDefault;
		std::size_t m_unEventRetentionPlayer;
		std::size_t m_unEventRetentionEntity;
		std::size_t m_unEventRetentionPlugin;
		std::size_t m_unEventRetentionExtension;
		std::size_t m_unEventSampleRate;
		std::uint64_t m_unEventDebounceMilliseconds;
		std::size_t m_unRateLimitRequests;
		std::uint64_t m_unRateLimitWindowSeconds;
		std::size_t m_unMaximumResponseBytes;

		std::unordered_map<std::string, std::size_t> m_umapEventSampleCounters;
		std::unordered_map<std::string, std::uint64_t> m_umapEventDebounceTimestamps;
		std::unordered_map<std::string, std::deque<std::chrono::steady_clock::time_point>> m_umapRateLimitRequests;

		std::string m_strObservedMap;

		event_base* m_pBase;
		evhttp* m_pHTTP;
		evhttp_request* m_pEventStream;
		evhttp_connection* m_pEventStreamConnection;
		std::thread m_Thread;
		EngineInterfaces* m_pEngineInterfaces;
		std::string m_strBindAddress;

		std::string m_strLastError;
		std::uint16_t m_unPort;
		bool m_bEnabled;
		bool m_bAccepting;
		bool m_bDeferredStopRequested;
		bool m_bPublic;
		bool m_bResourceSubscriptions;

		std::chrono::steady_clock::time_point m_PauseDeadline;
		bool m_bPauseDeadlineActive;
		std::chrono::steady_clock::time_point m_MapChangeDeadline;
		bool m_bMapChangeScheduled;
		std::string m_strPendingMap;
		std::string m_strPendingLandmark;

		std::string m_strBearerToken;
		std::string m_strScopeList;
		std::string m_strConfirmToken;
		bool m_bBoundConfirmation;
		std::string m_strJWTSecret;
		std::string m_strJWTAudience;
		std::string m_strJWTIssuer;
		bool m_bRuntimeAllowed;
		bool m_bNativeAllowed;
		bool m_bRequireSourceJSPermissions;
		std::string m_strSourceJSSubject;

		std::filesystem::path m_PathAuditFile;
	};

	MCPServer::Impl::Impl() {
		m_unNextAuditID = 1;
		m_unNextEventID = 1;
		m_unNextOperationID = 1;
		m_unNextNativeHandleID = 1;
		m_unClientActivity = 1;
		m_unServerGeneration = 1;
		m_unMapGeneration = 1;

		m_unEventRetentionDefault = kDefaultEventRetention;
		m_unEventRetentionPlayer = kDefaultEventRetention;
		m_unEventRetentionEntity = kDefaultEventRetention;
		m_unEventRetentionPlugin = kDefaultEventRetention;
		m_unEventRetentionExtension = kDefaultEventRetention;
		m_unEventSampleRate = kDefaultEventSampleRate;
		m_unEventDebounceMilliseconds = 0;
		m_unRateLimitRequests = kDefaultRateLimitRequests;
		m_unRateLimitWindowSeconds = kDefaultRateLimitWindowSeconds;
		m_unMaximumResponseBytes = kDefaultMaximumResponseBytes;

		m_pBase = nullptr;
		m_pHTTP = nullptr;
		m_pEventStream = nullptr;
		m_pEventStreamConnection = nullptr;
		m_pEngineInterfaces = nullptr;

		m_unPort = 0;
		m_bEnabled = false;
		m_bAccepting = false;
		m_bDeferredStopRequested = false;
		m_bPublic = false;
		m_bResourceSubscriptions = false;

		m_bPauseDeadlineActive = false;
		m_bMapChangeScheduled = false;

		m_bBoundConfirmation = true;
		m_bRuntimeAllowed = false;
		m_bNativeAllowed = false;
		m_bRequireSourceJSPermissions = false;
	}

	template <typename TInteger>
	static bool ParseMCPDecimal(std::string_view strvValue, TInteger& ValueOut) noexcept {
		if (strvValue.empty()) {
			return false;
		}

		TInteger Value {};
		char const* const pchValueBegin = strvValue.data();
		char const* const pchValueEnd = pchValueBegin + strvValue.size();
		std::from_chars_result const ParseResult = std::from_chars(pchValueBegin, pchValueEnd, Value);
		if ((ParseResult.ec != std::errc {}) || (ParseResult.ptr != pchValueEnd)) {
			return false;
		}

		ValueOut = Value;

		return true;
	}

	static bool ParseMCPResourcePagination(std::string_view strvQuery, std::size_t& unLimitOut, std::size_t& unCursorOut) noexcept {
		constexpr unsigned int kMaximumResultLimit = 256;

		std::size_t unLimit = unLimitOut;
		std::size_t unCursor = unCursorOut;
		while (!strvQuery.empty()) {
			const std::size_t unEnd = strvQuery.find('&');
			std::string_view const strvField = strvQuery.substr(0, unEnd);
			const std::size_t unSeparator = strvField.find('=');
			std::string_view const strvName = strvField.substr(0, unSeparator);
			std::string_view const strvValue = (unSeparator == std::string_view::npos) ? std::string_view {} : strvField.substr(unSeparator + 1);
			const bool bLimitField = strvName == "limit";
			if (!strvValue.empty() && (bLimitField || (strvName == "cursor"))) {
				unsigned int unValue = 0;
				char const* const pchValueBegin = strvValue.data();
				char const* const pchValueEnd = pchValueBegin + strvValue.size();
				std::from_chars_result const ParseResult = std::from_chars(pchValueBegin, pchValueEnd, unValue);
				if ((ParseResult.ec != std::errc {}) || (ParseResult.ptr != pchValueEnd) || (bLimitField && (unValue > kMaximumResultLimit))) {
					return false;
				}

				if (bLimitField) {
					unLimit = unValue;
				} else {
					unCursor = unValue;
				}
			}

			if (unEnd == std::string_view::npos) {
				break;
			}

			strvQuery.remove_prefix(unEnd + 1);
		}

		unLimitOut = unLimit;
		unCursorOut = unCursor;

		return true;
	}

	std::string MCPServer::Impl::BuildResourceResponse(rapidjson::Document const& Request, rapidjson::Value const* const pRequestID, int&, const bool bReadAuthenticated, const bool bObserveAuthenticated, const bool bAdministratorAuthenticated, const bool bNativeAuthenticated) const {
		rapidjson::Document Response = MakeResponse(pRequestID);
		rapidjson::Document::AllocatorType& Allocator = Response.GetAllocator();
		if (!bReadAuthenticated && !bNativeAuthenticated) {
			AddErrorResponse(Response, -32003, "The resource requires sourcejs.read MCP scope.");
			return SerializeJSON(Response);
		}

		if (!Request.HasMember("params") || !Request["params"].IsObject()) {
			AddErrorResponse(Response, -32602, "resources/read requires a uri.");
			return SerializeJSON(Response);
		}

		rapidjson::Value const& Parameters = Request["params"];
		auto const itURI = Parameters.FindMember("uri");
		if ((itURI == Parameters.MemberEnd()) || !itURI->value.IsString()) {
			AddErrorResponse(Response, -32602, "resources/read requires a uri.");
			return SerializeJSON(Response);
		}

		std::string_view const strvRequestedURI(itURI->value.GetString(), itURI->value.GetStringLength());
		if (strvRequestedURI.find('\0') != std::string_view::npos) {
			AddErrorResponse(Response, -32602, "resources/read requires a uri.");
			return SerializeJSON(Response);
		}

		std::string const strRequestedURI(strvRequestedURI);
		const std::size_t unQueryOffset = strvRequestedURI.find('?');
		std::string const strURI = strRequestedURI.substr(0, unQueryOffset);
		std::size_t unLimit = kDefaultResultLimit;
		std::size_t unCursor = 0;
		if ((unQueryOffset != std::string_view::npos) && !ParseMCPResourcePagination(strvRequestedURI.substr(unQueryOffset + 1), unLimit, unCursor)) {
			AddErrorResponse(Response, -32602, "Resource limit must be an integer between 0 and 256, and cursor must be a non-negative integer.");
			return SerializeJSON(Response);
		}

		const bool bNativeResource = (strURI == "sourcejs://hooks") || (strURI == "sourcejs://native/handles");
		if (!bReadAuthenticated && !bNativeResource) {
			AddErrorResponse(Response, -32003, "The resource requires sourcejs.read MCP scope.");
			return SerializeJSON(Response);
		}

		if (!bAdministratorAuthenticated
			&& ((strURI == "mcp://clients") || (strURI == "mcp://policy") || (strURI == "mcp://audit/recent")
				|| (strURI == "sourcejs://auth/players") || (strURI == "sourcejs://auth/parents") || strURI.starts_with("sourcejs://auth/effective/")
				|| (strURI == "sourcejs://runtime/snapshot") || strURI.starts_with("sourcejs://server/config/") || strURI.starts_with("sourcejs://artifacts/"))) {
			AddErrorResponse(Response, -32003, "The resource requires sourcejs.admin MCP scope.");
			return SerializeJSON(Response);
		}

		if (!bObserveAuthenticated
			&& ((strURI == "sourcejs://profiler/status") || strURI.starts_with("sourcejs://profiler/results/")
				|| strURI.starts_with("sourcejs://logs/") || strURI.starts_with("sourcejs://errors/") || strURI.starts_with("sourcejs://events/")
				|| strURI.starts_with("sourcejs://operations/") || (strURI == "sourcejs://server/map/history")
				|| (strURI == "sourcejs://server/players") || strURI.starts_with("sourcejs://server/players/")
				|| (strURI == "sourcejs://server/entities") || strURI.starts_with("sourcejs://server/entities/"))) {
			AddErrorResponse(Response, -32003, "The resource requires sourcejs.observe MCP scope.");
			return SerializeJSON(Response);
		}

		if (bNativeResource && (!bNativeAuthenticated || !IsNativeAllowed())) {
			AddErrorResponse(Response, -32003, "The native resource requires sourcejs.native MCP scope and native policy.");
			return SerializeJSON(Response);
		}

		std::string strText {};

		auto GetFirstPathSegment = [](std::string_view strvURI, const std::size_t unPrefixLength) {
			std::string_view const strvPath = strvURI.substr(unPrefixLength);

			return std::string(strvPath.substr(0, strvPath.find('/')));
		};

		if (strURI == "mcp://status") {
			strText = BuildStatusText();
		} else if (strURI == "mcp://clients") {
			strText = BuildClientListText(unLimit, unCursor);
		} else if (strURI == "mcp://auth") {
			strText = BuildAuthStatusText();
		} else if (strURI == "mcp://policy") {
			strText = BuildPolicyText();
		} else if (strURI == "mcp://audit/recent") {
			strText = BuildAuditText(unLimit, unCursor);
		} else if (strURI == "sourcejs://status") {
			strText = BuildSourceJSStatusText();
		} else if (strURI == "sourcejs://version") {
			strText = BuildVersionText();
		} else if (strURI == "sourcejs://runtime/snapshot") {
			strText = "{\"status\":" + BuildSourceJSStatusText()
				+ ",\"version\":" + BuildVersionText()
				+ ",\"modules\":" + BuildModuleListText()
				+ ",\"plugins\":" + BuildPluginListText() + "}";
		} else if (strURI == "sourcejs://plugins") {
			strText = BuildPluginListText(unLimit, unCursor);
		} else if (strURI.starts_with("sourcejs://plugins/")) {
			strText = BuildPluginText(GetFirstPathSegment(strURI, std::string_view("sourcejs://plugins/").size()));
		} else if (strURI == "sourcejs://auth/players") {
			strText = BuildAuthRecordsText("Players", "players", {}, {}, unLimit, unCursor);
		} else if (strURI == "sourcejs://auth/parents") {
			strText = BuildAuthRecordsText("Parents", "parents", {}, {}, unLimit, unCursor);
		} else if (strURI.starts_with("sourcejs://auth/effective/")) {
			strText = BuildAuthStatusText();
		} else if ((strURI == "sourcejs://profiler/status") || strURI.starts_with("sourcejs://profiler/results/")) {
			strText = BuildProfilerStatusText();
		} else if (strURI == "sourcejs://extensions") {
			strText = BuildExtensionListText(unLimit, unCursor);
		} else if (strURI.starts_with("sourcejs://extensions/")) {
			strText = BuildExtensionText(GetFirstPathSegment(strURI, std::string_view("sourcejs://extensions/").size()));
		} else if (strURI == "sourcejs://runtime/modules") {
			strText = BuildModuleListText(unLimit, unCursor);
		} else if (strURI == "sourcejs://server/commands") {
			strText = BuildCommandListText(unLimit, unCursor);
		} else if (strURI == "sourcejs://events/catalog") {
			strText = BuildEventCatalogText();
		} else if (strURI == "sourcejs://events/recent") {
			strText = BuildEventRecentText(unLimit, unCursor);
		} else if (strURI.starts_with("sourcejs://errors/")) {
			strText = BuildErrorText();
		} else if (strURI.starts_with("sourcejs://logs/")) {
			strText = BuildLogText(unLimit);
		} else if (strURI.starts_with("sourcejs://events/")) {
			strText = BuildEventRecentText(unLimit, unCursor, strURI.substr(std::string_view("sourcejs://events/").size()));
		} else if (strURI == "sourcejs://hooks") {
			strText = BuildHookListText();
		} else if (strURI == "sourcejs://native/handles") {
			strText = BuildNativeHandleListText();
		} else if (strURI.starts_with("sourcejs://operations/")) {
			std::string_view const strvOperationID = std::string_view(strURI).substr(std::string_view("sourcejs://operations/").size());
			std::uint64_t unOperationID = 0;
			if (!ParseMCPDecimal(strvOperationID, unOperationID) || (unOperationID == 0)) {
				AddErrorResponse(Response, -32602, "The operation resource requires a numeric operation id.");
				return SerializeJSON(Response);
			}

			strText = BuildOperationText(unOperationID);
		} else if (strURI == "sourcejs://server/cvars") {
			strText = BuildCVarListText({}, unLimit, unCursor);
		} else if (strURI.starts_with("sourcejs://server/cvars/")) {
			strText = BuildCVarGetText(strURI.substr(std::string_view("sourcejs://server/cvars/").size()));
		} else if ((strURI == "sourcejs://server/status") || (strURI == "sourcejs://server/info")) {
			strText = BuildServerStatusText();
		} else if (strURI == "sourcejs://server/players") {
			strText = BuildPlayerListText(unLimit, unCursor);
		} else if (strURI.starts_with("sourcejs://server/players/")) {
			std::string_view const strvEntityIndex = std::string_view(strURI).substr(std::string_view("sourcejs://server/players/").size());
			int nEntityIndex = 0;
			if (!ParseMCPDecimal(strvEntityIndex, nEntityIndex) || (nEntityIndex < 1)) {
				AddErrorResponse(Response, -32602, "The player resource requires a positive entity index.");
				return SerializeJSON(Response);
			}

			strText = BuildPlayerText(nEntityIndex);
		} else if (strURI == "sourcejs://server/entities") {
			strText = BuildEntityListText(unLimit, unCursor);
		} else if (strURI.starts_with("sourcejs://server/entities/")) {
			std::string_view const strvEntityIndex = std::string_view(strURI).substr(std::string_view("sourcejs://server/entities/").size());
			int nEntityIndex = -1;
			if (!ParseMCPDecimal(strvEntityIndex, nEntityIndex) || (nEntityIndex < 0)) {
				AddErrorResponse(Response, -32602, "The entity resource requires a non-negative entity index.");
				return SerializeJSON(Response);
			}

			strText = BuildEntityText(nEntityIndex);
		} else if (strURI == "sourcejs://server/map") {
			strText = BuildCurrentMapText();
		} else if (strURI == "sourcejs://server/map/history") {
			strText = BuildMapHistoryText(unLimit, unCursor);
		} else if (strURI == "sourcejs://server/stringtables") {
			strText = BuildStringTableListText({}, unLimit, unCursor);
		} else if (strURI == "sourcejs://server/downloads") {
			strText = BuildDownloadListText({}, unLimit, unCursor);
		} else if (strURI.starts_with("sourcejs://api/module/")) {
			strText = BuildRuntimeInspectText(strURI.substr(std::string_view("sourcejs://api/module/").size()), {});
		} else if (strURI.starts_with("sourcejs://artifacts/")) {
			strText = BuildProfilerStatusText();
		} else if (strURI.starts_with("sourcejs://server/config/")) {
			std::string const strPath = strURI.substr(std::string_view("sourcejs://server/config/").size());
			std::size_t const unSeparator = strPath.find('/');
			if (unSeparator == std::string::npos) {
				AddErrorResponse(Response, -32602, "The configuration resource requires root and path.");
				return SerializeJSON(Response);
			}

			strText = BuildMCPFileReadJSON(strPath.substr(0, unSeparator), strPath.substr(unSeparator + 1), 0, kMaximumBodyBytes);
			if (strText.empty()) {
				AddErrorResponse(Response, -32004, "The configuration resource could not be read.");
				return SerializeJSON(Response);
			}
		} else if (strURI == "sourcejs://capabilities") {
			strText =
				"{\"tools\":["
				"\"mcp.status\",\"mcp.auth.status\",\"mcp.auth.rotate\",\"sourcejs.auth.status\",\"sourcejs.auth.players.list\""
				",\"sourcejs.auth.parents.list\",\"sourcejs.auth.players.grant\",\"sourcejs.auth.players.revoke\""
				",\"sourcejs.auth.players.add_parent\",\"sourcejs.auth.players.remove_parent\",\"sourcejs.auth.parents.grant\""
				",\"sourcejs.auth.parents.add_parent\",\"sourcejs.auth.parents.remove_parent\",\"sourcejs.auth.reload\""
				",\"sourcejs.files.list\",\"sourcejs.files.read\",\"sourcejs.files.write\",\"sourcejs.files.delete\""
				",\"sourcejs.config.list\",\"sourcejs.config.get\",\"sourcejs.config.set\",\"sourcejs.config.reload\""
				",\"sourcejs.minifastdl.status\",\"sourcejs.minifastdl.enable\",\"sourcejs.minifastdl.disable\""
				",\"sourcejs.profiler.status\",\"sourcejs.profiler.v8.status\",\"sourcejs.profiler.v8.start\""
				",\"sourcejs.profiler.v8.stop\",\"sourcejs.profiler.tracy.status\",\"sourcejs.profiler.tracy.enable\""
				",\"sourcejs.profiler.tracy.disable\",\"sourcejs.profiler.top\",\"sourcejs.profiler.show\",\"sourcejs.profiler.export\""
				",\"sourcejs.profiler.start\",\"sourcejs.profiler.stop\",\"sourcejs.profiler.reset\",\"mcp.clients.list\""
				",\"mcp.clients.get\",\"mcp.clients.revoke\",\"mcp.policy.get\",\"mcp.policy.reload\",\"mcp.audit.query\""
				",\"sourcejs.status\",\"sourcejs.capabilities\",\"sourcejs.api.search\",\"sourcejs.api.read\",\"sourcejs.operations.get\""
				",\"sourcejs.operations.cancel\",\"sourcejs.version\",\"sourcejs.modules.list\",\"sourcejs.commands.list\""
				",\"sourcejs.commands.describe\",\"sourcejs.commands.execute\",\"sourcejs.listeners.list\""
				",\"sourcejs.listeners.remove\",\"sourcejs.events.catalog\",\"sourcejs.events.query\",\"sourcejs.events.replay\""
				",\"sourcejs.events.emit\",\"sourcejs.errors.read\",\"sourcejs.logs.read\",\"sourcejs.gamedata.list\""
				",\"sourcejs.gamedata.resolve\",\"sourcejs.memory.address.issue\",\"sourcejs.memory.read\",\"sourcejs.memory.write\""
				",\"sourcejs.memory.call\",\"sourcejs.hooks.create\",\"sourcejs.hooks.list\",\"sourcejs.hooks.enable\""
				",\"sourcejs.hooks.disable\",\"sourcejs.native.handles.list\",\"sourcejs.native.handle.issue\""
				",\"sourcejs.native.handle.validate\",\"sourcejs.runtime.evaluate\",\"sourcejs.runtime.call\""
				",\"sourcejs.runtime.inspect\",\"sourcejs.runtime.gc\",\"sourcejs.runtime.snapshot\",\"engine.console.execute\""
				",\"engine.console.history\",\"engine.console.clear\",\"engine.map.change\",\"engine.map.set_next\""
				",\"engine.map.reload_cycle\",\"engine.cvars.list\",\"engine.cvars.get\",\"engine.cvars.describe\",\"engine.cvars.set\""
				",\"engine.cvars.reset\",\"engine.stringtables.list\",\"engine.stringtables.get\",\"engine.stringtables.add\""
				",\"engine.downloads.list\",\"engine.server.status\",\"engine.server.info\",\"engine.players.list\""
				",\"engine.players.get\",\"engine.players.find\",\"engine.players.message\",\"engine.players.message_many\""
				",\"engine.players.kick\",\"engine.players.kick_many\",\"engine.players.ban\",\"engine.players.ban_many\""
				",\"engine.players.unban\",\"engine.players.rename\",\"engine.players.slay\",\"engine.players.slap\""
				",\"engine.players.voice\",\"engine.players.voice_set\",\"engine.players.voice_proximity\",\"engine.players.chat\""
				",\"engine.messages.send\",\"engine.sound.play\",\"engine.effects.particle\",\"engine.effects.temp_entity\""
				",\"engine.precache.add\",\"engine.entities.list\",\"engine.entities.find\",\"engine.entities.get\""
				",\"engine.entities.details\",\"engine.entities.remove\",\"engine.entities.spawn\",\"engine.entities.read_prop\""
				",\"engine.entities.write_prop\",\"engine.entities.input\",\"engine.entities.teleport\",\"engine.entities.fire_output\""
				",\"engine.entities.write_datamap\",\"engine.map.current\",\"engine.map.list\",\"engine.map.history\""
				",\"engine.round.status\",\"engine.round.restart\",\"engine.server.pause\",\"engine.server.unpause\""
				",\"sourcejs.selfcheck\",\"sourcejs.plugins.list\",\"sourcejs.plugins.get\",\"sourcejs.plugins.load\""
				",\"sourcejs.plugins.unload\",\"sourcejs.plugins.reload\",\"sourcejs.plugins.enable\",\"sourcejs.plugins.disable\""
				",\"sourcejs.plugins.reload_all\",\"sourcejs.extensions.list\",\"sourcejs.extensions.get\",\"sourcejs.extensions.load\""
				",\"sourcejs.extensions.unload\",\"sourcejs.extensions.reload\",\"sourcejs.extensions.enable\""
				",\"sourcejs.extensions.disable\",\"sourcejs.extensions.reload_all\""
				"]"
				",\"resources\":["
				"\"mcp://status\",\"sourcejs://status\",\"sourcejs://version\",\"sourcejs://runtime/snapshot\",\"sourcejs://plugins\""
				",\"sourcejs://auth/players\",\"sourcejs://auth/parents\",\"sourcejs://profiler/status\",\"sourcejs://extensions\""
				",\"sourcejs://runtime/modules\",\"sourcejs://server/commands\",\"sourcejs://events/catalog\""
				",\"sourcejs://events/recent\",\"sourcejs://errors/recent\",\"sourcejs://logs/recent\",\"sourcejs://server/info\""
				",\"sourcejs://server/stringtables\",\"sourcejs://server/downloads\",\"sourcejs://hooks\",\"sourcejs://native/handles\""
				",\"sourcejs://server/status\",\"sourcejs://server/players\",\"sourcejs://server/entities\",\"sourcejs://server/map\""
				",\"sourcejs://server/map/history\",\"sourcejs://server/cvars\",\"sourcejs://capabilities\",\"mcp://clients\""
				",\"mcp://auth\",\"mcp://policy\",\"mcp://audit/recent\""
				"]"
				",\"prompts\":["
				"\"sourcejs.inspect_server\",\"sourcejs.diagnose_runtime\",\"sourcejs.inspect_plugin\",\"sourcejs.inspect_extension\""
				",\"sourcejs.plan_plugin_reload\",\"sourcejs.plan_extension_reload\",\"sourcejs.review_permissions\""
				",\"sourcejs.investigate_player\",\"sourcejs.inspect_entity\",\"sourcejs.plan_map_change\",\"sourcejs.tune_cvar\""
				",\"sourcejs.profile_hot_path\",\"sourcejs.review_mcp_access\",\"sourcejs.build_incident_report\""
				",\"sourcejs.explain_error\""
				"]}";
		} else {
			AddErrorResponse(Response, -32004, "Resource not found.");
			return SerializeJSON(Response);
		}

		rapidjson::Value Content(rapidjson::kObjectType);
		Content.AddMember("uri", rapidjson::Value(strRequestedURI.c_str(), Allocator), Allocator);
		Content.AddMember("mimeType", rapidjson::Value("application/json", Allocator), Allocator);
		Content.AddMember("text", rapidjson::Value(strText.c_str(), Allocator), Allocator);

		rapidjson::Value Contents(rapidjson::kArrayType);
		Contents.PushBack(Content, Allocator);

		rapidjson::Value Result(rapidjson::kObjectType);
		Result.AddMember("contents", Contents, Allocator);
		Response.AddMember("result", Result, Allocator);

		return SerializeJSON(Response);
	}

	std::string MCPServer::Impl::BuildPromptResponse(rapidjson::Document const& Request, rapidjson::Value const* const pRequestID, int&, const bool bReadAuthenticated, const bool bObserveAuthenticated, const bool bAdministratorAuthenticated, const bool bControlAuthenticated) const {
		constexpr std::array<std::string_view, 15> kPromptNames {
			"sourcejs.inspect_server",
			"sourcejs.diagnose_runtime",
			"sourcejs.inspect_plugin",
			"sourcejs.inspect_extension",
			"sourcejs.plan_plugin_reload",
			"sourcejs.plan_extension_reload",
			"sourcejs.review_permissions",
			"sourcejs.investigate_player",
			"sourcejs.inspect_entity",
			"sourcejs.plan_map_change",
			"sourcejs.tune_cvar",
			"sourcejs.profile_hot_path",
			"sourcejs.review_mcp_access",
			"sourcejs.build_incident_report",
			"sourcejs.explain_error"
		};

		rapidjson::Document Response = MakeResponse(pRequestID);
		if (!Request.HasMember("params") || !Request["params"].IsObject()) {
			AddErrorResponse(Response, -32602, "prompts/get requires a name.");
			return SerializeJSON(Response);
		}

		rapidjson::Value const& Parameters = Request["params"];
		auto const itName = Parameters.FindMember("name");
		if ((itName == Parameters.MemberEnd()) || !itName->value.IsString()) {
			AddErrorResponse(Response, -32602, "prompts/get requires a name.");
			return SerializeJSON(Response);
		}

		std::string const strName(itName->value.GetString(), itName->value.GetStringLength());
		std::string_view const strvRequiredScope = GetMCPPromptCatalogScope(strName);
		const bool bAuthorized =
			((strvRequiredScope == "sourcejs.read") && bReadAuthenticated)
			|| ((strvRequiredScope == "sourcejs.observe") && bObserveAuthenticated)
			|| ((strvRequiredScope == "sourcejs.admin") && bAdministratorAuthenticated)
			|| ((strvRequiredScope == "sourcejs.control") && bControlAuthenticated);
		if (!bAuthorized) {
			AddErrorResponse(Response, -32003, "The prompt requires a scope that is not present.");
			return SerializeJSON(Response);
		}

		if (std::find(kPromptNames.begin(), kPromptNames.end(), strName) == kPromptNames.end()) {
			AddErrorResponse(Response, -32602, "Prompt not found.");
			return SerializeJSON(Response);
		}

		std::string strArgumentSummary {};
		auto const itArguments = Parameters.FindMember("arguments");
		if ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) {
			strArgumentSummary = SerializeJSONValue(itArguments->value);
		}

		std::string const strText = "Prepare context for " + strName
			+ ". Use read-only MCP resources and tools to inspect the requested state. Arguments: " + strArgumentSummary;
		rapidjson::Document::AllocatorType& Allocator = Response.GetAllocator();
		rapidjson::Value Content(rapidjson::kObjectType);
		Content.AddMember("type", rapidjson::Value("text", Allocator), Allocator);
		Content.AddMember("text", rapidjson::Value(strText.c_str(), Allocator), Allocator);

		rapidjson::Value Message(rapidjson::kObjectType);
		Message.AddMember("role", rapidjson::Value("user", Allocator), Allocator);
		Message.AddMember("content", Content, Allocator);

		rapidjson::Value Messages(rapidjson::kArrayType);
		Messages.PushBack(Message, Allocator);

		rapidjson::Value Result(rapidjson::kObjectType);
		Result.AddMember("description", rapidjson::Value(strName.c_str(), Allocator), Allocator);
		Result.AddMember("messages", Messages, Allocator);
		Response.AddMember("result", Result, Allocator);

		return SerializeJSON(Response);
	}

	MCPServer::Impl::DynamicToolRecord const* MCPServer::Impl::FindDynamicTool(std::string_view strvName) const noexcept {
		for (auto const& Record : m_vecDynamicTools) {
			if (Record.m_strName == strvName) {
				return &Record;
			}
		}

		return nullptr;
	}

	bool MCPServer::Impl::IsAdministratorTool(std::string_view strvName) const noexcept {
		DynamicToolRecord const* const pDynamicTool = FindDynamicTool(strvName);
		if (pDynamicTool) {
			return pDynamicTool->m_strRequiredScope == "sourcejs.admin";
		}

		return (strvName == "mcp.clients.list")
			|| (strvName == "mcp.clients.get")
			|| (strvName == "mcp.clients.revoke")
			|| (strvName == "mcp.policy.get")
			|| (strvName == "mcp.policy.reload")
			|| (strvName == "mcp.auth.rotate")
			|| (strvName == "mcp.audit.query")
			|| (strvName == "sourcejs.selfcheck")
			|| (strvName == "sourcejs.listeners.remove")
			|| (strvName == "sourcejs.config.set")
			|| (strvName == "sourcejs.config.reload")
			|| (strvName == "sourcejs.minifastdl.enable")
			|| (strvName == "sourcejs.minifastdl.disable")
			|| (strvName == "sourcejs.runtime.gc")
			|| (strvName == "sourcejs.runtime.snapshot")
			|| (strvName == "sourcejs.profiler.start")
			|| (strvName == "sourcejs.profiler.stop")
			|| (strvName == "sourcejs.profiler.reset")
			|| (strvName == "sourcejs.profiler.export")
			|| (strvName == "sourcejs.profiler.v8.start")
			|| (strvName == "sourcejs.profiler.v8.stop")
			|| (strvName == "sourcejs.profiler.tracy.enable")
			|| (strvName == "sourcejs.profiler.tracy.disable")
			|| (strvName == "engine.console.clear")
			|| (strvName == "sourcejs.files.list")
			|| (strvName == "sourcejs.files.read")
			|| (strvName == "sourcejs.files.write")
			|| (strvName.starts_with("sourcejs.auth.") && (strvName != "sourcejs.auth.status"))
			|| (strvName.starts_with("sourcejs.plugins.") && !strvName.ends_with(".list"))
			|| (strvName.starts_with("sourcejs.extensions.") && !strvName.ends_with(".list"));
	}

	bool MCPServer::Impl::IsObserveTool(std::string_view strvName) const noexcept {
		DynamicToolRecord const* const pDynamicTool = FindDynamicTool(strvName);
		if (pDynamicTool) {
			return pDynamicTool->m_strRequiredScope == "sourcejs.observe";
		}

		return (strvName == "sourcejs.logs.read")
			|| (strvName == "sourcejs.errors.read")
			|| (strvName == "sourcejs.operations.get")
			|| (strvName == "sourcejs.listeners.list")
			|| (strvName == "sourcejs.events.query")
			|| (strvName == "sourcejs.events.replay")
			|| (strvName == "sourcejs.profiler.status")
			|| (strvName == "sourcejs.profiler.top")
			|| (strvName == "sourcejs.profiler.show")
			|| (strvName == "sourcejs.profiler.v8.status")
			|| (strvName == "sourcejs.profiler.tracy.status")
			|| (strvName == "engine.console.history")
			|| (strvName == "engine.map.history")
			|| (strvName == "engine.players.list")
			|| (strvName == "engine.players.get")
			|| (strvName == "engine.players.find")
			|| (strvName == "engine.entities.list")
			|| (strvName == "engine.entities.get")
			|| (strvName == "engine.entities.find")
			|| (strvName == "engine.entities.details")
			|| (strvName == "engine.entities.read_prop");
	}

	bool MCPServer::Impl::IsControlTool(std::string_view strvName) const noexcept {
		DynamicToolRecord const* const pDynamicTool = FindDynamicTool(strvName);
		if (pDynamicTool) {
			return pDynamicTool->m_strRequiredScope == "sourcejs.control";
		}

		return (strvName == "sourcejs.operations.cancel")
			|| (strvName == "sourcejs.commands.execute")
			|| (strvName == "sourcejs.events.emit")
			|| (strvName == "engine.console.execute")
			|| (strvName == "engine.cvars.set")
			|| (strvName == "engine.cvars.reset")
			|| (strvName == "engine.map.change")
			|| (strvName == "engine.map.set_next")
			|| (strvName == "engine.map.reload_cycle")
			|| (strvName == "engine.round.restart")
			|| (strvName == "engine.server.pause")
			|| (strvName == "engine.server.unpause")
			|| (strvName == "engine.stringtables.add")
			|| (strvName == "engine.entities.remove")
			|| (strvName == "engine.entities.spawn")
			|| (strvName == "engine.entities.write_prop")
			|| (strvName == "engine.entities.input")
			|| (strvName == "engine.entities.teleport")
			|| (strvName == "engine.entities.fire_output")
			|| (strvName == "engine.entities.write_datamap")
			|| (strvName == "engine.sound.play")
			|| (strvName == "engine.effects.particle")
			|| (strvName == "engine.effects.temp_entity")
			|| (strvName == "engine.messages.send")
			|| (strvName == "engine.precache.add");
	}

	bool MCPServer::Impl::IsModerationTool(std::string_view strvName) const noexcept {
		DynamicToolRecord const* const pDynamicTool = FindDynamicTool(strvName);
		if (pDynamicTool) {
			return pDynamicTool->m_strRequiredScope == "sourcejs.moderate";
		}

		return (strvName == "engine.players.message")
			|| (strvName == "engine.players.message_many")
			|| (strvName == "engine.players.kick")
			|| (strvName == "engine.players.kick_many")
			|| (strvName == "engine.players.ban")
			|| (strvName == "engine.players.ban_many")
			|| (strvName == "engine.players.unban")
			|| (strvName == "engine.players.rename")
			|| (strvName == "engine.players.slay")
			|| (strvName == "engine.players.slap")
			|| (strvName == "engine.players.voice")
			|| (strvName == "engine.players.voice_set")
			|| (strvName == "engine.players.voice_proximity")
			|| (strvName == "engine.players.chat");
	}

	bool MCPServer::Impl::IsNativeTool(std::string_view strvName) const noexcept {
		DynamicToolRecord const* const pDynamicTool = FindDynamicTool(strvName);
		if (pDynamicTool) {
			return pDynamicTool->m_strRequiredScope == "sourcejs.native";
		}

		return (strvName == "sourcejs.hooks.list")
			|| (strvName == "sourcejs.hooks.enable")
			|| (strvName == "sourcejs.hooks.create")
			|| (strvName == "sourcejs.hooks.disable")
			|| (strvName == "sourcejs.gamedata.list")
			|| (strvName == "sourcejs.gamedata.resolve")
			|| strvName.starts_with("sourcejs.memory.")
			|| strvName.starts_with("sourcejs.native.");
	}

	bool MCPServer::Impl::IsRootTool(std::string_view strvName) const noexcept {
		DynamicToolRecord const* const pDynamicTool = FindDynamicTool(strvName);
		if (pDynamicTool) {
			return pDynamicTool->m_strRequiredScope == "sourcejs.root";
		}

		return (strvName == "sourcejs.runtime.evaluate")
			|| (strvName == "sourcejs.runtime.call")
			|| (strvName == "sourcejs.files.delete");
	}

	bool MCPServer::Impl::IsMutationTool(std::string_view strvName) const noexcept {
		DynamicToolRecord const* const pDynamicTool = FindDynamicTool(strvName);
		if (pDynamicTool) {
			return !pDynamicTool->m_bReadOnly;
		}

		return (strvName == "mcp.auth.rotate")
			|| (strvName == "mcp.clients.revoke")
			|| (strvName == "mcp.policy.reload")
			|| (strvName == "sourcejs.operations.cancel")
			|| (strvName == "sourcejs.files.write")
			|| (strvName == "sourcejs.files.delete")
			|| (strvName == "sourcejs.config.set")
			|| (strvName == "sourcejs.config.reload")
			|| (strvName == "sourcejs.listeners.remove")
			|| ((strvName.starts_with("sourcejs.auth.") && (strvName != "sourcejs.auth.status")) && !strvName.ends_with(".list"))
			|| (strvName == "sourcejs.runtime.gc")
			|| (strvName == "sourcejs.runtime.snapshot")
			|| (strvName == "sourcejs.runtime.evaluate")
			|| (strvName == "sourcejs.runtime.call")
			|| (strvName == "sourcejs.commands.execute")
			|| (strvName == "sourcejs.events.emit")
			|| (strvName == "sourcejs.hooks.enable")
			|| (strvName == "sourcejs.hooks.create")
			|| (strvName == "sourcejs.hooks.disable")
			|| (strvName == "engine.messages.send")
			|| (strvName == "engine.stringtables.add")
			|| (strvName == "engine.entities.remove")
			|| (strvName == "engine.entities.spawn")
			|| (strvName == "engine.entities.write_prop")
			|| (strvName == "engine.entities.input")
			|| (strvName == "engine.entities.teleport")
			|| (strvName == "engine.entities.fire_output")
			|| (strvName == "engine.entities.write_datamap")
			|| (strvName == "engine.console.clear")
			|| strvName.starts_with("sourcejs.minifastdl.enable")
			|| (strvName == "sourcejs.minifastdl.disable")
			|| strvName.starts_with("sourcejs.profiler.start")
			|| (strvName == "sourcejs.profiler.stop")
			|| (strvName == "sourcejs.profiler.reset")
			|| (strvName == "sourcejs.profiler.export")
			|| (strvName == "sourcejs.profiler.v8.start")
			|| (strvName == "sourcejs.profiler.v8.stop")
			|| (strvName == "sourcejs.profiler.tracy.enable")
			|| (strvName == "sourcejs.profiler.tracy.disable")
			|| (strvName == "engine.cvars.set")
			|| (strvName == "engine.cvars.reset")
			|| (strvName == "engine.console.execute")
			|| (strvName == "engine.map.change")
			|| (strvName == "engine.map.set_next")
			|| (strvName == "engine.map.reload_cycle")
			|| (strvName == "engine.players.message")
			|| (strvName == "engine.players.message_many")
			|| (strvName == "engine.players.kick")
			|| (strvName == "engine.players.kick_many")
			|| (strvName == "engine.players.ban")
			|| (strvName == "engine.players.ban_many")
			|| (strvName == "engine.players.unban")
			|| (strvName == "engine.players.rename")
			|| (strvName == "engine.players.slay")
			|| (strvName == "engine.players.slap")
			|| (strvName == "engine.players.voice")
			|| (strvName == "engine.players.voice_set")
			|| (strvName == "engine.players.voice_proximity")
			|| (strvName == "engine.players.chat")
			|| (strvName == "engine.sound.play")
			|| (strvName == "engine.effects.particle")
			|| (strvName == "engine.effects.temp_entity")
			|| (strvName == "engine.precache.add")
			|| (strvName == "engine.round.restart")
			|| (strvName == "engine.server.pause")
			|| (strvName == "engine.server.unpause")
			|| (strvName == "sourcejs.native.handle.issue")
			|| (strvName == "sourcejs.memory.address.issue")
			|| (strvName == "sourcejs.memory.write")
			|| (strvName == "sourcejs.memory.call")
			|| ((strvName.starts_with("sourcejs.plugins.") || strvName.starts_with("sourcejs.extensions.")) && !strvName.ends_with(".list"));
	}

	bool MCPServer::Impl::ResolveNativeAddressHandle(std::string const& strHandle, std::uint64_t& unAddressOut) const noexcept {
		try {
			std::scoped_lock StateLock(m_Mutex);
			for (auto const& Record : m_vecNativeHandles) {
				if ((Record.m_strHandle == strHandle) && (Record.m_strKind == "address")
					&& (Record.m_unServerGeneration == m_unServerGeneration) && (Record.m_unMapGeneration == m_unMapGeneration)
					&& (Record.m_unAddress != 0)) {
					unAddressOut = Record.m_unAddress;
					return true;
				}
			}
		} catch (...) {
		}

		return false;
	}

	void MCPServer::Impl::ClearDynamicTools() noexcept {
		m_vecDynamicTools.clear();
	}

	bool MCPServer::Impl::ValidateToolArguments(std::string_view strvName, rapidjson::Document const& Request, rapidjson::Document& Response) const {
		rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
		rapidjson::Value const* pArguments = &EmptyArguments;
		if (Request.HasMember("params") && Request["params"].IsObject()) {
			rapidjson::Value const& Parameters = Request["params"];
			auto const itArguments = Parameters.FindMember("arguments");
			if (itArguments != Parameters.MemberEnd()) {
				pArguments = &itArguments->value;
			}
		}

		if (!pArguments->IsObject()) {
			AddErrorResponse(Response, -32602, "Tool arguments must be an object matching the published input schema.");
			return false;
		}

		std::string strSchema {};
		DynamicToolRecord const* const pDynamicTool = FindDynamicTool(strvName);
		if (pDynamicTool) {
			strSchema = pDynamicTool->m_strInputSchema;

		} else {
			std::string const strName(strvName);
			std::scoped_lock SchemaGuard(m_Mutex);
			auto itSchema = m_umapToolInputSchemas.find(strName);
			if (itSchema != m_umapToolInputSchemas.end()) {
				strSchema = itSchema->second;
			}
		}

		if (!strSchema.empty()) {
			rapidjson::Document Schema {};
			if ((strSchema.find('\0') != std::string::npos) || Schema.Parse(strSchema.data(), strSchema.size()).HasParseError() || !Schema.IsObject()) {
				AddErrorResponse(Response, -32603, "The published tool input schema is invalid.");
				return false;
			}

			rapidjson::SchemaDocument SchemaDocument(Schema);
			rapidjson::SchemaValidator Validator(SchemaDocument);
			if (!pArguments->Accept(Validator)) {
				AddErrorResponse(Response, -32602, "Tool arguments do not match the published input schema.");
				return false;
			}

			return true;
		}

		rapidjson::Value const& Arguments = *pArguments;
		auto HasStringMember = [&Arguments](char const* const pszName) {
			auto const itMember = Arguments.FindMember(pszName);

			return (itMember == Arguments.MemberEnd()) || itMember->value.IsString();
		};
		auto HasUnsignedMember = [&Arguments](char const* const pszName) {
			auto const itMember = Arguments.FindMember(pszName);

			return (itMember == Arguments.MemberEnd()) || itMember->value.IsUint();
		};
		auto HasIntegerMember = [&Arguments](char const* const pszName) {
			auto const itMember = Arguments.FindMember(pszName);

			return (itMember == Arguments.MemberEnd()) || itMember->value.IsInt();
		};

		bool bValid = true;
		if (strvName == "sourcejs.plugins.list") {
			bValid = HasUnsignedMember("limit") && HasUnsignedMember("cursor");
		} else if ((strvName == "engine.entities.get") || (strvName == "engine.players.get")) {
			bValid = HasIntegerMember("entity_index") && HasUnsignedMember("serial");
		} else if (strvName == "engine.cvars.set") {
			bValid = HasStringMember("name") && HasStringMember("value") && HasStringMember("confirm_token");
		}

		if (!bValid) {
			AddErrorResponse(Response, -32602, "Tool arguments do not match the published input schema.");
			return false;
		}

		return true;
	}

#if defined(SOURCEJS_HAS_OPENSSL_JWT)
	bool MCPServer::Impl::HasConfirmationToken(rapidjson::Document const& Request, std::string const& strClientID, std::string_view strvToolName) noexcept try {
#else
	bool MCPServer::Impl::HasConfirmationToken(rapidjson::Document const& Request, std::string const&, std::string_view) noexcept try {
#endif
#if defined(SOURCEJS_HAS_OPENSSL_JWT)
		constexpr std::string_view kVersionPrefix = "v1.";
		constexpr std::size_t kMaximumNonceLength = 128;

		std::uint64_t unMapGeneration = 0;
#endif
		std::string strExpectedToken {};
		bool bBoundConfirmation = true;
		{
			std::scoped_lock StateLock(m_Mutex);
			strExpectedToken = m_strConfirmToken;
			bBoundConfirmation = m_bBoundConfirmation;
#if defined(SOURCEJS_HAS_OPENSSL_JWT)
			unMapGeneration = m_unMapGeneration;
#endif
		}

		if (strExpectedToken.empty()) {
			return true;
		}

		if (!Request.HasMember("params") || !Request["params"].IsObject()) {
			return false;
		}

		rapidjson::Value const& Parameters = Request["params"];
		auto const itArguments = Parameters.FindMember("arguments");
		if ((itArguments == Parameters.MemberEnd()) || !itArguments->value.IsObject()) {
			return false;
		}

		rapidjson::Value const& Arguments = itArguments->value;
		auto const itToken = Arguments.FindMember("confirm_token");
		if ((itToken == Arguments.MemberEnd()) || !itToken->value.IsString()) {
			return false;
		}

		std::string_view const strvToken(itToken->value.GetString(), itToken->value.GetStringLength());
		if (strvToken.find('\0') != std::string_view::npos) {
			return false;
		}

		if (!bBoundConfirmation) {
			return ConstantTimeEquals(strvToken, strExpectedToken);
		}
#if defined(SOURCEJS_HAS_OPENSSL_JWT)
		if (!strvToken.starts_with(kVersionPrefix)) {
			return false;
		}

		const std::size_t unExpirationEnd = strvToken.find('.', kVersionPrefix.size());
		if (unExpirationEnd == std::string_view::npos) {
			return false;
		}

		const std::size_t unNonceEnd = strvToken.find('.', unExpirationEnd + 1);
		if ((unNonceEnd == std::string_view::npos) || (strvToken.find('.', unNonceEnd + 1) != std::string_view::npos)) {
			return false;
		}

		std::string_view const strvExpiration = strvToken.substr(kVersionPrefix.size(), unExpirationEnd - kVersionPrefix.size());
		std::uint64_t unExpiration = 0;
		const std::uint64_t unNow = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
		if (!ParseMCPDecimal(strvExpiration, unExpiration) || (unExpiration <= unNow) || (strvExpiration.front() == '0')) {
			return false;
		}

		std::string_view const strvNonce = strvToken.substr(unExpirationEnd + 1, unNonceEnd - unExpirationEnd - 1);
		std::string_view const strvSignature = strvToken.substr(unNonceEnd + 1);
		if (strvNonce.empty() || (strvNonce.size() > kMaximumNonceLength) || strvSignature.empty()) {
			return false;
		}

		rapidjson::Document ArgumentsCopy {};
		ArgumentsCopy.CopyFrom(Arguments, ArgumentsCopy.GetAllocator());
		ArgumentsCopy.RemoveMember("confirm_token");

		std::string const strArgumentHash = HashAuditInput(SerializeJSON(ArgumentsCopy));
		std::string const strSigningInput = strClientID + "\n" + std::string(strvToolName) + "\n" + strArgumentHash
			+ "\n" + std::to_string(unMapGeneration) + "\n" + std::string(strvExpiration) + "\n" + std::string(strvNonce);
		std::string strExpectedSignature {};
		if (!ComputeHMACSHA256Hex(strExpectedToken, strSigningInput, strExpectedSignature) || !ConstantTimeEquals(strvSignature, strExpectedSignature)) {
			return false;
		}

		std::scoped_lock StateLock(m_Mutex);
		if (!m_bBoundConfirmation || (m_unMapGeneration != unMapGeneration) || !ConstantTimeEquals(m_strConfirmToken, strExpectedToken)) {
			return false;
		}

		for (auto itUsedToken = m_umapUsedConfirmationTokens.begin(); itUsedToken != m_umapUsedConfirmationTokens.end();) {
			if (itUsedToken->second <= unNow) {
				itUsedToken = m_umapUsedConfirmationTokens.erase(itUsedToken);
			} else {
				++itUsedToken;
			}
		}

		return m_umapUsedConfirmationTokens.try_emplace(std::string(strvToken), unExpiration).second;
#else
		return false;
#endif
	} catch (...) {
		return false;
	}

	std::string MCPServer::Impl::BuildToolCallResponse(rapidjson::Document const& Request, std::string const& strClientID, rapidjson::Value const* const pRequestID, int&, const bool bReadAuthenticated, const bool bObserveAuthenticated, const bool bAdministratorAuthenticated, const bool bControlAuthenticated, const bool bModerateAuthenticated, const bool bNativeAuthenticated, const bool bRootAuthenticated) {
		rapidjson::Document Response = MakeResponse(pRequestID);
		if (!Request.HasMember("params") || !Request["params"].IsObject()) {
			AddErrorResponse(Response, -32602, "tools/call requires a name.");
			return SerializeJSON(Response);
		}

		rapidjson::Value const& Parameters = Request["params"];
		auto const itName = Parameters.FindMember("name");
		if ((itName == Parameters.MemberEnd()) || !itName->value.IsString()) {
			AddErrorResponse(Response, -32602, "tools/call requires a name.");
			return SerializeJSON(Response);
		}

		std::string const strName(itName->value.GetString(), itName->value.GetStringLength());
		if (strName.find('\0') != std::string::npos) {
			AddErrorResponse(Response, -32602, "tools/call requires a name.");
			return SerializeJSON(Response);
		}

		if (!ValidateToolArguments(strName, Request, Response)) {
			return SerializeJSON(Response);
		}

		if (strName.starts_with("sourcejs.runtime.") && !IsRuntimeAllowed()) {
			AddErrorResponse(Response, -32003, "The SourceJS runtime tools are disabled by MCP policy.");
			return SerializeJSON(Response);
		}

		const bool bRequiresNativePolicy =
			(strName == "sourcejs.hooks.list") || (strName == "sourcejs.hooks.enable")
			|| (strName == "sourcejs.hooks.create") || (strName == "sourcejs.hooks.disable")
			|| strName.starts_with("sourcejs.memory.") || strName.starts_with("sourcejs.native.");
		if (bRequiresNativePolicy && !IsNativeAllowed()) {
			AddErrorResponse(Response, -32003, "Native hook tools are disabled by MCP policy.");
			return SerializeJSON(Response);
		}

		const bool bObserveTool = IsObserveTool(strName);
		const bool bAdministratorTool = IsAdministratorTool(strName);
		const bool bControlTool = IsControlTool(strName);
		const bool bModerationTool = IsModerationTool(strName);
		const bool bNativeTool = IsNativeTool(strName);
		const bool bRootTool = IsRootTool(strName);
		if (!bReadAuthenticated && !bObserveTool && !bAdministratorTool && !bControlTool && !bModerationTool && !bNativeTool && !bRootTool) {
			AddErrorResponse(Response, -32003, "The tool requires sourcejs.read MCP scope.");
			return SerializeJSON(Response);
		}

		if (bObserveTool && !bObserveAuthenticated) {
			AddErrorResponse(Response, -32003, "The tool requires sourcejs.observe MCP scope.");
			return SerializeJSON(Response);
		}

		if (bAdministratorTool && !bAdministratorAuthenticated) {
			AddErrorResponse(Response, -32003, "The tool requires sourcejs.admin MCP scope.");
			return SerializeJSON(Response);
		}

		if (bControlTool && !bControlAuthenticated) {
			AddErrorResponse(Response, -32003, "The tool requires sourcejs.control MCP scope.");
			return SerializeJSON(Response);
		}

		if (bModerationTool && !bModerateAuthenticated) {
			AddErrorResponse(Response, -32003, "The tool requires sourcejs.moderate MCP scope.");
			return SerializeJSON(Response);
		}

		if (bNativeTool && !bNativeAuthenticated) {
			AddErrorResponse(Response, -32003, "The tool requires sourcejs.native MCP scope.");
			return SerializeJSON(Response);
		}

		if (bRootTool && !bRootAuthenticated) {
			AddErrorResponse(Response, -32003, "The tool requires root MCP authentication.");
			return SerializeJSON(Response);
		}

		if (IsMutationTool(strName) && !HasConfirmationToken(Request, strClientID, strName)) {
			AddErrorResponse(Response, -32006, "The mutating tool requires a valid confirmation token.");
			return SerializeJSON(Response);
		}

		if (IsSourceJSPermissionRequired(strName)) {
			std::string_view const strvPermission = (strName == "sourcejs.commands.execute") ? "mcp.commands.execute" : "mcp.players.control";
			if (!HasSourceJSPermission(strvPermission)) {
				AddErrorResponse(Response, -32003, "The operation is denied by SourceJS permission policy.");
				return SerializeJSON(Response);
			}
		}

		auto ReadListBounds = [&Parameters](std::size_t& unLimitOut, std::size_t& unCursorOut) {
			constexpr std::size_t kMaximumListLimit = 256;

			unLimitOut = kDefaultResultLimit;
			unCursorOut = 0;
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments == Parameters.MemberEnd()) || !itArguments->value.IsObject()) {
				return;
			}

			rapidjson::Value const& Arguments = itArguments->value;
			auto const itLimit = Arguments.FindMember("limit");
			if ((itLimit != Arguments.MemberEnd()) && itLimit->value.IsUint()) {
				unLimitOut = std::min<std::size_t>(itLimit->value.GetUint(), kMaximumListLimit);
			}

			auto const itCursor = Arguments.FindMember("cursor");
			if ((itCursor != Arguments.MemberEnd()) && itCursor->value.IsUint()) {
				unCursorOut = itCursor->value.GetUint();
			}
		};

		if (strName == "mcp.status") {
			AddTextResult(Response, BuildStatusText().c_str());
			return SerializeJSON(Response);
		}

		if (strName == "mcp.auth.status") {
			AddTextResult(Response, BuildAuthStatusText().c_str());
			return SerializeJSON(Response);
		}

		if (strName == "mcp.auth.rotate") {
			std::string const strToken = RotateAuthentication();
			if (strToken.empty()) {
				AddErrorResponse(Response, -32004, "MCP authentication rotation failed.");
				return SerializeJSON(Response);
			}

			PrintServerConsole("MCP auth token rotated in memory. New token: %s", strToken.c_str());
			AddTextResult(Response, "{\"rotated\":true,\"delivery\":\"server_console\"}");
			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.auth.status") {
			AddTextResult(Response, BuildSourceJSAuthStatusText().c_str());
			return SerializeJSON(Response);
		}

		if ((strName == "sourcejs.auth.players.list") || (strName == "sourcejs.auth.parents.list")) {
			std::size_t unLimit = kDefaultResultLimit;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			const bool bPlayerList = strName == "sourcejs.auth.players.list";
			std::string strSelector {};
			std::string strPermission {};
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) {
				rapidjson::Value const& Arguments = itArguments->value;
				char const* const pszSelectorName = bPlayerList ? "network_id" : "parent";
				auto const itSelector = Arguments.FindMember(pszSelectorName);
				if ((itSelector != Arguments.MemberEnd()) && itSelector->value.IsString()) {
					strSelector = itSelector->value.GetString();
				}

				auto const itPermission = Arguments.FindMember("permission");
				if ((itPermission != Arguments.MemberEnd()) && itPermission->value.IsString()) {
					strPermission = itPermission->value.GetString();
				}
			}

			char const* const pszExportName = bPlayerList ? "Players" : "Parents";
			char const* const pszFieldName = bPlayerList ? "players" : "parents";
			AddTextResult(Response, BuildAuthRecordsText(pszExportName, pszFieldName, strSelector, strPermission, unLimit, unCursor).c_str());
			return SerializeJSON(Response);
		}

		struct AuthCommand {
			std::string_view m_strvToolName;
			char const* m_pszTarget;
			char const* m_pszAction;
			char const* m_pszSubjectArgument;
			char const* m_pszValueArgument;
			char const* m_pszArgumentError;
		};

		static constexpr char kPlayerArgumentsError[] = "The tool requires a non-empty network_id and permission or parent.";
		static constexpr char kParentPermissionArgumentsError[] = "The tool requires non-empty parent and permission.";
		static constexpr char kParentInheritanceArgumentsError[] = "The tool requires non-empty parent and inherited_parent.";
		constexpr std::array<AuthCommand, 7> kAuthCommands {
			AuthCommand { "sourcejs.auth.players.grant", "player", "add", "network_id", "permission", kPlayerArgumentsError },
			AuthCommand { "sourcejs.auth.players.revoke", "player", "remove", "network_id", "permission", kPlayerArgumentsError },
			AuthCommand { "sourcejs.auth.players.add_parent", "player", "add_parent", "network_id", "parent", kPlayerArgumentsError },
			AuthCommand { "sourcejs.auth.players.remove_parent", "player", "remove_parent", "network_id", "parent", kPlayerArgumentsError },
			AuthCommand { "sourcejs.auth.parents.grant", "parent", "add", "parent", "permission", kParentPermissionArgumentsError },
			AuthCommand { "sourcejs.auth.parents.add_parent", "parent", "add_parent", "parent", "inherited_parent", kParentInheritanceArgumentsError },
			AuthCommand { "sourcejs.auth.parents.remove_parent", "parent", "remove_parent", "parent", "inherited_parent", kParentInheritanceArgumentsError }
		};
		auto const itAuthCommand = std::find_if(kAuthCommands.begin(), kAuthCommands.end(), [&strName](AuthCommand const& Command) {
			return Command.m_strvToolName == strName;
		});
		if (itAuthCommand != kAuthCommands.end()) {
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments == Parameters.MemberEnd()) || !itArguments->value.IsObject()) {
				AddErrorResponse(Response, -32602, itAuthCommand->m_pszArgumentError);
				return SerializeJSON(Response);
			}

			rapidjson::Value const& Arguments = itArguments->value;
			auto ReadAuthArgument = [&Arguments](char const* const pszName) -> std::string {
				auto const itArgument = Arguments.FindMember(pszName);
				if ((itArgument == Arguments.MemberEnd()) || !itArgument->value.IsString()) {
					return {};
				}

				std::string_view const strvValue(itArgument->value.GetString(), itArgument->value.GetStringLength());
				if (strvValue.find('\0') != std::string_view::npos) {
					return {};
				}

				return std::string(strvValue);
			};

			std::string const strSubject = ReadAuthArgument(itAuthCommand->m_pszSubjectArgument);
			std::string const strValue = ReadAuthArgument(itAuthCommand->m_pszValueArgument);
			if (strSubject.empty() || strValue.empty()) {
				AddErrorResponse(Response, -32602, itAuthCommand->m_pszArgumentError);
				return SerializeJSON(Response);
			}

			g_Application.GetRuntime().DispatchAuthenticationCommand({ "auth", "permission", itAuthCommand->m_pszTarget, itAuthCommand->m_pszAction, strSubject, strValue });
			AddTextResult(Response, "{\"ok\":true}");
			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.auth.reload") {
			RefreshSourceJSAuthentication(g_Application.GetRuntime());
			AddTextResult(Response, "{\"ok\":true}");
			return SerializeJSON(Response);
		}

		if ((strName == "sourcejs.files.list") || (strName == "sourcejs.files.read")
			|| (strName == "sourcejs.files.write") || (strName == "sourcejs.files.delete")) {
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;

			auto ReadString = [&Arguments](char const* const pszName) -> std::string_view {
				auto const itMember = Arguments.FindMember(pszName);
				if ((itMember == Arguments.MemberEnd()) || !itMember->value.IsString()) {
					return {};
				}

				return std::string_view(itMember->value.GetString(), itMember->value.GetStringLength());
			};

			std::string const strRoot(ReadString("root"));
			if (strRoot.empty() || (strRoot.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "The file tool requires an allowlisted root.");
				return SerializeJSON(Response);
			}

			std::string const strPath(ReadString("path"));
			const bool bList = strName == "sourcejs.files.list";
			if ((strPath.find('\0') != std::string::npos) || (!bList && strPath.empty())) {
				AddErrorResponse(Response, -32602, "The file tool requires a relative path.");
				return SerializeJSON(Response);
			}

			if (bList) {
				std::size_t unLimit = kDefaultResultLimit;
				std::size_t unCursor = 0;
				ReadListBounds(unLimit, unCursor);

				auto const itRecursive = Arguments.FindMember("recursive");
				const bool bRecursive = (itRecursive != Arguments.MemberEnd()) && itRecursive->value.IsBool() && itRecursive->value.GetBool();
				std::string const strResult = BuildMCPFileListJSON(strRoot, strPath, bRecursive, unLimit, unCursor);
				if (strResult.empty()) {
					AddErrorResponse(Response, -32004, "The requested file root or directory is unavailable.");
					return SerializeJSON(Response);
				}

				AddTextResult(Response, strResult.c_str());
				return SerializeJSON(Response);
			}

			if (strName == "sourcejs.files.read") {
				auto const itOffset = Arguments.FindMember("offset");
				const std::size_t unOffset = ((itOffset != Arguments.MemberEnd()) && itOffset->value.IsUint()) ? itOffset->value.GetUint() : 0;
				auto const itLength = Arguments.FindMember("length");
				const std::size_t unLength = ((itLength != Arguments.MemberEnd()) && itLength->value.IsUint()) ? std::min<std::size_t>(itLength->value.GetUint(), kMaximumBodyBytes) : kMaximumBodyBytes;

				std::string const strResult = BuildMCPFileReadJSON(strRoot, strPath, unOffset, unLength);
				if (strResult.empty()) {
					AddErrorResponse(Response, -32004, "The requested file could not be read.");
					return SerializeJSON(Response);
				}

				AddTextResult(Response, strResult.c_str());
				return SerializeJSON(Response);
			}

			const bool bWrite = strName == "sourcejs.files.write";
			std::filesystem::path PathFile {};
			bool bWritable = false;
			if (!ResolveMCPFilePath(strRoot, strPath, bWrite, PathFile, bWritable) || !bWritable) {
				AddErrorResponse(Response, -32003, "The requested path is outside the writable MCP roots.");
				return SerializeJSON(Response);
			}

			if (bWrite) {
				auto const itContent = Arguments.FindMember("content");
				if ((itContent == Arguments.MemberEnd()) || !itContent->value.IsString()) {
					AddErrorResponse(Response, -32602, "The file write tool requires string content.");
					return SerializeJSON(Response);
				}

				std::string_view const strvContent(itContent->value.GetString(), itContent->value.GetStringLength());
				auto const itAtomic = Arguments.FindMember("atomic");
				const bool bAtomic = ((itAtomic != Arguments.MemberEnd()) && itAtomic->value.IsBool()) ? itAtomic->value.GetBool() : true;
				if ((strvContent.size() > kMaximumBodyBytes) || !WriteMCPFileText(PathFile, strvContent, bAtomic)) {
					AddErrorResponse(Response, -32004, "The file could not be written.");
					return SerializeJSON(Response);
				}

				AddTextResult(Response, "{\"ok\":true}");
				return SerializeJSON(Response);
			}

			std::error_code ErrorCode {};
			const bool bRemoved = std::filesystem::remove(PathFile, ErrorCode) && !ErrorCode;
			AddTextResult(Response, bRemoved ? "{\"ok\":true}" : "{\"ok\":false}", !bRemoved);
			return SerializeJSON(Response);
		}

		const bool bListConfiguration = strName == "sourcejs.config.list";
		const bool bReadConfiguration = strName == "sourcejs.config.get";
		const bool bWriteConfiguration = strName == "sourcejs.config.set";
		const bool bReloadConfiguration = strName == "sourcejs.config.reload";
		if (bListConfiguration || bReadConfiguration || bWriteConfiguration || bReloadConfiguration) {
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto ReadConfigurationArgument = [&Arguments](char const* const pszName) -> std::string {
				auto const itArgument = Arguments.FindMember(pszName);
				if ((itArgument == Arguments.MemberEnd()) || !itArgument->value.IsString()) {
					return {};
				}

				return std::string(itArgument->value.GetString(), itArgument->value.GetStringLength());
			};

			std::string const strSection = ReadConfigurationArgument("section");
			if (bListConfiguration) {
				std::size_t unLimit = 0;
				std::size_t unCursor = 0;
				ReadListBounds(unLimit, unCursor);

				std::string const strResult = BuildMCPFileListJSON("config", strSection, true, unLimit, unCursor);
				if (strResult.empty()) {
					AddErrorResponse(Response, -32004, "The configuration section is unavailable.");
					return SerializeJSON(Response);
				}

				AddTextResult(Response, strResult.c_str());

				return SerializeJSON(Response);
			}

			if (bReloadConfiguration) {
				if (!ValidateMCPConfigSection(strSection)) {
					AddErrorResponse(Response, -32004, "The configuration section could not be reloaded.");
					return SerializeJSON(Response);
				}

				AddTextResult(Response, "{\"ok\":true}");

				return SerializeJSON(Response);
			}

			std::string const strKey = ReadConfigurationArgument("key");
			if (bReadConfiguration) {
				std::string const strResult = (strSection.empty() || strKey.empty()) ? std::string() : BuildMCPConfigGetJSON(strSection, strKey);
				if (strResult.empty()) {
					AddErrorResponse(Response, -32004, "The configuration value could not be read.");
					return SerializeJSON(Response);
				}

				AddTextResult(Response, strResult.c_str());

				return SerializeJSON(Response);
			}

			auto const itValue = Arguments.FindMember("value");
			if (strSection.empty() || strKey.empty() || (itValue == Arguments.MemberEnd()) || !SetMCPConfigJSON(strSection, strKey, itValue->value)) {
				AddErrorResponse(Response, -32004, "The configuration value could not be written.");
				return SerializeJSON(Response);
			}

			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.minifastdl.status") {
			AddTextResult(Response, BuildMiniFastDLStatusText().c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.profiler.status") {
			AddTextResult(Response, BuildProfilerStatusText().c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.profiler.v8.status") {
			V8Runtime const& Runtime = g_Application.GetRuntime();
			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("runtime_initialized", Runtime.IsInitialized(), Allocator);
			Result.AddMember("recording", Runtime.IsCPUProfilerRecording(), Allocator);
			Result.AddMember("plugin", rapidjson::Value(Runtime.GetCPUProfilerPlugin().c_str(), Allocator), Allocator);
			Result.AddMember("completed_samples", GetCompletedCPUProfileSampleCount(), Allocator);

			std::string const strResult = SerializeJSON(Result);
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.profiler.v8.start") {
			constexpr unsigned int kDefaultDurationSeconds = 60;
			constexpr unsigned int kMaximumDurationSeconds = 300;

			std::string_view strvPluginName {};
			unsigned int unDurationSeconds = kDefaultDurationSeconds;
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) {
				rapidjson::Value const& Arguments = itArguments->value;
				auto const itPlugin = Arguments.FindMember("plugin");
				if ((itPlugin != Arguments.MemberEnd()) && itPlugin->value.IsString()) {
					strvPluginName = std::string_view(itPlugin->value.GetString(), itPlugin->value.GetStringLength());
				}

				auto const itDuration = Arguments.FindMember("duration_seconds");
				if ((itDuration != Arguments.MemberEnd()) && itDuration->value.IsUint()) {
					unDurationSeconds = itDuration->value.GetUint();
				}
			}

			if (strvPluginName.empty() || (strvPluginName.find('\0') != std::string_view::npos)
				|| (unDurationSeconds == 0) || (unDurationSeconds > kMaximumDurationSeconds)) {
				AddErrorResponse(Response, -32602, "The tool requires a loaded plugin and duration_seconds between 1 and 300.");
				return SerializeJSON(Response);
			}

			std::array<std::string, 3> const arrArguments { "start", std::string(strvPluginName), std::to_string(unDurationSeconds) };
			V8Runtime& Runtime = g_Application.GetRuntime();
			Runtime.DispatchCPUProfilerCommand(arrArguments);

			const bool bStarted = Runtime.IsCPUProfilerRecording();
			AddTextResult(Response, bStarted ? "{\"ok\":true}" : "{\"ok\":false}", !bStarted);

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.profiler.v8.stop") {
			std::array<std::string, 1> const arrArguments { "stop" };
			V8Runtime& Runtime = g_Application.GetRuntime();
			Runtime.DispatchCPUProfilerCommand(arrArguments);

			const bool bStopped = !Runtime.IsCPUProfilerRecording();
			AddTextResult(Response, bStopped ? "{\"ok\":true}" : "{\"ok\":false}", !bStopped);

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.profiler.tracy.status") {
			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("available", IsTracyEnabledForMCP() || IsTracyConnected(), Allocator);
			Result.AddMember("enabled", IsTracyEnabledForMCP(), Allocator);
			Result.AddMember("connected", IsTracyConnected(), Allocator);

			std::string const strResult = SerializeJSON(Result);
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.profiler.tracy.enable") {
			const bool bEnabled = EnableTracyForMCP();
			AddTextResult(Response, bEnabled ? "{\"ok\":true}" : "{\"ok\":false}", !bEnabled);

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.profiler.tracy.disable") {
			const bool bDisabled = DisableTracyForMCP();
			AddTextResult(Response, bDisabled ? "{\"ok\":true}" : "{\"ok\":false}", !bDisabled);

			return SerializeJSON(Response);
		}

		if ((strName == "sourcejs.profiler.top") || (strName == "sourcejs.profiler.show")) {
			constexpr std::size_t kMaximumReportRows = 30;

			std::string_view strvPluginName {};
			std::string_view strvSort = "total";
			std::size_t unLimit = kMaximumReportRows;
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) {
				rapidjson::Value const& Arguments = itArguments->value;
				auto const itPluginName = Arguments.FindMember("name");
				if ((itPluginName != Arguments.MemberEnd()) && itPluginName->value.IsString()) {
					strvPluginName = std::string_view(itPluginName->value.GetString(), itPluginName->value.GetStringLength());
				}

				auto const itSort = Arguments.FindMember("sort");
				if ((itSort != Arguments.MemberEnd()) && itSort->value.IsString()) {
					strvSort = std::string_view(itSort->value.GetString(), itSort->value.GetStringLength());
				}

				auto const itLimit = Arguments.FindMember("limit");
				if ((itLimit != Arguments.MemberEnd()) && itLimit->value.IsUint()) {
					unLimit = std::min<std::size_t>(itLimit->value.GetUint(), kMaximumReportRows);
				}
			}

			if ((strName == "sourcejs.profiler.show") && strvPluginName.empty()) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.name.");
				return SerializeJSON(Response);
			}

			if ((strvSort != "total") && (strvSort != "self") && (strvSort != "p95") && (strvSort != "max") && (strvSort != "calls")) {
				AddErrorResponse(Response, -32602, "arguments.sort must be total, self, p95, max or calls.");
				return SerializeJSON(Response);
			}

			std::vector<ProfilerReportRow> vecRows {};
			std::size_t unSampleCount = 0;
			std::size_t unDroppedSamples = 0;
			const bool bCaptureAvailable = BuildProfilerReport(strvPluginName, strvSort, unLimit, vecRows, unSampleCount, unDroppedSamples);

			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("capture_available", bCaptureAvailable, Allocator);
			Result.AddMember("sample_count", unSampleCount, Allocator);
			Result.AddMember("dropped_samples", unDroppedSamples, Allocator);

			rapidjson::Value Rows(rapidjson::kArrayType);
			for (auto const& Row : vecRows) {
				rapidjson::Value Entry(rapidjson::kObjectType);
				Entry.AddMember("name", rapidjson::Value(Row.m_strName.c_str(), Allocator), Allocator);
				Entry.AddMember("calls", Row.m_unCalls, Allocator);
				Entry.AddMember("total_ms", Row.m_dblTotalMilliseconds, Allocator);
				Entry.AddMember("self_ms", Row.m_dblSelfMilliseconds, Allocator);
				Entry.AddMember("p95_ms", Row.m_dblP95Milliseconds, Allocator);
				Entry.AddMember("max_ms", Row.m_dblMaximumMilliseconds, Allocator);
				Rows.PushBack(Entry, Allocator);
			}

			Result.AddMember("rows", Rows, Allocator);
			std::string const strResult = SerializeJSON(Result);
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.profiler.export") {
			std::string_view strvFormat {};
			std::string_view strvExportName {};
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) {
				rapidjson::Value const& Arguments = itArguments->value;
				auto const itFormat = Arguments.FindMember("format");
				if ((itFormat != Arguments.MemberEnd()) && itFormat->value.IsString()) {
					strvFormat = std::string_view(itFormat->value.GetString(), itFormat->value.GetStringLength());
				}

				auto const itExportName = Arguments.FindMember("name");
				if ((itExportName != Arguments.MemberEnd()) && itExportName->value.IsString()) {
					strvExportName = std::string_view(itExportName->value.GetString(), itExportName->value.GetStringLength());
				}
			}

			if ((strvFormat != "perfetto") && (strvFormat != "cpuprofile")) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.format equal to perfetto or cpuprofile.");
				return SerializeJSON(Response);
			}

			const bool bQueued = QueueProfilerExport(strvFormat, strvExportName);
			ProfilerExportStatus const ExportStatus = GetProfilerExportStatus();

			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("queued", bQueued, Allocator);
			Result.AddMember("pending", ExportStatus.m_bPending, Allocator);
			Result.AddMember("finished", ExportStatus.m_bFinished, Allocator);
			Result.AddMember("successful", ExportStatus.m_bSuccessful, Allocator);
			Result.AddMember("format", rapidjson::Value(ExportStatus.m_strFormat.c_str(), Allocator), Allocator);
			Result.AddMember("message", rapidjson::Value(ExportStatus.m_strMessage.c_str(), Allocator), Allocator);

			std::string const strResult = SerializeJSON(Result);
			AddTextResult(Response, strResult.c_str(), !bQueued);

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.profiler.start") {
			constexpr std::uint32_t kDefaultDurationSeconds = 60;

			std::uint32_t unDurationSeconds = kDefaultDurationSeconds;
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) {
				rapidjson::Value const& Arguments = itArguments->value;
				auto const itDuration = Arguments.FindMember("duration_seconds");
				if ((itDuration != Arguments.MemberEnd()) && itDuration->value.IsUint()) {
					unDurationSeconds = itDuration->value.GetUint();
				}
			}

			std::array<std::string, 2> const arrArguments { "start", std::to_string(unDurationSeconds) };
			DispatchProfilerCommand(arrArguments);

			const bool bStarted = IsProfilerRecording();
			AddTextResult(Response, bStarted ? "{\"ok\":true}" : "{\"ok\":false}", !bStarted);

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.profiler.stop") {
			std::array<std::string, 1> const arrArguments { "stop" };
			DispatchProfilerCommand(arrArguments);

			const bool bStopped = !IsProfilerRecording();
			AddTextResult(Response, bStopped ? "{\"ok\":true}" : "{\"ok\":false}", !bStopped);

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.profiler.reset") {
			std::array<std::string, 1> const arrArguments { "reset" };
			DispatchProfilerCommand(arrArguments);

			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.minifastdl.enable") {
			std::uint16_t unPort = kDefaultMiniFastDLPort;
			bool bPublicBind = false;
			bool bEnableBzip2 = false;
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) {
				rapidjson::Value const& Arguments = itArguments->value;
				auto const itPort = Arguments.FindMember("port");
				const unsigned int unRequestedPort = ((itPort != Arguments.MemberEnd()) && itPort->value.IsUint()) ? itPort->value.GetUint() : 0;
				if ((unRequestedPort > 0) && (unRequestedPort <= std::numeric_limits<std::uint16_t>::max())) {
					unPort = static_cast<std::uint16_t>(unRequestedPort);
				}

				auto const itPublicBind = Arguments.FindMember("public");
				bPublicBind = (itPublicBind != Arguments.MemberEnd()) && itPublicBind->value.IsBool() && itPublicBind->value.GetBool();

				auto const itEnableBzip2 = Arguments.FindMember("enable_bz2");
				bEnableBzip2 = (itEnableBzip2 != Arguments.MemberEnd()) && itEnableBzip2->value.IsBool() && itEnableBzip2->value.GetBool();
			}

			std::string const strBindAddress = bPublicBind ? ResolvePublicBindAddress(m_pEngineInterfaces) : "127.0.0.1";
			const bool bStarted = !strBindAddress.empty() && StartMiniFastDLHTTP(strBindAddress, unPort, bEnableBzip2);
			AddTextResult(Response, bStarted ? "{\"ok\":true}" : "{\"ok\":false}", !bStarted);

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.minifastdl.disable") {
			StopMiniFastDLHTTP();
			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "mcp.clients.list") {
			std::size_t unLimit = 0;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			AddTextResult(Response, BuildClientListText(unLimit, unCursor).c_str());

			return SerializeJSON(Response);
		}

		const bool bGetClient = strName == "mcp.clients.get";
		const bool bRevokeClient = strName == "mcp.clients.revoke";
		if (bGetClient || bRevokeClient) {
			std::string strRequestedClientID {};
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) {
				rapidjson::Value const& Arguments = itArguments->value;
				auto const itClientID = Arguments.FindMember("client_id");
				if ((itClientID != Arguments.MemberEnd()) && itClientID->value.IsString()) {
					strRequestedClientID.assign(itClientID->value.GetString(), itClientID->value.GetStringLength());
				}
			}

			if (strRequestedClientID.empty() || (strRequestedClientID.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.client_id.");
				return SerializeJSON(Response);
			}

			if (bGetClient) {
				AddTextResult(Response, BuildClientText(strRequestedClientID).c_str());

				return SerializeJSON(Response);
			}

			const bool bRevoked = RevokeClient(strRequestedClientID);
			AddTextResult(Response, bRevoked ? "{\"ok\":true}" : "{\"ok\":false}", !bRevoked);

			return SerializeJSON(Response);
		}

		if (strName == "mcp.policy.get") {
			AddTextResult(Response, BuildPolicyText().c_str());

			return SerializeJSON(Response);
		}

		if (strName == "mcp.policy.reload") {
			RefreshAuthentication();
			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "mcp.audit.query") {
			constexpr int kMinimumHTTPStatusCode = 100;
			constexpr int kMaximumHTTPStatusCode = 599;

			std::size_t unLimit = 0;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			std::string strPrincipal {};
			std::string strOperation {};
			int nStatus = 0;
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) {
				rapidjson::Value const& Arguments = itArguments->value;
				auto const itPrincipal = Arguments.FindMember("principal");
				if (itPrincipal != Arguments.MemberEnd()) {
					strPrincipal = GetJSONStringView(itPrincipal->value);
				}

				auto const itOperation = Arguments.FindMember("operation");
				if (itOperation != Arguments.MemberEnd()) {
					strOperation = GetJSONStringView(itOperation->value);
				}

				auto const itStatus = Arguments.FindMember("status");
				if ((itStatus != Arguments.MemberEnd()) && itStatus->value.IsInt()) {
					nStatus = itStatus->value.GetInt();
				}
			}

			if ((nStatus != 0) && ((nStatus < kMinimumHTTPStatusCode) || (nStatus > kMaximumHTTPStatusCode))) {
				AddErrorResponse(Response, -32602, "arguments.status must be between 100 and 599.");
				return SerializeJSON(Response);
			}

			AddTextResult(Response, BuildAuditText(unLimit, unCursor, strPrincipal, strOperation, nStatus).c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.status") {
			AddTextResult(Response, BuildSourceJSStatusText().c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.capabilities") {
			auto FindCapabilityText = [](rapidjson::Document const& Resource) -> char const* {
				if (Resource.HasParseError() || !Resource.IsObject()) {
					return nullptr;
				}

				auto const itResult = Resource.FindMember("result");
				if ((itResult == Resource.MemberEnd()) || !itResult->value.IsObject()) {
					return nullptr;
				}

				rapidjson::Value const& Result = itResult->value;
				auto const itContents = Result.FindMember("contents");
				if ((itContents == Result.MemberEnd()) || !itContents->value.IsArray() || itContents->value.Empty()) {
					return nullptr;
				}

				rapidjson::Value const& Content = itContents->value[0];
				if (!Content.IsObject()) {
					return nullptr;
				}

				auto const itText = Content.FindMember("text");

				return ((itText != Content.MemberEnd()) && itText->value.IsString()) ? itText->value.GetString() : nullptr;
			};

			rapidjson::Document CapabilityRequest(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& CapabilityAllocator = CapabilityRequest.GetAllocator();
			rapidjson::Value CapabilityParameters(rapidjson::kObjectType);
			CapabilityParameters.AddMember("uri", rapidjson::Value("sourcejs://capabilities", CapabilityAllocator), CapabilityAllocator);
			CapabilityRequest.AddMember("params", CapabilityParameters, CapabilityAllocator);

			int nResourceStatus = HTTP_OK;
			std::string const strResourceResponse = BuildResourceResponse(CapabilityRequest, nullptr, nResourceStatus, bReadAuthenticated, bObserveAuthenticated, bAdministratorAuthenticated, bNativeAuthenticated);
			rapidjson::Document ResourceDocument {};
			ResourceDocument.Parse(strResourceResponse.data(), strResourceResponse.size());
			char const* const pszCapabilityText = FindCapabilityText(ResourceDocument);
			if (!pszCapabilityText) {
				AddErrorResponse(Response, -32004, "The SourceJS capability registry is unavailable.");
				return SerializeJSON(Response);
			}

			AddTextResult(Response, pszCapabilityText);

			return SerializeJSON(Response);
		}

		const bool bSearchAPI = strName == "sourcejs.api.search";
		if (bSearchAPI || (strName == "sourcejs.api.read")) {
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto ReadAPIArgument = [&Arguments](char const* const pszName) -> std::string_view {
				auto const itArgument = Arguments.FindMember(pszName);

				return (itArgument != Arguments.MemberEnd()) ? GetJSONStringView(itArgument->value) : std::string_view {};
			};

			std::string_view const strvModule = ReadAPIArgument("module");
			if (bSearchAPI) {
				constexpr std::size_t kDefaultSearchLimit = 32;
				constexpr std::size_t kMaximumSearchLimit = 256;
				constexpr char kModuleKind[] = "module";

				std::string_view const strvQuery = ReadAPIArgument("query");
				if (strvQuery.empty()) {
					AddErrorResponse(Response, -32602, "The tool requires arguments.query.");
					return SerializeJSON(Response);
				}

				std::string_view const strvKind = ReadAPIArgument("kind");
				auto const itLimit = Arguments.FindMember("limit");
				const std::size_t unLimit = ((itLimit != Arguments.MemberEnd()) && itLimit->value.IsUint())
					? std::min<std::size_t>(itLimit->value.GetUint(), kMaximumSearchLimit) : kDefaultSearchLimit;

				rapidjson::Document Result(rapidjson::kObjectType);
				rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
				rapidjson::Value Matches(rapidjson::kArrayType);
				if (strvKind.empty() || (strvKind == kModuleKind)) {
					std::vector<std::string> const& vecModules = g_Application.GetModuleRegistry().GetNativeModules();
					const std::size_t unModuleCount = std::min(vecModules.size(), kMaximumSearchLimit);
					for (std::size_t unIndex = 0; (unIndex < unModuleCount) && (Matches.Size() < unLimit); ++unIndex) {
						std::string const& strModuleName = vecModules[unIndex];
						if ((!strvModule.empty() && (strModuleName.find(strvModule) == std::string::npos))
							|| (strModuleName.find(strvQuery) == std::string::npos)) {
							continue;
						}

						rapidjson::Value Match(rapidjson::kObjectType);
						Match.AddMember("module", rapidjson::Value(strModuleName.c_str(), Allocator), Allocator);
						Match.AddMember("name", rapidjson::Value(strModuleName.c_str(), Allocator), Allocator);
						Match.AddMember("kind", rapidjson::Value(kModuleKind, Allocator), Allocator);
						Matches.PushBack(Match, Allocator);
					}
				}

				Result.AddMember("matches", Matches, Allocator);
				Result.AddMember("next_cursor", rapidjson::Value(), Allocator);

				std::string const strResult = SerializeJSON(Result);
				AddTextResult(Response, strResult.c_str());

				return SerializeJSON(Response);
			}

			if (strvModule.empty() || (strvModule.find('\0') != std::string_view::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.module.");
				return SerializeJSON(Response);
			}

			std::string_view const strvSection = ReadAPIArgument("section");
			if (strvSection.find('\0') != std::string_view::npos) {
				AddErrorResponse(Response, -32602, "arguments.section must not contain null bytes.");
				return SerializeJSON(Response);
			}

			std::string const strResult = BuildRuntimeInspectText(std::string(strvModule), std::string(strvSection));
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		const bool bGetOperation = strName == "sourcejs.operations.get";
		if (bGetOperation || (strName == "sourcejs.operations.cancel")) {
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itOperationID = Arguments.FindMember("operation_id");
			std::string_view const strvOperationID = (itOperationID != Arguments.MemberEnd()) ? GetJSONStringView(itOperationID->value) : std::string_view {};
			std::uint64_t unOperationID = 0;
			if (!ParseMCPDecimal(strvOperationID, unOperationID) || (unOperationID == 0)) {
				AddErrorResponse(Response, -32602, "The tool requires a numeric arguments.operation_id.");
				return SerializeJSON(Response);
			}

			if (bGetOperation) {
				AddTextResult(Response, BuildOperationText(unOperationID).c_str());

				return SerializeJSON(Response);
			}

			auto const itReason = Arguments.FindMember("reason");
			std::string_view const strvReason = (itReason != Arguments.MemberEnd()) ? GetJSONStringView(itReason->value) : std::string_view {};
			if (strvReason.find('\0') != std::string_view::npos) {
				AddErrorResponse(Response, -32602, "arguments.reason must not contain null bytes.");
				return SerializeJSON(Response);
			}

			const bool bCancelled = CancelOperation(unOperationID, std::string(strvReason));

			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("ok", bCancelled, Allocator);
			Result.AddMember("operation_id", rapidjson::Value(itOperationID->value.GetString(), itOperationID->value.GetStringLength(), Allocator), Allocator);

			std::string const strResult = SerializeJSON(Result);
			AddTextResult(Response, strResult.c_str(), !bCancelled);

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.version") {
			AddTextResult(Response, BuildVersionText().c_str());

			return SerializeJSON(Response);
		}

		const bool bListModules = strName == "sourcejs.modules.list";
		if (bListModules || (strName == "sourcejs.commands.list")) {
			std::size_t unLimit = 0;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			std::string const strResult = bListModules ? BuildModuleListText(unLimit, unCursor) : BuildCommandListText(unLimit, unCursor);
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		auto ReadNamedArgument = [&Parameters](char const* const pszName) -> std::string_view {
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments == Parameters.MemberEnd()) || !itArguments->value.IsObject()) {
				return {};
			}

			rapidjson::Value const& Arguments = itArguments->value;
			auto const itArgument = Arguments.FindMember(pszName);

			return (itArgument != Arguments.MemberEnd()) ? GetJSONStringView(itArgument->value) : std::string_view {};
		};

		if (strName == "sourcejs.commands.describe") {
			std::string_view const strvCommandName = ReadNamedArgument("name");
			if (strvCommandName.empty() || (strvCommandName.find('\0') != std::string_view::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.name.");
				return SerializeJSON(Response);
			}

			std::string const strCommandName(strvCommandName);
			ConCommandBase const* const pCommand = m_pEngineInterfaces ? m_pEngineInterfaces->FindCommandBase(strCommandName) : nullptr;
			char const* const pszHelpText = pCommand ? pCommand->GetHelpText() : nullptr;

			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("found", pCommand != nullptr, Allocator);
			Result.AddMember("name", rapidjson::Value(strCommandName.c_str(), Allocator), Allocator);
			Result.AddMember("help", rapidjson::Value(pszHelpText ? pszHelpText : "", Allocator), Allocator);

			std::string const strResult = SerializeJSON(Result);
			AddTextResult(Response, strResult.c_str(), pCommand == nullptr);

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.listeners.list") {
			std::string strResultJSON {};
			if (!CallRuntimeModuleFunctionJSON(g_Application.GetRuntime(), "listeners", "ListMCPListenerRecordsJSON", {}, strResultJSON)) {
				AddErrorResponse(Response, -32004, "The SourceJS listener inventory is unavailable.");
				return SerializeJSON(Response);
			}

			AddTextResult(Response, strResultJSON.c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.listeners.remove") {
			std::string_view const strvListenerID = ReadNamedArgument("listener_id");
			if (strvListenerID.empty() || (strvListenerID.find('\0') != std::string_view::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.listener_id.");
				return SerializeJSON(Response);
			}

			std::vector<std::string> const vecArguments { SerializeJSONString(std::string(strvListenerID)) };
			std::string strResultJSON {};
			if (!CallRuntimeModuleFunctionJSON(g_Application.GetRuntime(), "listeners", "RemoveMCPListenerJSON", vecArguments, strResultJSON)) {
				AddErrorResponse(Response, -32004, "The SourceJS listener could not be removed.");
				return SerializeJSON(Response);
			}

			const bool bRemoved = strResultJSON == "true";
			AddTextResult(Response, bRemoved ? "{\"ok\":true}" : "{\"ok\":false}", !bRemoved);

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.events.catalog") {
			AddTextResult(Response, BuildEventCatalogText().c_str());

			return SerializeJSON(Response);
		}

		if ((strName == "sourcejs.events.query") || (strName == "sourcejs.events.replay")) {
			constexpr std::size_t kMaximumFilterLength = 256;

			std::size_t unLimit = 0;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			std::string const strTopic(ReadNamedArgument("topic"));
			std::string const strFilter(ReadNamedArgument("filter"));
			std::uint64_t unFromTimestamp = 0;
			std::uint64_t unToTimestamp = 0;
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) {
				rapidjson::Value const& Arguments = itArguments->value;
				auto const itFrom = Arguments.FindMember("from");
				if ((itFrom != Arguments.MemberEnd()) && itFrom->value.IsUint64()) {
					unFromTimestamp = itFrom->value.GetUint64();
				}

				auto const itTo = Arguments.FindMember("to");
				if ((itTo != Arguments.MemberEnd()) && itTo->value.IsUint64()) {
					unToTimestamp = itTo->value.GetUint64();
				}
			}

			const bool bReversedRange = (unToTimestamp > 0) && (unFromTimestamp > unToTimestamp);
			if ((strFilter.size() > kMaximumFilterLength) || bReversedRange) {
				AddErrorResponse(Response, -32602, "The event filter is too long or has an invalid time range.");
				return SerializeJSON(Response);
			}

			std::string const strResult = BuildEventRecentText(unLimit, unCursor, strTopic, strFilter, unFromTimestamp, unToTimestamp);
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.events.emit") {
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itTopic = Arguments.FindMember("topic");
			std::string_view const strvTopic = (itTopic != Arguments.MemberEnd()) ? GetJSONStringView(itTopic->value) : std::string_view {};
			auto const itPayload = Arguments.FindMember("payload");
			if (strvTopic.empty() || (strvTopic.find('\0') != std::string_view::npos)
				|| (itPayload == Arguments.MemberEnd()) || !itPayload->value.IsObject()) {
				AddErrorResponse(Response, -32602, "The tool requires a non-empty topic and object payload.");
				return SerializeJSON(Response);
			}

			RecordEvent(std::string(strvTopic), "sourcejs", SerializeJSONValue(itPayload->value));
			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.errors.read") {
			AddTextResult(Response, BuildErrorText().c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.logs.read") {
			constexpr std::size_t kMaximumLogResultLimit = 256;

			std::size_t unLimit = kDefaultResultLimit;
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) {
				rapidjson::Value const& Arguments = itArguments->value;
				auto const itLimit = Arguments.FindMember("limit");
				if ((itLimit != Arguments.MemberEnd()) && itLimit->value.IsUint()) {
					unLimit = std::min<std::size_t>(itLimit->value.GetUint(), kMaximumLogResultLimit);
				}
			}

			AddTextResult(Response, BuildLogText(unLimit).c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.gamedata.list") {
			std::size_t unLimit = 0;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			std::string_view const strvFilter = ReadNamedArgument("filter");
			if (strvFilter.size() > kMaximumMCPGameDataSelectorLength) {
				AddErrorResponse(Response, -32602, "arguments.filter exceeds 256 bytes.");
				return SerializeJSON(Response);
			}

			std::string strFilesJSON {};
			if (!CallRuntimeModuleFunctionJSON(g_Application.GetRuntime(), "memory/manager", "GetAllGameDataFiles", {}, strFilesJSON)) {
				AddErrorResponse(Response, -32004, "The SourceJS GameData manager is unavailable.");
				return SerializeJSON(Response);
			}

			rapidjson::Document Files {};
			if (Files.Parse(strFilesJSON.data(), strFilesJSON.size()).HasParseError() || !Files.IsArray()) {
				AddErrorResponse(Response, -32004, "The SourceJS GameData manager returned an invalid file list.");
				return SerializeJSON(Response);
			}

			auto ReadFileProperty = [](rapidjson::Value const& File, char const* const pszName) -> std::string_view {
				auto const itProperty = File.FindMember(pszName);

				return ((itProperty != File.MemberEnd()) && itProperty->value.IsString()) ? GetJSONStringView(itProperty->value) : std::string_view("");
			};

			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			rapidjson::Value FilesResult(rapidjson::kArrayType);
			rapidjson::Value NextCursor {};
			rapidjson::SizeType unMatchedCount = 0;
			for (auto const& File : Files.GetArray()) {
				if (!File.IsObject()) {
					continue;
				}

				std::string_view const strvFileName = ReadFileProperty(File, "Name");
				std::string_view const strvPath = ReadFileProperty(File, "Path");
				if (!strvFilter.empty() && (strvFileName.find(strvFilter) == std::string_view::npos)
					&& (strvPath.find(strvFilter) == std::string_view::npos)) {
					continue;
				}

				if (unMatchedCount < unCursor) {
					++unMatchedCount;
					continue;
				}

				if (FilesResult.Size() == unLimit) {
					if (unLimit > 0) {
						NextCursor.SetUint(unMatchedCount);
					}

					break;
				}

				rapidjson::Value Entry(rapidjson::kObjectType);
				Entry.AddMember("name", rapidjson::Value(strvFileName.data(), static_cast<rapidjson::SizeType>(strvFileName.size()), Allocator), Allocator);
				Entry.AddMember("path", rapidjson::Value(strvPath.data(), static_cast<rapidjson::SizeType>(strvPath.size()), Allocator), Allocator);
				FilesResult.PushBack(Entry, Allocator);
				++unMatchedCount;
			}

			Result.AddMember("next_cursor", NextCursor, Allocator);
			Result.AddMember("files", FilesResult, Allocator);
			std::string const strResult = SerializeJSON(Result);
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.gamedata.resolve") {
			std::string_view const strvGameDataName = ReadNamedArgument("name");
			std::string_view const strvPlatform = ReadNamedArgument("platform");
			std::string_view const strvBranch = ReadNamedArgument("branch");
			auto IsBoundedSelector = [](std::string_view strvSelector) -> bool {
				return (strvSelector.size() <= kMaximumMCPGameDataSelectorLength) && (strvSelector.find('\0') == std::string_view::npos);
			};

			if (strvGameDataName.empty() || !IsBoundedSelector(strvGameDataName) || !IsBoundedSelector(strvPlatform) || !IsBoundedSelector(strvBranch)) {
				AddErrorResponse(Response, -32602, "The tool requires a bounded arguments.name and optional platform/branch.");
				return SerializeJSON(Response);
			}

			std::vector<std::string> vecArguments { "memory", std::string(strvGameDataName) };
			if (!strvBranch.empty()) {
				vecArguments.emplace_back(strvBranch);
			}

			std::string strPathsJSON {};
			if (!CallRuntimeModuleFunctionJSON(g_Application.GetRuntime(), "memory/manager", "GetGameDataPaths", vecArguments, strPathsJSON)) {
				AddErrorResponse(Response, -32004, "The SourceJS GameData resolver is unavailable.");
				return SerializeJSON(Response);
			}

			rapidjson::Document Paths {};
			if (Paths.Parse(strPathsJSON.data(), strPathsJSON.size()).HasParseError() || (!Paths.IsArray() && !Paths.IsNull())) {
				AddErrorResponse(Response, -32004, "The SourceJS GameData resolver returned invalid paths.");
				return SerializeJSON(Response);
			}

			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("name", rapidjson::Value(strvGameDataName.data(), static_cast<rapidjson::SizeType>(strvGameDataName.size()), Allocator), Allocator);
			Result.AddMember("platform", rapidjson::Value(strvPlatform.empty() ? "" : strvPlatform.data(), static_cast<rapidjson::SizeType>(strvPlatform.size()), Allocator), Allocator);
			Result.AddMember("branch", rapidjson::Value(strvBranch.empty() ? "" : strvBranch.data(), static_cast<rapidjson::SizeType>(strvBranch.size()), Allocator), Allocator);
			rapidjson::Value PathsValue {};
			PathsValue.CopyFrom(Paths, Allocator);
			Result.AddMember("paths", PathsValue, Allocator);
			Result.AddMember("resolved", Paths.IsArray() && !Paths.Empty(), Allocator);

			std::string const strResult = SerializeJSON(Result);
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.memory.address.issue") {
			constexpr std::size_t kMaximumRetainedHandles = 256;

			std::string_view const strvFileName = ReadNamedArgument("file");
			std::string_view const strvAddressName = ReadNamedArgument("address_name");
			if (strvFileName.empty() || (strvFileName.size() > kMaximumMCPGameDataSelectorLength)
				|| (strvFileName.find('\0') != std::string_view::npos)
				|| strvAddressName.empty() || (strvAddressName.size() > kMaximumMCPGameDataSelectorLength)
				|| (strvAddressName.find('\0') != std::string_view::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires bounded arguments.file and arguments.address_name.");
				return SerializeJSON(Response);
			}

			std::vector<std::string> const vecArguments { SerializeJSONString(std::string(strvFileName)), SerializeJSONString(std::string(strvAddressName)) };
			std::string strAddressJSON {};
			if (!CallRuntimeModuleFunctionJSON(g_Application.GetRuntime(), "memory/manager", "GetGameDataAddressText", vecArguments, strAddressJSON)) {
				AddErrorResponse(Response, -32004, "The SourceJS GameData address resolver is unavailable.");
				return SerializeJSON(Response);
			}

			rapidjson::Document AddressValue {};
			if (AddressValue.Parse(strAddressJSON.data(), strAddressJSON.size()).HasParseError() || !AddressValue.IsString()) {
				AddErrorResponse(Response, -32004, "The GameData address could not be resolved.");
				return SerializeJSON(Response);
			}

			std::uint64_t unAddress = 0;
			if (!ParseMCPDecimal(GetJSONStringView(AddressValue), unAddress) || (unAddress == 0)) {
				AddErrorResponse(Response, -32004, "The GameData address is invalid or unavailable.");
				return SerializeJSON(Response);
			}

			std::string const strToken = GenerateBearerToken();
			if (strToken.empty()) {
				AddErrorResponse(Response, -32004, "The opaque address handle could not be generated.");
				return SerializeJSON(Response);
			}

			std::string const strHandle = "na_" + strToken;
			std::uint64_t unServerGeneration = 0;
			std::uint64_t unMapGeneration = 0;
			{
				std::scoped_lock Guard(m_Mutex);
				unServerGeneration = m_unServerGeneration;
				unMapGeneration = m_unMapGeneration;
				m_vecNativeHandles.push_back(NativeHandleRecord { strHandle, "address", -1, 0, unServerGeneration, unMapGeneration, unAddress });

				while (m_vecNativeHandles.size() > kMaximumRetainedHandles) {
					m_vecNativeHandles.erase(m_vecNativeHandles.begin());
				}
			}

			QueueSSEEvent("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/resources/updated\",\"params\":{\"uri\":\"sourcejs://native/handles\"}}", true);

			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("handle", rapidjson::Value(strHandle.c_str(), Allocator), Allocator);
			Result.AddMember("address_ref", rapidjson::Value(strHandle.c_str(), Allocator), Allocator);
			Result.AddMember("kind", rapidjson::Value("address", Allocator), Allocator);
			Result.AddMember("server_generation", unServerGeneration, Allocator);
			Result.AddMember("map_generation", unMapGeneration, Allocator);
			Result.AddMember("valid", true, Allocator);

			std::string const strResult = SerializeJSON(Result);
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		const bool bReadMemory = strName == "sourcejs.memory.read";
		if (bReadMemory || (strName == "sourcejs.memory.write")) {
			constexpr std::int64_t kMaximumAbsoluteOffset = 4096;
			constexpr unsigned int kMaximumStringLength = 4096;

			std::string const strHandle(ReadNamedArgument("address_ref"));
			std::string const strFormat(ReadNamedArgument("format"));
			std::int64_t nOffset = 0;
			unsigned int unLength = 0;
			rapidjson::Value const* pValue = nullptr;
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) {
				rapidjson::Value const& Arguments = itArguments->value;
				auto const itOffset = Arguments.FindMember("offset");
				if ((itOffset != Arguments.MemberEnd()) && itOffset->value.IsInt64()) {
					nOffset = itOffset->value.GetInt64();
				}

				auto const itLength = Arguments.FindMember("length");
				if ((itLength != Arguments.MemberEnd()) && itLength->value.IsUint()) {
					unLength = itLength->value.GetUint();
				}

				auto const itValue = Arguments.FindMember("value");
				if (itValue != Arguments.MemberEnd()) {
					pValue = &itValue->value;
				}
			}

			NativeHandleRecord FoundRecord {};
			bool bFound = false;
			{
				std::scoped_lock Guard(m_Mutex);
				for (auto const& Record : m_vecNativeHandles) {
					if ((Record.m_strHandle == strHandle) && (Record.m_strKind == "address")) {
						FoundRecord = Record;
						bFound = true;
						break;
					}
				}
			}

			const bool bInvalidStringLength = bReadMemory && (strFormat == "string") && ((unLength == 0) || (unLength > kMaximumStringLength));
			if (!bFound || (FoundRecord.m_unAddress == 0)
				|| (FoundRecord.m_unServerGeneration != m_unServerGeneration) || (FoundRecord.m_unMapGeneration != m_unMapGeneration)
				|| !IsMemoryDataType(strFormat) || (nOffset < -kMaximumAbsoluteOffset) || (nOffset > kMaximumAbsoluteOffset)
				|| bInvalidStringLength || (!bReadMemory && !pValue)) {
				AddErrorResponse(Response, -32004, "The opaque address handle is stale or the memory arguments are invalid.");
				return SerializeJSON(Response);
			}

			std::vector<std::string> vecArguments {};
			vecArguments.push_back(SerializeJSONString(std::to_string(FoundRecord.m_unAddress)));
			vecArguments.push_back(SerializeJSONString(strFormat));
			vecArguments.push_back(SerializeJSONString(std::to_string(nOffset)));
			if (bReadMemory) {
				vecArguments.push_back(std::to_string(unLength));
			} else {
				vecArguments.insert(vecArguments.begin() + 2, SerializeJSONValue(*pValue));
			}

			std::string strResultJSON {};
			char const* const pszExport = bReadMemory ? "ReadMemoryJSON" : "WriteMemoryJSON";
			if (!CallRuntimeModuleFunctionJSON(g_Application.GetRuntime(), "memory/manager", pszExport, vecArguments, strResultJSON)) {
				AddErrorResponse(Response, -32004, "The SourceJS memory operation failed.");
				return SerializeJSON(Response);
			}

			if (!bReadMemory) {
				AddTextResult(Response, "{\"ok\":true}");

				return SerializeJSON(Response);
			}

			rapidjson::Document ValueResult {};
			if (ValueResult.Parse(strResultJSON.data(), strResultJSON.size()).HasParseError()) {
				AddErrorResponse(Response, -32004, "The SourceJS memory read returned invalid JSON.");
				return SerializeJSON(Response);
			}

			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			rapidjson::Value ValueCopy {};
			ValueCopy.CopyFrom(ValueResult, Allocator);
			Result.AddMember("value", ValueCopy, Allocator);

			std::string const strResult = SerializeJSON(Result);
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.memory.call") {
			constexpr rapidjson::SizeType kMaximumArgumentCount = 16;

			std::string const strHandle(ReadNamedArgument("address_ref"));
			std::string const strConvention(ReadNamedArgument("calling_convention"));
			std::string const strReturnType(ReadNamedArgument("return_type"));
			rapidjson::Value const* pArgumentTypes = nullptr;
			rapidjson::Value const* pArguments = nullptr;
			auto const itToolArguments = Parameters.FindMember("arguments");
			if ((itToolArguments != Parameters.MemberEnd()) && itToolArguments->value.IsObject()) {
				rapidjson::Value const& ToolArguments = itToolArguments->value;
				auto const itArgumentTypes = ToolArguments.FindMember("argument_types");
				if ((itArgumentTypes != ToolArguments.MemberEnd()) && itArgumentTypes->value.IsArray()) {
					pArgumentTypes = &itArgumentTypes->value;
				}

				auto const itCallArguments = ToolArguments.FindMember("arguments");
				if ((itCallArguments != ToolArguments.MemberEnd()) && itCallArguments->value.IsArray()) {
					pArguments = &itCallArguments->value;
				}
			}

			NativeHandleRecord FoundRecord {};
			bool bFound = false;
			{
				std::scoped_lock Guard(m_Mutex);
				for (auto const& Record : m_vecNativeHandles) {
					if ((Record.m_strHandle == strHandle) && (Record.m_strKind == "address")) {
						FoundRecord = Record;
						bFound = true;
						break;
					}
				}
			}

			bool bArgumentTypesValid = pArgumentTypes && (pArgumentTypes->Size() <= kMaximumArgumentCount);
			if (bArgumentTypesValid) {
				for (auto const& ArgumentType : pArgumentTypes->GetArray()) {
					if (!ArgumentType.IsString() || !IsMemoryDataType(GetJSONStringView(ArgumentType))) {
						bArgumentTypesValid = false;
						break;
					}
				}
			}

			if (!bFound || (FoundRecord.m_unAddress == 0)
				|| (FoundRecord.m_unServerGeneration != m_unServerGeneration) || (FoundRecord.m_unMapGeneration != m_unMapGeneration)
				|| !pArgumentTypes || !pArguments || (pArgumentTypes->Size() != pArguments->Size()) || !bArgumentTypesValid
				|| !IsMemoryCallingConvention(strConvention) || !IsMemoryDataType(strReturnType)) {
				AddErrorResponse(Response, -32004, "The opaque address handle is stale or the memory call arguments are invalid.");
				return SerializeJSON(Response);
			}

			std::vector<std::string> const vecArguments {
				SerializeJSONString(std::to_string(FoundRecord.m_unAddress)),
				SerializeJSONString(strConvention),
				SerializeJSONValue(*pArguments),
				SerializeJSONValue(*pArgumentTypes),
				SerializeJSONString(strReturnType),
			};
			std::string strResultJSON {};
			if (!CallRuntimeModuleFunctionJSON(g_Application.GetRuntime(), "memory/manager", "CallMemoryJSON", vecArguments, strResultJSON)) {
				AddErrorResponse(Response, -32004, "The SourceJS memory call failed.");
				return SerializeJSON(Response);
			}

			rapidjson::Document ValueResult {};
			if (ValueResult.Parse(strResultJSON.data(), strResultJSON.size()).HasParseError()) {
				AddErrorResponse(Response, -32004, "The SourceJS memory call returned invalid JSON.");
				return SerializeJSON(Response);
			}

			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			rapidjson::Value ValueCopy {};
			ValueCopy.CopyFrom(ValueResult, Allocator);
			Result.AddMember("value", ValueCopy, Allocator);

			std::string const strResult = SerializeJSON(Result);
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.hooks.create") {
			constexpr rapidjson::SizeType kMaximumArgumentCount = 16;

			std::string const strHandle(ReadNamedArgument("address_ref"));
			std::string const strHookType(ReadNamedArgument("hook_type"));
			std::string const strCallingConvention(ReadNamedArgument("calling_convention"));
			std::string const strReturnType(ReadNamedArgument("return_type"));
			rapidjson::Value const* pArgumentTypes = nullptr;
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) {
				rapidjson::Value const& Arguments = itArguments->value;
				auto const itArgumentTypes = Arguments.FindMember("argument_types");
				if ((itArgumentTypes != Arguments.MemberEnd()) && itArgumentTypes->value.IsArray()) {
					pArgumentTypes = &itArgumentTypes->value;
				}
			}

			NativeHandleRecord FoundRecord {};
			bool bFound = false;
			{
				std::scoped_lock Guard(m_Mutex);
				for (auto const& Record : m_vecNativeHandles) {
					if ((Record.m_strHandle == strHandle) && (Record.m_strKind == "address")) {
						FoundRecord = Record;
						bFound = true;
						break;
					}
				}
			}

			bool bArgumentTypesValid = pArgumentTypes && (pArgumentTypes->Size() <= kMaximumArgumentCount);
			if (bArgumentTypesValid) {
				for (auto const& ArgumentType : pArgumentTypes->GetArray()) {
					if (!ArgumentType.IsString() || !IsMemoryHookArgumentType(GetJSONStringView(ArgumentType))) {
						bArgumentTypesValid = false;
						break;
					}
				}
			}

			const bool bHookTypeValid = (strHookType == "pre") || (strHookType == "post");
			if (!bFound || (FoundRecord.m_unAddress == 0) || (FoundRecord.m_unAddress > std::numeric_limits<std::uintptr_t>::max())
				|| (FoundRecord.m_unServerGeneration != m_unServerGeneration) || (FoundRecord.m_unMapGeneration != m_unMapGeneration)
				|| !bHookTypeValid || !IsMemoryCallingConvention(strCallingConvention) || !IsMemoryHookReturnType(strReturnType) || !bArgumentTypesValid) {
				AddErrorResponse(Response, -32004, "The opaque address handle is stale or the native hook arguments are invalid.");
				return SerializeJSON(Response);
			}

			const std::uintptr_t unAddress = static_cast<std::uintptr_t>(FoundRecord.m_unAddress);
			if (g_Application.GetMemoryHookManager().HasHookAtAddress(unAddress)) {
				AddErrorResponse(Response, -32004, "A native hook already exists at the requested address.");
				return SerializeJSON(Response);
			}

			std::vector<std::string> const vecArguments {
				SerializeJSONString(std::to_string(FoundRecord.m_unAddress)),
				SerializeJSONString(strHookType),
				SerializeJSONString(strCallingConvention),
				SerializeJSONValue(*pArgumentTypes),
				SerializeJSONString(strReturnType),
			};
			std::string strResultJSON {};
			if (!CallRuntimeModuleFunctionJSON(g_Application.GetRuntime(), "memory/manager", "CreateMemoryHookJSON", vecArguments, strResultJSON)) {
				AddErrorResponse(Response, -32004, "The SourceJS native hook could not be created.");
				return SerializeJSON(Response);
			}

			rapidjson::Document HookResult {};
			HookResult.Parse(strResultJSON.data(), strResultJSON.size());
			auto HasStringField = [&HookResult](char const* const pszName) -> bool {
				auto const itField = HookResult.FindMember(pszName);

				return (itField != HookResult.MemberEnd()) && itField->value.IsString();
			};
			if (HookResult.HasParseError() || !HookResult.IsObject() || !HookResult.HasMember("id") || !HookResult["id"].IsInt()
				|| !HasStringField("address") || !HasStringField("trampoline_address") || !HasStringField("hook_type") || !HasStringField("callback_mode")) {
				AddErrorResponse(Response, -32004, "The SourceJS native hook returned invalid metadata.");
				return SerializeJSON(Response);
			}

			AddTextResult(Response, strResultJSON.c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.hooks.list") {
			AddTextResult(Response, BuildHookListText().c_str());

			return SerializeJSON(Response);
		}

		auto ReadHookID = [&Parameters]() -> int {
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments == Parameters.MemberEnd()) || !itArguments->value.IsObject()) {
				return 0;
			}

			rapidjson::Value const& Arguments = itArguments->value;
			auto const itHookID = Arguments.FindMember("hook_id");

			return ((itHookID != Arguments.MemberEnd()) && itHookID->value.IsInt()) ? itHookID->value.GetInt() : 0;
		};

		if (strName == "sourcejs.hooks.enable") {
			const int nHookID = ReadHookID();
			MemoryHookManager& Manager = g_Application.GetMemoryHookManager();
			if ((nHookID <= 0) || !Manager.HasHook(nHookID)) {
				AddErrorResponse(Response, -32004, "The requested native hook was not found.");
				return SerializeJSON(Response);
			}

			Manager.SetDisabled(false);

			std::string const strResult = "{\"ok\":true,\"hook_id\":" + std::to_string(nHookID) + ",\"enabled\":true}";
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.native.handles.list") {
			AddTextResult(Response, BuildNativeHandleListText().c_str());

			return SerializeJSON(Response);
		}

		auto MatchesEntitySerial = [this](const int nEntityIndex, const unsigned int unSerial) -> bool {
			edict_t const* const pEdict = ((nEntityIndex >= 0) && m_pEngineInterfaces) ? m_pEngineInterfaces->GetEdict(nEntityIndex) : nullptr;

			return pEdict && !pEdict->IsFree() && (static_cast<unsigned int>(static_cast<unsigned short>(pEdict->m_NetworkSerialNumber)) == unSerial);
		};

		auto BuildNativeHandleResultText = [](NativeHandleRecord const& Record, const bool bValid) -> std::string {
			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("handle", rapidjson::Value(Record.m_strHandle.c_str(), Allocator), Allocator);
			Result.AddMember("kind", rapidjson::Value(Record.m_strKind.c_str(), Allocator), Allocator);
			Result.AddMember("entity_index", Record.m_nEntityIndex, Allocator);
			Result.AddMember("serial", Record.m_unSerial, Allocator);
			Result.AddMember("server_generation", Record.m_unServerGeneration, Allocator);
			Result.AddMember("map_generation", Record.m_unMapGeneration, Allocator);
			Result.AddMember("valid", bValid, Allocator);

			return SerializeJSON(Result);
		};

		if (strName == "sourcejs.native.handle.issue") {
			constexpr std::size_t kMaximumRetainedHandles = 256;

			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itEntityIndex = Arguments.FindMember("entity_index");
			auto const itSerial = Arguments.FindMember("serial");
			if ((itEntityIndex == Arguments.MemberEnd()) || !itEntityIndex->value.IsInt()
				|| (itSerial == Arguments.MemberEnd()) || !itSerial->value.IsUint()) {
				AddErrorResponse(Response, -32004, "The native handle target is missing or stale.");
				return SerializeJSON(Response);
			}

			const int nEntityIndex = itEntityIndex->value.GetInt();
			const unsigned int unSerial = itSerial->value.GetUint();
			if (!MatchesEntitySerial(nEntityIndex, unSerial)) {
				AddErrorResponse(Response, -32004, "The native handle target is missing or stale.");
				return SerializeJSON(Response);
			}

			std::string const strToken = GenerateBearerToken();
			if (strToken.empty()) {
				AddErrorResponse(Response, -32004, "The native handle could not be generated.");
				return SerializeJSON(Response);
			}

			NativeHandleRecord Record { "nh_" + strToken, "entity", nEntityIndex, unSerial, 0, 0, 0 };
			{
				std::scoped_lock Guard(m_Mutex);
				Record.m_unServerGeneration = m_unServerGeneration;
				Record.m_unMapGeneration = m_unMapGeneration;
				m_vecNativeHandles.push_back(Record);

				while (m_vecNativeHandles.size() > kMaximumRetainedHandles) {
					m_vecNativeHandles.erase(m_vecNativeHandles.begin());
				}
			}

			QueueSSEEvent("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/resources/updated\",\"params\":{\"uri\":\"sourcejs://native/handles\"}}", true);

			std::string const strResult = BuildNativeHandleResultText(Record, true);
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.native.handle.validate") {
			std::string const strHandle(ReadNamedArgument("handle"));
			if (strHandle.empty() || (strHandle.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.handle.");
				return SerializeJSON(Response);
			}

			NativeHandleRecord FoundRecord {};
			bool bFound = false;
			bool bValid = false;
			{
				std::scoped_lock Guard(m_Mutex);
				for (auto const& Record : m_vecNativeHandles) {
					if (Record.m_strHandle == strHandle) {
						FoundRecord = Record;
						bFound = true;
						bValid = (Record.m_unServerGeneration == m_unServerGeneration) && (Record.m_unMapGeneration == m_unMapGeneration);
						break;
					}
				}
			}

			if (!bFound) {
				rapidjson::Document InvalidResult(rapidjson::kObjectType);
				rapidjson::Document::AllocatorType& Allocator = InvalidResult.GetAllocator();
				InvalidResult.AddMember("handle", rapidjson::Value(strHandle.c_str(), Allocator), Allocator);
				InvalidResult.AddMember("valid", false, Allocator);

				std::string const strResult = SerializeJSON(InvalidResult);
				AddTextResult(Response, strResult.c_str());

				return SerializeJSON(Response);
			}

			if (bValid && (FoundRecord.m_strKind == "entity")) {
				bValid = MatchesEntitySerial(FoundRecord.m_nEntityIndex, FoundRecord.m_unSerial);
			}

			std::string const strResult = BuildNativeHandleResultText(FoundRecord, bValid);
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.hooks.disable") {
			const int nHookID = ReadHookID();
			const bool bRemoved = (nHookID > 0) && g_Application.GetMemoryHookManager().Remove(nHookID);
			AddTextResult(Response, bRemoved ? "{\"ok\":true}" : "{\"ok\":false}", !bRemoved);

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.commands.execute") {
			std::string_view const strvCommandName = ReadNamedArgument("name");
			std::vector<std::string> vecArguments {};
			auto const itRequestArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& RequestArguments = ((itRequestArguments != Parameters.MemberEnd()) && itRequestArguments->value.IsObject())
				? itRequestArguments->value : EmptyArguments;
			auto const itCommandArguments = RequestArguments.FindMember("arguments");
			if (itCommandArguments != RequestArguments.MemberEnd()) {
				if (!itCommandArguments->value.IsArray()) {
					AddErrorResponse(Response, -32602, "arguments.arguments must be an array.");
					return SerializeJSON(Response);
				}

				for (auto const& Argument : itCommandArguments->value.GetArray()) {
					if (!Argument.IsString()) {
						AddErrorResponse(Response, -32602, "arguments.arguments must contain only strings.");
						return SerializeJSON(Response);
					}

					std::string_view const strvArgument = GetJSONStringView(Argument);
					if (strvArgument.find('\0') != std::string_view::npos) {
						AddErrorResponse(Response, -32602, "arguments.arguments must not contain null bytes.");
						return SerializeJSON(Response);
					}

					vecArguments.emplace_back(strvArgument);
				}
			}

			if (strvCommandName.empty() || (strvCommandName.find('\0') != std::string_view::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.name.");
				return SerializeJSON(Response);
			}

			vecArguments.insert(vecArguments.begin(), std::string(strvCommandName));
			g_Application.GetCommandDispatcher().Dispatch(vecArguments);
			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "engine.console.execute") {
			constexpr std::size_t kMaximumHistoryEntries = 256;

			std::string_view const strvCommand = ReadNamedArgument("command");
			IVEngineServer* const pEngine = m_pEngineInterfaces ? m_pEngineInterfaces->GetEngine() : nullptr;
			if (!pEngine || strvCommand.empty() || (strvCommand.find('\0') != std::string_view::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.command and a connected engine.");
				return SerializeJSON(Response);
			}

			const bool bDeferredMCPDisable = strvCommand.starts_with("sjs mcp disable");
			if (bDeferredMCPDisable) {
				std::scoped_lock Guard(m_Mutex);
				m_bDeferredStopRequested = true;

			} else {
				std::string strEngineCommand(strvCommand);
				if (strEngineCommand.back() != '\n') {
					strEngineCommand.push_back('\n');
				}

				pEngine->ServerCommand(strEngineCommand.c_str());
				pEngine->ServerExecute();
			}

			{
				std::scoped_lock Guard(m_Mutex);
				m_deqConsoleHistory.emplace_back(strvCommand);

				while (m_deqConsoleHistory.size() > kMaximumHistoryEntries) {
					m_deqConsoleHistory.pop_front();
				}
			}

			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "engine.console.history") {
			std::size_t unLimit = 0;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			AddTextResult(Response, BuildConsoleHistoryText(unLimit, unCursor).c_str());

			return SerializeJSON(Response);
		}

		if (strName == "engine.console.clear") {
			{
				std::scoped_lock Guard(m_Mutex);
				m_deqConsoleHistory.clear();
			}

			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "engine.map.change") {
			constexpr unsigned int kMaximumDelaySeconds = 3600;

			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itDelay = Arguments.FindMember("delay_seconds");
			if ((itDelay != Arguments.MemberEnd()) && (!itDelay->value.IsUint() || (itDelay->value.GetUint() > kMaximumDelaySeconds))) {
				AddErrorResponse(Response, -32602, "arguments.delay_seconds must be between 0 and 3600.");
				return SerializeJSON(Response);
			}

			const unsigned int unDelaySeconds = (itDelay != Arguments.MemberEnd()) ? itDelay->value.GetUint() : 0;
			std::string strMapName(ReadNamedArgument("map"));
			std::string strLandmark(ReadNamedArgument("landmark"));
			IVEngineServer* const pEngine = m_pEngineInterfaces ? m_pEngineInterfaces->GetEngine() : nullptr;
			if (!pEngine || strMapName.empty() || (strMapName.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.map and a connected engine.");
				return SerializeJSON(Response);
			}

			if (strLandmark.find('\0') != std::string::npos) {
				AddErrorResponse(Response, -32602, "arguments.landmark must not contain null bytes.");
				return SerializeJSON(Response);
			}

			if (unDelaySeconds == 0) {
				pEngine->ChangeLevel(strMapName.c_str(), strLandmark.empty() ? nullptr : strLandmark.c_str());

			} else {
				m_MapChangeDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(unDelaySeconds);
				m_strPendingMap = std::move(strMapName);
				m_strPendingLandmark = std::move(strLandmark);
				m_bMapChangeScheduled = true;
			}

			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "engine.map.set_next") {
			std::string const strMapName(ReadNamedArgument("map"));
			ICvar* const pCVar = m_pEngineInterfaces ? m_pEngineInterfaces->GetCVar() : nullptr;
			const bool bMapNameValid = !strMapName.empty() && (strMapName.find('\0') == std::string::npos);
			ConVar* const pNextLevel = (pCVar && bMapNameValid) ? pCVar->FindVar("nextlevel") : nullptr;
			if (!pNextLevel) {
				AddErrorResponse(Response, -32602, "The tool requires an existing ConVar named nextlevel and a non-empty arguments.map.");
				return SerializeJSON(Response);
			}

			pNextLevel->SetValue(strMapName.c_str());
			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "engine.map.reload_cycle") {
			std::string const strFileName(ReadNamedArgument("file"));
			ICvar* const pCVar = m_pEngineInterfaces ? m_pEngineInterfaces->GetCVar() : nullptr;
			const bool bFileNameValid = !strFileName.empty() && (strFileName.find('\0') == std::string::npos);
			ConVar* const pMapCycleFile = (pCVar && bFileNameValid) ? pCVar->FindVar("mapcyclefile") : nullptr;
			IVEngineServer* const pEngine = m_pEngineInterfaces ? m_pEngineInterfaces->GetEngine() : nullptr;
			if (!pMapCycleFile || !pEngine) {
				AddErrorResponse(Response, -32602, "The tool requires an existing mapcyclefile ConVar, a connected engine and a non-empty arguments.file.");
				return SerializeJSON(Response);
			}

			pMapCycleFile->SetValue(strFileName.c_str());
			pEngine->ServerCommand("mapcycle_reload\n");
			pEngine->ServerExecute();
			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "engine.round.status") {
			AddTextResult(Response, BuildRoundStatusText().c_str());

			return SerializeJSON(Response);
		}

		auto ReadOptionalSeconds = [&Parameters](char const* const pszName, unsigned int& unSecondsOut) -> bool {
			constexpr unsigned int kMaximumSeconds = 3600;

			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itSeconds = Arguments.FindMember(pszName);
			if (itSeconds == Arguments.MemberEnd()) {
				unSecondsOut = 0;
				return true;
			}

			if (!itSeconds->value.IsUint() || (itSeconds->value.GetUint() > kMaximumSeconds)) {
				return false;
			}

			unSecondsOut = itSeconds->value.GetUint();

			return true;
		};

		if (strName == "engine.round.restart") {
			unsigned int unDelaySeconds = 0;
			if (!ReadOptionalSeconds("delay_seconds", unDelaySeconds)) {
				AddErrorResponse(Response, -32602, "arguments.delay_seconds must be between 0 and 3600.");
				return SerializeJSON(Response);
			}

			IVEngineServer* const pEngine = m_pEngineInterfaces ? m_pEngineInterfaces->GetEngine() : nullptr;
			if (!pEngine) {
				AddErrorResponse(Response, -32004, "The Source Engine is not connected.");
				return SerializeJSON(Response);
			}

			std::string const strCommand = "mp_restartgame " + std::to_string(unDelaySeconds) + "\n";
			pEngine->ServerCommand(strCommand.c_str());
			pEngine->ServerExecute();
			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "engine.server.pause") {
			unsigned int unDurationSeconds = 0;
			if (!ReadOptionalSeconds("duration_seconds", unDurationSeconds)) {
				AddErrorResponse(Response, -32602, "arguments.duration_seconds must be between 0 and 3600.");
				return SerializeJSON(Response);
			}

			if (!SetMCPServerPaused(m_pEngineInterfaces, true)) {
				AddErrorResponse(Response, -32004, "The Source Engine pause API is unavailable or failed.");
				return SerializeJSON(Response);
			}

			m_PauseDeadline = (unDurationSeconds > 0) ? (std::chrono::steady_clock::now() + std::chrono::seconds(unDurationSeconds)) : std::chrono::steady_clock::time_point {};
			m_bPauseDeadlineActive = unDurationSeconds > 0;
			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "engine.server.unpause") {
			if (!SetMCPServerPaused(m_pEngineInterfaces, false)) {
				AddErrorResponse(Response, -32004, "The Source Engine pause API is unavailable or failed.");
				return SerializeJSON(Response);
			}

			m_bPauseDeadlineActive = false;
			m_PauseDeadline = std::chrono::steady_clock::time_point {};
			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "engine.cvars.list") {
			std::size_t unLimit = 0;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			std::string const strFilter(ReadNamedArgument("filter"));
			AddTextResult(Response, BuildCVarListText(strFilter, unLimit, unCursor).c_str());

			return SerializeJSON(Response);
		}

		if ((strName == "engine.cvars.get") || (strName == "engine.cvars.describe")) {
			std::string const strCVarName(ReadNamedArgument("name"));
			if (strCVarName.empty() || (strCVarName.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.name.");
				return SerializeJSON(Response);
			}

			AddTextResult(Response, BuildCVarGetText(strCVarName).c_str());

			return SerializeJSON(Response);
		}

		const bool bSetCVar = strName == "engine.cvars.set";
		if (bSetCVar || (strName == "engine.cvars.reset")) {
			std::string const strCVarName(ReadNamedArgument("name"));
			ICvar* const pCVar = m_pEngineInterfaces ? m_pEngineInterfaces->GetCVar() : nullptr;
			const bool bNameValid = !strCVarName.empty() && (strCVarName.find('\0') == std::string::npos);
			ConVar* const pVariable = (pCVar && bNameValid) ? pCVar->FindVar(strCVarName.c_str()) : nullptr;
			if (!pVariable) {
				AddErrorResponse(Response, -32602, bSetCVar
					? "The tool requires an existing ConVar name and a non-empty value."
					: "The tool requires an existing ConVar name.");
				return SerializeJSON(Response);
			}

			if (bSetCVar) {
				std::string const strValue(ReadNamedArgument("value"));
				if (strValue.empty() || (strValue.find('\0') != std::string::npos)) {
					AddErrorResponse(Response, -32602, "The tool requires an existing ConVar name and a non-empty value.");
					return SerializeJSON(Response);
				}

				std::string const strResult = SetCVarValueAndBuildResultText(*pVariable, strCVarName, strValue);
				AddTextResult(Response, strResult.c_str());

			} else {
				pVariable->Revert();
				AddTextResult(Response, "{\"ok\":true}");
			}

			return SerializeJSON(Response);
		}

		if (strName == "engine.stringtables.list") {
			std::size_t unLimit = 0;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			std::string const strFilter(ReadNamedArgument("filter"));
			AddTextResult(Response, BuildStringTableListText(strFilter, unLimit, unCursor).c_str());

			return SerializeJSON(Response);
		}

		if (strName == "engine.stringtables.get") {
			std::string const strTableName(ReadNamedArgument("table"));
			std::string const strKey(ReadNamedArgument("key"));
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itIndex = Arguments.FindMember("index");
			const int nIndex = ((itIndex != Arguments.MemberEnd()) && itIndex->value.IsInt()) ? itIndex->value.GetInt() : -1;
			if (strTableName.empty() || ((nIndex < 0) && strKey.empty())
				|| (strTableName.find('\0') != std::string::npos) || (strKey.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.table and either index or key.");
				return SerializeJSON(Response);
			}

			AddTextResult(Response, BuildStringTableGetText(strTableName, nIndex, strKey).c_str());

			return SerializeJSON(Response);
		}

		if (strName == "engine.stringtables.add") {
			std::string const strTableName(ReadNamedArgument("table"));
			std::string const strValue(ReadNamedArgument("value"));
			std::string const strUserData(ReadNamedArgument("userdata"));
			const bool bTableNameValid = !strTableName.empty() && (strTableName.find('\0') == std::string::npos);
			INetworkStringTableContainer* const pContainer = m_pEngineInterfaces ? m_pEngineInterfaces->GetNetworkStringTableContainer() : nullptr;
			INetworkStringTable* const pTable = (pContainer && bTableNameValid) ? pContainer->FindTable(strTableName.c_str()) : nullptr;
			if (!pTable || strValue.empty() || (strValue.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires an existing table and non-empty value.");
				return SerializeJSON(Response);
			}

			if ((strUserData.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) || (strUserData.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "arguments.userdata must fit the engine length and contain no null bytes.");
				return SerializeJSON(Response);
			}

			const bool bHasUserData = !strUserData.empty();
			const int nExistingIndex = bHasUserData ? pTable->FindStringIndex(strValue.c_str()) : -1;
			const bool bAddUserData = bHasUserData && ((nExistingIndex < 0) || (nExistingIndex >= pTable->GetNumStrings()));
			const int nUserDataLength = bAddUserData ? static_cast<int>(strUserData.size()) : -1;
			void const* const pUserData = bAddUserData ? strUserData.data() : nullptr;
#if defined(SOURCEJS_OLD_CONSOLE_API)
			const int nIndex = pTable->AddString(strValue.c_str(), nUserDataLength, pUserData);
#else
			const int nIndex = pTable->AddString(true, strValue.c_str(), nUserDataLength, pUserData);
#endif

			if (nIndex < 0) {
				AddErrorResponse(Response, -32004, "The string table rejected the new entry.");
				return SerializeJSON(Response);
			}

			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("ok", true, Allocator);
			Result.AddMember("table", rapidjson::Value(strTableName.c_str(), Allocator), Allocator);
			Result.AddMember("index", nIndex, Allocator);
			Result.AddMember("value", rapidjson::Value(strValue.c_str(), Allocator), Allocator);

			std::string const strResult = SerializeJSON(Result);
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		if (strName == "engine.downloads.list") {
			std::size_t unLimit = 0;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			std::string const strFilter(ReadNamedArgument("filter"));
			AddTextResult(Response, BuildDownloadListText(strFilter, unLimit, unCursor).c_str());

			return SerializeJSON(Response);
		}

		if ((strName == "engine.server.status") || (strName == "engine.server.info")) {
			AddTextResult(Response, BuildServerStatusText().c_str());

			return SerializeJSON(Response);
		}

		if (strName == "engine.players.list") {
			std::size_t unLimit = 0;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			AddTextResult(Response, BuildPlayerListText(unLimit, unCursor).c_str());

			return SerializeJSON(Response);
		}

		if (strName == "engine.players.get") {
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itEntityIndex = Arguments.FindMember("entity_index");
			if ((itEntityIndex == Arguments.MemberEnd()) || !itEntityIndex->value.IsInt() || (itEntityIndex->value.GetInt() < 1)) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.entity_index.");
				return SerializeJSON(Response);
			}

			auto const itSerial = Arguments.FindMember("serial");
			if ((itSerial != Arguments.MemberEnd()) && !itSerial->value.IsUint()) {
				AddErrorResponse(Response, -32602, "arguments.serial must be an unsigned integer.");
				return SerializeJSON(Response);
			}

			const int nEntityIndex = itEntityIndex->value.GetInt();
			const unsigned int unSerial = (itSerial != Arguments.MemberEnd()) ? itSerial->value.GetUint() : 0;
			AddTextResult(Response, BuildPlayerText(nEntityIndex, unSerial).c_str());

			return SerializeJSON(Response);
		}

		if (strName == "engine.players.find") {
			std::string const strQuery(ReadNamedArgument("query"));
			if (strQuery.empty() || (strQuery.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.query.");
				return SerializeJSON(Response);
			}

			AddTextResult(Response, BuildPlayerFindText(strQuery).c_str());

			return SerializeJSON(Response);
		}

		const bool bMessagePlayer = strName == "engine.players.message";
		if (bMessagePlayer || (strName == "engine.players.message_many")) {
			constexpr rapidjson::SizeType kMaximumRecipients = 64;

			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			std::string const strMessage(ReadNamedArgument("message"));
			const bool bMessageValid = !strMessage.empty() && (strMessage.find('\0') == std::string::npos);

			EngineInterfaces const* const pEngineInterfaces = m_pEngineInterfaces;
			IVEngineServer* const pEngine = pEngineInterfaces ? pEngineInterfaces->GetEngine() : nullptr;
			IPlayerInfoManager* const pPlayerManager = pEngineInterfaces ? pEngineInterfaces->GetPlayerInformationManager() : nullptr;
			auto TrySendPlayerMessage = [pEngineInterfaces, pEngine, pPlayerManager, &strMessage](const int nEntityIndex) -> bool {
				if (!pEngine || !pPlayerManager) {
					return false;
				}

				edict_t* const pEdict = pEngineInterfaces->GetEdict(nEntityIndex);
				IPlayerInfo* const pPlayer = (pEdict && !pEdict->IsFree()) ? pPlayerManager->GetPlayerInfo(pEdict) : nullptr;
				if (!pPlayer || !pPlayer->IsConnected()) {
					return false;
				}

				pEngine->ClientPrintf(pEdict, strMessage.c_str());

				return true;
			};

			if (bMessagePlayer) {
				auto const itEntityIndex = Arguments.FindMember("entity_index");
				const int nEntityIndex = ((itEntityIndex != Arguments.MemberEnd()) && itEntityIndex->value.IsInt()) ? itEntityIndex->value.GetInt() : 0;
				if ((nEntityIndex < 1) || !bMessageValid || !TrySendPlayerMessage(nEntityIndex)) {
					AddErrorResponse(Response, -32602, "The tool requires a connected player and non-empty arguments.message.");
					return SerializeJSON(Response);
				}

				AddTextResult(Response, "{\"ok\":true}");

				return SerializeJSON(Response);
			}

			auto const itEntityIndices = Arguments.FindMember("entity_indices");
			if ((itEntityIndices == Arguments.MemberEnd()) || !itEntityIndices->value.IsArray() || itEntityIndices->value.Empty()
				|| (itEntityIndices->value.Size() > kMaximumRecipients) || !bMessageValid) {
				AddErrorResponse(Response, -32602, "The tool requires 1 to 64 targets and a non-empty message.");
				return SerializeJSON(Response);
			}

			for (auto const& EntityIndex : itEntityIndices->value.GetArray()) {
				if (!EntityIndex.IsInt() || (EntityIndex.GetInt() < 1)) {
					AddErrorResponse(Response, -32602, "arguments.entity_indices must contain positive integers.");
					return SerializeJSON(Response);
				}
			}

			rapidjson::SizeType unApplied = 0;
			for (auto const& EntityIndex : itEntityIndices->value.GetArray()) {
				if (TrySendPlayerMessage(EntityIndex.GetInt())) {
					++unApplied;
				}
			}

			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("ok", unApplied > 0, Allocator);
			Result.AddMember("applied_count", unApplied, Allocator);
			Result.AddMember("failed_count", itEntityIndices->value.Size() - unApplied, Allocator);

			std::string const strResult = SerializeJSON(Result);
			AddTextResult(Response, strResult.c_str(), unApplied == 0);

			return SerializeJSON(Response);
		}

		const bool bSlapPlayer = strName == "engine.players.slap";
		const bool bSetVoiceBatch = strName == "engine.players.voice";
		const bool bSetVoiceListening = strName == "engine.players.voice_set";
		if (bSlapPlayer || bSetVoiceBatch || bSetVoiceListening || (strName == "engine.players.voice_proximity")) {
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto ReadPositiveIndex = [](rapidjson::Value const& Object, char const* const pszName) -> int {
				auto const itIndex = Object.FindMember(pszName);

				return ((itIndex != Object.MemberEnd()) && itIndex->value.IsInt() && (itIndex->value.GetInt() > 0)) ? itIndex->value.GetInt() : 0;
			};

			if (bSlapPlayer) {
				constexpr unsigned int kMaximumDamage = 1000;

				const int nEntityIndex = ReadPositiveIndex(Arguments, "entity_index");
				auto const itDamage = Arguments.FindMember("damage");
				const bool bDamageValid = (itDamage == Arguments.MemberEnd()) || (itDamage->value.IsUint() && (itDamage->value.GetUint() <= kMaximumDamage));
				IVEngineServer* const pEngine = m_pEngineInterfaces ? m_pEngineInterfaces->GetEngine() : nullptr;
				IPlayerInfoManager* const pPlayerManager = m_pEngineInterfaces ? m_pEngineInterfaces->GetPlayerInformationManager() : nullptr;
				edict_t* const pEdict = (m_pEngineInterfaces && (nEntityIndex > 0)) ? m_pEngineInterfaces->GetEdict(nEntityIndex) : nullptr;
				IPlayerInfo* const pPlayer = (pEdict && !pEdict->IsFree() && pPlayerManager) ? pPlayerManager->GetPlayerInfo(pEdict) : nullptr;
				if (!pEngine || !pPlayer || !pPlayer->IsConnected() || !bDamageValid || !m_pEngineInterfaces->FindCommandBase("slap")) {
					AddErrorResponse(Response, -32602, "The tool requires a connected player, slap command and damage between 0 and 1000.");
					return SerializeJSON(Response);
				}

				const unsigned int unDamage = (itDamage != Arguments.MemberEnd()) ? itDamage->value.GetUint() : 0;
				std::string const strCommand = "slap " + std::to_string(pPlayer->GetUserID()) + " " + std::to_string(unDamage) + "\n";
				pEngine->ServerCommand(strCommand.c_str());
				pEngine->ServerExecute();
				AddTextResult(Response, "{\"ok\":true}");

				return SerializeJSON(Response);
			}

			auto TrySetPlayerVoice = [](const int nReceiverIndex, const int nSenderIndex, const bool bProximity, const bool bEnabled) -> bool {
				char const* const pszExport = bProximity ? "SetClientProximity" : "SetClientListening";
				std::vector<std::string> const vecArguments { std::to_string(nReceiverIndex), std::to_string(nSenderIndex), bEnabled ? "true" : "false" };
				std::string strResultJSON {};

				return CallRuntimeModuleFunctionJSON(g_Application.GetRuntime(), "players/voice", pszExport, vecArguments, strResultJSON) && (strResultJSON == "true");
			};

			if (bSetVoiceBatch) {
				constexpr rapidjson::SizeType kMaximumTargets = 64;

				std::string_view const strvAction = ReadNamedArgument("action");
				const bool bProximity = (strvAction == "proximity_on") || (strvAction == "proximity_off");
				const bool bListeningAction = (strvAction == "listen") || (strvAction == "mute");
				auto const itTargets = Arguments.FindMember("targets");
				if ((itTargets == Arguments.MemberEnd()) || !itTargets->value.IsArray() || itTargets->value.Empty()
					|| (itTargets->value.Size() > kMaximumTargets) || !(bProximity || bListeningAction)) {
					AddErrorResponse(Response, -32602, "arguments.targets and arguments.action are invalid.");
					return SerializeJSON(Response);
				}

				for (auto const& Target : itTargets->value.GetArray()) {
					if (!Target.IsObject() || !ReadPositiveIndex(Target, "receiver_index") || !ReadPositiveIndex(Target, "sender_index")) {
						AddErrorResponse(Response, -32602, "Each voice target requires positive receiver_index and sender_index values.");
						return SerializeJSON(Response);
					}
				}

				const bool bEnabled = (strvAction == "listen") || (strvAction == "proximity_on");
				rapidjson::SizeType unApplied = 0;
				for (auto const& Target : itTargets->value.GetArray()) {
					if (!TrySetPlayerVoice(Target["receiver_index"].GetInt(), Target["sender_index"].GetInt(), bProximity, bEnabled)) {
						break;
					}

					++unApplied;
				}

				const bool bChanged = unApplied == itTargets->value.Size();
				std::string const strResult = "{\"ok\":" + std::string(bChanged ? "true" : "false") + ",\"applied_count\":" + std::to_string(unApplied) + "}";
				AddTextResult(Response, strResult.c_str(), !bChanged);

				return SerializeJSON(Response);
			}

			const int nReceiverIndex = ReadPositiveIndex(Arguments, "receiver_index");
			const int nSenderIndex = ReadPositiveIndex(Arguments, "sender_index");
			IPlayerInfoManager* const pPlayerManager = m_pEngineInterfaces ? m_pEngineInterfaces->GetPlayerInformationManager() : nullptr;
			edict_t* const pReceiverEdict = (m_pEngineInterfaces && (nReceiverIndex > 0)) ? m_pEngineInterfaces->GetEdict(nReceiverIndex) : nullptr;
			edict_t* const pSenderEdict = (m_pEngineInterfaces && (nSenderIndex > 0)) ? m_pEngineInterfaces->GetEdict(nSenderIndex) : nullptr;
			IPlayerInfo* const pReceiver = (pReceiverEdict && !pReceiverEdict->IsFree() && pPlayerManager) ? pPlayerManager->GetPlayerInfo(pReceiverEdict) : nullptr;
			IPlayerInfo* const pSender = (pSenderEdict && !pSenderEdict->IsFree() && pPlayerManager) ? pPlayerManager->GetPlayerInfo(pSenderEdict) : nullptr;
			if (!pReceiver || !pSender || !pReceiver->IsConnected() || !pSender->IsConnected()) {
				AddErrorResponse(Response, -32602, "The tool requires two connected players.");
				return SerializeJSON(Response);
			}

			char const* const pszFlagName = bSetVoiceListening ? "listen" : "proximity";
			auto const itEnabled = Arguments.FindMember(pszFlagName);
			if ((itEnabled != Arguments.MemberEnd()) && !itEnabled->value.IsBool()) {
				AddErrorResponse(Response, -32602, "The selected voice flag must be a boolean.");
				return SerializeJSON(Response);
			}

			const bool bEnabled = (itEnabled == Arguments.MemberEnd()) || itEnabled->value.GetBool();
			const bool bChanged = TrySetPlayerVoice(nReceiverIndex, nSenderIndex, !bSetVoiceListening, bEnabled);
			AddTextResult(Response, bChanged ? "{\"ok\":true}" : "{\"ok\":false}", !bChanged);

			return SerializeJSON(Response);
		}

		if (strName == "engine.sound.play") {
			constexpr int kMaximumPitch = 255;
			constexpr rapidjson::SizeType kMaximumRecipients = 64;

			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			rapidjson::Document Options(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Options.GetAllocator();

			auto const itVolume = Arguments.FindMember("volume");
			if (itVolume != Arguments.MemberEnd()) {
				const double dblVolume = itVolume->value.IsNumber() ? itVolume->value.GetDouble() : std::numeric_limits<double>::quiet_NaN();
				if (!std::isfinite(dblVolume) || (dblVolume < 0.0) || (dblVolume > 1.0)) {
					AddErrorResponse(Response, -32602, "arguments.volume must be a finite number between 0 and 1.");
					return SerializeJSON(Response);
				}

				Options.AddMember("Volume", dblVolume, Allocator);
			}

			auto const itPitch = Arguments.FindMember("pitch");
			if (itPitch != Arguments.MemberEnd()) {
				if (!itPitch->value.IsInt() || (itPitch->value.GetInt() < 0) || (itPitch->value.GetInt() > kMaximumPitch)) {
					AddErrorResponse(Response, -32602, "arguments.pitch must be an integer between 0 and 255.");
					return SerializeJSON(Response);
				}

				Options.AddMember("Pitch", itPitch->value.GetInt(), Allocator);
			}

			auto const itEntityIndex = Arguments.FindMember("entity_index");
			if (itEntityIndex != Arguments.MemberEnd()) {
				if (!itEntityIndex->value.IsInt() || (itEntityIndex->value.GetInt() < -1)) {
					AddErrorResponse(Response, -32602, "arguments.entity_index must be at least -1.");
					return SerializeJSON(Response);
				}

				Options.AddMember("Entity", itEntityIndex->value.GetInt(), Allocator);
			}

			auto const itRecipients = Arguments.FindMember("recipients");
			if (itRecipients != Arguments.MemberEnd()) {
				if (!itRecipients->value.IsArray() || (itRecipients->value.Size() > kMaximumRecipients)) {
					AddErrorResponse(Response, -32602, "arguments.recipients must contain at most 64 player indexes.");
					return SerializeJSON(Response);
				}

				for (auto const& Recipient : itRecipients->value.GetArray()) {
					if (!Recipient.IsInt() || (Recipient.GetInt() < 1)) {
						AddErrorResponse(Response, -32602, "arguments.recipients must contain positive integers.");
						return SerializeJSON(Response);
					}
				}

				rapidjson::Value Recipients {};
				Recipients.CopyFrom(itRecipients->value, Allocator);
				Options.AddMember("Recipients", Recipients, Allocator);
			}

			std::string const strSample(ReadNamedArgument("sample"));
			if (strSample.empty() || (strSample.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires a non-empty arguments.sample.");
				return SerializeJSON(Response);
			}

			Options.AddMember("Sample", rapidjson::Value(strSample.c_str(), Allocator), Allocator);

			std::vector<std::string> const vecArguments { SerializeJSON(Options) };
			std::string strResultJSON {};
			const bool bPlayed = CallRuntimeModuleFunctionJSON(g_Application.GetRuntime(), "engines/sound", "EmitSound", vecArguments, strResultJSON)
				&& (strResultJSON == "true");
			AddTextResult(Response, bPlayed ? "{\"ok\":true}" : "{\"ok\":false}", !bPlayed);

			return SerializeJSON(Response);
		}

		if (strName == "engine.effects.particle") {
			struct VectorMapping {
				char const* m_pszArgument;
				char const* m_pszField;
			};

			constexpr VectorMapping kVectorMappings[] { { "origin", "Origin" }, { "angles", "Angles" } };
			constexpr rapidjson::SizeType kMaximumTargets = 64;
			constexpr double kMaximumDelaySeconds = 3600.0;

			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;

			rapidjson::Document Fields(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Fields.GetAllocator();
			auto const itFields = Arguments.FindMember("fields");
			if (itFields != Arguments.MemberEnd()) {
				if (!itFields->value.IsObject()) {
					AddErrorResponse(Response, -32602, "arguments.fields must be an object.");
					return SerializeJSON(Response);
				}

				if (itFields->value.HasMember("__proto__")) {
					AddErrorResponse(Response, -32602, "arguments.fields contains a reserved field.");
					return SerializeJSON(Response);
				}

				Fields.CopyFrom(itFields->value, Allocator);
			}

			rapidjson::Value const* pTargets = nullptr;
			auto const itTargets = Arguments.FindMember("targets");
			if (itTargets != Arguments.MemberEnd()) {
				if (!itTargets->value.IsArray() || (itTargets->value.Size() > kMaximumTargets)) {
					AddErrorResponse(Response, -32602, "arguments.targets must contain at most 64 player indexes.");
					return SerializeJSON(Response);
				}

				for (auto const& Target : itTargets->value.GetArray()) {
					if (!Target.IsInt() || (Target.GetInt() < 1)) {
						AddErrorResponse(Response, -32602, "arguments.targets must contain positive player indexes.");
						return SerializeJSON(Response);
					}
				}

				pTargets = &itTargets->value;
			}

			auto HasFiniteComponents = [](rapidjson::Value const& Vector) -> bool {
				if (!Vector.IsObject()) {
					return false;
				}

				for (char const* const pszComponent : { "X", "Y", "Z" }) {
					auto const itComponent = Vector.FindMember(pszComponent);
					if ((itComponent == Vector.MemberEnd()) || !itComponent->value.IsNumber() || !std::isfinite(itComponent->value.GetDouble())) {
						return false;
					}
				}

				return true;
			};
			for (auto const& Mapping : kVectorMappings) {
				auto const itVector = Arguments.FindMember(Mapping.m_pszArgument);
				if (itVector == Arguments.MemberEnd()) {
					continue;
				}

				if (!HasFiniteComponents(itVector->value)) {
					AddErrorResponse(Response, -32602, "arguments.origin and arguments.angles must contain finite X, Y and Z values.");
					return SerializeJSON(Response);
				}

				bool bFieldReplaced = false;
				for (auto itField = Fields.MemberBegin(); itField != Fields.MemberEnd(); ++itField) {
					if (itField->name == Mapping.m_pszField) {
						itField->value.CopyFrom(itVector->value, Allocator);
						bFieldReplaced = true;
					}
				}

				if (!bFieldReplaced) {
					rapidjson::Value Vector {};
					Vector.CopyFrom(itVector->value, Allocator);
					Fields.AddMember(rapidjson::StringRef(Mapping.m_pszField), Vector, Allocator);
				}
			}

			double dblDelaySeconds = 0.0;
			auto const itDelay = Arguments.FindMember("delay_seconds");
			if (itDelay != Arguments.MemberEnd()) {
				dblDelaySeconds = itDelay->value.IsNumber() ? itDelay->value.GetDouble() : std::numeric_limits<double>::quiet_NaN();
				if (!std::isfinite(dblDelaySeconds) || (dblDelaySeconds < 0.0) || (dblDelaySeconds > kMaximumDelaySeconds)) {
					AddErrorResponse(Response, -32602, "arguments.delay_seconds must be a finite number between 0 and 3600.");
					return SerializeJSON(Response);
				}
			}

			auto const itReliable = Arguments.FindMember("reliable");
			if ((itReliable != Arguments.MemberEnd()) && !itReliable->value.IsBool()) {
				AddErrorResponse(Response, -32602, "arguments.reliable must be a boolean.");
				return SerializeJSON(Response);
			}

			std::string const strEffect(ReadNamedArgument("effect"));
			if (strEffect.empty() || (strEffect.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires a non-empty arguments.effect.");
				return SerializeJSON(Response);
			}

			const bool bReliable = (itReliable != Arguments.MemberEnd()) && itReliable->value.GetBool();
			const bool bCreated = CreateMCPTemporaryEntity(g_Application.GetRuntime(), strEffect, Fields, pTargets, dblDelaySeconds, bReliable);
			AddTextResult(Response, bCreated ? "{\"ok\":true}" : "{\"ok\":false}", !bCreated);

			return SerializeJSON(Response);
		}

		if (strName == "engine.effects.temp_entity") {
			constexpr rapidjson::SizeType kMaximumRecipients = 64;
			constexpr double kMaximumDelaySeconds = 3600.0;

			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;

			rapidjson::Value const* pRecipients = nullptr;
			auto const itRecipients = Arguments.FindMember("recipients");
			if (itRecipients != Arguments.MemberEnd()) {
				if (!itRecipients->value.IsArray() || (itRecipients->value.Size() > kMaximumRecipients)) {
					AddErrorResponse(Response, -32602, "arguments.recipients must contain at most 64 player indexes.");
					return SerializeJSON(Response);
				}

				for (auto const& Recipient : itRecipients->value.GetArray()) {
					if (!Recipient.IsInt() || (Recipient.GetInt() < 1)) {
						AddErrorResponse(Response, -32602, "arguments.recipients must contain positive integers.");
						return SerializeJSON(Response);
					}
				}

				pRecipients = &itRecipients->value;
			}

			double dblDelaySeconds = 0.0;
			auto const itDelay = Arguments.FindMember("delay_seconds");
			if (itDelay != Arguments.MemberEnd()) {
				dblDelaySeconds = itDelay->value.IsNumber() ? itDelay->value.GetDouble() : std::numeric_limits<double>::quiet_NaN();
				if (!std::isfinite(dblDelaySeconds) || (dblDelaySeconds < 0.0) || (dblDelaySeconds > kMaximumDelaySeconds)) {
					AddErrorResponse(Response, -32602, "arguments.delay_seconds must be a finite number between 0 and 3600.");
					return SerializeJSON(Response);
				}
			}

			auto const itReliable = Arguments.FindMember("reliable");
			if ((itReliable != Arguments.MemberEnd()) && !itReliable->value.IsBool()) {
				AddErrorResponse(Response, -32602, "arguments.reliable must be a boolean.");
				return SerializeJSON(Response);
			}

			auto const itFields = Arguments.FindMember("fields");
			rapidjson::Value const EmptyFields(rapidjson::kObjectType);
			rapidjson::Value const& Fields = (itFields != Arguments.MemberEnd()) ? itFields->value : EmptyFields;
			if (!Fields.IsObject()) {
				AddErrorResponse(Response, -32602, "arguments.fields must be an object.");
				return SerializeJSON(Response);
			}

			if (Fields.HasMember("__proto__")) {
				AddErrorResponse(Response, -32602, "arguments.fields contains a reserved field.");
				return SerializeJSON(Response);
			}

			std::string const strType(ReadNamedArgument("type"));
			if (strType.empty() || (strType.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires a non-empty arguments.type.");
				return SerializeJSON(Response);
			}

			const bool bReliable = (itReliable != Arguments.MemberEnd()) && itReliable->value.GetBool();
			const bool bCreated = CreateMCPTemporaryEntity(g_Application.GetRuntime(), strType, Fields, pRecipients, dblDelaySeconds, bReliable);
			AddTextResult(Response, bCreated ? "{\"ok\":true}" : "{\"ok\":false}", !bCreated);

			return SerializeJSON(Response);
		}

		if (strName == "engine.precache.add") {
			struct PrecacheOperation {
				std::string_view m_strvResourceType;
				char const* m_pszExport;
			};

			constexpr PrecacheOperation kOperations[] {
				{ "model", "PrecacheModel" },
				{ "generic", "PrecacheGeneric" },
				{ "decal", "PrecacheDecal" },
				{ "sound", "PrecacheSound" },
			};

			std::string_view const strvResourceType = ReadNamedArgument("resource_type");
			char const* pszExport = nullptr;
			for (auto const& Operation : kOperations) {
				if (Operation.m_strvResourceType == strvResourceType) {
					pszExport = Operation.m_pszExport;
					break;
				}
			}

			if (!pszExport) {
				AddErrorResponse(Response, -32602, "arguments.resource_type must be model, generic, decal or sound.");
				return SerializeJSON(Response);
			}

			std::string const strPath(ReadNamedArgument("path"));
			if (strPath.empty() || (strPath.find("..") != std::string::npos) || (strPath.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires a safe non-empty arguments.path.");
				return SerializeJSON(Response);
			}

			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itPreload = Arguments.FindMember("preload");
			auto const itUISound = Arguments.FindMember("ui_sound");
			if (((itPreload != Arguments.MemberEnd()) && !itPreload->value.IsBool()) || ((itUISound != Arguments.MemberEnd()) && !itUISound->value.IsBool())) {
				AddErrorResponse(Response, -32602, "arguments.preload and arguments.ui_sound must be booleans.");
				return SerializeJSON(Response);
			}

			const bool bPreload = (itPreload != Arguments.MemberEnd()) && itPreload->value.GetBool();
			const bool bSound = strvResourceType == "sound";
			std::vector<std::string> vecArguments { SerializeJSONString(strPath), bPreload ? "true" : "false" };
			if (bSound) {
				const bool bUISound = (itUISound != Arguments.MemberEnd()) && itUISound->value.GetBool();
				vecArguments.emplace_back(bUISound ? "true" : "false");
			}

			bool bAdded = false;
			std::string strResultJSON {};
			if (CallRuntimeModuleFunctionJSON(g_Application.GetRuntime(), "engines/precache", pszExport, vecArguments, strResultJSON)) {
				int nResourceIndex = -1;
				bAdded = bSound ? (strResultJSON == "true") : (ParseMCPDecimal(strResultJSON, nResourceIndex) && (nResourceIndex >= 0));
			}

			AddTextResult(Response, bAdded ? "{\"ok\":true}" : "{\"ok\":false}", !bAdded);

			return SerializeJSON(Response);
		}

		const bool bKickPlayer = strName == "engine.players.kick";
		if (bKickPlayer || (strName == "engine.players.kick_many")) {
			constexpr rapidjson::SizeType kMaximumTargets = 64;

			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itReason = Arguments.FindMember("reason");
			std::string_view const strvReason = (itReason != Arguments.MemberEnd()) ? GetJSONStringView(itReason->value) : std::string_view {};
			if (((itReason != Arguments.MemberEnd()) && !itReason->value.IsString()) || (strvReason.find('\0') != std::string_view::npos)) {
				AddErrorResponse(Response, -32602, "arguments.reason must be a string without null bytes.");
				return SerializeJSON(Response);
			}

			std::string const strEscapedReason = EscapeConsoleArgument(strvReason.empty() ? std::string_view("Kicked by MCP") : strvReason);
			EngineInterfaces const* const pEngineInterfaces = m_pEngineInterfaces;
			IVEngineServer* const pEngine = pEngineInterfaces ? pEngineInterfaces->GetEngine() : nullptr;
			IPlayerInfoManager* const pPlayerManager = pEngineInterfaces ? pEngineInterfaces->GetPlayerInformationManager() : nullptr;
			auto TryQueuePlayerKick = [pEngineInterfaces, pEngine, pPlayerManager, &strEscapedReason](const int nEntityIndex) -> bool {
				if (!pEngine || !pPlayerManager || (nEntityIndex < 1)) {
					return false;
				}

				edict_t* const pEdict = pEngineInterfaces->GetEdict(nEntityIndex);
				IPlayerInfo* const pPlayer = (pEdict && !pEdict->IsFree()) ? pPlayerManager->GetPlayerInfo(pEdict) : nullptr;
				if (!pPlayer || !pPlayer->IsConnected()) {
					return false;
				}

				std::string const strCommand = "kickid " + std::to_string(pPlayer->GetUserID()) + " \"" + strEscapedReason + "\"\n";
				pEngine->ServerCommand(strCommand.c_str());

				return true;
			};

			if (bKickPlayer) {
				auto const itEntityIndex = Arguments.FindMember("entity_index");
				const int nEntityIndex = ((itEntityIndex != Arguments.MemberEnd()) && itEntityIndex->value.IsInt()) ? itEntityIndex->value.GetInt() : 0;
				if (!TryQueuePlayerKick(nEntityIndex)) {
					AddErrorResponse(Response, -32602, "The tool requires a connected player.");
					return SerializeJSON(Response);
				}

				pEngine->ServerExecute();
				AddTextResult(Response, "{\"ok\":true}");

				return SerializeJSON(Response);
			}

			auto const itEntityIndices = Arguments.FindMember("entity_indices");
			if ((itEntityIndices == Arguments.MemberEnd()) || !itEntityIndices->value.IsArray() || itEntityIndices->value.Empty()
				|| (itEntityIndices->value.Size() > kMaximumTargets) || !pEngine || !pPlayerManager) {
				AddErrorResponse(Response, -32602, "The tool requires 1 to 64 targets and a connected engine.");
				return SerializeJSON(Response);
			}

			for (auto const& EntityIndex : itEntityIndices->value.GetArray()) {
				if (!EntityIndex.IsInt() || (EntityIndex.GetInt() < 1)) {
					AddErrorResponse(Response, -32602, "arguments.entity_indices must contain positive integers.");
					return SerializeJSON(Response);
				}
			}

			rapidjson::SizeType unApplied = 0;
			for (auto const& EntityIndex : itEntityIndices->value.GetArray()) {
				if (TryQueuePlayerKick(EntityIndex.GetInt())) {
					++unApplied;
				}
			}

			if (unApplied > 0) {
				pEngine->ServerExecute();
			}

			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("ok", unApplied > 0, Allocator);
			Result.AddMember("applied_count", unApplied, Allocator);
			Result.AddMember("failed_count", itEntityIndices->value.Size() - unApplied, Allocator);

			std::string const strResult = SerializeJSON(Result);
			AddTextResult(Response, strResult.c_str(), unApplied == 0);

			return SerializeJSON(Response);
		}

		const bool bBanPlayer = strName == "engine.players.ban";
		if (bBanPlayer || (strName == "engine.players.ban_many")) {
			constexpr rapidjson::SizeType kMaximumTargets = 64;
			constexpr unsigned int kMaximumDurationSeconds = 31'536'000;
			constexpr unsigned int kSecondsPerMinute = 60;

			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;

			auto const itDuration = Arguments.FindMember("duration_seconds");
			if ((itDuration != Arguments.MemberEnd()) && (!itDuration->value.IsUint() || (itDuration->value.GetUint() > kMaximumDurationSeconds))) {
				AddErrorResponse(Response, -32602, "arguments.duration_seconds must be between 0 and 31536000.");
				return SerializeJSON(Response);
			}

			auto const itReason = Arguments.FindMember("reason");
			std::string_view const strvReason = (itReason != Arguments.MemberEnd()) ? GetJSONStringView(itReason->value) : std::string_view {};
			if (((itReason != Arguments.MemberEnd()) && !itReason->value.IsString()) || (strvReason.find('\0') != std::string_view::npos)) {
				AddErrorResponse(Response, -32602, "arguments.reason must be a string without null bytes.");
				return SerializeJSON(Response);
			}

			const unsigned int unDurationSeconds = (itDuration != Arguments.MemberEnd()) ? itDuration->value.GetUint() : 0;
			const unsigned int unDurationMinutes = (unDurationSeconds + kSecondsPerMinute - 1) / kSecondsPerMinute;
			std::string const strDurationMinutes = std::to_string(unDurationMinutes);
			std::string const strEscapedReason = EscapeConsoleArgument(strvReason.empty() ? std::string_view("Banned by MCP") : strvReason);

			EngineInterfaces const* const pEngineInterfaces = m_pEngineInterfaces;
			IVEngineServer* const pEngine = pEngineInterfaces ? pEngineInterfaces->GetEngine() : nullptr;
			IPlayerInfoManager* const pPlayerManager = pEngineInterfaces ? pEngineInterfaces->GetPlayerInformationManager() : nullptr;
			const bool bEngineReady = pEngine && pPlayerManager && pEngineInterfaces->FindCommandBase("banid");
			auto TryQueuePlayerBan = [pEngineInterfaces, pEngine, pPlayerManager, bEngineReady, &strDurationMinutes, &strEscapedReason](const int nEntityIndex) -> bool {
				if (!bEngineReady || (nEntityIndex < 1)) {
					return false;
				}

				edict_t* const pEdict = pEngineInterfaces->GetEdict(nEntityIndex);
				IPlayerInfo* const pPlayer = (pEdict && !pEdict->IsFree()) ? pPlayerManager->GetPlayerInfo(pEdict) : nullptr;
				if (!pPlayer || !pPlayer->IsConnected()) {
					return false;
				}

				const int nUserID = pPlayer->GetUserID();
				if (nUserID <= 0) {
					return false;
				}

				std::string const strUserID = std::to_string(nUserID);
				std::string const strBanCommand = "banid " + strDurationMinutes + " " + strUserID + "\n";
				std::string const strKickCommand = "kickid " + strUserID + " \"" + strEscapedReason + "\"\n";
				pEngine->ServerCommand(strBanCommand.c_str());
				pEngine->ServerCommand(strKickCommand.c_str());

				return true;
			};

			if (bBanPlayer) {
				auto const itEntityIndex = Arguments.FindMember("entity_index");
				const int nEntityIndex = ((itEntityIndex != Arguments.MemberEnd()) && itEntityIndex->value.IsInt()) ? itEntityIndex->value.GetInt() : 0;
				if (!TryQueuePlayerBan(nEntityIndex)) {
					AddErrorResponse(Response, -32602, "The tool requires a connected player and a banid command.");
					return SerializeJSON(Response);
				}

				pEngine->ServerExecute();
				AddTextResult(Response, "{\"ok\":true}");

				return SerializeJSON(Response);
			}

			auto const itEntityIndices = Arguments.FindMember("entity_indices");
			if ((itEntityIndices == Arguments.MemberEnd()) || !itEntityIndices->value.IsArray() || itEntityIndices->value.Empty()
				|| (itEntityIndices->value.Size() > kMaximumTargets)) {
				AddErrorResponse(Response, -32602, "The tool requires 1 to 64 targets and duration_seconds between 0 and 31536000.");
				return SerializeJSON(Response);
			}

			for (auto const& EntityIndex : itEntityIndices->value.GetArray()) {
				if (!EntityIndex.IsInt() || (EntityIndex.GetInt() < 1)) {
					AddErrorResponse(Response, -32602, "arguments.entity_indices must contain positive integers.");
					return SerializeJSON(Response);
				}
			}

			if (!bEngineReady) {
				AddErrorResponse(Response, -32602, "The tool requires a connected engine and banid command.");
				return SerializeJSON(Response);
			}

			rapidjson::SizeType unApplied = 0;
			for (auto const& EntityIndex : itEntityIndices->value.GetArray()) {
				if (TryQueuePlayerBan(EntityIndex.GetInt())) {
					++unApplied;
				}
			}

			if (unApplied > 0) {
				pEngine->ServerExecute();
			}

			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("ok", unApplied > 0, Allocator);
			Result.AddMember("applied_count", unApplied, Allocator);
			Result.AddMember("failed_count", itEntityIndices->value.Size() - unApplied, Allocator);

			std::string const strResult = SerializeJSON(Result);
			AddTextResult(Response, strResult.c_str(), unApplied == 0);

			return SerializeJSON(Response);
		}

		if (strName == "engine.players.unban") {
			std::string_view const strvNetworkID = ReadNamedArgument("network_id");
			IVEngineServer* const pEngine = m_pEngineInterfaces ? m_pEngineInterfaces->GetEngine() : nullptr;
			if (!pEngine || strvNetworkID.empty() || (strvNetworkID.find('\0') != std::string_view::npos)
				|| (strvNetworkID.find_first_of("\r\n") != std::string_view::npos) || !m_pEngineInterfaces->FindCommandBase("removeid")) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.network_id, a connected engine and a removeid command.");
				return SerializeJSON(Response);
			}

			std::string const strCommand = "removeid \"" + EscapeConsoleArgument(strvNetworkID) + "\"\n";
			pEngine->ServerCommand(strCommand.c_str());
			pEngine->ServerExecute();
			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		const bool bRenamePlayer = strName == "engine.players.rename";
		if (bRenamePlayer || (strName == "engine.players.slay")) {
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itEntityIndex = Arguments.FindMember("entity_index");
			const int nEntityIndex = ((itEntityIndex != Arguments.MemberEnd()) && itEntityIndex->value.IsInt()) ? itEntityIndex->value.GetInt() : 0;

			IVEngineServer* const pEngine = m_pEngineInterfaces ? m_pEngineInterfaces->GetEngine() : nullptr;
			IPlayerInfoManager* const pPlayerManager = m_pEngineInterfaces ? m_pEngineInterfaces->GetPlayerInformationManager() : nullptr;
			edict_t* const pEdict = (m_pEngineInterfaces && (nEntityIndex > 0)) ? m_pEngineInterfaces->GetEdict(nEntityIndex) : nullptr;
			IPlayerInfo* const pPlayer = (pEdict && !pEdict->IsFree() && pPlayerManager) ? pPlayerManager->GetPlayerInfo(pEdict) : nullptr;
			if (!pEngine || !pPlayer || !pPlayer->IsConnected()) {
				AddErrorResponse(Response, -32602, bRenamePlayer
					? "The tool requires a connected player and non-empty arguments.name."
					: "The tool requires a connected player.");
				return SerializeJSON(Response);
			}

			if (bRenamePlayer) {
				std::string_view const strvPlayerName = ReadNamedArgument("name");
				if (strvPlayerName.empty() || (strvPlayerName.find('\0') != std::string_view::npos)) {
					AddErrorResponse(Response, -32602, "The tool requires a connected player and non-empty arguments.name.");
					return SerializeJSON(Response);
				}

				std::string const strEscapedName = EscapeConsoleArgument(strvPlayerName);
				pEngine->ClientCommand(pEdict, "name \"%s\"", strEscapedName.c_str());

			} else {
				pEngine->ClientCommand(pEdict, "kill");
			}

			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "engine.players.chat") {
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itEntityIndex = Arguments.FindMember("entity_index");
			auto const itPublic = Arguments.FindMember("public");
			if ((itPublic != Arguments.MemberEnd()) && !itPublic->value.IsBool()) {
				AddErrorResponse(Response, -32602, "arguments.public must be a boolean.");
				return SerializeJSON(Response);
			}

			const int nEntityIndex = ((itEntityIndex != Arguments.MemberEnd()) && itEntityIndex->value.IsInt()) ? itEntityIndex->value.GetInt() : 0;
			std::string_view const strvMessage = ReadNamedArgument("message");
			IVEngineServer* const pEngine = m_pEngineInterfaces ? m_pEngineInterfaces->GetEngine() : nullptr;
			IPlayerInfoManager* const pPlayerManager = m_pEngineInterfaces ? m_pEngineInterfaces->GetPlayerInformationManager() : nullptr;
			edict_t* const pEdict = (m_pEngineInterfaces && (nEntityIndex > 0)) ? m_pEngineInterfaces->GetEdict(nEntityIndex) : nullptr;
			IPlayerInfo* const pPlayer = (pEdict && !pEdict->IsFree() && pPlayerManager) ? pPlayerManager->GetPlayerInfo(pEdict) : nullptr;
			if (!pEngine || !pPlayer || !pPlayer->IsConnected() || strvMessage.empty() || (strvMessage.find('\0') != std::string_view::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires a connected player and non-empty arguments.message.");
				return SerializeJSON(Response);
			}

			const bool bPublic = (itPublic == Arguments.MemberEnd()) || itPublic->value.GetBool();
			std::string const strEscapedMessage = EscapeConsoleArgument(strvMessage);
			pEngine->ClientCommand(pEdict, bPublic ? "say \"%s\"" : "say_team \"%s\"", strEscapedMessage.c_str());
			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "engine.messages.send") {
			struct MessageOperation {
				std::string_view m_strvType;
				char const* m_pszExport;
				bool m_bHasChatOptions;
			};

			constexpr MessageOperation kOperations[] {
				{ "say_text", "SendSayTextMessageToRecipients", true },
				{ "say_text2", "SendSayText2MessageToRecipients", true },
				{ "client_console", "SendClientConsoleMessageToRecipients", false },
			};
			constexpr rapidjson::SizeType kMaximumRecipients = 64;
			constexpr std::size_t kMaximumMessageLength = 1024;

			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			std::string_view const strvMessageType = ReadNamedArgument("message_type");
			MessageOperation const* pOperation = nullptr;
			for (auto const& Operation : kOperations) {
				if (Operation.m_strvType == strvMessageType) {
					pOperation = &Operation;
					break;
				}
			}

			auto const itRecipientIndices = Arguments.FindMember("recipient_indices");
			std::string const strMessage(ReadNamedArgument("message"));
			if (!pOperation || (itRecipientIndices == Arguments.MemberEnd()) || !itRecipientIndices->value.IsArray() || itRecipientIndices->value.Empty()
				|| (itRecipientIndices->value.Size() > kMaximumRecipients) || strMessage.empty()
				|| (strMessage.size() > kMaximumMessageLength) || (strMessage.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires a supported message_type, 1 to 64 recipients and a message up to 1024 bytes.");
				return SerializeJSON(Response);
			}

			for (auto const& RecipientIndex : itRecipientIndices->value.GetArray()) {
				if (!RecipientIndex.IsInt() || (RecipientIndex.GetInt() < 1)) {
					AddErrorResponse(Response, -32602, "arguments.recipient_indices must contain positive integers.");
					return SerializeJSON(Response);
				}
			}

			auto const itSenderIndex = Arguments.FindMember("sender_index");
			auto const itChat = Arguments.FindMember("chat");
			if (((itSenderIndex != Arguments.MemberEnd()) && (!itSenderIndex->value.IsInt() || (itSenderIndex->value.GetInt() < 0)))
				|| ((itChat != Arguments.MemberEnd()) && !itChat->value.IsBool())) {
				AddErrorResponse(Response, -32602, "arguments.sender_index must be a nonnegative integer and arguments.chat must be a boolean.");
				return SerializeJSON(Response);
			}

			std::vector<std::string> vecArguments { SerializeJSONValue(itRecipientIndices->value), SerializeJSONString(strMessage) };
			if (pOperation->m_bHasChatOptions) {
				const int nSenderIndex = (itSenderIndex != Arguments.MemberEnd()) ? itSenderIndex->value.GetInt() : 0;
				const bool bChat = (itChat == Arguments.MemberEnd()) || itChat->value.GetBool();
				vecArguments.push_back(std::to_string(nSenderIndex));
				vecArguments.emplace_back(bChat ? "true" : "false");
			}

			std::string strResultJSON {};
			const bool bDelivered = CallRuntimeModuleFunctionJSON(g_Application.GetRuntime(), "messages/implementation", pOperation->m_pszExport, vecArguments, strResultJSON)
				&& (strResultJSON == "true");
			AddTextResult(Response, bDelivered ? "{\"ok\":true}" : "{\"ok\":false}", !bDelivered);

			return SerializeJSON(Response);
		}

		if (strName == "engine.entities.list") {
			std::size_t unLimit = 0;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			AddTextResult(Response, BuildEntityListText(unLimit, unCursor).c_str());

			return SerializeJSON(Response);
		}

		if (strName == "engine.entities.find") {
			constexpr std::size_t kMaximumMatches = 256;

			std::string const strClassName(ReadNamedArgument("class_name"));
			std::string const strFilter(ReadNamedArgument("filter"));
			if ((strClassName.empty() && strFilter.empty()) || (strClassName.find('\0') != std::string::npos) || (strFilter.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.class_name or arguments.filter.");
				return SerializeJSON(Response);
			}

			std::size_t unLimit = kDefaultResultLimit;
			auto const itArguments = Parameters.FindMember("arguments");
			if ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) {
				rapidjson::Value const& Arguments = itArguments->value;
				auto const itLimit = Arguments.FindMember("limit");
				if ((itLimit != Arguments.MemberEnd()) && itLimit->value.IsUint()) {
					unLimit = std::min<std::size_t>(itLimit->value.GetUint(), kMaximumMatches);
				}
			}

			AddTextResult(Response, BuildEntityFindText(strClassName, strFilter, unLimit).c_str());

			return SerializeJSON(Response);
		}

		const bool bGetEntity = strName == "engine.entities.get";
		if (bGetEntity || (strName == "engine.entities.details")) {
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itEntityIndex = Arguments.FindMember("entity_index");
			if ((itEntityIndex == Arguments.MemberEnd()) || !itEntityIndex->value.IsInt() || (itEntityIndex->value.GetInt() < 0)) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.entity_index.");
				return SerializeJSON(Response);
			}

			auto const itSerial = Arguments.FindMember("serial");
			if ((itSerial != Arguments.MemberEnd()) && !itSerial->value.IsUint()) {
				AddErrorResponse(Response, -32602, "arguments.serial must be an unsigned integer.");
				return SerializeJSON(Response);
			}

			const int nEntityIndex = itEntityIndex->value.GetInt();
			const unsigned int unSerial = (itSerial != Arguments.MemberEnd()) ? itSerial->value.GetUint() : 0;
			std::string const strResult = bGetEntity ? BuildEntityText(nEntityIndex, unSerial) : BuildEntityDetailsText(nEntityIndex, unSerial);
			AddTextResult(Response, strResult.c_str());

			return SerializeJSON(Response);
		}

		if (strName == "engine.entities.remove") {
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itEntityIndex = Arguments.FindMember("entity_index");
			auto const itSerial = Arguments.FindMember("serial");
			if ((itEntityIndex == Arguments.MemberEnd()) || !itEntityIndex->value.IsInt() || (itEntityIndex->value.GetInt() < 0)
				|| ((itSerial != Arguments.MemberEnd()) && !itSerial->value.IsUint())) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity and matching serial.");
				return SerializeJSON(Response);
			}

			const int nEntityIndex = itEntityIndex->value.GetInt();
			const unsigned int unSerial = (itSerial != Arguments.MemberEnd()) ? itSerial->value.GetUint() : 0;
			edict_t* const pEdict = m_pEngineInterfaces ? m_pEngineInterfaces->GetEdict(nEntityIndex) : nullptr;
			IServerTools* const pTools = m_pEngineInterfaces ? m_pEngineInterfaces->GetServerTools() : nullptr;
			IVEngineServer* const pEngine = m_pEngineInterfaces ? m_pEngineInterfaces->GetEngine() : nullptr;
			if (!pTools || !pEngine || !pEdict || pEdict->IsFree() || !pEdict->GetIServerEntity()) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity and matching serial.");
				return SerializeJSON(Response);
			}

			const unsigned int unCurrentSerial = static_cast<unsigned int>(static_cast<unsigned short>(pEdict->m_NetworkSerialNumber));
			if ((unSerial != 0) && (unSerial != unCurrentSerial)) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity and matching serial.");
				return SerializeJSON(Response);
			}

			pEngine->RemoveEdict(pEdict);
			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

#if defined(SOURCEJS_OLD_CONSOLE_API)
		if ((strName == "engine.entities.spawn") || (strName == "engine.entities.read_prop") || (strName == "engine.entities.write_prop")) {
			AddErrorResponse(Response, -32004, "This SDK does not expose entity spawning and key-value operations through the server tools interface.");
			return SerializeJSON(Response);
		}
#else
		if (strName == "engine.entities.spawn") {
			std::string const strClassName(ReadNamedArgument("class_name"));
			IServerTools* const pServerTools = m_pEngineInterfaces ? m_pEngineInterfaces->GetServerTools() : nullptr;
			if (!pServerTools || strClassName.empty() || (strClassName.find('\0') != std::string::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires an available server tools interface and a valid class_name.");
				return SerializeJSON(Response);
			}

			auto* const pBaseEntity = static_cast<CBaseEntity*>(pServerTools->CreateEntityByName(strClassName.c_str()));
			if (!pBaseEntity) {
				AddErrorResponse(Response, -32602, "The tool requires an available server tools interface and a valid class_name.");
				return SerializeJSON(Response);
			}

			pServerTools->DispatchSpawn(pBaseEntity);

			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if ((strName == "engine.entities.read_prop") || (strName == "engine.entities.write_prop")) {
			constexpr std::size_t kPropertyValueCapacity = 4096;

			const bool bReadProperty = strName == "engine.entities.read_prop";
			auto itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto itEntityIndex = Arguments.FindMember("entity_index");
			auto itSerial = Arguments.FindMember("serial");
			auto itProperty = Arguments.FindMember("property");
			auto itValue = Arguments.FindMember("value");
			if ((itEntityIndex == Arguments.MemberEnd()) || !itEntityIndex->value.IsInt() || (itEntityIndex->value.GetInt() < 0)
				|| ((itSerial != Arguments.MemberEnd()) && !itSerial->value.IsUint())
				|| (itProperty == Arguments.MemberEnd()) || !itProperty->value.IsString()
				|| (!bReadProperty && ((itValue == Arguments.MemberEnd()) || !itValue->value.IsString()))) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity reference and a property name. Writing requires a string value.");
				return SerializeJSON(Response);
			}

			std::string_view const strvProperty = GetJSONStringView(itProperty->value);
			std::string_view const strvValue = bReadProperty ? std::string_view {} : GetJSONStringView(itValue->value);
			if (strvProperty.empty() || (strvProperty.find('\0') != std::string_view::npos) || (strvValue.find('\0') != std::string_view::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires a nonempty property name and strings without embedded null characters.");
				return SerializeJSON(Response);
			}

			const int nEntityIndex = itEntityIndex->value.GetInt();
			const unsigned int unSerial = (itSerial != Arguments.MemberEnd()) ? itSerial->value.GetUint() : 0;
			edict_t* const pEdict = m_pEngineInterfaces ? m_pEngineInterfaces->GetEdict(nEntityIndex) : nullptr;
			IServerTools* const pServerTools = m_pEngineInterfaces ? m_pEngineInterfaces->GetServerTools() : nullptr;
			const unsigned int unCurrentSerial = pEdict ? static_cast<unsigned int>(static_cast<unsigned short>(pEdict->m_NetworkSerialNumber)) : 0;
			const bool bCurrentEntity = pEdict && !pEdict->IsFree() && ((unSerial == 0) || (unSerial == unCurrentSerial));
			auto* const pServerUnknown = bCurrentEntity ? pEdict->GetUnknown() : nullptr;
			auto* const pBaseEntity = pServerUnknown ? pServerUnknown->GetBaseEntity() : nullptr;

			if (!bReadProperty) {
				const bool bChanged = pServerTools && pBaseEntity && pServerTools->SetKeyValue(pBaseEntity, strvProperty.data(), strvValue.data());
				AddTextResult(Response, bChanged ? "{\"ok\":true}" : "{\"ok\":false}", !bChanged);

				return SerializeJSON(Response);
			}

			char szValue[kPropertyValueCapacity] {};
			const bool bFound = pServerTools && pBaseEntity && pServerTools->GetKeyValue(pBaseEntity, strvProperty.data(), szValue, static_cast<int>(sizeof(szValue)));
			szValue[sizeof(szValue) - 1] = '\0';

			rapidjson::Document Result {};
			Result.SetObject();
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			Result.AddMember("found", bFound, Allocator);
			Result.AddMember("entity_index", nEntityIndex, Allocator);
			Result.AddMember("serial", unCurrentSerial, Allocator);
			Result.AddMember("property", rapidjson::Value(strvProperty.data(), itProperty->value.GetStringLength(), Allocator), Allocator);
			Result.AddMember("value", rapidjson::Value(szValue, Allocator), Allocator);
			AddTextResult(Response, SerializeJSON(Result).c_str(), !bFound);

			return SerializeJSON(Response);
		}
#endif

		if (strName == "engine.entities.input") {
			constexpr double kMaximumDelaySeconds = 3600.0;
			constexpr std::size_t kValueArgumentIndex = 2;

			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itEntityIndex = Arguments.FindMember("entity_index");
			auto const itSerial = Arguments.FindMember("serial");
			auto const itInput = Arguments.FindMember("input");
			auto const itValue = Arguments.FindMember("value");
			auto const itDelaySeconds = Arguments.FindMember("delay_seconds");
			if ((itEntityIndex == Arguments.MemberEnd()) || !itEntityIndex->value.IsInt() || (itEntityIndex->value.GetInt() < 0)
				|| ((itSerial != Arguments.MemberEnd()) && !itSerial->value.IsUint())
				|| (itInput == Arguments.MemberEnd()) || !itInput->value.IsString()
				|| ((itValue != Arguments.MemberEnd()) && !itValue->value.IsString())
				|| ((itDelaySeconds != Arguments.MemberEnd()) && !itDelaySeconds->value.IsNumber())) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity reference, an input name and correctly typed optional arguments.");
				return SerializeJSON(Response);
			}

			const bool bHasValue = itValue != Arguments.MemberEnd();
			std::string_view const strvInput = GetJSONStringView(itInput->value);
			std::string_view const strvValue = bHasValue ? GetJSONStringView(itValue->value) : std::string_view {};
			const double dblDelaySeconds = (itDelaySeconds != Arguments.MemberEnd()) ? itDelaySeconds->value.GetDouble() : 0.0;
			if (strvInput.empty() || (strvInput.find('\0') != std::string_view::npos) || (strvValue.find('\0') != std::string_view::npos)
				|| !std::isfinite(dblDelaySeconds) || (dblDelaySeconds < 0.0) || (dblDelaySeconds > kMaximumDelaySeconds)) {
				AddErrorResponse(Response, -32602, "The tool requires a nonempty input name, strings without embedded null characters and delay_seconds between 0 and 3600.");
				return SerializeJSON(Response);
			}

			const int nEntityIndex = itEntityIndex->value.GetInt();
			const unsigned int unSerial = (itSerial != Arguments.MemberEnd()) ? itSerial->value.GetUint() : 0;
			edict_t* const pEdict = m_pEngineInterfaces ? m_pEngineInterfaces->GetEdict(nEntityIndex) : nullptr;
			if (!pEdict || pEdict->IsFree()) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity and matching serial.");
				return SerializeJSON(Response);
			}

			const unsigned int unCurrentSerial = static_cast<unsigned int>(static_cast<unsigned short>(pEdict->m_NetworkSerialNumber));
			if ((unSerial != 0) && (unSerial != unCurrentSerial)) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity and matching serial.");
				return SerializeJSON(Response);
			}

			std::vector<std::string> const vecArguments {
				std::to_string(nEntityIndex),
				SerializeJSONValue(itInput->value),
				bHasValue ? SerializeJSONValue(itValue->value) : "null",
				std::to_string(dblDelaySeconds),
			};
			const std::size_t unUndefinedArgumentIndex = bHasValue ? vecArguments.size() : kValueArgumentIndex;
			std::string strResultJSON {};
			const bool bCalled = CallRuntimeModuleFunctionJSON(g_Application.GetRuntime(), "entities", "CallEntityInputFunction", vecArguments, strResultJSON, unUndefinedArgumentIndex)
				&& (strResultJSON == "true");
			AddTextResult(Response, bCalled ? "{\"ok\":true}" : "{\"ok\":false}", !bCalled);

			return SerializeJSON(Response);
		}

		if (strName == "engine.entities.teleport") {
			struct TransformField {
				char const* m_pszArgument;
				char const* m_pszProperty;
			};

			constexpr std::array<TransformField, 3> kTransformFields {{
				{ "origin", "m_vecOrigin" },
				{ "angles", "m_angRotation" },
				{ "velocity", "m_vecVelocity" },
			}};
			constexpr std::array<char const*, 3> kComponents { "X", "Y", "Z" };
			constexpr double kMaximumComponent = static_cast<double>(std::numeric_limits<float>::max());

			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itEntityIndex = Arguments.FindMember("entity_index");
			auto const itSerial = Arguments.FindMember("serial");
			if ((itEntityIndex == Arguments.MemberEnd()) || !itEntityIndex->value.IsInt() || (itEntityIndex->value.GetInt() < 0)
				|| ((itSerial != Arguments.MemberEnd()) && !itSerial->value.IsUint())) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity and matching serial.");
				return SerializeJSON(Response);
			}

			auto IsTransformVector = [&kComponents](rapidjson::Value const& VectorValue) {
				if (!VectorValue.IsObject()) {
					return false;
				}

				for (auto const& pszComponent : kComponents) {
					auto const itComponent = VectorValue.FindMember(pszComponent);
					if ((itComponent == VectorValue.MemberEnd()) || !itComponent->value.IsNumber()) {
						return false;
					}

					const double dblComponent = itComponent->value.GetDouble();
					if (!std::isfinite(dblComponent) || (std::abs(dblComponent) > kMaximumComponent)) {
						return false;
					}
				}

				return true;
			};

			std::array<rapidjson::Value const*, kTransformFields.size()> arrVectors {};
			bool bHasVector = false;
			for (std::size_t unFieldIndex = 0; unFieldIndex < kTransformFields.size(); ++unFieldIndex) {
				auto const itVector = Arguments.FindMember(kTransformFields[unFieldIndex].m_pszArgument);
				if (itVector == Arguments.MemberEnd()) {
					continue;
				}

				rapidjson::Value const& VectorValue = itVector->value;
				if (!IsTransformVector(VectorValue)) {
					AddErrorResponse(Response, -32602, "Transform vectors must contain finite X, Y and Z numbers in the range of a float.");
					return SerializeJSON(Response);
				}

				arrVectors[unFieldIndex] = &VectorValue;
				bHasVector = true;
			}

			if (!bHasVector) {
				AddErrorResponse(Response, -32602, "The tool requires at least one transform vector.");
				return SerializeJSON(Response);
			}

			const int nEntityIndex = itEntityIndex->value.GetInt();
			const unsigned int unSerial = (itSerial != Arguments.MemberEnd()) ? itSerial->value.GetUint() : 0;
			edict_t* const pEdict = m_pEngineInterfaces ? m_pEngineInterfaces->GetEdict(nEntityIndex) : nullptr;
			if (!pEdict || pEdict->IsFree()) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity and matching serial.");
				return SerializeJSON(Response);
			}

			const unsigned int unCurrentSerial = static_cast<unsigned int>(static_cast<unsigned short>(pEdict->m_NetworkSerialNumber));
			if ((unSerial != 0) && (unSerial != unCurrentSerial)) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity and matching serial.");
				return SerializeJSON(Response);
			}

			std::string const strEntityIndex = std::to_string(nEntityIndex);
			V8Runtime& Runtime = g_Application.GetRuntime();
			bool bChanged = false;
			for (std::size_t unFieldIndex = 0; unFieldIndex < arrVectors.size(); ++unFieldIndex) {
				rapidjson::Value const* const pVector = arrVectors[unFieldIndex];
				if (!pVector) {
					continue;
				}

				std::vector<std::string> const vecArguments {
					strEntityIndex,
					SerializeJSONString(kTransformFields[unFieldIndex].m_pszProperty),
					SerializeJSONValue(*pVector),
				};
				std::string strResultJSON {};
				if (!CallRuntimeModuleFunctionJSON(Runtime, "entities/datamaps", "SetEntityDataMapPropertyVector", vecArguments, strResultJSON)) {
					AddTextResult(Response, "{\"ok\":false}", true);
					return SerializeJSON(Response);
				}

				bChanged = (strResultJSON == "true") || bChanged;
			}

			AddTextResult(Response, bChanged ? "{\"ok\":true}" : "{\"ok\":false}", !bChanged);

			return SerializeJSON(Response);
		}

		if (strName == "engine.entities.fire_output") {
			constexpr double kMaximumDelaySeconds = 3600.0;

			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itEntityIndex = Arguments.FindMember("entity_index");
			auto const itSerial = Arguments.FindMember("serial");
			auto const itOutput = Arguments.FindMember("output");
			auto const itValue = Arguments.FindMember("value");
			auto const itDelaySeconds = Arguments.FindMember("delay_seconds");
			if ((itEntityIndex == Arguments.MemberEnd()) || !itEntityIndex->value.IsInt() || (itEntityIndex->value.GetInt() < 0)
				|| ((itSerial != Arguments.MemberEnd()) && !itSerial->value.IsUint())
				|| (itOutput == Arguments.MemberEnd()) || !itOutput->value.IsString()
				|| ((itValue != Arguments.MemberEnd()) && !itValue->value.IsString())
				|| ((itDelaySeconds != Arguments.MemberEnd()) && !itDelaySeconds->value.IsNumber())) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity reference, an output name and correctly typed optional arguments.");
				return SerializeJSON(Response);
			}

			const bool bHasValue = itValue != Arguments.MemberEnd();
			std::string_view const strvOutput = GetJSONStringView(itOutput->value);
			std::string_view const strvValue = bHasValue ? GetJSONStringView(itValue->value) : std::string_view {};
			const double dblDelaySeconds = (itDelaySeconds != Arguments.MemberEnd()) ? itDelaySeconds->value.GetDouble() : 0.0;
			if (strvOutput.empty() || (strvOutput.find('\0') != std::string_view::npos) || (strvValue.find('\0') != std::string_view::npos)
				|| !std::isfinite(dblDelaySeconds) || (dblDelaySeconds < 0.0) || (dblDelaySeconds > kMaximumDelaySeconds)) {
				AddErrorResponse(Response, -32602, "The tool requires a nonempty output name, strings without embedded null characters and delay_seconds between 0 and 3600.");
				return SerializeJSON(Response);
			}

			const int nEntityIndex = itEntityIndex->value.GetInt();
			const unsigned int unSerial = (itSerial != Arguments.MemberEnd()) ? itSerial->value.GetUint() : 0;
			edict_t* const pEdict = m_pEngineInterfaces ? m_pEngineInterfaces->GetEdict(nEntityIndex) : nullptr;
			if (!pEdict || pEdict->IsFree()) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity and matching serial.");
				return SerializeJSON(Response);
			}

			const unsigned int unCurrentSerial = static_cast<unsigned int>(static_cast<unsigned short>(pEdict->m_NetworkSerialNumber));
			if ((unSerial != 0) && (unSerial != unCurrentSerial)) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity and matching serial.");
				return SerializeJSON(Response);
			}

			std::string const strOutputLiteral = SerializeJSONValue(itOutput->value);
			std::string const strValueLiteral = bHasValue ? SerializeJSONValue(itValue->value) : "\"\"";

			std::ostringstream SourceStream {};

			SourceStream
				<< "const { Entity } = require(\"entities\");\n"
				<< "const EntityReference = Entity(" << std::to_string(nEntityIndex) << ");\n"
				<< "const EntityOutput = EntityReference ? EntityReference.GetEntityOutput(" << strOutputLiteral << ") : null;\n"
				<< "if (!EntityOutput || (typeof EntityOutput.Fire !== \"function\")) {\n"
				<< "\tthrow new Error(\"Entity output API is unavailable\");\n"
				<< "}\n"
				<< "\n"
				<< "EntityOutput.Fire(" << strValueLiteral << ", undefined, undefined, " << std::to_string(dblDelaySeconds) << ");\n";

			const bool bFired = g_Application.GetRuntime().ExecuteString(SourceStream.str(), "MCP engine.entities.fire_output");
			AddTextResult(Response, bFired ? "{\"ok\":true}" : "{\"ok\":false}", !bFired);

			return SerializeJSON(Response);
		}

		if (strName == "engine.entities.write_datamap") {
			constexpr double kMinimumInteger = static_cast<double>(std::numeric_limits<int>::lowest());
			constexpr double kMaximumInteger = static_cast<double>(std::numeric_limits<int>::max());
			constexpr double kMaximumFloat = static_cast<double>(std::numeric_limits<float>::max());

			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itEntityIndex = Arguments.FindMember("entity_index");
			auto const itSerial = Arguments.FindMember("serial");
			auto const itProperty = Arguments.FindMember("property");
			auto const itValue = Arguments.FindMember("value");
			auto const itType = Arguments.FindMember("type");
			if ((itEntityIndex == Arguments.MemberEnd()) || !itEntityIndex->value.IsInt() || (itEntityIndex->value.GetInt() < 0)
				|| ((itSerial != Arguments.MemberEnd()) && !itSerial->value.IsUint())
				|| (itProperty == Arguments.MemberEnd()) || (itValue == Arguments.MemberEnd()) || (itType == Arguments.MemberEnd())) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity reference, property, value and supported type.");
				return SerializeJSON(Response);
			}

			std::string_view const strvProperty = GetJSONStringView(itProperty->value);
			std::string_view const strvValue = GetJSONStringView(itValue->value);
			std::string_view const strvType = GetJSONStringView(itType->value);
			const bool bInteger = strvType == "int";
			if (strvProperty.empty() || (strvProperty.find('\0') != std::string_view::npos)
				|| strvValue.empty() || (strvValue.find('\0') != std::string_view::npos)
				|| (!bInteger && (strvType != "float") && (strvType != "string") && (strvType != "bool"))) {
				AddErrorResponse(Response, -32602, "The tool requires nonempty property and value strings without embedded null characters and a supported type.");
				return SerializeJSON(Response);
			}

			std::string strValueLiteral {};
			if (strvType == "string") {
				strValueLiteral = SerializeJSONValue(itValue->value);

			} else if (strvType == "bool") {
				if ((strvValue != "true") && (strvValue != "false")) {
					AddErrorResponse(Response, -32602, "A bool datamap value must be true or false.");
					return SerializeJSON(Response);
				}

				strValueLiteral = strvValue;

			} else {
				char* pchEnd = nullptr;
				const double dblValue = std::strtod(strvValue.data(), &pchEnd);
				if ((pchEnd != (strvValue.data() + strvValue.size())) || !std::isfinite(dblValue)
					|| (bInteger && ((dblValue < kMinimumInteger) || (dblValue > kMaximumInteger) || (dblValue != std::trunc(dblValue))))
					|| (!bInteger && (std::abs(dblValue) > kMaximumFloat))) {
					AddErrorResponse(Response, -32602, "The numeric datamap value is invalid or out of range for its type.");
					return SerializeJSON(Response);
				}

				strValueLiteral = bInteger ? std::to_string(static_cast<int>(dblValue)) : std::to_string(dblValue);
			}

			const int nEntityIndex = itEntityIndex->value.GetInt();
			const unsigned int unSerial = (itSerial != Arguments.MemberEnd()) ? itSerial->value.GetUint() : 0;
			edict_t* const pEdict = m_pEngineInterfaces ? m_pEngineInterfaces->GetEdict(nEntityIndex) : nullptr;
			if (!pEdict || pEdict->IsFree()) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity and matching serial.");
				return SerializeJSON(Response);
			}

			const unsigned int unCurrentSerial = static_cast<unsigned int>(static_cast<unsigned short>(pEdict->m_NetworkSerialNumber));
			if ((unSerial != 0) && (unSerial != unCurrentSerial)) {
				AddErrorResponse(Response, -32602, "The tool requires a current entity and matching serial.");
				return SerializeJSON(Response);
			}

			std::vector<std::string> const vecArguments {
				std::to_string(nEntityIndex),
				SerializeJSONValue(itProperty->value),
				std::move(strValueLiteral),
				SerializeJSONValue(itType->value),
			};
			std::string strResultJSON {};
			const bool bChanged = CallRuntimeModuleFunctionJSON(g_Application.GetRuntime(), "entities/datamaps", "SetEntityDataMapProperty", vecArguments, strResultJSON)
				&& (strResultJSON == "true");
			AddTextResult(Response, bChanged ? "{\"ok\":true}" : "{\"ok\":false}", !bChanged);

			return SerializeJSON(Response);
		}

		if (strName == "engine.map.current") {
			AddTextResult(Response, BuildCurrentMapText().c_str());

			return SerializeJSON(Response);
		}

		if (strName == "engine.map.list") {
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itSource = Arguments.FindMember("source");
			if ((itSource != Arguments.MemberEnd()) && (GetJSONStringView(itSource->value) != "GAME")) {
				AddErrorResponse(Response, -32602, "arguments.source must be GAME.");
				return SerializeJSON(Response);
			}

			auto const itFilter = Arguments.FindMember("filter");
			if ((itFilter != Arguments.MemberEnd()) && !itFilter->value.IsString()) {
				AddErrorResponse(Response, -32602, "arguments.filter must be a string.");
				return SerializeJSON(Response);
			}

			std::string_view const strvFilter = (itFilter != Arguments.MemberEnd()) ? GetJSONStringView(itFilter->value) : std::string_view {};
			std::size_t unLimit = 0;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			AddTextResult(Response, BuildMapListText(unLimit, std::string(strvFilter), unCursor).c_str());

			return SerializeJSON(Response);
		}

		if (strName == "engine.map.history") {
			std::size_t unLimit = 0;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			AddTextResult(Response, BuildMapHistoryText(unLimit, unCursor).c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.runtime.evaluate") {
			std::string_view const strvCode = ReadNamedArgument("code");
			if (strvCode.empty() || (strvCode.find('\0') != std::string_view::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires a nonempty arguments.code string without embedded null characters.");
				return SerializeJSON(Response);
			}

			const bool bExecuted = g_Application.GetRuntime().ExecuteString(std::string(strvCode), "MCP sourcejs.runtime.evaluate");
			AddTextResult(Response, bExecuted ? "{\"ok\":true}" : "{\"ok\":false}", !bExecuted);

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.runtime.call") {
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itModule = Arguments.FindMember("module");
			auto const itExport = Arguments.FindMember("export");
			auto const itModuleArguments = Arguments.FindMember("arguments");
			if ((itModule == Arguments.MemberEnd()) || (itExport == Arguments.MemberEnd())
				|| ((itModuleArguments != Arguments.MemberEnd()) && !itModuleArguments->value.IsArray())) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.module and arguments.export. When present, arguments.arguments must be an array.");
				return SerializeJSON(Response);
			}

			std::string_view const strvModule = GetJSONStringView(itModule->value);
			std::string_view const strvExport = GetJSONStringView(itExport->value);
			if (strvModule.empty() || (strvModule.find('\0') != std::string_view::npos)
				|| strvExport.empty() || (strvExport.find('\0') != std::string_view::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires nonempty module and export names without embedded null characters.");
				return SerializeJSON(Response);
			}

			std::string const strModuleArguments = (itModuleArguments != Arguments.MemberEnd()) ? SerializeJSONValue(itModuleArguments->value) : "[]";

			std::ostringstream SourceStream {};

			SourceStream
				<< "const Module = require(" << SerializeJSONValue(itModule->value) << ");\n"
				<< "const Export = Module[" << SerializeJSONValue(itExport->value) << "];\n"
				<< "if (typeof Export !== \"function\") {\n"
				<< "\tthrow new Error(\"MCP export is not callable\");\n"
				<< "}\n"
				<< "\n"
				<< "Export(..." << strModuleArguments << ");\n";

			const bool bExecuted = g_Application.GetRuntime().ExecuteString(SourceStream.str(), "MCP sourcejs.runtime.call");
			AddTextResult(Response, bExecuted ? "{\"ok\":true}" : "{\"ok\":false}", !bExecuted);

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.runtime.inspect") {
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itModule = Arguments.FindMember("module");
			auto const itExport = Arguments.FindMember("export");
			if ((itModule == Arguments.MemberEnd()) || ((itExport != Arguments.MemberEnd()) && !itExport->value.IsString())) {
				AddErrorResponse(Response, -32602, "The tool requires arguments.module and accepts an optional arguments.export string.");
				return SerializeJSON(Response);
			}

			std::string_view const strvModule = GetJSONStringView(itModule->value);
			std::string_view const strvExport = (itExport != Arguments.MemberEnd()) ? GetJSONStringView(itExport->value) : std::string_view {};
			if (strvModule.empty() || (strvModule.find('\0') != std::string_view::npos) || (strvExport.find('\0') != std::string_view::npos)) {
				AddErrorResponse(Response, -32602, "The tool requires a nonempty module name and strings without embedded null characters.");
				return SerializeJSON(Response);
			}

			AddTextResult(Response, BuildRuntimeInspectText(std::string(strvModule), std::string(strvExport)).c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.runtime.gc") {
			V8Runtime& Runtime = g_Application.GetRuntime();
			v8::Isolate* const pIsolate = Runtime.GetIsolate();
			if (!pIsolate || !Runtime.IsInitialized()) {
				AddErrorResponse(Response, -32004, "The SourceJS V8 runtime is unavailable.");
				return SerializeJSON(Response);
			}

			pIsolate->LowMemoryNotification();
			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.runtime.snapshot") {
			auto const itArguments = Parameters.FindMember("arguments");
			rapidjson::Value const EmptyArguments(rapidjson::kObjectType);
			rapidjson::Value const& Arguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? itArguments->value : EmptyArguments;
			auto const itIncludeModules = Arguments.FindMember("include_modules");
			auto const itIncludePlugins = Arguments.FindMember("include_plugins");
			auto const itDestination = Arguments.FindMember("destination");
			if (((itIncludeModules != Arguments.MemberEnd()) && !itIncludeModules->value.IsBool())
				|| ((itIncludePlugins != Arguments.MemberEnd()) && !itIncludePlugins->value.IsBool())
				|| ((itDestination != Arguments.MemberEnd()) && !itDestination->value.IsString())) {
				AddErrorResponse(Response, -32602, "The tool accepts boolean include flags and an optional destination string.");
				return SerializeJSON(Response);
			}

			const bool bIncludeModules = (itIncludeModules == Arguments.MemberEnd()) || itIncludeModules->value.GetBool();
			const bool bIncludePlugins = (itIncludePlugins == Arguments.MemberEnd()) || itIncludePlugins->value.GetBool();
			std::string_view const strvDestination = (itDestination != Arguments.MemberEnd()) ? GetJSONStringView(itDestination->value) : std::string_view {};
			V8Runtime& Runtime = g_Application.GetRuntime();
			std::filesystem::path PathDestination {};
			if (!strvDestination.empty()) {
				constexpr char kInvalidDestinationMessage[] = "arguments.destination must be a relative file path within the SourceJS data directory.";

				if ((strvDestination.find('\0') != std::string_view::npos) || !Runtime.IsInitialized()) {
					AddErrorResponse(Response, -32602, kInvalidDestinationMessage);
					return SerializeJSON(Response);
				}

				std::filesystem::path const PathRequested = std::u8string(strvDestination.begin(), strvDestination.end());
				if (PathRequested.has_root_path() || !PathRequested.has_filename()) {
					AddErrorResponse(Response, -32602, kInvalidDestinationMessage);
					return SerializeJSON(Response);
				}

				for (auto const& PathComponent : PathRequested) {
#if defined(_WIN32)
					if (PathComponent.native().find(L':') != std::wstring::npos) {
						AddErrorResponse(Response, -32602, kInvalidDestinationMessage);
						return SerializeJSON(Response);
					}
#endif
					if ((PathComponent == ".") || (PathComponent == "..")) {
						AddErrorResponse(Response, -32602, kInvalidDestinationMessage);
						return SerializeJSON(Response);
					}
				}

				std::filesystem::path const& PathDataRoot = g_Application.GetRuntimePaths().GetSourceJSDataPath();
				std::error_code ErrorCode {};
				std::filesystem::path const PathCanonicalRoot = std::filesystem::weakly_canonical(PathDataRoot, ErrorCode);
				if (ErrorCode || !PathCanonicalRoot.is_absolute()) {
					AddErrorResponse(Response, -32004, "The SourceJS data directory could not be resolved.");
					return SerializeJSON(Response);
				}

				std::filesystem::path const PathCandidate = PathCanonicalRoot / PathRequested;
				std::filesystem::file_status const DestinationStatus = std::filesystem::symlink_status(PathCandidate, ErrorCode);
				if ((ErrorCode && (ErrorCode != std::errc::no_such_file_or_directory))
					|| (std::filesystem::exists(DestinationStatus) && !std::filesystem::is_regular_file(DestinationStatus))) {
					AddErrorResponse(Response, -32602, kInvalidDestinationMessage);
					return SerializeJSON(Response);
				}

				ErrorCode.clear();
				PathDestination = std::filesystem::weakly_canonical(PathCandidate, ErrorCode);
				if (ErrorCode || !IsMCPPathWithin(PathCanonicalRoot, PathDestination)) {
					AddErrorResponse(Response, -32602, kInvalidDestinationMessage);
					return SerializeJSON(Response);
				}
			}

			rapidjson::Document Snapshot {};
			Snapshot.SetObject();
			rapidjson::Document::AllocatorType& Allocator = Snapshot.GetAllocator();
			auto AppendSection = [&Snapshot, &Allocator](char const* const pszName, std::string const& strSection) {
				rapidjson::Document SectionDocument {};
				if (SectionDocument.Parse(strSection.data(), strSection.size()).HasParseError()) {
					return false;
				}

				rapidjson::Value Section {};
				Section.CopyFrom(SectionDocument, Allocator);
				Snapshot.AddMember(rapidjson::StringRef(pszName), Section, Allocator);

				return true;
			};

			if (!AppendSection("status", BuildSourceJSStatusText()) || !AppendSection("version", BuildVersionText())) {
				AddErrorResponse(Response, -32004, "The SourceJS runtime snapshot could not be serialized.");
				return SerializeJSON(Response);
			}

			// Optional sections are omitted if their records could not be serialized.
			if (bIncludeModules) {
				AppendSection("modules", BuildModuleListText(kDefaultResultLimit, 0));
			}

			if (bIncludePlugins) {
				AppendSection("plugins", BuildPluginListText(kDefaultResultLimit, 0));
			}

			std::string const strSnapshot = SerializeJSON(Snapshot);
			if (!PathDestination.empty()) {
				std::u8string const strUTF8Destination = PathDestination.u8string();
				std::vector<std::string> const vecArguments {
					SerializeJSONString(std::string(strUTF8Destination.begin(), strUTF8Destination.end())),
					SerializeJSONString(strSnapshot),
				};
				std::string strWriteResult {};
				if (!CallRuntimeModuleFunctionJSON(Runtime, "filesystem", "WriteTextFile", vecArguments, strWriteResult) || (strWriteResult != "true")) {
					AddErrorResponse(Response, -32004, "The SourceJS runtime snapshot could not be written.");
					return SerializeJSON(Response);
				}
			}

			AddTextResult(Response, strSnapshot.c_str());

			return SerializeJSON(Response);
		}

		auto GetSelector = [&ReadNamedArgument]() -> std::string {
			std::string_view const strvName = ReadNamedArgument("name");
			if (strvName.find('\0') != std::string_view::npos) {
				return {};
			}

			return std::string(strvName);
		};

		if (strName == "sourcejs.plugins.list") {
			std::size_t unLimit = 0;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			AddTextResult(Response, BuildPluginListText(unLimit, unCursor).c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.plugins.get") {
			std::string const strPluginName = GetSelector();
			if (strPluginName.empty()) {
				AddErrorResponse(Response, -32602, "The tool requires a nonempty arguments.name string without embedded null characters.");
				return SerializeJSON(Response);
			}

			AddTextResult(Response, BuildPluginText(strPluginName).c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.extensions.list") {
			std::size_t unLimit = 0;
			std::size_t unCursor = 0;
			ReadListBounds(unLimit, unCursor);

			AddTextResult(Response, BuildExtensionListText(unLimit, unCursor).c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.extensions.get") {
			std::string const strExtensionName = GetSelector();
			if (strExtensionName.empty()) {
				AddErrorResponse(Response, -32602, "The tool requires a nonempty arguments.name string without embedded null characters.");
				return SerializeJSON(Response);
			}

			AddTextResult(Response, BuildExtensionText(strExtensionName).c_str());

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.plugins.reload_all") {
			std::vector<std::pair<std::string, bool>> const vecReloadResults = g_Application.GetPluginManager().ReloadAllDetailed();
			rapidjson::Document DetailedResult {};
			DetailedResult.SetObject();
			rapidjson::Document::AllocatorType& Allocator = DetailedResult.GetAllocator();
			rapidjson::Value Plugins(rapidjson::kArrayType);
			bool bOperationSucceeded = true;
			for (auto const& ReloadResult : vecReloadResults) {
				rapidjson::Value Plugin(rapidjson::kObjectType);
				Plugin.AddMember("name", rapidjson::Value(ReloadResult.first.c_str(), Allocator), Allocator);
				Plugin.AddMember("ok", ReloadResult.second, Allocator);
				Plugins.PushBack(Plugin, Allocator);
				bOperationSucceeded = bOperationSucceeded && ReloadResult.second;
			}

			DetailedResult.AddMember("ok", bOperationSucceeded, Allocator);
			DetailedResult.AddMember("partial", !bOperationSucceeded && !vecReloadResults.empty(), Allocator);
			DetailedResult.AddMember("plugins", Plugins, Allocator);
			AddTextResult(Response, SerializeJSON(DetailedResult).c_str(), !bOperationSucceeded);

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.extensions.reload_all") {
			g_Application.GetExtensionManager().ReloadAll();
			AddTextResult(Response, "{\"ok\":true}");

			return SerializeJSON(Response);
		}

		std::string const strSelector = GetSelector();
		bool bOperationRecognized = true;
		bool bOperationSucceeded = false;

		if (strName == "sourcejs.plugins.load") {
			bOperationSucceeded = !strSelector.empty() && g_Application.GetPluginManager().Load(strSelector);
		} else if (strName == "sourcejs.plugins.unload") {
			bOperationSucceeded = !strSelector.empty() && g_Application.GetPluginManager().Unload(strSelector);
		} else if (strName == "sourcejs.plugins.reload") {
			bOperationSucceeded = !strSelector.empty() && g_Application.GetPluginManager().Reload(strSelector);
		} else if (strName == "sourcejs.plugins.enable") {
			bOperationSucceeded = !strSelector.empty() && g_Application.GetPluginManager().Enable(strSelector);
		} else if (strName == "sourcejs.plugins.disable") {
			bOperationSucceeded = !strSelector.empty() && g_Application.GetPluginManager().Disable(strSelector);

		} else if (strName == "sourcejs.extensions.load") {
			bOperationSucceeded = !strSelector.empty() && g_Application.GetExtensionManager().Load(strSelector);
		} else if (strName == "sourcejs.extensions.unload") {
			bOperationSucceeded = !strSelector.empty() && g_Application.GetExtensionManager().Unload(strSelector);
		} else if (strName == "sourcejs.extensions.reload") {
			bOperationSucceeded = !strSelector.empty() && g_Application.GetExtensionManager().Reload(strSelector);
		} else if (strName == "sourcejs.extensions.enable") {
			bOperationSucceeded = !strSelector.empty() && g_Application.GetExtensionManager().Enable(strSelector);
		} else if (strName == "sourcejs.extensions.disable") {
			bOperationSucceeded = !strSelector.empty() && g_Application.GetExtensionManager().Disable(strSelector);
		} else {
			bOperationRecognized = false;
		}

		if (bOperationRecognized) {
			if (strSelector.empty()) {
				AddErrorResponse(Response, -32602, "The tool requires a nonempty arguments.name string without embedded null characters.");
				return SerializeJSON(Response);
			}

			AddTextResult(Response, bOperationSucceeded ? "{\"ok\":true}" : "{\"ok\":false}", !bOperationSucceeded);

			return SerializeJSON(Response);
		}

		if (strName == "sourcejs.selfcheck") {
			const bool bPassed = g_Application.RunSelfCheck();
			AddTextResult(Response, bPassed ? "{\"passed\":true}" : "{\"passed\":false}", !bPassed);

			return SerializeJSON(Response);
		}

		DynamicToolRecord const* const pDynamicTool = FindDynamicTool(strName);
		if (!pDynamicTool) {
			AddErrorResponse(Response, -32601, "Tool not found.");
			return SerializeJSON(Response);
		}

		auto const itArguments = Parameters.FindMember("arguments");
		std::string const strArguments = ((itArguments != Parameters.MemberEnd()) && itArguments->value.IsObject()) ? SerializeJSONValue(itArguments->value) : "{}";
		// A callback may unregister its own tool while it is running.
		std::shared_ptr<DynamicToolCallback> const pCallback = pDynamicTool->m_pCallback;
		std::string strResult {};
		try {
			if (pCallback && *pCallback) {
				strResult = (*pCallback)(strArguments);
			}
		} catch (...) {
			AddErrorResponse(Response, -32603, "Dynamic MCP tool callback failed.");
			return SerializeJSON(Response);
		}

		if (strResult.empty()) {
			AddErrorResponse(Response, -32603, "Dynamic MCP tool returned an empty result.");
			return SerializeJSON(Response);
		}

		AddTextResult(Response, strResult.c_str());

		return SerializeJSON(Response);
	}

	void MCPServer::Impl::SetError(std::string strError) noexcept {
		try {
			std::scoped_lock ErrorGuard(m_Mutex);
			m_strLastError = std::move(strError);
		} catch (...) {
		}
	}

	void MCPServer::Impl::RefreshAuthentication() noexcept {
		try {
			auto ReadEnvironmentValue = [](char const* const pszName) -> std::string_view {
				char const* const pszValue = std::getenv(pszName);

				return pszValue ? std::string_view(pszValue) : std::string_view {};
			};

			auto ReadEnabledFlag = [&ReadEnvironmentValue](char const* const pszName) {
				std::string_view const strvValue = ReadEnvironmentValue(pszName);

				return (strvValue == "1") || (strvValue == "true");
			};

			std::string strBearerToken(ReadEnvironmentValue("SOURCEJS_MCP_TOKEN"));
			std::string strScopeList(ReadEnvironmentValue("SOURCEJS_MCP_SCOPES"));
			if (!strBearerToken.empty() && strScopeList.empty()) {
				strScopeList = "sourcejs.root";
			}

			std::string strConfirmToken(ReadEnvironmentValue("SOURCEJS_MCP_CONFIRM_TOKEN"));
			const bool bBoundConfirmation = ReadEnvironmentValue("SOURCEJS_MCP_CONFIRM_MODE") != "legacy";
			std::filesystem::path PathAuditFile(ReadEnvironmentValue("SOURCEJS_MCP_AUDIT_FILE"));
			std::string strJWTSecret(ReadEnvironmentValue("SOURCEJS_MCP_JWT_SECRET"));
			std::string strJWTAudience(ReadEnvironmentValue("SOURCEJS_MCP_JWT_AUDIENCE"));
			std::string strJWTIssuer(ReadEnvironmentValue("SOURCEJS_MCP_JWT_ISSUER"));
			const bool bRuntimeAllowed = ReadEnabledFlag("SOURCEJS_MCP_ALLOW_RUNTIME");
			const bool bNativeAllowed = ReadEnabledFlag("SOURCEJS_MCP_ALLOW_NATIVE");
			const bool bRequireSourceJSPermissions = ReadEnabledFlag("SOURCEJS_MCP_REQUIRE_SOURCEJS_PERMISSIONS");
			std::string strSourceJSSubject(ReadEnvironmentValue("SOURCEJS_MCP_SOURCEJS_SUBJECT"));

			const std::size_t unEventRetentionDefault = ReadEventRetentionEnvironment("SOURCEJS_MCP_EVENT_RETENTION");
			const std::size_t unEventRetentionPlayer = ReadEventRetentionEnvironment("SOURCEJS_MCP_EVENT_RETENTION_PLAYER", unEventRetentionDefault);
			const std::size_t unEventRetentionEntity = ReadEventRetentionEnvironment("SOURCEJS_MCP_EVENT_RETENTION_ENTITY", unEventRetentionDefault);
			const std::size_t unEventRetentionPlugin = ReadEventRetentionEnvironment("SOURCEJS_MCP_EVENT_RETENTION_PLUGIN", unEventRetentionDefault);
			const std::size_t unEventRetentionExtension = ReadEventRetentionEnvironment("SOURCEJS_MCP_EVENT_RETENTION_EXTENSION", unEventRetentionDefault);
			const std::size_t unEventSampleRate = ReadEventSampleRateEnvironment();
			const std::uint64_t unEventDebounceMilliseconds = ReadEventDebounceEnvironment();

			const std::size_t unRateLimitRequests = ReadBoundedUnsignedEnvironment("SOURCEJS_MCP_RATE_LIMIT_REQUESTS", kDefaultRateLimitRequests, kMaximumRateLimitRequests);
			const std::uint64_t unRateLimitWindowSeconds = static_cast<std::uint64_t>(ReadBoundedUnsignedEnvironment("SOURCEJS_MCP_RATE_LIMIT_WINDOW_SECONDS", static_cast<std::size_t>(kDefaultRateLimitWindowSeconds), static_cast<std::size_t>(kMaximumRateLimitWindowSeconds)));
			const std::size_t unMaximumResponseBytes = ReadBoundedUnsignedEnvironment("SOURCEJS_MCP_MAX_RESPONSE_BYTES", kDefaultMaximumResponseBytes, kMaximumResponseLimitBytes);

			std::scoped_lock AuthenticationGuard(m_Mutex);
			m_strBearerToken = std::move(strBearerToken);
			m_strScopeList = std::move(strScopeList);
			m_strConfirmToken = std::move(strConfirmToken);
			m_bBoundConfirmation = bBoundConfirmation;
			m_PathAuditFile = std::move(PathAuditFile);
			m_strJWTSecret = std::move(strJWTSecret);
			m_strJWTAudience = std::move(strJWTAudience);
			m_strJWTIssuer = std::move(strJWTIssuer);
			m_bRuntimeAllowed = bRuntimeAllowed;
			m_bNativeAllowed = bNativeAllowed;
			m_bRequireSourceJSPermissions = bRequireSourceJSPermissions;
			m_strSourceJSSubject = std::move(strSourceJSSubject);
			m_unEventRetentionDefault = unEventRetentionDefault;
			m_unEventRetentionPlayer = unEventRetentionPlayer;
			m_unEventRetentionEntity = unEventRetentionEntity;
			m_unEventRetentionPlugin = unEventRetentionPlugin;
			m_unEventRetentionExtension = unEventRetentionExtension;
			m_unEventSampleRate = unEventSampleRate;
			m_unEventDebounceMilliseconds = unEventDebounceMilliseconds;
			m_unRateLimitRequests = unRateLimitRequests;
			m_unRateLimitWindowSeconds = unRateLimitWindowSeconds;
			m_unMaximumResponseBytes = unMaximumResponseBytes;

			// Used confirmations stay recorded until their existing expiry.
			m_umapEventSampleCounters.clear();
			m_umapEventDebounceTimestamps.clear();
			m_umapRateLimitRequests.clear();
		} catch (...) {
			// Keep the previous configuration if the replacement could not be prepared.
		}
	}

	void MCPServer::Impl::LoadAuditFile() noexcept {
		constexpr std::size_t kAuditRecordLimit = 256;

		try {
			std::filesystem::path PathAuditFile {};
			{
				std::scoped_lock AuditGuard(m_Mutex);
				PathAuditFile = m_PathAuditFile;
			}

			if (PathAuditFile.empty()) {
				return;
			}

			std::ifstream AuditStream(PathAuditFile);
			if (!AuditStream) {
				return;
			}

			std::deque<AuditRecord> deqRecords {};
			std::uint64_t unNextAuditID = 1;
			std::string strLine {};
			while (std::getline(AuditStream, strLine)) {
				rapidjson::Document RecordDocument {};
				if (RecordDocument.Parse(strLine.data(), strLine.size()).HasParseError() || !RecordDocument.IsObject()) {
					continue;
				}

				auto const itID = RecordDocument.FindMember("id");
				auto const itTimestamp = RecordDocument.FindMember("timestamp_ms");
				auto const itServerGeneration = RecordDocument.FindMember("server_generation");
				auto const itMapGeneration = RecordDocument.FindMember("map_generation");
				auto const itDuration = RecordDocument.FindMember("duration_ms");
				auto const itOperation = RecordDocument.FindMember("operation");
				auto const itPrincipal = RecordDocument.FindMember("principal");
				auto const itArgumentHash = RecordDocument.FindMember("argument_hash");
				auto const itDenialReason = RecordDocument.FindMember("denial_reason");
				auto const itStatus = RecordDocument.FindMember("status");
				auto const itSuccess = RecordDocument.FindMember("ok");
				if ((itID == RecordDocument.MemberEnd()) || !itID->value.IsUint64()
					|| (itTimestamp == RecordDocument.MemberEnd()) || !itTimestamp->value.IsUint64()
					|| (itServerGeneration == RecordDocument.MemberEnd()) || !itServerGeneration->value.IsUint64()
					|| (itMapGeneration == RecordDocument.MemberEnd()) || !itMapGeneration->value.IsUint64()
					|| (itDuration == RecordDocument.MemberEnd()) || !itDuration->value.IsUint64()
					|| (itOperation == RecordDocument.MemberEnd()) || !itOperation->value.IsString()
					|| (itPrincipal == RecordDocument.MemberEnd()) || !itPrincipal->value.IsString()
					|| (itArgumentHash == RecordDocument.MemberEnd()) || !itArgumentHash->value.IsString()
					|| (itDenialReason == RecordDocument.MemberEnd()) || !itDenialReason->value.IsString()
					|| (itStatus == RecordDocument.MemberEnd()) || !itStatus->value.IsInt()
					|| (itSuccess == RecordDocument.MemberEnd()) || !itSuccess->value.IsBool()) {
					continue;
				}

				const std::uint64_t unID = itID->value.GetUint64();
				if (unID == std::numeric_limits<std::uint64_t>::max()) {
					continue;
				}

				if (deqRecords.size() == kAuditRecordLimit) {
					deqRecords.pop_front();
				}

				deqRecords.push_back(AuditRecord {
					unID,
					itTimestamp->value.GetUint64(),
					itServerGeneration->value.GetUint64(),
					itMapGeneration->value.GetUint64(),
					itDuration->value.GetUint64(),
					itOperation->value.GetString(),
					itPrincipal->value.GetString(),
					itArgumentHash->value.GetString(),
					itDenialReason->value.GetString(),
					itStatus->value.GetInt(),
					itSuccess->value.GetBool(),
				});
				unNextAuditID = std::max(unNextAuditID, unID + 1);
			}

			std::scoped_lock AuditGuard(m_Mutex);
			m_unNextAuditID = std::max(m_unNextAuditID, unNextAuditID);
			for (auto& Record : deqRecords) {
				m_deqAudit.push_back(std::move(Record));
				if (m_deqAudit.size() > kAuditRecordLimit) {
					m_deqAudit.pop_front();
				}
			}
		} catch (...) {
		}
	}

	std::string MCPServer::Impl::RotateAuthentication() noexcept {
		std::string strToken = GenerateBearerToken();
		if (strToken.empty()) {
			return {};
		}

		try {
			std::string strReplacementToken = strToken;
			std::string strDefaultScopeList = "sourcejs.root";

			std::scoped_lock AuthenticationGuard(m_Mutex);
			m_strBearerToken = std::move(strReplacementToken);
			if (m_strScopeList.empty()) {
				m_strScopeList = std::move(strDefaultScopeList);
			}
		} catch (...) {
			return {};
		}

		return strToken;
	}

	bool MCPServer::Impl::IsAuthorized(evhttp_request* const pRequest) const noexcept try {
		constexpr std::string_view kBearerPrefix = "Bearer ";

		if (!pRequest) {
			return false;
		}

		evkeyvalq* const pHeaders = evhttp_request_get_input_headers(pRequest);
		if (!pHeaders) {
			return false;
		}

		char const* const pszAuthorization = evhttp_find_header(pHeaders, "Authorization");
		std::string_view const strvAuthorization = pszAuthorization ? std::string_view(pszAuthorization) : std::string_view {};
		if (!strvAuthorization.empty() && !strvAuthorization.starts_with(kBearerPrefix)) {
			return false;
		}

#if defined(SOURCEJS_HAS_OPENSSL_JWT)
		std::string strJWTSecret {};
		std::string strJWTAudience {};
		std::string strJWTIssuer {};
#endif
		{
			std::scoped_lock AuthenticationGuard(m_Mutex);
			if (strvAuthorization.empty()) {
				return !m_bPublic;
			}

			if (!m_strBearerToken.empty() && ConstantTimeEquals(strvAuthorization.substr(kBearerPrefix.size()), m_strBearerToken)) {
				return true;
			}
#if defined(SOURCEJS_HAS_OPENSSL_JWT)
			strJWTSecret = m_strJWTSecret;
			strJWTAudience = m_strJWTAudience;
			strJWTIssuer = m_strJWTIssuer;
#endif
		}

#if defined(SOURCEJS_HAS_OPENSSL_JWT)
		if (!strJWTSecret.empty()) {
			std::string strScopes {};
			return ValidateJWT(strvAuthorization.substr(kBearerPrefix.size()), strJWTSecret, strJWTAudience, strJWTIssuer, strScopes);
		}
#endif
		return false;
	} catch (...) {
		return false;
	}

	std::string MCPServer::Impl::GetAuthenticatedScopeList(evhttp_request* const pRequest) const noexcept try {
		constexpr std::string_view kBearerPrefix = "Bearer ";

		if (!pRequest) {
			return {};
		}

		evkeyvalq* const pHeaders = evhttp_request_get_input_headers(pRequest);
		if (!pHeaders) {
			return {};
		}

		char const* const pszAuthorization = evhttp_find_header(pHeaders, "Authorization");
		std::string_view const strvAuthorization = pszAuthorization ? std::string_view(pszAuthorization) : std::string_view {};
		if (!strvAuthorization.empty() && !strvAuthorization.starts_with(kBearerPrefix)) {
			return {};
		}

#if defined(SOURCEJS_HAS_OPENSSL_JWT)
		std::string strJWTSecret {};
		std::string strJWTAudience {};
		std::string strJWTIssuer {};
#endif
		{
			std::scoped_lock AuthenticationGuard(m_Mutex);
			if (strvAuthorization.empty()) {
				return m_bPublic ? std::string {} : std::string("sourcejs.root");
			}

			if (!m_strBearerToken.empty() && ConstantTimeEquals(strvAuthorization.substr(kBearerPrefix.size()), m_strBearerToken)) {
				return m_strScopeList;
			}
#if defined(SOURCEJS_HAS_OPENSSL_JWT)
			strJWTSecret = m_strJWTSecret;
			strJWTAudience = m_strJWTAudience;
			strJWTIssuer = m_strJWTIssuer;
#endif
		}

#if defined(SOURCEJS_HAS_OPENSSL_JWT)
		if (!strJWTSecret.empty()) {
			std::string strScopes {};
			if (ValidateJWT(strvAuthorization.substr(kBearerPrefix.size()), strJWTSecret, strJWTAudience, strJWTIssuer, strScopes)) {
				return strScopes;
			}
		}
#endif
		return {};
	} catch (...) {
		return {};
	}

	bool MCPServer::Impl::HasAuthentication() const noexcept try {
		std::scoped_lock AuthenticationGuard(m_Mutex);

		return !m_strBearerToken.empty() || !m_strJWTSecret.empty();
	} catch (...) {
		return false;
	}

	bool MCPServer::Impl::IsRuntimeAllowed() const noexcept try {
		std::scoped_lock PolicyGuard(m_Mutex);

		return m_bRuntimeAllowed;
	} catch (...) {
		return false;
	}

	bool MCPServer::Impl::IsNativeAllowed() const noexcept try {
		std::scoped_lock PolicyGuard(m_Mutex);

		return m_bNativeAllowed;
	} catch (...) {
		return false;
	}

	bool MCPServer::Impl::IsSourceJSPermissionRequired(std::string_view strvTool) const noexcept try {
		const bool bPlayerAction = strvTool.starts_with("engine.players.") && (strvTool != "engine.players.list")
			&& (strvTool != "engine.players.get") && (strvTool != "engine.players.find");
		if (!bPlayerAction && (strvTool != "sourcejs.commands.execute")) {
			return false;
		}

		std::scoped_lock PolicyGuard(m_Mutex);

		return m_bRequireSourceJSPermissions;
	} catch (...) {
		return true;
	}

	bool MCPServer::Impl::HasSourceJSPermission(std::string_view strvPermission) const noexcept try {
		constexpr int kArgumentCount = 2;

		std::string strSubject {};
		{
			std::scoped_lock PolicyGuard(m_Mutex);
			if (!m_bRequireSourceJSPermissions) {
				return true;
			}

			strSubject = m_strSourceJSSubject;
		}

		V8Runtime& Runtime = g_Application.GetRuntime();
		if (strSubject.empty() || strvPermission.empty() || (strvPermission.find('\0') != std::string_view::npos)
			|| (strvPermission.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) || !Runtime.IsInitialized()) {
			return false;
		}

		v8::Isolate* const pIsolate = Runtime.GetIsolate();
		if (!pIsolate) {
			return false;
		}

		v8::Local<v8::Context> const LocalContext = Runtime.GetContext(pIsolate);
		if (LocalContext.IsEmpty()) {
			return false;
		}

		v8::Isolate::Scope IsolateScope(pIsolate);
		v8::HandleScope HandleScope(pIsolate);
		v8::Context::Scope ContextScope(LocalContext);
		v8::TryCatch Failure(pIsolate);
		v8::Local<v8::Value> LocalModule {};
		v8::Local<v8::String> LocalFunctionName {};
		v8::Local<v8::Value> LocalFunctionValue {};
		if (!Runtime.RequirePackageModule("auth", LocalModule) || LocalModule.IsEmpty() || !LocalModule->IsObject()
			|| !v8::String::NewFromUtf8(pIsolate, "HasPlayerPermission", v8::NewStringType::kNormal).ToLocal(&LocalFunctionName)
			|| !LocalModule.As<v8::Object>()->Get(LocalContext, LocalFunctionName).ToLocal(&LocalFunctionValue)
			|| !LocalFunctionValue->IsFunction()) {
			return false;
		}

		const int nPermissionLength = static_cast<int>(strvPermission.size());
		v8::Local<v8::String> LocalSubject {};
		v8::Local<v8::String> LocalPermission {};
		if (!v8::String::NewFromUtf8(pIsolate, strSubject.c_str(), v8::NewStringType::kNormal).ToLocal(&LocalSubject)
			|| !v8::String::NewFromUtf8(pIsolate, strvPermission.data(), v8::NewStringType::kNormal, nPermissionLength).ToLocal(&LocalPermission)) {
			return false;
		}

		v8::Local<v8::Value> arrArguments[kArgumentCount] { LocalSubject, LocalPermission };
		v8::Local<v8::Value> LocalResult {};
		if (!LocalFunctionValue.As<v8::Function>()->Call(LocalContext, LocalModule, kArgumentCount, arrArguments).ToLocal(&LocalResult)
			|| Failure.HasCaught() || !LocalResult->IsBoolean()) {
			return false;
		}

		return LocalResult.As<v8::Boolean>()->Value();
	} catch (...) {
		return false;
	}

	bool MCPServer::Impl::IsAllowedOrigin(evhttp_request* const pRequest) const noexcept try {
		constexpr std::string_view kHTTPOriginPrefix = "http://";
		constexpr std::string_view kHTTPSOriginPrefix = "https://";

		if (!pRequest) {
			return false;
		}

		evkeyvalq* const pHeaders = evhttp_request_get_input_headers(pRequest);
		if (!pHeaders) {
			return false;
		}

		char const* const pszOrigin = evhttp_find_header(pHeaders, "Origin");
		if (!pszOrigin) {
			return true;
		}

		std::string_view strvAuthority = pszOrigin;
		if (strvAuthority.starts_with(kHTTPOriginPrefix)) {
			strvAuthority.remove_prefix(kHTTPOriginPrefix.size());
		} else if (strvAuthority.starts_with(kHTTPSOriginPrefix)) {
			strvAuthority.remove_prefix(kHTTPSOriginPrefix.size());
		} else {
			return false;
		}

		if (strvAuthority.empty() || (strvAuthority.find_first_of("/?#@") != std::string_view::npos)) {
			return false;
		}

		const std::size_t unPortPosition = strvAuthority.find(':');
		if (unPortPosition != std::string_view::npos) {
			std::uint16_t unOriginPort = 0;
			if (!ParsePositiveUnsigned16(strvAuthority.substr(unPortPosition + 1), unOriginPort)) {
				return false;
			}

			strvAuthority = strvAuthority.substr(0, unPortPosition);
		}

		if ((strvAuthority == "localhost") || (strvAuthority == "127.0.0.1")) {
			return true;
		}

		std::scoped_lock HTTPGuard(m_Mutex);

		return m_bAccepting && !strvAuthority.empty() && (strvAuthority == m_strBindAddress);
	} catch (...) {
		return false;
	}

	bool MCPServer::Impl::ConsumeRateLimit(std::string const& strClientID) noexcept try {
		std::scoped_lock RateLimitGuard(m_Mutex);
		std::chrono::steady_clock::time_point const Now = std::chrono::steady_clock::now();
		std::chrono::seconds const Window(m_unRateLimitWindowSeconds);
		std::deque<std::chrono::steady_clock::time_point>& deqRequests = m_umapRateLimitRequests[strClientID];
		while (!deqRequests.empty() && ((Now - deqRequests.front()) >= Window)) {
			deqRequests.pop_front();
		}

		if (deqRequests.size() >= m_unRateLimitRequests) {
			return false;
		}

		deqRequests.push_back(Now);

		return true;
	} catch (...) {
		return false;
	}

	void MCPServer::Impl::FinishEventStreamShutdown(evutil_socket_t, const short, void* const pData) try {
		if (!pData) {
			return;
		}

		Impl& State = *static_cast<Impl*>(pData);
		evhttp_request* pRequest = nullptr;
		evhttp_connection* pConnection = nullptr;
		{
			std::scoped_lock StreamGuard(State.m_Mutex);
			pRequest = State.m_pEventStream;
			pConnection = State.m_pEventStreamConnection;
			State.m_pEventStream = nullptr;
			State.m_pEventStreamConnection = nullptr;
		}

		if (pConnection) {
			evhttp_connection_set_closecb(pConnection, nullptr, nullptr);
		}

		if (pRequest) {
			evhttp_send_reply_end(pRequest);
		}

		event_base_loopbreak(State.m_pBase);
	} catch (...) {
		if (pData) {
			Impl& State = *static_cast<Impl*>(pData);
			event_base_loopbreak(State.m_pBase);
		}
	}

	void MCPServer::Impl::CloseEventStream(evutil_socket_t, const short, void* const pData) try {
		using fnFreeEventBuffer = void(*)(evbuffer* pBuffer);
		constexpr long kFlushDelayMicroseconds = 1000;
		constexpr char kShutdownEvent[] = "event: message\ndata: {\"jsonrpc\":\"2.0\",\"method\":\"notifications/sourcejs/shutdown\",\"params\":{\"reason\":\"server_stopping\"}}\n\n";

		if (!pData) {
			return;
		}

		Impl& State = *static_cast<Impl*>(pData);
		evhttp_request* pRequest = nullptr;
		{
			std::scoped_lock StreamGuard(State.m_Mutex);
			pRequest = State.m_pEventStream;
			State.m_bResourceSubscriptions = false;
			State.m_deqSSEEvents.clear();
		}

		if (!pRequest) {
			event_base_loopbreak(State.m_pBase);
			return;
		}

		std::unique_ptr<evbuffer, fnFreeEventBuffer> pOutput(evbuffer_new(), evbuffer_free);
		if (pOutput && (evbuffer_add(pOutput.get(), kShutdownEvent, sizeof(kShutdownEvent) - 1) == 0)) {
			evhttp_send_reply_chunk(pRequest, pOutput.get());
		}

		// The close callback must still be able to clear the request during the flush delay.
		timeval const Timeout { 0, kFlushDelayMicroseconds };
		if (event_base_once(State.m_pBase, -1, EV_TIMEOUT, FinishEventStreamShutdown, &State, &Timeout) != 0) {
			FinishEventStreamShutdown(-1, 0, &State);
		}
	} catch (...) {
		if (pData) {
			Impl& State = *static_cast<Impl*>(pData);
			event_base_loopbreak(State.m_pBase);
		}
	}

	void MCPServer::Impl::OnEventStreamClosed(evhttp_connection* const pConnection, void* const pData) noexcept try {
		if (!pConnection || !pData) {
			return;
		}

		Impl& State = *static_cast<Impl*>(pData);
		evhttp_request* pRequest = nullptr;
		{
			std::scoped_lock StreamGuard(State.m_Mutex);
			if (State.m_pEventStreamConnection != pConnection) {
				return;
			}

			pRequest = State.m_pEventStream;
			State.m_pEventStream = nullptr;
			State.m_pEventStreamConnection = nullptr;
			State.m_bResourceSubscriptions = false;
			State.m_deqSSEEvents.clear();
		}

		// libevent leaves an unfinished request detached on EOF or timeout.
		if (pRequest && !evhttp_request_get_connection(pRequest)) {
			evhttp_request_free(pRequest);
		}
	} catch (...) {
	}

	void MCPServer::Impl::SendEventStream(evutil_socket_t, const short, void* const pData) try {
		using fnFreeEventBuffer = void(*)(evbuffer* pBuffer);
		constexpr std::string_view kEventPrefix = "event: message\ndata: ";
		constexpr std::string_view kEventTerminator = "\n\n";

		if (!pData) {
			return;
		}

		Impl& State = *static_cast<Impl*>(pData);
		evhttp_request* pRequest = nullptr;
		std::string strEvent {};
		bool bHasMore = false;
		{
			std::scoped_lock StreamGuard(State.m_Mutex);
			pRequest = State.m_pEventStream;
			if (!pRequest || !State.m_bResourceSubscriptions || State.m_deqSSEEvents.empty()) {
				return;
			}

			strEvent = std::move(State.m_deqSSEEvents.front());
			State.m_deqSSEEvents.pop_front();
			bHasMore = !State.m_deqSSEEvents.empty();
		}

		std::unique_ptr<evbuffer, fnFreeEventBuffer> pOutput(evbuffer_new(), evbuffer_free);
		if (!strEvent.empty() && pOutput && (evbuffer_add(pOutput.get(), kEventPrefix.data(), kEventPrefix.size()) == 0)
			&& (evbuffer_add(pOutput.get(), strEvent.data(), strEvent.size()) == 0)
			&& (evbuffer_add(pOutput.get(), kEventTerminator.data(), kEventTerminator.size()) == 0)) {
			evhttp_send_reply_chunk(pRequest, pOutput.get());
		}

		if (bHasMore) {
			timeval const Timeout {};
			if (event_base_once(State.m_pBase, -1, EV_TIMEOUT, SendEventStream, &State, &Timeout) != 0) {
				State.SetError("MCP event stream could not schedule its next frame.");
			}
		}
	} catch (...) {
	}

	void MCPServer::Impl::CompleteEventStream(evhttp_request* const pRequest, void* const pData) try {
		if (!pRequest || !pData) {
			return;
		}

		Impl& State = *static_cast<Impl*>(pData);
		std::scoped_lock StreamGuard(State.m_Mutex);
		if (State.m_pEventStream == pRequest) {
			State.m_pEventStream = nullptr;
			State.m_pEventStreamConnection = nullptr;
			State.m_bResourceSubscriptions = false;
			State.m_deqSSEEvents.clear();
		}
	} catch (...) {
	}

	void MCPServer::Impl::HandleHTTP(evhttp_request* const pRequest, void* const pData) {
		constexpr int kTooManyRequestsStatus = 429;

		if (!pRequest || !pData) {
			return;
		}

		Impl& State = *static_cast<Impl*>(pData);
		const evhttp_cmd_type Command = evhttp_request_get_command(pRequest);
		if ((Command != EVHTTP_REQ_POST) && (Command != EVHTTP_REQ_GET)) {
			evhttp_send_error(pRequest, HTTP_BADMETHOD, nullptr);
			return;
		}

		char const* const pszURI = evhttp_request_get_uri(pRequest);
		if (!pszURI || (std::string_view(pszURI) != kMCPEndpoint)) {
			evhttp_send_error(pRequest, HTTP_NOTFOUND, nullptr);
			return;
		}

		bool bAccepting = false;
		{
			std::scoped_lock HTTPGuard(State.m_Mutex);
			bAccepting = State.m_bAccepting;
		}

		if (!bAccepting) {
			evhttp_send_error(pRequest, HTTP_SERVUNAVAIL, nullptr);
			return;
		}

		if (!State.IsAllowedOrigin(pRequest)) {
			evhttp_send_error(pRequest, HTTP_FORBIDDEN, nullptr);
			return;
		}

		evkeyvalq* const pInputHeaders = evhttp_request_get_input_headers(pRequest);
		if (!pInputHeaders) {
			evhttp_send_error(pRequest, HTTP_BADREQUEST, nullptr);
			return;
		}

		char const* const pszProtocolVersion = evhttp_find_header(pInputHeaders, "MCP-Protocol-Version");
		if (pszProtocolVersion && (std::string_view(pszProtocolVersion) != kProtocolVersion)) {
			evhttp_send_error(pRequest, HTTP_BADREQUEST, nullptr);
			return;
		}

		if (!State.IsAuthorized(pRequest)) {
			evkeyvalq* const pOutputHeaders = evhttp_request_get_output_headers(pRequest);
			if (pOutputHeaders) {
				evhttp_add_header(pOutputHeaders, "WWW-Authenticate", "Bearer");
			}

			evhttp_send_error(pRequest, HTTP_UNAUTHORIZED, nullptr);
			return;
		}

		std::string const strClientID = GetClientID(pRequest);
		if (State.IsClientRevoked(strClientID) || !State.RegisterClient(strClientID)) {
			evhttp_send_error(pRequest, HTTP_FORBIDDEN, nullptr);
			return;
		}
		if (!State.ConsumeRateLimit(strClientID)) {
			std::uint64_t unRetryAfterSeconds = 0;
			{
				std::scoped_lock RateLimitGuard(State.m_Mutex);
				unRetryAfterSeconds = State.m_unRateLimitWindowSeconds;
			}

			evkeyvalq* const pOutputHeaders = evhttp_request_get_output_headers(pRequest);
			if (pOutputHeaders) {
				std::string const strRetryAfter = std::to_string(unRetryAfterSeconds);
				evhttp_add_header(pOutputHeaders, "Retry-After", strRetryAfter.c_str());
			}

			evhttp_send_error(pRequest, kTooManyRequestsStatus, nullptr);
			return;
		}

		std::string const strScopeList = State.GetAuthenticatedScopeList(pRequest);

		if (Command == EVHTTP_REQ_GET) {
			using fnFreeEventBuffer = void(*)(evbuffer* pBuffer);
			constexpr int kNotAcceptableStatus = 406;
			constexpr int kConflictStatus = 409;
			constexpr char kEndpointEvent[] = "event: endpoint\ndata: {\"uri\":\"/mcp\"}\n\n";

			evhttp_connection* const pConnection = evhttp_request_get_connection(pRequest);
			if (!pConnection) {
				evhttp_send_error(pRequest, HTTP_SERVUNAVAIL, nullptr);
				return;
			}

			char const* const pszAccept = evhttp_find_header(pInputHeaders, "Accept");
			if (pszAccept && (std::string_view(pszAccept).find("text/event-stream") == std::string_view::npos)) {
				evhttp_send_error(pRequest, kNotAcceptableStatus, nullptr);
				return;
			}

			std::unique_ptr<evbuffer, fnFreeEventBuffer> pOutput(evbuffer_new(), evbuffer_free);
			if (!pOutput || (evbuffer_add(pOutput.get(), kEndpointEvent, sizeof(kEndpointEvent) - 1) != 0)) {
				evhttp_send_error(pRequest, HTTP_SERVUNAVAIL, nullptr);
				return;
			}

			evkeyvalq* const pOutputHeaders = evhttp_request_get_output_headers(pRequest);
			if (!pOutputHeaders
				|| (evhttp_add_header(pOutputHeaders, "Content-Type", "text/event-stream; charset=utf-8") != 0)
				|| (evhttp_add_header(pOutputHeaders, "MCP-Protocol-Version", kProtocolVersion) != 0)
				|| (evhttp_add_header(pOutputHeaders, "Cache-Control", "no-cache") != 0)
				|| (evhttp_add_header(pOutputHeaders, "Connection", "keep-alive") != 0)) {
				if (pOutputHeaders) {
					evhttp_clear_headers(pOutputHeaders);
				}

				evhttp_send_error(pRequest, HTTP_SERVUNAVAIL, nullptr);
				return;
			}

			int nAdmissionStatus = HTTP_OK;
			{
				std::scoped_lock StreamGuard(State.m_Mutex);
				if (!State.m_bAccepting) {
					nAdmissionStatus = HTTP_SERVUNAVAIL;
				} else if (State.m_pEventStream) {
					nAdmissionStatus = kConflictStatus;
				} else {
					State.m_pEventStream = pRequest;
					State.m_pEventStreamConnection = pConnection;
				}
			}

			if (nAdmissionStatus != HTTP_OK) {
				evhttp_clear_headers(pOutputHeaders);
				evhttp_send_error(pRequest, nAdmissionStatus, nullptr);
				return;
			}

			evhttp_connection_set_closecb(pConnection, OnEventStreamClosed, &State);
			evhttp_request_set_on_complete_cb(pRequest, CompleteEventStream, &State);
			evhttp_send_reply_start(pRequest, HTTP_OK, "OK");
			evhttp_send_reply_chunk(pRequest, pOutput.get());

			timeval const Timeout {};
			if (event_base_once(State.m_pBase, -1, EV_TIMEOUT, SendEventStream, &State, &Timeout) != 0) {
				State.SetError("MCP event stream could not schedule its initial queue drain.");
			}

			return;
		}

		std::string strBody {};
		try {
			bool bBodyRead = false;
			strBody = ReadHTTPBody(pRequest, bBodyRead);
			if (!bBodyRead) {
				evhttp_send_error(pRequest, HTTP_BADREQUEST, nullptr);
				return;
			}

			rapidjson::Document ControlRequest {};
			if (!ControlRequest.Parse(strBody.data(), strBody.size()).HasParseError() && ControlRequest.IsObject()) {
				auto const itMethod = ControlRequest.FindMember("method");
				if ((itMethod != ControlRequest.MemberEnd()) && (GetJSONStringView(itMethod->value) == "notifications/cancelled")) {
					auto const itParameters = ControlRequest.FindMember("params");
					if ((itParameters == ControlRequest.MemberEnd()) || !itParameters->value.IsObject()) {
						evhttp_send_error(pRequest, HTTP_BADREQUEST, nullptr);
						return;
					}

					rapidjson::Value const& Parameters = itParameters->value;
					auto const itRequestID = Parameters.FindMember("requestId");
					if ((itRequestID == Parameters.MemberEnd()) || !(itRequestID->value.IsString() || itRequestID->value.IsNumber())) {
						evhttp_send_error(pRequest, HTTP_BADREQUEST, nullptr);
						return;
					}

					std::string const strCancelledID = SerializeJSONValue(itRequestID->value);
					bool bMatched = false;
					{
						std::scoped_lock QueueGuard(State.m_Mutex);
						for (auto const& pPendingRequest : State.m_deqRequests) {
							if (pPendingRequest && (pPendingRequest->m_strClientID == strClientID) && (pPendingRequest->m_strRequestID == strCancelledID)) {
								pPendingRequest->m_bCancelled = true;
								bMatched = true;
							}
						}
					}

					evhttp_send_reply(pRequest, bMatched ? HTTP_ACCEPTED : HTTP_NOCONTENT, nullptr, nullptr);
					return;
				}
			}
		} catch (...) {
			evhttp_send_error(pRequest, HTTP_BADREQUEST, nullptr);
			return;
		}

		try {
			std::unique_ptr<PendingRequest> pPendingRequest = std::make_unique<PendingRequest>();
			pPendingRequest->m_pRequest = pRequest;
			pPendingRequest->m_strBody = std::move(strBody);
			pPendingRequest->m_strClientID = strClientID;
			pPendingRequest->m_strRequestID = SerializeRequestID(pPendingRequest->m_strBody);
			pPendingRequest->m_bRootAuthenticated = ScopeListContains(strScopeList, "sourcejs.root");
			pPendingRequest->m_bAdministratorAuthenticated = pPendingRequest->m_bRootAuthenticated || ScopeListContains(strScopeList, "sourcejs.admin");
			pPendingRequest->m_bObserveAuthenticated = pPendingRequest->m_bAdministratorAuthenticated || ScopeListContains(strScopeList, "sourcejs.observe");
			pPendingRequest->m_bReadAuthenticated = pPendingRequest->m_bObserveAuthenticated || ScopeListContains(strScopeList, "sourcejs.read");
			pPendingRequest->m_bControlAuthenticated = pPendingRequest->m_bAdministratorAuthenticated || ScopeListContains(strScopeList, "sourcejs.control");
			pPendingRequest->m_bModerateAuthenticated = pPendingRequest->m_bAdministratorAuthenticated || ScopeListContains(strScopeList, "sourcejs.moderate");
			pPendingRequest->m_bNativeAuthenticated = pPendingRequest->m_bRootAuthenticated || ScopeListContains(strScopeList, "sourcejs.native");

			int nAdmissionStatus = HTTP_OK;
			{
				std::scoped_lock QueueGuard(State.m_Mutex);
				if (!State.m_bAccepting) {
					nAdmissionStatus = HTTP_SERVUNAVAIL;
				} else if (State.m_deqRequests.size() >= kMaximumPendingRequests) {
					nAdmissionStatus = kTooManyRequestsStatus;
				} else {
					pPendingRequest->m_Deadline = std::chrono::steady_clock::now() + std::chrono::seconds(kHTTPTimeoutSeconds);
					State.m_deqRequests.push_back(std::move(pPendingRequest));
				}
			}

			if (nAdmissionStatus != HTTP_OK) {
				evhttp_send_error(pRequest, nAdmissionStatus, nullptr);
			}
		} catch (...) {
			evhttp_send_error(pRequest, HTTP_SERVUNAVAIL, nullptr);
		}
	}

	void MCPServer::Impl::SendPendingResponse(evutil_socket_t, const short, void* const pData) {
		std::unique_ptr<PendingResponse> pResponse(static_cast<PendingResponse*>(pData));
		if (!pResponse) {
			return;
		}

		SendHTTPResponse(pResponse->m_pRequest, pResponse->m_nStatusCode, pResponse->m_strBody);
	}

	bool MCPServer::Impl::Start(std::string const& strBindAddress, const std::uint16_t unPort, const bool bPublic) {
		using fnFreeEventBase = void(*)(event_base* pEventBase);
		using fnFreeHTTP = void(*)(evhttp* pHTTP);
		constexpr std::size_t kMaximumHTTPHeaderBytes = 16 * 1024;

		bool bAlreadyEnabled = false;
		{
			std::scoped_lock LifecycleGuard(m_Mutex);
			bAlreadyEnabled = m_bEnabled;
		}

		if (bAlreadyEnabled) {
			SetError("MCP server is already enabled.");
			return false;
		}

		if (strBindAddress.empty() || (unPort == 0)) {
			SetError("MCP server requires a valid bind address and port.");
			return false;
		}

		if (bPublic && !HasAuthentication()) {
			SetError("MCP public mode requires a configured authentication credential.");
			return false;
		}

		if (GetLibeventThreadInitializationStatus() != 0) {
			SetError("MCP libevent thread initialization failed.");
			return false;
		}

#if defined(_WIN32)
		SocketInitialization SocketInitializationValue {};
		if (!SocketInitializationValue.IsReady()) {
			SetError("MCP Winsock initialization failed.");
			return false;
		}
#endif

		std::unique_ptr<event_base, fnFreeEventBase> pEventBase(event_base_new(), event_base_free);
		if (!pEventBase) {
			SetError("MCP event base allocation failed.");
			return false;
		}

		std::unique_ptr<evhttp, fnFreeHTTP> pHTTP(evhttp_new(pEventBase.get()), evhttp_free);
		if (!pHTTP) {
			SetError("MCP HTTP allocation failed.");
			return false;
		}

		evhttp_set_allowed_methods(pHTTP.get(), EVHTTP_REQ_POST | EVHTTP_REQ_GET);
		evhttp_set_max_headers_size(pHTTP.get(), kMaximumHTTPHeaderBytes);
		evhttp_set_max_body_size(pHTTP.get(), kMaximumBodyBytes);
		evhttp_set_max_connections(pHTTP.get(), kMaximumHTTPConnections);
		evhttp_set_timeout(pHTTP.get(), kHTTPTimeoutSeconds);
		evhttp_set_gencb(pHTTP.get(), HandleHTTP, this);
		if (evhttp_bind_socket(pHTTP.get(), strBindAddress.c_str(), unPort) != 0) {
			SetError("MCP HTTP bind failed.");
			return false;
		}

		std::string strPublishedAddress = strBindAddress;
		std::string strEventTopic = "server.started";
		std::string strEventSource = "mcp";
		std::string strEventPayload = "{\"bind\":" + SerializeJSONString(strBindAddress) + ",\"port\":" + std::to_string(unPort) + "}";
		try {
			// Requests can arrive immediately after dispatch starts, so publish state before they can acquire the lock.
			std::scoped_lock LifecycleGuard(m_Mutex);
			if (m_bEnabled || m_Thread.joinable()) {
				m_strLastError = "MCP server is already enabled.";
				return false;
			}

			m_Thread = std::thread([pBase = pEventBase.get()]() {
				event_base_dispatch(pBase);
			});
			m_pBase = pEventBase.release();
			m_pHTTP = pHTTP.release();
			m_strBindAddress = std::move(strPublishedAddress);
			m_unPort = unPort;
			m_bPublic = bPublic;
			m_bEnabled = true;
			m_bAccepting = true;
			m_strLastError.clear();
		} catch (...) {
			SetError("MCP HTTP thread creation failed.");
			return false;
		}
#if defined(_WIN32)
		SocketInitializationValue.Keep();
#endif

		RecordEvent(std::move(strEventTopic), std::move(strEventSource), std::move(strEventPayload));

		return true;
	}

	void MCPServer::Impl::Stop(const unsigned int unGraceSeconds) noexcept try {
		struct ShutdownCallbacks {
			static void DrainPendingRequests(Impl& State, const bool bReply) noexcept try {
				constexpr int kCancelledStatus = 499;

				for (;;) {
					std::unique_ptr<PendingRequest> pRequest {};
					{
						std::scoped_lock QueueGuard(State.m_Mutex);
						if (State.m_deqRequests.empty()) {
							return;
						}

						pRequest = std::move(State.m_deqRequests.front());
						State.m_deqRequests.pop_front();
					}

					if (!pRequest || !pRequest->m_pRequest) {
						continue;
					}

					try {
						char const* const pszPrincipal = pRequest->m_bRootAuthenticated ? "root" : (pRequest->m_bAdministratorAuthenticated ? "admin" : "local");
						State.RecordAudit("cancelled:server_stopping", pszPrincipal, HashAuditInput(pRequest->m_strBody), kCancelledStatus, 0, "server_stopping");
					} catch (...) {
					}

					if (!evhttp_request_get_connection(pRequest->m_pRequest)) {
						evhttp_request_free(pRequest->m_pRequest);
					} else if (bReply) {
						evhttp_send_error(pRequest->m_pRequest, HTTP_SERVUNAVAIL, nullptr);
					}
				}
			} catch (...) {
			}

			static void Finish(evutil_socket_t, const short, void* const pData) noexcept try {
				constexpr long kFlushDelayMicroseconds = 1000;

				if (!pData) {
					return;
				}

				Impl& State = *static_cast<Impl*>(pData);
				DrainPendingRequests(State, true);

				bool bHasEventStream = false;
				{
					std::scoped_lock StreamGuard(State.m_Mutex);
					bHasEventStream = State.m_pEventStream != nullptr;
				}

				if (bHasEventStream) {
					CloseEventStream(-1, 0, &State);
					return;
				}

				timeval const Timeout { 0, kFlushDelayMicroseconds };
				if (event_base_loopexit(State.m_pBase, &Timeout) != 0) {
					event_base_loopbreak(State.m_pBase);
				}
			} catch (...) {
				if (pData) {
					Impl& State = *static_cast<Impl*>(pData);
					event_base_loopbreak(State.m_pBase);
				}
			}
		};

		event_base* pEventBase = nullptr;
		evhttp* pHTTP = nullptr;
		bool bWasEnabled = false;
		{
			std::scoped_lock LifecycleGuard(m_Mutex);
			pEventBase = m_pBase;
			pHTTP = m_pHTTP;
			bWasEnabled = m_bEnabled;
			m_bAccepting = false;
		}

		if (bWasEnabled) {
			try {
				RecordEvent("server.shutting_down", "mcp", "{\"grace_seconds\":" + std::to_string(unGraceSeconds) + "}");
			} catch (...) {
			}
		}

		if (pEventBase) {
			std::chrono::steady_clock::time_point const Deadline = std::chrono::steady_clock::now() + std::chrono::seconds(unGraceSeconds);
			while ((unGraceSeconds != 0) && (std::chrono::steady_clock::now() < Deadline)) {
				std::unique_ptr<PendingRequest> pRequest {};
				{
					std::scoped_lock QueueGuard(m_Mutex);
					if (m_deqRequests.empty()) {
						break;
					}

					pRequest = std::move(m_deqRequests.front());
					m_deqRequests.pop_front();
				}

				ProcessRequest(std::move(pRequest));
			}

			timeval const Timeout {};
			if ((event_base_once(pEventBase, -1, EV_TIMEOUT, ShutdownCallbacks::Finish, this, &Timeout) != 0)
				&& (event_base_loopexit(pEventBase, nullptr) != 0)) {
				event_base_loopbreak(pEventBase);
			}

			if (m_Thread.joinable()) {
				m_Thread.join();
			}

			ShutdownCallbacks::DrainPendingRequests(*this, false);
		}

		{
			std::scoped_lock LifecycleGuard(m_Mutex);
			m_pHTTP = nullptr;
			m_pBase = nullptr;
			m_pEventStream = nullptr;
			m_pEventStreamConnection = nullptr;
			m_bEnabled = false;
			m_bDeferredStopRequested = false;
			m_bPublic = false;
			m_bResourceSubscriptions = false;
			m_deqSSEEvents.clear();
			m_bPauseDeadlineActive = false;
			m_PauseDeadline = std::chrono::steady_clock::time_point {};
			m_bMapChangeScheduled = false;
			m_MapChangeDeadline = std::chrono::steady_clock::time_point {};
			m_strPendingMap.clear();
			m_strPendingLandmark.clear();
			m_unPort = 0;
			m_strBindAddress.clear();
		}

		if (pHTTP) {
			evhttp_free(pHTTP);
		}

		if (pEventBase) {
			event_base_free(pEventBase);
#if defined(_WIN32)
			WSACleanup();
#endif
		}
	} catch (...) {
		try {
			SetError("MCP HTTP shutdown failed.");
		} catch (...) {
		}
	}

	std::string MCPServer::Impl::BuildStatusText() const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		auto MakeStringValue = [&Allocator](std::string const& strValue) -> rapidjson::Value {
			if (strValue.size() > std::numeric_limits<rapidjson::SizeType>::max()) {
				throw std::length_error("MCP JSON string exceeds the supported size.");
			}

			return rapidjson::Value(strValue.data(), static_cast<rapidjson::SizeType>(strValue.size()), Allocator);
		};
		{
			std::scoped_lock StatusGuard(m_Mutex);
			const bool bHasBearer = !m_strBearerToken.empty();
			const bool bHasJWT = !m_strJWTSecret.empty();
			char const* const pszAuthenticationMode = bHasBearer ? (bHasJWT ? "bearer+jwt" : "bearer") : (bHasJWT ? "jwt" : "none");
			Result.AddMember("enabled", m_bEnabled, Allocator);
			Result.AddMember("public", m_bPublic, Allocator);
			Result.AddMember("authentication", rapidjson::StringRef(pszAuthenticationMode), Allocator);
			Result.AddMember("runtime_enabled", m_bRuntimeAllowed, Allocator);
			Result.AddMember("native_enabled", m_bNativeAllowed, Allocator);
			Result.AddMember("sourcejs_permissions_enabled", m_bRequireSourceJSPermissions, Allocator);

			rapidjson::Value EventRetention(rapidjson::kObjectType);
			EventRetention.AddMember("default", m_unEventRetentionDefault, Allocator);
			EventRetention.AddMember("player", m_unEventRetentionPlayer, Allocator);
			EventRetention.AddMember("entity", m_unEventRetentionEntity, Allocator);
			EventRetention.AddMember("plugin", m_unEventRetentionPlugin, Allocator);
			EventRetention.AddMember("extension", m_unEventRetentionExtension, Allocator);
			Result.AddMember("event_retention", EventRetention, Allocator);

			rapidjson::Value EventDelivery(rapidjson::kObjectType);
			EventDelivery.AddMember("sample_rate", m_unEventSampleRate, Allocator);
			EventDelivery.AddMember("debounce_ms", m_unEventDebounceMilliseconds, Allocator);
			Result.AddMember("event_delivery", EventDelivery, Allocator);

			rapidjson::Value RateLimit(rapidjson::kObjectType);
			RateLimit.AddMember("requests", m_unRateLimitRequests, Allocator);
			RateLimit.AddMember("window_seconds", m_unRateLimitWindowSeconds, Allocator);
			Result.AddMember("rate_limit", RateLimit, Allocator);

			Result.AddMember("response_limit_bytes", m_unMaximumResponseBytes, Allocator);
			Result.AddMember("last_error", MakeStringValue(m_strLastError), Allocator);
			Result.AddMember("transport", rapidjson::StringRef("streamable-http"), Allocator);
			Result.AddMember("protocol_version", rapidjson::StringRef(kProtocolVersion), Allocator);
			Result.AddMember("bind", MakeStringValue(m_strBindAddress), Allocator);
			Result.AddMember("port", m_unPort, Allocator);
			Result.AddMember("queue_depth", m_deqRequests.size(), Allocator);

			std::size_t unActiveOperations = 0;
			for (auto const& Record : m_deqOperations) {
				if (Record.m_strState == "running") {
					++unActiveOperations;
				}
			}

			Result.AddMember("active_operations", unActiveOperations, Allocator);
			Result.AddMember("server_generation", m_unServerGeneration, Allocator);
			Result.AddMember("map_generation", m_unMapGeneration, Allocator);
			std::string const strEndpoint = "http://" + m_strBindAddress + ":" + std::to_string(m_unPort) + kMCPEndpoint;
			Result.AddMember("endpoint", MakeStringValue(strEndpoint), Allocator);
		}

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildSourceJSStatusText() const {
		return "{\"version\":\"" SOURCEJS_VERSION "\",\"platform\":\"" SOURCEJS_TARGET_PLATFORM "\",\"arch\":\"" SOURCEJS_TARGET_ARCH "\",\"sdk\":\"" SOURCEJS_SDK_BRANCH "\",\"runtime\":\"V8\",\"loaded\":"
			+ std::string(g_Application.IsLoaded() ? "true" : "false") + "}";
	}

	std::string MCPServer::Impl::BuildVersionText() const {
		return "{\"version\":\"" SOURCEJS_VERSION "\",\"platform\":\"" SOURCEJS_TARGET_PLATFORM "\",\"arch\":\"" SOURCEJS_TARGET_ARCH "\",\"sdk\":\"" SOURCEJS_SDK_BRANCH "\",\"runtime\":\"V8\"}";
	}

	std::string MCPServer::Impl::BuildModuleListText(const std::size_t unLimit, const std::size_t unCursor) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Modules(rapidjson::kArrayType);
		std::vector<std::string> const& vecModules = g_Application.GetModuleRegistry().GetNativeModules();
		std::size_t unIndex = std::min(unCursor, vecModules.size());
		for (; (unIndex < vecModules.size()) && (Modules.Size() < unLimit); ++unIndex) {
			Modules.PushBack(rapidjson::Value(vecModules[unIndex].c_str(), Allocator), Allocator);
		}

		rapidjson::Value NextCursor {};
		if (unIndex < vecModules.size()) {
			NextCursor.SetUint64(unIndex);
		}

		Result.AddMember("modules", Modules, Allocator);
		Result.AddMember("next_cursor", NextCursor, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildCommandListText(const std::size_t unLimit, const std::size_t unCursor) const {
		constexpr std::array<char const*, 9> kCommands { "version", "profiler", "extensions", "selfcheck", "auth", "modules", "plugins", "minifastdl", "mcp" };

		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Commands(rapidjson::kArrayType);
		std::size_t unIndex = std::min(unCursor, kCommands.size());
		for (; (unIndex < kCommands.size()) && (Commands.Size() < unLimit); ++unIndex) {
			Commands.PushBack(rapidjson::Value(kCommands[unIndex], Allocator), Allocator);
		}

		rapidjson::Value NextCursor {};
		if (unIndex < kCommands.size()) {
			NextCursor.SetUint64(unIndex);
		}

		Result.AddMember("commands", Commands, Allocator);
		Result.AddMember("next_cursor", NextCursor, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildPlayerListText(const std::size_t unLimit, const std::size_t unCursor) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Players(rapidjson::kArrayType);

		CGlobalVars const* const pGlobalVariables = m_pEngineInterfaces ? m_pEngineInterfaces->GetGlobalVariables() : nullptr;
		IPlayerInfoManager* const pPlayerInformationManager = m_pEngineInterfaces ? m_pEngineInterfaces->GetPlayerInformationManager() : nullptr;
		std::size_t unNextCursor = 0;
		bool bHasNextPage = false;
		if (pGlobalVariables && pPlayerInformationManager) {
			for (int nClientIndex = 1; nClientIndex <= pGlobalVariables->maxClients; ++nClientIndex) {
				edict_t* const pEdict = m_pEngineInterfaces->GetEdict(nClientIndex);
				IPlayerInfo* const pPlayer = pEdict ? pPlayerInformationManager->GetPlayerInfo(pEdict) : nullptr;
				if (!pPlayer || !pPlayer->IsConnected()) {
					continue;
				}

				if (unNextCursor < unCursor) {
					++unNextCursor;
					continue;
				}

				if (Players.Size() >= unLimit) {
					bHasNextPage = true;
					break;
				}

				rapidjson::Value Player(rapidjson::kObjectType);
				Player.AddMember("entity_index", nClientIndex, Allocator);
				Player.AddMember("serial", static_cast<unsigned int>(static_cast<unsigned short>(pEdict->m_NetworkSerialNumber)), Allocator);
				Player.AddMember("user_id", pPlayer->GetUserID(), Allocator);
				char const* const pszPlayerName = pPlayer->GetName();
				Player.AddMember("name", rapidjson::Value(pszPlayerName ? pszPlayerName : "", Allocator), Allocator);
				char const* const pszNetworkID = pPlayer->GetNetworkIDString();
				Player.AddMember("network_id", rapidjson::Value(pszNetworkID ? pszNetworkID : "", Allocator), Allocator);
				Player.AddMember("team", pPlayer->GetTeamIndex(), Allocator);
				Player.AddMember("fake_client", pPlayer->IsFakeClient(), Allocator);
				Player.AddMember("dead", pPlayer->IsDead(), Allocator);
				Player.AddMember("health", pPlayer->GetHealth(), Allocator);
				Player.AddMember("max_health", pPlayer->GetMaxHealth(), Allocator);
				Players.PushBack(Player, Allocator);
				++unNextCursor;
			}
		}

		rapidjson::Value NextCursor {};
		if (bHasNextPage) {
			NextCursor.SetUint64(unNextCursor);
		}

		Result.AddMember("players", Players, Allocator);
		Result.AddMember("next_cursor", NextCursor, Allocator);
		{
			std::scoped_lock GenerationGuard(m_Mutex);
			Result.AddMember("server_generation", m_unServerGeneration, Allocator);
			Result.AddMember("map_generation", m_unMapGeneration, Allocator);
		}

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildEntityListText(const std::size_t unLimit, const std::size_t unCursor) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Entities(rapidjson::kArrayType);

		CGlobalVars const* const pGlobalVariables = m_pEngineInterfaces ? m_pEngineInterfaces->GetGlobalVariables() : nullptr;
		std::size_t unNextCursor = 0;
		bool bHasNextPage = false;
		if (pGlobalVariables) {
			for (int nEntityIndex = 0; nEntityIndex < pGlobalVariables->maxEntities; ++nEntityIndex) {
				edict_t* const pEdict = m_pEngineInterfaces->GetEdict(nEntityIndex);
				if (!pEdict || pEdict->IsFree()) {
					continue;
				}

				if (unNextCursor < unCursor) {
					++unNextCursor;
					continue;
				}

				if (Entities.Size() >= unLimit) {
					bHasNextPage = true;
					break;
				}

				rapidjson::Value Entity(rapidjson::kObjectType);
				Entity.AddMember("entity_index", nEntityIndex, Allocator);
				Entity.AddMember("serial", static_cast<unsigned int>(static_cast<unsigned short>(pEdict->m_NetworkSerialNumber)), Allocator);
				char const* const pszClassName = pEdict->m_pNetworkable ? pEdict->GetClassName() : nullptr;
				Entity.AddMember("classname", rapidjson::Value(pszClassName ? pszClassName : "", Allocator), Allocator);
				Entities.PushBack(Entity, Allocator);
				++unNextCursor;
			}
		}

		rapidjson::Value NextCursor {};
		if (bHasNextPage) {
			NextCursor.SetUint64(unNextCursor);
		}

		Result.AddMember("entities", Entities, Allocator);
		Result.AddMember("next_cursor", NextCursor, Allocator);
		{
			std::scoped_lock GenerationGuard(m_Mutex);
			Result.AddMember("server_generation", m_unServerGeneration, Allocator);
			Result.AddMember("map_generation", m_unMapGeneration, Allocator);
		}

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildEntityFindText(std::string const& strClassName, std::string const& strFilter, const std::size_t unLimit) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Entities(rapidjson::kArrayType);

		CGlobalVars const* const pGlobalVariables = m_pEngineInterfaces ? m_pEngineInterfaces->GetGlobalVariables() : nullptr;
		if (pGlobalVariables) {
			for (int nEntityIndex = 0; (nEntityIndex < pGlobalVariables->maxEntities) && (Entities.Size() < unLimit); ++nEntityIndex) {
				edict_t* const pEdict = m_pEngineInterfaces->GetEdict(nEntityIndex);
				if (!pEdict || pEdict->IsFree() || !pEdict->m_pNetworkable) {
					continue;
				}

				char const* const pszClassName = pEdict->GetClassName();
				std::string_view const strvCurrentClassName = pszClassName ? std::string_view(pszClassName) : std::string_view {};
				if ((!strClassName.empty() && (strvCurrentClassName != strClassName))
					|| (!strFilter.empty() && (strvCurrentClassName.find(strFilter) == std::string_view::npos))) {
					continue;
				}

				rapidjson::Value Entity(rapidjson::kObjectType);
				Entity.AddMember("entity_index", nEntityIndex, Allocator);
				Entity.AddMember("serial", static_cast<unsigned int>(static_cast<unsigned short>(pEdict->m_NetworkSerialNumber)), Allocator);
				Entity.AddMember("classname", rapidjson::Value(pszClassName ? pszClassName : "", Allocator), Allocator);
				Entities.PushBack(Entity, Allocator);
			}
		}

		Result.AddMember("entities", Entities, Allocator);
		{
			std::scoped_lock GenerationGuard(m_Mutex);
			Result.AddMember("server_generation", m_unServerGeneration, Allocator);
			Result.AddMember("map_generation", m_unMapGeneration, Allocator);
		}

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildPlayerText(const int nEntityIndex, const unsigned int unExpectedSerial) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();

		CGlobalVars const* const pGlobalVariables = m_pEngineInterfaces ? m_pEngineInterfaces->GetGlobalVariables() : nullptr;
		IPlayerInfoManager* const pPlayerInformationManager = m_pEngineInterfaces ? m_pEngineInterfaces->GetPlayerInformationManager() : nullptr;
		edict_t* const pEdict = m_pEngineInterfaces ? m_pEngineInterfaces->GetEdict(nEntityIndex) : nullptr;
		const unsigned int unCurrentSerial = pEdict ? static_cast<unsigned int>(static_cast<unsigned short>(pEdict->m_NetworkSerialNumber)) : 0;
		const bool bCurrentReference = pGlobalVariables && pPlayerInformationManager && pEdict && !pEdict->IsFree()
			&& ((unExpectedSerial == 0) || (unExpectedSerial == unCurrentSerial));
		IPlayerInfo* const pPlayer = bCurrentReference ? pPlayerInformationManager->GetPlayerInfo(pEdict) : nullptr;
		const bool bFound = pPlayer && pPlayer->IsConnected();
		Result.AddMember("found", bFound, Allocator);
		Result.AddMember("entity_index", nEntityIndex, Allocator);
		Result.AddMember("serial", unCurrentSerial, Allocator);

		if (!bFound) {
			return SerializeJSON(Result);
		}

		Result.AddMember("user_id", pPlayer->GetUserID(), Allocator);
		char const* const pszPlayerName = pPlayer->GetName();
		Result.AddMember("name", rapidjson::Value(pszPlayerName ? pszPlayerName : "", Allocator), Allocator);
		char const* const pszNetworkID = pPlayer->GetNetworkIDString();
		Result.AddMember("network_id", rapidjson::Value(pszNetworkID ? pszNetworkID : "", Allocator), Allocator);
		Result.AddMember("team", pPlayer->GetTeamIndex(), Allocator);
		Result.AddMember("fake_client", pPlayer->IsFakeClient(), Allocator);
		Result.AddMember("dead", pPlayer->IsDead(), Allocator);
		Result.AddMember("health", pPlayer->GetHealth(), Allocator);
		Result.AddMember("max_health", pPlayer->GetMaxHealth(), Allocator);
		{
			std::scoped_lock GenerationGuard(m_Mutex);
			Result.AddMember("server_generation", m_unServerGeneration, Allocator);
			Result.AddMember("map_generation", m_unMapGeneration, Allocator);
		}

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildEntityText(const int nEntityIndex, const unsigned int unExpectedSerial) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		Result.AddMember("entity_index", nEntityIndex, Allocator);
		{
			std::scoped_lock GenerationGuard(m_Mutex);
			Result.AddMember("server_generation", m_unServerGeneration, Allocator);
			Result.AddMember("map_generation", m_unMapGeneration, Allocator);
		}

		CGlobalVars const* const pGlobalVariables = m_pEngineInterfaces ? m_pEngineInterfaces->GetGlobalVariables() : nullptr;
		edict_t* const pEdict = m_pEngineInterfaces ? m_pEngineInterfaces->GetEdict(nEntityIndex) : nullptr;
		if (!pGlobalVariables || !pEdict || pEdict->IsFree()) {
			Result.AddMember("found", false, Allocator);
			Result.AddMember("stale", false, Allocator);
			return SerializeJSON(Result);
		}

		const unsigned int unSerial = static_cast<unsigned int>(static_cast<unsigned short>(pEdict->m_NetworkSerialNumber));
		const bool bStale = (unExpectedSerial != 0) && (unExpectedSerial != unSerial);
		Result.AddMember("serial", unSerial, Allocator);
		Result.AddMember("found", !bStale, Allocator);
		Result.AddMember("stale", bStale, Allocator);

		if (!bStale) {
			char const* const pszClassName = pEdict->m_pNetworkable ? pEdict->GetClassName() : nullptr;
			Result.AddMember("classname", rapidjson::Value(pszClassName ? pszClassName : "", Allocator), Allocator);
		}

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildEntityDetailsText(const int nEntityIndex, const unsigned int unExpectedSerial) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		Result.AddMember("entity_index", nEntityIndex, Allocator);
		{
			std::scoped_lock GenerationGuard(m_Mutex);
			Result.AddMember("server_generation", m_unServerGeneration, Allocator);
			Result.AddMember("map_generation", m_unMapGeneration, Allocator);
		}

		CGlobalVars const* const pGlobalVariables = m_pEngineInterfaces ? m_pEngineInterfaces->GetGlobalVariables() : nullptr;
		edict_t* const pEdict = m_pEngineInterfaces ? m_pEngineInterfaces->GetEdict(nEntityIndex) : nullptr;
		if (!pGlobalVariables || !pEdict || pEdict->IsFree()) {
			Result.AddMember("found", false, Allocator);
			Result.AddMember("stale", false, Allocator);
			return SerializeJSON(Result);
		}

		const unsigned int unSerial = static_cast<unsigned int>(static_cast<unsigned short>(pEdict->m_NetworkSerialNumber));
		Result.AddMember("serial", unSerial, Allocator);
		if ((unExpectedSerial != 0) && (unExpectedSerial != unSerial)) {
			Result.AddMember("found", false, Allocator);
			Result.AddMember("stale", true, Allocator);
			return SerializeJSON(Result);
		}

		Result.AddMember("found", true, Allocator);
		auto ReadDetails = [nEntityIndex](rapidjson::Document& DetailsOut) {
			constexpr int kArgumentCount = 1;

			V8Runtime& Runtime = g_Application.GetRuntime();
			if (!Runtime.IsInitialized()) {
				return false;
			}

			v8::Isolate* const pIsolate = Runtime.GetIsolate();
			if (!pIsolate) {
				return false;
			}

			v8::Local<v8::Context> const LocalContext = Runtime.GetContext(pIsolate);
			if (LocalContext.IsEmpty()) {
				return false;
			}

			v8::Isolate::Scope IsolateScope(pIsolate);
			v8::HandleScope HandleScope(pIsolate);
			v8::Context::Scope ContextScope(LocalContext);
			v8::TryCatch Failure(pIsolate);
			v8::Local<v8::Value> LocalModule {};
			if (!Runtime.RequirePackageModule("entities", LocalModule) || LocalModule.IsEmpty() || !LocalModule->IsObject()) {
				return false;
			}

			v8::Local<v8::Object> const LocalExports = LocalModule.As<v8::Object>();
			v8::Local<v8::String> LocalEntityName {};
			v8::Local<v8::String> LocalDetailsName {};
			v8::Local<v8::Value> LocalEntityFunction {};
			v8::Local<v8::Value> LocalDetailsFunction {};
			if (!v8::String::NewFromUtf8(pIsolate, "Entity", v8::NewStringType::kNormal).ToLocal(&LocalEntityName)
				|| !v8::String::NewFromUtf8(pIsolate, "GetEntityDynamicAttributes", v8::NewStringType::kNormal).ToLocal(&LocalDetailsName)
				|| !LocalExports->Get(LocalContext, LocalEntityName).ToLocal(&LocalEntityFunction) || !LocalEntityFunction->IsFunction()
				|| !LocalExports->Get(LocalContext, LocalDetailsName).ToLocal(&LocalDetailsFunction) || !LocalDetailsFunction->IsFunction()) {
				return false;
			}

			v8::Local<v8::Value> arrEntityArguments[kArgumentCount] { v8::Integer::New(pIsolate, nEntityIndex) };
			v8::Local<v8::Value> LocalEntity {};
			if (!LocalEntityFunction.As<v8::Function>()->Call(LocalContext, LocalExports, kArgumentCount, arrEntityArguments).ToLocal(&LocalEntity)
				|| LocalEntity.IsEmpty() || LocalEntity->IsNull()) {
				return false;
			}

			v8::Local<v8::Value> LocalDetails {};
			v8::Local<v8::String> LocalJSON {};
			if (!LocalDetailsFunction.As<v8::Function>()->Call(LocalContext, LocalExports, kArgumentCount, &LocalEntity).ToLocal(&LocalDetails)
				|| !v8::JSON::Stringify(LocalContext, LocalDetails).ToLocal(&LocalJSON) || Failure.HasCaught()) {
				return false;
			}

			v8::String::Utf8Value JSONText(pIsolate, LocalJSON);
			if (!*JSONText || DetailsOut.Parse(*JSONText, static_cast<std::size_t>(JSONText.length())).HasParseError()) {
				return false;
			}

			return DetailsOut.IsObject();
		};

		rapidjson::Document Details {};
		const bool bDetailsAvailable = ReadDetails(Details);
		Result.AddMember("details_available", bDetailsAvailable, Allocator);

		if (bDetailsAvailable) {
			rapidjson::Value DetailsValue {};
			DetailsValue.CopyFrom(Details, Allocator);
			Result.AddMember("details", DetailsValue, Allocator);
		}

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildRuntimeInspectText(std::string const& strModule, std::string const& strExport) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		Result.AddMember("module", rapidjson::Value(strModule.c_str(), Allocator), Allocator);
		Result.AddMember("export", rapidjson::Value(strExport.c_str(), Allocator), Allocator);
		Result.AddMember("found", false, Allocator);

		auto BuildMissingResult = [&Result, &Allocator](char const* const pszType) -> std::string {
			Result.AddMember("type", rapidjson::StringRef(pszType), Allocator);

			return SerializeJSON(Result);
		};

		V8Runtime& Runtime = g_Application.GetRuntime();
		if (!Runtime.IsInitialized()) {
			return BuildMissingResult("runtime-uninitialized");
		}

		v8::Isolate* const pIsolate = Runtime.GetIsolate();
		if (!pIsolate) {
			return BuildMissingResult("runtime-unavailable");
		}

		v8::Local<v8::Context> const LocalContext = Runtime.GetContext(pIsolate);
		if (LocalContext.IsEmpty()) {
			return BuildMissingResult("runtime-unavailable");
		}

		v8::Isolate::Scope IsolateScope(pIsolate);
		v8::HandleScope HandleScope(pIsolate);
		v8::Context::Scope ContextScope(LocalContext);
		v8::TryCatch Failure(pIsolate);
		v8::Local<v8::Value> LocalModule {};
		if (!Runtime.RequirePackageModule(strModule, LocalModule) || LocalModule.IsEmpty()) {
			return BuildMissingResult("module-not-found");
		}

		v8::Local<v8::Value> LocalTarget = LocalModule;
		if (!strExport.empty()) {
			if (!LocalModule->IsObject()) {
				return BuildMissingResult("export-unavailable");
			}

			v8::Local<v8::Object> const LocalExports = LocalModule.As<v8::Object>();
			v8::Local<v8::String> LocalExportName {};
			if (!v8::String::NewFromUtf8(pIsolate, strExport.c_str(), v8::NewStringType::kNormal).ToLocal(&LocalExportName)
				|| !LocalExports->Get(LocalContext, LocalExportName).ToLocal(&LocalTarget) || LocalTarget.IsEmpty()) {
				return BuildMissingResult("export-not-found");
			}

			if (LocalTarget->IsUndefined() && !LocalExports->Has(LocalContext, LocalExportName).FromMaybe(false)) {
				return BuildMissingResult("export-not-found");
			}
		}

		auto GetTypeName = [](v8::Local<v8::Value> const LocalValue) -> char const* {
			if (LocalValue->IsFunction()) {
				return "function";
			}

			if (LocalValue->IsObject()) {
				return "object";
			}

			if (LocalValue->IsString()) {
				return "string";
			}

			if (LocalValue->IsNumber()) {
				return "number";
			}

			if (LocalValue->IsBoolean()) {
				return "boolean";
			}

			if (LocalValue->IsNull()) {
				return "null";
			}

			return "value";
		};

		Result["found"].SetBool(true);
		Result.AddMember("type", rapidjson::StringRef(GetTypeName(LocalTarget)), Allocator);
		v8::Local<v8::String> LocalJSON {};
		if (!v8::JSON::Stringify(LocalContext, LocalTarget).ToLocal(&LocalJSON) || Failure.HasCaught()) {
			return SerializeJSON(Result);
		}

		v8::String::Utf8Value JSONText(pIsolate, LocalJSON);
		rapidjson::Document ValueDocument {};
		if (!*JSONText || ValueDocument.Parse(*JSONText, static_cast<std::size_t>(JSONText.length())).HasParseError()) {
			return SerializeJSON(Result);
		}

		rapidjson::Value ValueCopy {};
		ValueCopy.CopyFrom(ValueDocument, Allocator);
		Result.AddMember("value", ValueCopy, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildPlayerFindText(std::string const& strQuery) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Players(rapidjson::kArrayType);

		CGlobalVars const* const pGlobalVariables = m_pEngineInterfaces ? m_pEngineInterfaces->GetGlobalVariables() : nullptr;
		IPlayerInfoManager* const pPlayerInformationManager = m_pEngineInterfaces ? m_pEngineInterfaces->GetPlayerInformationManager() : nullptr;
		if (pGlobalVariables && pPlayerInformationManager) {
			for (int nClientIndex = 1; nClientIndex <= pGlobalVariables->maxClients; ++nClientIndex) {
				edict_t* const pEdict = m_pEngineInterfaces->GetEdict(nClientIndex);
				if (!pEdict || pEdict->IsFree()) {
					continue;
				}

				IPlayerInfo* const pPlayer = pPlayerInformationManager->GetPlayerInfo(pEdict);
				if (!pPlayer || !pPlayer->IsConnected()) {
					continue;
				}

				char const* const pszPlayerName = pPlayer->GetName();
				if (!pszPlayerName || (std::string_view(pszPlayerName).find(strQuery) == std::string_view::npos)) {
					continue;
				}

				rapidjson::Value Player(rapidjson::kObjectType);
				Player.AddMember("entity_index", nClientIndex, Allocator);
				Player.AddMember("serial", static_cast<unsigned int>(static_cast<unsigned short>(pEdict->m_NetworkSerialNumber)), Allocator);
				Player.AddMember("user_id", pPlayer->GetUserID(), Allocator);
				Player.AddMember("name", rapidjson::Value(pszPlayerName, Allocator), Allocator);
				char const* const pszNetworkID = pPlayer->GetNetworkIDString();
				Player.AddMember("network_id", rapidjson::Value(pszNetworkID ? pszNetworkID : "", Allocator), Allocator);
				Players.PushBack(Player, Allocator);
			}
		}

		Result.AddMember("players", Players, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildEventCatalogText() const {
		return "{\"topics\":["
			"\"server.started\",\"server.shutting_down\",\"server.stopped\",\"server.error\","
			"\"map.pre_change\",\"map.changed\",\"map.cycle_changed\",\"round.started\",\"round.ended\","
			"\"player.connected\",\"player.authorized\",\"player.active\",\"player.spawned\",\"player.team_changed\",\"player.name_changed\","
			"\"player.disconnected\",\"player.kicked\",\"player.banned\",\"player.voice_changed\",\"player.chat_restricted\","
			"\"entity.created\",\"entity.spawned\",\"entity.removed\",\"entity.property_changed\",\"entity.input_fired\",\"entity.output_fired\","
			"\"plugin.loading\",\"plugin.loaded\",\"plugin.unloading\",\"plugin.unloaded\",\"plugin.load_failed\",\"plugin.disabled_changed\","
			"\"extension.loading\",\"extension.loaded\",\"extension.unloading\",\"extension.unloaded\",\"extension.load_failed\",\"extension.cleanup_pending\","
			"\"sourcejs.module_loaded\",\"sourcejs.javascript_exception\",\"sourcejs.cvar_changed\",\"sourcejs.permission_changed\","
			"\"profiler.started\",\"profiler.stopped\",\"profiler.exported\",\"operation.started\",\"operation.progress\","
			"\"operation.completed\",\"operation.failed\",\"operation.cancelled\",\"policy.denied\",\"audit.recorded\"]}";
	}

	std::string MCPServer::Impl::BuildEventRecentText(const std::size_t unLimit, const std::size_t unCursor, std::string const& strTopic, std::string const& strFilter, const std::uint64_t unFrom, const std::uint64_t unTo) const {
		std::vector<EventRecord> vecPage {};
		std::size_t unNextCursor = 0;
		bool bHasNextPage = false;
		{
			std::scoped_lock EventGuard(m_Mutex);
			unNextCursor = std::min(unCursor, m_deqEvents.size());
			vecPage.reserve(std::min(unLimit, m_deqEvents.size() - unNextCursor));
			for (; (unNextCursor < m_deqEvents.size()) && (vecPage.size() < unLimit); ++unNextCursor) {
				EventRecord const& Record = m_deqEvents[unNextCursor];
				if ((!strTopic.empty() && (strTopic != Record.m_strTopic))
					|| ((unFrom > 0) && (Record.m_unTimestamp < unFrom))
					|| ((unTo > 0) && (Record.m_unTimestamp > unTo))) {
					continue;
				}

				if (!strFilter.empty() && (Record.m_strTopic.find(strFilter) == std::string::npos)
					&& (Record.m_strSource.find(strFilter) == std::string::npos) && (Record.m_strPayload.find(strFilter) == std::string::npos)) {
					continue;
				}

				vecPage.push_back(Record);
			}

			bHasNextPage = unNextCursor < m_deqEvents.size();
		}

		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Events(rapidjson::kArrayType);
		for (auto const& Record : vecPage) {
			rapidjson::Value Event(rapidjson::kObjectType);
			Event.AddMember("event_id", Record.m_unID, Allocator);
			Event.AddMember("timestamp_ms", Record.m_unTimestamp, Allocator);
			Event.AddMember("server_generation", Record.m_unServerGeneration, Allocator);
			Event.AddMember("map_generation", Record.m_unMapGeneration, Allocator);
			Event.AddMember("topic", rapidjson::Value(Record.m_strTopic.c_str(), Allocator), Allocator);
			Event.AddMember("source", rapidjson::Value(Record.m_strSource.c_str(), Allocator), Allocator);

			rapidjson::Document Payload {};
			rapidjson::Value PayloadValue {};
			if (Payload.Parse(Record.m_strPayload.data(), Record.m_strPayload.size()).HasParseError()) {
				PayloadValue.SetString(Record.m_strPayload.c_str(), Allocator);
			} else {
				PayloadValue.CopyFrom(Payload, Allocator);
			}

			Event.AddMember("payload", PayloadValue, Allocator);
			Events.PushBack(Event, Allocator);
		}

		rapidjson::Value NextCursor {};
		if (bHasNextPage) {
			NextCursor.SetUint64(unNextCursor);
		}

		Result.AddMember("next_cursor", NextCursor, Allocator);
		Result.AddMember("events", Events, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildErrorText() const {
		std::string strLastError {};
		{
			std::scoped_lock StatusGuard(m_Mutex);
			strLastError = m_strLastError;
		}

		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		Result.AddMember("has_error", !strLastError.empty(), Allocator);
		Result.AddMember("error", rapidjson::Value(strLastError.c_str(), Allocator), Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildLogText(const std::size_t unLimit) const {
		constexpr std::size_t kMinimumLogLines = 1;
		constexpr std::size_t kMaximumLogLines = 256;

		const std::size_t unCapacity = std::clamp(unLimit, kMinimumLogLines, kMaximumLogLines);
		std::filesystem::path const PathLogDirectory = g_Application.GetRuntimePaths().GetAddonRootPath() / "logs";
		std::error_code ErrorCode {};
		std::filesystem::path const PathCanonicalLogDirectory = std::filesystem::weakly_canonical(PathLogDirectory, ErrorCode);
		std::vector<std::filesystem::path> vecLogFiles {};
		if (!ErrorCode) {
			for (auto itLogFile = std::filesystem::directory_iterator(PathCanonicalLogDirectory, ErrorCode);
				!ErrorCode && (itLogFile != std::filesystem::directory_iterator {}); itLogFile.increment(ErrorCode)) {
				std::error_code EntryError {};
				if ((itLogFile->path().extension() == ".log") && itLogFile->is_regular_file(EntryError)) {
					vecLogFiles.push_back(itLogFile->path());
				}
			}
		}

		std::sort(vecLogFiles.begin(), vecLogFiles.end());
		std::deque<std::string> deqLines {};
		for (auto const& PathLogFile : vecLogFiles) {
			std::filesystem::path const PathCanonicalLogFile = std::filesystem::weakly_canonical(PathLogFile, ErrorCode);
			if (ErrorCode || !IsMCPPathWithin(PathCanonicalLogDirectory, PathCanonicalLogFile)) {
				continue;
			}

			std::ifstream LogStream(PathCanonicalLogFile, std::ios::in | std::ios::binary);
			if (!LogStream) {
				continue;
			}

			std::string strLine {};
			while (std::getline(LogStream, strLine)) {
				if (deqLines.size() >= unCapacity) {
					deqLines.pop_front();
				}

				deqLines.push_back(strLine);
			}
		}

		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Lines(rapidjson::kArrayType);
		for (auto const& strLine : deqLines) {
			Lines.PushBack(rapidjson::Value(strLine.c_str(), Allocator), Allocator);
		}

		Result.AddMember("lines", Lines, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildStringTableListText(std::string const& strFilter, const std::size_t unLimit, const std::size_t unCursor) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Tables(rapidjson::kArrayType);

		INetworkStringTableContainer* const pContainer = m_pEngineInterfaces ? m_pEngineInterfaces->GetNetworkStringTableContainer() : nullptr;
		std::size_t unNextCursor = 0;
		bool bHasNextPage = false;
		if (pContainer) {
			const int nTableCount = pContainer->GetNumTables();
			for (int nTableIndex = 0; nTableIndex < nTableCount; ++nTableIndex) {
				INetworkStringTable* const pTable = pContainer->GetTable(nTableIndex);
				if (!pTable) {
					continue;
				}

				char const* const pszName = pTable->GetTableName();
				std::string_view const strvName = pszName ? std::string_view(pszName) : std::string_view {};
				if (!strFilter.empty() && (strvName.find(strFilter) == std::string_view::npos)) {
					continue;
				}

				if (unNextCursor < unCursor) {
					++unNextCursor;
					continue;
				}

				if (Tables.Size() >= unLimit) {
					bHasNextPage = true;
					break;
				}

				rapidjson::Value Table(rapidjson::kObjectType);
				Table.AddMember("name", rapidjson::Value(pszName ? pszName : "", Allocator), Allocator);
				Table.AddMember("id", pTable->GetTableId(), Allocator);
				Table.AddMember("strings", pTable->GetNumStrings(), Allocator);
				Table.AddMember("max_strings", pTable->GetMaxStrings(), Allocator);
				Tables.PushBack(Table, Allocator);
				++unNextCursor;
			}
		}

		rapidjson::Value NextCursor {};
		if (bHasNextPage) {
			NextCursor.SetUint64(unNextCursor);
		}

		Result.AddMember("tables", Tables, Allocator);
		Result.AddMember("next_cursor", NextCursor, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildStringTableGetText(std::string const& strTableName, const int nIndex, std::string const& strKey) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		Result.AddMember("table", rapidjson::Value(strTableName.c_str(), Allocator), Allocator);

		if (strTableName.empty() || (strTableName.find('\0') != std::string::npos) || (strKey.find('\0') != std::string::npos)) {
			Result.AddMember("found", false, Allocator);
			return SerializeJSON(Result);
		}

		INetworkStringTableContainer* const pContainer = m_pEngineInterfaces ? m_pEngineInterfaces->GetNetworkStringTableContainer() : nullptr;
		INetworkStringTable* const pTable = pContainer ? pContainer->FindTable(strTableName.c_str()) : nullptr;
		if (!pTable) {
			Result.AddMember("found", false, Allocator);
			return SerializeJSON(Result);
		}

		const int nResolvedIndex = strKey.empty() ? nIndex : pTable->FindStringIndex(strKey.c_str());
		if ((nResolvedIndex < 0) || (nResolvedIndex >= pTable->GetNumStrings())) {
			Result.AddMember("found", false, Allocator);
			Result.AddMember("index", nResolvedIndex, Allocator);
			return SerializeJSON(Result);
		}

		char const* const pszValue = pTable->GetString(nResolvedIndex);
		int nUserDataLength = 0;
		pTable->GetStringUserData(nResolvedIndex, &nUserDataLength);

		Result.AddMember("found", true, Allocator);
		Result.AddMember("index", nResolvedIndex, Allocator);
		Result.AddMember("value", rapidjson::Value(pszValue ? pszValue : "", Allocator), Allocator);
		Result.AddMember("userdata_length", nUserDataLength, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildDownloadListText(std::string const& strFilter, const std::size_t unLimit, const std::size_t unCursor) const {
		std::vector<std::string> vecAssetPaths = GetMiniFastDLAssetPaths();
		std::sort(vecAssetPaths.begin(), vecAssetPaths.end());

		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Downloads(rapidjson::kArrayType);
		std::size_t unNextCursor = 0;
		bool bHasNextPage = false;
		for (auto const& strPath : vecAssetPaths) {
			if (!strFilter.empty() && (strPath.find(strFilter) == std::string::npos)) {
				continue;
			}

			if (unNextCursor < unCursor) {
				++unNextCursor;
				continue;
			}

			if (Downloads.Size() >= unLimit) {
				bHasNextPage = true;
				break;
			}

			rapidjson::Value Entry(rapidjson::kObjectType);
			Entry.AddMember("path", rapidjson::Value(strPath.c_str(), Allocator), Allocator);
			Downloads.PushBack(Entry, Allocator);
			++unNextCursor;
		}

		rapidjson::Value NextCursor {};
		if (bHasNextPage) {
			NextCursor.SetUint64(unNextCursor);
		}

		Result.AddMember("downloads", Downloads, Allocator);
		Result.AddMember("next_cursor", NextCursor, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildConsoleHistoryText(const std::size_t unLimit, const std::size_t unCursor) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Commands(rapidjson::kArrayType);
		rapidjson::Value NextCursor {};
		{
			std::scoped_lock HistoryGuard(m_Mutex);
			const std::size_t unHistorySize = m_deqConsoleHistory.size();
			const std::size_t unPageBegin = std::min(unCursor, unHistorySize);
			const std::size_t unPageEnd = unPageBegin + std::min(unLimit, unHistorySize - unPageBegin);
			for (std::size_t unIndex = unPageBegin; unIndex < unPageEnd; ++unIndex) {
				rapidjson::Value Entry(rapidjson::kObjectType);
				Entry.AddMember("cursor", unIndex, Allocator);
				Entry.AddMember("command", rapidjson::Value(m_deqConsoleHistory[unIndex].c_str(), Allocator), Allocator);
				Commands.PushBack(Entry, Allocator);
			}

			if (unPageEnd < unHistorySize) {
				NextCursor.SetUint64(unPageEnd);
			}
		}

		Result.AddMember("commands", Commands, Allocator);
		Result.AddMember("next_cursor", NextCursor, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildAuthRecordsText(char const* const pszExportName, char const* const pszFieldName, std::string const& strSelector, std::string const& strPermission, const std::size_t unLimit, const std::size_t unCursor) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		Result.AddMember(rapidjson::StringRef(pszFieldName ? pszFieldName : "records"), rapidjson::Value(rapidjson::kArrayType), Allocator);
		Result.AddMember("next_cursor", rapidjson::Value {}, Allocator);

		std::string strRecordsJSON {};
		rapidjson::Document Source {};
		if (!pszExportName || !pszFieldName
			|| !CallRuntimeModuleFunctionJSON(g_Application.GetRuntime(), "auth", pszExportName, {}, strRecordsJSON)
			|| Source.Parse(strRecordsJSON.data(), strRecordsJSON.size()).HasParseError() || !Source.IsObject()) {
			return SerializeJSON(Result);
		}

		auto MatchesPermission = [&strPermission](rapidjson::Value const& Permission) {
			return Permission.IsString() && (GetJSONStringView(Permission) == strPermission);
		};

		rapidjson::Value& Records = Result[pszFieldName];
		std::size_t unNextCursor = 0;
		bool bHasNextPage = false;
		for (auto itSubject = Source.MemberBegin(); itSubject != Source.MemberEnd(); ++itSubject) {
			std::string_view const strvSubject = GetJSONStringView(itSubject->name);
			if (!strSelector.empty() && (strvSubject.find(strSelector) == std::string_view::npos)) {
				continue;
			}

			rapidjson::Value const& Subject = itSubject->value;
			if (!strPermission.empty()) {
				if (!Subject.IsObject()) {
					continue;
				}

				auto const itPermissions = Subject.FindMember("Permissions");
				if ((itPermissions == Subject.MemberEnd()) || !itPermissions->value.IsArray()
					|| !std::any_of(itPermissions->value.Begin(), itPermissions->value.End(), MatchesPermission)) {
					continue;
				}
			}

			if (unNextCursor < unCursor) {
				++unNextCursor;
				continue;
			}

			if (Records.Size() >= unLimit) {
				bHasNextPage = true;
				break;
			}

			rapidjson::Value Entry(rapidjson::kObjectType);
			Entry.AddMember("subject", rapidjson::Value(itSubject->name.GetString(), itSubject->name.GetStringLength(), Allocator), Allocator);
			if (Subject.IsObject()) {
				for (auto itField = Subject.MemberBegin(); itField != Subject.MemberEnd(); ++itField) {
					rapidjson::Value FieldName {};
					FieldName.CopyFrom(itField->name, Allocator);
					rapidjson::Value FieldValue {};
					FieldValue.CopyFrom(itField->value, Allocator);
					Entry.AddMember(FieldName, FieldValue, Allocator);
				}
			}

			Records.PushBack(Entry, Allocator);
			++unNextCursor;
		}

		if (bHasNextPage) {
			Result["next_cursor"].SetUint64(unNextCursor);
		}

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildHookListText() const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Hooks(rapidjson::kArrayType);
		for (auto const& Record : g_Application.GetHookManager().GetHooks()) {
			rapidjson::Value Hook(rapidjson::kObjectType);
			Hook.AddMember("name", rapidjson::Value(Record.m_strName.c_str(), Allocator), Allocator);
			Hook.AddMember("kind", rapidjson::Value(Record.m_strKind.c_str(), Allocator), Allocator);
			Hook.AddMember("dispatch_count", static_cast<std::uint64_t>(Record.m_unDispatchCount), Allocator);
			Hooks.PushBack(Hook, Allocator);
		}

		Result.AddMember("hooks", Hooks, Allocator);
		Result.AddMember("native_hooks", rapidjson::Value(rapidjson::kArrayType), Allocator);

		V8Runtime& Runtime = g_Application.GetRuntime();
		if (!IsNativeAllowed() || !Runtime.IsInitialized()) {
			return SerializeJSON(Result);
		}

		v8::Isolate* const pIsolate = Runtime.GetIsolate();
		if (!pIsolate) {
			return SerializeJSON(Result);
		}

		v8::Local<v8::Context> const LocalContext = Runtime.GetContext(pIsolate);
		if (LocalContext.IsEmpty()) {
			return SerializeJSON(Result);
		}

		v8::Isolate::Scope IsolateScope(pIsolate);
		v8::HandleScope HandleScope(pIsolate);
		v8::Context::Scope ContextScope(LocalContext);
		v8::TryCatch Failure(pIsolate);
		v8::Local<v8::Array> const LocalHooks = g_Application.GetMemoryHookManager().GetHooks(pIsolate, LocalContext);
		v8::Local<v8::String> LocalJSON {};
		if (LocalHooks.IsEmpty() || !v8::JSON::Stringify(LocalContext, LocalHooks).ToLocal(&LocalJSON) || Failure.HasCaught()) {
			return SerializeJSON(Result);
		}

		v8::String::Utf8Value JSONText(pIsolate, LocalJSON);
		rapidjson::Document NativeDocument {};
		if (!*JSONText || NativeDocument.Parse(*JSONText, static_cast<std::size_t>(JSONText.length())).HasParseError() || !NativeDocument.IsArray()) {
			return SerializeJSON(Result);
		}

		Result["native_hooks"].CopyFrom(NativeDocument, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildNativeHandleListText() const {
		std::vector<NativeHandleRecord> vecHandles {};
		std::uint64_t unServerGeneration = 0;
		std::uint64_t unMapGeneration = 0;
		{
			std::scoped_lock HandleGuard(m_Mutex);
			vecHandles = m_vecNativeHandles;
			unServerGeneration = m_unServerGeneration;
			unMapGeneration = m_unMapGeneration;
		}

		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Handles(rapidjson::kArrayType);
		for (auto const& Record : vecHandles) {
			bool bValid = (Record.m_unServerGeneration == unServerGeneration) && (Record.m_unMapGeneration == unMapGeneration);
			if (bValid && (Record.m_strKind == "entity")) {
				edict_t* const pEdict = (m_pEngineInterfaces && (Record.m_nEntityIndex >= 0)) ? m_pEngineInterfaces->GetEdict(Record.m_nEntityIndex) : nullptr;
				bValid = pEdict && !pEdict->IsFree() && (static_cast<unsigned int>(static_cast<unsigned short>(pEdict->m_NetworkSerialNumber)) == Record.m_unSerial);
			}

			rapidjson::Value Handle(rapidjson::kObjectType);
			Handle.AddMember("handle", rapidjson::Value(Record.m_strHandle.c_str(), Allocator), Allocator);
			Handle.AddMember("kind", rapidjson::Value(Record.m_strKind.c_str(), Allocator), Allocator);
			Handle.AddMember("entity_index", Record.m_nEntityIndex, Allocator);
			Handle.AddMember("serial", Record.m_unSerial, Allocator);
			Handle.AddMember("server_generation", Record.m_unServerGeneration, Allocator);
			Handle.AddMember("map_generation", Record.m_unMapGeneration, Allocator);
			Handle.AddMember("valid", bValid, Allocator);
			Handles.PushBack(Handle, Allocator);
		}

		Result.AddMember("handles", Handles, Allocator);
		Result.AddMember("server_generation", unServerGeneration, Allocator);
		Result.AddMember("map_generation", unMapGeneration, Allocator);

		return SerializeJSON(Result);
	}

	namespace {
		constexpr char kProtectedConVarValue[] = "[protected]";

		template<class TCVar, class TVisitor>
		void VisitMCPConsoleEntries(TCVar* const pCVar, TVisitor const& Visit) {
			if constexpr (requires { typename TCVar::Iterator; }) {
				auto itConsoleEntries = typename TCVar::Iterator(pCVar);
				for (itConsoleEntries.SetFirst(); itConsoleEntries.IsValid(); itConsoleEntries.Next()) {
					if (!Visit(itConsoleEntries.Get())) {
						return;
					}
				}

			} else {
				for (ConCommandBase const* pCommand = pCVar->GetCommands(); pCommand; pCommand = pCommand->GetNext()) {
					if (!Visit(pCommand)) {
						return;
					}
				}
			}
		}

		bool IsMCPConVarProtected(ConVar const& Variable) {
#if defined(SOURCEJS_OLD_CONSOLE_API)
			return Variable.IsBitSet(FCVAR_PROTECTED);
#else
			return Variable.IsFlagSet(FCVAR_PROTECTED);
#endif
		}

		char const* GetMCPConVarValue(ConVar const& Variable) {
			if (IsMCPConVarProtected(Variable)) {
				return kProtectedConVarValue;
			}

			char const* const pszValue = Variable.GetString();

			return pszValue ? pszValue : "";
		}
	} // namespace

	std::string MCPServer::Impl::BuildCVarListText(std::string const& strFilter, const std::size_t unLimit, const std::size_t unCursor) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value CVars(rapidjson::kArrayType);

		ICvar* const pCVar = m_pEngineInterfaces ? m_pEngineInterfaces->GetCVar() : nullptr;
		std::size_t unNextCursor = 0;
		bool bHasNextPage = false;
		if (pCVar && (unLimit != 0)) {
			VisitMCPConsoleEntries(pCVar, [&Allocator, &CVars, &strFilter, unLimit, unCursor, &unNextCursor, &bHasNextPage](ConCommandBase const* const pCommand) -> bool {
				if (!pCommand || pCommand->IsCommand()) {
					return true;
				}

				ConVar const* const pVariable = static_cast<ConVar const*>(pCommand);
				char const* const pszName = pVariable->GetName();
				std::string_view const strvName = pszName ? std::string_view(pszName) : std::string_view {};
				if (!strFilter.empty() && (strvName.find(strFilter) == std::string_view::npos)) {
					return true;
				}

				if (unNextCursor < unCursor) {
					++unNextCursor;
					return true;
				}

				if (CVars.Size() >= unLimit) {
					bHasNextPage = true;
					return false;
				}

				rapidjson::Value Entry(rapidjson::kObjectType);
				Entry.AddMember("name", rapidjson::Value(pszName ? pszName : "", Allocator), Allocator);
				Entry.AddMember("value", rapidjson::Value(GetMCPConVarValue(*pVariable), Allocator), Allocator);
				char const* const pszHelp = pVariable->GetHelpText();
				Entry.AddMember("help", rapidjson::Value(pszHelp ? pszHelp : "", Allocator), Allocator);
				CVars.PushBack(Entry, Allocator);
				++unNextCursor;

				return true;
			});
		}

		rapidjson::Value NextCursor {};
		if (bHasNextPage) {
			NextCursor.SetUint64(unNextCursor);
		}

		Result.AddMember("next_cursor", NextCursor, Allocator);
		Result.AddMember("cvars", CVars, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildCVarGetText(std::string const& strName) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();

		ICvar* const pCVar = m_pEngineInterfaces ? m_pEngineInterfaces->GetCVar() : nullptr;
		const bool bNameValid = !strName.empty() && (strName.find('\0') == std::string::npos);
		ConVar const* const pVariable = (pCVar && bNameValid) ? pCVar->FindVar(strName.c_str()) : nullptr;
		if (!pVariable) {
			Result.AddMember("name", rapidjson::Value(strName.c_str(), Allocator), Allocator);
			Result.AddMember("value", rapidjson::Value {}, Allocator);
			Result.AddMember("help", rapidjson::Value {}, Allocator);
			return SerializeJSON(Result);
		}

		char const* const pszName = pVariable->GetName();
		Result.AddMember("name", rapidjson::Value(pszName ? pszName : "", Allocator), Allocator);
		Result.AddMember("value", rapidjson::Value(GetMCPConVarValue(*pVariable), Allocator), Allocator);
		char const* const pszHelp = pVariable->GetHelpText();
		Result.AddMember("help", rapidjson::Value(pszHelp ? pszHelp : "", Allocator), Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::SetCVarValueAndBuildResultText(ConVar& Variable, std::string const& strName, std::string const& strValue) {
		const bool bWasProtected = IsMCPConVarProtected(Variable);
		std::string const strOldValue = bWasProtected ? std::string {} : std::string(GetMCPConVarValue(Variable));
		Variable.SetValue(strValue.c_str());

		const bool bProtected = bWasProtected || IsMCPConVarProtected(Variable);
		char const* const pszNewValue = bProtected ? kProtectedConVarValue : GetMCPConVarValue(Variable);
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		Result.AddMember("name", rapidjson::Value(strName.c_str(), Allocator), Allocator);
		Result.AddMember("old_value", rapidjson::Value(bProtected ? kProtectedConVarValue : strOldValue.c_str(), Allocator), Allocator);
		Result.AddMember("value", rapidjson::Value(pszNewValue, Allocator), Allocator);

		if (!bProtected) {
			Result.AddMember("changed", strOldValue != pszNewValue, Allocator);
		}

		return SerializeJSON(Result);
	}

	namespace {
		char const* GetMCPMapName(CGlobalVars const* const pGlobalVariables) {
			if (!pGlobalVariables || (pGlobalVariables->mapname == NULL_STRING)) {
				return "";
			}

			char const* const pszMapName = STRING(pGlobalVariables->mapname);

			return pszMapName ? pszMapName : "";
		}
	} // namespace

	std::string MCPServer::Impl::BuildServerStatusText() const {
		constexpr std::size_t kGameDirectoryCapacity = 260;

		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		CGlobalVars const* const pGlobalVariables = m_pEngineInterfaces ? m_pEngineInterfaces->GetGlobalVariables() : nullptr;
		IVEngineServer* const pEngine = m_pEngineInterfaces ? m_pEngineInterfaces->GetEngine() : nullptr;
		Result.AddMember("connected", m_pEngineInterfaces && m_pEngineInterfaces->IsConnected(), Allocator);
		Result.AddMember("map", rapidjson::Value(GetMCPMapName(pGlobalVariables), Allocator), Allocator);
		Result.AddMember("max_clients", pGlobalVariables ? pGlobalVariables->maxClients : 0, Allocator);
		Result.AddMember("max_entities", pGlobalVariables ? pGlobalVariables->maxEntities : 0, Allocator);
		Result.AddMember("tickcount", pGlobalVariables ? pGlobalVariables->tickcount : 0, Allocator);
		Result.AddMember("curtime", pGlobalVariables ? pGlobalVariables->curtime : 0.0f, Allocator);
		Result.AddMember("interval_per_tick", pGlobalVariables ? pGlobalVariables->interval_per_tick : 0.0f, Allocator);
		{
			std::scoped_lock GenerationGuard(m_Mutex);
			Result.AddMember("server_generation", m_unServerGeneration, Allocator);
			Result.AddMember("map_generation", m_unMapGeneration, Allocator);
		}

		char szGameDirectory[kGameDirectoryCapacity] {};
		if (pEngine) {
			pEngine->GetGameDir(szGameDirectory, static_cast<int>(sizeof(szGameDirectory)));
			szGameDirectory[sizeof(szGameDirectory) - 1] = '\0';
		}

		Result.AddMember("game_dir", rapidjson::Value(szGameDirectory, Allocator), Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildRoundStatusText() const {
		std::string const strServerStatus = BuildServerStatusText();
		rapidjson::Document Result {};
		if (Result.Parse(strServerStatus.data(), strServerStatus.size()).HasParseError() || !Result.IsObject()) {
			Result.SetObject();
		}

		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		Result.AddMember("round_state", rapidjson::StringRef("engine-managed"), Allocator);
		Result.AddMember("pause_state", rapidjson::StringRef("unknown"), Allocator);

		const bool bRestartSupported = m_pEngineInterfaces && (m_pEngineInterfaces->FindCommandBase("mp_restartgame") != nullptr);
		const bool bPauseSupported = m_pEngineInterfaces && m_pEngineInterfaces->GetEngine()
			&& (HasEnginePauseAPI<IVEngineServer>() || ((m_pEngineInterfaces->FindCommandBase("setpause") != nullptr)
				&& (m_pEngineInterfaces->FindCommandBase("unpause") != nullptr)));
		Result.AddMember("restart_supported", bRestartSupported, Allocator);
		Result.AddMember("pause_supported", bPauseSupported, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildCurrentMapText() const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		CGlobalVars const* const pGlobalVariables = m_pEngineInterfaces ? m_pEngineInterfaces->GetGlobalVariables() : nullptr;
		Result.AddMember("map", rapidjson::Value(GetMCPMapName(pGlobalVariables), Allocator), Allocator);
		{
			std::scoped_lock GenerationGuard(m_Mutex);
			Result.AddMember("server_generation", m_unServerGeneration, Allocator);
			Result.AddMember("map_generation", m_unMapGeneration, Allocator);
		}

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildMapListText(const std::size_t unLimit, std::string const& strFilter, const std::size_t unCursor) const {
		struct MapSearch {
			~MapSearch() {
				if (m_hFind != FILESYSTEM_INVALID_FIND_HANDLE) {
					m_FileSystem.FindClose(m_hFind);
				}
			}

			IFileSystem& m_FileSystem;
			FileFindHandle_t m_hFind;
		};

		constexpr std::string_view kMapExtension = ".bsp";

		IVEngineServer* const pEngineServer = m_pEngineInterfaces ? m_pEngineInterfaces->GetEngine() : nullptr;
		IFileSystem* const pFileSystem = m_pEngineInterfaces ? m_pEngineInterfaces->GetFileSystem() : nullptr;
		std::vector<std::string> vecMaps {};
		if (pEngineServer && pFileSystem) {
			auto MatchesExtensionCharacter = [](const char chPath, const char chExtension) {
				return std::tolower(static_cast<unsigned char>(chPath)) == chExtension;
			};

			MapSearch Search { *pFileSystem, FILESYSTEM_INVALID_FIND_HANDLE };
			for (char const* pszFileName = pFileSystem->FindFirstEx("maps/*.bsp", "GAME", &Search.m_hFind);
				pszFileName && (Search.m_hFind != FILESYSTEM_INVALID_FIND_HANDLE); pszFileName = pFileSystem->FindNext(Search.m_hFind)) {
				std::string_view const strvFileName = pszFileName;
				if (pFileSystem->FindIsDirectory(Search.m_hFind) || (strvFileName.size() <= kMapExtension.size())
					|| (strvFileName.find_first_of("/\\:") != std::string_view::npos)) {
					continue;
				}

				const std::size_t unNameLength = strvFileName.size() - kMapExtension.size();
				std::string_view const strvExtension = strvFileName.substr(unNameLength);
				if (!std::equal(strvExtension.begin(), strvExtension.end(), kMapExtension.begin(), MatchesExtensionCharacter)) {
					continue;
				}

				std::string_view const strvMapName = strvFileName.substr(0, unNameLength);
				if (!strFilter.empty() && (strvMapName.find(strFilter) == std::string_view::npos)) {
					continue;
				}

				std::string strMapName(strvMapName);
				if (pEngineServer->IsMapValid(strMapName.c_str()) != 0) {
					vecMaps.push_back(std::move(strMapName));
				}
			}
		}

		std::sort(vecMaps.begin(), vecMaps.end());
		vecMaps.erase(std::unique(vecMaps.begin(), vecMaps.end()), vecMaps.end());

		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Maps(rapidjson::kArrayType);
		const std::size_t unPageBegin = std::min(unCursor, vecMaps.size());
		const std::size_t unPageEnd = unPageBegin + std::min(unLimit, vecMaps.size() - unPageBegin);
		for (std::size_t unIndex = unPageBegin; unIndex < unPageEnd; ++unIndex) {
			Maps.PushBack(rapidjson::Value(vecMaps[unIndex].c_str(), Allocator), Allocator);
		}

		rapidjson::Value NextCursor {};
		if (unPageEnd < vecMaps.size()) {
			NextCursor.SetUint64(unPageEnd);
		}

		Result.AddMember("next_cursor", NextCursor, Allocator);
		Result.AddMember("maps", Maps, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildMapHistoryText(const std::size_t unLimit, const std::size_t unCursor) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Maps(rapidjson::kArrayType);
		rapidjson::Value NextCursor {};
		{
			std::scoped_lock HistoryGuard(m_Mutex);
			const std::size_t unHistorySize = m_deqMapHistory.size();
			const std::size_t unPageBegin = std::min(unCursor, unHistorySize);
			const std::size_t unPageEnd = unPageBegin + std::min(unLimit, unHistorySize - unPageBegin);
			for (std::size_t unIndex = unPageBegin; unIndex < unPageEnd; ++unIndex) {
				auto const& Record = m_deqMapHistory[unHistorySize - (unIndex + 1)];
				rapidjson::Value Entry(rapidjson::kObjectType);
				Entry.AddMember("map", rapidjson::Value(Record.m_strMap.c_str(), Allocator), Allocator);
				Entry.AddMember("map_generation", Record.m_unGeneration, Allocator);
				Maps.PushBack(Entry, Allocator);
			}

			if (unPageEnd < unHistorySize) {
				NextCursor.SetUint64(unPageEnd);
			}
		}

		Result.AddMember("next_cursor", NextCursor, Allocator);
		Result.AddMember("maps", Maps, Allocator);

		return SerializeJSON(Result);
	}

	namespace {
		template<typename TRecord>
		void AddMCPComponentFields(rapidjson::Value& Entry, TRecord const& Record, rapidjson::Document::AllocatorType& Allocator) {
			Entry.AddMember("name", rapidjson::Value(Record.m_strName.c_str(), Allocator), Allocator);
			Entry.AddMember("version", rapidjson::Value(Record.m_strVersion.c_str(), Allocator), Allocator);
			Entry.AddMember("author", rapidjson::Value(Record.m_strAuthor.c_str(), Allocator), Allocator);
			Entry.AddMember("disabled_directory", Record.m_bDisabledDirectory, Allocator);
			Entry.AddMember("autoload", Record.m_bAutoLoad, Allocator);
			Entry.AddMember("enabled", Record.m_bEnabled, Allocator);
			Entry.AddMember("loaded", Record.m_bLoaded, Allocator);
		}

		void AddMCPComponentRecord(rapidjson::Value& Entry, PluginRecord const& Record, rapidjson::Document::AllocatorType& Allocator) {
			AddMCPComponentFields(Entry, Record, Allocator);
			Entry.AddMember("unloading", Record.m_bUnloading, Allocator);
			std::string const strPath = Record.m_PathEntry.string();
			Entry.AddMember("path", rapidjson::Value(strPath.c_str(), Allocator), Allocator);
		}

		void AddMCPComponentRecord(rapidjson::Value& Entry, ExtensionRecord const& Record, rapidjson::Document::AllocatorType& Allocator) {
			AddMCPComponentFields(Entry, Record, Allocator);
			std::string const strPath = Record.m_PathBinary.string();
			Entry.AddMember("path", rapidjson::Value(strPath.c_str(), Allocator), Allocator);
		}

		template<typename TRecord>
		std::string BuildMCPComponentListText(std::vector<TRecord> const& vecRecords, char const* const pszFieldName, const std::size_t unLimit, const std::size_t unCursor) {
			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			rapidjson::Value Records(rapidjson::kArrayType);
			const std::size_t unPageBegin = std::min(unCursor, vecRecords.size());
			const std::size_t unPageEnd = unPageBegin + std::min(unLimit, vecRecords.size() - unPageBegin);
			for (std::size_t unIndex = unPageBegin; unIndex < unPageEnd; ++unIndex) {
				rapidjson::Value Entry(rapidjson::kObjectType);
				AddMCPComponentRecord(Entry, vecRecords[unIndex], Allocator);
				Records.PushBack(Entry, Allocator);
			}

			rapidjson::Value NextCursor {};
			if (unPageEnd < vecRecords.size()) {
				NextCursor.SetUint64(unPageEnd);
			}

			Result.AddMember(rapidjson::StringRef(pszFieldName), Records, Allocator);
			Result.AddMember("next_cursor", NextCursor, Allocator);

			return SerializeJSON(Result);
		}

		template<typename TRecord>
		std::string BuildMCPComponentText(std::vector<TRecord> const& vecRecords, std::string const& strName) {
			rapidjson::Document Result(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
			for (auto const& Record : vecRecords) {
				if (Record.m_strName != strName) {
					continue;
				}

				AddMCPComponentRecord(Result, Record, Allocator);
				return SerializeJSON(Result);
			}

			Result.AddMember("name", rapidjson::Value(strName.c_str(), Allocator), Allocator);
			Result.AddMember("found", false, Allocator);

			return SerializeJSON(Result);
		}
	} // namespace

	std::string MCPServer::Impl::BuildPluginListText(const std::size_t unLimit, const std::size_t unCursor) const {
		return BuildMCPComponentListText(g_Application.GetPluginManager().GetPlugins(), "plugins", unLimit, unCursor);
	}

	std::string MCPServer::Impl::BuildPluginText(std::string const& strName) const {
		return BuildMCPComponentText(g_Application.GetPluginManager().GetPlugins(), strName);
	}

	std::string MCPServer::Impl::BuildExtensionListText(const std::size_t unLimit, const std::size_t unCursor) const {
		return BuildMCPComponentListText(g_Application.GetExtensionManager().GetExtensions(), "extensions", unLimit, unCursor);
	}

	std::string MCPServer::Impl::BuildExtensionText(std::string const& strName) const {
		return BuildMCPComponentText(g_Application.GetExtensionManager().GetExtensions(), strName);
	}

	std::string MCPServer::Impl::BuildClientListText(const std::size_t unLimit, const std::size_t unCursor) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Clients(rapidjson::kArrayType);
		rapidjson::Value NextCursor {};
		{
			std::scoped_lock ClientGuard(m_Mutex);
			const std::size_t unClientCount = m_vecClients.size();
			const std::size_t unPageBegin = std::min(unCursor, unClientCount);
			const std::size_t unPageEnd = unPageBegin + std::min(unLimit, unClientCount - unPageBegin);
			for (std::size_t unIndex = unPageBegin; unIndex < unPageEnd; ++unIndex) {
				ClientRecord const& Record = m_vecClients[unIndex];
				rapidjson::Value Client(rapidjson::kObjectType);
				Client.AddMember("id", rapidjson::Value(Record.m_strID.c_str(), Allocator), Allocator);
				Client.AddMember("last_activity", Record.m_unLastActivity, Allocator);
				Client.AddMember("revoked", Record.m_bRevoked, Allocator);
				Clients.PushBack(Client, Allocator);
			}

			if (unPageEnd < unClientCount) {
				NextCursor.SetUint64(unPageEnd);
			}
		}

		Result.AddMember("clients", Clients, Allocator);
		Result.AddMember("next_cursor", NextCursor, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildClientText(std::string const& strClientID) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		Result.AddMember("found", false, Allocator);
		Result.AddMember("id", rapidjson::Value(strClientID.c_str(), Allocator), Allocator);
		{
			std::scoped_lock ClientGuard(m_Mutex);
			for (auto const& Record : m_vecClients) {
				if (Record.m_strID != strClientID) {
					continue;
				}

				Result["found"].SetBool(true);
				Result.AddMember("last_activity", Record.m_unLastActivity, Allocator);
				Result.AddMember("revoked", Record.m_bRevoked, Allocator);
				break;
			}
		}

		return SerializeJSON(Result);
	}

	bool MCPServer::Impl::RegisterClient(std::string const& strClientID) noexcept try {
		if (strClientID.empty()) {
			return false;
		}

		std::scoped_lock ClientGuard(m_Mutex);
		for (auto& Record : m_vecClients) {
			if (Record.m_strID == strClientID) {
				Record.m_unLastActivity = m_unClientActivity++;
				return !Record.m_bRevoked;
			}
		}

		m_vecClients.push_back(ClientRecord { strClientID, m_unClientActivity, false });
		++m_unClientActivity;

		return true;
	} catch (...) {
		return false;
	}

	bool MCPServer::Impl::IsClientRevoked(std::string const& strClientID) const noexcept try {
		std::scoped_lock ClientGuard(m_Mutex);
		for (auto const& Record : m_vecClients) {
			if (Record.m_strID == strClientID) {
				return Record.m_bRevoked;
			}
		}

		return false;
	} catch (...) {
		return true;
	}

	bool MCPServer::Impl::RevokeClient(std::string const& strClientID) noexcept try {
		if (strClientID.empty()) {
			return false;
		}

		std::scoped_lock ClientGuard(m_Mutex);
		for (auto& Record : m_vecClients) {
			if (Record.m_strID == strClientID) {
				Record.m_bRevoked = true;
				return true;
			}
		}

		return false;
	} catch (...) {
		return false;
	}

	std::uint64_t MCPServer::Impl::BeginOperation(std::string const& strTool) noexcept try {
		constexpr std::size_t kOperationHistoryLimit = 256;

		std::uint64_t unOperationID = 0;
		{
			std::scoped_lock OperationGuard(m_Mutex);
			if (m_unNextOperationID == std::numeric_limits<std::uint64_t>::max()) {
				return 0;
			}

			unOperationID = m_unNextOperationID;
			m_deqOperations.push_back(OperationRecord { unOperationID, strTool, "running", "queued", 0, 0 });
			++m_unNextOperationID;
			if (m_deqOperations.size() > kOperationHistoryLimit) {
				m_deqOperations.pop_front();
			}
		}

		try {
			RecordEvent("operation.started", "mcp", "{\"operation_id\":" + std::to_string(unOperationID) + ",\"tool\":" + SerializeJSONString(strTool) + ",\"state\":\"running\"}");
		} catch (...) {
		}

		return unOperationID;
	} catch (...) {
		return 0;
	}

	bool MCPServer::Impl::CancelOperation(const std::uint64_t unOperationID, std::string const& strReason) noexcept try {
		constexpr int kCancelledStatus = 499;

		if (unOperationID == 0) {
			return false;
		}

		std::string strTool {};
		std::string strState = "cancelled";
		std::string strPhase = strReason.empty() ? "cancelled" : strReason;
		bool bCancelled = false;
		{
			std::scoped_lock OperationGuard(m_Mutex);
			for (auto& Record : m_deqOperations) {
				if ((Record.m_unID != unOperationID) || (Record.m_strState != "running")) {
					continue;
				}

				strTool = Record.m_strTool;
				Record.m_strState = std::move(strState);
				Record.m_strPhase = std::move(strPhase);
				Record.m_nStatusCode = kCancelledStatus;
				bCancelled = true;
				break;
			}
		}

		if (!bCancelled) {
			return false;
		}

		try {
			std::string const strEventReason = strReason.empty() ? "cancelled" : strReason;
			RecordEvent("operation.cancelled", "mcp", "{\"operation_id\":" + std::to_string(unOperationID) + ",\"tool\":" + SerializeJSONString(strTool) + ",\"reason\":" + SerializeJSONString(strEventReason) + "}");
		} catch (...) {
		}

		return true;
	} catch (...) {
		return false;
	}

	void MCPServer::Impl::UpdateOperationProgress(const std::uint64_t unOperationID, const unsigned int unProgress, std::string strPhase) noexcept try {
		constexpr unsigned int kMaximumActiveProgress = 99;

		if (unOperationID == 0) {
			return;
		}

		std::string strTool {};
		const unsigned int unBoundedProgress = std::min(unProgress, kMaximumActiveProgress);
		bool bUpdated = false;
		{
			std::scoped_lock OperationGuard(m_Mutex);
			for (auto& Record : m_deqOperations) {
				if ((Record.m_unID != unOperationID) || (Record.m_strState != "running")) {
					continue;
				}

				strTool = Record.m_strTool;
				Record.m_strPhase = strPhase;
				Record.m_unProgress = unBoundedProgress;
				bUpdated = true;
				break;
			}
		}

		if (bUpdated) {
			RecordEvent("operation.progress", "mcp", "{\"operation_id\":" + std::to_string(unOperationID) + ",\"tool\":" + SerializeJSONString(strTool)
				+ ",\"progress\":" + std::to_string(unBoundedProgress) + ",\"phase\":" + SerializeJSONString(strPhase) + "}");
		}
	} catch (...) {
	}

	void MCPServer::Impl::CompleteOperation(const std::uint64_t unOperationID, const int nStatusCode) noexcept try {
		constexpr int kFirstSuccessStatus = 200;
		constexpr int kFirstErrorStatus = 400;
		constexpr unsigned int kCompletedProgress = 100;

		if (unOperationID == 0) {
			return;
		}

		const bool bSuccessful = (nStatusCode >= kFirstSuccessStatus) && (nStatusCode < kFirstErrorStatus);
		char const* const pszState = bSuccessful ? "completed" : "failed";
		std::string strState = pszState;
		std::string strPhase = pszState;
		std::string strTool {};
		bool bCompleted = false;
		{
			std::scoped_lock OperationGuard(m_Mutex);
			for (auto& Record : m_deqOperations) {
				if ((Record.m_unID != unOperationID) || (Record.m_strState != "running")) {
					continue;
				}

				strTool = Record.m_strTool;
				Record.m_strState = std::move(strState);
				Record.m_strPhase = std::move(strPhase);
				Record.m_nStatusCode = nStatusCode;
				Record.m_unProgress = kCompletedProgress;
				bCompleted = true;
				break;
			}
		}

		if (bCompleted) {
			RecordEvent(bSuccessful ? "operation.completed" : "operation.failed", "mcp", "{\"operation_id\":" + std::to_string(unOperationID)
				+ ",\"tool\":" + SerializeJSONString(strTool) + ",\"state\":" + SerializeJSONString(pszState)
				+ ",\"progress\":" + std::to_string(kCompletedProgress) + ",\"status\":" + std::to_string(nStatusCode) + "}");
		}
	} catch (...) {
	}

	std::string MCPServer::Impl::BuildOperationText(const std::uint64_t unOperationID) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		std::string const strOperationID = std::to_string(unOperationID);
		Result.AddMember("operation_id", rapidjson::Value(strOperationID.c_str(), Allocator), Allocator);
		{
			std::scoped_lock OperationGuard(m_Mutex);
			for (auto const& Record : m_deqOperations) {
				if (Record.m_unID != unOperationID) {
					continue;
				}

				Result.AddMember("tool", rapidjson::Value(Record.m_strTool.c_str(), Allocator), Allocator);
				Result.AddMember("state", rapidjson::Value(Record.m_strState.c_str(), Allocator), Allocator);
				Result.AddMember("phase", rapidjson::Value(Record.m_strPhase.c_str(), Allocator), Allocator);
				Result.AddMember("progress", Record.m_unProgress, Allocator);
				Result.AddMember("status", Record.m_nStatusCode, Allocator);
				break;
			}
		}

		if (!Result.HasMember("state")) {
			Result.AddMember("state", rapidjson::StringRef("not_found"), Allocator);
		}

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildPolicyText() const {
		constexpr std::array<char const*, 7> kScopeNames {
			"sourcejs.read",
			"sourcejs.observe",
			"sourcejs.control",
			"sourcejs.moderate",
			"sourcejs.admin",
			"sourcejs.native",
			"sourcejs.root",
		};

		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		Result.AddMember("public_requires_bearer", true, Allocator);
		Result.AddMember("local_auth", "optional", Allocator);

		{
			std::scoped_lock Guard(m_Mutex);
			Result.AddMember("runtime_enabled", m_bRuntimeAllowed, Allocator);
			Result.AddMember("native_enabled", m_bNativeAllowed, Allocator);
			Result.AddMember("sourcejs_permissions_enabled", m_bRequireSourceJSPermissions, Allocator);

			rapidjson::Value EventRetention(rapidjson::kObjectType);
			EventRetention.AddMember("default", static_cast<std::uint64_t>(m_unEventRetentionDefault), Allocator);
			EventRetention.AddMember("player", static_cast<std::uint64_t>(m_unEventRetentionPlayer), Allocator);
			EventRetention.AddMember("entity", static_cast<std::uint64_t>(m_unEventRetentionEntity), Allocator);
			EventRetention.AddMember("plugin", static_cast<std::uint64_t>(m_unEventRetentionPlugin), Allocator);
			EventRetention.AddMember("extension", static_cast<std::uint64_t>(m_unEventRetentionExtension), Allocator);
			Result.AddMember("event_retention", EventRetention, Allocator);

			rapidjson::Value EventDelivery(rapidjson::kObjectType);
			EventDelivery.AddMember("sample_rate", static_cast<std::uint64_t>(m_unEventSampleRate), Allocator);
			EventDelivery.AddMember("debounce_ms", m_unEventDebounceMilliseconds, Allocator);
			Result.AddMember("event_delivery", EventDelivery, Allocator);

			rapidjson::Value RateLimit(rapidjson::kObjectType);
			RateLimit.AddMember("requests", static_cast<std::uint64_t>(m_unRateLimitRequests), Allocator);
			RateLimit.AddMember("window_seconds", m_unRateLimitWindowSeconds, Allocator);
			Result.AddMember("rate_limit", RateLimit, Allocator);
		}

		rapidjson::Value Scopes(rapidjson::kArrayType);
		for (auto const& pszScopeName : kScopeNames) {
			Scopes.PushBack(rapidjson::Value(rapidjson::StringRef(pszScopeName)), Allocator);
		}

		Result.AddMember("scopes", Scopes, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildAuthStatusText() const {
		constexpr char kScopeSeparators[] = ", ";

		bool bBearerConfigured = false;
		bool bJWTConfigured = false;
		std::string strScopes {};
		{
			std::scoped_lock Guard(m_Mutex);
			bBearerConfigured = !m_strBearerToken.empty();
			bJWTConfigured = !m_strJWTSecret.empty();
			strScopes = m_strScopeList;
		}

		char const* pszMode = "none";
		char const* pszSource = "none";
		if (bBearerConfigured && bJWTConfigured) {
			pszMode = "bearer+jwt";
			pszSource = "SOURCEJS_MCP_TOKEN,SOURCEJS_MCP_JWT_SECRET";

		} else if (bBearerConfigured) {
			pszMode = "bearer";
			pszSource = "SOURCEJS_MCP_TOKEN";

		} else if (bJWTConfigured) {
			pszMode = "jwt";
			pszSource = "SOURCEJS_MCP_JWT_SECRET";
		}

		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		Result.AddMember("configured", bBearerConfigured || bJWTConfigured, Allocator);
		Result.AddMember("mode", rapidjson::StringRef(pszMode), Allocator);
		Result.AddMember("source", rapidjson::StringRef(pszSource), Allocator);

		rapidjson::Value Scopes(rapidjson::kArrayType);
		std::size_t unBegin = strScopes.find_first_not_of(kScopeSeparators);
		while (unBegin != std::string::npos) {
			const std::size_t unEnd = strScopes.find_first_of(kScopeSeparators, unBegin);
			const std::size_t unTokenEnd = (unEnd == std::string::npos) ? strScopes.size() : unEnd;
			std::string const strScope = strScopes.substr(unBegin, unTokenEnd - unBegin);
			Scopes.PushBack(rapidjson::Value(strScope.c_str(), Allocator), Allocator);

			unBegin = strScopes.find_first_not_of(kScopeSeparators, unTokenEnd);
		}

		Result.AddMember("scopes", Scopes, Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildSourceJSAuthStatusText() const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		Result.AddMember("runtime_initialized", g_Application.GetRuntime().IsInitialized(), Allocator);
		Result.AddMember("backend", "SourceJS authentication manager", Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildMiniFastDLStatusText() const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		Result.AddMember("enabled", IsMiniFastDLEnabled(), Allocator);
		Result.AddMember("asset_count", static_cast<std::uint64_t>(GetMiniFastDLAssetPaths().size()), Allocator);
		Result.AddMember("transport", "http", Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildProfilerStatusText() const {
		ProfilerExportStatus const Export = GetProfilerExportStatus();
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		Result.AddMember("recording", IsProfilerRecording(), Allocator);
		Result.AddMember("tracy_connected", IsTracyConnected(), Allocator);
		Result.AddMember("completed_samples", static_cast<std::uint64_t>(GetCompletedCPUProfileSampleCount()), Allocator);
		Result.AddMember("export_pending", Export.m_bPending, Allocator);
		Result.AddMember("export_finished", Export.m_bFinished, Allocator);
		Result.AddMember("export_successful", Export.m_bSuccessful, Allocator);
		Result.AddMember("export_format", rapidjson::Value(Export.m_strFormat.c_str(), Allocator), Allocator);
		Result.AddMember("export_message", rapidjson::Value(Export.m_strMessage.c_str(), Allocator), Allocator);

		return SerializeJSON(Result);
	}

	std::string MCPServer::Impl::BuildAuditText(const std::size_t unLimit, const std::size_t unCursor, std::string const& strPrincipal, std::string const& strOperation, const int nStatus) const {
		rapidjson::Document Result(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = Result.GetAllocator();
		rapidjson::Value Records(rapidjson::kArrayType);
		rapidjson::Value NextCursor {};
		{
			std::scoped_lock AuditGuard(m_Mutex);
			std::size_t unIndex = std::min(unCursor, m_deqAudit.size());
			std::size_t unRecordCount = 0;
			for (; (unIndex < m_deqAudit.size()) && (unRecordCount < unLimit); ++unIndex) {
				AuditRecord const& Record = m_deqAudit[unIndex];
				if (!strPrincipal.empty() && (Record.m_strPrincipal != strPrincipal)) {
					continue;
				}

				if (!strOperation.empty() && (Record.m_strOperation.find(strOperation) == std::string::npos)) {
					continue;
				}

				if ((nStatus != 0) && (Record.m_nStatusCode != nStatus)) {
					continue;
				}

				rapidjson::Value Entry(rapidjson::kObjectType);
				Entry.AddMember("id", Record.m_unID, Allocator);
				Entry.AddMember("timestamp_ms", Record.m_unTimestamp, Allocator);
				Entry.AddMember("server_generation", Record.m_unServerGeneration, Allocator);
				Entry.AddMember("map_generation", Record.m_unMapGeneration, Allocator);
				Entry.AddMember("duration_ms", Record.m_unDurationMilliseconds, Allocator);
				Entry.AddMember("operation", rapidjson::Value(Record.m_strOperation.c_str(), Allocator), Allocator);
				Entry.AddMember("principal", rapidjson::Value(Record.m_strPrincipal.c_str(), Allocator), Allocator);
				Entry.AddMember("argument_hash", rapidjson::Value(Record.m_strArgumentHash.c_str(), Allocator), Allocator);
				Entry.AddMember("denial_reason", rapidjson::Value(Record.m_strDenialReason.c_str(), Allocator), Allocator);
				Entry.AddMember("status", Record.m_nStatusCode, Allocator);
				Entry.AddMember("ok", Record.m_bSuccess, Allocator);
				Records.PushBack(Entry, Allocator);
				++unRecordCount;
			}

			if (unIndex < m_deqAudit.size()) {
				NextCursor.SetUint64(static_cast<std::uint64_t>(unIndex));
			}
		}

		Result.AddMember("records", Records, Allocator);
		Result.AddMember("next_cursor", NextCursor, Allocator);

		return SerializeJSON(Result);
	}

	std::size_t MCPServer::Impl::GetEventRetentionLimit(const EventRetentionClass Class) const noexcept {
		switch (Class) {
			case EventRetentionClass::Player:
				return m_unEventRetentionPlayer;

			case EventRetentionClass::Entity:
				return m_unEventRetentionEntity;

			case EventRetentionClass::Plugin:
				return m_unEventRetentionPlugin;

			case EventRetentionClass::Extension:
				return m_unEventRetentionExtension;

			case EventRetentionClass::Default:
			default:
				return m_unEventRetentionDefault;
		}
	}

	void MCPServer::Impl::QueueSSEEvent(std::string strEvent, const bool bRequiresSubscription) noexcept {
		constexpr std::size_t kEventQueueCapacity = 128;

		if (strEvent.empty()) {
			return;
		}

		try {
			int nScheduleResult = 0;
			{
				std::scoped_lock StreamGuard(m_Mutex);
				if (!m_pBase || !m_pEventStream || (bRequiresSubscription && !m_bResourceSubscriptions)) {
					return;
				}

				m_deqSSEEvents.push_back(std::move(strEvent));
				if (m_deqSSEEvents.size() > kEventQueueCapacity) {
					m_deqSSEEvents.pop_front();
				}

				// Stop clears m_pBase under this lock before freeing it. Libevent runs the callback after releasing its base lock.
				timeval const Timeout {};
				nScheduleResult = event_base_once(m_pBase, -1, EV_TIMEOUT, SendEventStream, this, &Timeout);
			}

			if (nScheduleResult != 0) {
				SetError("MCP event stream could not schedule a frame.");
			}
		} catch (...) {
		}
	}

	void MCPServer::Impl::RecordEvent(std::string strTopic, std::string strSource, std::string strPayload) noexcept {
		constexpr std::size_t kDebounceCapacity = 512;

		try {
			EventRetentionClass const Class = GetEventRetentionClass(strTopic);
			const std::uint64_t unTimestamp = GetUnixMilliseconds();
			EventRecord RetainedEvent {};
			{
				std::scoped_lock EventGuard(m_Mutex);
				if (m_unNextEventID == std::numeric_limits<std::uint64_t>::max()) {
					return;
				}

				if (m_unEventSampleRate > 1) {
					std::size_t& unSampleOffset = m_umapEventSampleCounters[strTopic];
					const bool bKeepSample = unSampleOffset == 0;
					++unSampleOffset;
					if (unSampleOffset == m_unEventSampleRate) {
						unSampleOffset = 0;
					}

					if (!bKeepSample) {
						return;
					}
				}

				if (m_unEventDebounceMilliseconds > 0) {
					std::string strDebounceKey = strTopic + "\n" + strPayload;
					auto itDebounce = m_umapEventDebounceTimestamps.find(strDebounceKey);
					if ((itDebounce != m_umapEventDebounceTimestamps.end()) && (unTimestamp >= itDebounce->second)
						&& ((unTimestamp - itDebounce->second) < m_unEventDebounceMilliseconds)) {
						return;
					}

					m_umapEventDebounceTimestamps.insert_or_assign(std::move(strDebounceKey), unTimestamp);
					if (m_umapEventDebounceTimestamps.size() > kDebounceCapacity) {
						m_umapEventDebounceTimestamps.erase(m_umapEventDebounceTimestamps.begin());
					}
				}

				const std::uint64_t unEventID = m_unNextEventID;
				m_deqEvents.push_back(EventRecord { unEventID, unTimestamp, m_unServerGeneration, m_unMapGeneration, std::move(strTopic), std::move(strSource), std::move(strPayload) });
				++m_unNextEventID;

				if (m_deqEvents.size() > kMaximumEventRetention) {
					m_deqEvents.pop_front();
				}

				std::size_t unClassCount = 0;
				for (auto const& Record : m_deqEvents) {
					if (GetEventRetentionClass(Record.m_strTopic) == Class) {
						++unClassCount;
					}
				}

				const std::size_t unClassLimit = GetEventRetentionLimit(Class);
				for (auto itRecord = m_deqEvents.begin(); (unClassCount > unClassLimit) && (itRecord != m_deqEvents.end());) {
					if (GetEventRetentionClass(itRecord->m_strTopic) != Class) {
						++itRecord;
						continue;
					}

					itRecord = m_deqEvents.erase(itRecord);
					--unClassCount;
				}

				if (m_deqEvents.empty() || (m_deqEvents.back().m_unID != unEventID)) {
					return;
				}

				RetainedEvent = m_deqEvents.back();
			}

			rapidjson::Document Event(rapidjson::kObjectType);
			rapidjson::Document::AllocatorType& Allocator = Event.GetAllocator();
			Event.AddMember("jsonrpc", "2.0", Allocator);
			Event.AddMember("method", "notifications/sourcejs/event", Allocator);

			rapidjson::Value Params(rapidjson::kObjectType);
			Params.AddMember("event_id", RetainedEvent.m_unID, Allocator);
			Params.AddMember("timestamp_ms", RetainedEvent.m_unTimestamp, Allocator);
			Params.AddMember("server_generation", RetainedEvent.m_unServerGeneration, Allocator);
			Params.AddMember("map_generation", RetainedEvent.m_unMapGeneration, Allocator);
			Params.AddMember("topic", rapidjson::Value(RetainedEvent.m_strTopic.c_str(), Allocator), Allocator);
			Params.AddMember("source", rapidjson::Value(RetainedEvent.m_strSource.c_str(), Allocator), Allocator);

			rapidjson::Document Payload {};
			if (!Payload.Parse(RetainedEvent.m_strPayload.data(), RetainedEvent.m_strPayload.size()).HasParseError()) {
				rapidjson::Value PayloadValue {};
				PayloadValue.CopyFrom(Payload, Allocator);
				Params.AddMember("payload", PayloadValue, Allocator);

			} else {
				Params.AddMember("payload", rapidjson::Value(RetainedEvent.m_strPayload.c_str(), Allocator), Allocator);
			}

			Event.AddMember("params", Params, Allocator);
			QueueSSEEvent(SerializeJSON(Event));
			QueueSSEEvent("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/resources/updated\",\"params\":{\"uri\":\"sourcejs://events/recent\"}}");
		} catch (...) {
		}
	}

	void MCPServer::Impl::RecordAudit(std::string strOperation, std::string strPrincipal, std::string strArgumentHash, const int nStatusCode, const std::uint64_t unDurationMilliseconds, std::string strDenialReason) noexcept try {
		constexpr std::size_t kAuditRecordLimit = 256;

		const bool bSuccess = (nStatusCode >= 200) && (nStatusCode < 400);
		AuditRecord Record { 0, 0, 0, 0, unDurationMilliseconds, std::move(strOperation), std::move(strPrincipal), std::move(strArgumentHash), std::move(strDenialReason), nStatusCode, bSuccess };
		std::filesystem::path PathAuditFile {};
		{
			std::scoped_lock AuditGuard(m_Mutex);
			if (m_unNextAuditID == std::numeric_limits<std::uint64_t>::max()) {
				return;
			}

			Record.m_unID = m_unNextAuditID;
			Record.m_unTimestamp = GetUnixMilliseconds();
			Record.m_unServerGeneration = m_unServerGeneration;
			Record.m_unMapGeneration = m_unMapGeneration;
			PathAuditFile = m_PathAuditFile;
			m_deqAudit.push_back(Record);
			++m_unNextAuditID;

			if (m_deqAudit.size() > kAuditRecordLimit) {
				m_deqAudit.pop_front();
			}
		}

		if (!PathAuditFile.empty()) {
			try {
				rapidjson::Document AuditDocument(rapidjson::kObjectType);
				rapidjson::Document::AllocatorType& Allocator = AuditDocument.GetAllocator();
				AuditDocument.AddMember("id", Record.m_unID, Allocator);
				AuditDocument.AddMember("timestamp_ms", Record.m_unTimestamp, Allocator);
				AuditDocument.AddMember("server_generation", Record.m_unServerGeneration, Allocator);
				AuditDocument.AddMember("map_generation", Record.m_unMapGeneration, Allocator);
				AuditDocument.AddMember("duration_ms", Record.m_unDurationMilliseconds, Allocator);
				AuditDocument.AddMember("operation", rapidjson::Value(Record.m_strOperation.c_str(), Allocator), Allocator);
				AuditDocument.AddMember("principal", rapidjson::Value(Record.m_strPrincipal.c_str(), Allocator), Allocator);
				AuditDocument.AddMember("argument_hash", rapidjson::Value(Record.m_strArgumentHash.c_str(), Allocator), Allocator);
				AuditDocument.AddMember("denial_reason", rapidjson::Value(Record.m_strDenialReason.c_str(), Allocator), Allocator);
				AuditDocument.AddMember("status", Record.m_nStatusCode, Allocator);
				AuditDocument.AddMember("ok", Record.m_bSuccess, Allocator);
				std::string const strAuditLine = SerializeJSON(AuditDocument) + '\n';

				std::ofstream AuditStream(PathAuditFile, std::ios::app);

				if (AuditStream) {
					AuditStream << strAuditLine;
					AuditStream.close();
				}

				if (!AuditStream) {
					SetError("MCP audit record could not be appended.");
				}
			} catch (...) {
			}
		}

		rapidjson::Document EventPayload(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = EventPayload.GetAllocator();
		EventPayload.AddMember("audit_id", Record.m_unID, Allocator);
		EventPayload.AddMember("operation", rapidjson::Value(Record.m_strOperation.c_str(), Allocator), Allocator);
		EventPayload.AddMember("principal", rapidjson::Value(Record.m_strPrincipal.c_str(), Allocator), Allocator);
		EventPayload.AddMember("status", Record.m_nStatusCode, Allocator);
		EventPayload.AddMember("duration_ms", Record.m_unDurationMilliseconds, Allocator);
		EventPayload.AddMember("ok", Record.m_bSuccess, Allocator);
		RecordEvent("audit.recorded", "mcp", SerializeJSON(EventPayload));
	} catch (...) {
	}

	void MCPServer::Impl::RefreshGenerations() noexcept try {
		constexpr std::size_t kMapHistoryLimit = 256;

		CGlobalVars* const pGlobals = m_pEngineInterfaces ? m_pEngineInterfaces->GetGlobalVariables() : nullptr;
		char const* const pszCurrentMap = (pGlobals && (pGlobals->mapname != NULL_STRING)) ? STRING(pGlobals->mapname) : nullptr;
		if (!pszCurrentMap || !pszCurrentMap[0]) {
			return;
		}

		std::string const strCurrentMap = pszCurrentMap;
		bool bMapChanged = false;
		std::uint64_t unMapGeneration = 0;
		{
			std::scoped_lock MapGuard(m_Mutex);
			if (strCurrentMap == m_strObservedMap) {
				return;
			}

			bMapChanged = !m_strObservedMap.empty();
			if (bMapChanged && (m_unMapGeneration == std::numeric_limits<std::uint64_t>::max())) {
				return;
			}

			unMapGeneration = m_unMapGeneration + (bMapChanged ? 1 : 0);
			std::string strObservedMap = strCurrentMap;
			m_deqMapHistory.push_back(MapHistoryRecord { strCurrentMap, unMapGeneration });
			m_strObservedMap = std::move(strObservedMap);
			m_unMapGeneration = unMapGeneration;

			if (m_deqMapHistory.size() > kMapHistoryLimit) {
				m_deqMapHistory.pop_front();
			}
		}

		if (!bMapChanged) {
			return;
		}

		rapidjson::Document EventPayload(rapidjson::kObjectType);
		rapidjson::Document::AllocatorType& Allocator = EventPayload.GetAllocator();
		EventPayload.AddMember("map", rapidjson::Value(strCurrentMap.c_str(), Allocator), Allocator);
		EventPayload.AddMember("map_generation", unMapGeneration, Allocator);
		RecordEvent("map.changed", "engine", SerializeJSON(EventPayload));
	} catch (...) {
	}

	std::string MCPServer::Impl::BuildResponse(std::string const& strBody, std::string const& strClientID, int& nStatusCodeOut, const bool bReadAuthenticated, const bool bObserveAuthenticated, const bool bAdministratorAuthenticated, const bool bControlAuthenticated, const bool bModerateAuthenticated, const bool bNativeAuthenticated, const bool bRootAuthenticated) noexcept {
		nStatusCodeOut = HTTP_OK;
		try {
			rapidjson::Document Request {};
			if (Request.Parse(strBody.data(), strBody.size()).HasParseError() || !Request.IsObject()) {
				rapidjson::Document Response = MakeResponse(nullptr);
				AddErrorResponse(Response, -32700, "Invalid JSON.");
				return SerializeJSON(Response);
			}

			auto itRequestID = Request.FindMember("id");
			rapidjson::Value const* const pRequestID = (itRequestID != Request.MemberEnd()) ? &itRequestID->value : nullptr;
			auto itMethod = Request.FindMember("method");
			if ((itMethod == Request.MemberEnd()) || !itMethod->value.IsString()) {
				rapidjson::Document Response = MakeResponse(pRequestID);
				AddErrorResponse(Response, -32600, "Invalid request.");
				return SerializeJSON(Response);
			}

			std::string_view const strvMethod(itMethod->value.GetString(), itMethod->value.GetStringLength());
			if (strvMethod == "ping") {
				rapidjson::Document Response = MakeResponse(pRequestID);
				rapidjson::Value Result(rapidjson::kObjectType);
				Response.AddMember("result", Result, Response.GetAllocator());

				return SerializeJSON(Response);
			}

			if (strvMethod == "initialize") {
				rapidjson::Document Response = MakeResponse(pRequestID);
				rapidjson::Document::AllocatorType& Allocator = Response.GetAllocator();

				rapidjson::Value ToolCapabilities(rapidjson::kObjectType);
				ToolCapabilities.AddMember("listChanged", true, Allocator);

				rapidjson::Value ResourceCapabilities(rapidjson::kObjectType);
				ResourceCapabilities.AddMember("subscribe", true, Allocator);

				rapidjson::Value Capabilities(rapidjson::kObjectType);
				Capabilities.AddMember("tools", ToolCapabilities, Allocator);
				Capabilities.AddMember("resources", ResourceCapabilities, Allocator);
				Capabilities.AddMember("prompts", rapidjson::Value(rapidjson::kObjectType), Allocator);

				rapidjson::Value ServerInformation(rapidjson::kObjectType);
				ServerInformation.AddMember("name", "sourcejs", Allocator);
				ServerInformation.AddMember("version", SOURCEJS_VERSION, Allocator);

				rapidjson::Value Result(rapidjson::kObjectType);
				Result.AddMember("protocolVersion", kProtocolVersion, Allocator);
				Result.AddMember("capabilities", Capabilities, Allocator);
				Result.AddMember("serverInfo", ServerInformation, Allocator);
				Response.AddMember("result", Result, Allocator);

				return SerializeJSON(Response);
			}

			if (strvMethod == "notifications/initialized") {
				nStatusCodeOut = HTTP_ACCEPTED;
				return {};
			}

			if (strvMethod == "tools/list") {
				rapidjson::Document Response = MakeResponse(pRequestID);
				rapidjson::Document::AllocatorType& Allocator = Response.GetAllocator();
				rapidjson::Value Tools(rapidjson::kArrayType);
				AddTool(Tools, Allocator, "mcp.status", "Read MCP listener status.", MakeEmptyObjectSchema(Allocator), MakeStatusOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "mcp.auth.status", "Read MCP authentication status.", MakeEmptyObjectSchema(Allocator), MakeAuthStatusOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "mcp.auth.rotate", "Rotate the in-memory MCP bearer token. The new token is printed only to the server console.", MakeConfirmOnlyInputSchema(Allocator), MakeRecordOutputSchema(Allocator), false);
				AddTool(Tools, Allocator, "sourcejs.auth.status", "Read SourceJS authentication manager status.", MakeEmptyObjectSchema(Allocator), MakeSourceJSAuthStatusOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.auth.players.list", "List SourceJS player authorization records. Requires administrator MCP access.", MakeAuthPlayerListInputSchema(Allocator), MakeListOutputSchema(Allocator, "players"), true);
				AddTool(Tools, Allocator, "sourcejs.auth.parents.list", "List SourceJS parent authorization records. Requires administrator MCP access.", MakeAuthParentListInputSchema(Allocator), MakeListOutputSchema(Allocator, "parents"), true);
				AddTool(Tools, Allocator, "sourcejs.auth.players.grant", "Grant a SourceJS permission to a player subject. Requires administrator MCP access.", MakeAuthPlayerPermissionInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.auth.players.revoke", "Revoke a SourceJS permission from a player subject. Requires administrator MCP access.", MakeAuthPlayerPermissionInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.auth.players.add_parent", "Attach a SourceJS parent to a player subject. Requires administrator MCP access.", MakeAuthPlayerParentInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.auth.players.remove_parent", "Detach a SourceJS parent from a player subject. Requires administrator MCP access.", MakeAuthPlayerParentInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.auth.parents.grant", "Grant a SourceJS permission to a parent. Requires administrator MCP access.", MakeAuthParentPermissionInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.auth.parents.add_parent", "Attach an inherited parent. Requires administrator MCP access.", MakeAuthParentParentInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.auth.parents.remove_parent", "Detach an inherited parent. Requires administrator MCP access.", MakeAuthParentParentInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.auth.reload", "Reload SourceJS authentication files. Requires administrator MCP access.", MakeConfirmOnlyInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.files.list", "List bounded files under an allowlisted SourceJS root. Parameters: root, path, recursive, limit and cursor. Returns entries with path, directory, size and next_cursor. Requires sourcejs.admin MCP scope.", MakeFileListInputSchema(Allocator), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.files.read", "Read bounded UTF-8 text from an allowlisted SourceJS file. Parameters: root, path, offset and length. Returns root, path, offset, length and content. Requires sourcejs.admin MCP scope.", MakeFileReadInputSchema(Allocator), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.files.write", "Write bounded UTF-8 text under an allowlisted writable SourceJS root. Parameters: root, path, content, atomic and confirm_token. Returns ok. Requires sourcejs.admin MCP scope.", MakeFileWriteInputSchema(Allocator, false), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.files.delete", "Delete one file under an allowlisted writable SourceJS root. Parameters: root, path and confirm_token. Returns ok. Requires sourcejs.root MCP scope.", MakeFileWriteInputSchema(Allocator, true), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.config.list", "List bounded JSON configuration files under addons/sourcejs/configs. Parameters: section, limit and cursor. Returns entries and next_cursor. Requires sourcejs.read MCP scope.", MakeConfigListInputSchema(Allocator), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.config.get", "Read one JSON configuration key using a dotted key path. Parameters: section and key. Returns section, key, found and value. Requires sourcejs.read MCP scope.", MakeConfigGetInputSchema(Allocator, false), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.config.set", "Set one JSON configuration key using a dotted key path. Parameters: section, key, value and confirm_token. Returns ok. Requires sourcejs.admin MCP scope.", MakeConfigGetInputSchema(Allocator, true), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.config.reload", "Validate and reload one JSON configuration section. Parameters: section and confirm_token. Returns ok. Requires sourcejs.admin MCP scope.", MakeConfigReloadInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.minifastdl.status", "Read MiniFastDL HTTP status.", MakeEmptyObjectSchema(Allocator), MakeMiniFastDLStatusOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.minifastdl.enable", "Enable the MiniFastDL HTTP listener. Requires administrator MCP access.", MakeMiniFastDLEnableInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.minifastdl.disable", "Disable the MiniFastDL HTTP listener. Requires administrator MCP access.", MakeConfirmOnlyInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.profiler.status", "Read SourceJS profiler status.", MakeEmptyObjectSchema(Allocator), MakeProfilerStatusOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.profiler.v8.status", "Read V8 CPU profiler status.", MakeEmptyObjectSchema(Allocator), MakeV8ProfilerStatusOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.profiler.v8.start", "Start a V8 CPU profile for one loaded plugin. Requires administrator MCP access.", MakeV8ProfilerStartInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.profiler.v8.stop", "Stop the active V8 CPU profile. Requires administrator MCP access.", MakeConfirmOnlyInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.profiler.tracy.status", "Read Tracy profiler status.", MakeEmptyObjectSchema(Allocator), MakeTracyStatusOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.profiler.tracy.enable", "Enable the Tracy profiler. Requires administrator MCP access.", MakeConfirmOnlyInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.profiler.tracy.disable", "Disable the Tracy profiler. Requires administrator MCP access.", MakeConfirmOnlyInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.profiler.top", "Read the top entries from the most recent SourceJS profiler capture.", MakeProfilerReportInputSchema(Allocator, false), MakeProfilerReportOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.profiler.show", "Read profiler zones for one plugin from the most recent capture.", MakeProfilerReportInputSchema(Allocator, true), MakeProfilerReportOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.profiler.export", "Export the most recent SourceJS profiler capture. Requires administrator MCP access.", MakeProfilerExportInputSchema(Allocator), MakeProfilerExportOutputSchema(Allocator), false);
				AddTool(Tools, Allocator, "sourcejs.profiler.start", "Start the SourceJS profiler. Requires administrator MCP access.", MakeProfilerStartInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.profiler.stop", "Stop the SourceJS profiler. Requires administrator MCP access.", MakeConfirmOnlyInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.profiler.reset", "Reset completed profiler data. Requires administrator MCP access.", MakeConfirmOnlyInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "mcp.clients.list", "List connected MCP clients.", MakeLimitCursorInputSchema(Allocator), MakeListOutputSchema(Allocator, "clients"), true);
				AddTool(Tools, Allocator, "mcp.clients.get", "Read one connected MCP client.", MakeClientGetInputSchema(Allocator), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "mcp.clients.revoke", "Revoke an MCP client identifier. Requires sourcejs.admin MCP scope.", MakeClientRevokeInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "mcp.policy.get", "Read the active MCP policy.", MakeEmptyObjectSchema(Allocator), MakePolicyOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "mcp.policy.reload", "Reload the active MCP policy. Requires sourcejs.admin MCP scope.", MakeConfirmOnlyInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "mcp.audit.query", "Read recent MCP audit records with bounded filters.", MakeAuditQueryInputSchema(Allocator), MakeListOutputSchema(Allocator, "records"), true);
				AddTool(Tools, Allocator, "sourcejs.status", "Read SourceJS runtime status.", MakeEmptyObjectSchema(Allocator), MakeVersionOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.capabilities", "Read the complete SourceJS MCP capability registry. Parameters: include_optional and include_permissions. Returns tools, resources and prompts.", MakeCapabilitiesInputSchema(Allocator), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.api.search", "Search the bounded SourceJS API module registry. Parameters: query, optional module, kind and limit. Returns matches and next_cursor.", MakeAPISearchInputSchema(Allocator), MakeListOutputSchema(Allocator, "matches"), true);
				AddTool(Tools, Allocator, "sourcejs.api.read", "Inspect one SourceJS API module through the runtime. Parameters: module, optional section and include_examples. Returns the module inspection record.", MakeAPIReadInputSchema(Allocator), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.operations.get", "Read a SourceJS MCP operation record.", MakeOperationGetInputSchema(Allocator), MakeOperationOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.operations.cancel", "Cancel a running SourceJS MCP operation. Parameters: operation_id, reason and confirm_token. Returns ok and operation_id.", MakeOperationCancelInputSchema(Allocator), MakeRecordOutputSchema(Allocator), false);
				AddTool(Tools, Allocator, "sourcejs.version", "Read SourceJS version information.", MakeEmptyObjectSchema(Allocator), MakeVersionOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.modules.list", "List registered native SourceJS modules.", MakeLimitCursorInputSchema(Allocator), MakeStringListOutputSchema(Allocator, "modules"), true);
				AddTool(Tools, Allocator, "sourcejs.commands.list", "List SourceJS server commands.", MakeLimitCursorInputSchema(Allocator), MakeStringListOutputSchema(Allocator, "commands"), true);
				AddTool(Tools, Allocator, "sourcejs.commands.describe", "Describe one SourceJS or engine server command.", MakeNameObjectSchema(Allocator), MakeCommandDescribeOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.commands.execute", "Execute a SourceJS server command. Requires sourcejs.control MCP scope.", MakeCommandExecuteInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.listeners.list", "List SourceJS listener manager records. Parameters: none. Returns listener_id, topic, count and initialized state. Requires sourcejs.read MCP scope.", MakeEmptyObjectSchema(Allocator), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.listeners.remove", "Clear one SourceJS listener manager. Parameters: listener_id and confirm_token. Returns ok. Requires sourcejs.admin MCP scope.", MakeListenerRemoveInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.events.catalog", "List SourceJS event topics.", MakeEmptyObjectSchema(Allocator), MakeStringListOutputSchema(Allocator, "topics"), true);
				AddTool(Tools, Allocator, "sourcejs.events.query", "Read recent audit-backed SourceJS events.", MakeEventQueryInputSchema(Allocator), MakeListOutputSchema(Allocator, "events"), true);
				AddTool(Tools, Allocator, "sourcejs.events.replay", "Replay recent audit-backed SourceJS events.", MakeEventReplayInputSchema(Allocator), MakeListOutputSchema(Allocator, "events"), true);
				AddTool(Tools, Allocator, "sourcejs.events.emit", "Emit a SourceJS MCP event notification. Requires sourcejs.control MCP scope.", MakeEventEmitInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.errors.read", "Read the most recent SourceJS error state.", MakeEmptyObjectSchema(Allocator), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.logs.read", "Read bounded recent SourceJS log lines.", MakeLimitInputSchema(Allocator), MakeStringListOutputSchema(Allocator, "lines"), true);
				AddTool(Tools, Allocator, "sourcejs.gamedata.list", "List packaged SourceMod GameData files. Parameters: filter, limit and cursor. Returns bounded file records and next_cursor. Requires sourcejs.native MCP scope.", MakeGameDataListInputSchema(Allocator), MakeListOutputSchema(Allocator, "files"), true);
				AddTool(Tools, Allocator, "sourcejs.gamedata.resolve", "Resolve a GameData file through the SourceJS memory manager. Parameters: name, platform and branch. Returns bounded resolved paths. Requires sourcejs.native MCP scope.", MakeGameDataResolveInputSchema(Allocator), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.memory.address.issue", "Issue an opaque address handle from a GameData signature. Parameters: file, address_name and confirm_token. Returns an opaque address_ref and generations. Requires sourcejs.native MCP scope and native policy.", MakeMemoryAddressIssueInputSchema(Allocator), MakeNativeHandleOutputSchema(Allocator), false);
				AddTool(Tools, Allocator, "sourcejs.memory.read", "Read a bounded value through an opaque address handle. Parameters: address_ref, offset, format and length for strings. Returns the decoded value. Requires sourcejs.native MCP scope and native policy.", MakeMemoryReadInputSchema(Allocator, false), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.memory.write", "Write a bounded value through an opaque address handle. Parameters: address_ref, offset, format, value and confirm_token. Returns ok. Requires sourcejs.native MCP scope and native policy.", MakeMemoryReadInputSchema(Allocator, true), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.memory.call", "Call a bounded native function through an opaque address handle. Parameters: address_ref, calling_convention, argument_types, arguments, return_type and confirm_token. Returns the JSON-converted result. Requires sourcejs.native MCP scope and native policy.", MakeMemoryCallInputSchema(Allocator), MakeRecordOutputSchema(Allocator), false);
				AddTool(Tools, Allocator, "sourcejs.hooks.create", "Create a native pre or post hook for an exact known GameData signature. Parameters: address_ref, hook_type, calling_convention, argument_types, return_type and confirm_token. Returns id, address, trampoline_address, hook_type and callback_mode. The MCP callback is a bounded no-op, and this operation must not be used to probe unknown ABIs. Requires sourcejs.native MCP scope and native policy.", MakeMemoryHookCreateInputSchema(Allocator), MakeMemoryHookOutputSchema(Allocator), false);
				AddTool(Tools, Allocator, "sourcejs.hooks.list", "List SourceJS and native hook observations.", MakeEmptyObjectSchema(Allocator), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.hooks.enable", "Re-enable a validated native hook after a global hook pause. Parameters: hook_id and confirm_token. Returns enabled state. Requires sourcejs.native MCP scope.", MakeHookEnableInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.hooks.disable", "Disable one native memory hook. Requires sourcejs.native MCP scope and native policy.", MakeHookDisableInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.native.handles.list", "List opaque native handles. Parameters: none. Returns handles with validity and runtime generations. Requires native policy.", MakeEmptyObjectSchema(Allocator), MakeNativeHandleListOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.native.handle.issue", "Issue an opaque entity native handle. Parameters: entity_index and serial. Returns handle, entity reference, generations and validity. Requires sourcejs.native MCP scope and native policy.", MakeNativeHandleIssueInputSchema(Allocator), MakeNativeHandleOutputSchema(Allocator), false);
				AddTool(Tools, Allocator, "sourcejs.native.handle.validate", "Validate an opaque native handle. Parameters: handle. Returns handle metadata, generations and valid. Requires sourcejs.native MCP scope and native policy.", MakeNativeHandleValidateInputSchema(Allocator), MakeNativeHandleOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.runtime.evaluate", "Execute JavaScript in the SourceJS V8 runtime. Requires sourcejs.root MCP scope.", MakeEvaluateInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.runtime.call", "Call a SourceJS module export with JSON arguments. Requires sourcejs.root MCP scope.", MakeRuntimeCallInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.runtime.inspect", "Inspect a SourceJS module export.", MakeRuntimeInspectInputSchema(Allocator), MakeRuntimeInspectOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.runtime.gc", "Request a V8 low-memory garbage collection cycle. Requires administrator MCP access.", MakeRuntimeGCInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.runtime.snapshot", "Capture a JSON snapshot of SourceJS runtime state. Parameters: include_modules, include_plugins, optional relative destination and confirm_token. Returns status, version and selected runtime records.", MakeRuntimeSnapshotInputSchema(Allocator), MakeRecordOutputSchema(Allocator), false);
				AddTool(Tools, Allocator, "engine.console.execute", "Execute a Source Engine server command. Requires sourcejs.control MCP scope.", MakeConsoleExecuteInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.console.history", "Read recent MCP-issued Source Engine console commands.", MakeConsoleHistoryInputSchema(Allocator), MakeListOutputSchema(Allocator, "commands"), true);
				AddTool(Tools, Allocator, "engine.console.clear", "Clear MCP-issued Source Engine console command history. Requires administrator MCP access.", MakeConfirmOnlyInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.map.change", "Change the current Source Engine map. Requires sourcejs.control MCP scope.", MakeMapChangeInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.map.set_next", "Set the next Source Engine map. Requires sourcejs.control MCP scope.", MakeMapChangeInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.map.reload_cycle", "Reload the Source Engine map cycle file. Requires sourcejs.control MCP scope.", MakeMapCycleFileInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.cvars.list", "List engine ConVars.", MakeCVarListInputSchema(Allocator), MakeListOutputSchema(Allocator, "cvars"), true);
				AddTool(Tools, Allocator, "engine.cvars.get", "Read one engine ConVar.", MakeCVarGetInputSchema(Allocator), MakeCVarOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "engine.cvars.describe", "Describe one engine ConVar.", MakeCVarGetInputSchema(Allocator), MakeCVarOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "engine.cvars.set", "Set one engine ConVar.", MakeCVarSetInputSchema(Allocator), MakeCVarOutputSchema(Allocator), false);
				AddTool(Tools, Allocator, "engine.cvars.reset", "Reset one engine ConVar.", MakeNameObjectSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.stringtables.list", "List engine string tables.", MakeStringTableListInputSchema(Allocator), MakeListOutputSchema(Allocator, "tables"), true);
				AddTool(Tools, Allocator, "engine.stringtables.get", "Read one engine string table entry.", MakeStringTableGetInputSchema(Allocator), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "engine.stringtables.add", "Add an entry to an engine string table. Requires sourcejs.control MCP scope.", MakeStringTableAddInputSchema(Allocator), MakeRecordOutputSchema(Allocator), false);
				AddTool(Tools, Allocator, "engine.downloads.list", "List currently published MiniFastDL download assets.", MakeStringTableListInputSchema(Allocator), MakeListOutputSchema(Allocator, "downloads"), true);
				AddTool(Tools, Allocator, "engine.server.status", "Read live Source Engine server status.", MakeEmptyObjectSchema(Allocator), MakeServerStatusOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "engine.server.info", "Read Source Engine server information.", MakeEmptyObjectSchema(Allocator), MakeServerStatusOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "engine.players.list", "List connected Source Engine players.", MakeLimitCursorInputSchema(Allocator), MakeListOutputSchema(Allocator, "players"), true);
				AddTool(Tools, Allocator, "engine.players.get", "Read one connected Source Engine player.", MakePlayerReferenceInputSchema(Allocator), MakePlayerOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "engine.players.find", "Find connected Source Engine players by name.", MakePlayerFindInputSchema(Allocator), MakeListOutputSchema(Allocator, "players"), true);
				AddTool(Tools, Allocator, "engine.players.message", "Send a message to one player. Requires sourcejs.moderate MCP scope.", MakePlayerMessageInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.players.message_many", "Send a message to up to 64 players. Requires sourcejs.moderate MCP scope.", MakePlayerManyMessageInputSchema(Allocator), MakeRecordOutputSchema(Allocator), false);
				AddTool(Tools, Allocator, "engine.players.kick", "Kick one player. Requires sourcejs.moderate MCP scope.", MakePlayerKickInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.players.kick_many", "Kick up to 64 players. Requires sourcejs.moderate MCP scope.", MakePlayerManyKickInputSchema(Allocator), MakeRecordOutputSchema(Allocator), false);
				AddTool(Tools, Allocator, "engine.players.ban", "Ban one connected player. Requires sourcejs.moderate MCP scope.", MakePlayerBanInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.players.ban_many", "Ban up to 64 connected players. Requires sourcejs.moderate MCP scope.", MakePlayerManyBanInputSchema(Allocator), MakeRecordOutputSchema(Allocator), false);
				AddTool(Tools, Allocator, "engine.players.unban", "Remove a Source Engine network ban. Requires sourcejs.moderate MCP scope.", MakePlayerUnbanInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.players.rename", "Rename one connected player. Requires sourcejs.moderate MCP scope.", MakePlayerRenameInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.players.slay", "Slay one connected player. Requires sourcejs.moderate MCP scope.", MakePlayerActionInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.players.slap", "Slap one connected player. Requires sourcejs.moderate MCP scope.", MakePlayerSlapInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.players.voice", "Set listening or proximity voice state for up to 64 receiver and sender pairs. Parameters: targets and action. Returns ok and applied_count. Requires sourcejs.moderate MCP scope.", MakePlayerVoiceActionInputSchema(Allocator), MakeRecordOutputSchema(Allocator), false);
				AddTool(Tools, Allocator, "engine.players.voice_set", "Set one receiver's listening state for one sender. Requires sourcejs.moderate MCP scope.", MakePlayerVoiceInputSchema(Allocator, false), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.players.voice_proximity", "Set one receiver's proximity voice mode for one sender. Requires sourcejs.moderate MCP scope.", MakePlayerVoiceInputSchema(Allocator, true), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.players.chat", "Send a chat command through one connected player. Requires sourcejs.moderate MCP scope.", MakePlayerChatInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.messages.send", "Send a bounded SayText, SayText2 or client-console user message. Parameters: message_type, recipient_indices, message, sender_index and chat. Returns ok. Requires sourcejs.control MCP scope.", MakeMessageSendInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.sound.play", "Emit a precached sound to selected recipients. Requires sourcejs.control MCP scope.", MakeSoundPlayInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.effects.particle", "Create a bounded particle temporary entity effect. Parameters: effect, origin, angles, fields, targets, delay_seconds, reliable and confirm_token. Returns ok. Requires sourcejs.control MCP scope.", MakeParticleEffectInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.effects.temp_entity", "Create one Source Engine temporary entity effect. Requires sourcejs.control MCP scope.", MakeTemporaryEntityInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.precache.add", "Precache one model, generic file, decal or sound. Requires sourcejs.control MCP scope.", MakePrecacheAddInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.entities.list", "List active Source Engine entities.", MakeLimitCursorInputSchema(Allocator), MakeListOutputSchema(Allocator, "entities"), true);
				AddTool(Tools, Allocator, "engine.entities.find", "Find active Source Engine entities by class name or class filter.", MakeEntityFindInputSchema(Allocator), MakeListOutputSchema(Allocator, "entities"), true);
				AddTool(Tools, Allocator, "engine.entities.get", "Read one Source Engine entity.", MakeEntityReferenceInputSchema(Allocator), MakeEntityOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "engine.entities.details", "Read SourceJS datamap, input, output and keyvalue details for one entity.", MakeEntityReferenceInputSchema(Allocator), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "engine.entities.remove", "Remove one Source Engine entity. Requires sourcejs.control MCP scope.", MakeEntityRemoveInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.entities.spawn", "Spawn one Source Engine entity by class name. Requires sourcejs.control MCP scope.", MakeEntitySpawnInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.entities.read_prop", "Read one entity keyvalue property.", MakeEntityReadPropertyInputSchema(Allocator), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "engine.entities.write_prop", "Write one entity keyvalue property. Requires sourcejs.control MCP scope.", MakeEntityWritePropertyInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.entities.input", "Call one SourceJS entity input. Requires sourcejs.control MCP scope.", MakeEntityInputInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.entities.teleport", "Teleport an entity through SourceJS datamap transform fields. Parameters: entity_index, serial, origin, angles, velocity and confirm_token. Returns ok. Requires sourcejs.control MCP scope.", MakeEntityTeleportInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.entities.fire_output", "Fire one entity output through the SourceJS entity output API. Parameters: entity_index, serial, output, value, delay_seconds and confirm_token. Returns ok. Requires sourcejs.control MCP scope.", MakeEntityFireOutputInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.entities.write_datamap", "Write one SourceJS entity datamap property. Requires sourcejs.control MCP scope.", MakeEntityDataMapWriteInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.map.current", "Read the current map.", MakeEmptyObjectSchema(Allocator), MakeMapCurrentOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "engine.map.list", "List installed and valid Source Engine maps.", MakeMapListInputSchema(Allocator), MakeMapListOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "engine.map.history", "Read recent Source Engine map transitions.", MakeLimitCursorInputSchema(Allocator), MakeListOutputSchema(Allocator, "maps"), true);
				AddTool(Tools, Allocator, "engine.round.status", "Read the current round and pause capability status.", MakeEmptyObjectSchema(Allocator), MakeRoundStatusOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "engine.round.restart", "Restart the current round after an optional delay. Requires sourcejs.control MCP scope.", MakeDelayInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.server.pause", "Pause the Source Engine server for an optional duration. Requires sourcejs.control MCP scope.", MakeDurationInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "engine.server.unpause", "Resume the Source Engine server. Requires sourcejs.control MCP scope.", MakeConfirmOnlyInputSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.selfcheck", "Run the SourceJS self-check.", MakeEmptyObjectSchema(Allocator), MakeBooleanOutputSchema(Allocator, "passed"), false);
				AddTool(Tools, Allocator, "sourcejs.plugins.list", "List SourceJS plugins.", MakeLimitCursorInputSchema(Allocator), MakeListOutputSchema(Allocator, "plugins"), true);
				AddTool(Tools, Allocator, "sourcejs.plugins.get", "Read one SourceJS plugin record.", MakeNameObjectSchema(Allocator), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.plugins.load", "Load a SourceJS plugin.", MakeNameObjectSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.plugins.unload", "Unload a SourceJS plugin.", MakeNameObjectSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.plugins.reload", "Reload a SourceJS plugin.", MakeNameObjectSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.plugins.enable", "Enable a SourceJS plugin.", MakeNameObjectSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.plugins.disable", "Disable a SourceJS plugin.", MakeNameObjectSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.plugins.reload_all", "Reload all SourceJS plugins and report per-plugin results.", MakeEmptyObjectSchema(Allocator), MakeRecordOutputSchema(Allocator), false);
				AddTool(Tools, Allocator, "sourcejs.extensions.list", "List SourceJS extensions.", MakeLimitCursorInputSchema(Allocator), MakeListOutputSchema(Allocator, "extensions"), true);
				AddTool(Tools, Allocator, "sourcejs.extensions.get", "Read one SourceJS extension record.", MakeNameObjectSchema(Allocator), MakeRecordOutputSchema(Allocator), true);
				AddTool(Tools, Allocator, "sourcejs.extensions.load", "Load a SourceJS extension.", MakeNameObjectSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.extensions.unload", "Unload a SourceJS extension.", MakeNameObjectSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.extensions.reload", "Reload a SourceJS extension.", MakeNameObjectSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.extensions.enable", "Enable a SourceJS extension.", MakeNameObjectSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.extensions.disable", "Disable a SourceJS extension.", MakeNameObjectSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);
				AddTool(Tools, Allocator, "sourcejs.extensions.reload_all", "Reload all SourceJS extensions.", MakeEmptyObjectSchema(Allocator), MakeBooleanOutputSchema(Allocator, "ok"), false);

				for (auto const& Record : m_vecDynamicTools) {
					AddDynamicTool(Tools, Allocator, Record);
				}

				std::unordered_map<std::string, std::string> umapToolInputSchemas {};
				umapToolInputSchemas.reserve(Tools.Size());
				for (auto const& Tool : Tools.GetArray()) {
					if (!Tool.IsObject()) {
						continue;
					}

					auto itName = Tool.FindMember("name");
					auto itInputSchema = Tool.FindMember("inputSchema");
					if ((itName == Tool.MemberEnd()) || !itName->value.IsString() || (itInputSchema == Tool.MemberEnd()) || !itInputSchema->value.IsObject()) {
						continue;
					}

					umapToolInputSchemas.insert_or_assign(itName->value.GetString(), SerializeJSONValue(itInputSchema->value));
				}

				{
					std::scoped_lock SchemaGuard(m_Mutex);
					m_umapToolInputSchemas.swap(umapToolInputSchemas);
				}

				rapidjson::Value Result(rapidjson::kObjectType);
				Result.AddMember("tools", Tools, Allocator);
				Response.AddMember("result", Result, Allocator);

				return SerializeJSON(Response);
			}

			if (strvMethod == "resources/list") {
				rapidjson::Document Response = MakeResponse(pRequestID);
				rapidjson::Document::AllocatorType& Allocator = Response.GetAllocator();
				rapidjson::Value Resources(rapidjson::kArrayType);
				AddResource(Resources, Allocator, "mcp://status", "MCP listener status", "application/json");
				AddResource(Resources, Allocator, "sourcejs://status", "SourceJS status", "application/json");
				AddResource(Resources, Allocator, "sourcejs://version", "SourceJS version", "application/json");
				AddResource(Resources, Allocator, "sourcejs://runtime/snapshot", "SourceJS runtime snapshot", "application/json");
				AddResource(Resources, Allocator, "sourcejs://plugins", "SourceJS plugins", "application/json");
				AddResource(Resources, Allocator, "sourcejs://auth/players", "SourceJS player permissions", "application/json");
				AddResource(Resources, Allocator, "sourcejs://auth/parents", "SourceJS parent permissions", "application/json");
				AddResource(Resources, Allocator, "sourcejs://profiler/status", "SourceJS profiler status", "application/json");
				AddResource(Resources, Allocator, "sourcejs://extensions", "SourceJS extensions", "application/json");
				AddResource(Resources, Allocator, "sourcejs://runtime/modules", "SourceJS native modules", "application/json");
				AddResource(Resources, Allocator, "sourcejs://server/commands", "SourceJS server commands", "application/json");
				AddResource(Resources, Allocator, "sourcejs://events/catalog", "SourceJS event catalog", "application/json");
				AddResource(Resources, Allocator, "sourcejs://events/recent", "Recent SourceJS events", "application/json");
				AddResource(Resources, Allocator, "sourcejs://errors/recent", "Recent SourceJS error state", "application/json");
				AddResource(Resources, Allocator, "sourcejs://logs/recent", "Recent SourceJS log lines", "application/json");
				AddResource(Resources, Allocator, "sourcejs://server/info", "Source Engine server information", "application/json");
				AddResource(Resources, Allocator, "sourcejs://server/stringtables", "Source Engine string tables", "application/json");
				AddResource(Resources, Allocator, "sourcejs://server/downloads", "MiniFastDL downloads", "application/json");
				AddResource(Resources, Allocator, "sourcejs://hooks", "SourceJS hooks", "application/json");
				AddResource(Resources, Allocator, "sourcejs://native/handles", "Opaque SourceJS native handles", "application/json");
				AddResource(Resources, Allocator, "sourcejs://server/status", "Source Engine server status", "application/json");
				AddResource(Resources, Allocator, "sourcejs://server/players", "Source Engine players", "application/json");
				AddResource(Resources, Allocator, "sourcejs://server/entities", "Source Engine entities", "application/json");
				AddResource(Resources, Allocator, "sourcejs://server/map", "Current Source Engine map", "application/json");
				AddResource(Resources, Allocator, "sourcejs://server/map/history", "Recent Source Engine map history", "application/json");
				AddResource(Resources, Allocator, "sourcejs://server/cvars", "Engine ConVars", "application/json");
				AddResource(Resources, Allocator, "sourcejs://capabilities", "SourceJS MCP capabilities", "application/json");
				AddResource(Resources, Allocator, "mcp://clients", "MCP clients", "application/json");
				AddResource(Resources, Allocator, "mcp://auth", "MCP authentication status", "application/json");
				AddResource(Resources, Allocator, "mcp://policy", "MCP policy", "application/json");
				AddResource(Resources, Allocator, "mcp://audit/recent", "Recent MCP audit records", "application/json");

				rapidjson::Value Result(rapidjson::kObjectType);
				Result.AddMember("resources", Resources, Allocator);
				Response.AddMember("result", Result, Allocator);

				return SerializeJSON(Response);
			}

			if (strvMethod == "resources/templates/list") {
				rapidjson::Document Response = MakeResponse(pRequestID);
				rapidjson::Document::AllocatorType& Allocator = Response.GetAllocator();
				rapidjson::Value Templates(rapidjson::kArrayType);
				AddResourceTemplate(Templates, Allocator, "sourcejs://plugins/{name}", "SourceJS plugin", "A single SourceJS plugin record.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://plugins/{name}/manifest", "SourceJS plugin manifest", "A single SourceJS plugin manifest.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://plugins/{name}/state", "SourceJS plugin state", "A single SourceJS plugin state record.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://plugins/{name}/commands", "SourceJS plugin commands", "Commands registered by one SourceJS plugin.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://extensions/{name}", "SourceJS extension", "A single SourceJS extension record.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://extensions/{name}/manifest", "SourceJS extension manifest", "A single SourceJS extension manifest.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://extensions/{name}/bindings", "SourceJS extension bindings", "Bindings exported by one SourceJS extension.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://server/cvars/{name}", "Engine ConVar", "A single engine ConVar record.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://server/players/{player_ref}", "Source Engine player", "A single connected player record.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://server/players/{entity_index}", "Source Engine player", "A single connected player record.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://server/entities/{entity_index}", "Source Engine entity", "A single entity record with serial validation.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://server/entities/{entity_ref}", "Source Engine entity", "A single entity record with serial validation.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://operations/{operation_id}", "MCP operation", "A SourceJS MCP operation record.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://events/{topic}", "SourceJS event topic", "Recent events for one topic.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://logs/{channel}", "SourceJS log channel", "Recent log lines for one channel.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://errors/{channel}", "SourceJS error channel", "Recent errors for one channel.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://auth/effective/{network_id}", "Effective SourceJS permissions", "Effective permissions for one network identity.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://profiler/results/{id}", "Profiler result", "A bounded profiler result record.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://server/config/{root}/{path}", "SourceJS configuration file", "An allowlisted configuration file.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://api/module/{module}", "SourceJS module API", "A module export inspection record.", "application/json");
				AddResourceTemplate(Templates, Allocator, "sourcejs://artifacts/{artifact_id}", "SourceJS artifact", "A profiler or runtime artifact record.", "application/json");

				rapidjson::Value Result(rapidjson::kObjectType);
				Result.AddMember("resourceTemplates", Templates, Allocator);
				Response.AddMember("result", Result, Allocator);

				return SerializeJSON(Response);
			}

			if ((strvMethod == "resources/subscribe") || (strvMethod == "resources/unsubscribe")) {
				auto itParameters = Request.FindMember("params");
				rapidjson::Value const* const pParameters = ((itParameters != Request.MemberEnd()) && itParameters->value.IsObject()) ? &itParameters->value : nullptr;
				if (!pParameters || !pParameters->HasMember("uri") || !(*pParameters)["uri"].IsString()) {
					rapidjson::Document Response = MakeResponse(pRequestID);
					AddErrorResponse(Response, -32602, "The resource subscription method requires params.uri.");
					return SerializeJSON(Response);
				}

				rapidjson::Document Response = MakeResponse(pRequestID);
				rapidjson::Value Result(rapidjson::kObjectType);
				Response.AddMember("result", Result, Response.GetAllocator());
				std::string strResponse = SerializeJSON(Response);

				{
					std::scoped_lock SubscriptionGuard(m_Mutex);
					m_bResourceSubscriptions = strvMethod == "resources/subscribe";
				}

				return strResponse;
			}

			if (strvMethod == "prompts/list") {
				rapidjson::Document Response = MakeResponse(pRequestID);
				rapidjson::Document::AllocatorType& Allocator = Response.GetAllocator();
				rapidjson::Value Prompts(rapidjson::kArrayType);
				AddPrompt(Prompts, Allocator, "sourcejs.inspect_server", "Prepare a server status inspection.", { "focus", "include_logs", "include_players" });
				AddPrompt(Prompts, Allocator, "sourcejs.diagnose_runtime", "Prepare a SourceJS runtime diagnosis.", { "plugin", "extension", "from", "to" });
				AddPrompt(Prompts, Allocator, "sourcejs.inspect_plugin", "Prepare a plugin inspection.", { "name", "include_manifest", "include_logs", "include_commands" });
				AddPrompt(Prompts, Allocator, "sourcejs.inspect_extension", "Prepare an extension inspection.", { "name", "include_manifest", "include_bindings" });
				AddPrompt(Prompts, Allocator, "sourcejs.plan_plugin_reload", "Prepare a plugin reload plan.", { "name", "reason", "dry_run" });
				AddPrompt(Prompts, Allocator, "sourcejs.plan_extension_reload", "Prepare an extension reload plan.", { "name", "reason", "dry_run" });
				AddPrompt(Prompts, Allocator, "sourcejs.review_permissions", "Prepare a permission review.", { "network_id", "permission", "include_parents" });
				AddPrompt(Prompts, Allocator, "sourcejs.investigate_player", "Prepare a player investigation.", { "player_ref", "include_events", "include_permissions", "from", "to" });
				AddPrompt(Prompts, Allocator, "sourcejs.inspect_entity", "Prepare an entity inspection.", { "entity_ref", "include_datamap", "include_props", "include_outputs" });
				AddPrompt(Prompts, Allocator, "sourcejs.plan_map_change", "Prepare a map change plan.", { "map", "delay_seconds", "include_players", "include_votes" });
				AddPrompt(Prompts, Allocator, "sourcejs.tune_cvar", "Prepare a ConVar tuning review.", { "name", "goal", "include_related" });
				AddPrompt(Prompts, Allocator, "sourcejs.profile_hot_path", "Prepare a profiler investigation.", { "duration_seconds", "plugin", "include_recommendations" });
				AddPrompt(Prompts, Allocator, "sourcejs.review_mcp_access", "Prepare an MCP access review.", { "principal", "include_audit", "include_denials" });
				AddPrompt(Prompts, Allocator, "sourcejs.build_incident_report", "Prepare an incident report.", { "from", "to", "topics", "include_artifacts" });
				AddPrompt(Prompts, Allocator, "sourcejs.explain_error", "Explain a SourceJS or engine error.", { "error_code", "message", "context" });

				rapidjson::Value Result(rapidjson::kObjectType);
				Result.AddMember("prompts", Prompts, Allocator);
				Response.AddMember("result", Result, Allocator);

				return SerializeJSON(Response);
			}

			if (strvMethod == "resources/read") {
				return BuildResourceResponse(Request, pRequestID, nStatusCodeOut, bReadAuthenticated, bObserveAuthenticated, bAdministratorAuthenticated, bNativeAuthenticated);
			}

			if (strvMethod == "prompts/get") {
				return BuildPromptResponse(Request, pRequestID, nStatusCodeOut, bReadAuthenticated, bObserveAuthenticated, bAdministratorAuthenticated, bControlAuthenticated);
			}

			if (strvMethod == "tools/call") {
				return BuildToolCallResponse(Request, strClientID, pRequestID, nStatusCodeOut, bReadAuthenticated, bObserveAuthenticated, bAdministratorAuthenticated, bControlAuthenticated, bModerateAuthenticated, bNativeAuthenticated, bRootAuthenticated);
			}

			rapidjson::Document Response = MakeResponse(pRequestID);
			AddErrorResponse(Response, -32601, "Method not found.");
			return SerializeJSON(Response);
		} catch (...) {
			try {
				rapidjson::Document Response = MakeResponse(nullptr);
				AddErrorResponse(Response, -32603, "Internal MCP error.");
				return SerializeJSON(Response);
			} catch (...) {
				nStatusCodeOut = HTTP_INTERNAL;
				return {};
			}
		}
	}

	void MCPServer::Impl::ProcessRequest(std::unique_ptr<PendingRequest> pPendingRequest) noexcept {
		constexpr unsigned int kDispatchProgress = 10;
		constexpr unsigned int kFinalizeProgress = 90;
		constexpr int kCancelledStatus = 499;

		if (!pPendingRequest || !pPendingRequest->m_pRequest) {
			return;
		}

		std::uint64_t unOperationID = 0;
		try {
			std::chrono::steady_clock::time_point const RequestStart = std::chrono::steady_clock::now();
			std::string strOperation = "request";
			std::string strToolName {};
			auto ReadAuditOperation = [&pPendingRequest, &strOperation, &strToolName]() {
				rapidjson::Document AuditRequest {};
				std::string const& strBody = pPendingRequest->m_strBody;
				if (AuditRequest.Parse(strBody.data(), strBody.size()).HasParseError() || !AuditRequest.IsObject()) {
					return;
				}

				auto itMethod = AuditRequest.FindMember("method");
				if ((itMethod == AuditRequest.MemberEnd()) || !itMethod->value.IsString()) {
					return;
				}

				std::string_view const strvMethod(itMethod->value.GetString(), itMethod->value.GetStringLength());
				if (strvMethod.find('\0') != std::string_view::npos) {
					return;
				}

				strOperation = strvMethod;
				if (strvMethod != "tools/call") {
					return;
				}

				auto itParameters = AuditRequest.FindMember("params");
				if ((itParameters == AuditRequest.MemberEnd()) || !itParameters->value.IsObject()) {
					return;
				}

				auto itName = itParameters->value.FindMember("name");
				if ((itName == itParameters->value.MemberEnd()) || !itName->value.IsString()) {
					return;
				}

				std::string_view const strvToolName(itName->value.GetString(), itName->value.GetStringLength());
				if (strvToolName.find('\0') != std::string_view::npos) {
					return;
				}

				strOperation = "tools/call:";
				strOperation += strvToolName;
				strToolName = strvToolName;
			};

			try {
				ReadAuditOperation();
			} catch (...) {
			}

			if (pPendingRequest->m_bCancelled) {
				strOperation = "cancelled:" + strOperation;
			}

			if (!pPendingRequest->m_bExpired && !pPendingRequest->m_bCancelled && !strToolName.empty() && IsMutationTool(strToolName)) {
				unOperationID = BeginOperation(strToolName);
			}

			UpdateOperationProgress(unOperationID, kDispatchProgress, "dispatch");

			int nStatusCode = HTTP_OK;
			std::string strResponse {};
			if (pPendingRequest->m_bExpired) {
				strResponse = BuildTimeoutResponse(pPendingRequest->m_strBody);

			} else if (pPendingRequest->m_bCancelled) {
				strResponse = BuildCancelledResponse(pPendingRequest->m_strBody);

			} else {
				strResponse = BuildResponse(pPendingRequest->m_strBody, pPendingRequest->m_strClientID, nStatusCode, pPendingRequest->m_bReadAuthenticated, pPendingRequest->m_bObserveAuthenticated, pPendingRequest->m_bAdministratorAuthenticated, pPendingRequest->m_bControlAuthenticated, pPendingRequest->m_bModerateAuthenticated, pPendingRequest->m_bNativeAuthenticated, pPendingRequest->m_bRootAuthenticated);
			}

			if (unOperationID != 0) {
				strResponse = AttachOperationID(strResponse, unOperationID);
			}

			std::size_t unMaximumResponseBytes = 0;
			{
				std::scoped_lock PolicyGuard(m_Mutex);
				unMaximumResponseBytes = m_unMaximumResponseBytes;
			}

			if (strResponse.size() > unMaximumResponseBytes) {
				nStatusCode = HTTP_ENTITYTOOLARGE;
				strResponse = BuildResponseLimitResponse(pPendingRequest->m_strBody);
			}

			int nOperationStatusCode = nStatusCode;
			std::string strDenialReason {};
			try {
				rapidjson::Document ResponseDocument {};
				if (!ResponseDocument.Parse(strResponse.data(), strResponse.size()).HasParseError() && ResponseDocument.IsObject() && ResponseDocument.HasMember("error")) {
					if (nStatusCode == HTTP_OK) {
						nOperationStatusCode = HTTP_BADREQUEST;
					}

					rapidjson::Value const& Error = ResponseDocument["error"];
					if (Error.IsObject() && Error.HasMember("code") && Error["code"].IsInt()) {
						strDenialReason = "error_code:" + std::to_string(Error["code"].GetInt());
					}
				}
			} catch (...) {
			}

			UpdateOperationProgress(unOperationID, kFinalizeProgress, "finalize");
			CompleteOperation(unOperationID, nOperationStatusCode);

			try {
				char const* const pszPrincipal = pPendingRequest->m_bRootAuthenticated ? "root" : (pPendingRequest->m_bAdministratorAuthenticated ? "admin" : "local");
				const int nAuditStatus = pPendingRequest->m_bCancelled ? kCancelledStatus : nStatusCode;
				const std::uint64_t unDurationMilliseconds = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - RequestStart).count());
				RecordAudit(std::move(strOperation), pszPrincipal, HashAuditInput(pPendingRequest->m_strBody), nAuditStatus, unDurationMilliseconds, std::move(strDenialReason));
			} catch (...) {
			}

			std::unique_ptr<PendingResponse> pResponse = std::make_unique<PendingResponse>();
			pResponse->m_pRequest = pPendingRequest->m_pRequest;
			pResponse->m_strBody = std::move(strResponse);
			pResponse->m_nStatusCode = nStatusCode;
			{
				std::scoped_lock LifecycleGuard(m_Mutex);
				if (m_pBase) {
					timeval const Timeout {};
					PendingResponse* const pScheduledResponse = pResponse.release();
					// The lifetime lock covers scheduling. The callback owns the response as soon as libevent accepts it.
					if (event_base_once(m_pBase, -1, EV_TIMEOUT, SendPendingResponse, pScheduledResponse, &Timeout) == 0) {
						return;
					}

					pResponse.reset(pScheduledResponse);
				}
			}

			evhttp_send_error(pPendingRequest->m_pRequest, HTTP_SERVUNAVAIL, nullptr);
		} catch (...) {
			CompleteOperation(unOperationID, HTTP_INTERNAL);
			evhttp_send_error(pPendingRequest->m_pRequest, HTTP_SERVUNAVAIL, nullptr);
		}
	}

	MCPServer::MCPServer() :
		m_pImpl(std::make_unique<Impl>())
	{
	}

	MCPServer::~MCPServer() {
		Shutdown();
	}

	void MCPServer::Initialize(EngineInterfaces* const pEngineInterfaces) noexcept {
		m_pImpl->m_pEngineInterfaces = pEngineInterfaces;
		m_pImpl->RefreshAuthentication();
		m_pImpl->LoadAuditFile();
	}

	void MCPServer::Shutdown() noexcept {
		constexpr std::uint64_t kLastGeneration = std::numeric_limits<std::uint64_t>::max();

		if (!m_pImpl) {
			return;
		}

		m_pImpl->Stop();
		m_pImpl->ClearDynamicTools();
		m_pImpl->m_pEngineInterfaces = nullptr;

		try {
			std::scoped_lock LifecycleGuard(m_pImpl->m_Mutex);
			const bool bServerGenerationExhausted = m_pImpl->m_unServerGeneration == kLastGeneration;
			const bool bMapGenerationExhausted = m_pImpl->m_unMapGeneration == kLastGeneration;
			if (bServerGenerationExhausted || bMapGenerationExhausted) {
				m_pImpl->m_vecNativeHandles.clear();
			}

			m_pImpl->m_unServerGeneration = bServerGenerationExhausted ? 1 : (m_pImpl->m_unServerGeneration + 1);
			m_pImpl->m_unMapGeneration = bMapGenerationExhausted ? 1 : (m_pImpl->m_unMapGeneration + 1);
			m_pImpl->m_strObservedMap.clear();
		} catch (...) {
		}
	}

	bool MCPServer::RegisterDynamicTool(std::string const& strOwner, std::string const& strName, std::string const& strDescription, std::string const& strInputSchema, std::string const& strOutputSchema, std::string const& strRequiredScope, const bool bReadOnly, DynamicToolCallback Callback) {
		constexpr std::string_view kExtensionOwnerPrefix = "extension:";
		constexpr std::string_view kExtensionToolPrefix = "sourcejs.extension.";
		constexpr std::string_view kPluginToolPrefix = "sourcejs.plugin.";

		if (!m_pImpl || strOwner.empty() || strName.empty() || strDescription.empty() || strInputSchema.empty() || strOutputSchema.empty() || !Callback) {
			return false;
		}

		if ((strOwner.find('\0') != std::string::npos) || (strName.find('\0') != std::string::npos)
			|| (strInputSchema.find('\0') != std::string::npos) || (strOutputSchema.find('\0') != std::string::npos)) {
			return false;
		}

		const bool bReadScope = (strRequiredScope == "sourcejs.read") || (strRequiredScope == "sourcejs.observe");
		const bool bControlScope = (strRequiredScope == "sourcejs.control") || (strRequiredScope == "sourcejs.moderate");
		const bool bPrivilegedScope = (strRequiredScope == "sourcejs.admin") || (strRequiredScope == "sourcejs.native") || (strRequiredScope == "sourcejs.root");
		if (!(bReadScope || bControlScope || bPrivilegedScope) || (bReadOnly && bControlScope) || (!bReadOnly && bReadScope)) {
			return false;
		}

		const bool bExtensionOwner = strOwner.starts_with(kExtensionOwnerPrefix);
		std::string_view strvNamespaceOwner = strOwner;
		if (bExtensionOwner) {
			strvNamespaceOwner.remove_prefix(kExtensionOwnerPrefix.size());
		}

		if (strvNamespaceOwner.empty()) {
			return false;
		}

		std::string strOwnerPrefix(bExtensionOwner ? kExtensionToolPrefix : kPluginToolPrefix);
		strOwnerPrefix += strvNamespaceOwner;
		strOwnerPrefix += '.';
		const bool bQualified = strName.starts_with(kPluginToolPrefix) || strName.starts_with(kExtensionToolPrefix);
		if (bQualified && !strName.starts_with(strOwnerPrefix)) {
			return false;
		}

		std::string strQualifiedName = bQualified ? strName : (strOwnerPrefix + strName);
		auto& vecDynamicTools = m_pImpl->m_vecDynamicTools;
		auto MatchesName = [&strQualifiedName](Impl::DynamicToolRecord const& Record) {
			return Record.m_strName == strQualifiedName;
		};

		auto itTool = std::find_if(vecDynamicTools.begin(), vecDynamicTools.end(), MatchesName);
		if ((itTool != vecDynamicTools.end()) && (itTool->m_strOwner != strOwner)) {
			return false;
		}

		rapidjson::Document InputSchema {};
		if (InputSchema.Parse(strInputSchema.data(), strInputSchema.size()).HasParseError() || !InputSchema.IsObject()) {
			return false;
		}

		rapidjson::Document OutputSchema {};
		if (OutputSchema.Parse(strOutputSchema.data(), strOutputSchema.size()).HasParseError() || !OutputSchema.IsObject()) {
			return false;
		}

		std::string strRegisteredInputSchema = strInputSchema;
		if (!bReadOnly) {
			rapidjson::Document::AllocatorType& Allocator = InputSchema.GetAllocator();
			if (!InputSchema.HasMember("properties")) {
				InputSchema.AddMember("properties", rapidjson::Value(rapidjson::kObjectType), Allocator);
			}

			rapidjson::Value& Properties = InputSchema["properties"];
			if (!Properties.IsObject()) {
				return false;
			}

			if (!Properties.HasMember("confirm_token")) {
				Properties.AddMember("confirm_token", MakeTypedMCPProperty(Allocator, "string"), Allocator);
			}

			strRegisteredInputSchema = SerializeJSON(InputSchema);
		}

		std::shared_ptr<DynamicToolCallback> pCallback = std::make_shared<DynamicToolCallback>(std::move(Callback));
		Impl::DynamicToolRecord Record { strOwner, std::move(strQualifiedName), strDescription, std::move(strRegisteredInputSchema), strOutputSchema, strRequiredScope, bReadOnly, std::move(pCallback) };
		if (itTool != vecDynamicTools.end()) {
			vecDynamicTools.erase(itTool);
		}

		vecDynamicTools.push_back(std::move(Record));

		try {
			m_pImpl->QueueSSEEvent("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/tools/list_changed\"}", false);
		} catch (...) {
		}

		return true;
	}

	bool MCPServer::RegisterExtensionDynamicTool(std::string const& strOwner, std::string const& strName, std::string const& strDescription, std::string const& strInputSchema, std::string const& strOutputSchema, std::string const& strRequiredScope, const bool bReadOnly, DynamicToolCallback Callback) {
		if (strOwner.empty()) {
			return false;
		}

		return RegisterDynamicTool("extension:" + strOwner, strName, strDescription, strInputSchema, strOutputSchema, strRequiredScope, bReadOnly, std::move(Callback));
	}

	void MCPServer::UnregisterDynamicTools(std::string const& strOwner) noexcept try {
		if (!m_pImpl || strOwner.empty()) {
			return;
		}

		auto MatchesOwner = [&strOwner](Impl::DynamicToolRecord const& Record) {
			return Record.m_strOwner == strOwner;
		};

		if (std::erase_if(m_pImpl->m_vecDynamicTools, MatchesOwner) != 0) {
			m_pImpl->QueueSSEEvent("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/tools/list_changed\"}", false);
		}
	} catch (...) {
	}

	void MCPServer::NotifyResourceUpdated(std::string const& strURI) noexcept try {
		if (!m_pImpl || strURI.empty()) {
			return;
		}

		std::string strNotification = "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/resources/updated\",\"params\":{\"uri\":" + SerializeJSONString(strURI) + "}}";
		m_pImpl->QueueSSEEvent(std::move(strNotification), true);
	} catch (...) {
	}

	void MCPServer::Advance() noexcept try {
		if (!m_pImpl) {
			return;
		}

		Impl& State = *m_pImpl;
		if (State.m_bPauseDeadlineActive && (std::chrono::steady_clock::now() >= State.m_PauseDeadline)) {
			State.m_bPauseDeadlineActive = false;
			State.m_PauseDeadline = {};

			if (!SetMCPServerPaused(State.m_pEngineInterfaces, false)) {
				LogWarning("MCP automatic server unpause failed.");
			}
		}

		if (State.m_bMapChangeScheduled && (std::chrono::steady_clock::now() >= State.m_MapChangeDeadline)) {
			State.m_bMapChangeScheduled = false;
			State.m_MapChangeDeadline = {};
			std::string const strMap = std::move(State.m_strPendingMap);
			std::string const strLandmark = std::move(State.m_strPendingLandmark);
			IVEngineServer* const pEngine = State.m_pEngineInterfaces ? State.m_pEngineInterfaces->GetEngine() : nullptr;
			if (pEngine && !strMap.empty()) {
				pEngine->ChangeLevel(strMap.c_str(), strLandmark.empty() ? nullptr : strLandmark.c_str());
			}
		}

		State.RefreshGenerations();

		for (;;) {
			std::unique_ptr<Impl::PendingRequest> pPendingRequest {};
			{
				std::scoped_lock RequestGuard(State.m_Mutex);
				if (State.m_deqRequests.empty()) {
					break;
				}

				pPendingRequest = std::move(State.m_deqRequests.front());
				State.m_deqRequests.pop_front();
			}

			if (pPendingRequest && (std::chrono::steady_clock::now() >= pPendingRequest->m_Deadline)) {
				pPendingRequest->m_bExpired = true;
			}

			State.ProcessRequest(std::move(pPendingRequest));

			bool bDeferredStopRequested = false;
			{
				std::scoped_lock LifecycleGuard(State.m_Mutex);
				bDeferredStopRequested = std::exchange(State.m_bDeferredStopRequested, false);
			}

			if (bDeferredStopRequested) {
				State.Stop();
				return;
			}
		}
	} catch (...) {
	}

	void MCPServer::DispatchCommand(std::span<std::string const> spnArguments) {
		if (spnArguments.empty() || (spnArguments.front() == "status")) {
			LogInfo("MCP: %s", m_pImpl->BuildStatusText().c_str());
			return;
		}

		std::string const& strAction = spnArguments.front();
		if (strAction == "enable") {
			constexpr char kEnableUsage[] = "Usage: sjs mcp enable [--public] [--port <port>]";

			bool bPublic = false;
			std::uint16_t unPort = kDefaultPort;
			for (std::size_t unIndex = 1; unIndex < spnArguments.size(); ++unIndex) {
				std::string const& strOption = spnArguments[unIndex];
				if (strOption == "--public") {
					bPublic = true;
					continue;
				}

				if ((strOption != "--port") || (unIndex == (spnArguments.size() - 1))) {
					LogWarning("%s", kEnableUsage);
					return;
				}

				++unIndex;
				if (!ParsePositiveUnsigned16(spnArguments[unIndex], unPort)) {
					LogWarning("%s", kEnableUsage);
					return;
				}
			}

			if (IsEnabled()) {
				LogWarning("MCP is already enabled.");
				return;
			}

			std::string const strBindAddress = bPublic ? ResolvePublicBindAddress(m_pImpl->m_pEngineInterfaces) : "127.0.0.1";
			if (strBindAddress.empty()) {
				LogError("MCP public bind address could not be resolved from the Source Engine server.");
				return;
			}

			if (!m_pImpl->Start(strBindAddress, unPort, bPublic)) {
				LogError("MCP enable failed: %s", GetLastError().c_str());
				return;
			}

			const unsigned int unPublishedPort = unPort;
			LogInfo("MCP enabled Address=%s Port=%u Endpoint=http://%s:%u/mcp", strBindAddress.c_str(), unPublishedPort, strBindAddress.c_str(), unPublishedPort);
			return;
		}

		if (strAction == "disable") {
			constexpr char kDisableUsage[] = "Usage: sjs mcp disable [--grace <seconds>]";

			std::uint16_t unGraceSeconds = 0;
			if (spnArguments.size() > 1) {
				if ((spnArguments.size() != 3) || (spnArguments[1] != "--grace") || ((spnArguments[2] != "0") && !ParsePositiveUnsigned16(spnArguments[2], unGraceSeconds))) {
					LogWarning("%s", kDisableUsage);
					return;
				}
			}

			m_pImpl->Stop(unGraceSeconds);
			LogInfo("MCP disabled.");
			return;
		}

		if (strAction == "auth") {
			constexpr char kAuthUsage[] = "Usage: sjs mcp auth [status|configure|rotate]";

			if (spnArguments.size() > 2) {
				LogWarning("%s", kAuthUsage);
				return;
			}

			std::string_view const strvAuthAction = (spnArguments.size() > 1) ? std::string_view(spnArguments[1]) : "status";
			const bool bConfigure = strvAuthAction == "configure";
			if ((strvAuthAction == "status") || bConfigure) {
				if (bConfigure) {
					m_pImpl->RefreshAuthentication();
				}

				bool bBearerConfigured = false;
				{
					std::scoped_lock AuthGuard(m_pImpl->m_Mutex);
					bBearerConfigured = !m_pImpl->m_strBearerToken.empty();
				}

				if (bConfigure) {
					LogInfo("MCP auth: %s.", bBearerConfigured ? "bearer token loaded" : "SOURCEJS_MCP_TOKEN is not configured");

				} else {
					LogInfo("MCP auth: %s.", bBearerConfigured ? "bearer token configured" : "not configured");
				}

				return;
			}

			if (strvAuthAction == "rotate") {
				std::string const strToken = m_pImpl->RotateAuthentication();
				if (strToken.empty()) {
					LogError("MCP auth rotation failed.");
					return;
				}

				PrintServerConsole("MCP auth token rotated in memory. New token: %s", strToken.c_str());
				return;
			}

			LogWarning("%s", kAuthUsage);
			return;
		}

		if (strAction == "clients") {
			std::string_view const strvClientAction = (spnArguments.size() > 1) ? std::string_view(spnArguments[1]) : "list";
			if (strvClientAction == "list") {
				if (spnArguments.size() > 2) {
					LogWarning("Usage: sjs mcp clients list");
					return;
				}

				LogInfo("MCP clients: %s", m_pImpl->BuildClientListText().c_str());
				return;
			}

			if (strvClientAction == "revoke") {
				if (spnArguments.size() != 3) {
					LogWarning("Usage: sjs mcp clients revoke <id>");
					return;
				}

				std::string const& strClientID = spnArguments[2];
				if (!m_pImpl->RevokeClient(strClientID)) {
					LogWarning("MCP client was not found: %s", strClientID.c_str());
					return;
				}

				LogInfo("MCP client revoked: %s", strClientID.c_str());
				return;
			}

			LogWarning("Usage: sjs mcp clients [list|revoke <id>]");
			return;
		}

		if (strAction == "policy") {
			std::string_view const strvPolicyAction = (spnArguments.size() > 1) ? std::string_view(spnArguments[1]) : "show";
			if (strvPolicyAction == "show") {
				if (spnArguments.size() > 2) {
					LogWarning("Usage: sjs mcp policy show");
					return;
				}

				LogInfo("MCP policy: %s", m_pImpl->BuildPolicyText().c_str());
				return;
			}

			if (strvPolicyAction == "reload") {
				if (spnArguments.size() > 2) {
					LogWarning("Usage: sjs mcp policy reload");
					return;
				}

				m_pImpl->RefreshAuthentication();
				LogInfo("MCP policy reloaded.");
				return;
			}

			LogWarning("Usage: sjs mcp policy [show|reload]");
			return;
		}

		if (strAction == "audit") {
			constexpr char kAuditUsage[] = "Usage: sjs mcp audit query [--limit <count>] [--cursor <count>] [--principal <name>] [--operation <name>] [--status <code>]";
			constexpr std::size_t kMaximumAuditRecords = 256;
			constexpr unsigned int kMinimumStatusCode = 100;
			constexpr unsigned int kMaximumStatusCode = 599;

			std::string_view const strvAuditAction = (spnArguments.size() > 1) ? std::string_view(spnArguments[1]) : "query";
			if (strvAuditAction != "query") {
				LogWarning("%s", kAuditUsage);
				return;
			}

			std::size_t unLimit = kMaximumAuditRecords;
			std::size_t unCursor = 0;
			std::string strPrincipal {};
			std::string strOperation {};
			int nStatusCode = 0;
			for (std::size_t unIndex = 2; unIndex < spnArguments.size(); unIndex += 2) {
				if (unIndex == (spnArguments.size() - 1)) {
					LogWarning("%s", kAuditUsage);
					return;
				}

				std::string const& strOption = spnArguments[unIndex];
				std::string const& strValue = spnArguments[unIndex + 1];
				if (strOption == "--principal") {
					strPrincipal = strValue;
					continue;
				}

				if (strOption == "--operation") {
					strOperation = strValue;
					continue;
				}

				std::uint16_t unValue = 0;
				if (!ParsePositiveUnsigned16(strValue, unValue)) {
					LogWarning("%s", kAuditUsage);
					return;
				}

				if (strOption == "--limit") {
					unLimit = std::min<std::size_t>(unValue, kMaximumAuditRecords);

				} else if (strOption == "--cursor") {
					unCursor = unValue;

				} else if ((strOption == "--status") && (unValue >= kMinimumStatusCode) && (unValue <= kMaximumStatusCode)) {
					nStatusCode = unValue;

				} else {
					LogWarning("%s", kAuditUsage);
					return;
				}
			}

			LogInfo("MCP audit: %s", m_pImpl->BuildAuditText(unLimit, unCursor, strPrincipal, strOperation, nStatusCode).c_str());
			return;
		}

		LogWarning("Usage: sjs mcp [status|enable|disable|auth|clients|policy|audit]");
	}

	bool MCPServer::IsEnabled() const noexcept try {
		if (!m_pImpl) {
			return false;
		}

		std::scoped_lock LifecycleGuard(m_pImpl->m_Mutex);

		return m_pImpl->m_bEnabled;
	} catch (...) {
		return false;
	}

	bool MCPServer::IsPublic() const noexcept try {
		if (!m_pImpl) {
			return false;
		}

		std::scoped_lock LifecycleGuard(m_pImpl->m_Mutex);

		return m_pImpl->m_bPublic;
	} catch (...) {
		return false;
	}

	std::uint16_t MCPServer::GetPort() const noexcept try {
		if (!m_pImpl) {
			return 0;
		}

		std::scoped_lock LifecycleGuard(m_pImpl->m_Mutex);

		return m_pImpl->m_unPort;
	} catch (...) {
		return 0;
	}

	std::string MCPServer::GetBindAddress() const {
		if (!m_pImpl) {
			return {};
		}

		std::scoped_lock LifecycleGuard(m_pImpl->m_Mutex);

		return m_pImpl->m_strBindAddress;
	}

	std::string MCPServer::GetLastError() const {
		if (!m_pImpl) {
			return {};
		}

		std::scoped_lock ErrorGuard(m_pImpl->m_Mutex);

		return m_pImpl->m_strLastError;
	}

} // namespace SourceJS
