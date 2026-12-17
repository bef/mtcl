/*
 * Extension for tools/loadtest.sh (stubs only): calls Tcl_OpenTcpClient
 * without an interpreter, as a C embedder may. Defines the command
 * "socktest port", which connects to 127.0.0.1:port and returns "connected",
 * or "NULL <errno name>" when the call fails. A failed call must set errno
 * (Tcl_GetErrno), also when the core's sockets are the module tcl::socket and
 * no interpreter has loaded it yet (tcl/unix/tclUnixSockCore.c).
 */
#include <tcl.h>

static int
SocktestCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    Tcl_Channel chan;
    int port;

    (void)clientData;
    if (objc != 2) {
	Tcl_WrongNumArgs(interp, 1, objv, "port");
	return TCL_ERROR;
    }
    if (Tcl_GetIntFromObj(interp, objv[1], &port) != TCL_OK) {
	return TCL_ERROR;
    }
    Tcl_SetErrno(0);
    chan = Tcl_OpenTcpClient(NULL, port, "127.0.0.1", NULL, 0, 0);
    if (chan == NULL) {
	Tcl_SetObjResult(interp, Tcl_ObjPrintf("NULL %s",
		Tcl_GetErrno() ? Tcl_ErrnoId() : "errno=0"));
	return TCL_OK;
    }
    Tcl_Close(NULL, chan);
    Tcl_SetObjResult(interp, Tcl_NewStringObj("connected", -1));
    return TCL_OK;
}

DLLEXPORT int
Socktest_Init(
    Tcl_Interp *interp)
{
    if (Tcl_InitStubs(interp, "9.0", 0) == NULL) {
	return TCL_ERROR;
    }
    Tcl_CreateObjCommand2(interp, "socktest", SocktestCmd, NULL, NULL);
    return Tcl_PkgProvide(interp, "Socktest", "1.0");
}
