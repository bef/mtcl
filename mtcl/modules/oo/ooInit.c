/*
 * ooInit.c --
 *
 *	The package tcl::oo: TclOO (oo_*.c), the table of functions through
 *	which the core's TclOO instructions and [disassemble] call it
 *	(TclOOHooks), and the init function, which sets up TclOO in an
 *	interpreter. The core loads the package on first use (tclOOCore.c).
 */

#include "ooInt.h"
#include "tclslimcore.h"

DLLEXPORT Tcl_LibraryInitProc Oo_Init;
DLLEXPORT Tcl_LibraryInitProc Oo_SafeInit;

const TclOOCore *ooCorePtr = NULL;

/*
 * TclOO's stubs table (oo_stubinit.c), the client data of the packages.
 */

MODULE_SCOPE const TclOOStubs tclOOStubs;

/*
 * Guards ooCorePtr and typesRegistered, which hold the same values in
 * every interpreter and thread.
 */

TCL_DECLARE_MUTEX(ooInitMutex)
static int typesRegistered = 0;

static const TclOOHooks ooHooks = {
    Tcl_GetObjectFromObj,
    TclOOGetClassFromObj,
    TclOOObjectName,
    TclOOContextTypeName,
    TclOOGetProcFromMethod
};

/*
 * The error when the interpreter is deleted while TclOO is set up in it.
 */

static int
InterpDeleted(
    Tcl_Interp *interp)
{
    Tcl_SetObjResult(interp, Tcl_NewStringObj(
	    "interpreter deleted while setting up TclOO", TCL_AUTO_LENGTH));
    Tcl_SetErrorCode(interp, "TCL", "IDELETE", (char *)NULL);
    return TCL_ERROR;
}

/*
 * Sets up TclOO in an interpreter that doesn't have it yet.
 */

static int
SetUp(
    Tcl_Interp *interp,
    const TclOOCore *corePtr)
{
    int code;

    /*
     * A script run while the package was found may have deleted the
     * interpreter; TclOO can't be set up there (Tcl_CreateObjCommand
     * creates nothing in it). beginInit runs no script, but check anyway.
     * TclOOInit runs a script ([package ifneeded]), and so may endInit
     * (delete traces of imports it deletes). beginInit refuses while a
     * command in TclOO's namespaces is being renamed, changing nothing (a
     * later first use works).
     */

    if (Tcl_InterpDeleted(interp)) {
	return InterpDeleted(interp);
    }
    if (corePtr->beginInit(interp, &ooHooks) != TCL_OK) {
	return TCL_ERROR;
    }
    if (Tcl_InterpDeleted(interp)) {
	corePtr->endInit(interp);
	return InterpDeleted(interp);
    }
    code = TclOOInit(interp);
    corePtr->endInit(interp);
    if (code != TCL_OK) {
	return code;
    }
    if (Tcl_InterpDeleted(interp)) {
	return InterpDeleted(interp);
    }
    return TCL_OK;
}

int
Oo_Init(
    Tcl_Interp *interp)
{
    const TclOOCore *corePtr;
    Tcl_InterpState state;
    int code, present;

    /*
     * The sources use the core's internal structures, so the package only
     * works with the Tcl it was built for.
     */

    if (Tclslim_CoreInit(interp, "tcl::oo") != TCL_OK) {
	return TCL_ERROR;
    }
    corePtr = (const TclOOCore *)
	    Tcl_GetAssocData(interp, TCL_OO_CORE_KEY, NULL);
    if (corePtr == NULL) {
	Tcl_SetObjResult(interp, Tcl_NewStringObj(
		"tcl::oo needs a Tcl core built with TCL_MOD_OO",
		TCL_AUTO_LENGTH));
	Tcl_SetErrorCode(interp, "TCL", "PACKAGE", "CORE", (char *)NULL);
	return TCL_ERROR;
    }
    Tcl_MutexLock(&ooInitMutex);
    if (ooCorePtr == NULL) {
	ooCorePtr = corePtr;
    }
    Tcl_MutexUnlock(&ooInitMutex);

    if (((Interp *) interp)->objectFoundation != NULL) {
	/*
	 * [load {} Oo] again, or Oo_Init through another load path: TclOO
	 * is set up. It has provided the packages, unless TclOOInit failed
	 * after building TclOO (in its [package ifneeded] script); then
	 * provide them as TclOOInit would have, so that [package require]
	 * and Tcl_OOInitStubs work when tried again, and finish below.
	 */

	state = Tcl_SaveInterpState(interp, TCL_OK);
	present = Tcl_PkgPresentEx(interp, "tcl::oo", NULL, 0, NULL) != NULL;
	(void) Tcl_RestoreInterpState(interp, state);
	if (!present) {
#ifndef TCL_NO_DEPRECATED
	    Tcl_PkgProvideEx(interp, "TclOO", TCLOO_PATCHLEVEL, &tclOOStubs);
#endif
	    if (Tcl_PkgProvideEx(interp, "tcl::oo", TCLOO_PATCHLEVEL,
		    &tclOOStubs) != TCL_OK) {
		return TCL_ERROR;
	    }

	    /*
	     * Deletes ::tcl::OoLoad, now that tcl::oo is provided.
	     */

	    corePtr->endInit(interp);
	}
    } else {
	code = SetUp(interp, corePtr);
	if (code != TCL_OK) {
	    return code;
	}
    }

    Tcl_SetAssocData(interp, "tcl::oo", NULL, (void *)&ooHooks);

    /*
     * [info cmdtype] of TclOO's commands, as Tcl_CreateInterp registers
     * them in a core with TclOO built in.
     */

    Tcl_MutexLock(&ooInitMutex);
    if (!typesRegistered) {
	corePtr->registerCommandTypeName(TclOOPublicObjectCmd, "object");
	corePtr->registerCommandTypeName(TclOOPrivateObjectCmd,
		"privateObject");
	corePtr->registerCommandTypeName(TclOOMyClassObjCmd, "privateClass");
	typesRegistered = 1;
    }
    Tcl_MutexUnlock(&ooInitMutex);
    return TCL_OK;
}

/*
 * Safe interpreters have TclOO upstream too.
 */

int
Oo_SafeInit(
    Tcl_Interp *interp)
{
    return Oo_Init(interp);
}

/*
 * Local Variables:
 * mode: c
 * c-basic-offset: 4
 * fill-column: 78
 * End:
 */
