#include "sourcejs/V8Runtime.h"

// C++
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <utility>

// STL
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// Third-party
#include <v8-profiler.h>

// Project
#include "sourcejs/Log.h"
#include "sourcejs/Profiler.h"

namespace SourceJS {
	namespace {

		using CPUProfilerOwner = std::unique_ptr<v8::CpuProfiler, void(*)(v8::CpuProfiler*)>;
		using CPUCaptureOwner = std::unique_ptr<v8::CpuProfile, void(*)(v8::CpuProfile*)>;
		using Clock = std::chrono::steady_clock;

		constexpr unsigned int kDefaultCaptureSeconds = 15;
		constexpr unsigned int kMaximumCaptureSeconds = 60;
		constexpr int kSamplingIntervalMicroseconds = 2000;
		constexpr unsigned int kMaximumSamples = 32'768;
		constexpr std::size_t kMaximumNodes = 32'768;
		constexpr std::size_t kMaximumStringBytes = 1024;

		void DisposeCPUProfiler(v8::CpuProfiler* const pProfiler) {
			pProfiler->Dispose();
		}

		void DeleteCPUCapture(v8::CpuProfile* const pCapture) {
			pCapture->Delete();
		}

		std::string CopyProfileString(char const* const pszValue) {
			constexpr unsigned char kContinuationByteMask = 0xC0;
			constexpr unsigned char kContinuationBytePattern = 0x80;

			if (!pszValue) {
				return {};
			}

			std::string_view const strvValue = pszValue;
			if (strvValue.size() <= kMaximumStringBytes) {
				return std::string(strvValue);
			}

			std::size_t unLength = kMaximumStringBytes;
			while ((unLength > 0) && ((static_cast<unsigned char>(strvValue[unLength]) & kContinuationByteMask) == kContinuationBytePattern)) {
				--unLength;
			}

			return std::string(strvValue.substr(0, unLength));
		}

		std::vector<CPUProfileNode> CopyProfileNodes(v8::CpuProfileNode const* const pRoot) {
			std::vector<CPUProfileNode> vecNodes {};

			// Iterate without recursing into an arbitrarily deep sampled JS stack.
			std::vector<v8::CpuProfileNode const*> vecPending { pRoot };
			while (!vecPending.empty()) {
				auto const* const pNode = vecPending.back();
				vecPending.pop_back();
				const int nChildCount = pNode->GetChildrenCount();
				if (vecNodes.size() >= kMaximumNodes) {
					throw std::range_error("V8 CPU capture exceeded its node limit.");
				}

				const std::size_t unRemainingCapacity = kMaximumNodes - vecNodes.size() - 1;
				if ((vecPending.size() > unRemainingCapacity) || (nChildCount < 0) || (static_cast<std::size_t>(nChildCount) > (unRemainingCapacity - vecPending.size()))) {
					throw std::range_error("V8 CPU capture exceeded its node limit.");
				}

				CPUProfileNode Node {};
				Node.m_unID = pNode->GetNodeId();
				Node.m_unHitCount = pNode->GetHitCount();
				Node.m_nScriptID = pNode->GetScriptId();
				Node.m_nLine = pNode->GetLineNumber() - 1;
				Node.m_nColumn = pNode->GetColumnNumber() - 1;
				Node.m_strFunctionName = CopyProfileString(pNode->GetFunctionNameStr());
				Node.m_strURL = CopyProfileString(pNode->GetScriptResourceNameStr());
				Node.m_vecChildren.reserve(static_cast<std::size_t>(nChildCount));
				for (int nChildIndex = 0; nChildIndex < nChildCount; ++nChildIndex) {
					Node.m_vecChildren.push_back(pNode->GetChild(nChildIndex)->GetNodeId());
				}

				for (int nChildIndex = nChildCount; nChildIndex > 0; --nChildIndex) {
					vecPending.push_back(pNode->GetChild(nChildIndex - 1));
				}

				vecNodes.push_back(std::move(Node));
			}

			return vecNodes;
		}

		CPUProfile CopyCPUProfile(v8::CpuProfile const& Capture) {
			CPUProfile Profile {};
			Profile.m_nStartTime = Capture.GetStartTime();
			Profile.m_nEndTime = Capture.GetEndTime();
			Profile.m_vecNodes = CopyProfileNodes(Capture.GetTopDownRoot());

			const int nSampleCount = Capture.GetSamplesCount();
			if ((nSampleCount < 0) || (static_cast<std::size_t>(nSampleCount) > kMaximumSamples)) {
				throw std::range_error("V8 CPU capture exceeded its sample limit.");
			}

			Profile.m_vecSamples.reserve(static_cast<std::size_t>(nSampleCount));
			Profile.m_vecTimeDeltas.reserve(static_cast<std::size_t>(nSampleCount));

			std::int64_t nLastTimestamp = Profile.m_nStartTime;
			for (int nSampleIndex = 0; nSampleIndex < nSampleCount; ++nSampleIndex) {
				const std::int64_t nTimestamp = Capture.GetSampleTimestamp(nSampleIndex);
				if (nTimestamp < nLastTimestamp) {
					throw std::range_error("V8 CPU capture timestamps are not monotonic.");
				}

				if ((nLastTimestamp < 0) && (nTimestamp > (std::numeric_limits<std::int64_t>::max() + nLastTimestamp))) {
					throw std::range_error("V8 CPU capture exceeded its timestamp delta limit.");
				}

				Profile.m_vecSamples.push_back(Capture.GetSample(nSampleIndex)->GetNodeId());
				Profile.m_vecTimeDeltas.push_back(nTimestamp - nLastTimestamp);
				nLastTimestamp = nTimestamp;
			}

			// A sample already queued by V8 may be timestamped just past the stop request.
			if (nLastTimestamp > Profile.m_nEndTime) {
				Profile.m_nEndTime = nLastTimestamp;
			}

			return Profile;
		}

	} // namespace

	void V8Runtime::FinishCPUProfile(const bool bKeepCapture) noexcept try {
		if (!m_pCPUProfiler) {
			return;
		}

		v8::Isolate::Scope IsolateScope(m_pIsolate);
		v8::HandleScope HandleScope(m_pIsolate);
		CPUProfilerOwner pProfiler(std::exchange(m_pCPUProfiler, nullptr), DisposeCPUProfiler);
		const std::uint32_t unProfilerID = std::exchange(m_unCPUProfilerID, 0);
		std::string const strPluginName = std::move(m_strCPUProfilePlugin);
		m_strCPUProfilePlugin.clear();
		SetCPUProfilerRecording(false);

		CPUCaptureOwner pCapture(pProfiler->Stop(unProfilerID), DeleteCPUCapture);
		if (!bKeepCapture) {
			return;
		}

		if (!pCapture || (pCapture->GetSamplesCount() == 0)) {
			LogWarning("V8 CPU capture has no samples. Plugin=\"%s\"", strPluginName.c_str());
			return;
		}

		PublishCPUProfile(CopyCPUProfile(*pCapture));
		LogInfo("V8 CPU capture completed Plugin=\"%s\" Samples=%zu", strPluginName.c_str(), GetCompletedCPUProfileSampleCount());
	} catch (std::exception const& Failure) {
		LogWarning("V8 CPU capture could not be saved: %s", Failure.what());
	} catch (...) {
		LogWarning("V8 CPU capture could not be saved.");
	}

	void V8Runtime::AdvanceCPUProfiler() {
		if (m_pCPUProfiler && (Clock::now() >= m_CPUProfileDeadline)) {
			FinishCPUProfile(true);
		}
	}

	void V8Runtime::DispatchCPUProfilerCommand(std::span<std::string const> const spnArguments) try {
		constexpr std::size_t kMinimumStartArguments = 2;
		constexpr std::size_t kMaximumStartArguments = 3;

		AdvanceCPUProfiler();

		std::string_view const strvAction = spnArguments.empty() ? std::string_view("status") : std::string_view(spnArguments.front());
		if ((strvAction == "status") && (spnArguments.size() <= 1)) {
			LogInfo("V8 CPU profiler Status=%s Plugin=\"%s\" LastSamples=%zu", m_pCPUProfiler ? "RECORDING" : "IDLE", m_strCPUProfilePlugin.c_str(), GetCompletedCPUProfileSampleCount());
			return;
		}

		if ((strvAction == "stop") && (spnArguments.size() == 1)) {
			if (m_pCPUProfiler) {
				FinishCPUProfile(true);
			} else {
				LogInfo("V8 CPU profiler is not recording.");
			}

			return;
		}

		if ((strvAction != "start") || (spnArguments.size() < kMinimumStartArguments) || (spnArguments.size() > kMaximumStartArguments)) {
			LogInfo("sjs profiler v8 [status|stop] | v8 start <Plugin> [<Seconds>]");
			return;
		}

		unsigned int unDurationSeconds = kDefaultCaptureSeconds;
		if (spnArguments.size() == kMaximumStartArguments) {
			std::string const& strSeconds = spnArguments.back();
			char const* const pszSecondsEnd = strSeconds.data() + strSeconds.size();
			std::from_chars_result const ParseResult = std::from_chars(strSeconds.data(), pszSecondsEnd, unDurationSeconds);
			if ((ParseResult.ec != std::errc()) || (ParseResult.ptr != pszSecondsEnd) || (unDurationSeconds == 0) || (unDurationSeconds > kMaximumCaptureSeconds)) {
				LogWarning("V8 CPU profiler duration must be 1-%u seconds.", kMaximumCaptureSeconds);
				return;
			}
		}

		if (!m_bInitialized || m_pCPUProfiler) {
			LogWarning("V8 CPU profiler requires an initialized runtime with no active CPU capture.");
			return;
		}

		std::string strPluginName = spnArguments[1];
		auto itPlugin = m_mapPluginRuntimes.find(strPluginName);
		if ((itPlugin == m_mapPluginRuntimes.end()) || itPlugin->second.m_bUnloading || itPlugin->second.m_Context.IsEmpty()) {
			LogWarning("V8 CPU profiler could not find a loaded plugin context Plugin=\"%s\"", strPluginName.c_str());
			return;
		}

		v8::Isolate::Scope IsolateScope(m_pIsolate);
		v8::HandleScope HandleScope(m_pIsolate);
		v8::Local<v8::Context> const LocalContext = itPlugin->second.m_Context.Get(m_pIsolate);
		CPUProfilerOwner pProfiler(v8::CpuProfiler::New(m_pIsolate), DisposeCPUProfiler);
		pProfiler->SetSamplingInterval(kSamplingIntervalMicroseconds);
		v8::CpuProfilingResult const StartResult = pProfiler->Start(v8::CpuProfilingOptions(v8::kLeafNodeLineNumbers, kMaximumSamples, kSamplingIntervalMicroseconds, LocalContext));
		if (StartResult.status != v8::CpuProfilingStatus::kStarted) {
			LogWarning("V8 CPU profiler could not begin sampling.");
			return;
		}

		m_strCPUProfilePlugin = std::move(strPluginName);
		m_CPUProfileDeadline = Clock::now() + std::chrono::seconds(unDurationSeconds);
		m_unCPUProfilerID = StartResult.id;
		m_pCPUProfiler = pProfiler.release();
		SetCPUProfilerRecording(true);

		LogInfo("V8 CPU profiler started Plugin=\"%s\" DurationSeconds=%u", m_strCPUProfilePlugin.c_str(), unDurationSeconds);
	} catch (...) {
		LogError("V8 CPU profiler command failed.");
	}

	bool V8Runtime::IsCPUProfilerRecording() const noexcept {
		return m_pCPUProfiler != nullptr;
	}

	std::string V8Runtime::GetCPUProfilerPlugin() const {
		return m_strCPUProfilePlugin;
	}

} // namespace SourceJS
