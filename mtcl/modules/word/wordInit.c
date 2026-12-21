/*
 * wordInit.c --
 *
 *	Init functions of the package tcl::word: the commands of
 *	tcl/library/word.tcl in C (word.c). The core has no commands for it:
 *	the library's stub file (::tcl::ModuleRequire tcl::word) loads the
 *	package when one of them is autoloaded, and the init function creates
 *	each command whose name is still free, so that a proc of the script's
 *	own, or any other command under such a name, stays. The core does the
 *	same each time a stub file is sourced again (after a command was
 *	deleted, autoloading brings it back as sourcing word.tcl would), from
 *	the table that Setup stores as the package's hooks. Safe
 *	interpreters get the same commands from Word_SafeInit; they use no
 *	file and no process.
 */

#include "word.h"
#include "tclslimcore.h"

/* Must match "version" in module.conf. */
#define WORD_PACKAGE_VERSION "1.0"

/*
 * The commands: also the package's hooks, through which the core creates the
 * free ones again when a stub file is sourced again (tclPkg.c).
 */

static const TclModuleCommand wordCommands[] = {
    {"::tcl_wordBreakAfter", WordBreakAfterCmd, NULL},
    {"::tcl_wordBreakBefore", WordBreakBeforeCmd, NULL},
    {"::tcl_endOfWord", EndOfWordCmd, NULL},
    {"::tcl_startOfNextWord", StartOfNextWordCmd, NULL},
    {"::tcl_startOfPreviousWord", StartOfPreviousWordCmd, NULL},
    {NULL, NULL, NULL}
};

DLLEXPORT Tcl_LibraryInitProc Word_Init;
DLLEXPORT Tcl_LibraryInitProc Word_SafeInit;

/*
 * Setup --
 *	The variables and commands of library/word.tcl: ::tcl_wordchars and
 *	::tcl_nonwordchars unless they exist (the same on every platform), and
 *	each command that does not exist yet.
 */

static int
Setup(
    Tcl_Interp *interp)
{
    const TclModuleCommand *cmdPtr;
    Tcl_CmdInfo info;

    if (Tclslim_CoreInit(interp, "tcl::word") != TCL_OK) {
	return TCL_ERROR;
    }
    if (Tcl_GetVar2Ex(interp, "tcl_wordchars", NULL, TCL_GLOBAL_ONLY) == NULL
	    && Tcl_SetVar2(interp, "tcl_wordchars", NULL, "\\w",
		    TCL_GLOBAL_ONLY) == NULL) {
	return TCL_ERROR;
    }
    if (Tcl_GetVar2Ex(interp, "tcl_nonwordchars", NULL, TCL_GLOBAL_ONLY) == NULL
	    && Tcl_SetVar2(interp, "tcl_nonwordchars", NULL, "\\W",
		    TCL_GLOBAL_ONLY) == NULL) {
	return TCL_ERROR;
    }
    Tcl_SetAssocData(interp, "tcl::word", NULL, (void *) wordCommands);
    for (cmdPtr = wordCommands; cmdPtr->name != NULL; cmdPtr++) {
	if (!Tcl_GetCommandInfo(interp, cmdPtr->name, &info)) {
	    Tcl_CreateObjCommand2(interp, cmdPtr->name, cmdPtr->objProc2, NULL,
		    NULL);
	}
    }
    return Tcl_PkgProvideEx(interp, "tcl::word", WORD_PACKAGE_VERSION, NULL);
}

int
Word_Init(
    Tcl_Interp *interp)
{
    return Setup(interp);
}

int
Word_SafeInit(
    Tcl_Interp *interp)
{
    return Setup(interp);
}
