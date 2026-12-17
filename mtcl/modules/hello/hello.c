/*
 * hello.c --
 *
 *	Template module for the mtcl SDK: two commands in the
 *	namespace ::hello and a counter per interpreter.
 *
 *	    hello::greet ?name?   returns "Hello, <name>!" (default: world)
 *	    hello::count          how often greet was called in this interp
 */

#include "tclslim.h"

typedef struct {
    Tcl_WideInt calls;
} HelloData;

static int
GreetCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    HelloData *data = (HelloData *) clientData;

    if (objc > 2) {
	Tcl_WrongNumArgs(interp, 1, objv, "?name?");
	return TCL_ERROR;
    }
    if (objc == 2 && Tcl_GetCharLength(objv[1]) == 0) {
	return Tclslim_Error(interp, Tcl_NewStringObj("empty name", -1),
		Tcl_NewStringObj("HELLO EMPTY", -1));
    }
    data->calls++;
    Tcl_SetObjResult(interp, Tcl_ObjPrintf("Hello, %s!",
	    objc == 2 ? Tcl_GetString(objv[1]) : "world"));
    return TCL_OK;
}

static int
CountCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    HelloData *data = (HelloData *) clientData;

    if (objc != 1) {
	Tcl_WrongNumArgs(interp, 1, objv, NULL);
	return TCL_ERROR;
    }
    Tcl_SetObjResult(interp, Tcl_NewWideIntObj(data->calls));
    return TCL_OK;
}

static const Tclslim_Command commands[] = {
    {"greet", GreetCmd, 1},
    {"count", CountCmd, 1},
    {NULL, NULL, 0}
};

static int
Setup(
    Tcl_Interp *interp,
    int safe)
{
    HelloData *data = (HelloData *) Tclslim_InterpData(interp, "hello",
	    sizeof(HelloData), NULL);

    (void) safe;
    if (Tclslim_CreateCommands(interp, "::hello", commands, data) == NULL) {
	return TCL_ERROR;
    }
    return Tcl_PkgProvideEx(interp, "hello", "1.0", NULL);
}

TCLSLIM_INIT(Hello, Setup)
