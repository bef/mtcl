if {![package vsatisfies [package provide Tcl] 8.5 9]} {return}
package ifneeded alpha 1.2 [list source [file join $dir alpha.tcl]]
