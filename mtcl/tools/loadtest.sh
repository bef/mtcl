#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Check that the tclsh of a build can load C extensions: builds
# tools/exttest/exttest.c with the target's compiler twice, once with stubs
# and once calling the Tcl_* symbols directly (no stubs), then loads both.
# The results show whether the profile's export list keeps binary
# compatibility. Also builds tools/exttest/ootest.c (stubs only) and loads it
# into a normal and a safe interpreter: Tcl_OOInitStubs sets up TclOO there.
# Output goes to build-<profile>-<target>/exttest/.
# With -i, the same against the installed tree (tools/install.sh): built with
# the compiler and flags of its tclConfig.sh, plus a third kind linked with
# TCL_LIB_SPEC (no stubs), and loaded into its tclsh9.1; output in
# build-<profile>-<target>/exttest-installed/.

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"
# shellcheck source=tools/lib/conf.sh
. "$mtcl/tools/lib/conf.sh"
# shellcheck source=tools/lib/modules.sh
. "$mtcl/tools/lib/modules.sh"

usage() {
	printf 'Usage: %s [-p profile] [-t target] [-i]\n' "${0##*/}"
}

die() {
	printf '%s: %s\n' "${0##*/}" "$*" >&2
	exit 1
}

main() {
	local opt profile=baseline target=host installed=0
	while getopts ':p:t:ih' opt; do
		case $opt in
			p) profile=$OPTARG ;;
			t) target=$OPTARG ;;
			i) installed=1 ;;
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
	[[ -n ${tgt[bindir]} ]] && PATH=${tgt[bindir]}:$PATH
	local bdir=$broot/build-$profile-$target
	[[ -x $bdir/tclsh ]] || die "no $bdir/tclsh; run tools/build.sh -p $profile -t $target first"
	local -a stub=("$bdir"/libtclstub*.a)
	(( ${#stub[@]} )) || die "no stub library in $bdir"

	local -a shared
	if [[ ${tgt[os]} == darwin ]]; then
		# Direct calls resolve against tclsh at load time.
		shared=(-dynamiclib -undefined dynamic_lookup)
	else
		shared=(-shared -fPIC)
	fi
	local -a runner=() run=()
	target_runner tgt runner
	run=("${runner[@]}")
	# A shared libtcl is found through the install prefix's rpath, not in
	# the build directory.
	local -a libtcl=("$bdir"/libtcl*.so)
	(( ${#libtcl[@]} )) && run=(env "LD_LIBRARY_PATH=$bdir" "${runner[@]}")

	local tclsh=$bdir/tclsh out=$bdir/exttest src=$mtcl/tools/exttest/exttest.c
	local -a cc=("${tgt[cc]}") inc=(-I"$tcl_src/generic") stublib=("${stub[0]}") libspec=()
	local -a kinds=(stubs direct) ooenv=()
	module_env "$bdir" ooenv
	if (( installed )); then
		local config
		tclsh=$(env -u TCL_LIBRARY "${run[@]}" "$bdir/tclsh" \
			<<<'puts [file join [::tcl::pkgconfig get bindir,install] tclsh[info tclversion]]')
		config=$(env -u TCL_LIBRARY "${run[@]}" "$bdir/tclsh" \
			<<<'puts [file join [::tcl::pkgconfig get libdir,install] tclConfig.sh]')
		[[ -x $tclsh && -f $config ]] || die "no installed $tclsh or $config; run tools/install.sh -p $profile -t $target first"
		# tclConfig.sh is shell code that only assigns variables; read the
		# four this test needs in a subshell.
		local -a vals=()
		# shellcheck disable=SC1090,SC2154 # generated file, variables from it
		mapfile -t vals < <(. "$config"; printf '%s\n' "$TCL_CC" "$TCL_INCLUDE_SPEC" "$TCL_STUB_LIB_SPEC" "$TCL_LIB_SPEC")
		(( ${#vals[@]} == 4 )) || die "can't read $config"
		read -ra cc <<<"${vals[0]}"
		read -ra inc <<<"${vals[1]}"
		read -ra stublib <<<"${vals[2]}"
		read -ra libspec <<<"${vals[3]}"
		out=$bdir/exttest-installed
		kinds+=(linked)
		# The installed tclsh finds its libtcl through its rpath and the
		# core modules in core-<id>/.
		run=("${runner[@]}")
		ooenv=()
	fi
	mkdir -p -- "$out"
	"${cc[@]}" -Os "${shared[@]}" "${inc[@]}" -DUSE_TCL_STUBS \
		-o "$out/exttest-stubs.so" "$src" "${stublib[@]}"
	"${cc[@]}" -Os "${shared[@]}" "${inc[@]}" \
		-o "$out/exttest-direct.so" "$src"
	if (( installed )); then
		"${cc[@]}" -Os "${shared[@]}" "${inc[@]}" -DEXTTEST_KIND='"linked"' \
			-o "$out/exttest-linked.so" "$src" "${libspec[@]}"
	fi
	"${cc[@]}" -Os "${shared[@]}" "${inc[@]}" -DUSE_TCL_STUBS \
		-o "$out/ootest-stubs.so" "$mtcl/tools/exttest/ootest.c" "${stublib[@]}"
	"${cc[@]}" -Os "${shared[@]}" "${inc[@]}" -DUSE_TCL_STUBS \
		-o "$out/socktest-stubs.so" "$mtcl/tools/exttest/socktest.c" "${stublib[@]}"
	"${cc[@]}" -Os "${shared[@]}" "${inc[@]}" -DUSE_TCL_STUBS \
		-o "$out/enctest-stubs.so" "$mtcl/tools/exttest/enctest.c" "${stublib[@]}"

	local kind result fail=0
	for kind in "${kinds[@]}"; do
		result=$(env -u TCL_LIBRARY -u TCLLIBPATH -u TCL_CORE_MODULE_DIR -u TCL_PKGMAP_PATH "${run[@]}" "$tclsh" <<-EOF 2>&1
			if {[catch {load [list $out/exttest-$kind.so] Exttest; exttest} msg]} {
			    puts "FAIL: \$msg"
			} else {
			    puts "ok: \$msg"
			}
		EOF
		) || true
		printf '%s/%s %-6s %s\n' "$profile" "$target" "$kind" "$result"
		[[ $result == "ok: $kind" ]] || fail=1
	done

	local -A oocase=(
		[oo]='load [list '"$out"'/ootest-stubs.so] Ootest; ootest'
		[oo-safe]='interp create -safe s; load [list '"$out"'/ootest-stubs.so] Ootest s; s eval ootest'
	)
	for kind in oo oo-safe; do
		# A shared tcl::oo is found through pkgs/ in the build tree, as in
		# make test.
		result=$(env -u TCL_LIBRARY -u TCLLIBPATH -u TCL_CORE_MODULE_DIR -u TCL_PKGMAP_PATH "${ooenv[@]}" "${run[@]}" "$tclsh" <<-EOF 2>&1
			if {[catch {${oocase[$kind]}} msg]} {
			    puts "FAIL: \$msg"
			} else {
			    puts \$msg
			}
		EOF
		) || true
		printf '%s/%s %-7s %s\n' "$profile" "$target" "$kind" "$result"
		[[ $result == "ok: ::oo::class" ]] || fail=1
	done

	# Tcl_OpenTcpClient without an interpreter, first before anything has
	# loaded tcl::socket (port 1 on localhost is closed: the call fails and
	# must set errno), then after [socket] has (connects; "off" when the
	# profile has no sockets).
	result=$(env -u TCL_LIBRARY -u TCLLIBPATH -u TCL_CORE_MODULE_DIR -u TCL_PKGMAP_PATH "${ooenv[@]}" "${run[@]}" "$tclsh" <<-EOF 2>&1
		if {[catch {
		    load [list $out/socktest-stubs.so] Socktest
		    set before [socktest 1]
		    if {[catch {socket -server {apply {{c a p} {close \$c}}} -myaddr 127.0.0.1 0} srv]} {
			set after off
		    } else {
			set after [socktest [lindex [chan configure \$srv -sockname] 2]]
			close \$srv
		    }
		    set before "\$before, \$after"
		} msg]} {
		    puts "FAIL: \$msg"
		} else {
		    puts \$msg
		}
	EOF
	) || true
	printf '%s/%s %-7s %s\n' "$profile" "$target" socket "$result"
	[[ $result =~ ^NULL\ E[A-Z0-9]+,\ (connected|off)$ ]] || fail=1

	# Tcl_GetEncoding without an interpreter for an encoding read from a file
	# (cp1251), before anything has loaded tcl::encoding ("NULL" with the
	# module, "found" when the core reads the files itself), then after
	# [encoding convertto cp1252] has ("found"; "off" when the profile has
	# no tables, which [encoding names] then doesn't list; with the tables a
	# failed conversion is an error).
	result=$(env -u TCL_LIBRARY -u TCLLIBPATH -u TCL_CORE_MODULE_DIR -u TCL_PKGMAP_PATH "${ooenv[@]}" "${run[@]}" "$tclsh" <<-EOF 2>&1
		if {[catch {
		    load [list $out/enctest-stubs.so] Enctest
		    set before [enctest cp1251]
		    if {[catch {encoding convertto cp1252 x} msg]} {
			if {"cp1252" in [encoding names]} {
			    error \$msg
			}
			set after off
		    } else {
			set after [enctest cp1251]
		    }
		    set before "\$before, \$after"
		} msg]} {
		    puts "FAIL: \$msg"
		} else {
		    puts \$msg
		}
	EOF
	) || true
	printf '%s/%s %-7s %s\n' "$profile" "$target" encoding "$result"
	[[ $result =~ ^(NULL|found),\ (found|off)$ ]] || fail=1
	return "$fail"
}

main "$@"
