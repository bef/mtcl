# The library's foreachline.tcl when the module fileutil is built: loads tcl::fileutil (modules/fileutil)
# and creates foreachLine again if its name is free, as sourcing the script would.
::tcl::ModuleRequire tcl::fileutil ::foreachLine
