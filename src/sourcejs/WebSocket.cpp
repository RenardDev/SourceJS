#include "sourcejs/WebSocket.h"

// C++
#include <cstddef>
#include <cstdint>

// STL
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

// Third-party
#include <curl/curl.h>

namespace SourceJS {
	namespace {

		using Clock = std::chrono::steady_clock;

		constexpr int kMinimumTimeoutMilliseconds = 1;
		constexpr int kMaximumTimeoutMilliseconds = 30'000;
		constexpr int kMaximumWaitSliceMilliseconds = 25;
		constexpr std::size_t kMaximumMessageBytes = 1024 * 1024;

		void CheckTimeout(const int nTimeoutMilliseconds) {
			if ((nTimeoutMilliseconds < kMinimumTimeoutMilliseconds) || (nTimeoutMilliseconds > kMaximumTimeoutMilliseconds)) {
				throw std::range_error("WebSocket timeout must be between 1 and 30000 milliseconds.");
			}
		}

		void CheckCurl(const CURLcode Status) {
			if (Status != CURLE_OK) {
				throw std::runtime_error(curl_easy_strerror(Status));
			}
		}

	} // namespace

	class WebSocketConnection::State {
	public:
		State();
		~State();

		bool Wait(const short nEvents, Clock::time_point const Deadline, const bool bIgnoreCancellation = false);
		void Reset() noexcept;

		std::mutex m_Mutex;
		std::atomic<bool> m_bCancelled;
		CURL* m_pEasy;
		CURLM* m_pWait;
		WebSocketMessageType m_PartialType;
		std::vector<std::uint8_t> m_vecPartial;
	};

	WebSocketConnection::State::State() {
		m_bCancelled = false;
		m_pEasy = nullptr;
		m_pWait = nullptr;
		m_PartialType = WebSocketMessageType::Timeout;
	}

	WebSocketConnection::State::~State() {
		Reset();
	}

	bool WebSocketConnection::State::Wait(const short nEvents, Clock::time_point const Deadline, const bool bIgnoreCancellation) {
		curl_socket_t hSocket = CURL_SOCKET_BAD;
		CheckCurl(curl_easy_getinfo(m_pEasy, CURLINFO_ACTIVESOCKET, &hSocket));
		if (hSocket == CURL_SOCKET_BAD) {
			throw std::runtime_error("WebSocket has no active transport socket.");
		}

		while (bIgnoreCancellation || !m_bCancelled) {
			std::chrono::milliseconds const RemainingTime = std::chrono::ceil<std::chrono::milliseconds>(Deadline - Clock::now());
			if (RemainingTime.count() <= 0) {
				return false;
			}

			const int nWaitMilliseconds = static_cast<int>(std::min(RemainingTime, std::chrono::milliseconds(kMaximumWaitSliceMilliseconds)).count());
			curl_waitfd SocketWatch { hSocket, nEvents, 0 };
			int nReadyCount = 0;
			if (curl_multi_poll(m_pWait, &SocketWatch, 1, nWaitMilliseconds, &nReadyCount) != CURLM_OK) {
				throw std::runtime_error("WebSocket transport wait failed.");
			}

			if (nReadyCount > 0) {
				return true;
			}
		}

		throw std::runtime_error("WebSocket connection was cancelled.");
	}

	void WebSocketConnection::State::Reset() noexcept {
		if (m_pEasy) {
			curl_easy_cleanup(m_pEasy);
			m_pEasy = nullptr;
		}

		if (m_pWait) {
			curl_multi_cleanup(m_pWait);
			m_pWait = nullptr;
		}

		m_vecPartial.clear();
		m_PartialType = WebSocketMessageType::Timeout;
	}

	WebSocketConnection::WebSocketConnection() {
		m_pState = std::make_unique<State>();
	}

	WebSocketConnection::~WebSocketConnection() = default;

	void WebSocketConnection::Connect(std::string const& strURL, const int nTimeoutMilliseconds) {
		constexpr long kWebSocketConnectOnly = 2;
		constexpr long kDisableSignals = 1;
		constexpr long kVerifyPeerCertificate = 1;
		constexpr long kVerifyHostName = 2;

		CheckTimeout(nTimeoutMilliseconds);

		if ((!strURL.starts_with("ws://") && !strURL.starts_with("wss://")) || (strURL.find('\0') != std::string::npos)) {
			throw std::invalid_argument("WebSocket URL must use ws:// or wss://.");
		}

		State& StateValue = *m_pState;
		std::lock_guard<std::mutex> TransportLock(StateValue.m_Mutex);
		if (StateValue.m_pEasy || StateValue.m_bCancelled) {
			throw std::runtime_error("WebSocket is already connected or cancelled.");
		}

		StateValue.m_pEasy = curl_easy_init();
		StateValue.m_pWait = curl_multi_init();
		if (!StateValue.m_pEasy || !StateValue.m_pWait) {
			StateValue.Reset();
			throw std::runtime_error("WebSocket transport initialization failed.");
		}

		try {
			CURL* const pEasy = StateValue.m_pEasy;
			const long nCurlTimeoutMilliseconds = nTimeoutMilliseconds;
			CheckCurl(curl_easy_setopt(pEasy, CURLOPT_URL, strURL.c_str()));
			CheckCurl(curl_easy_setopt(pEasy, CURLOPT_CONNECT_ONLY, kWebSocketConnectOnly));
			CheckCurl(curl_easy_setopt(pEasy, CURLOPT_CONNECTTIMEOUT_MS, nCurlTimeoutMilliseconds));
			CheckCurl(curl_easy_setopt(pEasy, CURLOPT_TIMEOUT_MS, nCurlTimeoutMilliseconds));
			CheckCurl(curl_easy_setopt(pEasy, CURLOPT_NOSIGNAL, kDisableSignals));
			CheckCurl(curl_easy_setopt(pEasy, CURLOPT_PROXY, ""));
			CheckCurl(curl_easy_setopt(pEasy, CURLOPT_SSL_VERIFYPEER, kVerifyPeerCertificate));
			CheckCurl(curl_easy_setopt(pEasy, CURLOPT_SSL_VERIFYHOST, kVerifyHostName));
			CheckCurl(curl_easy_perform(pEasy));
		} catch (...) {
			StateValue.Reset();
			throw;
		}
	}

	void WebSocketConnection::Send(std::span<std::uint8_t const> const spnBytes, const bool bText, const int nTimeoutMilliseconds) {
		CheckTimeout(nTimeoutMilliseconds);

		if (spnBytes.size() > kMaximumMessageBytes) {
			throw std::range_error("WebSocket message exceeds 1048576 bytes.");
		}

		State& StateValue = *m_pState;
		std::unique_lock<std::mutex> const TransportLock(StateValue.m_Mutex, std::try_to_lock);
		if (!TransportLock.owns_lock()) {
			throw std::runtime_error("A WebSocket operation is already in progress.");
		}

		if (!StateValue.m_pEasy || StateValue.m_bCancelled) {
			throw std::runtime_error("WebSocket is closed.");
		}

		Clock::time_point const Deadline = Clock::now() + std::chrono::milliseconds(nTimeoutMilliseconds);
		const unsigned int unFlags = bText ? CURLWS_TEXT : CURLWS_BINARY;
		std::size_t unOffset = 0;
		try {
			do {
				std::span<std::uint8_t const> const spnRemaining = spnBytes.subspan(unOffset);
				std::size_t unSent = 0;
				const CURLcode Status = curl_ws_send(StateValue.m_pEasy, spnRemaining.data(), spnRemaining.size(), &unSent, 0, unFlags);
				if (unSent > spnRemaining.size()) {
					throw std::runtime_error("WebSocket transport reported an invalid send size.");
				}

				if (Status != CURLE_AGAIN) {
					CheckCurl(Status);
				}

				unOffset += unSent;
				if (((Status == CURLE_AGAIN) || (unOffset < spnBytes.size())) && !StateValue.Wait(CURL_WAIT_POLLOUT, Deadline)) {
					throw std::runtime_error("WebSocket send timed out.");
				}

				if ((Status == CURLE_OK) && (unOffset == spnBytes.size())) {
					return;
				}
			} while (!StateValue.m_bCancelled);

			throw std::runtime_error("WebSocket send was cancelled.");
		} catch (...) {
			StateValue.Reset();
			throw;
		}
	}

	WebSocketMessage WebSocketConnection::Receive(const int nTimeoutMilliseconds) {
		constexpr std::size_t kReceiveBufferByteCount = 4096;

		CheckTimeout(nTimeoutMilliseconds);

		State& StateValue = *m_pState;
		std::unique_lock<std::mutex> const TransportLock(StateValue.m_Mutex, std::try_to_lock);
		if (!TransportLock.owns_lock()) {
			throw std::runtime_error("A WebSocket operation is already in progress.");
		}

		if (!StateValue.m_pEasy || StateValue.m_bCancelled) {
			return { WebSocketMessageType::Closed, {} };
		}

		Clock::time_point const Deadline = Clock::now() + std::chrono::milliseconds(nTimeoutMilliseconds);
		std::array<std::uint8_t, kReceiveBufferByteCount> arrReceiveBuffer {};
		try {
			while (!StateValue.m_bCancelled) {
				if (Clock::now() >= Deadline) {
					return { WebSocketMessageType::Timeout, {} };
				}

				std::size_t unReadByteCount = 0;
				curl_ws_frame const* pFrame = nullptr;
				const CURLcode Status = curl_ws_recv(StateValue.m_pEasy, arrReceiveBuffer.data(), arrReceiveBuffer.size(), &unReadByteCount, &pFrame);
				if (Status == CURLE_AGAIN) {
					if (!StateValue.Wait(CURL_WAIT_POLLIN, Deadline)) {
						return { WebSocketMessageType::Timeout, {} };
					}

					continue;
				}

				if (Status == CURLE_GOT_NOTHING) {
					StateValue.Reset();
					return { WebSocketMessageType::Closed, {} };
				}

				CheckCurl(Status);

				if (!pFrame) {
					throw std::runtime_error("WebSocket received a frame without metadata.");
				}

				if (unReadByteCount > arrReceiveBuffer.size()) {
					throw std::runtime_error("WebSocket transport reported an invalid receive size.");
				}

				if ((pFrame->flags & CURLWS_CLOSE) != 0) {
					std::size_t unWrittenByteCount = 0;
					const CURLcode CloseStatus = curl_ws_send(StateValue.m_pEasy, arrReceiveBuffer.data(), unReadByteCount, &unWrittenByteCount, 0, CURLWS_CLOSE);
					StateValue.Reset();

					if ((CloseStatus != CURLE_AGAIN) && (CloseStatus != CURLE_SEND_ERROR)) {
						CheckCurl(CloseStatus);
					}

					return { WebSocketMessageType::Closed, {} };
				}

				if ((pFrame->flags & (CURLWS_TEXT | CURLWS_BINARY)) == 0) {
					continue;
				}

				const std::size_t unBufferedByteCount = StateValue.m_vecPartial.size();
				if ((unBufferedByteCount > kMaximumMessageBytes) || (unReadByteCount > (kMaximumMessageBytes - unBufferedByteCount))) {
					throw std::range_error("Incoming WebSocket message exceeds 1048576 bytes.");
				}

				if (StateValue.m_PartialType == WebSocketMessageType::Timeout) {
					StateValue.m_PartialType = ((pFrame->flags & CURLWS_TEXT) != 0) ? WebSocketMessageType::Text : WebSocketMessageType::Binary;
				}

				StateValue.m_vecPartial.insert(StateValue.m_vecPartial.end(), arrReceiveBuffer.data(), arrReceiveBuffer.data() + unReadByteCount);

				if ((pFrame->bytesleft == 0) && ((pFrame->flags & CURLWS_CONT) == 0)) {
					WebSocketMessage Message { StateValue.m_PartialType, {} };
					Message.m_vecBytes.swap(StateValue.m_vecPartial);
					StateValue.m_PartialType = WebSocketMessageType::Timeout;

					return Message;
				}
			}

			throw std::runtime_error("WebSocket receive was cancelled.");
		} catch (...) {
			StateValue.Reset();
			throw;
		}
	}

	bool WebSocketConnection::Close(const int nTimeoutMilliseconds) {
		CheckTimeout(nTimeoutMilliseconds);

		State& StateValue = *m_pState;
		std::lock_guard<std::mutex> TransportLock(StateValue.m_Mutex);
		if (!StateValue.m_pEasy) {
			return false;
		}

		Clock::time_point const Deadline = Clock::now() + std::chrono::milliseconds(nTimeoutMilliseconds);
		try {
			CURLcode Status = CURLE_AGAIN;
			do {
				std::size_t unWrittenByteCount = 0;
				Status = curl_ws_send(StateValue.m_pEasy, "", 0, &unWrittenByteCount, 0, CURLWS_CLOSE);
			} while ((Status == CURLE_AGAIN) && StateValue.Wait(CURL_WAIT_POLLOUT, Deadline, true));

			StateValue.Reset();

			return Status == CURLE_OK;
		} catch (...) {
			StateValue.Reset();
			throw;
		}
	}

	void WebSocketConnection::Cancel() noexcept {
		m_pState->m_bCancelled = true;
	}

} // namespace SourceJS
