# pkgmap-check.tcl: validate package map fragments with the rules of
# TclPkgMapLoad (tcl/generic/tclPkgMap.c). Run by tools/pkgmap-check.sh with
# the build's tclsh: tclsh pkgmap-check.tcl file...
# Prints "file:line: reason" on stderr for each bad line; exit 1 if any.
# Beyond the reader: the named file must exist (relative to the fragment's
# directory unless absolute), and a "load" file needs the build's shared
# library suffix ([info sharedlibextension]).

set core {}
catch {set core [::tcl::pkgconfig get coremodules]}
# The packages of the core itself, which the reader skips in every build
# (corePackages in tclPkgMap.c); TclOO is the core's alias of tcl::oo.
set corePackages {Tcl tcl TclOO}
set ext [info sharedlibextension]
set blanks " \t\n\v\f\r"
set bad 0

proc complain {file n reason} {
    global bad
    set bad 1
    puts stderr "$file:$n: $reason"
}

# check <file> <line>: the first problem of one fragment line, else "".
proc check {file line} {
    global core corePackages ext blanks
    set line [string trimleft $line $blanks]
    if {$line eq "" || [string index $line 0] eq "#"} {
	return
    }
    if {[catch {llength $line} argc]} {
	return "malformed list: $argc"
    }
    if {$argc < 4 || $argc > 5} {
	return "expected 4 or 5 words, got $argc"
    }
    lassign $line pkg version kind name
    if {$name eq ""} {
	return "empty file name"
    }
    switch -- $kind {
	load {}
	source {
	    if {$argc != 4} {
		return "source takes exactly 4 words, got $argc"
	    }
	}
	default {
	    return "unknown keyword \"$kind\" (load or source)"
	}
    }
    if {$pkg in $corePackages} {
	return "names core package $pkg"
    }
    if {$pkg in $core} {
	return "names core module $pkg"
    }
    if {[catch {package vcompare $version 0}]} {
	return "invalid version \"$version\""
    }
    if {$kind eq "load" && ![string match *$ext $name]} {
	return "load file $name has no $ext suffix"
    }
    if {[file pathtype $name] ne "absolute"} {
	set name [file join [file dirname $file] $name]
    }
    if {![file isfile $name]} {
	return "no such file: $name"
    }
    return
}

foreach file $::argv {
    if {[catch {open $file r} ch]} {
	complain $file 0 "can't open: $ch"
	continue
    }
    # As the reader: the bytes with any line ends, each line decoded on its
    # own as strict UTF-8 (a line that isn't is skipped, the next ones
    # count), a byte order mark on the first line dropped.
    fconfigure $ch -encoding iso8859-1 -translation auto
    set n 0
    while {[gets $ch line] >= 0} {
	incr n
	if {$n == 1 && [string range $line 0 2] eq "\xEF\xBB\xBF"} {
	    set line [string range $line 3 end]
	}
	if {[catch {encoding convertfrom -profile strict utf-8 $line} line]} {
	    complain $file $n "invalid UTF-8"
	    continue
	}
	set reason [check $file $line]
	if {$reason ne ""} {
	    complain $file $n $reason
	}
    }
    close $ch
}
exit $bad
