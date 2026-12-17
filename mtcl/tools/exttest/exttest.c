/*
 * Minimal extension for tools/loadtest.sh. Built twice: with -DUSE_TCL_STUBS
 * (calls Tcl through the stubs table) and without (calls the Tcl_* symbols
 * that tclsh exports). Defines the command "exttest", which returns the build
 * kind, and provides the package "Exttest".
 */
#include <tcl.h>

#ifndef EXTTEST_KIND		/* loadtest.sh -i: -DEXTTEST_KIND='"linked"' */
#   ifdef USE_TCL_STUBS
#	define EXTTEST_KIND "stubs"
#   else
#	define EXTTEST_KIND "direct"
#   endif
#endif

static int
ExttestCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    (void)clientData;
    if (objc != 1) {
	Tcl_WrongNumArgs(interp, 1, objv, NULL);
	return TCL_ERROR;
    }
    Tcl_SetObjResult(interp, Tcl_NewStringObj(EXTTEST_KIND, -1));
    return TCL_OK;
}

DLLEXPORT int
Exttest_Init(
    Tcl_Interp *interp)
{
#ifdef USE_TCL_STUBS
    if (Tcl_InitStubs(interp, "9.0", 0) == NULL) {
	return TCL_ERROR;
    }
#endif
    Tcl_CreateObjCommand2(interp, "exttest", ExttestCmd, NULL, NULL);
    return Tcl_PkgProvide(interp, "Exttest", "1.0");
}
