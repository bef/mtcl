#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Checks that core modules are pinned to the core they were built with:
#   A1  a copy of refchan.so with another build ID is refused by [load],
#       with the build ID error and error code TCL PACKAGE BUILDID;
#   A2  the build's own refchan.so loads;
#   A3  a pure-stubs module (msgcat, when shared) loads from any directory.
# With an installed tree (tools/install.sh), in its tclsh9.1, with the A1
# copy offered as a stray tcl::refchan on TCLLIBPATH:
#   C1  after [package unknown] has registered the stray copy, the core's
#       lazy first use ([chan create]) loads the one in core-<id>/;
#   C2  a direct [package require tcl::refchan] then gives 1.0 or the
#       BUILDID error, and the stray copy never provides the package;
#   C3  a pkgIndex.tcl in an old core-<otherid>/ beside the real one,
#       sourced by [package unknown], does not replace the core's entry
#       (only for an install inside the build directory, since it writes
#       there);
#   C4  first use in a safe interpreter loads the module from core-<id>/;
#   C6  the same as C1 with a stray copy of a higher version (1.1): first
#       use still loads the one in core-<id>/;
#   C5  with TCL_LIBRARY set to another script library (the source tree's,
#       as TEA's make test does), first use still loads from core-<id>/ of
#       the installed one.
# Needs a build with refchan:shared. Scratch files go to
# build-<profile>-<target>/pintest/. Prints one line per case; exit status 1
# if a case fails.

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"
# shellcheck source=tools/lib/conf.sh
. "$mtcl/tools/lib/conf.sh"

readonly OTHER_ID=ffffffffffffffff

usage() {
	printf 'Usage: %s [-p profile] [-t target]\n' "${0##*/}"
}

die() {
	printf '%s: %s\n' "${0##*/}" "$*" >&2
	exit 1
}

# tcl <tclsh> <script>: run a script in a tclsh of the build (through the
# target's runner, with the build's libtcl when it is shared); output in
# REPLY, errors included.
tcl() {
	REPLY=$(env -u TCL_LIBRARY -u TCLLIBPATH -u TCL_CORE_MODULE_DIR -u TCL_PKGMAP_PATH "${run[@]}" "$1" <<<"$2" 2>&1) || true
}

# check <name> <got> <expected>
check() {
	if [[ $2 == "$3" ]]; then
		printf '%-12s ok\n' "$1"
	else
		printf '%-12s FAIL\n    got:      %s\n    expected: %s\n' "$1" "$2" "$3"
		fail=1
	fi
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
	(( $# == 0 )) || { usage >&2; exit 2; }

	# shellcheck disable=SC2034 # filled and read through namerefs
	local -A tgt=()
	load_target "$target" tgt || exit 1
	local bdir=$broot/build-$profile-$target
	local tclsh=$bdir/tclsh
	[[ -x $tclsh ]] || die "no $tclsh; run tools/build.sh -p $profile -t $target first"
	local -a run=() runner=()
	target_runner tgt runner
	run=("${runner[@]}")
	local -a libtcl=("$bdir"/libtcl*.so)
	(( ${#libtcl[@]} )) && run=(env "LD_LIBRARY_PATH=$bdir" "${run[@]}")
	local refchan=$bdir/pkgs/refchan/refchan.so
	[[ -f $refchan ]] || die "no $refchan; the profile must build refchan:shared"

	local fail=0 id scratch=$bdir/pintest
	mkdir -p -- "$scratch/any"
	tcl "$tclsh" 'puts [::tcl::pkgconfig get buildid]'
	id=$REPLY
	[[ $id == +([0-9a-f]) && ${#id} == 16 ]] || die "no build ID from $tclsh: $id"

	# A copy with another ID: every occurrence of the ID in the library.
	tcl "$tclsh" "
		set f [open [list $refchan] rb]; set data [read \$f]; close \$f
		if {[string first $id \$data] < 0} {puts {ID not found}; exit}
		set f [open [list $scratch/refchan.so] wb]
		puts -nonewline \$f [string map [list $id $OTHER_ID] \$data]; close \$f
		puts patched"
	if [[ $REPLY == patched ]]; then
		tcl "$tclsh" "
			puts [list [catch {load [list $scratch/refchan.so] Refchan} msg opts] \$msg [dict get \$opts -errorcode]]"
	fi
	check pintest-A1 "$REPLY" "1 {tcl::refchan was built for Tcl build $OTHER_ID but this is $id} {TCL PACKAGE BUILDID}"

	tcl "$tclsh" "
		puts [list [catch {load [list $refchan] Refchan} msg] [package present tcl::refchan]]"
	check pintest-A2 "$REPLY" '0 1.0'

	local msgcat=$bdir/pkgs/msgcat/msgcat.so
	if [[ -f $msgcat ]]; then
		cp -- "$msgcat" "$scratch/any/msgcat.so"
		tcl "$tclsh" "
			puts [list [catch {load [list $scratch/any/msgcat.so] Msgcat} msg] [package present msgcat]]"
		check pintest-A3 "$REPLY" '0 1.7.2'
	fi
	local itclsh
	tcl "$tclsh" 'puts [file join [::tcl::pkgconfig get bindir,install] tclsh[info tclversion]]'
	itclsh=$REPLY
	[[ -x $itclsh && -f $scratch/refchan.so ]] && pintest_installed "$itclsh" "$id" "$scratch" "$bdir"
	return "$fail"
}

# itcl <tclsh> <tcllibpath> <script>: run a script in the installed tclsh,
# which finds its own libtcl through its rpath (so not with $run, which may
# point LD_LIBRARY_PATH at the build's); output in REPLY.
itcl() {
	REPLY=$(env -u TCL_LIBRARY -u LD_LIBRARY_PATH -u TCL_CORE_MODULE_DIR -u TCL_PKGMAP_PATH ${2:+"TCLLIBPATH=$2"} "${runner[@]}" "$1" <<<"$3" 2>&1) || true
}

# pintest_installed <tclsh> <id> <scratch> <bdir>: the C cases.
# shellcheck disable=SC2016 # Tcl scripts in single quotes
pintest_installed() {
	local itclsh=$1 id=$2 scratch=$3 bdir=$4 lib
	local stray=$scratch/stray
	mkdir -p -- "$stray/refchan"
	cp -- "$scratch/refchan.so" "$stray/refchan/refchan.so"
	printf '%s\n' 'package ifneeded tcl::refchan 1.0 [list load [file join $dir refchan.so] Refchan]' \
		>"$stray/refchan/pkgIndex.tcl"
	itcl "$itclsh" '' 'puts [info library]'
	lib=$REPLY
	# The installed core's own ID: the build tree may have been rebuilt
	# since the install.
	itcl "$itclsh" '' 'puts [::tcl::pkgconfig get buildid]'
	id=$REPLY
	local mod="$lib/core-$id/refchan/refchan.so"
	local handler='proc h {cmd chan args} {switch -- $cmd {initialize {return {initialize finalize watch read}} default {return}}}'

	itcl "$itclsh" "$stray" "$handler
		catch {package require nosuchpkg}
		if {[catch {chan create read ::h} c]} {puts \"error: \$c\"} else {puts [list ok [lsearch -inline -glob [info loaded] *refchan*]]}"
	check pintest-C1 "$REPLY" "ok {$mod Refchan}"

	itcl "$itclsh" "$stray" '
		catch {package require nosuchpkg}
		set r [catch {package require tcl::refchan} m opts]
		puts [list $r [expr {$r ? [dict get $opts -errorcode] : $m}] [package provide tcl::refchan]]'
	if [[ $REPLY == '1 {TCL PACKAGE BUILDID} {}' ]]; then
		check pintest-C2 "$REPLY" "$REPLY"
	else
		check pintest-C2 "$REPLY" '0 1.0 1.0'
	fi

	if [[ $lib == "$bdir"/* ]]; then
		local old=$lib/core-0123456789abcdef
		mkdir -p -- "$old"
		printf '%s\n' 'package ifneeded tcl::refchan 1.0 [list load [file join $dir refchan refchan.so] Refchan]' \
			>"$old/pkgIndex.tcl"
		itcl "$itclsh" '' '
			catch {package require nosuchpkg}
			puts [package ifneeded tcl::refchan 1.0]'
		rm -rf -- "$old"
		check pintest-C3 "$REPLY" "load $mod Refchan"
	fi

	itcl "$itclsh" "$stray" "
		interp create -safe s
		s eval [list $handler]
		catch {package require nosuchpkg}
		if {[catch {s eval {chan create read ::h}} c]} {puts \"error: \$c\"} else {puts [list ok [lsearch -inline -glob [info loaded] *refchan*]]}"
	check pintest-C4 "$REPLY" "ok {$mod Refchan}"

	REPLY=$(env -u LD_LIBRARY_PATH -u TCLLIBPATH -u TCL_CORE_MODULE_DIR -u TCL_PKGMAP_PATH TCL_LIBRARY="$tcl_src/library" "${runner[@]}" "$itclsh" <<<"$handler
		if {[catch {chan create read ::h} c]} {puts \"error: \$c\"} else {puts [list ok [lsearch -inline -glob [info loaded] *refchan*]]}" 2>&1) || true
	check pintest-C5 "$REPLY" "ok {$mod Refchan}"

	local stray2=$scratch/stray2
	mkdir -p -- "$stray2/refchan"
	cp -- "$scratch/refchan.so" "$stray2/refchan/refchan.so"
	printf '%s\n' 'package ifneeded tcl::refchan 1.1 [list load [file join $dir refchan.so] Refchan]' \
		>"$stray2/refchan/pkgIndex.tcl"
	itcl "$itclsh" "$stray2" "$handler
		catch {package require nosuchpkg}
		if {[catch {chan create read ::h} c]} {puts \"error: \$c\"} else {puts [list ok [lsearch -inline -glob [info loaded] *refchan*]]}"
	check pintest-C6 "$REPLY" "ok {$mod Refchan}"
}

main "$@"
