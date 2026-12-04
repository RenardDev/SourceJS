
// C++
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <string_view>
#include <system_error>

// STL
#include <iostream>

// Project
#include "sourcejs/MiniFastDL.h"

int main(const int nArgumentCount, char** const ppszArguments) {
	constexpr unsigned int kMaximumPort = 65535;
	if (nArgumentCount != 3) {
		return 2;
	}

	std::filesystem::path const PathArchive = ppszArguments[1];
	std::string_view const strvPort = ppszArguments[2];
	unsigned int unPort = 0;
	char const* const pchPortEnd = strvPort.data() + strvPort.size();
	std::from_chars_result const PortResult = std::from_chars(strvPort.data(), pchPortEnd, unPort);
	if ((PortResult.ec != std::errc {}) || (PortResult.ptr != pchPortEnd) || (unPort == 0) || (unPort > kMaximumPort)) {
		return 2;
	}

	if (!SourceJS::IndexMiniFastDLArchive("fixture", PathArchive)) {
		return 1;
	}

	const std::uint16_t unHTTPPort = static_cast<std::uint16_t>(unPort);
	std::string strCommand {};
	while (std::getline(std::cin, strCommand)) {
		if ((strCommand == "start") || (strCommand == "start-bz2")) {
			const bool bStarted = SourceJS::StartMiniFastDLHTTP("127.0.0.1", unHTTPPort, strCommand == "start-bz2");
			std::cout << (bStarted ? "started" : "start-failed") << std::endl;
		} else if (strCommand == "remove") {
			SourceJS::RemoveMiniFastDLArchive("fixture", PathArchive);
			std::cout << "removed" << std::endl;
		} else if (strCommand == "index") {
			const bool bIndexed = SourceJS::IndexMiniFastDLArchive("fixture", PathArchive);
			std::cout << (bIndexed ? "indexed" : "index-failed") << std::endl;
		} else if (strCommand == "stop") {
			SourceJS::StopMiniFastDLHTTP();
			std::cout << "stopped" << std::endl;
		} else if (strCommand == "quit") {
			break;
		}
	}

	SourceJS::StopMiniFastDLHTTP();

	return 0;
}
