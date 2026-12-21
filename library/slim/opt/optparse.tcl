# optparse.tcl --
#
#	Slim replacement for library/opt/optparse.tcl, the (private) option
#	parsing package used by the safe:: code. It provides opt 0.4.10 with
#	the same commands, results and error texts, and stores the same
#	"program" layout in ::tcl::OptDesc as upstream (see the description
#	of the layout in upstream's file), so OptKeyGetDesc gives identical
#	results. It needs far fewer procs (each one costs heap):
#	OptKeyRegister normalises each item inline, OptKeyParse is one loop
#	over a working copy of the program, OptError the one formatter of
#	the usage and error tables. Of upstream's internal procs only those
#	safe.tcl or opt.test call remain (OptKeyGetDesc, OptHits,
#	OptCurDesc, OptName, OptAmbigous, OptFlagUsage, OptCheckType and the
#	list helpers).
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
	if {$lg < 3 || $t eq ""} {
	    set g [expr {$arg1 in {true false} ? "boolean" :
		    [string is integer -strict $arg1] ? "int" :
		    [string is double -strict $arg1] ? "float" : "string"}]
	}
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

# Parses arglist with the program stored under descKey, as upstream's
# OptDoAll/OptDoOne: values in order; a flag group takes flags (matched
# with OptHits) until the arguments end, a non-flag or "--" (consumed);
# an optional value is taken only if its type check passes; args takes the
# rest. The values go into a working copy of the program, then each
# variable is set in the caller (its value or its default, as upstream's
# OptTreeVars) and the names given are returned. An error message always
# says "parameter": upstream's OptParamType tests the whole item, which
# never starts with "-". A program that is only a flag group is parsed as
# the one group of a program.
proc ::tcl::OptKeyParse {descKey arglist} {
    set desc [OptKeyGetDesc $descKey]
    if {"-help" eq [string tolower $arglist]} {
	return -code error [OptError "Usage information:" $desc 1]
    }
    set prg [expr {[lindex $desc 1 0] eq "flags" ? [list {P 1} $desc] : $desc}]
    set i 0
    foreach item [lrange $prg 1 end] {
	incr i
	set state [lindex $item 0]
	if {[llength $state] > 1} {
	    while {[llength $arglist]} {
		set arg [lindex $arglist 0]
		if {![string match -* $arg]} break
		set arglist [lrange $arglist 1 end]
		if {$arg eq "--"} break
		set hits [OptHits item $arg]
		if {$hits > 1} {
		    return -code error [OptAmbigous $item $arg]
		} elseif {!$hits} {
		    return -code error [OptFlagUsage $item $arg]
		}
		set j [lindex $item 0 1]
		set f [lindex $item $j]
		set v 1
		if {[lindex $f 3] ne "boolflag"} {
		    if {![llength $arglist]} {set state value; break}
		    set arg [lindex $arglist 0]
		    if {[catch {OptCheckType $arg [lindex $f 3] [lindex $f 4]} v]} {
			set state bad; break
		    }
		    set arglist [lrange $arglist 1 end]
		}
		lset item $j 2 [list 1 $v]
	    }
	    lset prg $i $item
	    if {$state ni {value bad}} continue
	    set item $f
	} elseif {$state eq "args"} {
	    if {[llength $arglist]} {
		lset prg $i 2 [list 1 $arglist]
		set arglist {}
	    }
	    break
	} elseif {![llength $arglist]} {
	    if {$state eq "optValue"} continue
	} else {
	    set arg [lindex $arglist 0]
	    if {![catch {OptCheckType $arg [lindex $item 3] [lindex $item 4]} v]} {
		set arglist [lrange $arglist 1 end]
		lset prg $i 2 [list 1 $v]
		continue
	    }
	    if {$state eq "optValue"} continue
	    set state bad
	}
	if {$state eq "bad"} {
	    return -code error [OptError "bad value \"$arg\" for parameter" \
		    [list $item]]
	}
	return -code error [OptError "no value given for parameter\
		\"[lindex $item 1]\" (use -help for full usage) :" [list $item]]
    }
    if {[llength $arglist]} {
	return -code error [OptError "too many arguments (unexpected\
		argument(s): $arglist), usage:" $desc 1]
    }
    set level #[expr {[info level]-1}]
    set names {}
    foreach item [lrange $prg 1 end] {
	if {[llength [lindex $item 0]] < 2} {set item [list {} $item]}
	foreach item [lrange $item 1 end] {
	    lassign $item state name given type def
	    upvar $level [expr {[string match -* $name] ?
		    [string range $name 1 end] : [string match {\?*} $name] ?
		    [string trim $name ?] : $name}] var
	    if {[lindex $given 0]} {
		lappend names $name
		set var [lindex $given 1]
	    } elseif {$type eq "choice"} {
		set var [lindex $def 0]
	    } elseif {$type in {boolean boolflag}} {
		if {$def} {set var 1} {set var 0}
	    } else {
		set var $def
	    }
	}
    }
    return $names
}

proc ::tcl::OptParse {desc arglist} {
    set tempkey [OptKeyRegister $desc]
    set ret [catch {uplevel 1 [list ::tcl::OptKeyParse $tempkey $arglist]} res]
    OptKeyDelete $tempkey
    return -code $ret $res
}

proc ::tcl::OptProc {name desc body} {
    set namespace [uplevel 1 [list ::namespace current]]
    if {[string match "::*" $name] || $namespace eq "::"} {
	set key $name
    } else {
	set key "${namespace}::${name}"
    }
    OptKeyRegister $desc $key
    uplevel 1 [list ::proc $name args "set Args \[::tcl::OptKeyParse [list $key] \$args\]\n$body"]
    return $key
}

proc ::tcl::OptProcArgGiven {argname} {
    upvar 1 Args alist
    expr {$argname in $alist}
}

# Finds the flags of the flag group in the variable descName that arg
# (case-insensitive) names: an equal name wins, else every prefix counts.
# Sets the group's counter to the hits and returns their number.
proc ::tcl::OptHits {descName arg} {
    upvar 1 $descName desc
    set hitems {}
    set i 0
    set larg [string tolower $arg]
    set len [string length $larg]
    foreach item [lrange $desc 1 end] {
	incr i
	set lflag [string tolower [lindex $item 1]]
	if {$len == [string length $lflag]} {
	    if {$larg eq $lflag} {
		set desc [lreplace $desc 0 0 [concat P $i]]
		return 1
	    }
	} elseif {$larg eq [string range $lflag 0 $len-1]} {
	    lappend hitems $i
	}
    }
    if {[llength $hitems]} {
	set desc [lreplace $desc 0 0 [concat P $hitems]]
    }
    llength $hitems
}

proc ::tcl::OptCurDesc {descriptions} {
    lindex $descriptions [lindex $descriptions 0 1]
}

proc ::tcl::OptName {item} {
    lindex $item 1
}

proc ::tcl::OptAmbigous {desc arg} {
    set hits {}
    foreach i [lrange [lindex $desc 0] 1 end] {lappend hits [lindex $desc $i]}
    OptError "ambigous option \"$arg\", choose from:" $hits
}

proc ::tcl::OptFlagUsage {desc arg} {
    OptError "bad flag \"$arg\", must be one of" $desc
}

proc ::tcl::OptKeyError {prefix descKey {header 0}} {
    OptError $prefix [OptKeyGetDesc $descKey] $header
}

# Formats the items of desc (subprograms flattened, counters left out) as
# a table after prefix, with the usage header rows if header is true.
# Column widths are the longest name, type and "(default)" (header rows
# without the parentheses); a choice longer than 12 does not count.
# Without any item, reading nl gives upstream's error.
proc ::tcl::OptError {prefix desc {header 0}} {
    if {$header} {
	set desc [concat {{header Var/FlagName {0 {}} Type Value Help}
	    {header ------------ {0 {}} ---- ----- ----}
	    {header (-help {0 {}} {} {} {gives this help)}}} $desc]
    }
    set items {}
    while {[llength $desc]} {
	set desc [lassign $desc item]
	if {[lindex $item 0] eq "P"} continue
	if {[llength [lindex $item 0]] > 1} {
	    set desc [concat $item $desc]
	} else {
	    lassign $item state name - type dv help
	    if {$state ne "header"} {set dv ($dv)}
	    lappend items $name $type $dv $help
	    SetMax nl [string length $name]
	    SetMax tl [string length $type]
	    if {$type ne "choice" || [string length $dv] <= 12} {
		SetMax dl [string length $dv]
	    } elseif {![info exists dl]} {
		set dl 0
	    }
	}
    }
    set res $prefix
    list $nl $tl $dl
    foreach {name type dv help} $items {
	append res [string trimright [format "\n    %-*s %-*s %-*s %s" \
		$nl $name $tl $type $dl $dv $help]]
    }
    return $res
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
