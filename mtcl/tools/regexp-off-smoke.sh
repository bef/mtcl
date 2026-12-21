#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Smoke test for a build with the module regexp "off" (modules/regexp): the
# Tcl test suite needs regular expressions (tcltest), so this checks with
# tclsh alone that what must work without the regex engine still works
# (startup, msgcat, clock, .tm packages through tm.tcl, safe interpreters,
# patterns the bytecode compiler turns into glob patterns), and that
# everything that needs the engine fails with the [package require] error.
# Runs through qemu-user on cross targets, like tools/run.sh.

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"
# shellcheck source=tools/lib/conf.sh
. "$mtcl/tools/lib/conf.sh"
# shellcheck source=tools/lib/modules.sh
. "$mtcl/tools/lib/modules.sh"

# The checks, as a Tcl script read from stdin. Each check runs a script at
# global level and compares its result (or "error: <message>") with the
# expected one.
read -r -d '' checks <<'EOF' || true
set fails 0
proc check {name script expected} {
    global fails
    if {[catch {uplevel #0 $script} result]} {
	set result "error: $result"
    }
    if {$result eq $expected} {
	puts "ok    $name"
    } else {
	puts "FAIL  $name\n      got:      $result\n      expected: $expected"
	incr fails
    }
}
set unfound "error: can't find package tcl::regexp"

check startup {expr {[info patchlevel] ne ""}} 1
check {package not there} {package require tcl::regexp} $unfound
check {unknown command} {catch {nosuchcommand} msg; set msg} \
    {invalid command name "nosuchcommand"}

check regexp {regexp {a+b} xaab} $unfound
check {regexp, pattern in a variable} {set re {(\d+)}; regexp $re a12} $unfound
check regsub {regsub -all {o+} foo 0} $unfound
check {lsearch -regexp} {lsearch -regexp {a b} {^b+$}} $unfound
check {switch -regexp, pattern in a variable} {
    set re {^a.c$}
    switch -regexp -- abc $re {expr 1} default {expr 0}
} $unfound
check {array names -regexp} {
    array set A {x1 1 y2 2}
    array names A -regexp {^x[0-9]+$}
} $unfound

check {glob-compiled patterns} {
    proc globbed {s} {
	list [regexp {^abc} $s] [regexp {xyz} $s] \
	    [switch -regexp -- $s {^ab {expr 1} default {expr 0}}]
    }
    globbed abcxyz
} {1 1 1}

check msgcat {expr {[package require msgcat] ne ""}} 1
check {clock format} {clock format 0 -gmt 1 -format %Y-%m-%d} 1970-01-01
check {clock scan} {clock scan 1970-01-02 -gmt 1 -format %Y-%m-%d} 86400

# The word helpers (module word, if the profile has it) scan without regular
# expressions for the default word characters.
set haveWord [expr {![catch {package require tcl::word}]}]
check {word, default characters} {
    expr {!$haveWord || [list [tcl_wordBreakAfter "ab cd" 0] \
	    [tcl_startOfPreviousWord "ab cd" 4]] eq {2 3}}
} 1
check {word, other characters} {
    expr {!$haveWord || ([catch {
	set ::tcl_wordchars {\S}
	tcl_wordBreakAfter "a b" 0
    } msg] && [string match *tcl::regexp* $msg])}
} 1

check {.tm package} {
    set tmdir [file tempdir]
    set f [open [file join $tmdir smoketm-1.0.tm] w]
    puts $f {package provide smoketm 1.0; proc smoketm {} {return found}}
    close $f
    tcl::tm::path add $tmdir
    try {
	list [package require smoketm] [smoketm]
    } finally {
	file delete -force $tmdir
    }
} {1.0 found}

check {safe interpreter} {
    set safe [interp create -safe]
    interp eval $safe {expr {1 + 1}}
} 2
check {regexp in a safe interpreter} {interp eval $safe {regexp a+ aa}} $unfound

exit [expr {$fails > 0}]
EOF
readonly checks

usage() {
	printf 'Usage: %s -p profile [-t target]\n' "${0##*/}"
}

main() {
	local opt profile='' target=host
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
	[[ -n $profile ]] || { usage >&2; exit 2; }

	# shellcheck disable=SC2034 # filled and read through namerefs
	local -A tgt=()
	load_target "$target" tgt || exit 1
	local bdir=$broot/build-$profile-$target
	local tclsh=$bdir/tclsh
	[[ -x $tclsh ]] || { printf '%s: no %s; run tools/build.sh -p %s -t %s first\n' "${0##*/}" "$tclsh" "$profile" "$target" >&2; exit 1; }
	[[ -e $bdir/pkgs/regexp ]] && { printf '%s: %s has regexp as a shared module, not off\n' "${0##*/}" "$bdir" >&2; exit 1; }
	local -a run=()
	target_runner tgt run
	# Other shared modules (exec, ...) are found through pkgs/.
	local -a menv=()
	module_env "$bdir" menv
	env -u TCL_LIBRARY "${menv[@]}" "${run[@]}" "$tclsh" <<<"$checks"
}

main "$@"
