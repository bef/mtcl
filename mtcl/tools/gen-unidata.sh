#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Regenerate tcl/generic/tclUniData.c (the compact Unicode table the core uses
# with TCL_MOD_UNICODE) from the bundled utf8proc, with the generator
# tcl/tools/uniData.c. The generator checks the table against utf8proc for
# every code point before it writes anything. With -c, only check that the
# committed file is up to date.

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"

usage() {
	printf 'Usage: %s [-c]\n' "${0##*/}"
}

main() {
	local opt check=0 out
	while getopts ':ch' opt; do
		case $opt in
			c) check=1 ;;
			h) usage; exit 0 ;;
			\?) printf '%s: unknown option -%s\n' "${0##*/}" "$OPTARG" >&2; usage >&2; exit 2 ;;
		esac
	done
	shift $((OPTIND - 1))
	(( $# == 0 )) || { usage >&2; exit 2; }

	# The compiler needs a path to write the generator to; tmp is global for
	# the EXIT trap.
	tmp=$(mktemp -d) && trap 'rm -rf -- "$tmp"' EXIT
	"${CC:-cc}" -O2 -DUTF8PROC_STATIC -I"$tcl_src/utf8proc" -o "$tmp/uniData" \
		"$tcl_src/tools/uniData.c" "$tcl_src/utf8proc/utf8proc.c"
	out=$("$tmp/uniData")
	if (( check )); then
		if [[ $out == "$(<"$tcl_src/generic/tclUniData.c")" ]]; then
			printf 'tclUniData.c is up to date\n'
		else
			printf '%s: tcl/generic/tclUniData.c is out of date\n' "${0##*/}" >&2
			exit 1
		fi
	else
		printf '%s\n' "$out" >"$tcl_src/generic/tclUniData.c"
		printf 'wrote tcl/generic/tclUniData.c (%d bytes)\n' "${#out}"
	fi
}

main "$@"
