# init.tcl (minimal variant) --
#
# Startup file for builds that pack this directory over the script library
# (unix/Makefile.in, ZIP_OVERLAY). It behaves like library/init.tcl but costs
# less memory:
#
# - Rarely used code is defined in initlazy.tcl, which is sourced the first
#   time it is needed: the interactive part of "unknown" (running programs,
#   history substitution, command abbreviation) and tcl::CopyDirectory.
#   auto_execok is lazy in library/init.tcl already (autoexecok.tcl).
# - Reading a tclIndex file (tcl::ReadAutoIndex) is in autoload.tcl, which
#   auto_load_index sources the first time an auto_path directory has one;
#   with the library's table below that is rare.
# - The library's own autoload index comes from a table in C
#   (::tcl::LibAutoIndex, generic/tclLibIndex.c) when the core has it, the
#   library is in zipfs and the interpreter is not safe. auto_load_index
#   then skips the library's tclIndex, and auto_load and auto_import look
#   names up in the table, so auto_index only holds the entries of library
#   files that were loaded. At the library's place in auto_path,
#   auto_load_index sets the entries the table has to the library's script,
#   as reading its tclIndex would, so the first auto_path directory that
#   defines a name still wins. ::tcl::auto_libtable says whether the table
#   is in use: from the first auto_load_index that meets the library on
#   auto_path until auto_reset, as entries read from its tclIndex would
#   stay in auto_index.
# - Proc bodies carry no comments, because a proc keeps its body text.
# - auto_qualify uses no regular expression: each compiled regular expression
#   stays in the per-thread regexp cache, and costs kilobytes of heap.
#
# Keep the code in step with library/init.tcl. The comments there explain it.
#
# Copyright © 1991-1993 The Regents of the University of California.
# Copyright © 1994-1996 Sun Microsystems, Inc.
# Copyright © 1998-1999 Scriptics Corporation.
# Copyright © 2004 Kevin B. Kenny.
# Copyright © 2018 Sean Woods
#
# All rights reserved.
#
# See the file "license.terms" for information on usage and redistribution
# of this file, and for a DISCLAIMER OF ALL WARRANTIES.
#

package require -exact tcl 9.1.1

tcl::InitAutoPath

namespace eval tcl::Pkg {}

if {![interp issafe] && $tcl_platform(os) eq "Darwin"
	&& $tcl_platform(platform) eq "unix"} {
    package unknown {::tcl::tm::UnknownHandler \
	    {::tcl::MacOSXPkgUnknown ::tclPkgUnknown}}
} else {
    package unknown {::tcl::tm::UnknownHandler ::tclPkgUnknown}
}

# opt is found without the [package unknown] scan of the auto_path
# directories (about 130 kB of heap, once per process). The Safe Base needs
# it, and a safe child's tcl_library is a token path that its source alias
# resolves. No file call here: the line must stay free of startup cost. A
# profile that drops the opt group of the library gets "couldn't read file"
# from package require opt, as the autoload entries of dropped library files
# already fail. Keep the version in step with library/opt/pkgIndex.tcl
# (test optSlim-1.4).
package ifneeded opt 0.4.10 [list source -encoding utf-8 $::tcl_library/opt/optparse.tcl]

if {[namespace which -command exec] eq ""} {
    set auto_noexec 1
}

# The directory of this file, where auto_load_index finds autoload.tcl: the
# startup script (Tcl_Init) sets tcl_library to it before sourcing this
# file. No file or info command here: their first use costs heap.
set ::tcl::auto_initdir $::tcl_library

if {[namespace which -command tclLog] eq ""} {
    proc tclLog {string} {
	catch {puts stderr $string}
    }
}

# unknown --
# Autoloads the command, see library/init.tcl. The interactive part is in
# ::tcl::UnknownInteractive (initlazy.tcl). It is reached by tailcall, so it
# runs at the level of "unknown" and its [uplevel 1] and [return -level]
# work as they do in library/init.tcl.

proc unknown args {
    variable ::tcl::UnknownPending
    global auto_noload tcl_interactive errorInfo errorCode

    if {[info exists errorInfo]} {
	set savedErrorInfo $errorInfo
    }
    if {[info exists errorCode]} {
	set savedErrorCode $errorCode
    }

    set name [lindex $args 0]
    if {![info exists auto_noload]} {
	if {[info exists UnknownPending($name)]} {
	    return -code error "self-referential recursion\
		    in \"unknown\" for command \"$name\""
	}
	set UnknownPending($name) pending
	set ret [catch {
		auto_load $name [uplevel 1 {::namespace current}]
	} msg opts]
	unset UnknownPending($name)
	if {$ret != 0} {
	    dict append opts -errorinfo "\n    (autoloading \"$name\")"
	    return -options $opts $msg
	}
	if {![array size UnknownPending]} {
	    unset UnknownPending
	}
	if {$msg} {
	    if {[info exists savedErrorCode]} {
		set ::errorCode $savedErrorCode
	    } else {
		unset -nocomplain ::errorCode
	    }
	    if {[info exists savedErrorInfo]} {
		set errorInfo $savedErrorInfo
	    } else {
		unset -nocomplain errorInfo
	    }
	    set code [catch {uplevel 1 $args} msg opts]
	    if {$code ==  1} {
		set errInfo [dict get $opts -errorinfo]
		set errCode [dict get $opts -errorcode]
		set cinfo $args
		if {[string length [encoding convertto utf-8 $cinfo]] > 150} {
		    set cinfo [string range $cinfo 0 150]
		    while {[string length [encoding convertto utf-8 $cinfo]] > 150} {
			set cinfo [string range $cinfo 0 end-1]
		    }
		    append cinfo ...
		}
		set tail "\n    (\"uplevel\" body line 1)\n    invoked\
			from within\n\"uplevel 1 \$args\""
		set expect "$msg\n    while executing\n\"$cinfo\"$tail"
		if {$errInfo eq $expect} {
		    dict unset opts -errorinfo
		    dict incr opts -level
		    return -options $opts $msg
		}
		set last [string last $tail $errInfo]
		if {$last + [string length $tail] != [string length $errInfo]} {
		    return -options $opts $msg
		}
		set errInfo [string range $errInfo 0 $last-1]
		set tail "\"$cinfo\""
		set last [string last $tail $errInfo]
		if {$last < 0 || $last + [string length $tail] != [string length $errInfo]} {
		    return -code error -errorcode $errCode \
			    -errorinfo $errInfo $msg
		}
		set errInfo [string range $errInfo 0 $last-1]
		set tail "\n    invoked from within\n"
		set last [string last $tail $errInfo]
		if {$last + [string length $tail] == [string length $errInfo]} {
		    return -code error -errorcode $errCode \
			    -errorinfo [string range $errInfo 0 $last-1] $msg
		}
		set tail "\n    while executing\n"
		set last [string last $tail $errInfo]
		if {$last + [string length $tail] == [string length $errInfo]} {
		    return -code error -errorcode $errCode \
			    -errorinfo [string range $errInfo 0 $last-1] $msg
		}
		return -options $opts $msg
	    } else {
		dict incr opts -level
		return -options $opts $msg
	    }
	}
    }

    if {([info level] == 1) && ([info script] eq "")
	    && [info exists tcl_interactive] && $tcl_interactive} {
	tailcall ::tcl::UnknownInteractive {*}$args
    }
    return -code error -errorcode [list TCL LOOKUP COMMAND $name] \
	"invalid command name \"$name\""
}

proc auto_load {cmd {namespace {}}} {
    global auto_index auto_path

    if {$namespace eq ""} {
	set namespace [uplevel 1 [list ::namespace current]]
    }
    set nameList [auto_qualify $cmd $namespace]
    if {$cmd ni $nameList} {lappend nameList $cmd}

    foreach name $nameList [set _sub_load_cmd {
	if {![info exists auto_index($name)]
		&& [info exists ::tcl::auto_oldpath] && $::tcl::auto_libtable} {
	    foreach {n script} [::tcl::LibAutoIndex lookup $name] {
		if {![info exists auto_index($n)]} {
		    set auto_index($n) $script
		}
	    }
	}
	if {[info exists auto_index($name)]} {
	    namespace inscope :: $auto_index($name)
	    if {[namespace which -command $name] ne ""} {
		return 1
	    }
	}
    }]

    if {![info exists auto_path]} {
	return 0
    }
    if {![auto_load_index]} {
	return 0
    }

    foreach name $nameList $_sub_load_cmd

    return 0
}

proc ::tcl::Pkg::source {filename} {
    if {[interp issafe]} {
	uplevel 1 [list ::source $filename]
    } else {
	uplevel 1 [list ::source -nopkg $filename]
    }
}

proc auto_load_index {} {
    variable ::tcl::auto_oldpath
    variable ::tcl::auto_libtable
    global auto_index auto_path tcl_library

    if {[info exists auto_oldpath] && ($auto_oldpath eq $auto_path)} {
	return 0
    }
    if {![info exists auto_oldpath]} {
	set auto_libtable 0
    }
    set auto_oldpath $auto_path

    set issafe [interp issafe]
    set libdir ""
    if {!$issafe && [info exists tcl_library]
	    && [string match //zipfs:/* $tcl_library]
	    && [llength [info commands ::tcl::LibAutoIndex]]} {
	set libdir [file normalize $tcl_library]
    }
    for {set i [expr {[llength $auto_path] - 1}]} {$i >= 0} {incr i -1} {
	set dir [lindex $auto_path $i]
	if {$libdir ne "" && [string match //zipfs:/* $dir]
		&& [file normalize $dir] eq $libdir} {
	    set auto_libtable 1
	    foreach name [::tcl::LibAutoIndex names *] {
		if {[info exists auto_index($name)]} {
		    set auto_index($name) \
			[dict get [::tcl::LibAutoIndex lookup $name] $name]
		}
	    }
	} elseif {$issafe} {
	    catch {source [file join $dir tclIndex]}
	} elseif {![catch {open [file join $dir tclIndex]} f]} {
	    if {[info commands ::tcl::ReadAutoIndex] eq ""} {
		uplevel #0 [list ::tcl::Pkg::source \
			[file join $::tcl::auto_initdir autoload.tcl]]
	    }
	    ::tcl::ReadAutoIndex $dir $f
	}
    }
    return 1
}

# auto_qualify --
# As in library/init.tcl, but runs of two or more colons are collapsed to
# "::" (and counted) without [regsub -all {::+}].

proc auto_qualify {cmd namespace} {
    set n 0
    set s 0
    set out {}
    while {[set i [string first :: $cmd $s]] >= 0} {
	append out [string range $cmd $s $i-1] ::
	incr n
	for {set s [expr {$i + 2}]} {[string index $cmd $s] eq ":"} {incr s} {}
    }
    if {$n} {
	set cmd $out[string range $cmd $s end]
    }

    if {[string match ::* $cmd]} {
	if {$n > 1} {
	    return [list $cmd]
	} else {
	    return [list [string range $cmd 2 end]]
	}
    }
    if {$n == 0} {
	if {$namespace eq "::"} {
	    return [list $cmd]
	} else {
	    return [list ${namespace}::$cmd $cmd]
	}
    } elseif {$namespace eq "::"} {
	return [list ::$cmd]
    } else {
	return [list ${namespace}::$cmd ::$cmd]
    }
}

proc auto_import {pattern} {
    global auto_index

    if {![string match *::* $pattern]} {
	return
    }

    set ns [uplevel 1 [list ::namespace current]]
    set patternList [auto_qualify $pattern $ns]

    auto_load_index
    if {[info exists ::tcl::auto_libtable] && $::tcl::auto_libtable} {
	foreach pattern $patternList {
	    foreach name [::tcl::LibAutoIndex names $pattern] {
		if {[info exists auto_index($name)]} {
		    continue
		}
		foreach {n script} [::tcl::LibAutoIndex lookup $name] {
		    if {![info exists auto_index($n)]} {
			set auto_index($n) $script
		    }
		}
	    }
	}
    }

    foreach pattern $patternList {
	foreach name [array names auto_index $pattern] {
	    if {([namespace which -command $name] eq "")
		    && ([namespace qualifiers $pattern] eq [namespace qualifiers $name])} {
		namespace inscope :: $auto_index($name)
	    }
	}
    }
}

# Lazy loaders: the first call sources the file that defines the real
# command, which replaces the loader, and then calls it.

proc auto_execok arg {
    uplevel #0 [list ::tcl::Pkg::source [file join [info library] autoexecok.tcl]]
    tailcall auto_execok $arg
}

proc ::tcl::UnknownInteractive args {
    uplevel #0 [list ::tcl::Pkg::source [file join [info library] initlazy.tcl]]
    tailcall ::tcl::UnknownInteractive {*}$args
}

proc ::tcl::CopyDirectory {action src dest} {
    uplevel #0 [list ::tcl::Pkg::source [file join [info library] initlazy.tcl]]
    tailcall ::tcl::CopyDirectory $action $src $dest
}
