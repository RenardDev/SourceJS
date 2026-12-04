
// C
#include <cstdio>

// C++
#include <cstdint>

// STL
#include <array>
#include <exception>
#include <stdexcept>
#include <vector>

// Project
#include "sourcejs/WebSocket.h"

int main(const int nArgumentCount, char** const ppszArguments) try {
	if (nArgumentCount != 2) {
		return 2;
	}

	using SourceJS::WebSocketMessageType;
	constexpr int kConnectTimeoutMilliseconds = 2000;
	constexpr int kReceiveTimeoutMilliseconds = 25;
	SourceJS::WebSocketConnection Connection {};
	Connection.Connect(ppszArguments[1], kConnectTimeoutMilliseconds);
	if (Connection.Receive(kReceiveTimeoutMilliseconds).m_Type != WebSocketMessageType::Timeout) {
		throw std::runtime_error("Expected a bounded idle timeout.");
	}

	std::array<std::uint8_t, 4> const arrText = { 'T', 'e', 's', 't' };
	std::array<std::uint8_t, 4> const arrBytes = { 0, 1, 128, 255 };
	Connection.Send(arrText, true, kConnectTimeoutMilliseconds);
	auto Text = Connection.Receive(kConnectTimeoutMilliseconds);
	if ((Text.m_Type != WebSocketMessageType::Text) || (Text.m_vecBytes != std::vector<std::uint8_t>(arrText.begin(), arrText.end()))) {
		throw std::runtime_error("Text echo differs.");
	}

	Connection.Send(arrBytes, false, kConnectTimeoutMilliseconds);
	auto Binary = Connection.Receive(kConnectTimeoutMilliseconds);
	if ((Binary.m_Type != WebSocketMessageType::Binary) || (Binary.m_vecBytes != std::vector<std::uint8_t>(arrBytes.begin(), arrBytes.end()))) {
		throw std::runtime_error("Binary echo differs.");
	}

	if (!Connection.Close(kConnectTimeoutMilliseconds) || (Connection.Receive(kReceiveTimeoutMilliseconds).m_Type != WebSocketMessageType::Closed)) {
		throw std::runtime_error("WebSocket transport did not close.");
	}

	std::puts("WebSocket transport contracts passed.");
	return 0;
} catch (std::exception const& Failure) {
	std::fprintf(stderr, "%s\n", Failure.what());
	return 1;
}
