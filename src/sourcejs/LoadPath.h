#pragma once

#ifndef _SOURCEJSLOADPATH_H_
#define _SOURCEJSLOADPATH_H_

// Compatibility profile: retain the canonical header guard under CODE_STYLE_GUIDE.md 2.5/4.1.

// STL
#include <filesystem>
#include <string_view>

namespace SourceJS::LoadPath {

	bool IsRelativeManifestPath(std::string_view strvPath) noexcept;

	// Resolves the named directory against its canonical parent. Failure returns an empty path.
	std::filesystem::path ResolveDirectory(std::filesystem::path const& PathDirectory);

	// File lookups require a canonical managed root, such as a successful ResolveDirectory result.
	std::filesystem::path ResolveFileWithExtension(std::filesystem::path const& PathRoot, std::filesystem::path const& PathCandidate, std::filesystem::path const& PathExtension);

	// Missing files clear PathResolvedOut and succeed. Rejected files preserve the output and fail.
	bool ResolveOptionalFile(std::filesystem::path const& PathRoot, std::filesystem::path const& PathCandidate, std::filesystem::path& PathResolvedOut);
} // namespace SourceJS::LoadPath
#endif // _SOURCEJSLOADPATH_H_
