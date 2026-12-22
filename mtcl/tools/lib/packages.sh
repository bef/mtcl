# shellcheck shell=bash disable=SC2154,SC2016 # paths come from lib/paths.sh; Tcl code in single quotes
# The profile key "packages": Tcl packages (by name or path)
# put into tclsh's zip or beside it, through the helper tools/lib/packages.tcl
# run by the build's tclsh. Sourced, not run; the sourcing script has already
# checked the bash version, sourced tools/lib/paths.sh and conf.sh and modules.sh.

# The packages staged by the last packages_stage: "name version mode" each.
PACKAGES_STAGED=()

# packages_parse <cfg-name> <nozip 0|1> <out-name>: the profile's "packages"
# key as an associative array entry -> mode (zip, file or off), a later
# entry for the same name winning. An entry is name[:mode]; without a mode,
# zip, or file when the profile has no zipfs (<nozip> 1). A path (an entry
# with "/") is made absolute (relative to the kit, tcl/mtcl) and must exist.
# Returns 1 with a message on a bad entry, zip without zipfs, a missing
# path or a tcllib name without a tcllib checkout (need_tcllib).
packages_parse() {
	local -n pp_cfg_=$1
	local -n pp_out_=$3
	local nozip=$2 entry name mode def=zip
	local -a entries=()
	(( nozip )) && def='file'
	read -ra entries <<<"${pp_cfg_[packages]-}"
	for entry in "${entries[@]}"; do
		if [[ $entry == *:@(zip|file|off) ]]; then
			name=${entry%:*}; mode=${entry##*:}
		else
			name=$entry; mode=$def
		fi
		if [[ $name == */* ]]; then
			[[ $name == /* ]] || name=$mtcl/$name
			[[ -e $name ]] || { printf 'packages: no such file or directory: %s\n' "$name" >&2; return 1; }
		else
			# A package name: "::" separates its parts; any other ":" is a
			# bad mode.
			[[ -n $name && ${name//::/} != *:* ]] || { printf 'packages: bad entry %s (want name[:zip|file|off])\n' "$entry" >&2; return 1; }
			[[ $mode == off || ${#PACKAGE_PATH[@]} -gt 0 ]] || need_tcllib "packages: $name" || return 1
		fi
		[[ $mode == zip ]] && (( nozip )) \
			&& { printf 'packages: %s: mode zip needs a zip (the profile has --disable-zipfs); use file\n' "$name" >&2; return 1; }
		# shellcheck disable=SC2034 # pp_out_ is a nameref to the caller's array
		pp_out_["$name"]=$mode
	done
}

# packages_have_zip <entries-name>: true if an entry has mode zip.
packages_have_zip() {
	local -n phz_=$1
	[[ " ${phz_[*]} " == *" zip "* ]]
}

# packages_stage <profile> <target> <bdir> <pkgmap yes|no> <modules-name>
# <entries-name>: run the helper with the build's tclsh. zip packages go to
# the zip overlay <bdir>/packages-vfs (staged as packages-vfs.new and kept
# only when it differs; created empty when there are none but the profile
# has zip entries, removed when it has none), file packages to <bdir>/pkgs.
# The packages that a static or shared module provides are left to the
# module; the shared modules' names are reserved (their directories are in
# pkgs/ too). The helper stages in <bdir>/packages-tmp. Prints the helper's
# added/provided/off/unmapped lines, and the unchecked ones (the other
# packages of a staged tcllib module, which the load check leaves out) in
# one line. REPLY: 1
# when the overlay changed and the zip must be rebuilt, else 0. Fills
# PACKAGES_STAGED and writes the helper's package and unchecked lines
# ("package|unchecked <name> <version> <mode> <staged dir>") to
# <bdir>/packages.list, for tools/test.sh.
packages_stage() {
	local profile=$1 target=$2 bdir=$3 pkgmap=$4 vfs=$3/packages-vfs name line i mode
	local -n ps_mods_=$5
	local -n ps_ents_=$6
	local -a args=() provided=() reserved=() unchecked=() pkgs=() out=()
	local -A provider=()
	PACKAGES_STAGED=()
	REPLY=0
	if (( ${#ps_ents_[@]} == 0 )); then
		# Nothing selected: take away what an earlier build staged. The
		# overlay left ZIP_OVERLAY, so the zip was rebuilt already.
		rm -rf -- "$vfs" "$vfs.new"
		for name in "$bdir"/pkgs/*/.package; do
			rm -rf -- "${name%/.package}"
		done
		rm -f -- "$bdir/pkgs/pkgmap.d/packages.map" "$bdir/packages.list"
		return 0
	fi
	for name in "${!ps_mods_[@]}"; do
		[[ ${ps_mods_[$name]} == @(static|shared) ]] || continue
		[[ ${ps_mods_[$name]} == shared ]] && reserved+=("$name")
		# shellcheck disable=SC2034 # read through a nameref in module_packages
		local -A mconf=()
		module_conf "$name" mconf || return 1
		module_packages mconf pkgs
		for (( i = 0; i < ${#pkgs[@]}; i += 3 )); do
			provided+=("${pkgs[i]}")
			provider[${pkgs[i]}]=$name
		done
		unset mconf
	done
	for name in "${PACKAGE_PATH[@]}"; do args+=(-source "$name"); done
	for name in "${!ps_ents_[@]}"; do
		args+=("$name=${ps_ents_[$name]}")
	done
	rm -rf -- "$vfs.new"
	mapfile -t out < <("$mtcl/tools/run.sh" -p "$profile" -t "$target" "$mtcl/tools/lib/packages.tcl" \
		-tcllib "$tcllib" -provided "${provided[*]}" -reserved "${reserved[*]}" -tmp "$bdir/packages-tmp" \
		-zip "$vfs.new" -file "$bdir/pkgs" \
		-map "$([[ $pkgmap == yes ]] && echo 1 || echo 0)" "${args[@]}" && echo 'status 0' || printf 'status %s\n' "$?")
	[[ ${out[-1]} == 'status 0' ]] || { rm -rf -- "$vfs.new"; return 1; }
	unset 'out[-1]'
	for line in "${out[@]}"; do
		case $line in
			package\ *)
				read -r _ name i mode _ <<<"$line"
				PACKAGES_STAGED+=("$name $i $mode")
				;;
			unchecked\ *)
				read -r _ name _ <<<"$line"
				unchecked+=("$name")
				;;
			provided\ *)
				name=${line#provided }; name=${name%% *}
				printf '==> packages: provided %s (by module %s)\n' "$name" "${provider[$name]-?}"
				;;
			*) printf '==> packages: %s\n' "$line" ;;
		esac
	done
	(( ${#unchecked[@]} )) && printf '==> packages: also staged, not loaded by the check: %s\n' "${unchecked[*]}"
	printf '%s\n' "${out[@]}" | grep -E '^(package|unchecked) ' >"$bdir/packages.list" || :
	if ! packages_have_zip ps_ents_; then
		rm -rf -- "$vfs" "$vfs.new"
		return 0
	fi
	mkdir -p -- "$vfs.new"
	if [[ -d $vfs ]] && diff -r -- "$vfs" "$vfs.new" >/dev/null 2>&1; then
		rm -rf -- "$vfs.new"
	else
		rm -rf -- "$vfs"
		mv -- "$vfs.new" "$vfs"
		REPLY=1
	fi
}

# packages_check <profile> <target> <bdir>: package require each package of
# PACKAGES_STAGED with the build's tclsh (tools/run.sh, which sets
# module_env), through the script <bdir>/packages-check.tcl, and check that
# the copy loaded is the staged one (in the zip's library or <bdir>/pkgs/),
# not one found elsewhere on auto_path. Returns 1 with the first failure on
# stderr.
packages_check() {
	local profile=$1 target=$2 bdir=$3 entry name version mode where
	local script=$bdir/packages-check.tcl
	(( ${#PACKAGES_STAGED[@]} )) || return 0
	[[ $bdir != *[{}\\]* ]] || { printf 'packages: a build directory with a brace or backslash: %s\n' "$bdir" >&2; return 1; }
	{
		printf '%s\n' \
			'# Generated by tools/build.sh (tools/lib/packages.sh): the load check.' \
			'proc check {name version mode where} {' \
			'    if {[catch {package require $name $version} msg]} {' \
			'        puts stderr "$name ($mode): $msg"' \
			'        exit 1' \
			'    }' \
			'    set script [package ifneeded $name [package present $name]]' \
			'    if {[string first $where $script] < 0} {' \
			'        puts stderr "$name ($mode): not the staged copy in $where: $script"' \
			'        exit 1' \
			'    }' \
			'}'
		for entry in "${PACKAGES_STAGED[@]}"; do
			read -r name version mode <<<"$entry"
			[[ "$name $version" == +([A-Za-z0-9_:.+@,/-])' '+([A-Za-z0-9.]) ]] \
				|| { printf 'packages: %s %s: a name or version the load check cannot take\n' "$name" "$version" >&2; return 1; }
			if [[ $mode == zip ]]; then where=//zipfs:/; else where=$bdir/pkgs/; fi
			printf 'check %s %s %s {%s}\n' "$name" "$version" "$mode" "$where"
		done
	} >"$script"
	"$mtcl/tools/run.sh" -p "$profile" -t "$target" "$script"
}
