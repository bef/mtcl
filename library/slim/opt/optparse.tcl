# optparse.tcl --
#
#	Slim replacement for library/opt/optparse.tcl, the (private) option
#	parsing package used by the safe:: code. It provides opt 0.4.10 with
#	the same commands, results and error texts, and stores the same
#	"program" layout in ::tcl::OptDesc as upstream (see the description
#	of the layout in upstream's file), so OptKeyGetDesc gives identical
#	results. It needs far fewer procs (each one costs heap): one step
#	normalises a description item, one loop parses, one formatter
#	builds the usage and error tables.
#
#	Matches upstream's library/opt/optparse.tcl at commit 711fd8b71.
#	Dropped: ::tcl::OptCreateTestProc (an unused demo proc).
#
# See the file "license.terms" for information on usage and redistribution
# of this file, and for a DISCLAIMER OF ALL WARRANTIES.

package require Tcl 8.5-
package provide opt 0.4.10

namespace eval ::tcl {
    namespace export OptKeyRegister OptKeyDelete OptKeyError OptKeyParse \
	    OptProc OptProcArgGiven OptParse \
	    Lempty Lget \
	    Lassign Lvarpop Lvarpop1 Lvarset Lvarincr \
	    SetMax SetMin
    variable OptDesc
    array set OptDesc {}
    variable OptDescN 0
    variable emptyList {}
}

# Parses a description into a program (upstream's layout) and stores it
# under the given key, or under the next free numeric key. Each item is
# normalised in place, as upstream's OptNormalizeOne: kind from the name,
# then type, default and help from the number of words (types guessed
# from the default as upstream's OptGuessType). An empty item reads an
# unset varname, which gives upstream's error.
proc ::tcl::OptKeyRegister {desc {key ""}} {
    variable OptDesc
    variable OptDescN
    if {$key eq ""} {
	while {[info exists OptDesc($OptDescN)]} {incr OptDescN}
	set key $OptDescN
	incr OptDescN
    }
    set program {{P 1}}
    set flags {}
    set state {}
    foreach item $desc {
	if {$state eq "args"} {
	    return -code error "'args' special argument must be the last one"
	}
	set lg [llength $item]
	lassign $item varname arg1 arg2 arg3
	if {!$lg} {unset varname}
	set fl [string match -* $varname]
	set op [string match {\?*} $varname]
	set state [expr {$fl ? "flags" : $op ? "optValue" :
		$varname ne "args" ? "value" : "args"}]
	set t [expr {[string match -?* $arg1] ? [string range $arg1 1 end] : ""}]
	if {$lg > 4 || ($lg == 4 && $t eq "")} {
	    return -code error "invalid description format: $item\n\
		    should be a list of {varname|-flagname ?-type? ?defaultvalue?\
		    ?helpstring?}"
	}
	set g [expr {$arg1 in {true false} ? "boolean" :
		[string is integer -strict $arg1] ? "int" :
		[string is double -strict $arg1] ? "float" : "string"}]
	set help ""
	if {$lg < 3 && $g eq "string"} {
	    lassign [expr {$fl ? {boolflag false} : {any {}}}] type def
	    set help $arg1
	} elseif {$lg == 2} {
	    lassign [list $g $arg1] type def
	} elseif {$t eq ""} {
	    lassign [list $g $arg1 $arg2] type def help
	} elseif {$lg == 4 || $fl || $op || $t eq "choice"} {
	    lassign [list $t $arg2 $arg3] type def help
	} else {
	    lassign [list $t "" $arg2] type def help
	}
	set res [list $state $varname {0 {}} $type $def $help]
	if {$fl} {
	    if {$flags eq ""} {lappend flags {P 1}}
	    lappend flags $res
	} else {
	    if {$flags ne ""} {lappend program $flags; set flags {}}
	    lappend program $res
	}
    }
    if {$flags ne ""} {
	if {[llength $program] == 1} {set program $flags} {lappend program $flags}
    }
    set OptDesc($key) $program
    return $key
}

proc ::tcl::OptKeyDelete {key} {
    variable OptDesc
    unset OptDesc($key)
}

proc ::tcl::OptKeyGetDesc {descKey} {
    variable OptDesc
    if {![info exists OptDesc($descKey)]} {
	return -code error "Unknown option description key \"$descKey\""
    }
    set OptDesc($descKey)
}

# Checks a value against a type and returns its canonical form (0/1 for
# booleans). For list and script, upstream also rejects an empty list
# starting with "-", which cannot happen: only the list check remains.
proc ::tcl::OptCheckType {arg type {typeArgs ""}} {
    switch -exact -- $type {
	int {
	    if {![string is integer -strict $arg]} {error "not an integer"}
	}
	float {return [expr {double($arg)}]}
	script - list {llength $arg}
	boolean {
	    if {![string is boolean -strict $arg]} {error "non canonic boolean"}
	    return [expr {$arg ? 1 : 0}]
	}
	choice {if {$arg ni $typeArgs} {error "invalid choice"}}
	any {}
	default {
	    if {[string match -* $arg]} {error "no values with leading -"}
	}
    }
    return $arg
}

# List utilities, with upstream's algorithms and local variable names
# (they show in error messages): "Lvarxxx" take the name of a list
# variable, "Lxxxx" a list value.

proc ::tcl::Lempty {list} {
    expr {[llength $list]==0}
}
proc ::tcl::Lget {list indexLst} {
    if {[llength $indexLst] <= 1} {
	return [lindex $list $indexLst]
    }
    Lget [lindex $list [lindex $indexLst 0]] [lrange $indexLst 1 end]
}
proc ::tcl::Lvarset {listName indexLst newValue} {
    upvar 1 $listName list
    if {[llength $indexLst] <= 1} {
	Lvarset1nc list $indexLst $newValue
    } else {
	set idx [lindex $indexLst 0]
	set targetList [lindex $list $idx]
	Lvarset targetList [lrange $indexLst 1 end] $newValue
	Lvarset1nc list $idx $targetList
    }
}
proc ::tcl::Lvarset1 {listName index newValue} {
    upvar 1 $listName list
    if {$index < 0} {return -code error "invalid negative index"}
    set lg [llength $list]
    if {$index >= $lg} {
	variable emptyList
	for {set i $lg} {$i<$index} {incr i} {
	    lappend list $emptyList
	}
	lappend list $newValue
    } else {
	set list [lreplace $list $index $index $newValue]
    }
}
proc ::tcl::Lvarset1nc {listName index newValue} {
    upvar 1 $listName list
    set list [lreplace $list $index $index $newValue]
}
proc ::tcl::Lvarincr {listName indexLst {howMuch 1}} {
    upvar 1 $listName list
    if {[llength $indexLst] <= 1} {
	Lvarincr1 list $indexLst $howMuch
    } else {
	set idx [lindex $indexLst 0]
	set targetList [lindex $list $idx]
	Lvarset1nc list $idx {}
	Lvarincr targetList [lrange $indexLst 1 end] $howMuch
	Lvarset1nc list $idx $targetList
    }
}
proc ::tcl::Lvarincr1 {listName index {howMuch 1}} {
    upvar 1 $listName list
    set newValue [expr {[lindex $list $index]+$howMuch}]
    set list [lreplace $list $index $index $newValue]
    return $newValue
}
proc ::tcl::Lvarpop1 {listName} {
    upvar 1 $listName list
    set list [lrange $list 1 end]
}
proc ::tcl::Lvarpop {listName} {
    upvar 1 $listName list
    set el [lindex $list 0]
    set list [lrange $list 1 end]
    return $el
}
proc ::tcl::Lassign {list args} {
    set i 0
    set lg [llength $list]
    foreach vname $args {
	if {$i>=$lg} break
	uplevel 1 [list ::set $vname [lindex $list $i]]
	incr i
    }
    return $lg
}
proc ::tcl::SetMax {varname value} {
    upvar 1 $varname var
    if {![info exists var] || $value > $var} {
	set var $value
    }
}
proc ::tcl::SetMin {varname value} {
    upvar 1 $varname var
    if {![info exists var] || $value < $var} {
	set var $value
    }
}
