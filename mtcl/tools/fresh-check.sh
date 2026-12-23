#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Runs the quickstart of the fork's README.md in fresh clones, as a new user
# would: the commands are taken from the code blocks of README.md (section
# "Quickstart") and of the kit's README.md (section "Your own modules and
# profiles"), with only the clone URLs replaced by <tcl-repo> and <tcllib-repo>. Then builds embedded-hashes (a
# module from tcllib's slim/) and embedded-tcllib (tcllib packages), and
# with the tcllib clone moved away checks that distro and embedded-slim
# still build (in a new build root) and that embedded-tcllib stops with a
# message naming MTCL_TCLLIB. Prints "ok <step>" or "FAIL <step>" and keeps
# a log per step in <dir>; exit status 1 if a step fails. Takes long: every
# profile is built from scratch and the test suite runs once.
#
# Usage: tools/fresh-check.sh [-b tcl-branch[,tcllib-branch]] <tcl-repo> <tcllib-repo> <dir>
#   <dir> must not exist yet; -b clones other branches than mtcl.

die() { printf '%s: %s\n' "${0##*/}" "$*" >&2; exit 2; }

here=$(cd -- "${BASH_SOURCE[0]%/*}" && pwd)
tclbranch=mtcl tcllibbranch=mtcl
if [[ ${1-} == -b ]]; then
	tclbranch=${2%%,*}; tcllibbranch=${2#*,}
	shift 2
fi
(( $# == 3 )) || die "usage: ${0##*/} [-b tcl-branch[,tcllib-branch]] <tcl-repo> <tcllib-repo> <dir>"
tclrepo=$1 tcllibrepo=$2 dir=$3
[[ ! -e $dir ]] || die "$dir exists"
[[ $dir != *[[:space:]]* ]] || die "no spaces in <dir>: Tcl cannot be built there"
mkdir -p -- "$dir"
dir=$(cd -- "$dir" && pwd)
readme=$here/../../README.md kitreadme=$here/../README.md
fails=0

step() {
	local name=$1 rc=0
	shift
	"$@" >"$dir/$name.log" 2>&1 || rc=$?
	if (( rc == 0 )); then
		printf 'ok %s\n' "$name"
	else
		printf 'FAIL %s (log %s)\n' "$name" "$dir/$name.log"
		fails=$(( fails + 1 ))
	fi
	return "$rc"
}

# block <file> <heading> <end>: the indented code lines of <file> from the line
# <heading> to the first line that starts with <end>.
block() {
	awk -v h="$2" -v e="$3" '
		$0 == h { on = 1; next }
		on && index($0, e) == 1 { exit }
		on && /^    / { print substr($0, 5) }' "$1"
}

# A clean environment: none of the kit's settings from the caller.
unset MTCL_BUILD_ROOT MTCL_TCLLIB MTCL_CONFIG_PATH MTCL_MODULE_PATH MTCL_PACKAGE_PATH

quick=$(block "$readme" '## Quickstart' '## Make your own profile')
own=$(block "$kitreadme" '## Your own modules and profiles' '(On macOS')
[[ $quick == *'git clone'* && $own == *'tools/run.sh -p my-dev'* ]] || die "the README's quickstart blocks were not found"
quick=${quick//'-b mtcl https://github.com/bef/mtcl '/"-b $tclbranch $tclrepo "}
quick=${quick//'-b mtcl https://github.com/bef/tcllib '/"-b $tcllibbranch $tcllibrepo "}
[[ $quick != *github.com* ]] || die "a clone line of the README did not match"
# The README runs "a Tcl script of yours": one that says ok.
quick=${quick/$'\n'cd tcl\/mtcl$'\n'/$'\n'cd tcl/mtcl$'\n'echo "puts ok" >script.tcl$'\n'}
printf '%s\n' "$quick" >"$dir/quickstart.sh"
printf '%s\n' "$own" >"$dir/own.sh"

quickstart() {
	(cd -- "$dir" && bash -ex quickstart.sh)
	grep -qx ok "$dir/quickstart.log" || { echo 'script.tcl did not print ok'; return 1; }
	grep -Eq '^test.sh embedded-slim/host: .*Failed[[:space:]]+0$' "$dir/quickstart.log" || { echo 'the test suite failed'; return 1; }
	[[ -x $dir/tcl/mtcl/build-stage/usr/local/bin/tclsh9.1 ]] || { echo 'no staged tclsh9.1'; return 1; }
}
step quickstart quickstart || exit 1

kit=$dir/tcl/mtcl
step embedded-hashes "$kit/tools/build.sh" -p embedded-hashes
step embedded-tcllib "$kit/tools/build.sh" -p embedded-tcllib

own_module() {
	(cd -- "$kit" && bash -ex "$dir/own.sh")
	grep -qx 'Greet, world!' "$dir/own-module.log" || { echo 'greet::greet did not answer'; return 1; }
	[[ ! -e $kit/modules/greet && -d $dir/own/modules/greet ]] || { echo 'greet is not outside the clone'; return 1; }
}
step own-module own_module

no_tcllib() {
	local out rc=0
	mv -- "$dir/tcllib" "$dir/tcllib.away"
	MTCL_BUILD_ROOT=$dir/notcllib "$kit/tools/build.sh" -p distro || rc=1
	MTCL_BUILD_ROOT=$dir/notcllib "$kit/tools/build.sh" -p embedded-slim || rc=1
	out=$(MTCL_BUILD_ROOT=$dir/notcllib "$kit/tools/build.sh" -p embedded-tcllib 2>&1) && { echo 'embedded-tcllib built without tcllib'; rc=1; }
	printf '%s\n' "$out"
	[[ $out == *MTCL_TCLLIB* ]] || { echo 'no MTCL_TCLLIB in the message'; rc=1; }
	mv -- "$dir/tcllib.away" "$dir/tcllib"
	return "$rc"
}
step no-tcllib no_tcllib

(( fails == 0 ))
