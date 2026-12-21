#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Install a build of a profile under the prefix it was configured with.
# Without zipfs (--disable-zipfs, e.g. distro), like stock Tcl's make
# install:
#   - Tcl's own make install (tclsh9.1, libtcl9.1.so, libtclstub.a,
#     tclConfig.sh, tcl.pc, headers, the script library lib/tcl9.1, man
#     pages);
#   - the core modules into lib/tcl9.1/core-<buildid>/<name>/<name>.so
#     (.so stands for the target's [info sharedlibextension] throughout),
#     where the core with that build ID registers them (in C,
#     TclRegisterCoreModules);
#   - the stub files of the modules (modules/<name>/stubs/) over the
#     library files they replace;
#   - the files of the key slim_library (tcl/library/slim/<name>) over the
#     installed copies of the library files they replace;
#   - each pure-stubs module where Tcl's make install put the script
#     package it replaces (msgcat: lib/tcl9/9.0/msgcat-1.7.2.tm becomes a
#     loader for msgcat-1.7.2.so beside it), or else into
#     lib/<package><version>/ with its pkgIndex.tcl.
# With zipfs (the embedded profiles), what a device needs, without make:
#   - bin/tclsh with its attached zip (the script library);
#   - the core modules into lib/tcl9.1/core-<buildid>/<name>/ as above;
#   - the other shared modules into lib/<package><version>/ with their
#     pkgIndex.tcl (found by the [package unknown] scan).
# With the package map (pkgmap = yes), also a map fragment <name>.map with
# the absolute path for each shared module that is not a core module, in the
# build's outside directory ([::tcl::pkgconfig get pkgmapdir,install]).
# Builds first (tools/build.sh). -d stages the install below a DESTDIR (the
# paths in the fragments stay those of the target system).

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"
# shellcheck source=tools/lib/conf.sh
. "$mtcl/tools/lib/conf.sh"
# shellcheck source=tools/lib/modules.sh
. "$mtcl/tools/lib/modules.sh"
# shellcheck source=tools/lib/buildid.sh
. "$mtcl/tools/lib/buildid.sh"

usage() {
	printf 'Usage: %s [-p profile] [-t target] [-d destdir] [-j jobs]\n' "${0##*/}"
	printf '  -d  stage the install below this directory (DESTDIR; absolute path)\n'
	printf '  -j  parallel make jobs for the build\n'
}

die() {
	printf '%s: %s\n' "${0##*/}" "$*" >&2
	exit 1
}

# The end of the first line of every fragment this script writes.
readonly FRAGMENT_MARK='installed by tools/install.sh.'

# remove_own_fragment <file>: removes the file if this script wrote it (its
# first line is a comment that ends in FRAGMENT_MARK); a fragment of the
# same name from elsewhere stays.
remove_own_fragment() {
	local line=
	[[ -f $1 ]] || return 0
	IFS= read -r line <"$1" || :
	if [[ $line == '#'*"$FRAGMENT_MARK" ]]; then rm -f -- "$1"; fi
}

main() {
	local opt profile=baseline target=host dest='' jobs=''
	while getopts ':p:t:d:j:h' opt; do
		case $opt in
			p) profile=$OPTARG ;;
			t) target=$OPTARG ;;
			d) dest=$OPTARG ;;
			j) jobs=$OPTARG ;;
			h) usage; exit 0 ;;
			:) printf '%s: -%s needs an argument\n' "${0##*/}" "$OPTARG" >&2; usage >&2; exit 2 ;;
			\?) printf '%s: unknown option -%s\n' "${0##*/}" "$OPTARG" >&2; usage >&2; exit 2 ;;
		esac
	done
	shift $((OPTIND - 1))
	(( $# == 0 )) || { usage >&2; exit 2; }
	[[ -z $dest || $dest == /* ]] || die "-d needs an absolute path: $dest"
	dest=${dest%/}

	# shellcheck disable=SC2034 # filled and read through namerefs
	local -A cfg=() tgt=() mods=()
	load_profile "$profile" cfg || exit 1
	load_target "$target" tgt || exit 1
	local nozip=0
	[[ " ${tgt[configure]} ${cfg[configure]-} " == *" --disable-zipfs "* ]] && nozip=1
	modules_parse cfg mods || exit 1

	"$mtcl/tools/build.sh" -p "$profile" -t "$target" ${jobs:+-j "$jobs"} || exit 1
	local bdir=$broot/build-$profile-$target
	if (( nozip )); then
		local log=$bdir/install.log
		printf '==> make install%s (log: %s)\n' "${dest:+ DESTDIR=$dest}" "$log"
		make -C "$bdir" install ${dest:+"DESTDIR=$dest"} >"$log" 2>&1 \
			|| die "make install failed, see $log"
	fi

	local id hdr
	hdr=$(<"$bdir/$BUILDID_HEADER")
	[[ $hdr =~ \"([0-9a-f]{16})\" ]] || die "no build ID in $bdir/$BUILDID_HEADER"
	id=${BASH_REMATCH[1]}

	# The install directories, as the core reports them, pkgmapdir only
	# with the package map (pkgmap = yes; an empty line otherwise), and the
	# target's suffix of shared libraries.
	local pkgmap=0
	[[ ${cfg[pkgmap]-no} == yes ]] && pkgmap=1
	local -a run=() dirs=()
	target_runner tgt run
	mapfile -t dirs < <(env -u TCL_LIBRARY LD_LIBRARY_PATH="$bdir" "${run[@]}" "$bdir/tclsh" <<-EOF
		puts [::tcl::pkgconfig get scriptdir,install]
		puts [::tcl::pkgconfig get libdir,install]
		puts [::tcl::pkgconfig get bindir,install]
		puts [if {$pkgmap} {::tcl::pkgconfig get pkgmapdir,install}]
		puts [info sharedlibextension]
	EOF
	)
	(( ${#dirs[@]} == 5 )) || die "can't get the install directories from $bdir/tclsh"
	local scriptdir=$dest${dirs[0]} libdir=$dest${dirs[1]} bindir=$dest${dirs[2]}
	local mapdir=${dirs[3]:+$dest${dirs[3]}} ext=${dirs[4]}
	(( ! pkgmap )) || [[ -n $mapdir ]] || die "$bdir/tclsh reports no pkgmapdir,install, but profile $profile has pkgmap = yes"
	[[ $ext == .+([[:alnum:]]) ]] || die "unexpected shared library suffix '$ext' from $bdir/tclsh"
	local tmdir=${scriptdir%/*}/tcl9/9.0 coredir=$scriptdir/core-$id

	# tm_of <path>: the module file that Tcl's make install made of the
	# library file library/<path> (library/platform/shell.tcl:
	# <tmdir>/platform/shell-1.1.4.tm; library/platform/platform.tcl:
	# <tmdir>/platform-1.2.0.tm), in REPLY; fails if there is none. The
	# version is the one the source file provides (as in Tcl's Makefile),
	# so that an older module file left in a reused prefix is not taken;
	# without a literal "package provide" line, the only module file of
	# that name.
	tm_of() {
		local base=${1%.tcl} f ver='*' line
		local -a cand=()
		if [[ -f $tcl_src/library/$1 ]]; then
			while IFS= read -r line; do
				if [[ $line =~ ^package\ provide\ [^[:space:]]+\ ([0-9][0-9.ab]*)[[:space:]]*$ ]]; then
					ver=${BASH_REMATCH[1]}
					break
				fi
			done <"$tcl_src/library/$1"
		fi
		# shellcheck disable=SC2206 # $ver is a version or the glob *
		cand=("$tmdir/$base"-$ver.tm)
		# shellcheck disable=SC2206 # the same
		[[ ${base#*/} == "${base%/*}" ]] && cand+=("$tmdir/${base%/*}"-$ver.tm)
		[[ $ver == '*' ]] && (( ${#cand[@]} > 1 )) && return 1
		for f in "${cand[@]}"; do
			[[ -f $f ]] || continue
			REPLY=$f
			return 0
		done
		return 1
	}

	if (( ! nozip )); then
		printf '==> install %s\n' "$bindir/tclsh"
		install -d -- "$bindir"
		install -m 0755 -- "$bdir/tclsh" "$bindir/tclsh"
	fi

	# The stub files of the static and shared modules (their stubs/
	# directories) over the files of the script library they replace,
	# which make install put there. A library file that Tcl installs as a
	# module file (.tm) instead (platform: lib/tcl9/9.0/platform-1.2.0.tm and
	# platform/shell-1.1.4.tm) is replaced there; a pkgIndex.tcl has no such
	# file, because the module files need none. The files that the modules
	# keep (key keep) are copied from that module file to <tmdir>/<path>,
	# before the module's loader takes its place.
	if (( nozip )); then
		local -a stubdirs=() keep=()
		local sdir sf rel tm
		modules_stubdirs mods stubdirs || exit 1
		modules_keep mods keep || exit 1
		for sdir in "${stubdirs[@]}"; do
			while IFS= read -r -d '' sf; do
				rel=${sf#"$sdir"/}
				if [[ -f $scriptdir/$rel ]]; then
					install -m 0644 -- "$sf" "$scriptdir/$rel"
				elif tm_of "$rel"; then
					install -m 0644 -- "$sf" "$REPLY"
				elif [[ $rel != */pkgIndex.tcl ]]; then
					die "stub file $sf replaces no file of the installed library ($scriptdir/$rel)"
				fi
			done < <(find "$sdir" -type f -print0)
		done
		for rel in "${keep[@]}"; do
			[[ -f $scriptdir/$rel ]] && continue
			tm_of "$rel" || die "keep $rel: no such file in the installed library"
			tm=$REPLY
			install -d -- "$tmdir/${rel%/*}"
			install -m 0644 -- "$tm" "$tmdir/$rel"
		done

		# The files of the key slim_library (library/slim/<rel>) over the
		# installed copy of library/<rel>: $scriptdir/<rel>, or else the
		# one file below $scriptdir with the same content (make install
		# puts library/opt/optparse.tcl at opt0.4/optparse.tcl).
		local -a slimfiles=() same=()
		local size f
		slim_library_files cfg slimfiles || die "bad slim_library key (profile $profile)"
		for rel in "${slimfiles[@]}"; do
			sf=$tcl_src/library/slim/$rel
			if [[ -f $scriptdir/$rel ]]; then
				install -m 0644 -- "$sf" "$scriptdir/$rel"
				continue
			fi
			size=$(wc -c <"$tcl_src/library/$rel")
			size=${size//[[:space:]]/}
			same=()
			while IFS= read -r -d '' f; do
				cmp -s -- "$f" "$tcl_src/library/$rel" && same+=("$f")
			done < <(find "$scriptdir" -type f -size "${size}c" -print0)
			(( ${#same[@]} == 1 )) \
				|| die "slim_library: ${#same[@]} files below $scriptdir are library/$rel (need one): ${same[*]}"
			printf '==> install %s as %s\n' "$sf" "${same[0]}"
			install -m 0644 -- "$sf" "${same[0]}"
		done
	fi

	# A fragment that an earlier install wrote for a module that is now
	# static, off or a core module would still override its entry: removed
	# (only one that this script wrote).
	local name so file pkgdir
	for name in $(printf '%s\n' "${!mods[@]}" | sort); do
		if [[ ${mods[$name]} != shared ]]; then
			if [[ -n $mapdir ]]; then remove_own_fragment "$mapdir/$name.map"; fi
			continue
		fi
		local -A mconf=()
		module_conf "$name" mconf || exit 1
		so=$bdir/pkgs/$name/$name$ext
		[[ -f $so ]] || die "no $so"
		if [[ -n ${mconf[core_cflags]-} ]]; then
			[[ ${mconf[package]} == "tcl::$name" ]] \
				|| die "core module $name: package ${mconf[package]} is not tcl::$name"
			install -d -- "$coredir/$name"
			install -m 0755 -- "$so" "$coredir/$name/$name$ext"
			if [[ -n $mapdir ]]; then remove_own_fragment "$mapdir/$name.map"; fi
			unset mconf
			continue
		fi
		if (( nozip )) && [[ -f $tmdir/${mconf[package]}-${mconf[version]}.tm ]]; then
			file=$tmdir/${mconf[package]}-${mconf[version]}$ext
			install -m 0755 -- "$so" "$file"
			printf '%s\n' \
				"# ${mconf[package]} ${mconf[version]} in C (mtcl module $name), installed by tools/install.sh." \
				"load [file join [file dirname [info script]] ${mconf[package]}-${mconf[version]}$ext] ${mconf[prefix]}" \
				>"$tmdir/${mconf[package]}-${mconf[version]}.tm"
			chmod 0644 -- "$tmdir/${mconf[package]}-${mconf[version]}.tm"
		else
			pkgdir=$libdir/${mconf[package]}${mconf[version]}
			file=$pkgdir/$name$ext
			install -d -- "$pkgdir"
			install -m 0755 -- "$so" "$file"
			install -m 0644 -- "$bdir/pkgs/$name/pkgIndex.tcl" "$pkgdir/pkgIndex.tcl"
		fi
		# The fragment names the library by its path on the target system.
		if [[ -n $mapdir ]]; then
			file=${file#"$dest"}
			[[ $file == /+([[:alnum:]/._+@,-]) ]] \
				|| die "module $name: install path $file has characters a map fragment line can't take as is"
			install -d -- "$mapdir"
			# One line per package of the module, all with its prefix.
			local -a pkgs=() lines=()
			local i
			module_packages mconf pkgs
			for (( i = 0; i < ${#pkgs[@]}; i += 3 )); do
				lines+=("${pkgs[i]} ${pkgs[i+1]} load $file ${mconf[prefix]}")
			done
			printf '%s\n' \
				"# ${mconf[package]} ${mconf[version]} (mtcl module $name), $FRAGMENT_MARK" \
				"${lines[@]}" \
				>"$mapdir/$name.map"
			unset pkgs lines
			chmod 0644 -- "$mapdir/$name.map"
		fi
		unset mconf
	done
	# The core registers its modules in C; a pkgIndex.tcl left there by an
	# earlier install would be sourced by every [package unknown] scan.
	rm -f -- "$coredir/pkgIndex.tcl"

	# The Tcl packages of the profile in mode file (key packages): the
	# directories build.sh staged in pkgs/ (those with a .package marker)
	# go to <libdir>/, where the scan finds them; with the package map,
	# their fragment packages.map with the paths on the target system. An
	# earlier install of the same directory is replaced, but only one that
	# this script installed (it has the marker).
	local d line
	local -a staged=("$bdir"/pkgs/*/.package)
	for d in "${staged[@]}"; do
		d=${d%/.package}
		name=${d##*/}
		if [[ -e $libdir/$name ]]; then
			[[ -f $libdir/$name/.package ]] || die "$libdir/$name exists and was not installed by ${0##*/}"
			rm -rf -- "${libdir:?}/$name"
		fi
		printf '==> install %s\n' "$libdir/$name"
		install -d -- "$libdir"
		cp -R -- "$d" "$libdir/$name"
	done
	if [[ -n $mapdir ]]; then
		local pm=$bdir/pkgs/pkgmap.d/packages.map lib=${libdir#"$dest"}
		if (( ${#staged[@]} )) && [[ -f $pm ]]; then
			[[ $lib == /+([[:alnum:]/._+@,-]) ]] \
				|| die "packages: install path $lib has characters a map fragment line can't take as is"
			local -a lines=()
			local n v kw path
			while read -r n v kw path; do
				[[ $n == '#'* || -z $n ]] && continue
				[[ $kw == source && $path == ../* ]] || die "packages: unexpected line in $pm: $n $v $kw $path"
				lines+=("$n $v source $lib/${path#../}")
			done <"$pm"
			install -d -- "$mapdir"
			printf '%s\n' "# Tcl packages of profile $profile, $FRAGMENT_MARK" "${lines[@]}" >"$mapdir/packages.map"
			chmod 0644 -- "$mapdir/packages.map"
		else
			remove_own_fragment "$mapdir/packages.map"
		fi
	fi

	local prefix
	prefix=$(grep -m1 '^prefix[[:space:]]*=' "$bdir/Makefile")
	prefix=${prefix#*=}; prefix=${prefix##+([[:space:]])}
	printf '==> installed %s/%s under %s%s, build ID %s\n' "$profile" "$target" "$dest" "$prefix" "$id"
}

main "$@"
