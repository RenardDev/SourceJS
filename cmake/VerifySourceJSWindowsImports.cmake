execute_process(
	COMMAND "${SOURCEJS_DUMPBIN}" /imports "${SOURCEJS_DLL}"
	OUTPUT_VARIABLE strImports
	ERROR_VARIABLE strError
	RESULT_VARIABLE strResult
)
if(NOT strResult STREQUAL "0")
	message(FATAL_ERROR "Could not inspect Windows imports for \"${SOURCEJS_DLL}\": ${strResult} ${strError}")
endif()

string(TOLOWER "${strImports}" strImports)
# A statically linked MSVC library can still introduce a mandatory Windows address-wait import.
if(strImports MATCHES "api-ms-win-core-synch-l1-2-0\\.dll|waitonaddress|wakebyaddress(single|all)")
	message(FATAL_ERROR "SourceJS imports the Windows address-wait API. Use synchronization that does not require WaitOnAddress or WakeByAddress* at load time.")
endif()

if(strImports MATCHES "(api-ms-win-crt-[a-z0-9-]+|msvcrt|msvc[pr][0-9]+[a-z0-9_]*|vcruntime[0-9]+[a-z0-9_]*|ucrtbase[d]?)\\.dll")
	message(FATAL_ERROR "SourceJS imports a dynamic MSVC runtime. Link the runtime statically.")
endif()
