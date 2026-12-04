
// C++
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <utility>

// STL
#include <cctype>
#include <exception>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

// Project
#include "PluginFileHelpers.h"

#if !defined(_M_IX86) && !defined(_M_X64) && !defined(__i386__) && !defined(__x86_64__)
#error Plugin file-helper fixture profiles require an x86 or x64 compiler target
#endif

namespace {
	std::size_t g_unFailures = 0;

	void Check(const bool bCondition, char const* const pszMessage) {
		if (!bCondition) {
			++g_unFailures;
			std::fprintf(stderr, "Plugin file-helper contract failed: %s\n", pszMessage);
		}
	}

	void RunFixture() {
		Check(SourceJS::IsDecimalText("00123"), "decimal selectors");
		Check(!SourceJS::IsDecimalText(""), "empty selector is not decimal");
		Check(!SourceJS::IsDecimalText("12a"), "nondecimal selector");
		Check(!SourceJS::IsDecimalText("\xFF"), "high-bit character classification");
		Check(SourceJS::IsValidPluginName("Example_1-a"), "valid plugin name");
		Check(!SourceJS::IsValidPluginName(""), "empty plugin name");
		Check(!SourceJS::IsValidPluginName("1Example"), "plugin name starts with a letter");
		Check(!SourceJS::IsValidPluginName("Example-"), "plugin name ends with an alphanumeric character");
		Check(!SourceJS::IsValidPluginName("Example/path"), "plugin name rejects path separators");

		auto const Selection = SourceJS::ParsePluginSelection("disabled/health-roulette");
		Check(Selection && Selection->m_bDisabledDirectory && (Selection->m_strName == "health-roulette"), "only the disabled prefix is separated from the plugin identity");
		Check(SourceJS::GetPluginLoadSelector("health-roulette", true) == "disabled/health-roulette", "manual identity can recreate its load selector");
		Check(SourceJS::GetPluginLoadSelector("health-roulette", false) == "health-roulette", "ordinary names do not gain a prefix");
		for (char const* const pszInvalidSelector : { "disabled", "disabled/", "disabled/../health-roulette", "disabled//health-roulette", "disabled\\health-roulette", "/disabled/health-roulette", "nested/health-roulette", "disabled/extra/health-roulette" }) {
			Check(!SourceJS::ParsePluginSelection(pszInvalidSelector), "unexpected directory path is rejected");
		}
	}

	void RunDisabledStateFixture(std::filesystem::path const& PathRoot) {
		std::filesystem::path const PathState = PathRoot / SourceJS::kPluginStateFileName;
		bool bDisabled = true;
		Check(SourceJS::ReadPluginDisabledState(PathState, "Example", bDisabled) && !bDisabled, "missing state defaults to enabled");

		Check(SourceJS::WritePluginDisabledState(PathState, "Example", true), "write new disabled entry");
		Check(SourceJS::WritePluginDisabledState(PathState, "Other", true), "write another disabled entry");
		Check(SourceJS::ReadPluginDisabledState(PathState, "Example", bDisabled) && bDisabled, "read the persisted disabled entry");

		Check(SourceJS::WritePluginDisabledState(PathState, "Example", false), "update the existing disabled entry");
		Check(SourceJS::ReadPluginDisabledState(PathState, "Example", bDisabled) && !bDisabled, "read the updated enabled entry");
		Check(SourceJS::ReadPluginDisabledState(PathState, "Other", bDisabled) && bDisabled, "keep unrelated disabled entries");
	}
} // namespace

int main(const int nArgumentCount, char** const ppszArguments) {
	constexpr int kRequiredArgumentCount = 2;
	constexpr int kInvalidArgumentExitCode = 2;

	if (nArgumentCount != kRequiredArgumentCount) {
		std::fprintf(stderr, "Usage: PluginFileHelpersContracts <fixture-directory>\n");
		return kInvalidArgumentExitCode;
	}

	try {
		std::filesystem::path const PathRoot = ppszArguments[1];
		if (!std::filesystem::is_directory(PathRoot)) {
			throw std::runtime_error("Fixture directory is missing");
		}

		RunFixture();
		RunDisabledStateFixture(PathRoot);
	} catch (std::exception const& Failure) {
		std::fprintf(stderr, "Plugin file-helper fixture failed: %s\n", Failure.what());
		return 2;
	}

	if (g_unFailures != 0) {
		return 1;
	}

	std::puts("Plugin file-helper contracts passed; extracted implementation executed, no manager/V8/server integration exercised.");

	return 0;
}
