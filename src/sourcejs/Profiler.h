#pragma once

// Compatibility profile (4.1): the canonical reserved include guard is intentional.
#ifndef _SOURCEJSPROFILER_H_
#define _SOURCEJSPROFILER_H_

// C++
#include <chrono>
#include <cstddef>
#include <cstdint>

// STL
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace SourceJS {

	struct CPUProfileNode {
		unsigned int m_unID;
		unsigned int m_unHitCount;
		int m_nScriptID;
		int m_nLine;
		int m_nColumn;
		std::string m_strFunctionName;
		std::string m_strURL;
		std::vector<unsigned int> m_vecChildren;
	};

	struct CPUProfile {
		std::int64_t m_nStartTime;
		std::int64_t m_nEndTime;
		std::vector<CPUProfileNode> m_vecNodes;
		std::vector<unsigned int> m_vecSamples;
		std::vector<std::int64_t> m_vecTimeDeltas;
	};

	struct ProfilerReportRow {
		std::string m_strName;
		std::size_t m_unCalls;
		double m_dblTotalMilliseconds;
		double m_dblSelfMilliseconds;
		double m_dblP95Milliseconds;
		double m_dblMaximumMilliseconds;
	};

	struct ProfilerExportStatus {
		bool m_bPending;
		bool m_bFinished;
		bool m_bSuccessful;
		std::string m_strFormat;
		std::string m_strMessage;
	};

	// The game thread owns active scopes. Borrowed strings must remain valid until the scope ends.
	class ProfilerScope {
	public:
		ProfilerScope(std::string_view strvPluginName, std::string_view strvZoneName, std::string_view strvSourcePath = {}, std::uint32_t unSourceLine = 0) noexcept;
		~ProfilerScope();

		ProfilerScope(ProfilerScope const&) = delete;
		ProfilerScope& operator=(ProfilerScope const&) = delete;

	private:
		ProfilerScope* m_pParent;
		std::string_view m_strvPluginName;
		std::string_view m_strvZoneName;
		std::string_view m_strvSourcePath;
		std::chrono::steady_clock::time_point m_Start;
		std::chrono::nanoseconds m_ChildElapsed;
		std::uint64_t m_unCaptureGeneration;
		std::uint64_t m_unTracyConnectionID;
		std::uint32_t m_unTracyZoneID;
		std::uint32_t m_unSourceLine;
		bool m_bTracyZoneActive;
		bool m_bActive;
	};

	// Initialize, advance and shut down on the game thread. The data path is borrowed through shutdown.
	void InitializeProfiler(std::filesystem::path const& PathSourceJSData) noexcept;
	void ShutdownProfiler();
	void AdvanceProfilerFrame();
	bool IsProfilerRecording() noexcept;

	bool IsTracyConnected() noexcept;
	bool IsTracyEnabledForMCP() noexcept;
	bool EnableTracyForMCP() noexcept;
	bool DisableTracyForMCP() noexcept;

	// Copy V8-owned data before publishing. These operations are game-thread confined.
	void SetCPUProfilerRecording(bool bRecording) noexcept;
	void PublishCPUProfile(CPUProfile&& Profile);
	std::size_t GetCompletedCPUProfileSampleCount() noexcept;

	// Game-thread report. A limit of zero uses the 30-row cap. Failure clears the rows and zeroes both counts.
	bool BuildProfilerReport(std::string_view strvPluginName, std::string_view strvSort, std::size_t unLimit, std::vector<ProfilerReportRow>& vecRowsOut, std::size_t& unSampleCountOut, std::size_t& unDroppedSamplesOut) noexcept;

	// Queue and query on the game thread. The status query joins a finished worker before reading its result.
	bool QueueProfilerExport(std::string_view strvFormat, std::string_view strvName) noexcept;
	ProfilerExportStatus GetProfilerExportStatus() noexcept;

	void DispatchProfilerCommand(std::span<std::string const> spnArguments);

} // namespace SourceJS
#endif // _SOURCEJSPROFILER_H_
