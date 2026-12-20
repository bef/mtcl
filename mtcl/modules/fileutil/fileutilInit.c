/*
 * fileutilInit.c --
 *
 *	Init functions of the package tcl::fileutil: readFile, writeFile and
 *	foreachLine in C (fileutil.c). In an interpreter that is not safe the
 *	core has the commands already (tcl/generic/tclFileutilCore.c): they
 *	load this package on their first call and call its commands through
 *	the table stored here, so Fileutil_Init creates no commands, and one
 *	that a script redefined, renamed or deleted stays as it is. A safe
 *	interpreter gets the commands from Fileutil_SafeInit, which a stub
 *	file of the library ([::tcl::ModuleRequire tcl::fileutil]) runs
 *	there through the parent.
 */

#include "tclInt.h"
#include "tclslimcore.h"

/* Must match "version" in module.conf. */
#define FILEUTIL_PACKAGE_VERSION "1.0"

MODULE_SCOPE const TclFileutilCommand fileutilCommands[];

DLLEXPORT Tcl_LibraryInitProc Fileutil_Init;
DLLEXPORT Tcl_LibraryInitProc Fileutil_SafeInit;

int
Fileutil_Init(
    Tcl_Interp *interp)
{
    if (Tclslim_CoreInit(interp, "tcl::fileutil") != TCL_OK) {
	return TCL_ERROR;
    }

    /*
     * The core's commands find the table here (TclGetModuleHooks).
     */

    Tcl_SetAssocData(interp, "tcl::fileutil", NULL,
	    (void *)fileutilCommands);
    return Tcl_PkgProvideEx(interp, "tcl::fileutil",
	    FILEUTIL_PACKAGE_VERSION, NULL);
}

/*
 * Safe interpreters have no core commands for these names: each one is
 * created unless the interpreter has a command of that name already (a
 * script's own, or one from an earlier load). They open files only through
 * the interpreter's own [open], so they fail where the scripts fail.
 */

int
Fileutil_SafeInit(
    Tcl_Interp *interp)
{
    const TclFileutilCommand *cmdPtr;
    Tcl_CmdInfo info;

    if (Tclslim_CoreInit(interp, "tcl::fileutil") != TCL_OK) {
	return TCL_ERROR;
    }

    /*
     * Loading into a safe interpreter (TclModuleRequire) looks the table up
     * there, the first time in the process.
     */

    Tcl_SetAssocData(interp, "tcl::fileutil", NULL,
	    (void *)fileutilCommands);
    for (cmdPtr = fileutilCommands; cmdPtr->name != NULL; cmdPtr++) {
	if (Tcl_GetCommandInfo(interp, cmdPtr->name, &info)) {
	    continue;
	}
	if (cmdPtr->nreProc2 != NULL) {
	    Tcl_NRCreateCommand2(interp, cmdPtr->name, cmdPtr->objProc2,
		    cmdPtr->nreProc2, NULL, NULL);
	} else {
	    Tcl_CreateObjCommand2(interp, cmdPtr->name, cmdPtr->objProc2,
		    NULL, NULL);
	}
    }
    return Tcl_PkgProvideEx(interp, "tcl::fileutil",
	    FILEUTIL_PACKAGE_VERSION, NULL);
}
