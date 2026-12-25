# shellcheck shell=bash disable=SC2154 # paths come from lib/paths.sh
# Shared helpers for tools/*.sh: reading profiles (config/<profile>.conf) and
# targets (config/targets/<target>.conf). Sourced, not run; the sourcing script
# has already checked the bash version and sourced paths.sh.

# read_conf <file> <assoc-array-name>: parse "key = value" lines into the array.
# '#' starts a comment; later keys overwrite earlier ones; "key += value"
# appends to the current value with a space.
read_conf() {
	local file=$1 line key value package_root
	local -a roots
	local -n out_=$2
	while IFS= read -r line || [[ -n $line ]]; do
		line=${line%%#*}
		[[ $line == *=* ]] || continue
		key=${line%%=*}; value=${line#*=}
		key=${key//[[:space:]]/}
		value=${value##+([[:space:]])}; value=${value%%+([[:space:]])}
		# Resolve before inheritance loses the declaring file. Keep spaces
		# in the profile directory intact when appending search roots.
		if [[ $key == package_path || $key == package_path+ ]]; then
			read -ra roots <<<"$value"
			value=
			[[ $key != package_path+ ]] || value=${out_[package_path]-}
			for package_root in "${roots[@]}"; do
				[[ $package_root == /* ]] || package_root=${file%/*}/$package_root
				value+=${value:+$'\n'}$package_root
			done
			key=package_path
		elif [[ $key == tcllib && -n $value && $value != /* ]]; then
			value=${file%/*}/$value
		elif [[ $key == *+ ]]; then
			key=${key%+}
			value=${out_["$key"]:+${out_["$key"]} }$value
		fi
		out_["$key"]=$value
	done <"$file"
}

# load_profile <profile> <assoc-array-name>: read the profile's file
# (config_file). A "base = <profile>" line makes it start from that profile's
# settings, looked up the same way; one of the same name is looked up only
# in the directories after that of the file that names it (config_file).
load_profile() {
	local name=$1 file line depth=${3-0}
	config_file "$name" "${4-}" || { printf 'no such profile: %s (%s)\n' "$name" "$REPLY" >&2; return 1; }
	file=$REPLY
	(( depth < 16 )) || { printf 'profile base chain too deep at %s\n' "$name" >&2; return 1; }
	while IFS= read -r line; do
		line=${line%%#*}
		if [[ $line =~ ^[[:space:]]*base[[:space:]]*=[[:space:]]*([^[:space:]]+) ]]; then
			load_profile "${BASH_REMATCH[1]}" "$2" $(( depth + 1 )) "$file" || return 1
		fi
	done <"$file"
	read_conf "$file" "$2" || return 1
	if (( depth == 0 )); then
		local -n profile_cfg_=$2
		source_paths "${profile_cfg_[tcllib]-}" "${profile_cfg_[package_path]-}"
	fi
}

# list_targets: the known targets (in every directory of CONFIG_PATH), one per
# line.
list_targets() {
	local d f
	for d in "${CONFIG_PATH[@]}"; do
		for f in "$d"/targets/*.conf; do
			f=${f##*/}
			printf '%s\n' "${f%.conf}"
		done
	done | sort -u
}

# load_target <target> <assoc-array-name>: read config/targets/<target>.conf and
# fill in the derived tool names. Keys afterwards:
#   cc ar ranlib size strip   commands; lto_ar lto_ranlib for LTO builds
#   (absolute when the toolchain dir is used)
#   bindir                    toolchain bin directory ('' = use PATH)
#   cross                     tool prefix / configure --host ('' = native)
#   qemu                      qemu-user binary for running target code ('' = native)
#   cflags ldflags configure  target-specific additions
#   relr                      yes: link PIE executables with packed relative
#                             relocations (DT_RELR); default no, always no on macOS
#   skip_tests                tests that cannot pass on the target (tools/test.sh)
# Returns 1 with a message on stderr when the toolchain is missing.
load_target() {
	local name=$1
	local -n t_=$2
	local file
	if ! target_file "$name"; then
		local -a known
		mapfile -t known < <(list_targets)
		printf 'unknown target: %s (known: %s)\n' "$name" "${known[*]}" >&2
		return 1
	fi
	file=$REPLY
	read_conf "$file" t_
	local cross=${t_[cross]-} bindir=
	if [[ -n ${t_[toolchain]-} ]]; then
		bindir=${TOOLCHAIN_DIR:-/opt/bootlin}/${t_[toolchain]}/bin
		if [[ ! -x $bindir/$cross-gcc ]]; then
			printf 'toolchain for %s not found: %s\n' "$name" "$bindir/$cross-gcc" >&2
			printf '(set TOOLCHAIN_DIR, default /opt/bootlin; see mtcl/README.md)\n' >&2
			return 1
		fi
	fi
	local pfx=${bindir:+$bindir/}${cross:+$cross-}
	t_[bindir]=$bindir
	t_[cross]=$cross
	local darwin=0
	[[ -z $cross && $(uname -s) == Darwin ]] && darwin=1
	if (( darwin )); then t_[os]=darwin; else t_[os]=linux; fi
	if [[ -z ${t_[cc]-} ]]; then
		if [[ -n $cross ]]; then t_[cc]=${pfx}gcc
		elif (( darwin )); then t_[cc]=clang
		else t_[cc]=gcc
		fi
	fi
	: "${t_[size]:=${pfx}size}" "${t_[strip]:=${pfx}strip}"
	: "${t_[ar]:=${pfx}ar}" "${t_[ranlib]:=${pfx}ranlib}"
	# LTO objects in a static library need the plugin-aware archiver with gcc;
	# Apple's ar handles LLVM bitcode itself.
	if (( darwin )); then
		: "${t_[lto_ar]:=ar}" "${t_[lto_ranlib]:=ranlib}"
	else
		: "${t_[lto_ar]:=${pfx}gcc-ar}" "${t_[lto_ranlib]:=${pfx}gcc-ranlib}"
	fi
	: "${t_[qemu]:=}" "${t_[cflags]:=}" "${t_[ldflags]:=}" "${t_[configure]:=}"
	: "${t_[relr]:=no}" "${t_[skip_tests]:=}"
	(( darwin )) && t_[relr]=no
	[[ ${t_[relr]} == @(yes|no) ]] || { printf 'target %s: relr must be yes or no\n' "$name" >&2; return 1; }
}

# target_ldflags <os> <flags>: linker flags for the target's linker, in REPLY.
# Profiles and modules use the GNU names; Apple's linker calls --gc-sections
# -dead_strip.
target_ldflags() {
	REPLY=$2
	if [[ $1 == darwin ]]; then REPLY=${REPLY//-Wl,--gc-sections/-Wl,-dead_strip}; fi
}

# target_sysroot <assoc-array-name>: the compiler's sysroot in REPLY ('' if none).
target_sysroot() {
	local -n ts_=$1
	REPLY=
	[[ -n ${ts_[cross]} ]] || return 0
	REPLY=$("${ts_[cc]}" -print-sysroot 2>/dev/null) || REPLY=
}

# binfmt_ok <qemu>: true if the kernel runs binaries for this qemu
# transparently (qemu-user-binfmt), which child processes in tests need.
binfmt_ok() {
	local f=/proc/sys/fs/binfmt_misc/qemu-${1#qemu-}
	[[ -r $f && $(<"$f") == enabled* ]]
}

# target_runner <assoc-array-name> <array-name>: the command prefix that runs a
# target binary on this host (empty for native targets). Also exports
# QEMU_LD_PREFIX so dynamically linked binaries find their libc, including
# binaries that the tests start themselves.
target_runner() {
	local -n tr_=$1 r_=$2
	r_=()
	[[ -n ${tr_[qemu]} ]] || return 0
	target_sysroot "$1"
	[[ -n $REPLY ]] && export QEMU_LD_PREFIX=$REPLY
	# With binfmt the binary can be started directly; without, go through qemu.
	# shellcheck disable=SC2034 # r_ is a nameref to the caller's array
	binfmt_ok "${tr_[qemu]}" || r_=("${tr_[qemu]}")
}

# slim_library_files <cfg-name> <out-array-name>: the files of the profile's
# key slim_library (names of entries under $tcl_src/library/slim/, each a
# directory or file that mirrors library/<name>), as paths relative to
# library/slim/ (and so to library/), sorted. Fails with a message if a name
# has no entry there or a file replaces no file of the library.
slim_library_files() {
	local -n slf_cfg_=$1
	local -n slf_out_=$2
	local slf_dir_=$tcl_src/library/slim slf_name_ slf_f_ slf_rel_
	local -a slf_names_=() slf_found_=()
	local -A slf_seen_=()
	read -ra slf_names_ <<<"${slf_cfg_[slim_library]-}"
	for slf_name_ in "${slf_names_[@]}"; do
		if [[ $slf_name_ != +([[:alnum:]._-]) || $slf_name_ == @(.|..) || ! -e $slf_dir_/$slf_name_ ]]; then
			printf 'slim_library: no %s in %s\n' "$slf_name_" "$slf_dir_" >&2
			return 1
		fi
		[[ -v slf_seen_[$slf_name_] ]] && continue
		slf_seen_[$slf_name_]=1
		slf_found_=()
		mapfile -d '' -t slf_found_ < <(find "$slf_dir_/$slf_name_" -type f -print0 | sort -z)
		(( ${#slf_found_[@]} )) || { printf 'slim_library: %s has no files\n' "$slf_dir_/$slf_name_" >&2; return 1; }
		for slf_f_ in "${slf_found_[@]}"; do
			slf_rel_=${slf_f_#"$slf_dir_"/}
			[[ -f $tcl_src/library/$slf_rel_ ]] \
				|| { printf 'slim_library: %s replaces no file of the library (%s)\n' "$slf_f_" "$tcl_src/library/$slf_rel_" >&2; return 1; }
			slf_out_+=("$slf_rel_")
		done
	done
	return 0
}
