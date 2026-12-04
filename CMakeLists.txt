cmake_minimum_required(VERSION 3.24)

set(SOURCEJS_PLATFORM "" CACHE STRING "Target platform: linux or windows.")
set(SOURCEJS_ARCH "x86" CACHE STRING "Target architecture: x86 or x64.")
set(SOURCEJS_SDK_BRANCH "l4d2" CACHE STRING "HL2SDK branch name.")
set(HL2SDK_ROOT "" CACHE PATH "Path to the selected alliedmodders/hl2sdk checkout.")
set(V8_ROOT "" CACHE PATH "Path to the compiled V8 checkout.")
set(V8_CONFIG "x86.release" CACHE STRING "V8 out config directory.")

# Architecture flags must precede project() because it initializes the toolchain flags.
if((UNIX OR (SOURCEJS_PLATFORM STREQUAL "linux")) AND (SOURCEJS_ARCH STREQUAL "x86"))
	string(APPEND CMAKE_C_FLAGS_INIT " -m32")
	string(APPEND CMAKE_CXX_FLAGS_INIT " -m32")
	string(APPEND CMAKE_EXE_LINKER_FLAGS_INIT " -m32")
	string(APPEND CMAKE_SHARED_LINKER_FLAGS_INIT " -m32")
	string(APPEND CMAKE_MODULE_LINKER_FLAGS_INIT " -m32")
endif()

project(SourceJS VERSION 0.4.0 LANGUAGES C CXX)

if(NOT HL2SDK_ROOT)
	message(FATAL_ERROR "HL2SDK_ROOT is required.")
endif()

if(NOT V8_ROOT)
	message(FATAL_ERROR "V8_ROOT is required.")
endif()

include(cmake/SourceJSBranches.cmake)
include(cmake/SourceJSPackage.cmake)

SourceJSRequireSupportedTarget("${SOURCEJS_SDK_BRANCH}" "${SOURCEJS_PLATFORM}" "${SOURCEJS_ARCH}")

find_package(SOCI CONFIG REQUIRED)
find_package(redis++ CONFIG REQUIRED)
find_package(CURL 8.16 CONFIG REQUIRED COMPONENTS WS WSS)
find_package(cpr CONFIG REQUIRED)
find_package(RapidJSON CONFIG REQUIRED)
find_package(OpenSSL CONFIG REQUIRED COMPONENTS Crypto)
find_package(ZLIB REQUIRED)

option(SOURCEJS_ENABLE_TRACY "Include the runtime opt-in Tracy client." ON)
option(SOURCEJS_WARN_UNUSED_FUNCTIONS "Enable compiler diagnostics for unused functions." ON)

if(SOURCEJS_ENABLE_TRACY)
	include(FetchContent)
	set(TRACY_STATIC ON)
	set(TRACY_ENABLE ON)
	set(TRACY_MANUAL_LIFETIME ON)
	set(TRACY_ON_DEMAND ON)
	set(TRACY_ONLY_LOCALHOST ON)
	set(TRACY_NO_BROADCAST ON)
	set(TRACY_NO_CODE_TRANSFER ON)
	set(TRACY_NO_CALLSTACK ON)
	set(TRACY_NO_CRASH_HANDLER ON)
	set(TRACY_NO_CONTEXT_SWITCH ON)
	set(TRACY_NO_SAMPLING ON)
	set(TRACY_NO_SYSTEM_TRACING ON)
	set(TRACY_NO_FRAME_IMAGE ON)
	set(TRACY_NO_VSYNC_CAPTURE ON)
	FetchContent_Declare(sourcejs_tracy
		URL https://codeload.github.com/wolfpld/tracy/tar.gz/f2a4f2529e7e71844c9e434b877770a21ecf7587
		URL_HASH SHA256=12e847c3a50e4dba3f7d05d3b0abce4c8d635fec979b6ba9395ce8e863d96dec
		DOWNLOAD_EXTRACT_TIMESTAMP FALSE
		SOURCE_SUBDIR sourcejs-populate-only
	)
	FetchContent_MakeAvailable(sourcejs_tracy)
	add_subdirectory("${sourcejs_tracy_SOURCE_DIR}" "${sourcejs_tracy_BINARY_DIR}" EXCLUDE_FROM_ALL)
	target_compile_definitions(TracyClient PUBLIC TRACY_DELAYED_INIT)
	set_target_properties(TracyClient PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)

	if(SOURCEJS_PLATFORM STREQUAL "linux")
		# Tracy's default allocator uses initial-exec TLS, which can exhaust the server's dlopen reserve.
		target_include_directories(TracyClient PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
		target_compile_definitions(TracyClient PRIVATE TRACY_HAS_CUSTOM_ALLOCATOR "TRACY_PLATFORM_HEADER=\"sourcejs/TracyPlatform.h\"")
	endif()

	if(MSVC)
		set_target_properties(TracyClient PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
	endif()

	if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
		target_compile_options(TracyClient PRIVATE -fno-gnu-unique)
	endif()
endif()

include(cmake/SourceJSMiniFastDL.cmake)

if((WIN32 OR (SOURCEJS_PLATFORM STREQUAL "windows")) AND TARGET SQLite3::SQLite3 AND VCPKG_INSTALLED_DIR AND VCPKG_TARGET_TRIPLET)
	set(strSourceJSSQLiteTarget SQLite3::SQLite3)
	get_target_property(strSourceJSSQLiteAliasedTarget SQLite3::SQLite3 ALIASED_TARGET)
	if(strSourceJSSQLiteAliasedTarget)
		set(strSourceJSSQLiteTarget ${strSourceJSSQLiteAliasedTarget})
	endif()

	set(strSourceJSSQLiteReleaseLibrary "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/lib/sqlite3.lib")
	set(strSourceJSSQLiteDebugLibrary "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/debug/lib/sqlite3.lib")
	if(NOT EXISTS "${strSourceJSSQLiteReleaseLibrary}" OR NOT EXISTS "${strSourceJSSQLiteDebugLibrary}")
		message(FATAL_ERROR "The mandatory vcpkg SQLite3 libraries are incomplete for ${VCPKG_TARGET_TRIPLET}.")
	endif()

	set_target_properties(${strSourceJSSQLiteTarget} PROPERTIES
		IMPORTED_LOCATION_DEBUG "${strSourceJSSQLiteDebugLibrary}"
		IMPORTED_LOCATION_RELEASE "${strSourceJSSQLiteReleaseLibrary}"
		IMPORTED_LOCATION_MINSIZEREL "${strSourceJSSQLiteReleaseLibrary}"
		IMPORTED_LOCATION_RELWITHDEBINFO "${strSourceJSSQLiteReleaseLibrary}"
	)
endif()

set(strSourceJSSOCITarget "")
foreach(strSOCITarget IN ITEMS SOCI::Core SOCI::SOCI SOCI::soci_core SOCI::soci_core_static soci_core soci_core_static)
	if(TARGET ${strSOCITarget})
		set(strSourceJSSOCITarget ${strSOCITarget})
		break()
	endif()
endforeach()

if(NOT strSourceJSSOCITarget)
	message(FATAL_ERROR "SOCI was found, but no supported SOCI CMake target is available.")
endif()

set(vecSourceJSSOCIBackendTargets "")
set(strSourceJSSOCIMySQLTarget "")
set(strSourceJSSOCISQLiteTarget "")

foreach(strSOCIBackendTarget IN ITEMS
	SOCI::Empty
	SOCI::soci_empty
	SOCI::soci_empty_static
	SOCI::SQLite3
	SOCI::soci_sqlite3
	SOCI::soci_sqlite3_static
	SOCI::MySQL
	SOCI::soci_mysql
	SOCI::soci_mysql_static
	SOCI::PostgreSQL
	SOCI::soci_postgresql
	SOCI::soci_postgresql_static
	SOCI::ODBC
	SOCI::soci_odbc
	SOCI::soci_odbc_static
)
	if(TARGET ${strSOCIBackendTarget})
		if(strSOCIBackendTarget MATCHES "SQLite3|sqlite3")
			set(strSourceJSSOCISQLiteTarget ${strSOCIBackendTarget})
		elseif(strSOCIBackendTarget MATCHES "MySQL|mysql")
			set(strSourceJSSOCIMySQLTarget ${strSOCIBackendTarget})
		else()
			list(APPEND vecSourceJSSOCIBackendTargets ${strSOCIBackendTarget})
		endif()
	endif()
endforeach()

if(NOT strSourceJSSOCISQLiteTarget)
	message(FATAL_ERROR "SOCI was found without its required SQLite3 backend target. Install SOCI with soci[sqlite3].")
endif()

if(NOT strSourceJSSOCIMySQLTarget)
	message(FATAL_ERROR "SOCI was found without its required MySQL/MariaDB backend target. Install SOCI with soci[mysql].")
endif()

if(TARGET redis++::redis++)
	set(strSourceJSRedisTarget redis++::redis++)
elseif(TARGET redis++::redis++_static)
	set(strSourceJSRedisTarget redis++::redis++_static)
else()
	message(FATAL_ERROR "redis++ was found, but no supported redis++ CMake target is available.")
endif()

if(TARGET cpr::cpr)
	set(strSourceJSCPRTarget cpr::cpr)
else()
	message(FATAL_ERROR "cpr was found, but no supported cpr CMake target is available.")
endif()

SourceJSGetBranchDefinitions(vecSourceJSBranchDefinitions "${SOURCEJS_SDK_BRANCH}")
SourceJSGetBranchFeatureDefinitions(vecSourceJSBranchFeatureDefinitions "${HL2SDK_ROOT}")

set(vecSourceJSSources
	src/sourcejs/Application.cpp
	src/sourcejs/CommandDispatcher.cpp
	src/sourcejs/EngineInterfaces.cpp
	src/sourcejs/ExtensionBindings.cpp
	src/sourcejs/ExtensionManager.cpp
	src/sourcejs/ExtensionRuntime.cpp
	src/sourcejs/GlobalAddressGameData.cpp
	src/sourcejs/HookManager.cpp
	src/sourcejs/ListenerPayload.cpp
	src/sourcejs/LoadPath.cpp
	src/sourcejs/Log.cpp
	src/sourcejs/ManagerManifest.cpp
	src/sourcejs/ManagerState.cpp
	src/sourcejs/MemoryHookManager.cpp
	src/sourcejs/ModuleRegistry.cpp
	src/sourcejs/modules/ModuleBindings.cpp
	src/sourcejs/PluginManager.cpp
	src/sourcejs/Profiler.cpp
	src/sourcejs/RuntimePaths.cpp
	src/sourcejs/SourceSDKKeyValues.cpp
	src/sourcejs/SourceJSPlugin.cpp
	src/sourcejs/SourceModGameData.cpp
	src/sourcejs/V8CPUProfiler.cpp
	src/sourcejs/V8Runtime.cpp
	src/sourcejs/WebSocket.cpp
	src/sourcejs/MiniFastDL.cpp
	src/sourcejs/MiniFastDLCommands.cpp
	src/sourcejs/MCPServer.cpp
	thirdparty/Detours/Detours.cpp
)

if(SOURCEJS_SDK_BRANCH STREQUAL "csgo")
	list(APPEND vecSourceJSSources
		${HL2SDK_ROOT}/public/engine/protobuf/netmessages.pb.cc
		${HL2SDK_ROOT}/public/game/shared/csgo/protobuf/cstrike15_usermessages.pb.cc
		${HL2SDK_ROOT}/public/game/shared/csgo/protobuf/cstrike15_usermessage_helpers.cpp
	)
elseif(SOURCEJS_SDK_BRANCH STREQUAL "blade")
	list(APPEND vecSourceJSSources
		${HL2SDK_ROOT}/public/engine/protobuf/netmessages.pb.cc
		${HL2SDK_ROOT}/public/game/shared/berimbau/protobuf/berimbau_usermessages.pb.cc
		${HL2SDK_ROOT}/public/game/shared/berimbau/protobuf/berimbau_usermessage_helpers.cpp
	)
elseif(SOURCEJS_SDK_BRANCH STREQUAL "mcv")
	list(APPEND vecSourceJSSources
		${HL2SDK_ROOT}/public/engine/protobuf/netmessages.pb.cc
		${HL2SDK_ROOT}/public/engine/protobuf/engine_gcmessages.pb.cc
		${HL2SDK_ROOT}/public/game/shared/vietnam/protobuf/vietnam_gcmessages.pb.cc
		${HL2SDK_ROOT}/public/game/shared/vietnam/protobuf/vietnam_usermessages.pb.cc
		${HL2SDK_ROOT}/public/game/shared/vietnam/protobuf/vietnam_usermessage_helpers.cpp
	)
endif()

add_library(sourcejs MODULE ${vecSourceJSSources})

target_compile_features(sourcejs PRIVATE cxx_std_20)
target_compile_definitions(sourcejs PRIVATE SOURCEJS_HAS_OPENSSL_JWT=1)

if(SOURCEJS_ENABLE_TRACY)
	target_compile_definitions(sourcejs PRIVATE SOURCEJS_HAS_TRACY=1)
	target_link_libraries(sourcejs PRIVATE Tracy::TracyClient)
	install(FILES "${sourcejs_tracy_SOURCE_DIR}/LICENSE" DESTINATION addons/sourcejs/bin/tracy RENAME "LICENSE-Tracy.txt")
	set(SOURCEJS_TRACY_TOOLS_ARCHIVE "" CACHE FILEPATH "Use a local copy of the pinned platform Tracy release ZIP when installing.")

	if(WIN32)
		set(strTracyArchiveName "windows-0.15.0.zip")
		set(strTracyArchiveSHA256 "3549555e0ce253932b9e37dc2c2b72af9fe46f65c64391cbf1762a4a510f67c7")
		set(vecTracyPrograms tracy-capture.exe tracy-capture-daemon.exe tracy-csvexport.exe tracy-import-chrome.exe tracy-import-fuchsia.exe tracy-merge.exe tracy-profiler.exe tracy-update.exe)
	elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
		set(strTracyArchiveName "linux-0.15.0.zip")
		set(strTracyArchiveSHA256 "62e6208655d857659cc79e1bea24a190241b10fa88a7f7f88ae2d434725bce39")
		set(vecTracyPrograms tracy-capture tracy-capture-daemon tracy-csvexport tracy-import-chrome tracy-import-fuchsia tracy-merge tracy-monitor tracy-profiler-x86_64.AppImage tracy-update)
	endif()

	if(vecTracyPrograms)
		configure_file(cmake/InstallTracyTools.cmake.in "${CMAKE_CURRENT_BINARY_DIR}/InstallTracyTools.cmake" @ONLY)
		install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/InstallTracyTools.cmake")
	endif()
endif()

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
	target_compile_options(sourcejs PRIVATE
		"SHELL:-include algorithm"
		"SHELL:-include \"${HL2SDK_ROOT}/public/mathlib/mathlib.h\""
		"SHELL:-include \"${HL2SDK_ROOT}/public/tier0/memalloc.h\""
	)
endif()

SourceJSPrepareHL2SDKCXX20Headers(vecSourceJSHL2SDKCXX20IncludeDirectories "${HL2SDK_ROOT}")
if(vecSourceJSHL2SDKCXX20IncludeDirectories)
	target_include_directories(sourcejs BEFORE PRIVATE ${vecSourceJSHL2SDKCXX20IncludeDirectories})

	if(EXISTS "${CMAKE_CURRENT_BINARY_DIR}/sourcejs-hl2sdk-cxx20/sourcejs_sdk_utility_compat.h")
		target_compile_options(sourcejs PRIVATE "SHELL:-include \"${CMAKE_CURRENT_BINARY_DIR}/sourcejs-hl2sdk-cxx20/sourcejs_sdk_utility_compat.h\"")
	endif()

	foreach(strSourceJSHL2SDKOverlayHeader IN ITEMS utlsymbol.h UtlStringMap.h utlmemory.h)
		if(EXISTS "${CMAKE_CURRENT_BINARY_DIR}/sourcejs-hl2sdk-cxx20/tier1/${strSourceJSHL2SDKOverlayHeader}")
			target_compile_options(sourcejs PRIVATE "SHELL:-include \"${CMAKE_CURRENT_BINARY_DIR}/sourcejs-hl2sdk-cxx20/tier1/${strSourceJSHL2SDKOverlayHeader}\"")
		endif()
	endforeach()
endif()

SourceJSPrepareHL2SDKMSVCHeaders(vecSourceJSHL2SDKMSVCIncludeDirectories strSourceJSHL2SDKMSVCPreIncludeHeader "${HL2SDK_ROOT}" "${SOURCEJS_ARCH}")
if(vecSourceJSHL2SDKMSVCIncludeDirectories)
	target_include_directories(sourcejs BEFORE PRIVATE ${vecSourceJSHL2SDKMSVCIncludeDirectories})
endif()

if(strSourceJSHL2SDKMSVCPreIncludeHeader)
	target_compile_options(sourcejs PRIVATE "/FI${strSourceJSHL2SDKMSVCPreIncludeHeader}")
endif()

set(strSourceJSHL2SDKProtobufIncludeDirectory "${HL2SDK_ROOT}/common/protobuf-2.5.0/src")
if(EXISTS "${HL2SDK_ROOT}/common/protobuf-3.2.0/src/Makefile.am")
	set(strSourceJSHL2SDKProtobufIncludeDirectory "${HL2SDK_ROOT}/common/protobuf-3.2.0/src")
endif()

set(strSourceJSSteamAccountHeader "${HL2SDK_ROOT}/public/steam/steamclientpublic.h")
if(EXISTS "${strSourceJSSteamAccountHeader}")
	file(STRINGS "${strSourceJSSteamAccountHeader}" vecSourceJSSteamAccountLimit REGEX "k_EAccountTypeMax")
	if(NOT vecSourceJSSteamAccountLimit)
		target_compile_definitions(sourcejs PRIVATE SOURCEJS_LEGACY_STEAM_ACCOUNT_TYPES)
	endif()
endif()

target_include_directories(sourcejs
	PRIVATE
		${CMAKE_CURRENT_SOURCE_DIR}/src
		${HL2SDK_ROOT}
		${HL2SDK_ROOT}/common
		${strSourceJSHL2SDKProtobufIncludeDirectory}
		${HL2SDK_ROOT}/dlls
		${HL2SDK_ROOT}/game/server
		${HL2SDK_ROOT}/game/shared
		${HL2SDK_ROOT}/game_shared
		${HL2SDK_ROOT}/public
		${HL2SDK_ROOT}/public/engine
		${HL2SDK_ROOT}/public/engine/protobuf
		${HL2SDK_ROOT}/public/game/server
		${HL2SDK_ROOT}/public/mathlib
		${HL2SDK_ROOT}/public/tier0
		${HL2SDK_ROOT}/public/tier1
		${HL2SDK_ROOT}/public/tier2
		${HL2SDK_ROOT}/public/vstdlib
		${HL2SDK_ROOT}/public/vphysics
		${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/Detours
		${V8_ROOT}/include
)

target_compile_definitions(sourcejs
	PRIVATE
		SOURCEJS_VERSION="${PROJECT_VERSION}"
		SOURCEJS_SDK_BRANCH="${SOURCEJS_SDK_BRANCH}"
		SOURCEJS_TARGET_PLATFORM="${SOURCEJS_PLATFORM}"
		SOURCEJS_TARGET_ARCH="${SOURCEJS_ARCH}"
		${vecSourceJSBranchDefinitions}
		${vecSourceJSBranchFeatureDefinitions}
)

if(SOURCEJS_ARCH STREQUAL "x64")
	target_compile_definitions(sourcejs PRIVATE X64BITS PLATFORM_64BITS)
endif()

set_target_properties(sourcejs PROPERTIES
	CXX_STANDARD 20
	CXX_STANDARD_REQUIRED ON
	CXX_EXTENSIONS OFF
	MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
	OUTPUT_NAME sourcejs
	PREFIX ""
)

if(WIN32 OR (SOURCEJS_PLATFORM STREQUAL "windows"))
	target_compile_definitions(sourcejs PRIVATE WIN32 _WIN32 _WINDOWS COMPILER_MSVC WIN32_LEAN_AND_MEAN NOMINMAX)

	# Detours uses native NT types without including their Windows SDK declaration.
	if(MSVC)
		set_property(SOURCE thirdparty/Detours/Detours.cpp APPEND PROPERTY COMPILE_OPTIONS /FIWindows.h /FIwinternl.h)

		# SDK/V8 instantiations and exception boundaries exceed standard COFF section capacity in this translation unit.
		set_property(SOURCE src/sourcejs/modules/ModuleBindings.cpp APPEND PROPERTY COMPILE_OPTIONS /bigobj)
	endif()

	if(SOURCEJS_ARCH STREQUAL "x64")
		target_compile_definitions(sourcejs PRIVATE COMPILER_MSVC64 WIN64)
	else()
		target_compile_definitions(sourcejs PRIVATE COMPILER_MSVC32)
	endif()

	target_compile_options(sourcejs PRIVATE /W4 /permissive- /EHsc /MP /Zc:__cplusplus /Zc:rewrittenExpressions- /Zc:strictStrings-)

	if(SOURCEJS_WARN_UNUSED_FUNCTIONS)
		target_compile_options(sourcejs PRIVATE /w45005)
	endif()

	target_link_libraries(sourcejs
		PRIVATE
			advapi32
			dbghelp
			legacy_stdio_definitions
			winmm
			ws2_32
	)
else()
	target_compile_definitions(sourcejs
		PRIVATE
			LINUX
			_LINUX
			POSIX
			GNUC
			COMPILER_GCC
			stricmp=strcasecmp
			strnicmp=strncasecmp
			strcmpi=strcasecmp
			_stricmp=strcasecmp
			_strnicmp=strncasecmp
			_snprintf=snprintf
			_vsnprintf=vsnprintf
	)

	target_compile_options(sourcejs PRIVATE -Wall -Wextra -fPIC "SHELL:-include strings.h" "SHELL:-include stdio.h")

	if(SOURCEJS_WARN_UNUSED_FUNCTIONS)
		target_compile_options(sourcejs PRIVATE -Wunused-function)
	endif()

	target_link_libraries(sourcejs
		PRIVATE
			dl
			pthread
	)

	set(SOURCEJS_LINUX_LINKER "lld" CACHE STRING "Linux linker: lld for LLVM CREL/bitcode, or bfd for standard ELF archives.")
	set_property(CACHE SOURCEJS_LINUX_LINKER PROPERTY STRINGS lld bfd)
	if(NOT (SOURCEJS_LINUX_LINKER STREQUAL "lld") AND NOT (SOURCEJS_LINUX_LINKER STREQUAL "bfd"))
		message(FATAL_ERROR "SOURCEJS_LINUX_LINKER must be lld or bfd.")
	endif()

	# Fail at link time rather than publish a plugin that requires writable read-only segments.
	target_link_options(sourcejs PRIVATE "-fuse-ld=${SOURCEJS_LINUX_LINKER}" "LINKER:-z,text")
	target_link_options(sourcejs PRIVATE "LINKER:-soname,sourcejs.so")

	if(SOURCEJS_ARCH STREQUAL "x86")
		target_compile_options(sourcejs PRIVATE -m32 -msse -msse2 -mfpmath=sse -ftls-model=global-dynamic)
		target_link_options(sourcejs PRIVATE
			-m32
			-static-libstdc++
			-static-libgcc
			"SHELL:-Wl,-Bsymbolic"
			"SHELL:-Wl,--version-script=\"${CMAKE_CURRENT_SOURCE_DIR}/cmake/sourcejs-linux.exports.map\""
		)

		execute_process(
			COMMAND "${CMAKE_CXX_COMPILER}" -m32 -print-file-name=libatomic.a
			OUTPUT_VARIABLE strSourceJSLibAtomic
			OUTPUT_STRIP_TRAILING_WHITESPACE
			COMMAND_ERROR_IS_FATAL ANY
		)
		if(NOT IS_ABSOLUTE "${strSourceJSLibAtomic}" OR NOT EXISTS "${strSourceJSLibAtomic}")
			message(FATAL_ERROR "Linux x86 requires a static 32-bit libatomic.a.")
		endif()
	elseif(SOURCEJS_ARCH STREQUAL "x64")
		target_compile_options(sourcejs PRIVATE "SHELL:-include stdint.h")

		execute_process(
			COMMAND "${CMAKE_CXX_COMPILER}" -m64 -print-file-name=libatomic.a
			OUTPUT_VARIABLE strSourceJSLibAtomic
			OUTPUT_STRIP_TRAILING_WHITESPACE
			COMMAND_ERROR_IS_FATAL ANY
		)
		if(NOT IS_ABSOLUTE "${strSourceJSLibAtomic}" OR NOT EXISTS "${strSourceJSLibAtomic}")
			message(FATAL_ERROR "Linux x64 requires a static 64-bit libatomic.a.")
		endif()
	endif()
endif()

SourceJSLinkHL2SDK(sourcejs "${HL2SDK_ROOT}" "${SOURCEJS_PLATFORM}" "${SOURCEJS_ARCH}")

if((SOURCEJS_SDK_BRANCH STREQUAL "csgo") OR (SOURCEJS_SDK_BRANCH STREQUAL "blade") OR (SOURCEJS_SDK_BRANCH STREQUAL "mcv"))
	SourceJSLinkHL2SDKProtobuf(sourcejs "${HL2SDK_ROOT}" "${SOURCEJS_PLATFORM}" "${SOURCEJS_ARCH}")
endif()

if(V8_CONFIG MATCHES [[\.gnu2-tls$]])
	if(NOT (V8_CONFIG STREQUAL "x86.release.gnu2-tls") OR NOT (SOURCEJS_PLATFORM STREQUAL "linux") OR NOT (SOURCEJS_ARCH STREQUAL "x86"))
		message(FATAL_ERROR "The x86.release.gnu2-tls V8 configuration requires Linux x86.")
	endif()

	SourceJSEnableLinuxX86GNU2TLS(sourcejs)
endif()

SourceJSLinkV8(sourcejs "${V8_ROOT}" "${V8_CONFIG}" "${SOURCEJS_PLATFORM}")

target_link_libraries(sourcejs
	PRIVATE
		${strSourceJSSOCITarget}
		$<LINK_LIBRARY:WHOLE_ARCHIVE,${strSourceJSSOCISQLiteTarget}>
		$<LINK_LIBRARY:WHOLE_ARCHIVE,${strSourceJSSOCIMySQLTarget}>
		${vecSourceJSSOCIBackendTargets}
		${strSourceJSRedisTarget}
		${strSourceJSCPRTarget}
		CURL::libcurl
		OpenSSL::Crypto
		RapidJSON
		ZLIB::ZLIB
		${vecSourceJSMiniFastDLTargets}
)

if(strSourceJSLibAtomic)
	target_link_libraries(sourcejs PRIVATE "${strSourceJSLibAtomic}")
endif()

if(WIN32 AND (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC"))
	get_filename_component(strSourceJSMSVCBinaryDirectory "${CMAKE_LINKER}" DIRECTORY)
	find_program(strSourceJSDumpbin NAMES dumpbin HINTS "${strSourceJSMSVCBinaryDirectory}" NO_CACHE REQUIRED)
	add_custom_command(TARGET sourcejs POST_BUILD
		COMMAND "${CMAKE_COMMAND}"
			"-DSOURCEJS_DUMPBIN=${strSourceJSDumpbin}"
			"-DSOURCEJS_DLL=$<TARGET_FILE:sourcejs>"
			-P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/VerifySourceJSWindowsImports.cmake"
		COMMENT "Verifying SourceJS Windows imports"
		VERBATIM
	)
endif()

SourceJSInstallPackage(sourcejs)

add_executable(sourcejs_websocket_contracts EXCLUDE_FROM_ALL tools/fixtures/WebSocketContracts.cpp src/sourcejs/WebSocket.cpp)
target_include_directories(sourcejs_websocket_contracts PRIVATE src)
target_compile_features(sourcejs_websocket_contracts PRIVATE cxx_std_20)
target_link_libraries(sourcejs_websocket_contracts PRIVATE CURL::libcurl)

if(WIN32)
	target_compile_definitions(sourcejs_websocket_contracts PRIVATE NOMINMAX)
endif()

add_executable(sourcejs_profiler_contracts EXCLUDE_FROM_ALL tools/fixtures/ProfilerContracts.cpp src/sourcejs/Profiler.cpp)
target_include_directories(sourcejs_profiler_contracts PRIVATE src)
target_compile_features(sourcejs_profiler_contracts PRIVATE cxx_std_20)

if(SOURCEJS_ENABLE_TRACY)
	target_compile_definitions(sourcejs_profiler_contracts PRIVATE SOURCEJS_HAS_TRACY=1)
	target_link_libraries(sourcejs_profiler_contracts PRIVATE Tracy::TracyClient)
endif()

add_executable(sourcejs_minifastdl_contracts EXCLUDE_FROM_ALL tools/fixtures/MiniFastDLContracts.cpp src/sourcejs/MiniFastDL.cpp)
target_include_directories(sourcejs_minifastdl_contracts PRIVATE src)
target_compile_features(sourcejs_minifastdl_contracts PRIVATE cxx_std_20)
target_link_libraries(sourcejs_minifastdl_contracts PRIVATE ${vecSourceJSMiniFastDLTargets})

if(WIN32)
	target_compile_definitions(sourcejs_minifastdl_contracts PRIVATE NOMINMAX)
	target_link_libraries(sourcejs_minifastdl_contracts PRIVATE ws2_32)
endif()

if(MSVC)
	set_target_properties(sourcejs_websocket_contracts sourcejs_profiler_contracts sourcejs_minifastdl_contracts PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
