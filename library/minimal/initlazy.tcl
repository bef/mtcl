# initlazy.tcl --
#
# The rarely used part of the minimal init.tcl (library/minimal/init.tcl),
# sourced the first time one of its commands is called. Copied from
# library/init.tcl without comments, which explain the code there; keep it in
# step with that file.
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

# ::tcl::UnknownInteractive --
# The interactive part of "unknown", which calls it by tailcall, so it runs
# at the level of "unknown". It runs programs, does history substitution and
# expands command abbreviations.

proc ::tcl::UnknownInteractive args {
    global auto_noexec
    set name [lindex $args 0]
    if {![info exists auto_noexec]} {
	set new [auto_execok $name]
	if {$new ne ""} {
	    set redir ""
	    if {[namespace which -command console] eq ""} {
		set redir ">&@stdout <@stdin"
	    }
	    uplevel 1 [list ::catch \
		    [concat exec $redir $new [lrange $args 1 end]] \
		    ::tcl::UnknownResult ::tcl::UnknownOptions]
	    dict incr ::tcl::UnknownOptions -level
	    return -options $::tcl::UnknownOptions $::tcl::UnknownResult
	}
    }
    if {$name eq "!!"} {
	set newcmd [history event]
    } elseif {[regexp {^!(.+)$} $name -> event]} {
	set newcmd [history event $event]
    } elseif {[regexp {^\^([^^]*)\^([^^]*)\^?$} $name -> old new]} {
	set newcmd [history event -1]
	catch {regsub -all -- $old $newcmd $new newcmd}
    }
    if {[info exists newcmd]} {
	tclLog $newcmd
	history change $newcmd 0
	uplevel 1 [list ::catch $newcmd \
		::tcl::UnknownResult ::tcl::UnknownOptions]
	dict incr ::tcl::UnknownOptions -level
	return -options $::tcl::UnknownOptions $::tcl::UnknownResult
    }

    set ret [catch [list uplevel 1 [list info commands $name*]] candidates]
    if {$name eq "::"} {
	set name ""
    }
    if {$ret != 0} {
	dict append opts -errorinfo \
		"\n    (expanding command prefix \"$name\" in unknown)"
	return -options $opts $candidates
    }
    if {$name eq ""} {
	set cmds $candidates
    } else {
	set cmds [list]
	foreach x $candidates {
	    if {[string first $name $x] == 0} {
		lappend cmds $x
	    }
	}
    }
    if {[llength $cmds] == 1} {
	uplevel 1 [list ::catch [lreplace $args 0 0 [lindex $cmds 0]] \
		::tcl::UnknownResult ::tcl::UnknownOptions]
	dict incr ::tcl::UnknownOptions -level
	return -options $::tcl::UnknownOptions $::tcl::UnknownResult
    }
    if {[llength $cmds]} {
	return -code error "ambiguous command name \"$name\": [lsort $cmds]"
    }
    return -code error -errorcode [list TCL LOOKUP COMMAND $name] \
	"invalid command name \"$name\""
}

proc tcl::CopyDirectory {action src dest} {
    set nsrc [file normalize $src]
    set ndest [file normalize $dest]

    if {$action eq "renaming"} {
	if {$nsrc in [file volumes]} {
	    return -code error "error $action \"$src\" to\
	      \"$dest\": trying to rename a volume or move a directory\
	      into itself"
	}
    }
    if {[file exists $dest]} {
	if {$nsrc eq $ndest} {
	    return -code error "error $action \"$src\" to\
	      \"$dest\": trying to rename a volume or move a directory\
	      into itself"
	}
	if {$action eq "copying"} {
	} else {
	    set existing [glob -nocomplain -directory $dest * .*]
	    lappend existing {*}[glob -nocomplain -directory $dest \
		    -type hidden * .*]
	    foreach s $existing {
		if {[file tail $s] ni {. ..}} {
		    return -code error "error $action \"$src\" to\
		      \"$dest\": file exists"
		}
	    }
	}
    } else {
	if {[string first $nsrc $ndest] >= 0} {
	    set srclen [expr {[llength [file split $nsrc]] - 1}]
	    set ndest [lindex [file split $ndest] $srclen]
	    if {$ndest eq [file tail $nsrc]} {
		return -code error "error $action \"$src\" to\
		  \"$dest\": trying to rename a volume or move a directory\
		  into itself"
	    }
	}
	file mkdir $dest
    }
    set filelist [concat [glob -nocomplain -directory $src *] \
      [glob -nocomplain -directory $src -types hidden *]]

    foreach s [lsort -unique $filelist] {
	if {[file tail $s] ni {. ..}} {
	    file copy -force -- $s [file join $dest [file tail $s]]
	}
    }
    return
}
