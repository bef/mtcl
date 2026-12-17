/*
 * Extension for tools/loadtest.sh that uses TclOO through its stubs table.
 * Tcl_OOInitStubs does "package require tcl::oo" in the interpreter (and
 * "package require TclOO" if that fails, tclOOStubLib.c), so this loads the
 * TclOO module on first use (also in a safe interpreter). Defines
 * the command "ootest", which looks up the object ::oo::class and returns
 * "ok: " plus its name. Stubs build only: Tcl 9 has no direct-link API for
 * TclOO.
 */
#include <tcl.h>
#include <tclOO.h>

static int
OotestCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    Tcl_Obj *nameObj, *resultObj;
    Tcl_Object object;
    Tcl_Class cls;

    (void)clientData;
    if (objc != 1) {
	Tcl_WrongNumArgs(interp, 1, objv, NULL);
	return TCL_ERROR;
    }
    nameObj = Tcl_NewStringObj("oo::class", -1);
    Tcl_IncrRefCount(nameObj);
    object = Tcl_GetObjectFromObj(interp, nameObj);
    Tcl_DecrRefCount(nameObj);
    if (object == NULL) {
	return TCL_ERROR;
    }
    cls = Tcl_GetObjectAsClass(object);
    if (cls == NULL) {
	Tcl_SetObjResult(interp, Tcl_NewStringObj("oo::class is not a class", -1));
	return TCL_ERROR;
    }
    /* The name object belongs to the TclOO object; append a copy. */
    resultObj = Tcl_NewStringObj("ok: ", -1);
    Tcl_AppendObjToObj(resultObj,
	    Tcl_GetObjectName(interp, Tcl_GetClassAsObject(cls)));
    Tcl_SetObjResult(interp, resultObj);
    return TCL_OK;
}

static int
OotestSetup(
    Tcl_Interp *interp)
{
    if (Tcl_InitStubs(interp, "9.0", 0) == NULL) {
	return TCL_ERROR;
    }
    if (Tcl_OOInitStubs(interp) == NULL) {
	return TCL_ERROR;
    }
    Tcl_CreateObjCommand2(interp, "ootest", OotestCmd, NULL, NULL);
    return TCL_OK;
}

DLLEXPORT int
Ootest_Init(
    Tcl_Interp *interp)
{
    return OotestSetup(interp);
}

DLLEXPORT int
Ootest_SafeInit(
    Tcl_Interp *interp)
{
    return OotestSetup(interp);
}
