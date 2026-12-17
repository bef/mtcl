# Fixture: a trimmed copy of tcllib's support/installation/modules.tcl.
proc Exclude     {m} {global excluded ; lappend excluded $m ; return }
proc Application {a} {global apps     ; lappend apps     $a ; return }
proc Module  {m pkg doc exa} {
    global modules guide
    lappend   modules $m
    set guide($m,pkg) $pkg
    set guide($m,doc) $doc
    set guide($m,exa) $exa
    return
}
set excluded [list]
set modules  [list]
set apps     [list]
array set guide {}
Module  alpha   _tcl _man _null
Module  beta    _tcl _man _null
Module  delta   _tcl _man _null
Module  epsilon _tcl _man _null
Module  gamma   _tcl _man _null
