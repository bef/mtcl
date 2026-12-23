#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Run the Tcl test suite (make test) for a build made by tools/build.sh.
# Cross targets run under qemu-user; that needs qemu-user-binfmt, because many
# tests start the interpreter again as a child process.
# Output goes to the terminal and to build-<profile>-<target>/test.log.
# Tests of the parts the profile strips (key "strip") are skipped, as listed in
# config/strip-tests.conf, and so are those of the library groups it leaves out
# of the zip (key "zip_exclude", config/zip-groups.conf), and, without -a, the
# slow tests listed in config/slow-tests.conf; -skip or -notfile given on the
# command line replace that list.

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"
# shellcheck source=tools/lib/conf.sh
. "$mtcl/tools/lib/conf.sh"
# shellcheck source=tools/lib/modules.sh
. "$mtcl/tools/lib/modules.sh"

usage() {
	printf 'Usage: %s [-p profile] [-t target] [-a] [-q] [-i] [-- tcltest flags...]\n' "${0##*/}"
	printf '  -p  profile (default: baseline)\n'
	printf '  -t  target (default: host)\n'
	printf '  -a  also run the slow tests (config/slow-tests.conf), for milestone reviews\n'
	printf '  -q  only print the summary line (full output still goes to test.log)\n'
	printf '  -i  test the installed tree (tools/install.sh) with its tclsh9.1 instead of\n'
	printf '      make test: logs test-installed.log and test-installed-<module>.log\n'
	printf 'Example: %s -t linux-musl-arm64 -- -file "string*" -verbose e\n' "${0##*/}"
}

die() {
	printf '%s: %s\n' "${0##*/}" "$*" >&2
	exit 1
}

# Tests of the suite that call commands only the tcltest application has
# (testobj, teststringobj) without a constraint, so they fail in a plain
# tclsh; skipped with -i.
readonly -a TCLTEST_ONLY=('lindex-19.[4-7]' stringObj-bug-28de50dc stringObj-bug-28de50dc-2)

# test_skips <cfg-name> <array-name> <off-array-name> <slow> [<installed>]:
# append -skip and -notfile for the tests of the parts the profile strips
# (config/strip-tests.conf) and of the library groups it leaves out of the zip
# (key "<group>.tests" in config/zip-groups.conf), the skip_tests of its
# modules that are not "script" (<name>/module.conf in MODULE_PATH), and, if <slow>
# is 1, the slow tests (config/slow-tests.conf) to the second array; append
# the off_testflags of its modules that are off to both arrays (the third one
# is for the modules' own test runs). With <installed> 1, also TCLTEST_ONLY.
test_skips() {
	local -n cfg_=$1
	# shellcheck disable=SC2178 # out_ and off_ are namerefs to the caller's arrays
	local -n out_=$2 off_=$3
	local -a parts=() groups=() entries=()
	local -A map=() zg=() slow=() skip=() files=()
	local part group entry
	read -ra parts <<<"${cfg_[strip]-}"
	read -ra groups <<<"${cfg_[zip_exclude]-}"
	# A module's replaced script library is tested through the module unless
	# the module is off (then its tests go like a zip group's); this
	# includes a group that the profile leaves out of the zip (word:
	# word.test) when a static or shared module replaces it.
	local -A mods=()
	local -a replaced=() kept=()
	modules_parse cfg_ mods || exit 1
	modules_groups mods replaced '@(static|shared)' || exit 1
	for group in "${groups[@]}"; do
		[[ " ${replaced[*]} " == *" $group "* ]] || kept+=("$group")
	done
	groups=("${kept[@]}")
	modules_groups mods groups off || exit 1
	(( ${#parts[@]} )) && read_conf "$mtcl/config/strip-tests.conf" map
	(( ${#groups[@]} )) && read_conf "$mtcl/config/zip-groups.conf" zg
	for part in "${parts[@]}"; do
		[[ -v map[$part] ]] || die "strip part $part missing in config/strip-tests.conf"
		read -ra entries <<<"${map[$part]}"
		for entry in "${entries[@]}"; do
			if [[ $entry == *.test ]]; then files[$entry]=1; else skip[$entry]=1; fi
		done
	done
	for group in "${groups[@]}"; do
		[[ -v zg[$group] ]] || die "zip group $group missing in config/zip-groups.conf"
		read -ra entries <<<"${zg[$group.tests]-}"
		for entry in "${entries[@]}"; do
			if [[ $entry == *.test ]]; then files[$entry]=1; else skip[$entry]=1; fi
		done
	done
	# Tests that take long, unless the caller asked for all of them (-a).
	if [[ $4 == 1 ]]; then
		read_conf "$mtcl/config/slow-tests.conf" slow
		for group in "${!slow[@]}"; do
			read -ra entries <<<"${slow[$group]}"
			for entry in "${entries[@]}"; do
				if [[ $entry == *.test ]]; then files[$entry]=1; else skip[$entry]=1; fi
			done
		done
	fi
	# Tests that check that a part is built into the core (module.conf key
	# skip_tests), for every mode but script.
	local name
	for name in "${!mods[@]}"; do
		[[ ${mods[$name]} == script ]] && continue
		local -A mconf=()
		module_conf "$name" mconf || exit 1
		read -ra entries <<<"${mconf[skip_tests]-}"
		for entry in "${entries[@]}"; do
			if [[ $entry == *.test ]]; then files[$entry]=1; else skip[$entry]=1; fi
		done
		# tcltest flags the suite needs without the module (off_testflags).
		if [[ ${mods[$name]} == off && -n ${mconf[off_testflags]-} ]]; then
			read -ra entries <<<"${mconf[off_testflags]}"
			out_+=("${entries[@]}")
			off_+=("${entries[@]}")
		fi
		unset mconf
	done
	if (( ${5:-0} )); then
		for entry in "${TCLTEST_ONLY[@]}"; do skip[$entry]=1; done
	fi
	(( ${#skip[@]} )) && out_+=(-skip "${!skip[*]}")
	# -notfile replaces tcltest's default, l.*.test, so keep that one.
	(( ${#files[@]} )) && out_+=(-notfile "l.*.test ${!files[*]}")
	return 0
}

# add_skips <flags-name> <tests>: add <tests> to the -skip list among the
# tcltest flags (tcltest uses only the last -skip), or append one.
add_skips() {
	local -n as_flags_=$1
	local i
	for (( i = 0; i < ${#as_flags_[@]} - 1; i++ )); do
		if [[ ${as_flags_[i]} == -skip ]]; then
			as_flags_[i+1]+=" $2"
			return 0
		fi
	done
	as_flags_+=(-skip "$2")
}

# summary <log> <label>: print the log's all.tcl summary line; returns 1
# unless it reports 0 failures.
summary() {
	local line rc=1
	while IFS= read -r line; do
		[[ $line == all.tcl:*Total* ]] || continue
		printf '%s %s: %s\n' "${0##*/}" "$2" "${line#all.tcl:}"
		[[ $line == *Failed+([[:space:]])0 ]] && rc=0
	done <"$1"
	return "$rc"
}

# test_installed <bdir> <quiet> <flags-name> <offflags-name> <cfg-name>: the
# suite and the modules' own tests with the tclsh9.1 that tools/install.sh
# installed for this build, TCL_LIBRARY, TCLLIBPATH, TCL_CORE_MODULE_DIR and
# TCL_PKGMAP_PATH unset, MTCL_SLIM_LIBRARY set to the key slim_library, in
# <bdir>/installtest/. Uses $run, $profile and $target of main.
test_installed() {
	local bdir=$1 quiet=$2
	local -n ti_flags_=$3 ti_off_=$4
	# shellcheck disable=SC2034 # read by modules_parse through a nameref
	local -n ti_cfg_=$5
	local itclsh log=$bdir/test-installed.log rc=0
	local -a env=(env -u TCL_LIBRARY -u TCLLIBPATH -u TCL_CORE_MODULE_DIR -u TCL_PKGMAP_PATH "MTCL_SLIM_LIBRARY=${ti_cfg_[slim_library]-}")
	itclsh=$(env -u TCL_LIBRARY LD_LIBRARY_PATH="$bdir" "${run[@]}" "$bdir/tclsh" \
		<<<'puts [file join [::tcl::pkgconfig get bindir,install] tclsh[info tclversion]]')
	[[ -x $itclsh ]] || die "no installed $itclsh; run tools/install.sh -p $profile -t $target first"
	mkdir -p -- "$bdir/installtest"
	cd -- "$bdir/installtest"
	if (( quiet )); then
		"${env[@]}" "${run[@]}" "$itclsh" "$tcl_src/tests/all.tcl" "${ti_flags_[@]}" >"$log" 2>&1 || rc=$?
	else
		"${env[@]}" "${run[@]}" "$itclsh" "$tcl_src/tests/all.tcl" "${ti_flags_[@]}" 2>&1 | tee "$log" || rc=$?
	fi
	summary "$log" "$profile/$target installed" || rc=1

	local -A mods=()
	modules_parse ti_cfg_ mods || exit 1
	local name line
	for name in $(printf '%s\n' "${!mods[@]}" | sort); do
		[[ ${mods[$name]} == @(static|shared) ]] || continue
		local -A mconf=()
		module_conf "$name" mconf || exit 1
		if [[ -n ${mconf[tests]-} ]]; then
			local mlog=$bdir/test-installed-$name.log tfiles=
			local -a tests=()
			read -ra tests <<<"${mconf[tests]}"
			for line in "${tests[@]}"; do tfiles+=" ${line##*/}"; done
			"${env[@]}" "${run[@]}" "$itclsh" "$tcl_src/tests/all.tcl" \
				-testdir "${mconf[dir]}/${tests[0]%/*}" -file "${tfiles# }" "${ti_off_[@]}" >"$mlog" 2>&1 || rc=1
			summary "$mlog" "$profile/$target installed module $name" || rc=1
		fi
		unset mconf
	done
	return "$rc"
}

main() {
	local opt profile=baseline target=host quiet=0 skipslow=1 installed=0
	while getopts ':p:t:aqih' opt; do
		case $opt in
			a) skipslow=0 ;;
			i) installed=1 ;;
			p) profile=$OPTARG ;;
			t) target=$OPTARG ;;
			q) quiet=1 ;;
			h) usage; exit 0 ;;
			:) printf '%s: -%s needs an argument\n' "${0##*/}" "$OPTARG" >&2; usage >&2; exit 2 ;;
			\?) printf '%s: unknown option -%s\n' "${0##*/}" "$OPTARG" >&2; usage >&2; exit 2 ;;
		esac
	done
	shift $((OPTIND - 1))

	local -A tgt=()
	load_target "$target" tgt || exit 1
	local bdir=$broot/build-$profile-$target
	[[ -f $bdir/Makefile ]] || die "no build in $bdir; run tools/build.sh -p $profile -t $target first"
	[[ -n ${tgt[bindir]} ]] && PATH=${tgt[bindir]}:$PATH

	# shellcheck disable=SC2034 # only the exported QEMU_LD_PREFIX is needed here
	local -a run=()
	target_runner tgt run	# exports QEMU_LD_PREFIX for cross targets
	# qemu takes every file that exists below the prefix from there, so with
	# the whole sysroot the tests would see its /etc/passwd, for example.
	# Give them one that holds only the library directories.
	if [[ -n ${tgt[qemu]} && -n ${QEMU_LD_PREFIX-} ]]; then
		mkdir -p -- "$bdir/qemu-root/usr"
		ln -sfn -- "$QEMU_LD_PREFIX/lib" "$bdir/qemu-root/lib"
		ln -sfn -- "$QEMU_LD_PREFIX/usr/lib" "$bdir/qemu-root/usr/lib"
		export QEMU_LD_PREFIX=$bdir/qemu-root
	fi
	if [[ -n ${tgt[qemu]} ]] && ! binfmt_ok "${tgt[qemu]}"; then
		die "${tgt[qemu]} is not registered with binfmt_misc; tests that start child interpreters would fail (apt install qemu-user-binfmt)"
	fi

	# Bring the build up to date first, with the profile's make settings:
	# when a library file changed since the last build, make test would
	# otherwise rebuild the zip and tclsh with the Makefile's defaults (the
	# whole library, no export list) and test that instead.
	"$mtcl/tools/build.sh" -p "$profile" -t "$target" >/dev/null || die "tools/build.sh -p $profile -t $target failed"

	local -A cfg=()
	load_profile "$profile" cfg || exit 1
	local -a flags=() offflags=()
	test_skips cfg flags offflags "$skipslow" "$installed"
	# Tests that cannot pass on the target (key skip_tests), in the suite and
	# in the modules' own runs.
	if [[ -n ${tgt[skip_tests]} ]]; then
		add_skips flags "${tgt[skip_tests]}"
		add_skips offflags "${tgt[skip_tests]}"
	fi
	flags+=("$@")
	# Without tcltest in the zip the suite takes it from the source tree,
	# through pkgs/, which make test puts on TCLLIBPATH.
	if [[ " ${cfg[zip_exclude]-} " == *" tcltest "* ]]; then
		mkdir -p -- "$bdir/pkgs"
		ln -sfn -- "$tcl_src/library/tcltest" "$bdir/pkgs/tcltest"
	fi
	# MTCL_SLIM_LIBRARY (key slim_library; tests/optSlim.test) only when
	# the library under test carries the replacement files: a zip build,
	# or an installed one. A build without zipfs runs the plain source
	# tree's library.
	local nozip=0
	[[ " ${tgt[configure]} ${cfg[configure]-} " == *" --disable-zipfs "* ]] && nozip=1
	if (( installed )); then
		test_installed "$bdir" "$quiet" flags offflags cfg
		return
	fi
	# make hands TESTFLAGS to the shell unquoted: quote each flag for it.
	local log=$bdir/test.log rc=0 testflags=${flags[*]@Q}
	# TCL_LIBRARY from the caller's environment would override the build's
	# own library. make test sets TCLLIBPATH to pkgs/ itself; the core
	# modules there need TCL_CORE_MODULE_DIR, the map fragments of the other
	# shared modules TCL_PKGMAP_PATH (module_env).
	local -a menv=(env -u TCL_LIBRARY -u TCL_CORE_MODULE_DIR -u TCL_PKGMAP_PATH -u MTCL_SLIM_LIBRARY)
	(( nozip )) || menv+=("MTCL_SLIM_LIBRARY=${cfg[slim_library]-}")
	module_env "$bdir" menv
	if (( quiet )); then
		"${menv[@]}" make -C "$bdir" test TESTFLAGS="$testflags" >"$log" 2>&1 || rc=$?
	else
		"${menv[@]}" make -C "$bdir" test TESTFLAGS="$testflags" 2>&1 | tee "$log" || rc=$?
	fi
	local line
	while IFS= read -r line; do
		[[ $line == all.tcl:*Total* ]] && printf '%s %s/%s: %s\n' "${0##*/}" "$profile" "$target" "${line#all.tcl:}"
	done <"$log"
	(( skipslow )) && printf '%s %s/%s: slow tests left out (config/slow-tests.conf); -a runs them\n' "${0##*/}" "$profile" "$target"

	# The modules' own tests (module.conf "tests"), for static and shared
	# modules, with tcltest from the same build; output to test-<module>.log.
	local -A mods=()
	modules_parse cfg mods || exit 1
	local name mrc
	for name in $(printf '%s\n' "${!mods[@]}" | sort); do
		[[ ${mods[$name]} == @(static|shared) ]] || continue
		local -A mconf=()
		module_conf "$name" mconf || exit 1
		if [[ -n ${mconf[tests]-} ]]; then
			local mlog=$bdir/test-$name.log tdir tfiles=
			local -a tests=()
			read -ra tests <<<"${mconf[tests]}"
			tdir=${mconf[dir]}/${tests[0]%/*}
			for line in "${tests[@]}"; do tfiles+=" ${line##*/}"; done
			mrc=0
			local mflags=${offflags[*]@Q} mfiles=${tfiles# }
			"${menv[@]}" make -C "$bdir" test-tcl \
				TESTFLAGS="-testdir ${tdir@Q} -file ${mfiles@Q} $mflags" >"$mlog" 2>&1 || mrc=$?
			(( mrc == 0 )) || rc=$mrc
			while IFS= read -r line; do
				[[ $line == all.tcl:*Total* ]] && printf '%s %s/%s module %s (%s): %s\n' "${0##*/}" "$profile" "$target" "$name" "${mods[$name]}" "${line#all.tcl:}"
			done <"$mlog"
			grep -Eq '^all.tcl:.*Failed[[:space:]]+0$' "$mlog" || rc=1
		fi
		unset mconf
	done

	# The tcllib modules staged by the key packages (<bdir>/packages.list,
	# written by build.sh): their own test files, through a generated
	# wrapper each that runs them with tools/lib/tcllib-harness.tcl against
	# the staged copies; output to test-packages.log.
	packages_tests "$bdir" "$profile/$target" menv offflags || rc=1
	return "$rc"
}

# packages_tests <bdir> <label> <env-name> <offflags-name>: run the test files of
# the staged tcllib modules with make test-tcl; prints the summary line.
# Returns 1 when a test failed.
packages_tests() {
	local bdir=$1 list=$1/packages.list tdir=$1/packages-tests log=$1/test-packages.log
	local label=$2
	local -n pt_env_=$3
	local -n pt_off_=$4
	local kw name version mode staged t line
	local -a pkgs=() tests=()
	local -A mods=()
	[[ -s $list ]] || { rm -rf -- "$tdir" "$log"; return 0; }
	while read -r kw name version mode staged; do
		[[ $kw == @(package|unchecked) ]] || continue
		pkgs+=("$name")
		[[ $staged == tcllib-* ]] && mods[${staged#tcllib-}]=1
	done <"$list"
	(( ${#mods[@]} == 0 )) || need_tcllib "the tests of the tcllib packages" || return 1
	rm -rf -- "$tdir"
	mkdir -p -- "$tdir"
	for name in $(printf '%s\n' "${!mods[@]}" | sort); do
		for t in "$tcllib/modules/$name"/*.test; do
			[[ "$t $bdir" != *[{}\\]* ]] || die "packages: a path with a brace or backslash: $t"
			tests+=("$t")
			printf '%s\n' \
				"# Generated by tools/test.sh: tcllib's modules/$name/${t##*/} against the staged packages." \
				"source {$mtcl/tools/lib/tcllib-harness.tcl}" \
				"tcllibtest {$t} {${pkgs[*]}} {$bdir/pkgs}" \
				>"$tdir/$name-${t##*/}"
		done
	done
	(( ${#tests[@]} )) || return 0
	local tflags=${pt_off_[*]@Q} rc=0
	"${pt_env_[@]}" make -C "$bdir" test-tcl TESTFLAGS="-testdir ${tdir@Q} $tflags" >"$log" 2>&1 || rc=$?
	while IFS= read -r line; do
		[[ $line == all.tcl:*Total* ]] && printf '%s %s packages: %s\n' "${0##*/}" "$label" "${line#all.tcl:}"
	done <"$log"
	grep -Eq '^all.tcl:.*Failed[[:space:]]+0$' "$log" || rc=1
	# A test file whose package does not load stops without a failed test
	# (tcllib's "testing" prints SETUP Error and returns); one that raises an
	# error at its top level is only listed by all.tcl ("Test file error").
	if grep -q '^SETUP Error' "$log"; then
		printf '%s %s packages: a test file could not load its package, see %s\n' "${0##*/}" "$label" "$log"
		rc=1
	fi
	if grep -q '^Test file error' "$log"; then
		printf '%s %s packages: a test file ended with an error, see %s\n' "${0##*/}" "$label" "$log"
		rc=1
	fi
	return "$rc"
}

main "$@"
