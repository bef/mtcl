# shellcheck shell=bash disable=SC2154,SC2016 # make syntax in single quotes; paths come from lib/paths.sh
# Module generator, shared by tools/build.sh, tools/test.sh and the tools
# that run a build's tclsh (module_env). Sourced, not run; the sourcing
# script has checked the bash version, sourced tools/lib/paths.sh and
# tools/lib/conf.sh.
#
# A profile selects modules with "modules = <name>:<mode> ...": modes are
# script (default: the script library as before), static (linked into tclsh
# and tcltest), shared (a loadable library in build-*/pkgs/) and off. Each
# module lives in a directory <name>/ with a module.conf (see modules/hello),
# in one of the directories of MODULE_PATH: those of $MTCL_MODULE_PATH, the
# kit's modules/, then <tcllib>/slim/ (the slim tcllib packages, in the
# tcllib fork) if there is one; the first one wins.

readonly MODULE_MODES='script static shared off'
MODULE_PATH=("${USER_MODULE_PATH[@]}" "$mtcl/modules")
[[ -d $tcllib/slim ]] && MODULE_PATH+=("$tcllib/slim")

# module_dir <name> <out-name>: the directory of module <name>; returns 1
# if no directory of MODULE_PATH has one.
module_dir() {
	local -n md_out_=$2
	local md_dir_
	for md_dir_ in "${MODULE_PATH[@]}"; do
		if [[ -f $md_dir_/$1/module.conf ]]; then
			# shellcheck disable=SC2034 # md_out_ is a nameref to the caller's variable
			md_out_=$md_dir_/$1
			return 0
		fi
	done
	return 1
}

# modules_parse <cfg-name> <out-name>: the profile's "modules" key as an
# associative array name -> mode; a later entry for the same name wins.
# Returns 1 with a message on an unknown module or mode.
modules_parse() {
	local -n mcfg_=$1
	local -n mout_=$2
	local entry name mode dir
	local -a entries=()
	read -ra entries <<<"${mcfg_[modules]-}"
	for entry in "${entries[@]}"; do
		name=${entry%%:*}; mode=${entry#*:}
		[[ $entry == *:* && $name == +([a-z0-9_]) ]] || { printf 'bad modules entry: %s (want name:mode)\n' "$entry" >&2; return 1; }
		[[ " $MODULE_MODES " == *" $mode "* ]] || { printf 'bad mode for module %s: %s (%s)\n' "$name" "$mode" "$MODULE_MODES" >&2; return 1; }
		if ! module_dir "$name" dir; then
			printf 'unknown module: %s (no %s/module.conf in %s)\n' "$name" "$name" "${MODULE_PATH[*]}" >&2
			if [[ ! -d $tcllib ]]; then
				printf '(tcllib/slim not searched: no tcllib at %s; set MTCL_TCLLIB)\n' "$tcllib" >&2
			elif [[ ! -d $tcllib/slim ]]; then
				printf '(tcllib/slim not searched: no slim/ in %s, which the tcllib fork has on branch mtcl; set MTCL_TCLLIB)\n' "$tcllib" >&2
			fi
			return 1
		fi
		# shellcheck disable=SC2034 # mout_ is a nameref to the caller's array
		mout_["$name"]=$mode
	done
}

# module_conf <name> <out-name>: read <name>/module.conf from MODULE_PATH,
# check the required keys and "provides", and add the key "dir", the
# module's directory.
module_conf() {
	local -n mc_=$2
	local key dir
	local -a prov=()
	module_dir "$1" dir || { printf 'unknown module: %s\n' "$1" >&2; return 1; }
	read_conf "$dir/module.conf" mc_
	mc_[dir]=$dir
	for key in package version prefix sources; do
		[[ -n ${mc_[$key]-} ]] || { printf '%s/module.conf: %s missing\n' "$dir" "$key" >&2; return 1; }
	done
	# provides: further packages of the same library, "package version
	# prefix" triples, all of plain characters.
	read -ra prov <<<"${mc_[provides]-}"
	(( ${#prov[@]} % 3 == 0 )) || { printf '%s/module.conf: provides needs package version prefix triples\n' "$dir" >&2; return 1; }
	[[ "${prov[*]}" == *([A-Za-z0-9_:. ]) ]] || { printf '%s/module.conf: provides has a character the generated files cannot take\n' "$dir" >&2; return 1; }
}

# module_packages <conf-name> <out-array-name>: the packages of a module as
# "package version prefix" triples: its own, then those of "provides".
module_packages() {
	local -n mp_conf_=$1
	local -n mp_out_=$2
	local -a prov=()
	read -ra prov <<<"${mp_conf_[provides]-}"
	# shellcheck disable=SC2034 # mp_out_ is a nameref to the caller's array
	mp_out_=("${mp_conf_[package]}" "${mp_conf_[version]}" "${mp_conf_[prefix]}" "${prov[@]}")
}

# modules_groups <modules-name> <out-array-name> <mode-pattern>: the zip
# groups replaced by the modules whose mode matches the extglob pattern
# (their "replaces", a list), plus the off_groups of those that are off.
modules_groups() {
	local -n mg_mods_=$1
	local -n mg_out_=$2
	local name
	local -a off=() repl=()
	for name in "${!mg_mods_[@]}"; do
		# shellcheck disable=SC2053 # the pattern is meant to match
		[[ ${mg_mods_[$name]} == $3 ]] || continue
		local -A mconf=()
		module_conf "$name" mconf || return 1
		read -ra repl <<<"${mconf[replaces]-}"
		mg_out_+=("${repl[@]}")
		if [[ ${mg_mods_[$name]} == off ]]; then
			read -ra off <<<"${mconf[off_groups]-}"
			mg_out_+=("${off[@]}")
		fi
		unset mconf
	done
	return 0
}

# modules_stubdirs <modules-name> <out-array-name>: the stubs/ directories of
# the modules that are static or shared. A module's stubs/ holds files that
# take the place of files of the script library it replaces, at the same
# path relative to library/ (subdirectories included), e.g. a one-line
# readfile.tcl that loads the module: tools/build.sh packs them into the zip
# over the library, tools/install.sh installs them over the library's files.
modules_stubdirs() {
	local -n msd_mods_=$1
	local -n msd_out_=$2
	local name dir
	for name in $(printf '%s\n' "${!msd_mods_[@]}" | sort); do
		[[ ${msd_mods_[$name]} == @(static|shared) ]] || continue
		module_dir "$name" dir || return 1
		[[ -d $dir/stubs ]] && msd_out_+=("$dir/stubs")
	done
	return 0
}

# modules_keep <modules-name> <out-array-name>: the paths (relative to
# library/) that the static and shared modules list in "keep": files of a
# replaced zip group that the module still needs as data. tools/build.sh
# copies them into the stub overlay, unless the profile's own zip_exclude
# takes their group out of the zip; tools/install.sh keeps them in an
# installed library, where Tcl's make install may have put them in a
# different form (a .tm file) than the module replaces.
modules_keep() {
	local -n mk_mods_=$1
	local -n mk_out_=$2
	local name
	local -a mk_keep_=()
	for name in $(printf '%s\n' "${!mk_mods_[@]}" | sort); do
		[[ ${mk_mods_[$name]} == @(static|shared) ]] || continue
		local -A mconf=()
		module_conf "$name" mconf || return 1
		read -ra mk_keep_ <<<"${mconf[keep]-}"
		mk_out_+=("${mk_keep_[@]}")
		unset mconf
	done
	return 0
}

# module_check_core <name> <conf-name>: a core module (core_cflags) must
# check the core's build ID in its init (Tclslim_CoreInit, sdk/tclslimcore.h);
# its own sources (those in its directory) must call it.
module_check_core() {
	local -n mck_conf_=$2
	local src
	local -a srcs=() own=()
	read -ra srcs <<<"${mck_conf_[sources]} ${mck_conf_[shared_sources]-}"
	for src in "${srcs[@]}"; do
		[[ $src == */* ]] || own+=("${mck_conf_[dir]}/$src")
	done
	(( ${#own[@]} )) && grep -q -F -- Tclslim_CoreInit "${own[@]}" && return 0
	printf 'modules/%s: a core module must call Tclslim_CoreInit in its init, see sdk/README.md\n' "$1" >&2
	return 1
}

# modules_core_cflags <modules-name>: the core_cflags of every module that
# is not "script" (for an "off" module its off_cflags instead, if it has
# them), in REPLY.
modules_core_cflags() {
	local -n mcc_mods_=$1
	local name
	REPLY=
	for name in $(printf '%s\n' "${!mcc_mods_[@]}" | sort); do
		[[ ${mcc_mods_[$name]} == script ]] && continue
		local -A mconf=()
		module_conf "$name" mconf || return 1
		if [[ ${mcc_mods_[$name]} == off && -n ${mconf[off_cflags]-} ]]; then
			REPLY+=" ${mconf[off_cflags]}"
		elif [[ -n ${mconf[core_cflags]-} ]]; then
			REPLY+=" ${mconf[core_cflags]}"
			[[ ${mcc_mods_[$name]} == off ]] || module_check_core "$name" mconf || return 1
		fi
		unset mconf
	done
	REPLY=${REPLY# }
}

# modules_have_core <modules-name>: true if a module with core_cflags is
# not "script".
modules_have_core() {
	local -n mhc_mods_=$1
	local name
	for name in "${!mhc_mods_[@]}"; do
		[[ ${mhc_mods_[$name]} == script ]] && continue
		local -A mconf=()
		module_conf "$name" mconf || return 1
		[[ -n ${mconf[core_cflags]-} ]] && return 0
		unset mconf
	done
	return 1
}

# modules_stamp <modules-name>: one line that changes whenever the module
# selection or a selected module's configuration changes (in REPLY).
modules_stamp() {
	local -n ms_mods_=$1
	local name
	REPLY=
	for name in $(printf '%s\n' "${!ms_mods_[@]}" | sort); do
		local -A mconf=()
		module_conf "$name" mconf || return 1
		REPLY+="$name:${ms_mods_[$name]}:${mconf[package]}:${mconf[version]}:${mconf[prefix]}:${mconf[sources]}:${mconf[shared_sources]-}"
		REPLY+=":${mconf[cflags]-}:${mconf[core_cflags]-}:${mconf[core_make]-}:${mconf[stubs]-}:${mconf[shared_cflags]-}:${mconf[off_groups]-}:${mconf[off_cflags]-}"
		# Only when set, so that the stamps of other modules stay as they were.
		[[ -n ${mconf[provides]-} ]] && REPLY+=":${mconf[provides]}"
		[[ -n ${mconf[keep]-} ]] && REPLY+=":keep=${mconf[keep]}"
		[[ ${mconf[dir]} == "$mtcl/modules/$name" ]] || REPLY+=":${mconf[dir]}"
		REPLY+=";"
		unset mconf
	done
}

# modules_core_stamp <mods-name>: the part of the selection that the core is
# built from, for the build ID (in REPLY): per module with core_cflags its
# mode and core_make. Its core_cflags/off_cflags are in the core's CFLAGS
# already; its own sources and flags are not the core's, so a fix to a
# module keeps the ID.
modules_core_stamp() {
	local -n mcs_mods_=$1
	local name
	REPLY=
	for name in $(printf '%s\n' "${!mcs_mods_[@]}" | sort); do
		local -A mconf=()
		module_conf "$name" mconf || return 1
		[[ -n ${mconf[core_cflags]-} ]] && REPLY+="$name:${mcs_mods_[$name]}:${mconf[core_make]-};"
		unset mconf
	done
}

# module_env <bdir> <array-name>: for running a tclsh of the build tree,
# append to the array the environment that finds its shared modules in
# <bdir>/pkgs/: TCLLIBPATH for the package scan and TCL_CORE_MODULE_DIR for
# the core modules (TclRegisterCoreModules), when pkgs/ exists; without it,
# TCL_CORE_MODULE_DIR empty (the core treats that as unset), so that the
# caller's value, which may name another build's modules, is not passed
# through; and always TCL_PKGMAP_PATH for the map fragments of the other
# shared modules (pkgs/pkgmap.d, written by modules_build_shared), so that a
# build tree never reads the fragments of an installed tree (the reader
# skips a directory that does not exist).
module_env() {
	local -n me_out_=$2
	me_out_+=("TCL_PKGMAP_PATH=$1/pkgs/pkgmap.d")
	if [[ -d $1/pkgs ]]; then
		me_out_+=("TCLLIBPATH=$1/pkgs" "TCL_CORE_MODULE_DIR=$1/pkgs")
	else
		me_out_+=("TCL_CORE_MODULE_DIR=")
	fi
}

# write_if_changed <file> <content>: keeps the timestamp of an unchanged
# file, so make doesn't rebuild what depends on it.
write_if_changed() {
	if [[ -f $1 && $(<"$1") == "$2" ]]; then return 0; fi
	printf '%s\n' "$2" >"$1"
}

# modules_generate <bdir> <modules-name>: write <bdir>/tclCoreModules.h
# (the core modules, static and shared, for tclPkg.c and tclPkgConfig.c),
# <bdir>/modules/ for the static modules (modules.mk, tclModules.c) and for
# the core_make lines of every module that is not "script" (modules.mk), and
# remove what an earlier selection left behind.
modules_generate() {
	local bdir=$1 gen=$1/modules name src obj
	local -n mgen_mods_=$2
	local -a static=() objs=() rules=() decls=() regs=() coremk=() table=() names=()
	mkdir -p -- "$gen"
	for name in $(printf '%s\n' "${!mgen_mods_[@]}" | sort); do
		[[ ${mgen_mods_[$name]} == static ]] && static+=("$name")
		[[ ${mgen_mods_[$name]} == script ]] && continue
		local -A mconf=()
		module_conf "$name" mconf || return 1
		[[ -n ${mconf[core_make]-} ]] && coremk+=("# $name" "${mconf[core_make]}")
		# A core module that is built (not off): package, version, prefix,
		# directory and file name, static or not.
		if [[ -n ${mconf[core_cflags]-} && ${mgen_mods_[$name]} == @(static|shared) ]]; then
			[[ "${mconf[package]} ${mconf[version]} ${mconf[prefix]}" == +([A-Za-z0-9_:. ]) ]] \
				|| { printf 'modules/%s/module.conf: package, version or prefix has a character tclCoreModules.h cannot take\n' "$name" >&2; return 1; }
			local isstatic=0
			[[ ${mgen_mods_[$name]} == static ]] && isstatic=1
			table+=("    {\"${mconf[package]}\", \"${mconf[version]}\", \"${mconf[prefix]}\", \"$name\", $isstatic}, \\")
			names+=("${mconf[package]}")
		fi
		unset mconf
	done
	local h
	h=$(printf '%s\n' \
		'/* Generated by tools/build.sh (tools/lib/modules.sh). Do not edit. */' \
		'/* The core modules of this build: {package, version, prefix, name, isStatic}. */' \
		"#define TCL_CORE_MODULE_TABLE \\" \
		"${table[@]}" \
		'    /* end */' \
		"#define TCL_CORE_MODULE_NAMES \"${names[*]}\"")
	write_if_changed "$bdir/tclCoreModules.h" "$h"
	# Leftovers from an earlier selection: shared libraries of modules that
	# are no longer shared, the zip overlay that earlier builds wrote for the
	# static modules.
	local dir
	for dir in "$bdir"/pkgs/*/; do
		dir=${dir%/}
		[[ -f $dir/.module ]] || continue
		[[ ${mgen_mods_[${dir##*/}]-} == shared ]] || rm -rf -- "$dir"
	done
	rm -rf -- "$gen/vfs"
	local mk c
	if (( ${#static[@]} == 0 )); then
		rm -f -- "$gen/tclModules.c"
		if (( ${#coremk[@]} == 0 )); then
			rm -f -- "$gen/modules.mk"
		else
			mk=$(printf '%s\n' \
				'# Generated by tools/build.sh (tools/lib/modules.sh) for the core_make' \
				'# lines of the modules; included by the Tcl Makefile. Do not edit.' \
				"${coremk[@]}")
			write_if_changed "$gen/modules.mk" "$mk"
		fi
		return 0
	fi
	for name in "${static[@]}"; do
		local -A mconf=()
		local -a srcs=() pkgs=()
		local i
		local stubs=-DUSE_TCL_STUBS
		module_conf "$name" mconf || return 1
		case ${mconf[stubs]-all} in
			all) ;;
			shared) stubs= ;;
			*) printf 'modules/%s/module.conf: stubs must be all or shared\n' "$name" >&2; return 1 ;;
		esac
		read -ra srcs <<<"${mconf[sources]}"
		for src in "${srcs[@]}"; do
			obj=mod_${name}_${src##*/}; obj=${obj%.c}.o
			objs+=("$obj")
			rules+=("$obj: ${mconf[dir]}/$src \$(MODULES_SDK)/tclslim.h \$(MODULES_SDK)/tclslimcore.h"
				$'\t'"\$(CC) -c -MD -MP \$(STUB_CC_SWITCHES) $stubs ${mconf[cflags]-} -I\$(MODULES_SDK) -I${mconf[dir]} -o \$@ ${mconf[dir]}/$src")
		done
		[[ "${mconf[package]} ${mconf[version]} ${mconf[prefix]}" == +([A-Za-z0-9_:. ]) ]] \
			|| { printf '%s/module.conf: package, version or prefix has a character tclModules.c cannot take\n' "${mconf[dir]}" >&2; return 1; }
		# Each package with its own prefix: linked in, a library has no
		# file that Tcl could load with only one prefix.
		module_packages mconf pkgs
		for (( i = 0; i < ${#pkgs[@]}; i += 3 )); do
			decls+=("extern Tcl_LibraryInitProc ${pkgs[i+2]}_Init, ${pkgs[i+2]}_SafeInit;")
			regs+=("    if (TclRegisterStaticPackage(NULL, \"${pkgs[i]}\", \"${pkgs[i+1]}\"," \
				"	    \"${pkgs[i+2]}\", ${pkgs[i+2]}_Init, ${pkgs[i+2]}_SafeInit) != TCL_OK) {" \
				"	Tcl_Panic(\"static module $name: invalid version ${pkgs[i+1]} of ${pkgs[i]}\");" \
				"    }")
		done
		unset mconf srcs pkgs
	done
	mk=$(printf '%s\n' \
		'# Generated by tools/build.sh (tools/lib/modules.sh) for the static modules;' \
		'# included by the Tcl Makefile. Do not edit.' \
		"${coremk[@]}" \
		"MODULES_SDK = $mtcl/sdk" \
		"MODULE_OBJS = tclModules.o ${objs[*]}" \
		'TCLSH_OBJS += $(MODULE_OBJS)' \
		'TCLTEST_OBJS += $(MODULE_OBJS)' \
		'APP_CC_SWITCHES += -DTCL_LOCAL_MAIN_HOOK=TclModules_MainHook' \
		'' \
		'tclModules.o: modules/tclModules.c' \
		$'\t''$(CC) -c $(APP_CC_SWITCHES) -o $@ modules/tclModules.c' \
		"${rules[@]}" \
		'' \
		'# What the sources include (a module source can be a core file, or' \
		'# include one), so that a changed core file rebuilds the module objects.' \
		'-include $(MODULE_OBJS:.o=.d)')
	c=$(printf '%s\n' \
		'/* Generated by tools/build.sh (tools/lib/modules.sh). Do not edit. */' \
		'#include "tclInt.h"' \
		'' \
		'/* tools/build.sh sets it for a profile with static modules. */' \
		'#ifndef TCL_HAVE_STATIC_PACKAGES' \
		'#   error "static modules need a core built with -DTCL_HAVE_STATIC_PACKAGES"' \
		'#endif' \
		'' \
		"${decls[@]}" \
		'' \
		'/*' \
		' * Replaces the zipfs hook in tclAppInit.c (TCL_LOCAL_MAIN_HOOK): mounts' \
		' * the attached library as before, then registers the static modules for' \
		' * [load {} <prefix>] and their packages, for which the core defines' \
		' * [package ifneeded <package> <version> {load {} <prefix>}] in every' \
		' * interpreter.' \
		' */' \
		'int' \
		'TclModules_MainHook(int *argc, char ***argv)' \
		'{' \
		'    TclZipfs_AppHook(argc, argv);' \
		"${regs[@]}" \
		'    return TCL_OK;' \
		'}')
	write_if_changed "$gen/modules.mk" "$mk"
	write_if_changed "$gen/tclModules.c" "$c"
}

# modules_build_shared <bdir> <modules-name> <cc> <cflags> <os> <pkgmap>:
# build each shared module into <bdir>/pkgs/<name>/ with sdk/module.mk. With
# <pkgmap> yes (profile key pkgmap), also a map fragment
# <bdir>/pkgs/pkgmap.d/<name>.map for each one that is not a core module
# (core modules are registered by the core and pinned), with the library
# relative to the fragment, one line per package (module_packages), all with
# the module's prefix; fragments of modules no longer built are removed.
modules_build_shared() {
	local bdir=$1 cc=$3 cflags=$4 os=$5 pkgmap=$6 name f i
	local -n mb_mods_=$2
	local -a stub=("$bdir"/libtclstub*.a) shlib=(-shared -fPIC)
	local -A frags=()
	local suffix=.so
	if [[ $os == darwin ]]; then shlib=(-dynamiclib -undefined dynamic_lookup); suffix=.dylib; fi
	for name in $(printf '%s\n' "${!mb_mods_[@]}" | sort); do
		[[ ${mb_mods_[$name]} == shared ]] || continue
		(( ${#stub[@]} )) || { printf 'no stub library in %s\n' "$bdir" >&2; return 1; }
		local -A mconf=()
		local -a pkgs=() lines=()
		module_conf "$name" mconf || return 1
		make -s -f "$mtcl/sdk/module.mk" MODULE_DIR="${mconf[dir]}" PROVIDES="${mconf[provides]-}" \
			OUT="$bdir/pkgs/$name" NAME="$name" SOURCES="${mconf[sources]} ${mconf[shared_sources]-}" \
			PACKAGE="${mconf[package]}" VERSION="${mconf[version]}" PREFIX="${mconf[prefix]}" \
			CC="$cc" CFLAGS="$cflags" SHLIB_FLAGS="${shlib[*]}" SHLIB_SUFFIX="$suffix" \
			MODULE_CFLAGS="${mconf[cflags]-} ${mconf[shared_cflags]-}" \
			BUILD_ID_H="${mconf[core_cflags]:+$bdir/tclBuildId.h}" \
			TCL_INCLUDE="-I$tcl_src/generic -I$tcl_src/unix -I$tcl_src/libtommath -I$bdir" TCL_STUB_LIB="${stub[0]}" \
			TOP_DIR="$tcl_src" \
			|| return 1
		: >"$bdir/pkgs/$name/.module"
		if [[ $pkgmap == yes && -z ${mconf[core_cflags]-} ]]; then
			module_packages mconf pkgs
			for (( i = 0; i < ${#pkgs[@]}; i += 3 )); do
				[[ "${pkgs[i]} ${pkgs[i+1]} ${pkgs[i+2]}" == +([A-Za-z0-9_:.])' '+([0-9.])' '+([A-Za-z0-9_]) ]] \
					|| { printf '%s/module.conf: package, version or prefix has a character a map fragment cannot take as is\n' "${mconf[dir]}" >&2; return 1; }
				lines+=("${pkgs[i]} ${pkgs[i+1]} load ../$name/$name$suffix ${mconf[prefix]}")
			done
			frags[$name.map]=$(printf '%s\n' \
				'# Generated by tools/build.sh (tools/lib/modules.sh) for the build tree. Do not edit.' \
				"${lines[@]}")
		fi
		unset mconf pkgs lines
	done
	# packages.map is the fragment of the profile's packages (packages_stage
	# in tools/lib/packages.sh, which runs afterwards and keeps it current).
	local dir=$bdir/pkgs/pkgmap.d
	if [[ -d $dir ]]; then
		for f in "$dir"/*; do
			[[ -n ${frags[${f##*/}]+x} || ${f##*/} == packages.map ]] || rm -rf -- "$f"
		done
	fi
	if (( ${#frags[@]} == 0 )); then
		rmdir -- "$dir" 2>/dev/null || :
		return 0
	fi
	mkdir -p -- "$dir"
	for f in "${!frags[@]}"; do
		write_if_changed "$dir/$f" "${frags[$f]}"
	done
}
