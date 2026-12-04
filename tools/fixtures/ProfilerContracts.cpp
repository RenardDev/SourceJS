
// C
#include <cstdio>

// C++
#include <cstdarg>
#include <utility>

// STL
#include <array>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>

// Project
#include "sourcejs/Log.h"
#include "sourcejs/Profiler.h"

namespace {
	constexpr char kProfileSourcePath[] = "fixtures/Test\t\\\"profile\"-\xC3\xA9.js";

	void Print(char const* const pszFormat, std::va_list Arguments) noexcept {
		std::vprintf(pszFormat, Arguments);
		std::putchar('\n');
		std::fflush(stdout);
	}
} // namespace

namespace SourceJS {
	void LogInfo(char const* const pszFormat, ...) noexcept {
		std::va_list Arguments;
		va_start(Arguments, pszFormat);
		Print(pszFormat, Arguments);
		va_end(Arguments);
	}

	void LogWarning(char const* const pszFormat, ...) noexcept {
		std::va_list Arguments;
		va_start(Arguments, pszFormat);
		Print(pszFormat, Arguments);
		va_end(Arguments);
	}

	void LogError(char const* const pszFormat, ...) noexcept {
		std::va_list Arguments;
		va_start(Arguments, pszFormat);
		Print(pszFormat, Arguments);
		va_end(Arguments);
	}
} // namespace SourceJS

int main(const int nArgumentCount, char** const ppszArguments) {
	using SourceJS::AdvanceProfilerFrame;
	using SourceJS::DispatchProfilerCommand;
	using SourceJS::InitializeProfiler;
	using SourceJS::IsProfilerRecording;
	using SourceJS::ProfilerScope;
	using SourceJS::ShutdownProfiler;
	std::filesystem::path PathOutput {};
	if (nArgumentCount == 2) {
		PathOutput = ppszArguments[1];
	}

	InitializeProfiler(PathOutput);
	if (IsProfilerRecording()) {
		return 1;
	}

	DispatchProfilerCommand(std::array<std::string, 1> { "start" });
	if (!IsProfilerRecording()) {
		return 2;
	}

	bool bWorkerRecording = false;
	auto RecordOnWorker = [&bWorkerRecording] {
		bWorkerRecording = IsProfilerRecording();
		ProfilerScope Scope("worker", "unrecorded zone");
	};
	std::thread Worker(RecordOnWorker);
	Worker.join();

	if (bWorkerRecording) {
		return 3;
	}

	{
		ProfilerScope Frame({}, "SourceJS frame");
		ProfilerScope Entry("example", "entry");
		ProfilerScope Child({}, "native child", kProfileSourcePath, 54);
	}
	DispatchProfilerCommand(std::array<std::string, 1> { "stop" });
	if (IsProfilerRecording()) {
		return 4;
	}

	DispatchProfilerCommand(std::array<std::string, 1> { "top" });
	DispatchProfilerCommand(std::array<std::string, 2> { "show", "example" });
	if (!PathOutput.empty()) {
		DispatchProfilerCommand(std::array<std::string, 3> { "export", "perfetto", "../Escape" });
		DispatchProfilerCommand(std::array<std::string, 3> { "export", "perfetto", "CheckedTrace" });
	}

	DispatchProfilerCommand(std::array<std::string, 2> { "tracy", "status" });
	std::string strAction {};
	while (std::getline(std::cin, strAction)) {
		DispatchProfilerCommand(std::array<std::string, 2> { "tracy", strAction });
		AdvanceProfilerFrame();
	}
	ShutdownProfiler();
	if (!PathOutput.empty()) {
		InitializeProfiler(PathOutput);
		SourceJS::CPUProfile Profile {
			100,
			130,
			{
				{ 1, 0, 0, -1, -1, "(root)", "", { 2 } },
				{ 2, 2, 42, 53, 6, "TestCPU", kProfileSourcePath, {} },
			},
			{ 2, 2 },
			{ 10, 14 },
		};
		SourceJS::PublishCPUProfile(std::move(Profile));
		DispatchProfilerCommand(std::array<std::string, 3> { "export", "cpuprofile", "CheckedCPU" });
		ShutdownProfiler();
	}

	return 0;
}
