#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Run the tclsh of a build made by tools/build.sh, through qemu-user on cross
# targets. TCL_LIBRARY is unset so tclsh uses its attached library.

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"
# shellcheck source=tools/lib/conf.sh
. "$mtcl/tools/lib/conf.sh"
# shellcheck source=tools/lib/modules.sh
. "$mtcl/tools/lib/modules.sh"

usage() {
	printf 'Usage: %s [-p profile] [-t target] [script [args...]]\n' "${0##*/}"
}

main() {
	local opt profile=baseline target=host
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

	# shellcheck disable=SC2034 # filled and read through namerefs
	local -A tgt=()
	load_target "$target" tgt || exit 1
	local tclsh=$broot/build-$profile-$target/tclsh
	[[ -x $tclsh ]] || { printf '%s: no %s; run tools/build.sh -p %s -t %s first\n' "${0##*/}" "$tclsh" "$profile" "$target" >&2; exit 1; }
	local -a run=()
	target_runner tgt run
	# A shared libtcl is found through the install prefix's rpath, not in
	# the build directory.
	local -a libtcl=("${tclsh%/*}"/libtcl*.so)
	(( ${#libtcl[@]} )) && run=(env "LD_LIBRARY_PATH=${tclsh%/*}" "${run[@]}")
	# Shared modules are found through pkgs/, as in make test.
	local -a menv=()
	module_env "${tclsh%/*}" menv
	(( ${#menv[@]} )) && run=(env "${menv[@]}" "${run[@]}")
	exec env -u TCL_LIBRARY "${run[@]}" "$tclsh" "$@"
}

main "$@"
