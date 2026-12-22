# shellcheck shell=bash
# Locations for tools/*.sh. Sourced first, right after the bash version check;
# sets, all absolute:
#   mtcl      the build kit (this file's ../..): config/, modules/, sdk/, tools/
#   tcl_src   the Tcl tree the kit belongs to ($mtcl/..)
#   broot     where build-<profile>-<target>/ go: $MTCL_BUILD_ROOT, default $mtcl
#   tcllib    a tcllib checkout: $MTCL_TCLLIB, default <tcl_src>/../tcllib; it
#             may not exist, it is only needed for tcllib packages and modules
#   CONFIG_PATH  directories searched for profiles and targets: those of
#             $MTCL_CONFIG_PATH (':'-separated), then $mtcl/config
#   USER_MODULE_PATH  directories from $MTCL_MODULE_PATH (C only)
#   PACKAGE_PATH  MTCL_PACKAGE_PATH followed by profile roots
#   MODULE_PATH   C lookup order, rebuilt when a profile is loaded
# and the functions config_file, target_file and need_tcllib.

mtcl=$(cd -- "${BASH_SOURCE[0]%/*}/../.." && pwd)
tcl_src=${mtcl%/*}
broot=${MTCL_BUILD_ROOT:-$mtcl}
[[ $broot == /* ]] || broot=$PWD/$broot
tcllib=${MTCL_TCLLIB:-$tcl_src/../tcllib}
[[ $tcllib == /* ]] || tcllib=$PWD/$tcllib
[[ -d $tcllib ]] && tcllib=$(cd -- "$tcllib" && pwd)
readonly mtcl tcl_src broot
readonly default_tcllib=$tcllib

# paths_split <list> <array-name>: the ':'-separated directories of <list>,
# empty entries left out, relative ones made absolute against $PWD.
paths_split() {
	local -n ps_out_=$2
	local -a ps_dirs_=()
	local ps_d_
	IFS=: read -ra ps_dirs_ <<<"$1"
	for ps_d_ in "${ps_dirs_[@]}"; do
		[[ -n $ps_d_ ]] || continue
		[[ $ps_d_ == /* ]] || ps_d_=$PWD/$ps_d_
		ps_out_+=("${ps_d_%/}")
	done
}
CONFIG_PATH=() USER_MODULE_PATH=()
paths_split "${MTCL_CONFIG_PATH-}" CONFIG_PATH
CONFIG_PATH+=("$mtcl/config")
paths_split "${MTCL_MODULE_PATH-}" USER_MODULE_PATH
USER_PACKAGE_PATH=()
paths_split "${MTCL_PACKAGE_PATH-}" USER_PACKAGE_PATH
readonly CONFIG_PATH USER_MODULE_PATH USER_PACKAGE_PATH

# Rebuild from defaults for each top-level profile, including when a tool
# loads several profiles in one process. Profile roots are one per line.
source_paths() {
	local package_root
	tcllib=$default_tcllib
	if [[ -z ${MTCL_TCLLIB-} && -n ${1-} ]]; then
		tcllib=$1
		if [[ -d $tcllib ]]; then tcllib=$(cd -- "$tcllib" && pwd); fi
	fi
	PACKAGE_PATH=("${USER_PACKAGE_PATH[@]}")
	while IFS= read -r package_root; do
		[[ -z $package_root ]] || PACKAGE_PATH+=("$package_root")
	done <<<"${2-}"
	MODULE_PATH=("${USER_MODULE_PATH[@]}" "${PACKAGE_PATH[@]}" "$mtcl/modules")
	if [[ -d $tcllib/slim ]]; then MODULE_PATH+=("$tcllib/slim"); fi
}
source_paths

# config_file <profile> [<from>]: the profile's file in REPLY, the first
# <profile>.conf in CONFIG_PATH. When <from> (the file that names the
# profile as its base) is itself a <profile>.conf, only the directories after
# its own are searched, so that a user's profile can start from the one of
# the same name further down, the built-in one last. Returns 1 if there is
# none, with REPLY the file looked for (the kit's, or <from> itself).
config_file() {
	local d after=
	[[ ${2-} != "" && ${2##*/} == "$1.conf" ]] && after=${2%/*}
	for d in "${CONFIG_PATH[@]}"; do
		if [[ -n $after ]]; then
			[[ $d -ef $after ]] && after=
			continue
		fi
		REPLY=$d/$1.conf
		[[ -f $REPLY ]] && return 0
	done
	if [[ ${2-} != "" && ${2##*/} == "$1.conf" ]]; then REPLY=$2; else REPLY=$mtcl/config/$1.conf; fi
	return 1
}

# target_file <target>: the target's file in REPLY, the first
# targets/<target>.conf in CONFIG_PATH; returns 1 if there is none.
target_file() {
	local d
	for d in "${CONFIG_PATH[@]}"; do
		REPLY=$d/targets/$1.conf
		[[ -f $REPLY ]] && return 0
	done
	return 1
}

# need_tcllib <what>: true if there is a tcllib checkout; else returns 1 with
# a message on stderr that names <what>.
need_tcllib() {
	[[ -d $tcllib/modules ]] && return 0
	printf '%s needs tcllib: no tcllib at %s (set MTCL_TCLLIB)\n' "$1" "$tcllib" >&2
	return 1
}
