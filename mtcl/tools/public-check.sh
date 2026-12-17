#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Checks that what this fork publishes does not point to the private build
# repo it came from: its notes, plan, memory, security review and its
# measurement tools, or local paths. Greps (case-insensitive) every file
# under the given paths, and the lines that this branch adds to the rest of
# the Tcl tree (against upstream/main, when that ref exists).
# With -r <range> (e.g. mtcl..mtcl-build) it checks every commit of the
# range instead: the kit in its tree, the lines it adds elsewhere, and its
# message, since a pushed commit is as public as the branch's last state.
# Prints "file:line: text" for each hit; exit status 1 if there is one.
#
# Usage: tools/public-check.sh [path...]   (default: the kit, mtcl/)
#        tools/public-check.sh -r <revision range>

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"

readonly pattern='docs/|PLAN\.md|memory/|SEC-REVIEW|MT-[0-9]|upstream review|user decision|\.superpowers|\.worktrees|AGENTS\.md|/home/|modular-tcl|bef@|measure\.sh|memcompare|sizemap|bench\.sh|bench/|report\.sh|memprobe|memsteps|pkgmap-measure|allocmap|heapscan|compress-eval|tclmin|tcllib-survey|hashlib-probe|refscripts|subsystems\.conf'
# The IDs of an unpublished review, matched with case (info-22.0 is a test).
readonly idpattern='(VULN|INFO|VERIFY)-[0-9]'
self=$mtcl/tools/public-check.sh
hits=0

# added <git diff/show args...>: the "+" lines of the diff outside the kit, as
# "file:line: text" where they match, with the line numbers of the hunks.
added() {
	git -C "$tcl_src" "$@" -U0 --no-color --format= -- . ':!mtcl' | awk -v pat="$pattern" -v idpat="$idpattern" '
		/^\+\+\+ / { file = substr($0, 7); next }
		/^@@ / { split($3, a, ","); n = substr(a[1], 2) + 0; next }
		/^\+/ { if (tolower($0) ~ tolower(pat) || $0 ~ idpat) print file ":" n ": " substr($0, 2); n++ }'
}

# hit <line>: print and count one hit.
hit() {
	printf '%s\n' "$1"
	hits=$(( hits + 1 ))
}

if [[ ${1-} == -r ]]; then
	(( $# == 2 )) || { printf 'usage: %s -r <revision range>\n' "${0##*/}" >&2; exit 2; }
	for c in $(git -C "$tcl_src" rev-list "$2"); do
		short=$(git -C "$tcl_src" rev-parse --short "$c")
		while IFS= read -r line; do hit "$short:$line"; done \
			< <({ git -C "$tcl_src" grep -nIiE -e "$pattern" "$c" -- mtcl ':!mtcl/tools/public-check.sh'
			     git -C "$tcl_src" grep -nIE -e "$idpattern" "$c" -- mtcl ':!mtcl/tools/public-check.sh'; } | sed "s/^$c://" || true)
		while IFS= read -r line; do hit "$short:$line"; done < <(added show "$c")
		while IFS= read -r line; do hit "$short:message: $line"; done \
			< <(msg=$(git -C "$tcl_src" log -1 --format=%B "$c")
			    { grep -iE -e "$pattern" <<<"$msg"; grep -E -e "$idpattern" <<<"$msg"; } || true)
	done
	(( hits == 0 ))
	exit
fi

(( $# )) || set -- "$mtcl"
for path in "$@"; do
	while IFS= read -r line; do hit "$line"; done \
		< <({ grep -rniIE --exclude-dir='build-*' -e "$pattern" -- "$path"
		     grep -rnIE --exclude-dir='build-*' -e "$idpattern" -- "$path"; } | grep -v "^$self:" || true)
done

# The lines this branch adds outside the kit, uncommitted changes included:
# "+" lines of the diff from the merge base with upstream/main to the working
# tree, with the file and line number from the hunk headers.
if git -C "$tcl_src" rev-parse -q --verify upstream/main >/dev/null; then
	base=$(git -C "$tcl_src" merge-base upstream/main HEAD)
	while IFS= read -r line; do hit "$line"; done < <(added diff "$base")
else
	printf '%s: no upstream/main in %s: only the paths given were checked\n' "${0##*/}" "$tcl_src" >&2
fi

(( hits == 0 ))
