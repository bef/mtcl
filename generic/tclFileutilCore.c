/*
 * tclFileutilCore.c --
 *
 *	The core's part of readFile, writeFile and foreachLine when they are
 *	the package tcl::fileutil (TCL_MOD_FILEUTIL), in place of the script
 *	library's readfile.tcl, writefile.tcl and foreachline.tcl: every
 *	interpreter that is not safe gets the three commands at creation, so
 *	their first use does not autoload. Each one forwards its calls to the
 *	package's command of the same name, which it finds in the package's
 *	table of commands (its hooks, TclGetModuleHooks), loading the package
 *	on the first call. The package itself creates no commands in such an
 *	interpreter, so a command that a script redefined, renamed or deleted
 *	stays as the script left it, also when another of them loads the
 *	package; only autoloading the command's own stub file creates it again
 *	if its name is free (TclFileutilCreateCommand, called by
 *	[::tcl::ModuleRequire tcl::fileutil <name>]), as sourcing its script
 *	file again would. Safe interpreters get no commands here
 *	(TclFileutilMakeSafe); the package's SafeInit creates them there.
 *
 * Copyright © 2026 The Tcl Core Team.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

#include "tclInt.h"

#ifdef TCL_MOD_FILEUTIL

/*
 * The package's table of commands (TclModuleCommand, ended by an entry
 * without a name), the same in every interpreter, cached for the process.
 */

static const void *fileutilHooks = NULL;

const TclModule tclFileutilModule = {
    "tcl::fileutil", "Fileutil", &fileutilHooks, NULL
};

/*
 * The commands, in the order of the package's table.
 */

static const char *const fileutilNames[] = {
    "::foreachLine", "::readFile", "::writeFile", NULL
};

static Tcl_ObjCmdProc2 FileutilObjCmd;
static Tcl_ObjCmdProc2 FileutilNRObjCmd;

/*
 *----------------------------------------------------------------------
 *
 * TclFileutilInit --
 *
 *	Called by Tcl_CreateInterp: creates the forwarding commands in an
 *	interpreter that is not safe (yet: see TclFileutilMakeSafe).
 *
 * Results:
 *	None.
 *
 * Side effects:
 *	Creates commands.
 *
 *----------------------------------------------------------------------
 */

void
TclFileutilInit(
    Tcl_Interp *interp)
{
    size_t i;

    if (Tcl_IsSafe(interp)) {
	return;
    }
    for (i = 0; fileutilNames[i] != NULL; i++) {
	Tcl_NRCreateCommand2(interp, fileutilNames[i], FileutilObjCmd,
		FileutilNRObjCmd, INT2PTR(i), NULL);
    }
}

/*
 *----------------------------------------------------------------------
 *
 * TclFileutilCreateCommand --
 *
 *	Called by [::tcl::ModuleRequire tcl::fileutil <name>], the line of the
 *	command's stub file, when the name is free: in an interpreter that is
 *	not safe, creates the forwarding command of that name again, as
 *	TclFileutilInit did.
 *
 * Results:
 *	1 if it created the command; 0 in a safe interpreter (which gets the
 *	package's own command instead) or for a name it does not know.
 *
 * Side effects:
 *	May create a command.
 *
 *----------------------------------------------------------------------
 */

int
TclFileutilCreateCommand(
    Tcl_Interp *interp,
    const char *name)
{
    size_t i;

    if (Tcl_IsSafe(interp)) {
	return 0;
    }
    for (i = 0; fileutilNames[i] != NULL; i++) {
	if (strcmp(fileutilNames[i], name) == 0) {
	    Tcl_NRCreateCommand2(interp, fileutilNames[i], FileutilObjCmd,
		    FileutilNRObjCmd, INT2PTR(i), NULL);
	    return 1;
	}
    }
    return 0;
}

/*
 *----------------------------------------------------------------------
 *
 * TclFileutilMakeSafe --
 *
 *	Called when an interpreter is made safe ([interp create -safe] makes
 *	it safe after Tcl_CreateInterp): deletes the forwarding commands that
 *	are still there, so that a safe interpreter has none.
 *
 * Results:
 *	None.
 *
 * Side effects:
 *	Deletes commands.
 *
 *----------------------------------------------------------------------
 */

void
TclFileutilMakeSafe(
    Tcl_Interp *interp)
{
    Tcl_CmdInfo info;
    size_t i;

    for (i = 0; fileutilNames[i] != NULL; i++) {
	if (Tcl_GetCommandInfo(interp, fileutilNames[i], &info)
		&& info.objProc2 == FileutilObjCmd) {
	    Tcl_DeleteCommand(interp, fileutilNames[i]);
	}
    }
}

/*
 *----------------------------------------------------------------------
 *
 * FindCommand --
 *
 *	The package's entry for a forwarding command (its client data is the
 *	index into fileutilNames), after loading the package if needed.
 *
 * Results:
 *	The entry, or NULL with the error in interp.
 *
 * Side effects:
 *	May load the package.
 *
 *----------------------------------------------------------------------
 */

static const TclModuleCommand *
FindCommand(
    Tcl_Interp *interp,
    void *clientData)
{
    size_t i, index = PTR2INT(clientData);
    const TclModuleCommand *cmds = (const TclModuleCommand *)
	    TclGetModuleHooks(interp, &tclFileutilModule);

    if (cmds == NULL) {
	return NULL;
    }
    for (i = 0; cmds[i].name != NULL; i++) {
	if (i == index && strcmp(cmds[i].name, fileutilNames[i]) == 0) {
	    return &cmds[i];
	}
    }
    Tcl_SetObjResult(interp, Tcl_ObjPrintf(
	    "package tcl::fileutil has no command \"%s\"",
	    fileutilNames[index]));
    Tcl_SetErrorCode(interp, "TCL", "PACKAGE", "HOOKS", (char *)NULL);
    return NULL;
}

static int
FileutilObjCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    const TclModuleCommand *cmdPtr = FindCommand(interp, clientData);

    if (cmdPtr == NULL) {
	return TCL_ERROR;
    }
    return cmdPtr->objProc2(NULL, interp, objc, objv);
}

static int
FileutilNRObjCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    const TclModuleCommand *cmdPtr = FindCommand(interp, clientData);

    if (cmdPtr == NULL) {
	return TCL_ERROR;
    }
    if (cmdPtr->nreProc2 != NULL) {
	return cmdPtr->nreProc2(NULL, interp, objc, objv);
    }
    return cmdPtr->objProc2(NULL, interp, objc, objv);
}
#endif /* TCL_MOD_FILEUTIL */

/*
 * Local Variables:
 * mode: c
 * c-basic-offset: 4
 * fill-column: 78
 * End:
 */
