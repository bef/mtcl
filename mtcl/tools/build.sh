#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Out-of-tree build of Tcl for one profile (config/<profile>.conf) and target.
# Result: build-<profile>-<target>/tclsh in $MTCL_BUILD_ROOT (default: tcl/mtcl).

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"
# shellcheck source=tools/lib/conf.sh
. "$mtcl/tools/lib/conf.sh"
# shellcheck source=tools/lib/modules.sh
. "$mtcl/tools/lib/modules.sh"
# shellcheck source=tools/lib/buildid.sh
. "$mtcl/tools/lib/buildid.sh"
# shellcheck source=tools/lib/packages.sh
. "$mtcl/tools/lib/packages.sh"

usage() {
	local -a known
	mapfile -t known < <(list_targets)
	printf 'Usage: %s [-p profile] [-t target] [-j jobs] [-r]\n' "${0##*/}"
	printf '  -p  profile from config/<profile>.conf (default: baseline)\n'
	printf '  -t  target from config/targets/: %s (default: host)\n' "${known[*]}"
	printf '  -j  parallel make jobs (default: number of CPUs)\n'
	printf '  -r  force a fresh configure\n'
}

die() {
	printf '%s: %s\n' "${0##*/}" "$*" >&2
	exit 1
}

# run_make <bdir> <jobs> <make args...>: make in the build directory, output
# appended to make.log.
run_make() {
	local bdir=$1 jobs=$2
	shift 2
	printf '==> make -j%s in %s\n' "$jobs" "${bdir##*/}"
	# make.log keeps the output of every make since the last configure, so
	# that it holds the command of each object and of the link even after a
	# make that had nothing to do.
	printf '==> make %(%F %T)T\n' -1 >>"$bdir/make.log"
	make -C "$bdir" -j"$jobs" "$@" >>"$bdir/make.log" 2>&1 \
		|| die "make failed, see $bdir/make.log"
}

# remove_zip <bdir>: delete the library zip, so that the next make packs it
# again (make does not know the files of the overlays).
remove_zip() {
	local zipfile
	zipfile=$(sed -n 's/^TCL_ZIP_FILE[[:space:]]*=[[:space:]]*//p' "$1/Makefile")
	[[ -n $zipfile ]] && rm -f -- "$1/$zipfile"
	return 0
}

# pkgmap_overlay <bdir> <file>...: the zip overlay <bdir>/pkgmap-vfs with the
# files (profile key pkgmap_files, relative to the kit, tcl/mtcl) in
# pkgmap.d/; removed when there are none. REPLY: 1 if it changed, else 0.
pkgmap_overlay() {
	local bdir=$1 f name vfs=$1/pkgmap-vfs
	shift
	local -A seen=()
	REPLY=0
	if (( $# == 0 )); then
		[[ -e $vfs ]] && { rm -rf -- "$vfs"; REPLY=1; }
		return 0
	fi
	rm -rf -- "$vfs.new"
	mkdir -p -- "$vfs.new/pkgmap.d"
	for f; do
		[[ $f != /* && -f $mtcl/$f ]] || { printf '%s: pkgmap_files: no such file relative to %s: %s\n' "${0##*/}" "$mtcl" "$f" >&2; return 1; }
		name=${f##*/}
		[[ -v seen[$name] ]] && { printf '%s: pkgmap_files: two files named %s\n' "${0##*/}" "$name" >&2; return 1; }
		seen[$name]=1
		cp -- "$mtcl/$f" "$vfs.new/pkgmap.d/$name" || return 1
	done
	if [[ -d $vfs ]] && diff -r -- "$vfs" "$vfs.new" >/dev/null 2>&1; then
		rm -rf -- "$vfs.new"
	else
		rm -rf -- "$vfs"
		mv -- "$vfs.new" "$vfs"
		REPLY=1
	fi
}

# stub_wanted <rel>: whether the stub or kept file library/<rel> goes into the
# zip. One that tclIndex names (a top-level file the library's autoloading
# reads, e.g. word.tcl) always does, since it is the only way to reach the
# module. Any other is left out when the profile's own zip_exclude (the array
# profex of the caller: its groups' paths) takes the group out of the zip.
stub_wanted() {
	local rel=$1 p
	if [[ $rel != */* ]] && grep -qF "[file join \$dir $rel]" "$tcl_src/library/tclIndex"; then
		return 0
	fi
	for p in "${profex[@]}"; do
		# shellcheck disable=SC2053 # $p is a path with globs
		[[ $rel == $p || $rel == $p/* ]] && return 1
	done
	return 0
}

# stubs_overlay <bdir> <dir>...: the zip overlay <bdir>/stubs-vfs with the
# files of the modules' stubs/ directories (modules_stubdirs), at their
# paths relative to stubs/, and the files of the library that the modules
# keep (the array stub_keep of the caller, paths relative to library/,
# copied from $tcl_src/library) and the files of the profile's key
# slim_library (the array slim_files of the caller: paths relative to
# library/slim/, copied from there to the same path), as far as stub_wanted
# says; removed when there are none. Two sources may not bring the same
# file. REPLY: 1 if it changed, else 0.
stubs_overlay() {
	local bdir=$1 dir f rel vfs=$1/stubs-vfs
	shift
	local -A seen=()
	REPLY=0
	if (( $# == 0 && ${#stub_keep[@]} == 0 && ${#slim_files[@]} == 0 )); then
		[[ -e $vfs ]] && { rm -rf -- "$vfs"; REPLY=1; }
		return 0
	fi
	rm -rf -- "$vfs.new"
	mkdir -p -- "$vfs.new"
	for dir; do
		while IFS= read -r -d '' f; do
			rel=${f#"$dir"/}
			stub_wanted "$rel" || continue
			[[ -v seen[$rel] ]] && { printf '%s: stub file %s in both %s and %s\n' "${0##*/}" "$rel" "${seen[$rel]}" "$dir" >&2; return 1; }
			seen[$rel]=$dir
			[[ $rel == */* ]] && mkdir -p -- "$vfs.new/${rel%/*}"
			cp -- "$f" "$vfs.new/$rel" || return 1
		done < <(find "$dir" -type f -print0)
	done
	for rel in "${slim_files[@]}"; do
		stub_wanted "$rel" || continue
		[[ -v seen[$rel] ]] && { printf '%s: %s in both %s and slim_library\n' "${0##*/}" "$rel" "${seen[$rel]}" >&2; return 1; }
		seen[$rel]=slim_library
		[[ $rel == */* ]] && mkdir -p -- "$vfs.new/${rel%/*}"
		cp -- "$tcl_src/library/slim/$rel" "$vfs.new/$rel" || return 1
	done
	for rel in "${stub_keep[@]}"; do
		stub_wanted "$rel" || continue
		[[ -f $tcl_src/library/$rel ]] || { printf '%s: keep: no file %s in the library\n' "${0##*/}" "$rel" >&2; return 1; }
		[[ -v seen[$rel] ]] && { printf '%s: %s is kept and in %s\n' "${0##*/}" "$rel" "${seen[$rel]}" >&2; return 1; }
		seen[$rel]=keep
		[[ $rel == */* ]] && mkdir -p -- "$vfs.new/${rel%/*}"
		cp -- "$tcl_src/library/$rel" "$vfs.new/$rel" || return 1
	done
	if [[ -d $vfs ]] && diff -r -- "$vfs" "$vfs.new" >/dev/null 2>&1; then
		rm -rf -- "$vfs.new"
	else
		rm -rf -- "$vfs"
		mv -- "$vfs.new" "$vfs"
		REPLY=1
	fi
}

main() {
	local opt profile=baseline target=host jobs='' reconf=0
	while getopts ':p:t:j:rh' opt; do
		case $opt in
			p) profile=$OPTARG ;;
			t) target=$OPTARG ;;
			j) jobs=$OPTARG ;;
			r) reconf=1 ;;
			h) usage; exit 0 ;;
			:) printf '%s: -%s needs an argument\n' "${0##*/}" "$OPTARG" >&2; usage >&2; exit 2 ;;
			\?) printf '%s: unknown option -%s\n' "${0##*/}" "$OPTARG" >&2; usage >&2; exit 2 ;;
		esac
	done
	shift $((OPTIND - 1))
	(( $# == 0 )) || { usage >&2; exit 2; }
	[[ -n $jobs ]] || jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || printf 2)

	local -A cfg=() tgt=()
	load_profile "$profile" cfg || exit 1
	load_target "$target" tgt || exit 1

	local cflags="${tgt[cflags]} ${cfg[cflags]-}" ldflags="${tgt[ldflags]} ${cfg[ldflags]-}"
	target_ldflags "${tgt[os]}" "$ldflags"
	ldflags=$REPLY
	local ar=${tgt[ar]} ranlib=${tgt[ranlib]}
	if [[ ${cfg[lto]-no} == yes ]]; then
		cflags+=" -flto=auto"; ldflags+=" -flto=auto"
		ar=${tgt[lto_ar]}; ranlib=${tgt[lto_ranlib]}
	fi
	# strip = part ...: each part becomes -DTCL_NO_<PART> (see config/baseline.conf).
	local part
	local -a parts=()
	read -ra parts <<<"${cfg[strip]-}"
	for part in "${parts[@]}"; do
		[[ $part == +([a-z0-9_]) ]] || die "bad strip part: $part (profile $profile)"
		cflags+=" -DTCL_NO_${part^^}"
	done
	# modules = name:mode ... (tools/lib/modules.sh). A module built from the
	# core's own sources takes its part out of the core unless it is
	# "script" (module.conf core_cflags).
	# shellcheck disable=SC2034 # used through namerefs in tools/lib/modules.sh
	local -A mods=()
	modules_parse cfg mods || exit 1
	# The Makefile fragment of the modules (modules.mk) splits their paths
	# at spaces, as Tcl's configure does for the tree and build directory.
	local mname mdir
	for mname in "${!mods[@]}"; do
		[[ ${mods[$mname]} == @(static|shared) ]] || continue
		module_dir "$mname" mdir
		[[ $mdir != *[[:space:]]* ]] \
			|| die "Tcl cannot be built with a module in a path with a space: $mname in $mdir (move it, or set MTCL_MODULE_PATH or MTCL_TCLLIB)"
	done
	modules_core_cflags mods || exit 1
	[[ -n $REPLY ]] && cflags+=" $REPLY"
	# The core carries its build ID (tools/lib/buildid.sh), computed from the
	# dependency files that -MD writes next to each object.
	cflags+=" -DTCL_HAVE_BUILD_ID"
	# Packed relative relocations (target key relr): only a PIE has them.
	if [[ ${tgt[relr]} == yes && " $ldflags " != *" -no-pie "* && " $ldflags " != *" -static "* ]]; then
		ldflags+=" -Wl,-z,pack-relative-relocs"
	fi
	cflags=${cflags##+([[:space:]])}; ldflags=${ldflags##+([[:space:]])}
	local -a confargs=() makeargs=(EXTRA_CFLAGS=-MD)
	read -ra confargs <<<"${tgt[configure]} ${cfg[configure]-}"
	# @BUILDDIR@ in configure arguments: the build directory (distro-test
	# installs into it).
	local bdir=$broot/build-$profile-$target
	# Tcl's configure and Makefile split their paths at spaces.
	[[ $bdir$tcl_src != *[[:space:]]* ]] \
		|| die "Tcl cannot be built in a path with a space: $tcl_src, $bdir (set MTCL_BUILD_ROOT, or move the checkout)"
	confargs=("${confargs[@]//@BUILDDIR@/$bdir}")
	# Without zipfs (--disable-zipfs) the library is a plain directory: the
	# keys that shape the zip would be ignored, so refuse them.
	local nozip=0 key arg sharedlib=1
	[[ " ${confargs[*]} " == *" --disable-zipfs "* ]] && nozip=1
	if (( nozip )); then
		for key in zip_exclude zip_format pkgmap_files; do
			[[ -n ${cfg[$key]-} ]] && die "$key needs a zip (profile $profile has --disable-zipfs)"
		done
		[[ ${cfg[init]-standard} == minimal ]] && die "init = minimal needs a zip (profile $profile has --disable-zipfs)"
	fi
	# packages = entry[:mode] ...: Tcl packages in the zip or beside tclsh
	# (tools/lib/packages.sh).
	# shellcheck disable=SC2034 # used through namerefs in tools/lib/packages.sh
	local -A pkgents=()
	packages_parse cfg "$nozip" pkgents || die "bad packages key (profile $profile)"
	# Static modules register their packages through a function of the core
	# that libtcl does not export (TclRegisterStaticPackage, MODULE_SCOPE):
	# they need a static libtcl. configure builds a shared one unless the
	# last of --enable-shared[=value]/--disable-shared says otherwise; as
	# in tcl.m4 (SC_ENABLE_SHARED), only the value yes means shared.
	for arg in "${confargs[@]}"; do
		case $arg in
			--enable-shared|--enable-shared=yes) sharedlib=1 ;;
			--enable-shared=*|--disable-shared) sharedlib=0 ;;
		esac
	done
	if [[ " ${mods[*]} " == *" static "* ]]; then
		(( sharedlib )) && die "static modules need a static libtcl (profile $profile builds a shared one; add --disable-shared)"
		# The core's code for them (TclRegisterStaticPackage and the
		# entries it makes), left out of a build without static modules.
		cflags+=" -DTCL_HAVE_STATIC_PACKAGES"
	fi
	# Core modules (module.conf core_cflags) that are not "script": the core
	# registers them from <bdir>/tclCoreModules.h (modules_generate).
	modules_have_core mods && cflags+=" -DTCL_HAVE_CORE_MODULES -I$bdir"
	# pkgmap = yes | no (default): the package map (tcl/generic/tclPkgMap.c),
	# read by Tcl_Init. pkgmap_dir: its directory outside the zip (default
	# <scriptdir,install>/pkgmap.d), a C string literal in CFLAGS, so only
	# plain characters. pkgmap_files: files packed into the zip's
	# <library>/pkgmap.d/ (paths relative to the kit, tcl/mtcl): fragments
	# (*.map) and the files they name.
	local -a pmfiles=()
	read -ra pmfiles <<<"${cfg[pkgmap_files]-}"
	case ${cfg[pkgmap]-no} in
		yes)
			cflags+=" -DTCL_PKGMAP"
			if [[ -n ${cfg[pkgmap_dir]-} ]]; then
				[[ ${cfg[pkgmap_dir]} == /+([[:alnum:]/._+@,-]) ]] \
					|| die "pkgmap_dir must be an absolute path without blanks, quotes, backslashes or other special characters (profile $profile)"
				cflags+=" -DTCL_PKGMAP_DIR=\\\"${cfg[pkgmap_dir]}\\\""
			fi
			;;
		no)
			for key in pkgmap_dir pkgmap_files; do
				[[ -n ${cfg[$key]-} ]] && die "$key needs pkgmap = yes (profile $profile)"
			done
			;;
		*) die "pkgmap must be yes or no (profile $profile)" ;;
	esac
	[[ -n ${tgt[cross]} ]] && confargs+=("--host=${tgt[cross]}")
	# configure appends -Wl,--export-dynamic to LDFLAGS on Linux; overriding
	# LDFLAGS on the make command line is the only way to drop it.
	# "public" exports only the public C API (config/exports/), through
	# TCLSH_LDFLAGS so that the export list applies to tclsh alone.
	case ${cfg[export_dynamic]-yes} in
		yes) ;;
		no) [[ ${tgt[os]} == linux ]] && makeargs+=("LDFLAGS=$ldflags") ;;
		public)
			if [[ ${tgt[os]} == darwin ]]; then
				makeargs+=("TCLSH_LDFLAGS=-Wl,-exported_symbols_list,$mtcl/config/exports/tcl-public.exp")
			else
				makeargs+=("LDFLAGS=$ldflags" "TCLSH_LDFLAGS=-Wl,--dynamic-list=$mtcl/config/exports/tcl-public.dynlist")
			fi
			;;
		*) die "export_dynamic must be yes, no or public (profile $profile)" ;;
	esac
	# zip_exclude = group ...: library files left out of the zip, by group
	# (config/zip-groups.conf). The paths go to make as ZIP_EXCLUDE
	# (tcl/unix/zipExclude.sh), one argument, so globs reach the script.
	local group paths=''
	local -a groups=()
	local -A zg=()
	read -ra groups <<<"${cfg[zip_exclude]-}"
	read_conf "$mtcl/config/zip-groups.conf" zg
	# The paths of the profile's own groups: stub and kept files in them
	# are not packed (stub_wanted).
	local -a profex=() gp=()
	for group in "${groups[@]}"; do
		[[ -v zg[$group] ]] || continue
		read -ra gp <<<"${zg[$group]}"
		profex+=("${gp[@]}")
	done
	# The script library a module replaces leaves the zip unless the module
	# is "script"; its off_groups leave it when the module is off.
	(( nozip )) || modules_groups mods groups '@(static|shared|off)' || exit 1
	# The stub files of those modules go into the zip in place of the
	# replaced files (stubs_overlay, below). A path of a group that a stub
	# file replaces as it is stays out of ZIP_EXCLUDE, so that its entry in
	# tclIndex stays too.
	local -a stubdirs=() gpaths=() stub_keep=()
	local -A stubbed=()
	local sdir sf p
	(( nozip )) || modules_stubdirs mods stubdirs || exit 1
	(( nozip )) || modules_keep mods stub_keep || exit 1
	# slim_library = name ...: the files of tcl/library/slim/<name> replace
	# those of library/<name> in the zip (stubs_overlay), unless a group of
	# the profile's zip_exclude drops them; tools/install.sh installs them
	# for a profile without zip. A change reaches the zip through the
	# overlay (stubs_overlay's REPLY), not through configure.
	local -a slim_files=()
	slim_library_files cfg slim_files || die "bad slim_library key (profile $profile)"
	(( nozip )) && slim_files=()
	for sdir in "${stubdirs[@]}"; do
		while IFS= read -r -d '' sf; do
			stubbed[${sf#"$sdir"/}]=1
		done < <(find "$sdir" -type f -print0)
	done
	if (( ${#groups[@]} )); then
		local -A seen=()
		for group in "${groups[@]}"; do
			[[ $group != *.* && -v zg[$group] ]] || die "unknown zip group: $group (profile $profile, see config/zip-groups.conf)"
			[[ -v seen[$group] ]] && continue
			seen[$group]=1
			read -ra gpaths <<<"${zg[$group]}"
			for p in "${gpaths[@]}"; do
				[[ -v stubbed[$p] ]] || paths+=" $p"
			done
		done
		[[ -n $paths ]] && makeargs+=("ZIP_EXCLUDE=${paths# }")
	fi
	# init = standard (default) | minimal: minimal packs tcl/library/minimal
	# (a smaller init.tcl, initlazy.tcl, autoload.tcl) over the library in the zip.
	# It finds the library's commands in a table in C (TCL_LIB_AUTOINDEX,
	# tcl/generic/tclLibIndex.h) instead of reading library/tclIndex, so
	# the table must match tclIndex, and no overlay may bring a tclIndex of
	# its own into the library.
	local -a overlays=()
	case ${cfg[init]-standard} in
		standard) ;;
		minimal)
			overlays+=("$tcl_src/library/minimal")
			cflags+=" -DTCL_LIB_AUTOINDEX"
			"$mtcl/tools/mklibindex.sh" -c -o "$mtcl/config/libindex.override" "$tcl_src/library/tclIndex" "$tcl_src/generic/tclLibIndex.h" \
				|| die "the library's autoload table is out of date"
			;;
		*) die "init must be standard or minimal (profile $profile)" ;;
	esac
	(( ${#pmfiles[@]} )) && overlays+=("$bdir/pkgmap-vfs")
	(( ${#stubdirs[@]} + ${#stub_keep[@]} + ${#slim_files[@]} )) && overlays+=("$bdir/stubs-vfs")
	# The zip packages, staged after the first make (packages_stage).
	packages_have_zip pkgents && overlays+=("$bdir/packages-vfs")
	# zip_format = deflate (default: configure's "zip -rq") | compact (no
	# extra attributes, no directory entries; zipfs needs neither) | stored
	# (no compression, for a root file system that compresses, e.g. squashfs).
	# The last two need Info-ZIP zip, not the minizip fallback (checked below).
	local zipopts=
	case ${cfg[zip_format]-deflate} in
		deflate) ;;
		compact) zipopts=-rqXD ;;
		stored) zipopts=-rq0XD ;;
		*) die "zip_format must be deflate, compact or stored (profile $profile)" ;;
	esac
	[[ -n $zipopts ]] && makeargs+=("ZIP_PROG_OPTIONS=$zipopts")
	# Extra make variables (VAR=value, split on whitespace).
	local -a extra=()
	read -ra extra <<<"${cfg[make]-}"
	makeargs+=("${extra[@]}")
	[[ -n ${tgt[bindir]} ]] && PATH=${tgt[bindir]}:$PATH

	mkdir -p -- "$bdir"
	packages_have_zip pkgents && mkdir -p -- "$bdir/packages-vfs"

	# Static modules: modules/modules.mk (included by the Tcl Makefile) and
	# tclModules.c, which registers them with the core.
	modules_generate "$bdir" mods || die "module generation failed"
	local pmchanged=0
	pkgmap_overlay "$bdir" "${pmfiles[@]}" || exit 1
	pmchanged=$REPLY
	stubs_overlay "$bdir" "${stubdirs[@]}" || exit 1
	(( REPLY )) && pmchanged=1
	if [[ ${cfg[init]-standard} == minimal ]]; then
		local dir
		for dir in "${overlays[@]}"; do
			[[ -e $dir/tclIndex ]] && die "overlay $dir brings a tclIndex; the library's autoload index is generated from library/tclIndex only"
		done
	fi
	(( ${#overlays[@]} )) && makeargs+=("ZIP_OVERLAY=${overlays[*]}")
	modules_stamp mods || exit 1
	local modstamp=$REPLY

	# Reconfigure when the settings changed since the last configure.
	local stamp="cc=${tgt[cc]} ar=$ar cflags=$cflags ldflags=$ldflags configure=${confargs[*]} make=${makeargs[*]} modules=$modstamp"
	local old=
	[[ -f $bdir/.config-stamp ]] && old=$(<"$bdir/.config-stamp")
	if (( reconf )) || [[ ! -f $bdir/Makefile || $stamp != "$old" ]]; then
		printf '==> configure %s\n    %s\n' "${bdir##*/}" "$stamp"
		# A changed configuration must not reuse objects built with other flags.
		if [[ -f $bdir/Makefile ]]; then
			make -C "$bdir" distclean >/dev/null 2>&1 || :
		fi
		# distclean does not know the static modules' objects (modules.mk).
		rm -f -- "$bdir"/mod_*.o "$bdir"/mod_*.d
		(cd -- "$bdir" && CC=${tgt[cc]} AR=$ar RANLIB=$ranlib CFLAGS=$cflags LDFLAGS=$ldflags \
			"$tcl_src/unix/configure" "${confargs[@]}" >configure.log 2>&1) \
			|| die "configure failed, see $bdir/configure.log"
		printf '%s\n' "$stamp" >"$bdir/.config-stamp"
		: >"$bdir/make.log"
	fi
	# make does not know the files of the pkgmap and stub overlays: a
	# changed one rebuilds the zip.
	(( pmchanged )) && remove_zip "$bdir"
	if [[ -n $zipopts ]] && grep -q '^NATIVE_ZIP[[:space:]]*=.*minizip' "$bdir/Makefile"; then
		die "zip_format ${cfg[zip_format]} needs Info-ZIP zip, which configure did not find (install the zip package)"
	fi

	# The core includes tclBuildId.h; a placeholder until the first make has
	# written the dependency files the ID is computed from.
	[[ -f $bdir/$BUILDID_HEADER ]] || buildid_header "$BUILDID_NONE" >"$bdir/$BUILDID_HEADER"
	run_make "$bdir" "$jobs" "${makeargs[@]}"
	# A new ID: rebuild what includes the header (make doesn't know it does),
	# which leaves the ID itself unchanged (the header is not an input).
	# The ID covers what the core is built from: not the modules' own
	# sources and flags (modules_core_stamp).
	modules_core_stamp mods || exit 1
	buildid_compute "$bdir" "cc=${tgt[cc]} ar=$ar cflags=$cflags ldflags=$ldflags configure=${confargs[*]} make=${makeargs[*]} modules=$REPLY" "${tgt[cc]}" \
		|| die "computing the build ID failed"
	local buildid=$REPLY hdr
	hdr=$(buildid_header "$buildid")
	if [[ $(<"$bdir/$BUILDID_HEADER") != "$hdr" ]]; then
		printf '%s\n' "$hdr" >"$bdir/$BUILDID_HEADER"
		local -a deps=("$bdir"/*.d) stale=()
		(( ${#deps[@]} )) && mapfile -t stale < <(grep -l -F -- "$BUILDID_HEADER" "${deps[@]}")
		stale=("${stale[@]/%.d/.o}")
		(( ${#stale[@]} )) && rm -f -- "${stale[@]}"
		run_make "$bdir" "$jobs" "${makeargs[@]}"
	fi
	printf '==> build ID %s\n' "$buildid"
	modules_build_shared "$bdir" mods "${tgt[cc]}" "$cflags" "${tgt[os]}" "${cfg[pkgmap]-no}" \
		|| die "building the shared modules failed"
	# The packages, staged with the tclsh just built; a changed zip overlay
	# needs another make for the zip.
	packages_stage "$profile" "$target" "$bdir" "${cfg[pkgmap]-no}" mods pkgents \
		|| die "staging the packages failed (profile $profile)"
	if (( REPLY )); then
		remove_zip "$bdir"
		run_make "$bdir" "$jobs" "${makeargs[@]}"
	fi
	# The fragments among pkgmap_files, as packed into the zip (the flat
	# overlay pkgmap.d/), so that the names they use resolve as the reader
	# resolves them. Messages name the source file again.
	local f out ovl
	for f in "${pmfiles[@]}"; do
		[[ $f == *.map ]] || continue
		ovl=$bdir/pkgmap-vfs/pkgmap.d/${f##*/}
		out=$("$mtcl/tools/pkgmap-check.sh" -p "$profile" -t "$target" "$ovl" 2>&1) \
			|| die "invalid package map fragment $f (checked as packed, in ${ovl%/*}):"$'\n'"${out//"$ovl"/$f}"
	done
	# The fragments written for the shared modules (modules_build_shared)
	# and the packages (packages_stage).
	local -a shfrags=("$bdir"/pkgs/pkgmap.d/*.map "$bdir"/packages-vfs/pkgmap.d/*.map)
	if (( ${#shfrags[@]} )); then
		out=$("$mtcl/tools/pkgmap-check.sh" -p "$profile" -t "$target" "${shfrags[@]}" 2>&1) \
			|| die "invalid package map fragment written by the build:"$'\n'"$out"
	fi
	if (( ${#PACKAGES_STAGED[@]} )); then
		packages_check "$profile" "$target" "$bdir" || die "a package of the profile does not load (profile $profile)"
		printf '==> packages: %s loaded\n' "${#PACKAGES_STAGED[@]}"
	fi
	printf '==> %s\n' "$bdir/tclsh"
}

main "$@"
