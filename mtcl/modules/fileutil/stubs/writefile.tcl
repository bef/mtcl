# The library's writefile.tcl when the module fileutil is built: loads tcl::fileutil (modules/fileutil)
# and creates writeFile again if its name is free, as sourcing the script would.
::tcl::ModuleRequire tcl::fileutil ::writeFile
