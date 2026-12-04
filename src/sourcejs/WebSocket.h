#pragma once

// C++
#include <cstdint>

// STL
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace SourceJS {

	enum class WebSocketMessageType {
		Timeout = 0,
		Text,
		Binary,
		Closed,
	};

	struct WebSocketMessage {
		WebSocketMessageType m_Type;
		std::vector<std::uint8_t> m_vecBytes;
	};

	// The connection must outlive its callers. Connect and Close wait for the transport lock.
	// Send and Receive fail immediately if they cannot acquire that lock. Cancel can run concurrently.
	class WebSocketConnection {
	public:
		WebSocketConnection();
		~WebSocketConnection();
		WebSocketConnection(WebSocketConnection const&) = delete;
		WebSocketConnection& operator=(WebSocketConnection const&) = delete;

		void Connect(std::string const& strURL, const int nTimeoutMilliseconds);
		void Send(std::span<std::uint8_t const> const spnBytes, const bool bText, const int nTimeoutMilliseconds);
		WebSocketMessage Receive(const int nTimeoutMilliseconds);

		// Returns whether the close frame was sent and releases the transport.
		bool Close(const int nTimeoutMilliseconds);
		void Cancel() noexcept;

	private:
		class State;

		std::unique_ptr<State> m_pState;
	};

} // namespace SourceJS
