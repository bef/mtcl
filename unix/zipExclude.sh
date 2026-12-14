#!/bin/sh
#
# zipExclude.sh --
#
#	Removes files from the staged script library before it is packed into
#	the library zip (Makefile variable ZIP_EXCLUDE), then drops the entries
#	of tclIndex and of the package manifest (pkgIndex.tcl) that point to a
#	removed file. A removed command is then unknown ("invalid command name")
#	and a removed package is not found, instead of failing to read a file.
#
# Usage: zipExclude.sh <library dir> '<pattern> ...'
#
#	The patterns are one argument, separated by whitespace, and relative to
#	the library dir, e.g. 'http cookiejar tzdata encoding/cp9*.enc'. The last
#	path component may contain shell globs, the directories before it may
#	not. A pattern that matches nothing is an error.
#
#	The staged library may consist of symbolic links into the source tree.
#	They are never written through: a linked directory that a pattern
#	reaches into is replaced by a real directory of links first, and an
#	index file is rewritten as a new file.

set -e

if test $# -ne 2; then
    echo "usage: $0 <library dir> '<pattern> ...'" >&2
    exit 2
fi
# An exported CDPATH would make cd print the directory it changed to,
# which $(cd ... && pwd -P) below would then capture.
unset CDPATH
cd "$1"
patterns=$2

# Replace a symbolic link to a directory with a real directory that holds a
# link to each of its entries.
unlinkdir() {
    if test -L "$1" && test -d "$1"; then
	target=$(cd "$1" && pwd -P)
	rm -f "$1"
	mkdir "$1"
	set +f
	for f in "$target"/*; do
	    if test -e "$f" || test -L "$f"; then
		ln -s "$f" "$1/"
	    fi
	done
	set -f
    fi
}

set -f
for p in $patterns; do
    case $p in
	/*|..|../*|*/..|*/../*)
	    echo "$0: pattern must stay inside the library: $p" >&2
	    exit 1 ;;
    esac
    case $p in
	*/*)
	    parent=${p%/*}
	    case $parent in
		*[*?[]*)
		    echo "$0: globs only in the last path component: $p" >&2
		    exit 1 ;;
	    esac
	    sofar=
	    oldifs=$IFS; IFS=/
	    for c in $parent; do
		sofar=${sofar:+$sofar/}$c
		unlinkdir "$sofar"
	    done
	    IFS=$oldifs ;;
    esac
    set +f
    found=0
    for f in $p; do
	if test -e "$f" || test -L "$f"; then
	    rm -rf "$f"
	    found=1
	fi
    done
    set -f
    if test $found = 0; then
	echo "$0: no such file in the library: $p" >&2
	exit 1
    fi
done
set +f

# filter <file> <awk program>: rewrite an index file as a new file, keeping
# the lines the program prints. The program can call exists(path).
filter() {
    test -f "$1" || return 0
    awk '
	function exists(path,  line, rc) {
	    rc = (getline line < path)
	    close(path)
	    return rc >= 0
	}
	'"$2" "$1" >"$1.new"
    rm -f "$1"
    mv "$1.new" "$1"
}

# tclIndex: set auto_index(cmd) [list ::tcl::Pkg::source [file join $dir f.tcl]]
filter tclIndex '
    /\[file join \$dir [^]]*\]/ {
	f = $0
	sub(/.*\[file join \$dir /, "", f)
	sub(/\].*/, "", f)
	if (!exists(f)) next
    }
    { print }'

# Package manifest: <safe> <package> <version> {<dir> <file>}
filter pkgIndex.tcl '
    /^[ \t]*[01][ \t]+[^ \t]+[ \t]+[0-9][0-9.]*[ \t]+\{[^}]*\}[ \t]*$/ {
	f = $0
	sub(/.*\{/, "", f)
	sub(/\}.*/, "", f)
	gsub(/[ \t]+/, "/", f)
	if (!exists(f)) next
    }
    { print }'
