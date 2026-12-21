#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Check that tools/install.sh replaces the module files (.tm) that Tcl's make
# install wrote, also when older ones are left in a reused prefix: stages an
# install of a profile without zipfs that has platform:shared (default
# distro-test) below build-<profile>-<target>/install-tm-test/, puts older
# module files beside the real ones (platform-1.0.0.tm,
# platform/shell-1.0.0.tm), installs again and checks that the real ones
# got the module's stub files and that the stale ones are untouched.
# Prints "ok <check>" or "FAIL <check>: <reason>"; exit 1 if a check fails.

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"
# shellcheck source=tools/lib/conf.sh
. "$mtcl/tools/lib/conf.sh"
# shellcheck source=tools/lib/modules.sh
. "$mtcl/tools/lib/modules.sh"

usage() {
	printf 'Usage: %s [-p profile] [-t target]\n' "${0##*/}"
	printf '  -p  a profile without zipfs with platform:shared (default: distro-test)\n'
}

die() {
	printf '%s: %s\n' "${0##*/}" "$*" >&2
	exit 1
}

main() {
	local opt profile=distro-test target=host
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
	(( $# == 0 )) || { usage >&2; exit 2; }

	# shellcheck disable=SC2034 # filled and read through namerefs
	local -A cfg=() mods=() mconf=()
	load_profile "$profile" cfg || exit 1
	modules_parse cfg mods || exit 1
	[[ ${mods[platform]-} == shared ]] || die "profile $profile does not build platform as a shared module"
	module_conf platform mconf || exit 1
	local stubs=${mconf[dir]}/stubs/platform

	local bdir=$broot/build-$profile-$target
	local dest=$bdir/install-tm-test
	[[ -d $bdir ]] && rm -rf -- "$dest"
	"$mtcl/tools/install.sh" -p "$profile" -t "$target" -d "$dest" >/dev/null \
		|| die "tools/install.sh failed"

	# The module directory: where make install put platform-<version>.tm.
	local -a found=()
	mapfile -t found < <(find "$dest" -name 'platform-*.tm' -path '*/9.0/*')
	(( ${#found[@]} == 1 )) || die "expected one platform-*.tm below $dest, found ${#found[@]}"
	local tmdir=${found[0]%/*}
	local real_shell
	mapfile -t found < <(find "$tmdir/platform" -name 'shell-*.tm')
	(( ${#found[@]} == 1 )) || die "expected one platform/shell-*.tm in $tmdir, found ${#found[@]}"
	real_shell=${found[0]}

	local stale=$tmdir/platform-1.0.0.tm stale_shell=$tmdir/platform/shell-1.0.0.tm
	printf '# stale\n' >"$stale"
	printf '# stale\n' >"$stale_shell"
	local rc=0
	if ! "$mtcl/tools/install.sh" -p "$profile" -t "$target" -d "$dest" >/dev/null; then
		printf 'FAIL reinstall: tools/install.sh failed with stale module files\n'
		rc=1
	else
		if cmp -s -- "$stubs/shell.tcl" "$real_shell"; then
			printf 'ok shell-stub\n'
		else
			printf 'FAIL shell-stub: %s is not the stub file %s\n' "$real_shell" "$stubs/shell.tcl"
			rc=1
		fi
		if [[ $(<"$stale") == '# stale' && $(<"$stale_shell") == '# stale' ]]; then
			printf 'ok stale-untouched\n'
		else
			printf 'FAIL stale-untouched: an older .tm file was overwritten\n'
			rc=1
		fi
		if [[ -f $tmdir/platform/platform.tcl ]] && ! grep -q '^# stale' "$tmdir/platform/platform.tcl"; then
			printf 'ok keep\n'
		else
			printf 'FAIL keep: platform/platform.tcl was copied from a stale module file\n'
			rc=1
		fi
	fi
	rm -f -- "$stale" "$stale_shell"
	return "$rc"
}

main "$@"
