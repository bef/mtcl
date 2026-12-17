#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Smoke test of the package map in an installed tree: installs a zipfs
# profile with the package map and msgcat as a shared module (pkgmap-test)
# with tools/install.sh, then runs its installed tclsh with TCL_LIBRARY,
# TCLLIBPATH, TCL_CORE_MODULE_DIR and TCL_PKGMAP_PATH unset, so that it
# reads the zip's pkgmap.d and the outside directory compiled into it
# ([::tcl::pkgconfig get pkgmapdir,install]). The checks (tools/lib/pkgmap-smoke.tcl):
#   core-module       [regexp] loads tcl::regexp from core-<build id>/, without
#                     [package unknown];
#   map-load          [package require msgcat] loads msgcat.so through the
#                     installed fragment, without [package unknown];
#   zip-source        the package of the zip's test fragment is sourced from
#                     the zip;
#   outside-override  a fragment dropped into the outside directory with
#                     "msgcat 9.0 source <stub>" wins [package require msgcat];
#   fallback-scan     with the outside fragments moved away, [package require
#                     msgcat] finds msgcat through the scan (pkgIndex.tcl).
# Prints "ok <check>" or "FAIL <check>: <reason>"; exit 1 if a check fails.
# Scratch files in build-<profile>-<target>/pkgmap-smoke/.

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"
# shellcheck source=tools/lib/conf.sh
. "$mtcl/tools/lib/conf.sh"
# shellcheck source=tools/lib/modules.sh
. "$mtcl/tools/lib/modules.sh"
# shellcheck source=tools/lib/buildid.sh
. "$mtcl/tools/lib/buildid.sh"

usage() {
	printf 'Usage: %s [-p profile] [-t target]\n' "${0##*/}"
	printf '  -p  a zipfs profile with pkgmap = yes, msgcat:shared and tools/tests/pkgmap/\n'
	printf '      in pkgmap_files (default: pkgmap-test)\n'
}

die() {
	printf '%s: %s\n' "${0##*/}" "$*" >&2
	exit 1
}

# What restore puts back when the script ends: the smoke fragment to
# remove, the directory the outside fragments were moved to and where from.
smoke_map='' saved_dir='' map_dir=''

restore() {
	local f
	[[ -n $smoke_map ]] && rm -f -- "$smoke_map"
	if [[ -n $saved_dir && -d $saved_dir ]]; then
		for f in "$saved_dir"/*.map; do
			mv -- "$f" "$map_dir/"
		done
		rmdir -- "$saved_dir"
	fi
}

main() {
	local opt profile=pkgmap-test target=host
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
	local -A cfg=() tgt=() mods=() mconf=()
	load_profile "$profile" cfg || exit 1
	load_target "$target" tgt || exit 1
	modules_parse cfg mods || exit 1
	[[ ${mods[msgcat]-} == shared ]] || die "profile $profile does not build msgcat as a shared module"
	module_conf msgcat mconf || exit 1
	# The checks move the fragments of the installed tree around: only an
	# install inside the build directory (--prefix=@BUILDDIR@/..., as in
	# pkgmap-test), never one into a system prefix.
	local bdir=$broot/build-$profile-$target arg prefix=
	local -a confargs=()
	read -ra confargs <<<"${tgt[configure]} ${cfg[configure]-}"
	for arg in "${confargs[@]}"; do
		case $arg in
			--prefix=*) prefix=${arg#--prefix=} ;;
			--prefix) die "profile $profile: write --prefix=<dir> as one word" ;;
		esac
	done
	prefix=${prefix//@BUILDDIR@/$bdir}
	[[ $prefix == "$bdir"/* ]] \
		|| die "profile $profile installs into ${prefix:-the default prefix /usr/local}, not below $bdir; use a profile with --prefix=@BUILDDIR@/prefix (pkgmap-test)"

	"$mtcl/tools/install.sh" -p "$profile" -t "$target" || die "tools/install.sh failed"

	local id hdr
	hdr=$(<"$bdir/$BUILDID_HEADER")
	[[ $hdr =~ \"([0-9a-f]{16})\" ]] || die "no build ID in $bdir/$BUILDID_HEADER"
	id=${BASH_REMATCH[1]}
	local -a run=() clean=(env -u TCL_LIBRARY -u TCLLIBPATH -u TCL_CORE_MODULE_DIR -u TCL_PKGMAP_PATH)
	target_runner tgt run
	local itclsh suffix=.so
	[[ ${tgt[os]} == darwin ]] && suffix=.dylib
	itclsh=$("${clean[@]}" "${run[@]}" "$bdir/tclsh" <<<'puts [file join [::tcl::pkgconfig get bindir,install] tclsh]')
	[[ -x $itclsh ]] || die "no installed $itclsh"
	# The install directories, as the installed tclsh reports them.
	local -a dirs=()
	mapfile -t dirs < <("${clean[@]}" "${run[@]}" "$itclsh" <<-'EOF'
		puts [::tcl::pkgconfig get scriptdir,install]
		puts [::tcl::pkgconfig get libdir,install]
		puts [::tcl::pkgconfig get pkgmapdir,install]
	EOF
	)
	(( ${#dirs[@]} == 3 )) || die "can't get the install directories from $itclsh (a build with pkgmap = yes?)"
	local scriptdir=${dirs[0]} libdir=${dirs[1]}
	[[ $scriptdir == "$bdir"/* && ${dirs[2]} == "$bdir"/* ]] \
		|| die "the installed tclsh's directories are not below $bdir: ${dirs[0]}, ${dirs[2]}"
	map_dir=${dirs[2]}
	local pkg=${mconf[package]} ver=${mconf[version]} pfx=${mconf[prefix]}
	local msgcat_so=$libdir/$pkg$ver/msgcat$suffix
	local scratch=$bdir/pkgmap-smoke
	mkdir -p -- "$scratch"
	trap restore EXIT

	local -i fails=0
	# check <name> <key> <value> ...: one check of lib/pkgmap-smoke.tcl.
	check() {
		local name=$1 out rc=0
		out=$("${clean[@]}" "${run[@]}" "$itclsh" "$mtcl/tools/lib/pkgmap-smoke.tcl" "$@" 2>&1) || rc=$?
		if (( rc == 0 )) && [[ $out == ok ]]; then
			printf 'ok %s\n' "$name"
		else
			printf 'FAIL %s: %s\n' "$name" "$out"
			fails+=1
		fi
	}

	check core-module so "$scriptdir/core-$id/regexp/regexp$suffix"
	check map-load package "$pkg" version "$ver" prefix "$pfx" so "$msgcat_so"
	check zip-source

	local stubfile=$scratch/msgcat-stub.tcl
	[[ $stubfile == /+([[:alnum:]/._+@,-]) ]] || die "the stub's path has characters a fragment line can't take as is: $stubfile"
	printf 'package provide %s 9.0\nset ::pkgmapSmokeStub 1\n' "$pkg" >"$stubfile"
	mkdir -p -- "$map_dir"
	smoke_map=$map_dir/99-pkgmap-smoke.map
	printf '# tools/pkgmap-smoke.sh, removed when it ends.\n%s 9.0 source %s\n' "$pkg" "$stubfile" >"$smoke_map"
	check outside-override package "$pkg" prefix "$pfx"
	rm -f -- "$smoke_map"
	smoke_map=

	local f
	saved_dir=$scratch/saved-maps
	mkdir -p -- "$saved_dir"
	for f in "$map_dir"/*.map; do
		mv -- "$f" "$saved_dir/"
	done
	check fallback-scan package "$pkg" version "$ver" prefix "$pfx" so "$msgcat_so"
	restore
	saved_dir=

	(( fails == 0 )) || { printf '%s: %d check(s) failed\n' "${0##*/}" "$fails" >&2; exit 1; }
	printf '%s: all checks ok\n' "${0##*/}"
}

main "$@"
