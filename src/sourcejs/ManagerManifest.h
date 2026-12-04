#pragma once

#ifndef _SOURCEJSMANAGERMANIFEST_H_
#define _SOURCEJSMANAGERMANIFEST_H_

// Compatibility profile (4.1): this canonical guard is the only reserved-name exception.

// C++
#include <cstddef>

// STL
#include <filesystem>
#include <string>

namespace SourceJS {

	enum class ManagerManifestType {
		Plugin = 0,
		Extension
	};

	struct ManagerManifest {
		std::filesystem::path m_PathLoadFile;
		std::string m_strVersion;
		std::string m_strAuthor;
		bool m_bAutoLoad;
	};

	// An empty path means the manifest is absent. A present file must be valid.
	// On failure only the diagnostic output changes.
	bool ReadManagerManifest(std::filesystem::path const& PathManifest, const ManagerManifestType Type, ManagerManifest& ManifestOut, std::string& strErrorOut);

	// Uses a one-based index and displays PathFile relative to PathRoot.
	std::string FormatManagerListLine(const std::size_t unIndex, std::string const& strName, std::string const& strVersion, std::string const& strAuthor, std::filesystem::path const& PathRoot, std::filesystem::path const& PathFile, const bool bCleanupPending);
} // namespace SourceJS
#endif // _SOURCEJSMANAGERMANIFEST_H_
