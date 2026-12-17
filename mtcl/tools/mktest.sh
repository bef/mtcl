#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Checks the dependency handling of sdk/module.mk on a small two-file module
# built against the stub library of a build (host compiler):
#   M1  a second make finds the module up to date;
#   M2  a changed header that a source includes rebuilds it;
#   M3  a source renamed in SOURCES builds (the old name in <lib>.d must not
#       stop make with "No rule to make target").
# Scratch files go to build-<profile>-<target>/mktest/. Prints one line per
# case; exit status 1 if a case fails.

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"

usage() {
	printf 'Usage: %s [-p profile] [-t target]\n' "${0##*/}"
}

die() {
	printf '%s: %s\n' "${0##*/}" "$*" >&2
	exit 1
}

fails=0

# check <name> <status>: ok when status is 0.
check() {
	if (( $2 == 0 )); then
		printf '%-12s ok\n' "$1"
	else
		printf '%-12s FAILED\n' "$1"
		fails=1
	fi
}

main() {
	local opt profile=embedded-slim target=host
	while getopts ':p:t:h' opt; do
		case $opt in
			p) profile=$OPTARG ;;
			t) target=$OPTARG ;;
			h) usage; exit 0 ;;
			:) printf '%s: -%s needs an argument\n' "${0##*/}" "$OPTARG" >&2; usage >&2; exit 2 ;;
			\?) printf '%s: unknown option -%s\n' "${0##*/}" "$OPTARG" >&2; usage >&2; exit 2 ;;
		esac
	done
	shift $((OPTIND - 1))

	local bdir=$broot/build-$profile-$target
	[[ -f $bdir/libtclstub.a ]] || die "no $bdir/libtclstub.a: build the profile first"
	local dir=$bdir/mktest
	rm -rf -- "$dir"
	mkdir -p -- "$dir/src"

	printf '#define MK_VALUE 1\n' >"$dir/src/mk.h"
	printf '#include "mk.h"\nint MkValue(void) { return MK_VALUE; }\n' >"$dir/src/b.c"
	cat >"$dir/src/a.c" <<-'EOF'
	#include <tcl.h>
	#include "mk.h"
	int MkValue(void);
	int Mk_Init(Tcl_Interp *interp) {
	    if (Tcl_InitStubs(interp, "9.0", 0) == NULL) return TCL_ERROR;
	    Tcl_SetObjResult(interp, Tcl_NewIntObj(MkValue()));
	    return Tcl_PkgProvide(interp, "mk", "1.0");
	}
	EOF

	local lib=$dir/out/mk.so
	local -a mk=(make -s -f "$mtcl/sdk/module.mk" MODULE_DIR="$dir/src" OUT="$dir/out"
		NAME=mk PACKAGE=mk VERSION=1.0 PREFIX=Mk CFLAGS=-O0
		TCL_INCLUDE="-I$tcl_src/generic -I$tcl_src/unix -I$bdir" TCL_STUB_LIB="$bdir/libtclstub.a")

	"${mk[@]}" SOURCES="a.c b.c" >"$dir/make.log" 2>&1 || die "first build failed, see $dir/make.log"

	# make compares modification times: date the sources and the library back
	# (sources older) instead of waiting for the clock.
	touch -d '-20 seconds' -- "$dir"/src/*
	touch -d '-10 seconds' -- "$lib"
	local rc=0
	"${mk[@]}" -q SOURCES="a.c b.c" "$lib" >>"$dir/make.log" 2>&1 || rc=$?
	check mktest-M1 "$rc"

	touch -- "$dir/src/mk.h"
	rc=0
	"${mk[@]}" -q SOURCES="a.c b.c" "$lib" >>"$dir/make.log" 2>&1 || rc=$?
	check mktest-M2 "$(( rc == 1 ? 0 : 1 ))"

	mv -- "$dir/src/b.c" "$dir/src/c.c"
	rc=0
	"${mk[@]}" SOURCES="a.c c.c" >>"$dir/make.log" 2>&1 || rc=$?
	check mktest-M3 "$rc"

	exit "$fails"
}

main "$@"
