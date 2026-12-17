/*
 * Extension for tools/loadtest.sh (stubs only): calls Tcl_GetEncoding
 * without an interpreter, as a C embedder may. Defines the command
 * "enctest name", which returns "found" if Tcl_GetEncoding(NULL, name)
 * returns an encoding (freed at once), else "NULL". When the encodings read
 * from files are the module tcl::encoding, such a call finds them only once
 * some interpreter has loaded the package (tcl/generic/tclEncodingCore.c).
 */
#include <tcl.h>

static int
EnctestCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    Tcl_Encoding encoding;

    (void)clientData;
    if (objc != 2) {
	Tcl_WrongNumArgs(interp, 1, objv, "name");
	return TCL_ERROR;
    }
    encoding = Tcl_GetEncoding(NULL, Tcl_GetString(objv[1]));
    if (encoding != NULL) {
	Tcl_FreeEncoding(encoding);
    }
    Tcl_SetObjResult(interp, Tcl_NewStringObj(encoding ? "found" : "NULL", -1));
    return TCL_OK;
}

DLLEXPORT int
Enctest_Init(
    Tcl_Interp *interp)
{
    if (Tcl_InitStubs(interp, "9.0", 0) == NULL) {
	return TCL_ERROR;
    }
    Tcl_CreateObjCommand2(interp, "enctest", EnctestCmd, NULL, NULL);
    return Tcl_PkgProvide(interp, "Enctest", "1.0");
}
