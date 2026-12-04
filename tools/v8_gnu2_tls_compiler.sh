#!/usr/bin/env bash

set -euo pipefail

# The revision argument makes Ninja invalidate objects when the wrapper changes.
if [[ "$#" -lt 2 ]] || [[ "$1" != --source-sha256=* ]]; then
	printf '[ERROR] Expected a V8 compiler wrapper revision and a compiler command.\n' >&2
	exit 2
fi

shift
g_strCompiler="$1"
shift

g_bCompile=false
g_bLinuxX86=false
for g_strArgument in "$@"; do
	case "${g_strArgument}" in
		-c)
			g_bCompile=true
			;;

		--target=i386-unknown-linux-gnu)
			g_bLinuxX86=true
			;;
	esac
done

if [[ "${g_bCompile}" == true && "${g_bLinuxX86}" == true ]]; then
	exec "${g_strCompiler}" -mtls-dialect=gnu2 "$@"
fi

exec "${g_strCompiler}" "$@"
