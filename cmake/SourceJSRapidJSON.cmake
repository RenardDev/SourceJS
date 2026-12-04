# Standalone native fixtures do not inherit SourceJS's vcpkg toolchain.
find_package(RapidJSON CONFIG QUIET)
if(NOT TARGET RapidJSON)
	file(GLOB vecRapidJSONIncludeHints LIST_DIRECTORIES true "${CMAKE_CURRENT_LIST_DIR}/../external/vcpkg/installed/*/include")
	find_path(SOURCEJS_RAPIDJSON_INCLUDE_DIR rapidjson/document.h
		HINTS "$ENV{SOURCEJS_RAPIDJSON_INCLUDE_DIR}" ${vecRapidJSONIncludeHints}
		REQUIRED
	)
	add_library(RapidJSON INTERFACE IMPORTED)
	set_target_properties(RapidJSON PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${SOURCEJS_RAPIDJSON_INCLUDE_DIR}")
endif()
