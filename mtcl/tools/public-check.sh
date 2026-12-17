#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Checks that what this fork publishes does not point to the private build
# repo it came from: its notes, plan, memory, security review and its
# measurement tools, or local paths. Greps (case-insensitive) every file
# under the given paths, and the lines that this branch adds to the rest of
# the Tcl tree (against upstream/main, when that ref exists).
# Prints "file:line: text" for each hit; exit status 1 if there is one.
#
# Usage: tools/public-check.sh [path...]   (default: the kit, mtcl/)

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"

readonly pattern='docs/|PLAN\.md|memory/|SEC-REVIEW|MT-[0-9]|upstream review|/home/|modular-tcl|bef@|measure\.sh|memcompare|sizemap|bench\.sh|bench/|report\.sh|memprobe|memsteps|pkgmap-measure|allocmap|heapscan|compress-eval|tclmin|tcllib-survey|hashlib-probe|refscripts|subsystems\.conf'
self=$mtcl/tools/public-check.sh
hits=0

(( $# )) || set -- "$mtcl"
for path in "$@"; do
	while IFS= read -r line; do
		printf '%s\n' "$line"
		hits=$(( hits + 1 ))
	done < <(grep -rniIE --exclude-dir='build-*' -- "$pattern" "$path" | grep -v "^$self:" || true)
done

# The lines this branch adds outside the kit, uncommitted changes included:
# "+" lines of the diff from the merge base with upstream/main to the working
# tree, with the file and line number from the hunk headers.
if git -C "$tcl_src" rev-parse -q --verify upstream/main >/dev/null; then
	base=$(git -C "$tcl_src" merge-base upstream/main HEAD)
	while IFS= read -r line; do
		printf '%s\n' "$line"
		hits=$(( hits + 1 ))
	done < <(git -C "$tcl_src" diff -U0 --no-color "$base" -- . ':!mtcl' | awk -v pat="$pattern" '
		/^\+\+\+ / { file = substr($0, 7); next }
		/^@@ / { split($3, a, ","); n = substr(a[1], 2) + 0; next }
		/^\+/ { if (tolower($0) ~ tolower(pat)) print file ":" n ": " substr($0, 2); n++ }')
else
	printf '%s: no upstream/main in %s: only the paths given were checked\n' "${0##*/}" "$tcl_src" >&2
fi

(( hits == 0 ))
