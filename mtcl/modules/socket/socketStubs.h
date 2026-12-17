/*
 * socketStubs.h --
 *
 *	Included by the shared build of the module socket (socketInt.h, with
 *	USE_TCL_STUBS). The sources are core code and use internal names that
 *	no stubs table has: this header maps them to the public API, so that
 *	socket.so needs nothing from Tcl but the stubs tables and the table
 *	the core hands over (socketInt.h). The static build doesn't use it:
 *	there the sources call the core directly.
 */

#ifndef SOCKET_STUBS_H
#define SOCKET_STUBS_H

#include "tclInt.h"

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

#endif /* SOCKET_STUBS_H */
