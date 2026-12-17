#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Validate package map fragments (*.map, see tcl/generic/tclPkgMap.c) with
# the rules of the core's reader, using the build's own tclsh (tools/run.sh,
# which runs it through qemu-user on cross targets). Prints file:line: reason
# on stderr for each bad line; exit 1 if there is one. -T runs the fixtures in
# tools/tests/pkgmap-check/ and compares with their expected.txt.

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"

usage() {
	printf 'Usage: %s [-p profile] [-t target] file...\n' "${0##*/}"
	printf '       %s [-p profile] [-t target] -T\n' "${0##*/}"
	printf '  -T  run the fixtures in tools/tests/pkgmap-check/ (expected.txt holds the\n'
	printf '      output for profile embedded-slim)\n'
}

# check <profile> <target> file...: the checker's exit status, its output on stderr.
check() {
	local profile=$1 target=$2
	shift 2
	"$mtcl/tools/run.sh" -p "$profile" -t "$target" "$mtcl/tools/lib/pkgmap-check.tcl" "$@"
}

# selftest <profile> <target>: the fixtures against expected.txt.
selftest() {
	local profile=$1 target=$2 dir=$mtcl/tools/tests/pkgmap-check
	local -a maps=() valid=()
	local got want rc=0 f
	cd -- "$dir"
	export LC_ALL=C
	maps=(*.map)
	for f in "${maps[@]}"; do
		[[ $f == bad-* ]] || valid+=("$f")
	done
	(( ${#valid[@]} )) || { echo "no valid fixtures" >&2; return 1; }
	for f in "${valid[@]}"; do
		check "$profile" "$target" "$f" || { printf 'FAIL: valid fixture %s rejected\n' "$f" >&2; rc=1; }
	done
	got=$(check "$profile" "$target" "${maps[@]}" 2>&1 >/dev/null) && {
		echo "FAIL: the fixtures were accepted" >&2
		rc=1
	}
	want=$(<expected.txt)
	if [[ $got != "$want" ]]; then
		echo "FAIL: output differs from expected.txt" >&2
		diff <(printf '%s\n' "$want") <(printf '%s\n' "$got") >&2 || :
		rc=1
	fi
	(( rc )) || echo "pkgmap-check: fixtures ok"
	return "$rc"
}

main() {
	local opt profile=baseline target=host self=0
	while getopts ':p:t:Th' opt; do
		case $opt in
			p) profile=$OPTARG ;;
			t) target=$OPTARG ;;
			T) self=1 ;;
			h) usage; exit 0 ;;
			:) printf '%s: -%s needs an argument\n' "${0##*/}" "$OPTARG" >&2; usage >&2; exit 2 ;;
			\?) printf '%s: unknown option -%s\n' "${0##*/}" "$OPTARG" >&2; usage >&2; exit 2 ;;
		esac
	done
	shift $((OPTIND - 1))
	if (( self )); then
		(( $# == 0 )) || { usage >&2; exit 2; }
		# The core-module fixture needs a profile with tcl::regexp.
		selftest "$profile" "$target"
		exit
	fi
	(( $# )) || { usage >&2; exit 2; }
	check "$profile" "$target" "$@"
}

main "$@"
