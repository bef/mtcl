#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Run the fixtures of tools/lib/packages.tcl (the helper behind the profile
# key "packages") with the tclsh of a build: each directory in
# tools/tests/packages/cases/ holds "args" (the helper's arguments after
# -tcllib/-tmp/-zip/-file; "@" stands for tools/tests/packages), "expected.txt",
# optionally "pre/" (copied into the output directory first) and "show" (files
# of the output directory to print, one path per line). The output compared
# is the helper's stdout and stderr ("exit <n>" when it fails; "OUT" stands
# for the output directory), the file list of each output directory, the map
# fragments in them and the files of "show"; and whether the helper left its
# staging directory behind.

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"
readonly fixtures=$mtcl/tools/tests/packages

usage() {
	printf 'Usage: %s [-p profile] [-t target]\n' "${0##*/}"
}

# listing <outdir> <case dir>: the case's result after the helper's output.
listing() {
	local out=$1 d f
	local -a files=() show=()
	for d in zip file; do
		printf -- '--- %s\n' "$d"
		files=()
		[[ -d $out/$d ]] && mapfile -t files < <(cd -- "$out/$d" && find . -type f | sed 's|^\./||' | LC_ALL=C sort)
		if (( ${#files[@]} )); then printf '%s\n' "${files[@]}"; else echo '(none)'; fi
	done
	for d in zip file; do
		for f in "$out/$d"/pkgmap.d/*.map; do
			printf -- '--- %s\n' "${f#"$out"/}"
			printf '%s\n' "$(<"$f")"
		done
	done
	[[ -f $2/show ]] && mapfile -t show <"$2/show"
	for f in "${show[@]}"; do
		printf -- '--- %s\n' "$f"
		if [[ -f $out/$f ]]; then printf '%s\n' "$(<"$out/$f")"; else echo '(missing)'; fi
	done
	[[ -e $out/tmp ]] && echo '--- the staging directory was left behind'
	return 0
}

# runcase <profile> <target> <case dir>: 0 when the result matches.
runcase() {
	local profile=$1 target=$2 dir=$3 name=${3##*/}
	local out=$broot/build-$profile-$target/packages-test/$name got want rc=0
	local -a args=()
	read -r -a args <"$dir/args"
	args=("${args[@]//@/$fixtures}")
	rm -rf -- "$out"
	mkdir -p -- "$out"
	[[ -d $dir/pre ]] && cp -a -- "$dir/pre/." "$out/"
	got=$("$mtcl/tools/run.sh" -p "$profile" -t "$target" "$mtcl/tools/lib/packages.tcl" \
		-tcllib "$fixtures/tcllib" -tmp "$out/tmp" -zip "$out/zip" -file "$out/file" "${args[@]}" 2>&1) || rc=$?
	(( rc )) && got+=$'\n'"exit $rc"
	got=${got//"$out"/OUT}
	got=${got//"$fixtures"/@}
	got+=$'\n'$(listing "$out" "$dir")
	want=$(<"$dir/expected.txt")
	if [[ $got == "$want" ]]; then
		printf 'ok %s\n' "$name"
		return 0
	fi
	printf 'FAIL %s\n' "$name"
	diff <(printf '%s\n' "$want") <(printf '%s\n' "$got") || :
	return 1
}

main() {
	local opt profile=embedded-slim target=host rc=0 dir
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
	(( $# == 0 )) || { usage >&2; exit 2; }
	for dir in "$fixtures"/cases/*/; do
		runcase "$profile" "$target" "${dir%/}" || rc=1
	done
	return "$rc"
}

main "$@"
