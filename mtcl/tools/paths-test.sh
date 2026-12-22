#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Checks the lookup of profiles and modules (tools/lib/paths.sh, conf.sh,
# modules.sh) without building: MTCL_CONFIG_PATH, MTCL_MODULE_PATH, a user
# profile that shadows a built-in one, paths with a space, and MTCL_TCLLIB
# pointing nowhere. Fixtures in tools/tests/paths/. Prints "ok <case>" or
# "FAIL <case>: <why>"; exit status 1 if a case fails.

here=$(cd -- "${BASH_SOURCE[0]%/*}" && pwd)
readonly fixtures=$here/tests/paths
fails=0

# check <case> <function>: run the function in a subshell with a fresh
# paths.sh, so each case sees only its own environment.
check() {
	local name=$1 out rc=0
	out=$( (
		# shellcheck source=tools/lib/paths.sh
		. "$here/lib/paths.sh"
		# shellcheck source=tools/lib/conf.sh
		. "$here/lib/conf.sh"
		# shellcheck source=tools/lib/modules.sh
		. "$here/lib/modules.sh"
		"$2"
	) 2>&1) || rc=$?
	if (( rc == 0 )); then
		printf 'ok %s\n' "$name"
	else
		printf 'FAIL %s: %s\n' "$name" "${out:-exit status $rc}"
		fails=$(( fails + 1 ))
	fi
}

has_word() { [[ " $1 " == *" $2 "* ]]; }

case_readonly_root() {
	readonly root=/caller
	local -A p=()
	read_conf <(echo "package_path = /packages") p || return 1
	source_paths "" "${p[package_path]}" || return 1
	[[ ${PACKAGE_PATH[-1]} == /packages ]]
}
check readonly-root case_readonly_root

case_config_path() {
	local -A p=()
	load_profile my-dev p || return 1
	has_word "${p[modules]-}" hello:static || { echo "modules lacks hello:static: ${p[modules]-}"; return 1; }
	has_word "${p[modules]-}" msgcat:static || { echo "modules lacks msgcat:static: ${p[modules]-}"; return 1; }
}

case_shadow_base() {
	local -A p=() b=()
	config_file embedded-slim
	[[ $REPLY == "$cfgdir/embedded-slim.conf" ]] || { echo "embedded-slim is $REPLY, not the user's"; return 1; }
	load_profile embedded-slim p || return 1
	[[ ${p[strip]-} == history ]] || { echo "strip is '${p[strip]-}'"; return 1; }
	read_conf "$mtcl/config/embedded-slim.conf" b
	[[ ${p[modules]-} == "${b[modules]}" ]] || { echo "modules are '${p[modules]-}'"; return 1; }
}

case_module_path() {
	local d
	module_dir hello2 d || { echo "no module hello2"; return 1; }
	[[ $d == "$moddir/hello2" ]] || { echo "hello2 in $d"; return 1; }
	module_dir hello d || { echo "no module hello"; return 1; }
	[[ $d == "$mtcl/modules/hello" ]] || { echo "hello in $d"; return 1; }
}

case_no_tcllib() {
	local d msg
	for d in "${MODULE_PATH[@]}"; do
		[[ $d != */slim ]] || { echo "MODULE_PATH has $d"; return 1; }
	done
	if msg=$(need_tcllib packages 2>&1); then
		echo "need_tcllib returned 0"; return 1
	fi
	[[ $msg == *MTCL_TCLLIB* ]] || { echo "message: $msg"; return 1; }
}

# Two directories that both shadow embedded-slim, each starting from the
# one below it: shadow, then shadow2, then the built-in profile.
case_two_shadows() {
	local -A p=() b=()
	load_profile embedded-slim p || return 1
	[[ ${p[strip]-} == history ]] || { echo "strip is '${p[strip]-}'"; return 1; }
	[[ ${p[zip_format]-} == stored ]] || { echo "zip_format is '${p[zip_format]-}'"; return 1; }
	read_conf "$mtcl/config/embedded-slim.conf" b
	[[ ${p[modules]-} == "${b[modules]}" ]] || { echo "modules are '${p[modules]-}'"; return 1; }
}

# A tcllib checkout without slim/ (upstream tcllib, or the fork's main):
# the hint for an unknown module says so instead of "no tcllib".
case_slim_hint() {
	local -A c=([modules]=hashes:static) m=()
	local msg
	msg=$(modules_parse c m 2>&1) && { echo "modules_parse succeeded"; return 1; }
	[[ $msg == *"no slim/ in $tcllib"* ]] || { echo "message: $msg"; return 1; }
}

case_sources() {
	local -A p=() next=()
	local initial=$tcllib
	local d
	load_profile extra p || return 1
	[[ $tcllib == "${MTCL_TCLLIB:-$space/packages/tcllib}" ]] || return 1
	[[ ${PACKAGE_PATH[*]-} == "${MTCL_PACKAGE_PATH:+$MTCL_PACKAGE_PATH }$space/cfg/../mods $space/shadow/extra" ]] || return 1
	module_dir hello2 d || return 1
	[[ $d == "${MTCL_PACKAGE_PATH:-$space/cfg/../mods}/hello2" ]] || return 1
	load_profile baseline next || return 1
	[[ ${PACKAGE_PATH[*]} == "${MTCL_PACKAGE_PATH-}" && $tcllib == "$initial" ]]
}

cfgdir=$fixtures/cfg moddir=$fixtures/mods
MTCL_CONFIG_PATH=$cfgdir check config-path case_config_path
cfgdir=$fixtures/shadow
MTCL_CONFIG_PATH=$cfgdir check shadow-base case_shadow_base
MTCL_CONFIG_PATH=$fixtures/shadow:$fixtures/shadow2 check two-shadows case_two_shadows
MTCL_MODULE_PATH=$moddir check module-path case_module_path

# The same with the fixtures in a directory whose name has a space, inside
# the build root (MTCL_BUILD_ROOT, default the kit), removed afterwards.
space="${MTCL_BUILD_ROOT:-$here/..}/build-paths-test/with space"
rm -rf -- "${space%/*}"
mkdir -p -- "$space"
cp -R -- "$fixtures/." "$space/"
cfgdir=$space/cfg moddir=$space/mods
space_case() { case_config_path && case_module_path; }
MTCL_CONFIG_PATH=$cfgdir MTCL_MODULE_PATH=$moddir check space space_case
mkdir -p "$space/packages/tcllib"
printf 'tcllib = ../packages/tcllib\npackage_path = ../mods\n' >"$space/cfg/parent.conf"
printf 'base = parent\npackage_path += extra\n' >"$space/shadow/extra.conf"
MTCL_CONFIG_PATH="$space/cfg:$space/shadow" MTCL_TCLLIB= MTCL_PACKAGE_PATH= check sources case_sources
MTCL_CONFIG_PATH="$space/cfg:$space/shadow" MTCL_TCLLIB=/missing MTCL_PACKAGE_PATH="$moddir" check overrides case_sources
rm -rf -- "${space%/*}"

MTCL_TCLLIB=/nonexistent check no-tcllib case_no_tcllib
noslim=${MTCL_BUILD_ROOT:-$here/..}/build-paths-test/tcllib-noslim
mkdir -p -- "$noslim/modules"
MTCL_TCLLIB=$noslim check slim-hint case_slim_hint

# A build directory or Tcl tree whose path has a space: build.sh stops
# before configure with a message that says so.
case_space_build() {
	local out rc=0
	out=$(MTCL_BUILD_ROOT="$space" "$here/build.sh" -p embedded-slim -t host 2>&1) || rc=$?
	(( rc != 0 )) || { echo "build.sh succeeded"; return 1; }
	[[ $out == *'a path with a space'* ]] || { echo "message: $out"; return 1; }
	[[ ! -e $space/build-embedded-slim-host ]] || { echo "build dir created"; return 1; }
}
mkdir -p -- "$space"
check space-build case_space_build

# A selected module whose directory has a space: refused before configure
# too, since make splits the paths of modules.mk at spaces.
case_space_module() {
	local out rc=0 root=${MTCL_BUILD_ROOT:-$here/..}/build-paths-test/nospace
	out=$(MTCL_BUILD_ROOT=$root MTCL_CONFIG_PATH=$fixtures/cfg MTCL_MODULE_PATH="$space/mods" \
		"$here/build.sh" -p my-dev2 -t host 2>&1) || rc=$?
	(( rc != 0 )) || { echo "build.sh succeeded"; return 1; }
	[[ $out == *'a path with a space'* && $out == *hello2* ]] || { echo "message: $out"; return 1; }
	[[ ! -e $root/build-my-dev2-host ]] || { echo "build dir created"; return 1; }
}
cp -R -- "$fixtures/." "$space/"
check space-module case_space_module
rm -rf -- "${space%/*}"

(( fails == 0 ))
