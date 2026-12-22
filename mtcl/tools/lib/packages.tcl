# Resolve, stage and map the Tcl packages of a profile's "packages" key, for
# tools/build.sh (through tools/lib/packages.sh), run by the build's own
# tclsh.
#
# Usage: tclsh packages.tcl -tcllib <dir> ?-source <dir>? ?-provided <pkgs>? ?-reserved <names>?
#                ?-tmp <dir>? -zip <outdir> -file <outdir> ?-map 0|1?
#                <entry>=<mode> ...
#
# <entry> is an external package, else a tcllib package, else a tcllib module (all its packages), or,
# with a "/", the absolute path of a directory with pkgIndex.tcl or of a
# <name>-<version>.tm file. <mode> is zip, file or off; off keeps a name
# from being added as a dependency and leaves a package of a staged module
# unchecked and unmapped. A later entry for the same name wins. -reserved:
# names a path package may not be staged as (the profile's shared modules,
# whose directories share build-*/pkgs/). -tmp: the staging directory,
# removed before and after (default: a new one from [file tempdir]).
#
# The tcllib packages that the staged tcllib files "package require" are
# added (transitively, in the mode of the module that requires them; zip
# when both modes require one), except those in -provided (provided by a
# module of the profile) and those set off. Each tcllib module is staged the
# way tcllib's installer does it, as tcllib-<module>/; a path directory as
# its basename, a .tm file as <name>/ with a generated pkgIndex.tcl. Every
# staged directory goes into the out directory of its mode and holds an
# empty .package marker; staged directories from an earlier run (those with
# the marker) and pkgmap.d/packages.map are removed there first, and any
# other file of the same name stops the run, as does a zip path package
# named like a directory of the Tcl library. In a staged tcllib module the
# index entries of the packages in -provided are commented out, so that the
# scan cannot set up the Tcl copy over the module's. With -map 1
# each out directory gets pkgmap.d/packages.map, with a line for each staged
# package whose index script is a single "source" of a file inside its
# directory.
#
# Prints, sorted:
#   package <name> <version> <mode> <staged dir>   (named or required: the
#                                                    build loads it to check)
#   unchecked <name> <version> <mode> <staged dir> (another package of a
#                                                    staged tcllib module)
#   added <name> (required by <module>)
#   provided <name> (by a module)
#   off <name> (required by <module>) | off <name> (in module <module>)
#   unmapped <name> <version> (<reason>)
# Errors go to stderr, with exit status 1.

set tcllib {}
set roots {}
set provided {}
set reserved {}
set tmpopt {}
array set out {zip {} file {}}
set map 1
set entries {}

proc fail {msg} {
    cleanup
    puts stderr $msg
    exit 1
}

proc usage {} {
    puts stderr "usage: [file tail [info script]] -tcllib dir ?-source dir? ?-provided pkgs? ?-reserved names? ?-tmp dir? -zip outdir -file outdir ?-map 0|1? entry=mode ..."
    exit 2
}

set tmp {}
proc cleanup {} {
    global tmp
    if {$tmp ne {}} {file delete -force $tmp}
    set tmp {}
}

while {[string match -* [lindex $argv 0]]} {
    if {[llength $argv] < 2} usage
    lassign $argv opt val
    set argv [lrange $argv 2 end]
    switch -- $opt {
	-source {lappend roots [file normalize $val]}
	-tcllib {set tcllib [file normalize $val]}
	-provided {set provided $val}
	-reserved {set reserved $val}
	-tmp {set tmpopt [file normalize $val]}
	-zip {set out(zip) [file normalize $val]}
	-file {set out(file) [file normalize $val]}
	-map {
	    if {$val ni {0 1}} usage
	    set map $val
	}
	default usage
    }
}
# entry -> mode, in the order of first appearance; a later entry wins.
foreach arg $argv {
    set eq [string last = $arg]
    if {$eq < 1} usage
    set mode [string range $arg $eq+1 end]
    if {$mode ni {zip file off}} {fail "$arg: mode must be zip, file or off"}
    dict set entries [string range $arg 0 $eq-1] $mode
}

# readIndex <pkgIndex.tcl> <dir>: name -> {version script} for the highest
# version of each package the index defines inside <dir>, through a child
# interpreter whose [package ifneeded] records instead of defining.
proc readIndex {index dir} {
    set i [interp create]
    $i eval {
	rename package _package
	_package unknown {}
	set ::_recorded {}
	proc package {args} {
	    if {[lindex $args 0] eq "ifneeded" && [llength $args] == 4} {
		lappend ::_recorded [lrange $args 1 end]
		return
	    }
	    _package {*}$args
	}
    }
    $i eval [list set dir $dir]
    set code [catch {$i eval [list source $index]} msg]
    set recorded [$i eval {set ::_recorded}]
    interp delete $i
    if {$code == 1} {fail "$index: $msg"}
    set best {}
    foreach rec $recorded {
	lassign $rec name version script
	if {[string first $dir/ $script] < 0} continue
	if {[dict exists $best $name]
		&& [package vcompare [lindex [dict get $best $name] 0] $version] >= 0} {
	    continue
	}
	dict set best $name [list $version $script]
    }
    return $best
}

# The tcllib index: package -> module and version, module -> packages.
array set pkgMod {}
array set pkgVer {}
array set modPkgs {}
proc indexTcllib {} {
    global tcllib pkgMod pkgVer modPkgs
    foreach index [lsort [glob -nocomplain -directory $tcllib/modules */pkgIndex.tcl]] {
	set dir [file dirname $index]
	set mod [file tail $dir]
	dict for {name vs} [readIndex $index $dir] {
	    set version [lindex $vs 0]
	    if {[info exists pkgVer($name)] && [package vcompare $pkgVer($name) $version] >= 0} {
		continue
	    }
	    if {[info exists pkgMod($name)]} {
		set old $pkgMod($name)
		set modPkgs($old) [lsearch -all -inline -exact -not $modPkgs($old) $name]
	    }
	    set pkgMod($name) $mod
	    set pkgVer($name) $version
	    lappend modPkgs($mod) $name
	}
    }
}

# Staging of tcllib modules through tcllib's installer rules
# (support/installation/modules.tcl and actions.tcl) in a child
# interpreter, with xcopy and xcopyfile as in tcllib's installer.tcl.
set stager {}
proc stageTcllib {mod libdir} {
    global stager tcllib
    if {$stager eq {}} {
	set stager [interp create]
	$stager eval [list set distribution $tcllib]
	$stager eval {
	    proc xcopyfile {src dest} {
		file copy -force $src $dest
	    }
	    proc xcopy {src dest recurse {pattern *}} {
		file mkdir $dest
		foreach file [glob -nocomplain -directory $src *] {
		    set base [file tail $file]
		    if {$base eq "CVS"} continue
		    set sub [file join $dest $base]
		    if {[file isdirectory $file]} {
			if {$recurse} {
			    file mkdir $sub
			    xcopy $file $sub $recurse $pattern
			    if {![llength [glob -nocomplain -directory $sub *]]} {
				file delete $sub
			    }
			}
		    } elseif {[string match $pattern $base]} {
			xcopyfile $file $sub
		    }
		}
	    }
	    source [file join $distribution support installation modules.tcl]
	    source [file join $distribution support installation actions.tcl]
	}
    }
    $stager eval [list set mod $mod]
    $stager eval [list set libdir $libdir]
    $stager eval {
	# A module the installer does not list is plain Tcl files.
	set action _tcl
	if {[info exists guide($mod,pkg)]} {set action $guide($mod,pkg)}
	$action $mod $libdir
    }
}

# requires <dir>: the names that the *.tcl files under <dir> literally
# "package require".
proc requires {dir} {
    set names {}
    foreach f [glob -nocomplain -directory $dir *] {
	if {[file isdirectory $f]} {
	    lappend names {*}[requires $f]
	    continue
	}
	if {[file extension $f] ne ".tcl"} continue
	set ch [open $f]
	fconfigure $ch -encoding utf-8 -profile replace
	set data [read $ch]
	close $ch
	foreach {- name} [regexp -all -inline \
		{package\s+require\s+(?:-exact\s+)?([A-Za-z_][A-Za-z0-9_:.-]*)} $data] {
	    lappend names $name
	}
    }
    return [lsort -unique $names]
}

# dropProvided <dir> <module>: comment out the index entries of the
# module's packages that a C module or external package supplies (one line each,
# as tcllib's indexes have them; the report loop checks that they are gone).
proc dropProvided {dir mod} {
    global modPkgs suppressed
    set drop {}
    foreach pkg $modPkgs($mod) {
	if {$pkg in $suppressed} {lappend drop $pkg}
    }
    if {![llength $drop]} return
    set ch [open $dir/pkgIndex.tcl]
    set lines [split [read $ch] \n]
    close $ch
    set new {}
    foreach line $lines {
	if {[regexp {^\s*package\s+ifneeded\s+(\S+)\s} $line -> pkg] && $pkg in $drop} {
	    set line "# provided by a module of the profile: [string trimleft $line]"
	}
	lappend new $line
    }
    set ch [open $dir/pkgIndex.tcl w]
    puts -nonewline $ch [join $new \n]
    close $ch
}

set report {}
proc say {line} {
    global report
    lappend report $line
}

# Each root wins over later roots. Within a root use the highest
# version, as for tcllib. Keep directory packages together when several
# names point to the same index.
proc sourceIndex {roots} {
    set result {}
    foreach root $roots {
	set best {}
	set candidates {}
	set found {}
	foreach index [lsort [glob -nocomplain -directory $root */pkgIndex.tcl]] {
	    set dir [file dirname $index]
	    dict for {name vs} [readIndex $index $dir] {
		lappend candidates $name [lindex $vs 0] $dir
	    }
	}
	foreach path [lsort [glob -nocomplain -directory $root -type f *.tm]] {
	    if {[regexp {^([A-Za-z_][A-Za-z0-9_]*)-([0-9][0-9.ab]*)\.tm$} [file tail $path] -> name version]
		    && ![catch {package vcompare $version 0}]} {
		lappend candidates $name $version $path
	    }
	}
	foreach {name version path} $candidates {
	    if {[dict exists $result $name]} continue
	    if {![dict exists $best $name] || [package vcompare $version [dict get $best $name]] > 0} {
		dict set best $name $version
		dict set found $name $path
	    }
	}
	set result [dict merge $result $found]
    }
    return $result
}

proc checkProvider {name} {
    global provided
    if {$name in $provided} {
	fail "$name: explicitly selected Tcl package is also provided by a C module"
    }
}

# Resolve named external packages into ordinary path entries. Do not
# evaluate unrelated indexes for profiles containing only explicit paths.
set off {}
set external {}
set resolved {}
set needTcllib 0
dict for {entry mode} $entries {
    if {[string first / $entry] < 0} {
	if {![info exists sources]} {set sources [sourceIndex $roots]}
	if {[dict exists $sources $entry]} {
	    if {$mode eq "off"} {
		lappend off $entry
		continue
	    }
	    checkProvider $entry
	    lappend external $entry
	    set entry [dict get $sources $entry]
	    if {[dict exists $resolved $entry] && [dict get $resolved $entry] eq "zip"} continue
	} else {
	    set needTcllib 1
	}
    }
    dict set resolved $entry $mode
}
set entries $resolved
if {$needTcllib} {
    if {$tcllib eq {}} usage
    indexTcllib
}

# modMode(module): the mode of a selected tcllib module; explicit(module): it
# was named (or one of its packages was), so its mode is fixed.
array set modMode {}
array set explicit {}
# The packages named explicitly, and those added as a dependency.
set named {}
set required {}
# Path entries: staged name -> {mode kind path}.
set paths {}
dict for {entry mode} $entries {
    if {$mode ne "off" || [string first / $entry] >= 0} continue
    if {[info exists pkgMod($entry)]} {
	lappend off $entry
    } elseif {[info exists modPkgs($entry)]} {
	lappend off {*}$modPkgs($entry)
    } else {
	fail "unknown package or tcllib module: $entry"
    }
}
# The directories of the Tcl library in the zip, which a zip path package
# would be merged into.
set library [glob -nocomplain -tails -directory [info library] *]
dict for {entry mode} $entries {
    if {[string first / $entry] >= 0} {
	if {$mode eq "off"} continue
	set path [file normalize $entry]
	if {[file isdirectory $path]} {
	    if {![file isfile $path/pkgIndex.tcl]} {fail "$entry: no pkgIndex.tcl"}
	    set staged [file tail $path]
	    set kind dir
	} elseif {[regexp {^([A-Za-z_][A-Za-z0-9_]*)-([0-9][0-9.ab]*)\.tm$} [file tail $path] -> name version]
		&& ![catch {package vcompare $version 0}] && [file isfile $path]} {
	    set staged $name
	    set kind [list tm $name $version]
	} else {
	    fail "$entry: not <name>-<version>.tm"
	}
	if {[dict exists $paths $staged] || [string match tcllib-* $staged]} {
	    fail "$entry: staged directory $staged is used twice"
	}
	if {$staged in $reserved} {
	    fail "$entry: staged directory $staged is the name of a shared module of the profile"
	}
	if {$staged eq "pkgmap.d"} {
	    fail "$entry: staged directory pkgmap.d is reserved for map fragments"
	}
	if {$mode eq "zip" && $staged in $library} {
	    fail "$entry: staged directory $staged is taken by the Tcl library in the zip"
	}
	dict set paths $staged [list $mode $kind $path]
	continue
    }
    if {[info exists pkgMod($entry)]} {
	set pkgs [list $entry]
	set mod $pkgMod($entry)
    } elseif {[info exists modPkgs($entry)]} {
	set pkgs $modPkgs($entry)
	set mod $entry
    } else {
	fail "unknown package or tcllib module: $entry"
    }
    if {$mode eq "off"} continue
    if {[info exists pkgMod($entry)]} {checkProvider $entry}
    set keep {}
    foreach pkg $pkgs {
	if {$pkg in $provided} {
	    say "provided $pkg (by a module)"
	} elseif {$pkg ni $off} {
	    lappend keep $pkg
	}
    }
    if {![llength $keep]} continue
    lappend named {*}$keep
    if {![info exists modMode($mod)] || $modMode($mod) eq "file"} {
	set modMode($mod) $mode
    }
    set explicit($mod) 1
}

# Named external packages also satisfy requirements of tcllib modules.
set suppressed [concat $provided $external]

# Dependencies: stage each selected module into a temporary libdir, scan
# what was staged, add the tcllib packages it requires; repeat for modules
# that were added or whose mode changed to zip.
if {[array size modMode]} {
    if {$tmpopt ne {}} {
	file delete -force $tmpopt
	file mkdir $tmpopt
	set tmp $tmpopt
    } else {
	set tmp [file tempdir]
    }
}
set queue [lsort [array names modMode]]
set staged {}
while {[llength $queue]} {
    set queue [lassign $queue mod]
    if {$mod ni $staged} {
	stageTcllib $mod $tmp
	lappend staged $mod
    }
    foreach name [requires $tmp/$mod] {
	if {![info exists pkgMod($name)] || $pkgMod($name) eq $mod} continue
	if {$name in $external} continue
	if {$name in $provided} {
	    say "provided $name (by a module)"
	    continue
	}
	if {$name in $off} {
	    say "off $name (required by $mod)"
	    continue
	}
	set dep $pkgMod($name)
	if {$name ni $named} {
	    say "added $name (required by $mod)"
	    lappend required $name
	}
	if {[info exists explicit($dep)]} continue
	if {![info exists modMode($dep)]
		|| ($modMode($dep) eq "file" && $modMode($mod) eq "zip")} {
	    set modMode($dep) $modMode($mod)
	    lappend queue $dep
	}
    }
}

# Remove what an earlier run staged.
foreach mode {zip file} {
    if {$out($mode) eq {}} continue
    foreach d [glob -nocomplain -directory $out($mode) -type d *] {
	if {[file exists $d/.package]} {file delete -force $d}
    }
    file delete $out($mode)/pkgmap.d/packages.map
}

# The staged directories: name -> {mode tcllib-module? source}. Anything
# else of the same name in the out directory stops the run before any copy
# ([file copy] would copy into it, and the next run would delete it).
set dirs {}
foreach mod [lsort [array names modMode]] {
    dict set dirs tcllib-$mod [list $modMode($mod) $mod "tcllib module $mod"]
}
dict for {name info} $paths {
    dict set dirs $name [list [lindex $info 0] {} [lindex $info 2]]
}
dict for {name info} $dirs {
    lassign $info mode - what
    if {$out($mode) eq {}} {fail "no -$mode directory given"}
    if {[file exists $out($mode)/$name] || ![catch {file lstat $out($mode)/$name -}]} {
	fail "$what: staged directory $name already exists and was not staged by packages.tcl"
    }
}

# Copy them into place, each marked at once, so that the next run removes
# it even if this one fails.
foreach mod [lsort [array names modMode]] {
    set mode $modMode($mod)
    set dest $out($mode)/tcllib-$mod
    file mkdir $out($mode)
    file copy $tmp/$mod $dest
    close [open $dest/.package w]
    dropProvided $dest $mod
}
dict for {name info} $paths {
    lassign $info mode kind path
    file mkdir $out($mode)
    set dest $out($mode)/$name
    if {$kind eq "dir"} {
	file copy $path $dest
	close [open $dest/.package w]
    } else {
	lassign $kind - pkg version
	file mkdir $dest
	close [open $dest/.package w]
	file copy $path $dest
	set ch [open $dest/pkgIndex.tcl w]
	puts $ch "package ifneeded $pkg $version \[list source \[file join \$dir [file tail $path]]]"
	close $ch
    }
}
cleanup

# Report and map the staged packages.
array set lines {zip {} file {}}
set published {}
dict for {name info} $dirs {
    lassign $info mode mod
    set dir $out($mode)/$name
    dict for {pkg vs} [readIndex $dir/pkgIndex.tcl $dir] {
	lassign $vs version script
	if {$mod eq {}} {checkProvider $pkg}
	if {$mod ne {} && $pkg in $suppressed} {
	    fail "$dir/pkgIndex.tcl: could not drop the entry of $pkg, which another source provides"
	}
	if {$pkg in $off} {
	    set owner [expr {$mod eq {} ? $name : $mod}]
	    say "off $pkg (in module $owner)"
	    continue
	}
	if {[dict exists $published $pkg]} {
	    fail "$pkg: multiple staged directories provide this package"
	}
	dict set published $pkg 1
	if {$mod eq {} || $pkg in $named || $pkg in $required} {
	    say "package $pkg $version $mode $name"
	} else {
	    say "unchecked $pkg $version $mode $name"
	}
	if {!$map} continue
	if {[catch {llength $script} n]
		|| [lindex $script 0] ne "source"
		|| !($n == 2 || ($n == 4 && [lindex $script 1] eq "-encoding"))
		|| [string first $dir/ [lindex $script end]] != 0} {
	    say "unmapped $pkg $version (index script is not a single source)"
	    continue
	}
	# The map reader sources with utf-8.
	if {$n == 4 && [lindex $script 2] ne "utf-8"} {
	    say "unmapped $pkg $version (index script sources with an encoding other than utf-8)"
	    continue
	}
	set rel [string range [lindex $script end] [string length $out($mode)/] end]
	if {![regexp {^[A-Za-z0-9._+@,/-]+$} $rel] || ".." in [file split $rel]
		|| ![regexp {^[A-Za-z0-9_:.+@,/-]+$} $pkg]} {
	    say "unmapped $pkg $version (file name not safe for a map line)"
	    continue
	}
	lappend lines($mode) "$pkg $version source ../$rel"
    }
}
foreach mode {zip file} {
    if {![llength $lines($mode)]} continue
    file mkdir $out($mode)/pkgmap.d
    set ch [open $out($mode)/pkgmap.d/packages.map w]
    puts $ch "# Generated by tools/build.sh (tools/lib/packages.tcl). Do not edit."
    puts $ch [join [lsort $lines($mode)] \n]
    close $ch
}

foreach line [lsort -unique $report] {
    puts $line
}
