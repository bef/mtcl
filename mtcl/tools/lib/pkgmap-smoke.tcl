# One check of tools/pkgmap-smoke.sh, run in an installed tclsh:
#
#	tclsh pkgmap-smoke.tcl <check> ?<key> <value> ...?
#
# Prints "ok" and exits 0, or prints the reason and exits 1. The keys:
# "so" (the shared library the check expects to be loaded), "package",
# "version" and "prefix" (of the shared module the check requires).
# ::tclPkgUnknown is defined once [package unknown] has run (package.tcl,
# loaded through the auto-loader), so it tells whether a package came from
# the scan.

lassign $argv check
set opt [lrange $argv 1 end]

proc fail {msg} {
    puts $msg
    exit 1
}

# expect <what> <got> <want>
proc expect {what got want} {
    if {$got ne $want} {
	fail "$what: got [list $got], want [list $want]"
    }
}

# loadedFrom <prefix>: the file [info loaded] names for the prefix, or "".
proc loadedFrom {prefix} {
    foreach entry [info loaded] {
	if {[lindex $entry 1] eq $prefix} {
	    return [lindex $entry 0]
	}
    }
    return ""
}

proc noScan {} {
    expect "\[package unknown\] ran (::tclPkgUnknown defined)" \
	[info commands ::tclPkgUnknown] {}
}

switch -- $check {
    core-module {
	# A pattern that is not compiled to a glob pattern loads tcl::regexp.
	expect "regexp" [regexp {^a+b$} aab] 1
	expect "tcl::regexp loaded from" [loadedFrom Regexp] [dict get $opt so]
	noScan
    }
    map-load {
	set p [dict get $opt package]
	set v [dict get $opt version]
	expect "package ifneeded $p $v" [package ifneeded $p $v] \
	    [list load [dict get $opt so] [dict get $opt prefix]]
	expect "package require $p" [package require $p] $v
	expect "$p loaded from" [loadedFrom [dict get $opt prefix]] [dict get $opt so]
	noScan
    }
    zip-source {
	set file [file join [info library] pkgmap.d pkgmaptest.tcl]
	expect "library in zipfs" [string match //zipfs:/* $file] 1
	expect "package ifneeded pkgmaptest 1.0" [package ifneeded pkgmaptest 1.0] \
	    [list source -encoding utf-8 $file]
	expect "package require pkgmaptest" [package require pkgmaptest] 1.0
	expect "script sourced" $::pkgmaptestScript $file
	noScan
    }
    outside-override {
	set p [dict get $opt package]
	expect "package require $p" [package require $p] 9.0
	expect "stub sourced" [info exists ::pkgmapSmokeStub] 1
	expect "$p loaded from" [loadedFrom [dict get $opt prefix]] {}
	noScan
    }
    fallback-scan {
	set p [dict get $opt package]
	set v [dict get $opt version]
	expect "package ifneeded $p $v before the scan" [package ifneeded $p $v] {}
	expect "package require $p" [package require $p] $v
	expect "$p loaded from" [loadedFrom [dict get $opt prefix]] [dict get $opt so]
	expect "\[package unknown\] ran" [expr {[info commands ::tclPkgUnknown] ne ""}] 1
    }
    default {
	fail "unknown check $check"
    }
}
puts ok
