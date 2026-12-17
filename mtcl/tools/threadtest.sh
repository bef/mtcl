#!/usr/bin/env bash
case ${BASH_VERSION-} in 5.[1-9]*|[6-9]*|[1-9][0-9]*) ;; *) echo "${0##*/}: bash >= 5.1 required (found ${BASH_VERSION:-non-bash shell})" >&2; exit 1;; esac
set -euo pipefail
shopt -s inherit_errexit nullglob extglob

# Builds and tests the Thread extension (TEA, a real third-party C extension)
# against an installed tree of a profile without zipfs (tools/install.sh):
# downloads the pinned release into a new empty build-<profile>-host/
# threadtest/dl/, checks its SHA-256, unpacks it into threadtest/src/,
# configures it with the installed tclConfig.sh, runs make, make test and
# make install (into threadtest/inst/), then [package require thread] in the
# installed tclsh9.1. Host target only. Logs in threadtest/. Exit status 1 on
# any failure.

# shellcheck source=tools/lib/paths.sh
. "${BASH_SOURCE[0]%/*}/lib/paths.sh"
# shellcheck source=tools/lib/conf.sh
. "$mtcl/tools/lib/conf.sh"
# shellcheck source=tools/lib/buildid.sh
. "$mtcl/tools/lib/buildid.sh"

# Thread 3.0.7, the newest 3.0.x, shipped in SourceForge's Tcl 9.0.5 folder.
# The project publishes no SHA-256: this one was computed once from the
# download (2026-12-13) and matches the FreeBSD port's distinfo
# (devel/tcl-thread).
readonly THREAD_VERSION=3.0.7
readonly THREAD_URL=https://downloads.sourceforge.net/project/tcl/Tcl/9.0.5/thread3.0.7.tar.gz
readonly THREAD_SHA256=96949455eb7a3d14b5ac9d9501c5186f9c4f434b87c90a10c2ad008384b45f43

usage() {
	printf 'Usage: %s [-p profile] [-t host] [-j jobs]\n' "${0##*/}"
}

die() {
	printf '%s: %s\n' "${0##*/}" "$*" >&2
	exit 1
}

main() {
	local opt profile=distro-test target=host jobs
	jobs=$(nproc 2>/dev/null || echo 4)
	while getopts ':p:t:j:h' opt; do
		case $opt in
			p) profile=$OPTARG ;;
			t) target=$OPTARG ;;
			j) jobs=$OPTARG ;;
			h) usage; exit 0 ;;
			:) printf '%s: -%s needs an argument\n' "${0##*/}" "$OPTARG" >&2; usage >&2; exit 2 ;;
			\?) printf '%s: unknown option -%s\n' "${0##*/}" "$OPTARG" >&2; usage >&2; exit 2 ;;
		esac
	done
	shift $((OPTIND - 1))
	(( $# == 0 )) || { usage >&2; exit 2; }
	[[ $target == host ]] || die "only target host is supported"

	local bdir=$broot/build-$profile-$target
	[[ -x $bdir/tclsh ]] || die "no $bdir/tclsh; run tools/install.sh -p $profile -t $target first"
	local -a run=(env -u TCL_LIBRARY -u TCLLIBPATH "LD_LIBRARY_PATH=$bdir")
	local itclsh libdir
	itclsh=$("${run[@]}" "$bdir/tclsh" \
		<<<'puts [file join [::tcl::pkgconfig get bindir,install] tclsh[info tclversion]]')
	libdir=$("${run[@]}" "$bdir/tclsh" <<<'puts [::tcl::pkgconfig get libdir,install]')
	[[ -x $itclsh && -f $libdir/tclConfig.sh ]] \
		|| die "no installed $itclsh or $libdir/tclConfig.sh; run tools/install.sh -p $profile -t $target first"

	local work=$bdir/threadtest
	rm -rf -- "$work"
	mkdir -p -- "$work/dl" "$work/src"
	local tarball=$work/dl/thread$THREAD_VERSION.tar.gz sum
	printf '==> download %s\n' "$THREAD_URL"
	curl -fsSL -o "$tarball" "$THREAD_URL" || die "download failed"
	read -r sum _ < <(buildid_sha256 "$tarball")
	[[ $sum == "$THREAD_SHA256" ]] || die "SHA-256 mismatch: got $sum, expected $THREAD_SHA256"
	tar -xzf "$tarball" -C "$work/src"
	local src=$work/src/thread$THREAD_VERSION
	[[ -x $src/configure ]] || die "no $src/configure"

	cd -- "$src"
	printf '==> configure (log: %s)\n' "$work/configure.log"
	env -u TCL_LIBRARY -u TCLLIBPATH ./configure --with-tcl="$libdir" --prefix="$work/inst" \
		>"$work/configure.log" 2>&1 || die "configure failed; see $work/configure.log"
	printf '==> make (log: %s)\n' "$work/make.log"
	make -j"$jobs" >"$work/make.log" 2>&1 || die "make failed; see $work/make.log"
	printf '==> make test (log: %s)\n' "$work/test.log"
	local rc=0 line=
	env -u TCL_LIBRARY -u TCLLIBPATH -u TCL_CORE_MODULE_DIR -u TCL_PKGMAP_PATH make test >"$work/test.log" 2>&1 || rc=$?
	while IFS= read -r l; do
		[[ $l == all.tcl:*Total* ]] && line=$l
	done <"$work/test.log"
	printf 'Thread %s: %s\n' "$THREAD_VERSION" "${line:-no summary line}"
	[[ $rc == 0 && $line =~ Failed[[:space:]]+0$ ]] || die "make test failed; see $work/test.log"
	printf '==> make install (log: %s)\n' "$work/install.log"
	make install >"$work/install.log" 2>&1 || die "make install failed; see $work/install.log"

	local result
	result=$(env -u TCL_LIBRARY -u TCLLIBPATH -u TCL_CORE_MODULE_DIR -u TCL_PKGMAP_PATH "$itclsh" <<-EOF 2>&1
		lappend auto_path [list $work/inst/lib]
		puts [package require thread]
	EOF
	) || true
	printf '%s/%s package require thread: %s\n' "$profile" "$target" "$result"
	[[ $result == "$THREAD_VERSION" ]] || die "package require thread failed"
}

main "$@"
