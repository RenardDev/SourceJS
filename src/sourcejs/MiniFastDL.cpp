#include "sourcejs/MiniFastDL.h"

// General
#if defined(_WIN32)
#include <WinSock2.h>
#endif

// C++
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>

// STL
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

// Third-party
#include <bzlib.h>
#include <event2/buffer.h>
#include <event2/event.h>
#include <event2/http.h>
#include <event2/thread.h>
#include <event2/util.h>

namespace SourceJS {

	namespace {

		enum class CompressionState {
			Idle = 0,
			Queued,
			Ready,
			Failed
		};

		constexpr std::size_t kMaximumAssetBytes = 8 * 1024 * 1024;
		constexpr std::size_t kMaximumIndexedBytes = 64 * 1024 * 1024;
		constexpr std::size_t kMaximumAssetCount = 4096;
		constexpr std::size_t kMaximumArchiveCount = 64;
		constexpr std::size_t kMaximumPathBytes = 240;
		constexpr std::uint32_t kVPKSignature = 0x55AA1234;
		constexpr std::uint16_t kInlineArchiveIndex = 0x7FFF;
		constexpr std::uint16_t kVPKEntryTerminator = 0xFFFF;

		constexpr int kMaximumHTTPConnections = 32;
		constexpr int kHTTPTimeoutSeconds = 3;
		constexpr ev_ssize_t kMaximumHTTPHeaderBytes = 4096;

		constexpr std::size_t kCompressionWorkerCount = 2;
		constexpr std::size_t kMaximumCompressionQueue = 16;
		constexpr long kCompletionIntervalMicroseconds = 10'000;

		struct AssetBytes {
			AssetBytes() noexcept;
			AssetBytes(std::shared_ptr<char const> pchData, const std::size_t unSize) noexcept;

			std::shared_ptr<char const> m_pchData;
			std::size_t m_unSize;
		};

		AssetBytes::AssetBytes() noexcept {
			m_unSize = 0;
		}

		AssetBytes::AssetBytes(std::shared_ptr<char const> pchData, const std::size_t unSize) noexcept :
			m_pchData(std::move(pchData)),
			m_unSize(unSize)
		{
		}

		class Asset {
		public:
			explicit Asset(AssetBytes Bytes);

			AssetBytes m_Bytes;
			AssetBytes m_Compressed;
			std::atomic<CompressionState> m_CompressionState;
		};

		Asset::Asset(AssetBytes Bytes) :
			m_Bytes(std::move(Bytes)),
			m_CompressionState(CompressionState::Idle)
		{
		}

		struct ArchiveRead {
			ArchiveRead(const std::size_t unOffset, const std::span<char> spnDestination) noexcept;

			std::size_t m_unOffset;
			std::span<char> m_spnDestination;
		};

		ArchiveRead::ArchiveRead(const std::size_t unOffset, const std::span<char> spnDestination) noexcept :
			m_unOffset(unOffset),
			m_spnDestination(spnDestination)
		{
		}

		struct ArchiveData {
			explicit ArchiveData(const std::size_t unSize) noexcept;

			std::size_t m_unSize;
			std::vector<ArchiveRead> m_vecReads;
		};

		ArchiveData::ArchiveData(const std::size_t unSize) noexcept :
			m_unSize(unSize)
		{
		}

		struct ArchiveIndex {
			ArchiveIndex(std::string const& strPluginName, std::filesystem::path const& PathArchive);

			std::string m_strPluginName;
			std::filesystem::path m_PathArchive;
			std::map<std::string, std::shared_ptr<Asset>, std::less<>> m_mapAssets;
			std::size_t m_unBytes;
		};

		ArchiveIndex::ArchiveIndex(std::string const& strPluginName, std::filesystem::path const& PathArchive) :
			m_strPluginName(strPluginName),
			m_PathArchive(PathArchive)
		{
			m_unBytes = 0;
		}

		struct PendingResponse {
			PendingResponse(evhttp_request* const pRequest, std::shared_ptr<Asset> pAsset, const std::chrono::steady_clock::time_point Deadline) noexcept;

			evhttp_request* m_pRequest;
			std::shared_ptr<Asset> m_pAsset;
			std::chrono::steady_clock::time_point m_Deadline;
		};

		PendingResponse::PendingResponse(evhttp_request* const pRequest, std::shared_ptr<Asset> pAsset, const std::chrono::steady_clock::time_point Deadline) noexcept :
			m_pRequest(pRequest),
			m_pAsset(std::move(pAsset)),
			m_Deadline(Deadline)
		{
		}

		struct TransportState {
			TransportState();

			std::mutex m_Mutex;
			std::vector<ArchiveIndex> m_vecArchives;
			std::mutex m_CompressionMutex;
			std::condition_variable m_CompressionWake;
			std::deque<std::shared_ptr<Asset>> m_deqCompression;
			std::vector<std::thread> m_vecCompressors;
			std::map<evhttp_connection*, PendingResponse> m_mapPendingResponses;
			event_base* m_pBase;
			evhttp* m_pHTTP;
			event* m_pCompletionTimer;
			std::thread m_Thread;
			bool m_bBzip2;
			bool m_bStopCompression;
		};

		TransportState::TransportState() {
			m_pBase = nullptr;
			m_pHTTP = nullptr;
			m_pCompletionTimer = nullptr;
			m_bBzip2 = false;
			m_bStopCompression = false;
		}

#if defined(_WIN32)
		class SocketInitialization {
		public:
			SocketInitialization() noexcept;
			~SocketInitialization() noexcept;
			SocketInitialization(SocketInitialization const&) = delete;
			SocketInitialization& operator=(SocketInitialization const&) = delete;

			void ReleaseOwnership() noexcept;
			bool IsReady() const noexcept;

		private:
			bool m_bOwnsStartup;
		};

		SocketInitialization::SocketInitialization() noexcept {
			constexpr WORD kWinsockVersion = MAKEWORD(2, 2);

			WSADATA Information {};
			m_bOwnsStartup = WSAStartup(kWinsockVersion, &Information) == 0;
		}

		SocketInitialization::~SocketInitialization() noexcept {
			if (m_bOwnsStartup) {
				WSACleanup();
			}
		}

		void SocketInitialization::ReleaseOwnership() noexcept {
			m_bOwnsStartup = false;
		}

		bool SocketInitialization::IsReady() const noexcept {
			return m_bOwnsStartup;
		}
#endif

		TransportState& GetTransport() {
			static TransportState s_State {};

			return s_State;
		}

		bool IsAssetPath(std::string_view strvPath) {
			if (strvPath.empty() || (strvPath.size() > kMaximumPathBytes) || (strvPath.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_/.-") != std::string_view::npos)) {
				return false;
			}

			const std::size_t unDot = strvPath.rfind('.');
			if (unDot == std::string_view::npos) {
				return false;
			}

			std::string_view const strvExtension = strvPath.substr(unDot);
			const bool bSupportedAssetType =
				(strvPath.starts_with("models/") && ((strvExtension == ".mdl") || (strvExtension == ".vtx") || (strvExtension == ".vvd") || (strvExtension == ".phy") || (strvExtension == ".ani"))) ||
				(strvPath.starts_with("materials/") && ((strvExtension == ".vmt") || (strvExtension == ".vtf") || (strvExtension == ".png"))) ||
				(strvPath.starts_with("sound/") && ((strvExtension == ".wav") || (strvExtension == ".mp3"))) ||
				(strvPath.starts_with("particles/") && (strvExtension == ".pcf"));
			if (!bSupportedAssetType) {
				return false;
			}

			while (!strvPath.empty()) {
				const std::size_t unSlash = strvPath.find('/');
				std::string_view const strvComponent = strvPath.substr(0, unSlash);
				if (strvComponent.empty() || (strvComponent == ".") || (strvComponent == "..")) {
					return false;
				}

				if (unSlash == std::string_view::npos) {
					return true;
				}

				strvPath.remove_prefix(unSlash + 1);
			}

			return false;
		}

		bool ReadU16LE(std::span<unsigned char const> spnBytes, const std::size_t unOffset, std::uint16_t& unValueOut) {
			if ((unOffset > spnBytes.size()) || (sizeof(std::uint16_t) > (spnBytes.size() - unOffset))) {
				return false;
			}

			unValueOut = static_cast<std::uint16_t>((std::uint16_t(spnBytes[unOffset + 1]) << 8) | spnBytes[unOffset]);

			return true;
		}

		bool ReadU32LE(std::span<unsigned char const> spnBytes, const std::size_t unOffset, std::uint32_t& unValueOut) {
			if ((unOffset > spnBytes.size()) || (sizeof(std::uint32_t) > (spnBytes.size() - unOffset))) {
				return false;
			}

			std::uint16_t unUpperValue {};
			std::uint16_t unLowerValue {};
			if (!ReadU16LE(spnBytes, unOffset + 2, unUpperValue) || !ReadU16LE(spnBytes, unOffset, unLowerValue)) {
				return false;
			}

			unValueOut = (std::uint32_t(unUpperValue) << 16) | unLowerValue;

			return true;
		}

		bool ReadTreeName(std::span<unsigned char const>& spnTree, std::string_view& strvNameOut) {
			if (spnTree.empty()) {
				return false;
			}

			char const* const pchStart = reinterpret_cast<char const*>(spnTree.data());
			char const* const pchEnd = static_cast<char const*>(std::memchr(pchStart, 0, std::min(spnTree.size(), kMaximumPathBytes + 1)));
			if (!pchEnd) {
				return false;
			}

			const std::size_t unLength = static_cast<std::size_t>(pchEnd - pchStart);
			strvNameOut = std::string_view(pchStart, unLength);
			spnTree = spnTree.subspan(unLength + 1);

			return true;
		}

		// The caller bounds both ranges and their combined size before allocating the shared buffer.
		AssetBytes PrepareAssetBytes(std::span<unsigned char const> spnPreload, const std::size_t unOffset, const std::size_t unLength, std::vector<ArchiveRead>& vecReadsOut) {
			const std::size_t unSize = spnPreload.size() + unLength;
			std::shared_ptr<char[]> pchStorage = std::make_shared_for_overwrite<char[]>(std::max(unSize, std::size_t(1)));
			char* const pchData = pchStorage.get();
			if (!spnPreload.empty()) {
				std::memcpy(pchData, spnPreload.data(), spnPreload.size());
			}

			if (unLength != 0) {
				vecReadsOut.push_back({ unOffset, std::span<char>(pchData + spnPreload.size(), unLength) });
			}

			return { std::shared_ptr<char const>(std::move(pchStorage), pchData), unSize };
		}

		bool ReadTreeEntry(std::span<unsigned char const>& spnTree, ArchiveData& Data, std::string const& strName, ArchiveIndex& Archive) {
			constexpr std::size_t kEntrySize = 18;
			constexpr std::size_t kPreloadSizeOffset = 4;
			constexpr std::size_t kArchiveIndexOffset = 6;
			constexpr std::size_t kArchiveDataOffsetField = 8;
			constexpr std::size_t kDataSizeOffset = 12;
			constexpr std::size_t kTerminatorOffset = 16;

			if (spnTree.size() < kEntrySize) {
				return false;
			}

			std::uint16_t unPreloadValue {};
			std::uint16_t unArchiveIndex {};
			std::uint32_t unOffsetValue {};
			std::uint32_t unLengthValue {};
			std::uint16_t unTerminator {};
			if (!ReadU16LE(spnTree, kPreloadSizeOffset, unPreloadValue) || !ReadU16LE(spnTree, kArchiveIndexOffset, unArchiveIndex) ||
				!ReadU32LE(spnTree, kArchiveDataOffsetField, unOffsetValue) || !ReadU32LE(spnTree, kDataSizeOffset, unLengthValue) ||
				!ReadU16LE(spnTree, kTerminatorOffset, unTerminator)) {
				return false;
			}

			const std::size_t unPreload = unPreloadValue;
			const std::size_t unOffset = unOffsetValue;
			const std::size_t unLength = unLengthValue;
			if ((unTerminator != kVPKEntryTerminator) || (unPreload > (spnTree.size() - kEntrySize))) {
				return false;
			}

			std::span<unsigned char const> const spnPreload = spnTree.subspan(kEntrySize, unPreload);
			spnTree = spnTree.subspan(kEntrySize + unPreload);

			if (!IsAssetPath(strName) || ((unArchiveIndex != kInlineArchiveIndex) && (unLength != 0))) {
				return true;
			}

			if (((unLength != 0) && ((unOffset > Data.m_unSize) || (unLength > (Data.m_unSize - unOffset)))) ||
				(unPreload > kMaximumAssetBytes) || (unLength > (kMaximumAssetBytes - unPreload))) {
				return false;
			}

			const std::size_t unBytes = unPreload + unLength;
			if ((Archive.m_mapAssets.size() >= kMaximumAssetCount) || (unBytes > (kMaximumIndexedBytes - Archive.m_unBytes))) {
				return false;
			}

			AssetBytes Bytes = PrepareAssetBytes(spnPreload, unOffset, unLength, Data.m_vecReads);
			if (!Archive.m_mapAssets.try_emplace(strName, std::make_shared<Asset>(std::move(Bytes))).second) {
				return false;
			}

			Archive.m_unBytes += unBytes;

			return true;
		}

		bool ReadArchiveTree(std::span<unsigned char const> spnTree, ArchiveData& Data, ArchiveIndex& Archive) {
			std::string_view strvExtension {};
			std::string strName {};

			while (ReadTreeName(spnTree, strvExtension)) {
				if (strvExtension.empty()) {
					return spnTree.empty();
				}

				for (;;) {
					std::string_view strvDirectory {};
					if (!ReadTreeName(spnTree, strvDirectory)) {
						return false;
					}

					if (strvDirectory.empty()) {
						break;
					}

					for (;;) {
						std::string_view strvStem {};
						if (!ReadTreeName(spnTree, strvStem)) {
							return false;
						}

						if (strvStem.empty()) {
							break;
						}

						strName.assign(strvDirectory);
						strName += '/';
						strName += strvStem;
						strName += '.';
						strName += strvExtension;

						if (!ReadTreeEntry(spnTree, Data, strName, Archive)) {
							return false;
						}
					}
				}
			}

			return false;
		}

		bool ReadArchiveData(std::istream& Stream, const std::size_t unDataStart, std::vector<ArchiveRead>& vecReads, std::size_t& unEndOut) {
			constexpr std::size_t kMaximumMergedReadBytes = 64 * 1024;

			// The caller positions the stream at the data section and validates every destination range.
			// The archive owns the destinations and is published only after every read succeeds.
			auto CompareOffsets = [](ArchiveRead const& Left, ArchiveRead const& Right) {
				return Left.m_unOffset < Right.m_unOffset;
			};
			if (!std::is_sorted(vecReads.begin(), vecReads.end(), CompareOffsets)) {
				std::sort(vecReads.begin(), vecReads.end(), CompareOffsets);
			}

			std::size_t unRelativePosition = 0;
			auto ReadRange = [&Stream, unDataStart, &unRelativePosition](const std::size_t unOffset, std::span<char> spnDestination) {
				if ((unOffset != unRelativePosition) && !Stream.seekg(static_cast<std::streamoff>(unDataStart + unOffset))) {
					return false;
				}

				if (!Stream.read(spnDestination.data(), static_cast<std::streamsize>(spnDestination.size()))) {
					return false;
				}

				unRelativePosition = unOffset + spnDestination.size();

				return true;
			};

			// Batch adjacent small reads without copying large payloads through the buffer.
			std::unique_ptr<char[]> pchReadBuffer {};
			for (std::size_t unReadIndex = 0; unReadIndex < vecReads.size();) {
				ArchiveRead const& First = vecReads[unReadIndex];
				std::size_t unReadBytes = First.m_spnDestination.size();
				std::size_t unNextReadIndex = unReadIndex + 1;

				while ((unNextReadIndex < vecReads.size()) && (unReadBytes < kMaximumMergedReadBytes)) {
					ArchiveRead const& Next = vecReads[unNextReadIndex];
					const std::size_t unLength = Next.m_spnDestination.size();
					if ((Next.m_unOffset != (First.m_unOffset + unReadBytes)) || (unLength > (kMaximumMergedReadBytes - unReadBytes))) {
						break;
					}

					unReadBytes += unLength;
					++unNextReadIndex;
				}

				if (unNextReadIndex == (unReadIndex + 1)) {
					if (!ReadRange(First.m_unOffset, First.m_spnDestination)) {
						return false;
					}

				} else {
					if (!pchReadBuffer) {
						pchReadBuffer = std::make_unique_for_overwrite<char[]>(kMaximumMergedReadBytes);
					}

					if (!ReadRange(First.m_unOffset, std::span<char>(pchReadBuffer.get(), unReadBytes))) {
						return false;
					}

					for (std::size_t unBufferedReadIndex = unReadIndex; unBufferedReadIndex < unNextReadIndex; ++unBufferedReadIndex) {
						ArchiveRead const& Read = vecReads[unBufferedReadIndex];
						std::memcpy(Read.m_spnDestination.data(), pchReadBuffer.get() + (Read.m_unOffset - First.m_unOffset), Read.m_spnDestination.size());
					}
				}

				unReadIndex = unNextReadIndex;
			}

			unEndOut = unDataStart + unRelativePosition;

			return true;
		}

		bool ReadArchive(ArchiveIndex& Archive) {
			constexpr std::uint32_t kVPKVersion1 = 1;
			constexpr std::uint32_t kVPKVersion2 = 2;
			constexpr std::size_t kVersion1HeaderBytes = 12;
			constexpr std::size_t kVersion2HeaderBytes = 28;
			constexpr std::size_t kSignatureOffset = 0;
			constexpr std::size_t kVersionOffset = 4;
			constexpr std::size_t kTreeSizeOffset = 8;
			constexpr std::size_t kDataSizeOffset = kVersion1HeaderBytes;

			std::ifstream Stream(Archive.m_PathArchive, std::ios::binary | std::ios::ate);
			const std::streamoff nSize = Stream.tellg();
			if ((nSize < static_cast<std::streamoff>(kVersion1HeaderBytes)) || (nSize > static_cast<std::streamoff>(kMaximumIndexedBytes))) {
				return false;
			}

			const std::size_t unArchiveBytes = static_cast<std::size_t>(nSize);
			std::array<unsigned char, kVersion2HeaderBytes> arrHeader {};
			if (!Stream.seekg(0) || !Stream.read(reinterpret_cast<char*>(arrHeader.data()), kVersion1HeaderBytes)) {
				return false;
			}

			std::uint32_t unSignature {};
			std::uint32_t unVersion {};
			if (!ReadU32LE(arrHeader, kSignatureOffset, unSignature) || !ReadU32LE(arrHeader, kVersionOffset, unVersion) ||
				(unSignature != kVPKSignature) || ((unVersion != kVPKVersion1) && (unVersion != kVPKVersion2))) {
				return false;
			}

			const std::size_t unHeaderBytes = (unVersion == kVPKVersion1) ? kVersion1HeaderBytes : kVersion2HeaderBytes;
			std::uint32_t unTreeBytesValue {};
			if (!ReadU32LE(arrHeader, kTreeSizeOffset, unTreeBytesValue)) {
				return false;
			}

			const std::size_t unTreeBytes = unTreeBytesValue;
			if ((unHeaderBytes > unArchiveBytes) || (unTreeBytes > (unArchiveBytes - unHeaderBytes))) {
				return false;
			}

			if ((unVersion == kVPKVersion2) && !Stream.read(reinterpret_cast<char*>(arrHeader.data() + kVersion1HeaderBytes), kVersion2HeaderBytes - kVersion1HeaderBytes)) {
				return false;
			}

			const std::size_t unRemaining = unArchiveBytes - unHeaderBytes - unTreeBytes;
			std::uint32_t unDataBytesValue {};
			if ((unVersion == kVPKVersion2) && !ReadU32LE(arrHeader, kDataSizeOffset, unDataBytesValue)) {
				return false;
			}

			const std::size_t unDataBytes = (unVersion == kVPKVersion1) ? unRemaining : unDataBytesValue;
			if (unDataBytes > unRemaining) {
				return false;
			}

			std::unique_ptr<unsigned char[]> pTree = std::make_unique_for_overwrite<unsigned char[]>(unTreeBytes);
			if (!Stream.read(reinterpret_cast<char*>(pTree.get()), static_cast<std::streamsize>(unTreeBytes))) {
				return false;
			}

			const std::size_t unDataStart = unHeaderBytes + unTreeBytes;
			ArchiveData Data(unDataBytes);
			if (!ReadArchiveTree(std::span<unsigned char const>(pTree.get(), unTreeBytes), Data, Archive)) {
				return false;
			}

			std::size_t unDataEnd {};
			if (!ReadArchiveData(Stream, unDataStart, Data.m_vecReads, unDataEnd)) {
				return false;
			}

			if (unDataEnd == unArchiveBytes) {
				return true;
			}

			// Unserved ranges are not read, but the file must still cover its original extent.
			return Stream.seekg(0, std::ios::end).tellg() >= nSize;
		}

		std::shared_ptr<Asset> FindAsset(TransportState& State, std::string_view strvPath) {
			std::scoped_lock ArchiveLock(State.m_Mutex);

			for (auto const& Archive : State.m_vecArchives) {
				auto itAsset = Archive.m_mapAssets.find(strvPath);
				if (itAsset != Archive.m_mapAssets.end()) {
					return itAsset->second;
				}
			}

			return {};
		}

		AssetBytes CompressAsset(std::string strSource) {
			constexpr std::size_t kBzip2ReserveBytes = 601;
			constexpr std::size_t kBzip2ExpansionDivisor = 100;
			constexpr std::size_t kMaximumBzip2BufferSize = std::numeric_limits<unsigned int>::max();
			constexpr int kBzip2BlockSize = 5;
			constexpr int kBzip2Verbosity = 0;
			constexpr int kBzip2WorkFactor = 30;

			const std::size_t unSourceLength = strSource.size();
			const std::size_t unExpansionBytes = unSourceLength / kBzip2ExpansionDivisor;
			if ((unSourceLength > (kMaximumBzip2BufferSize - kBzip2ReserveBytes)) ||
				(unExpansionBytes > (kMaximumBzip2BufferSize - kBzip2ReserveBytes - unSourceLength))) {
				return {};
			}

			const unsigned int unSourceBytes = static_cast<unsigned int>(unSourceLength);
			unsigned int unDestinationBytes = static_cast<unsigned int>(unSourceLength + unExpansionBytes + kBzip2ReserveBytes);
			std::shared_ptr<std::string> pCompressed = std::make_shared<std::string>(unDestinationBytes, '\0');
			if (BZ2_bzBuffToBuffCompress(pCompressed->data(), &unDestinationBytes, strSource.data(), unSourceBytes, kBzip2BlockSize, kBzip2Verbosity, kBzip2WorkFactor) != BZ_OK) {
				return {};
			}

			pCompressed->resize(unDestinationBytes);

			char const* const pchData = pCompressed->data();

			return { std::shared_ptr<char const>(std::move(pCompressed), pchData), unDestinationBytes };
		}

		void RunCompressor(TransportState& State) noexcept {
			for (;;) {
				std::shared_ptr<Asset> pAsset {};
				{
					std::unique_lock CompressionLock(State.m_CompressionMutex);
					State.m_CompressionWake.wait(CompressionLock, [&State]() {
						return State.m_bStopCompression || !State.m_deqCompression.empty();
					});

					if (State.m_bStopCompression) {
						return;
					}

					pAsset = std::move(State.m_deqCompression.front());
					State.m_deqCompression.pop_front();
				}

				try {
					AssetBytes const& Bytes = pAsset->m_Bytes;
					pAsset->m_Compressed = CompressAsset(std::string(Bytes.m_pchData.get(), Bytes.m_unSize));

					// The HTTP thread reads the published state before accessing the compressed bytes.
					pAsset->m_CompressionState.store(pAsset->m_Compressed.m_pchData ? CompressionState::Ready : CompressionState::Failed);
				} catch (...) {
					pAsset->m_CompressionState.store(CompressionState::Failed);
				}
			}
		}

		void StopCompressors(TransportState& State) noexcept {
			{
				std::scoped_lock CompressionLock(State.m_CompressionMutex);
				State.m_bStopCompression = true;
				for (auto const& pAsset : State.m_deqCompression) {
					pAsset->m_CompressionState.store(CompressionState::Idle);
				}

				State.m_deqCompression.clear();
			}

			State.m_CompressionWake.notify_all();

			// The transport owner joins each successfully started worker once.
			for (auto& Compressor : State.m_vecCompressors) {
				Compressor.join();
			}

			State.m_vecCompressors.clear();
		}

		bool QueueCompression(TransportState& State, std::shared_ptr<Asset> const& pAsset) {
			{
				std::scoped_lock CompressionLock(State.m_CompressionMutex);
				if (pAsset->m_CompressionState.load() != CompressionState::Idle) {
					return true;
				}

				if (State.m_deqCompression.size() >= kMaximumCompressionQueue) {
					return false;
				}

				State.m_deqCompression.push_back(pAsset);
				pAsset->m_CompressionState.store(CompressionState::Queued);
			}

			State.m_CompressionWake.notify_one();

			return true;
		}

		void ReleaseHTTPBytes(void const*, std::size_t, void* const pStorage) noexcept {
			delete static_cast<std::shared_ptr<char const>*>(pStorage);
		}

		void SendAsset(evhttp_request* const pRequest, AssetBytes const& Bytes) {
			if (!Bytes.m_pchData) {
				evhttp_send_error(pRequest, HTTP_NOTFOUND, nullptr);
				return;
			}

			evkeyvalq* const pHeaders = evhttp_request_get_output_headers(pRequest);
			std::string const strLength = std::to_string(Bytes.m_unSize);
			if ((evhttp_add_header(pHeaders, "Content-Type", "application/octet-stream") != 0) ||
				(evhttp_add_header(pHeaders, "Content-Length", strLength.c_str()) != 0) || (evhttp_add_header(pHeaders, "Connection", "close") != 0)) {
				evhttp_send_error(pRequest, HTTP_SERVUNAVAIL, nullptr);
				return;
			}

			if ((evhttp_request_get_command(pRequest) == EVHTTP_REQ_GET) && (Bytes.m_unSize != 0)) {
				evbuffer* const pBody = evhttp_request_get_output_buffer(pRequest);
				std::unique_ptr<std::shared_ptr<char const>> pStorage = std::make_unique<std::shared_ptr<char const>>(Bytes.m_pchData);
				if (evbuffer_add_reference(pBody, Bytes.m_pchData.get(), Bytes.m_unSize, ReleaseHTTPBytes, pStorage.get()) != 0) {
					evhttp_send_error(pRequest, HTTP_SERVUNAVAIL, nullptr);
					return;
				}

				pStorage.release();
			}

			evhttp_send_reply(pRequest, HTTP_OK, nullptr, nullptr);
		}

		void OnPendingConnectionClosed(evhttp_connection* const pConnection, void* const pData) noexcept {
			TransportState& State = *static_cast<TransportState*>(pData);
			auto itPending = State.m_mapPendingResponses.find(pConnection);
			if (itPending == State.m_mapPendingResponses.end()) {
				return;
			}

			evhttp_request* const pRequest = itPending->second.m_pRequest;
			State.m_mapPendingResponses.erase(itPending);

			// Libevent detaches an unanswered request on timeout/EOF instead of freeing it.
			if (!evhttp_request_get_connection(pRequest)) {
				evhttp_request_free(pRequest);
			}
		}

		void SendCompletedCompression(evutil_socket_t, short, void* const pData) noexcept {
			TransportState& State = *static_cast<TransportState*>(pData);
			std::chrono::steady_clock::time_point const Now = std::chrono::steady_clock::now();

			for (auto itPending = State.m_mapPendingResponses.begin(); itPending != State.m_mapPendingResponses.end();) {
				evhttp_request* const pRequest = itPending->second.m_pRequest;
				evhttp_connection* const pConnection = evhttp_request_get_connection(pRequest);
				if (!pConnection) {
					itPending = State.m_mapPendingResponses.erase(itPending);
					evhttp_request_free(pRequest);
					continue;
				}

				Asset const& ResponseAsset = *itPending->second.m_pAsset;
				const CompressionState CurrentState = ResponseAsset.m_CompressionState.load();
				if ((CurrentState == CompressionState::Queued) && (itPending->second.m_Deadline > Now)) {
					++itPending;
					continue;
				}

				AssetBytes const Bytes = (CurrentState == CompressionState::Ready) ? ResponseAsset.m_Compressed : AssetBytes {};
				itPending = State.m_mapPendingResponses.erase(itPending);
				evhttp_connection_set_closecb(pConnection, nullptr, nullptr);

				try {
					if (CurrentState == CompressionState::Queued) {
						evhttp_send_error(pRequest, HTTP_SERVUNAVAIL, nullptr);

					} else {
						SendAsset(pRequest, Bytes);
					}
				} catch (...) {
					evhttp_send_error(pRequest, HTTP_INTERNAL, nullptr);
				}
			}
		}

		void HandleRequest(evhttp_request* const pRequest, void* const pData) noexcept {
			constexpr std::string_view kBzip2Suffix = ".bz2";

			try {
				TransportState& State = *static_cast<TransportState*>(pData);
				const evhttp_cmd_type Method = evhttp_request_get_command(pRequest);
				char const* const pszURI = evhttp_request_get_uri(pRequest);
				std::string_view strvPath = pszURI ? pszURI : "";
				if (strvPath.empty() || (strvPath.front() != '/') || ((Method != EVHTTP_REQ_GET) && (Method != EVHTTP_REQ_HEAD))) {
					evhttp_send_error(pRequest, HTTP_NOTFOUND, nullptr);
					return;
				}

				strvPath.remove_prefix(1);
				const bool bCompressed = strvPath.ends_with(kBzip2Suffix);
				if (bCompressed) {
					strvPath.remove_suffix(kBzip2Suffix.size());
				}

				std::shared_ptr<Asset> pAsset = (IsAssetPath(strvPath) && (!bCompressed || State.m_bBzip2)) ? FindAsset(State, strvPath) : nullptr;
				if (!pAsset) {
					evhttp_send_error(pRequest, HTTP_NOTFOUND, nullptr);
					return;
				}

				if (!bCompressed) {
					SendAsset(pRequest, pAsset->m_Bytes);
					return;
				}

				const CompressionState CurrentState = pAsset->m_CompressionState.load();
				if (CurrentState == CompressionState::Ready) {
					SendAsset(pRequest, pAsset->m_Compressed);
					return;
				}

				if (CurrentState == CompressionState::Failed) {
					evhttp_send_error(pRequest, HTTP_NOTFOUND, nullptr);
					return;
				}

				evhttp_connection* const pConnection = evhttp_request_get_connection(pRequest);
				if (!pConnection || !QueueCompression(State, pAsset)) {
					evhttp_send_error(pRequest, HTTP_SERVUNAVAIL, nullptr);
					return;
				}

				std::chrono::steady_clock::time_point const Deadline = std::chrono::steady_clock::now() + std::chrono::seconds(kHTTPTimeoutSeconds);
				const bool bInserted = State.m_mapPendingResponses.emplace(pConnection, PendingResponse { pRequest, std::move(pAsset), Deadline }).second;
				if (!bInserted) {
					evhttp_send_error(pRequest, HTTP_SERVUNAVAIL, nullptr);
					return;
				}

				// The pending entry owns the request until reply, connection close, or transport shutdown.
				evhttp_request_own(pRequest);
				evhttp_connection_set_closecb(pConnection, OnPendingConnectionClosed, &State);
			} catch (...) {
				evhttp_send_error(pRequest, HTTP_INTERNAL, nullptr);
			}
		}

	} // namespace

	bool IndexMiniFastDLArchive(std::string const& strPluginName, std::filesystem::path const& PathArchive) {
		ArchiveIndex Archive = ArchiveIndex(strPluginName, PathArchive);
		if (!ReadArchive(Archive)) {
			return false;
		}

		TransportState& State = GetTransport();
		std::scoped_lock ArchiveLock(State.m_Mutex);
		std::size_t unIndexedBytes = Archive.m_unBytes;
		std::size_t unIndexedCount = Archive.m_mapAssets.size();

		for (auto const& Existing : State.m_vecArchives) {
			if ((Existing.m_strPluginName == strPluginName) && (Existing.m_PathArchive == PathArchive)) {
				return true;
			}

			unIndexedBytes += Existing.m_unBytes;
			unIndexedCount += Existing.m_mapAssets.size();
		}

		if ((State.m_vecArchives.size() >= kMaximumArchiveCount) || (unIndexedBytes > kMaximumIndexedBytes) || (unIndexedCount > kMaximumAssetCount)) {
			return false;
		}

		State.m_vecArchives.push_back(std::move(Archive));

		return true;
	}

	void RemoveMiniFastDLArchive(std::string const& strPluginName, std::filesystem::path const& PathArchive) {
		TransportState& State = GetTransport();
		std::scoped_lock ArchiveLock(State.m_Mutex);
		std::erase_if(State.m_vecArchives, [&strPluginName, &PathArchive](ArchiveIndex const& Archive) {
			return (Archive.m_strPluginName == strPluginName) && (Archive.m_PathArchive == PathArchive);
		});
	}

	std::vector<std::string> GetMiniFastDLAssetPaths() {
		TransportState& State = GetTransport();
		std::set<std::string> setPaths {};
		{
			std::scoped_lock ArchiveLock(State.m_Mutex);

			for (auto const& Archive : State.m_vecArchives) {
				for (auto const& Entry : Archive.m_mapAssets) {
					setPaths.insert(Entry.first);
				}
			}
		}

		return std::vector<std::string>(setPaths.begin(), setPaths.end());
	}

	bool StartMiniFastDLHTTP(std::string const& strBindAddress, const std::uint16_t unPort, const bool bEnableBzip2) {
		constexpr ev_ssize_t kMaximumRequestBodyBytes = 0;

		TransportState& State = GetTransport();
		if (State.m_pBase) {
			return false;
		}

#if defined(_WIN32)
		SocketInitialization SocketStartup {};
		if (!SocketStartup.IsReady()) {
			return false;
		}

		static const int s_nThreadInitialization = evthread_use_windows_threads();
#else
		static const int s_nThreadInitialization = evthread_use_pthreads();
#endif
		if (s_nThreadInitialization != 0) {
			return false;
		}

		std::unique_ptr<event_base, decltype(&event_base_free)> pBase(event_base_new(), event_base_free);
		if (!pBase) {
			return false;
		}

		std::unique_ptr<evhttp, decltype(&evhttp_free)> pHTTP(evhttp_new(pBase.get()), evhttp_free);
		if (!pHTTP) {
			return false;
		}

		evhttp_set_allowed_methods(pHTTP.get(), EVHTTP_REQ_GET | EVHTTP_REQ_HEAD);
		evhttp_set_max_headers_size(pHTTP.get(), kMaximumHTTPHeaderBytes);
		evhttp_set_max_body_size(pHTTP.get(), kMaximumRequestBodyBytes);
		evhttp_set_max_connections(pHTTP.get(), kMaximumHTTPConnections);
		evhttp_set_timeout(pHTTP.get(), kHTTPTimeoutSeconds);
		evhttp_set_gencb(pHTTP.get(), HandleRequest, &State);

		if (evhttp_bind_socket(pHTTP.get(), strBindAddress.c_str(), unPort) != 0) {
			return false;
		}

		std::unique_ptr<event, decltype(&event_free)> pTimer(nullptr, event_free);
		if (bEnableBzip2) {
			const timeval Interval { 0, kCompletionIntervalMicroseconds };
			pTimer.reset(event_new(pBase.get(), EVUTIL_INVALID_SOCKET, EV_PERSIST, SendCompletedCompression, &State));
			if (!pTimer || (event_add(pTimer.get(), &Interval) != 0)) {
				return false;
			}
		}

		State.m_bBzip2 = bEnableBzip2;

		try {
			if (bEnableBzip2) {
				State.m_bStopCompression = false;
				State.m_vecCompressors.reserve(kCompressionWorkerCount);

				for (std::size_t unWorkerIndex = 0; unWorkerIndex < kCompressionWorkerCount; ++unWorkerIndex) {
					State.m_vecCompressors.emplace_back([&State]() {
						RunCompressor(State);
					});
				}
			}

			State.m_Thread = std::thread([pHTTPBase = pBase.get()]() {
				event_base_dispatch(pHTTPBase);
			});
		} catch (...) {
			StopCompressors(State);
			return false;
		}

		State.m_pCompletionTimer = pTimer.release();
		State.m_pHTTP = pHTTP.release();
		State.m_pBase = pBase.release();
#if defined(_WIN32)
		// Stop releases the startup reference after the HTTP transport stops.
		SocketStartup.ReleaseOwnership();
#endif

		return true;
	}

	void StopMiniFastDLHTTP() noexcept {
		TransportState& State = GetTransport();
		if (!State.m_pBase) {
			return;
		}

		if (event_base_loopexit(State.m_pBase, nullptr) != 0) {
			// A forced break sets the exit flag without allocating a separate event.
			event_base_loopbreak(State.m_pBase);
		}

		State.m_Thread.join();
		StopCompressors(State);

		for (auto const& Entry : State.m_mapPendingResponses) {
			evhttp_request* const pRequest = Entry.second.m_pRequest;
			evhttp_connection* const pConnection = evhttp_request_get_connection(pRequest);
			if (pConnection) {
				evhttp_connection_set_closecb(pConnection, nullptr, nullptr);
				evhttp_connection_free(pConnection);
			}

			// Closing the connection only detaches a user-owned request.
			evhttp_request_free(pRequest);
		}

		State.m_mapPendingResponses.clear();

		if (State.m_pCompletionTimer) {
			event_free(State.m_pCompletionTimer);
			State.m_pCompletionTimer = nullptr;
		}

		evhttp_free(State.m_pHTTP);
		event_base_free(State.m_pBase);
		State.m_pHTTP = nullptr;
		State.m_pBase = nullptr;
#if defined(_WIN32)
		WSACleanup();
#endif
	}
} // namespace SourceJS
