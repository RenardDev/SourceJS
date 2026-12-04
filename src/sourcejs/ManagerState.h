#pragma once

#ifndef _SOURCEJSMANAGERSTATE_H_
#define _SOURCEJSMANAGERSTATE_H_

// Local compatibility profile: this canonical guard is the only reserved-name exception.

// STL
#include <filesystem>

// Third-party
#include <rapidjson/document.h>

namespace SourceJS {

	// A missing file produces an empty object. Invalid, inaccessible, or redirected state produces null.
	rapidjson::Document ReadManagerState(std::filesystem::path const& PathState);

	// Returns true after validated state is staged beside the destination and committed.
	bool WriteManagerState(std::filesystem::path const& PathState, rapidjson::Document const& Document);
} // namespace SourceJS
#endif // _SOURCEJSMANAGERSTATE_H_
