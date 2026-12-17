package require Tcl 8.5 9
package require beta 1
catch {package require critcl}
package provide alpha 1.2
proc ::alpha {} {return [beta]}
