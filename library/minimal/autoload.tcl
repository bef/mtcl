# autoload.tcl --
#
# The part of the autoloader of the minimal init.tcl (library/minimal/init.tcl)
# that reads a tclIndex file. auto_load_index sources it the first time an
# auto_path directory has a tclIndex: with the library's index in a table in
# C (generic/tclLibIndex.c), that is rare. Copied from library/init.tcl
# without comments; keep it in step with that file.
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

# ::tcl::ReadAutoIndex --
# Reads the tclIndex file of an auto_path directory into auto_index, from the
# open channel f, which it closes: the part of auto_load_index in
# library/init.tcl that reads one file.

proc ::tcl::ReadAutoIndex {dir f} {
    global auto_index
    set error [catch {
	fconfigure $f -encoding utf-8 -eofchar \x1A
	set id [gets $f]
	if {$id eq "# Tcl autoload index file, version 2.0"} {
	    eval [read $f]
	} elseif {$id eq "# Tcl autoload index file: each line identifies a Tcl"} {
	    while {[gets $f line] >= 0} {
		if {([string index $line 0] eq "#") \
			|| ([llength $line] != 2)} {
		    continue
		}
		set name [lindex $line 0]
		set auto_index($name) \
			"::tcl::Pkg::source [file join $dir [lindex $line 1]]"
	    }
	} else {
	    error "[file join $dir tclIndex] isn't a proper Tcl index file"
	}
    } msg opts]
    close $f
    if {$error} {
	return -options $opts $msg
    }
}
