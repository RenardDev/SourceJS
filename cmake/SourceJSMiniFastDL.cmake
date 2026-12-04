include(FetchContent)

set(EVENT__LIBRARY_TYPE STATIC CACHE INTERNAL "SourceJS embeds Libevent statically")
set(EVENT__DISABLE_OPENSSL ON CACHE INTERNAL "MiniFastDL and MCP use HTTP only" FORCE)
set(EVENT__DISABLE_TESTS ON CACHE INTERNAL "Do not build dependency tests")
set(EVENT__DISABLE_REGRESS ON CACHE INTERNAL "Do not build dependency regressions")
set(EVENT__DISABLE_SAMPLES ON CACHE INTERNAL "Do not build dependency samples")
set(EVENT__DISABLE_BENCHMARK ON CACHE INTERNAL "Do not build dependency benchmarks")

# MiniFastDL and MCP use libevent's HTTP connection limit.
FetchContent_Declare(sourcejs_libevent
	URL https://codeload.github.com/libevent/libevent/tar.gz/refs/tags/release-2.2.2-alpha
	URL_HASH SHA256=f0a1ead383fb4992cde92dfea88a19e43d8198b592938e454da1f5b7dbc39da9
	DOWNLOAD_EXTRACT_TIMESTAMP FALSE
	SOURCE_SUBDIR sourcejs-populate-only
)
FetchContent_Declare(sourcejs_bzip2
	URL https://sourceware.org/pub/bzip2/bzip2-1.0.8.tar.gz
	URL_HASH SHA256=ab5a03176ee106d3f0fa90e381da478ddae405918153cca248e682cd0c4a2269
	DOWNLOAD_EXTRACT_TIMESTAMP FALSE
	SOURCE_SUBDIR sourcejs-populate-only
)
FetchContent_MakeAvailable(sourcejs_libevent sourcejs_bzip2)
add_subdirectory("${sourcejs_libevent_SOURCE_DIR}" "${sourcejs_libevent_BINARY_DIR}" EXCLUDE_FROM_ALL)

set(vecMiniFastDLBzip2Sources
	blocksort.c
	bzlib.c
	compress.c
	crctable.c
	decompress.c
	huffman.c
	randtable.c
)
list(TRANSFORM vecMiniFastDLBzip2Sources PREPEND "${sourcejs_bzip2_SOURCE_DIR}/")
add_library(sourcejs_minifastdl_bzip2 STATIC ${vecMiniFastDLBzip2Sources})
target_include_directories(sourcejs_minifastdl_bzip2 SYSTEM PUBLIC "${sourcejs_bzip2_SOURCE_DIR}")

set(vecSourceJSMiniFastDLTargets event_extra_static sourcejs_minifastdl_bzip2)
if(NOT WIN32)
	list(APPEND vecSourceJSMiniFastDLTargets event_pthreads_static)
endif()

set(vecSourceJSMiniFastDLPrivateTargets event_core_static ${vecSourceJSMiniFastDLTargets})
set_target_properties(${vecSourceJSMiniFastDLPrivateTargets} PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)

if(MSVC)
	set_target_properties(${vecSourceJSMiniFastDLPrivateTargets} PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

install(FILES "${sourcejs_libevent_SOURCE_DIR}/LICENSE" DESTINATION addons/sourcejs/licenses RENAME "LICENSE-libevent.txt")
install(FILES "${sourcejs_bzip2_SOURCE_DIR}/LICENSE" DESTINATION addons/sourcejs/licenses RENAME "LICENSE-bzip2.txt")
