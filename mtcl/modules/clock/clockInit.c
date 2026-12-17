/*
 * clockInit.c --
 *
 *	Init function of the package tcl::clock: the format/scan engine of
 *	[clock], built from the core's tclClock.c with TCL_MOD_CLOCK and
 *	BUILD_clock (see module.conf). The core's lazy commands load it on the
 *	first call of [clock format], [clock scan], [clock add] or one of the
 *	helpers clock.tcl calls.
 */

#include "tclInt.h"
#include "tclslimcore.h"
#include "tclTomMath.h"

/* Must match "version" in module.conf. */
#define CLOCK_PACKAGE_VERSION "1.0"

MODULE_SCOPE void	TclClockEngineInit(Tcl_Interp *interp);

DLLEXPORT Tcl_LibraryInitProc Clock_Init;
DLLEXPORT Tcl_LibraryInitProc Clock_SafeInit;

#ifdef USE_TCL_STUBS
/*
 * Shared build: the core's object types and empty string for the macros of
 * clockStubs.h, taken from objects the core makes, and the core functions
 * that no stubs table has, from the core's table (TclClockCore).
 */

const Tcl_ObjType *clockStubsIntType = NULL;
const Tcl_ObjType *clockStubsBignumType = NULL;
const Tcl_ObjType *clockStubsListType = NULL;
char *clockStubsEmptyString = NULL;
const TclClockCore *clockStubsCore = NULL;

int
ClockStubsInit(
    Tcl_Interp *interp)
{
    Tcl_Obj *objPtr;
    mp_int big;
    const TclClockCore *corePtr;

    /*
     * The core functions that no stubs table has (TclClockInit stores the
     * table in every interpreter that is not safe).
     */

    corePtr = (const TclClockCore *)
	    Tcl_GetAssocData(interp, TCL_CLOCK_CORE_KEY, NULL);
    if (corePtr == NULL) {
	Tcl_SetObjResult(interp, Tcl_NewStringObj(
		"tcl::clock needs a Tcl core built with TCL_MOD_CLOCK",
		TCL_AUTO_LENGTH));
	Tcl_SetErrorCode(interp, "TCL", "PACKAGE", "CORE", (char *)NULL);
	return TCL_ERROR;
    }
    if (clockStubsIntType != NULL) {
	return TCL_OK;
    }
    clockStubsCore = corePtr;
    objPtr = Tcl_NewObj();
    clockStubsEmptyString = objPtr->bytes;
    Tcl_BounceRefCount(objPtr);
    objPtr = Tcl_NewWideIntObj(0);
    clockStubsIntType = objPtr->typePtr;
    Tcl_BounceRefCount(objPtr);
    if (mp_init_u64(&big, UINT64_MAX) != MP_OKAY) {
	Tcl_Panic("tcl::clock: out of memory");
    }
    objPtr = Tcl_NewBignumObj(&big);
    clockStubsBignumType = objPtr->typePtr;
    Tcl_BounceRefCount(objPtr);
    clockStubsListType = Tcl_GetObjType("list");
    if (clockStubsEmptyString == NULL || clockStubsIntType == NULL
	    || clockStubsBignumType == NULL || clockStubsListType == NULL) {
	Tcl_Panic("tcl::clock: core object types not found");
    }
    return TCL_OK;
}
#endif /* USE_TCL_STUBS */

int
Clock_Init(
    Tcl_Interp *interp)
{
    /*
     * The engine uses the core's internal structures, so it only works with
     * the Tcl it was built for.
     */

    if (Tclslim_CoreInit(interp, "tcl::clock") != TCL_OK) {
	return TCL_ERROR;
    }
#ifdef USE_TCL_STUBS
    if (Tcl_TomMath_InitStubs(interp, TCL_PATCH_LEVEL) == NULL) {
	return TCL_ERROR;
    }
    if (ClockStubsInit(interp) != TCL_OK) {
	return TCL_ERROR;
    }
#endif
    TclClockEngineInit(interp);
    return Tcl_PkgProvideEx(interp, "tcl::clock", CLOCK_PACKAGE_VERSION, NULL);
}

/*
 * Safe interpreters get [clock] as an alias to their parent's (see
 * tclInterp.c), so they never load the engine themselves.
 */

int
Clock_SafeInit(
    Tcl_Interp *interp)
{
    Tcl_SetObjResult(interp, Tcl_NewStringObj(
	    "tcl::clock: safe interpreters use their parent's [clock]", -1));
    Tcl_SetErrorCode(interp, "TCL", "PACKAGE", "UNSAFE", (char *)NULL);
    return TCL_ERROR;
}
