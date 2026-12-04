execute_process(
	COMMAND "${CMAKE_COMMAND}" -E env LC_ALL=C "${SOURCEJS_READELF}" -W -h -d -r -V "${SOURCEJS_ELF}"
	OUTPUT_VARIABLE strELFMetadata
	ERROR_VARIABLE strError
	RESULT_VARIABLE strResult
)
if(NOT strResult STREQUAL "0")
	message(FATAL_ERROR "Could not inspect GNU2 TLS in \"${SOURCEJS_ELF}\": ${strResult} ${strError}")
endif()

if(NOT (strELFMetadata MATCHES "Class:[ \t]+ELF32") OR NOT (strELFMetadata MATCHES "Machine:[ \t]+Intel 80386"))
	message(FATAL_ERROR "The GNU2 TLS profile requires a Linux x86 ELF32 binary: \"${SOURCEJS_ELF}\".")
endif()

if(strELFMetadata MATCHES [[\(TEXTREL\)]] OR strELFMetadata MATCHES "\\(FLAGS\\)[^\n]*TEXTREL")
	message(FATAL_ERROR "The GNU2 TLS profile cannot ship text relocations: \"${SOURCEJS_ELF}\".")
endif()

if(NOT (strELFMetadata MATCHES "[ \t]R_386_TLS_DESC([ \t\n]|$)"))
	message(FATAL_ERROR "No GNU2 TLS descriptors in \"${SOURCEJS_ELF}\". Rebuild V8 with SOURCEJS_V8_CONFIGS=x86.release.gnu2-tls.")
endif()

string(FIND "${strELFMetadata}" "Version needs section" nVersionNeedsOffset)
if(nVersionNeedsOffset LESS 0)
	message(FATAL_ERROR "No ELF version requirements in \"${SOURCEJS_ELF}\".")
endif()

string(SUBSTRING "${strELFMetadata}" ${nVersionNeedsOffset} -1 strVersionNeeds)
string(REGEX MATCHALL "[^\n]+" vecVersionLines "${strVersionNeeds}")
set(strVersionProvider "")
foreach(strVersionLine IN LISTS vecVersionLines)
	if(strVersionLine MATCHES "File: ([^ \t]+)")
		set(strVersionProvider "${CMAKE_MATCH_1}")
	elseif((strVersionProvider STREQUAL "libc.so.6") AND (strVersionLine MATCHES "Name: GLIBC_ABI_GNU2_TLS[ \t]+Flags: none([ \t]|$)"))
		return()
	endif()
endforeach()

message(FATAL_ERROR "GNU2 TLS requires a non-weak GLIBC_ABI_GNU2_TLS version dependency on libc.so.6: \"${SOURCEJS_ELF}\".")
