/*
 * wordInit.c --
 *
 *	Init functions of the package tcl::word: the commands of
 *	tcl/library/word.tcl in C (word.c). The core has no commands for it:
 *	the library's stub file (::tcl::ModuleRequire tcl::word) loads the
 *	package when one of them is autoloaded. The init functions create each
 *	command whose name is still free, so that a proc of the script's own,
 *	or any other command under such a name, stays, and set the variables
 *	of word.tcl unless they exist; but not in an interpreter that loads the
 *	package only to put it into a safe child (TCL_MODULE_FOR_CHILD_KEY),
 *	which gets nothing it did not ask for. The core does the same as the
 *	init each time the stub file is sourced, also again after a command
 *	was deleted (autoloading brings it back as sourcing word.tcl would),
 *	from the table that Setup stores as the package's hooks. Safe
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
 *	Stores the table of commands as the package's hooks and, unless the
 *	core loads the package here only for a safe child (in Word_Init, with
 *	TCL_MODULE_FOR_CHILD_KEY naming this package; the child's SafeInit
 *	does the rest there), does what library/word.tcl does: sets
 *	::tcl_wordchars and ::tcl_nonwordchars unless they exist (the same on
 *	every platform), and creates each command that does not exist yet.
 */

static int
Setup(
    Tcl_Interp *interp,
    int mayBeForChild)		/* 1 for Word_Init, 0 for Word_SafeInit. */
{
    const TclModuleCommand *cmdPtr;
    const char *pkg;
    int forChild = 0;

    if (Tclslim_CoreInit(interp, "tcl::word") != TCL_OK) {
	return TCL_ERROR;
    }
    Tcl_SetAssocData(interp, "tcl::word", NULL, (void *) wordCommands);
    if (mayBeForChild) {
	pkg = (const char *) Tcl_GetAssocData(interp,
		TCL_MODULE_FOR_CHILD_KEY, NULL);
	forChild = (pkg != NULL && strcmp(pkg, "tcl::word") == 0);
    }
    if (!forChild) {
	if (Tcl_GetVar2Ex(interp, "tcl_wordchars", NULL,
		TCL_GLOBAL_ONLY) == NULL && Tcl_SetVar2(interp,
		"tcl_wordchars", NULL, "\\w", TCL_GLOBAL_ONLY) == NULL) {
	    return TCL_ERROR;
	}
	if (Tcl_GetVar2Ex(interp, "tcl_nonwordchars", NULL,
		TCL_GLOBAL_ONLY) == NULL && Tcl_SetVar2(interp,
		"tcl_nonwordchars", NULL, "\\W", TCL_GLOBAL_ONLY) == NULL) {
	    return TCL_ERROR;
	}
	for (cmdPtr = wordCommands; cmdPtr->name != NULL; cmdPtr++) {
	    TclCreateModuleCommand(interp, cmdPtr);
	}
    }
    return Tcl_PkgProvideEx(interp, "tcl::word", WORD_PACKAGE_VERSION, NULL);
}

int
Word_Init(
    Tcl_Interp *interp)
{
    return Setup(interp, 1);
}

int
Word_SafeInit(
    Tcl_Interp *interp)
{
    return Setup(interp, 0);
}
