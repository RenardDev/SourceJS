#pragma once

#ifndef _SOURCEJSMINIFASTDL_H_
#define _SOURCEJSMINIFASTDL_H_

// C++
#include <cstdint>

// STL
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace SourceJS {

	// Mount and lifecycle functions are game-thread confined. HTTP sees only immutable asset bytes.
	bool IndexMiniFastDLArchive(std::string const& strPluginName, std::filesystem::path const& PathArchive);
	void RemoveMiniFastDLArchive(std::string const& strPluginName, std::filesystem::path const& PathArchive);
	// Returns a sorted, deduplicated snapshot of paths in the current archive index.
	std::vector<std::string> GetMiniFastDLAssetPaths();

	bool StartMiniFastDLHTTP(std::string const& strBindAddress, const std::uint16_t unPort, const bool bEnableBzip2);
	void StopMiniFastDLHTTP() noexcept;

	void AdvanceMiniFastDL();
	bool IsMiniFastDLEnabled() noexcept;
	bool RestoreMiniFastDLDownloadURL(char const* const pszName);
	void ShutdownMiniFastDL() noexcept;
	void DispatchMiniFastDLCommand(const std::span<std::string const> spnArguments);
} // namespace SourceJS
#endif // _SOURCEJSMINIFASTDL_H_
