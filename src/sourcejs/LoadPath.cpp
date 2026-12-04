#include "sourcejs/LoadPath.h"

// C++
#include <cstddef>

// STL
#include <system_error>

namespace SourceJS::LoadPath {

	namespace {

		bool IsDescendant(std::filesystem::path const& PathRoot, std::filesystem::path const& PathCandidate) {
			if (PathRoot.empty()) {
				return false;
			}

			auto itCandidate = PathCandidate.begin();
			for (auto const& RootPart : PathRoot) {
				if ((itCandidate == PathCandidate.end()) || (*itCandidate != RootPart)) {
					return false;
				}

				++itCandidate;
			}

			return itCandidate != PathCandidate.end();
		}

		std::filesystem::path ResolveFile(std::filesystem::path const& PathRoot, std::filesystem::path const& PathCandidate) {
			std::error_code ErrorCode {};
			std::filesystem::path const PathResolved = std::filesystem::canonical(PathCandidate, ErrorCode);
			if (ErrorCode || !IsDescendant(PathRoot, PathResolved) || !std::filesystem::is_regular_file(PathResolved, ErrorCode)) {
				return {};
			}

			return PathResolved;
		}
	} // namespace

	bool IsRelativeManifestPath(std::string_view strvPath) noexcept {
		if (strvPath.empty() || (strvPath.front() == '/') || (strvPath.front() == '\\') || (strvPath.find(':') != std::string_view::npos) || (strvPath.find('\0') != std::string_view::npos)) {
			return false;
		}

		while (!strvPath.empty()) {
			const std::size_t unSeparator = strvPath.find_first_of("/\\");
			std::string_view const strvPart = strvPath.substr(0, unSeparator);
			if (strvPart == "..") {
				return false;
			}

			if (unSeparator == std::string_view::npos) {
				break;
			}

			strvPath.remove_prefix(unSeparator + 1);
		}

		return true;
	}

	std::filesystem::path ResolveDirectory(std::filesystem::path const& PathDirectory) {
		std::error_code ErrorCode {};
		std::filesystem::path const PathParent = std::filesystem::canonical(PathDirectory.parent_path(), ErrorCode);
		if (ErrorCode || PathDirectory.filename().empty()) {
			return {};
		}

		// Anchor the named directory to its canonical parent; a redirected sibling is not the named root.
		std::filesystem::path const PathExpected = PathParent / PathDirectory.filename();
		std::filesystem::path const PathResolved = std::filesystem::canonical(PathExpected, ErrorCode);
		if (ErrorCode || (PathResolved != PathExpected) || !std::filesystem::is_directory(PathResolved, ErrorCode)) {
			return {};
		}

		return PathResolved;
	}

	std::filesystem::path ResolveFileWithExtension(std::filesystem::path const& PathRoot, std::filesystem::path const& PathCandidate, std::filesystem::path const& PathExtension) {
		if (PathCandidate.extension() != PathExtension) {
			return {};
		}

		std::filesystem::path const PathResolved = ResolveFile(PathRoot, PathCandidate);
		if (PathResolved.extension() != PathExtension) {
			return {};
		}

		return PathResolved;
	}

	bool ResolveOptionalFile(std::filesystem::path const& PathRoot, std::filesystem::path const& PathCandidate, std::filesystem::path& PathResolvedOut) {
		std::error_code ErrorCode {};
		std::filesystem::file_status const Status = std::filesystem::symlink_status(PathCandidate, ErrorCode);
		if ((Status.type() == std::filesystem::file_type::not_found) && (!ErrorCode || (ErrorCode == std::errc::no_such_file_or_directory))) {
			PathResolvedOut.clear();
			return true;
		}

		if (ErrorCode) {
			return false;
		}

		std::filesystem::path PathResolved = ResolveFile(PathRoot, PathCandidate);
		if (PathResolved.empty()) {
			return false;
		}

		PathResolvedOut.swap(PathResolved);

		return true;
	}
} // namespace SourceJS::LoadPath
