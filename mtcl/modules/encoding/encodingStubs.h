/*
 * encodingStubs.h --
 *
 *	Included by the shared build of the module encoding (encodingInt.h,
 *	with USE_TCL_STUBS). The source is core code and uses internal names
 *	that no stubs table has: this header maps them to the public API, so
 *	that encoding.so needs nothing from Tcl but the stubs tables and the
 *	table the core hands over (encodingInt.h). The static build doesn't
 *	use it: there the source calls the core directly.
 */

#ifndef ENCODING_STUBS_H
#define ENCODING_STUBS_H

#include "tclInt.h"

/* Macros on core types and allocators: the public API instead. */
#undef TclNewObj
#define TclNewObj(objPtr) \
    ((objPtr) = Tcl_NewObj())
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

#endif /* ENCODING_STUBS_H */
