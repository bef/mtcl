# tcllib-harness.tcl --
#
#	Runs one of tcllib's own test files against the packages a profile
#	staged with the key "packages" (tools/lib/packages.sh), in the zip or
#	in build-*/pkgs/. tcllib's tests load the file under test themselves
#	(useLocal json_write.tcl json::write, from
#	modules/devtools/testutilities.tcl); this harness makes useLocal,
#	useLocalKeep, use and useKeep [package require] a staged package
#	instead, through the package map or the scan, and fails the test file
#	if the copy loaded is not the staged one (its ifneeded script names
#	neither the zip nor pkgs/). Since the tests [package forget] the
#	package before loading it again, the harness keeps its ifneeded
#	script and sets it again. Files of packages that are not staged load
#	from the source tree as before; useTcllibC returns 0 (no critcl
#	accelerators). Generalised from tcllib/slim/hashes/tests/harness.tcl.
#
#	Usage, in a .test file that tools/test.sh generates:
#	    source .../tools/lib/tcllib-harness.tcl
#	    tcllibtest <tcllib>/modules/json/json.test {json json::write} <bdir>/pkgs

namespace eval ::tcllibtest {
    # The staged packages, and where a staged copy may be.
    variable staged {}
    variable roots {}
    # pname -> {version script}, kept over [package forget].
    variable saved
    array set saved {}
}

# tcllibtest <file> <staged packages> <pkgs dir>: run tcllib's test file.
proc ::tcllibtest {file staged pkgs} {
    set ::tcllibtest::staged $staged
    set ::tcllibtest::roots [list //zipfs:/ $pkgs/]
    rename ::source ::tcllibtest::Source
    proc ::source {args} {
	set code [catch {uplevel 1 [list ::tcllibtest::Source {*}$args]} result opts]
	if {[file tail [lindex $args end]] eq "testutilities.tcl"} {
	    ::tcllibtest::Patch
	}
	return -options $opts $result
    }
    uplevel #0 [list source $file]
}

# After testutilities.tcl: the use* commands take the staged package; no
# tcllibc.
proc ::tcllibtest::Patch {} {
    foreach cmd {useLocal useLocalKeep use useKeep} {
	rename ::$cmd ::tcllibtest::$cmd
	proc ::$cmd {fname pname args} [string map [list @ $cmd] {
	    ::tcllibtest::Use @ $fname $pname {*}$args
	}]
    }
    proc ::useTcllibC {} {return 0}
}

# Find <pname>'s ifneeded script without loading it: the map registered it
# at startup, or the [package unknown] handler (the scan) defines it.
proc ::tcllibtest::Find {pname} {
    if {![llength [package versions $pname]]} {
	catch {uplevel #0 [list {*}[package unknown] $pname]}
    }
    set versions [lsort -command {package vcompare} [package versions $pname]]
    if {![llength $versions]} {
	return -code error "$pname: not found by the map or the scan"
    }
    set version [lindex $versions end]
    return [list $version [package ifneeded $pname $version]]
}

proc ::tcllibtest::Use {orig fname pname args} {
    variable staged
    variable roots
    variable saved
    if {$pname ni $staged} {
	return [uplevel 1 [list ::tcllibtest::$orig $fname $pname {*}$args]]
    }
    set nsname ::$pname
    if {[llength $args]} {set nsname [lindex $args 0]}
    if {[catch {
	if {![info exists saved($pname)]} {
	    set saved($pname) [Find $pname]
	}
	lassign $saved($pname) version script
	set ok 0
	foreach r $roots {
	    if {[string first $r $script] >= 0} {set ok 1}
	}
	if {!$ok} {
	    error "$pname $version is not the staged copy: $script"
	}
	package forget $pname
	if {$orig in {useLocal use}} {catch {namespace delete $nsname}}
	package ifneeded $pname $version $script
	uplevel #0 [list package require $pname $version]
    } msg]} {
	puts "    Aborting the tests found in \"[file tail [info script]]\""
	puts "    Error loading $pname: $msg"
	return -code error ""
    }
    puts "$::tcllib::testutils::tag [list $pname] [package present $pname] (staged: [lindex $script end])"
    return
}
