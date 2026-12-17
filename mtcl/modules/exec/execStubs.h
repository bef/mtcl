/*
 * execStubs.h --
 *
 *	Included by the shared build of the module exec (execInt.h, with
 *	USE_TCL_STUBS). The sources are core code and use internal names that
 *	no stubs table has: this header maps them to the public API, and the
 *	core functions the package cannot do without to the table the core
 *	hands over (execCorePtr, see execInit.c), so that exec.so needs
 *	nothing from Tcl but the stubs tables. The static build doesn't use
 *	it: there the sources call the core directly.
 */

#ifndef EXEC_STUBS_H
#define EXEC_STUBS_H

#include "tclInt.h"

/* Core functions, from the core (TclExecCore). */
MODULE_SCOPE const TclExecCore *execCorePtr;
#undef TclChanCaughtErrorBypass
#define TclChanCaughtErrorBypass(interp, chan) \
    (execCorePtr->chanCaughtErrorBypass((interp), (chan)))
#undef TclUnixSetBlockingMode
#define TclUnixSetBlockingMode(fd, mode) \
    (execCorePtr->unixSetBlockingMode((fd), (mode)))

/*
 * The package's map of [tcl::process] subcommands is only read for their
 * functions: the core's own map has the compile functions.
 */
#define TclCompileBasic0ArgCmd		NULL
#define TclCompileBasicMin0ArgCmd	NULL
#define TclCompileBasic0Or1ArgCmd	NULL

/* Macros on core types and allocators: the public API instead. */
#undef TclNewObj
#define TclNewObj(objPtr) \
    ((objPtr) = Tcl_NewObj())
#undef TclNewIntObj
#define TclNewIntObj(objPtr, w) \
    ((objPtr) = Tcl_NewWideIntObj((Tcl_WideInt)(w)))
#undef TclNewLiteralStringObj
#define TclNewLiteralStringObj(objPtr, sLiteral) \
    ((objPtr) = Tcl_NewStringObj((sLiteral), sizeof(sLiteral "") - 1))
#undef TclDecrRefCount
#define TclDecrRefCount(objPtr) \
    Tcl_DecrRefCount(objPtr)
#undef TclGetString
#define TclGetString(objPtr) \
    Tcl_GetString(objPtr)
#undef TclGetStringFromObj
#define TclGetStringFromObj(objPtr, lenPtr) \
    Tcl_GetStringFromObj((objPtr), (lenPtr))
#undef TclListObjGetElements
#define TclListObjGetElements(interp, listObj, objcPtr, objvPtr) \
    Tcl_ListObjGetElements((interp), (listObj), (objcPtr), (objvPtr))
#undef TclListObjLength
#define TclListObjLength(interp, listObj, lenPtr) \
    Tcl_ListObjLength((interp), (listObj), (lenPtr))
#undef TclGetIntFromObj
#define TclGetIntFromObj(interp, objPtr, intPtr) \
    Tcl_GetIntFromObj((interp), (objPtr), (intPtr))
#undef TclGetWideIntFromObj
#define TclGetWideIntFromObj(interp, objPtr, widePtr) \
    Tcl_GetWideIntFromObj((interp), (objPtr), (widePtr))

#endif /* EXEC_STUBS_H */
