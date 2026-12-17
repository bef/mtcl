#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Checks that the build ID does not depend on where the Tcl tree is checked
# out, what its directory is called or where the builds go: builds <profile>
# for the host in this checkout and in a second one of the same commit (git
# worktree, with this kit copied over it, under another name), with another
# build root, and compares the build IDs of the two tclsh. (Not under a name
# with a space: Tcl's configure and make cannot build there, and build.sh
# refuses such a path.) Both use this checkout's manifest.uuid (the commit
# compiled into tclsh, which Tcl's Makefile writes once per checkout and
# never updates), so the IDs match only as far as that file does. The second
# checkout is always removed; the other scratch files in
# <build root>/build-buildid-test/ are removed when the IDs match and kept
# with the build logs otherwise. Prints "ok buildid <id>" or "FAIL ...";
# exit status 1 on a failure.
#
# Usage: tools/buildid-test.sh [profile]   (default embedded-slim)

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"

profile=${1:-embedded-slim}
scratch=$broot/build-buildid-test
other=$scratch/idcheck-dir/m-tree
# The second build root sorts on the other side of its Tcl tree than the
# first one does, so that the ID cannot depend on the order of the paths.
first=$(printf '%s\n' "$broot/build-$profile-host/x" "$tcl_src/generic/x" | sort | head -n1)
if [[ $first == "$tcl_src"/* ]]; then otherroot=$scratch/idcheck-dir/a-root; else otherroot=$scratch/idcheck-dir/z-root; fi

cleanup() {
	git -C "$tcl_src" worktree remove --force "$other" 2>/dev/null || true
}
trap cleanup EXIT

# buildid <tools-dir> <build root>: build the profile and print its tclsh's ID.
buildid() {
	local log=$scratch/build-$RANDOM.log
	MTCL_BUILD_ROOT=$2 "$1/build.sh" -p "$profile" -t host >"$log" 2>&1 \
		|| { printf 'FAIL build in %s (log %s)\n' "$1" "$log" >&2; return 1; }
	MTCL_BUILD_ROOT=$2 "$1/run.sh" -p "$profile" -t host "$scratch/id.tcl"
}

cleanup
rm -rf -- "$scratch"
mkdir -p -- "${other%/*}" "$otherroot"
printf 'puts [::tcl::pkgconfig get buildid]\n' >"$scratch/id.tcl"
git -C "$tcl_src" worktree add -q --detach "$other" HEAD
# The commit compiled into tclsh (tclUuid.h) comes from manifest.uuid, which
# Tcl's Makefile writes once per checkout and never updates: the same file,
# so that both builds have the same inputs.
[[ -f $tcl_src/manifest.uuid ]] && cp -- "$tcl_src/manifest.uuid" "$other/manifest.uuid"
# The kit as it is now, uncommitted changes included, without build dirs.
(cd -- "$mtcl" && tar -cf - --exclude='./build-*' .) | (cd -- "$other/mtcl" && tar -xf -)

here=$(buildid "$mtcl/tools" "$broot")
there=$(buildid "$other/mtcl/tools" "$otherroot")
if [[ -n $here && $here == "$there" ]]; then
	printf 'ok buildid %s\n' "$here"
	cleanup
	rm -rf -- "$scratch"
else
	printf 'FAIL buildid: %s here, %s in %s\n' "$here" "$there" "$other"
	exit 1
fi
