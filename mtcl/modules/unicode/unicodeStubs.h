/*
 * unicodeStubs.h --
 *
 *	Included before each source of the shared build of the module unicode
 *	(module.conf: shared_cflags = -include unicodeStubs.h). tclGrapheme.c
 *	is core code and uses three internal names that no stubs table has;
 *	this header maps them to the public API or to a copy, so that
 *	unicode.so needs nothing from Tcl but the stubs tables. The static
 *	build doesn't use it: there tclGrapheme.c calls the core directly.
 */

#ifndef UNICODE_STUBS_H
#define UNICODE_STUBS_H

#include "tclInt.h"

/* Tcl_NewObj instead of the core's allocator. */
#undef TclNewObj
#define TclNewObj(objPtr) \
    ((objPtr) = Tcl_NewObj())

/* Without the shortcut for the core's integer type. */
#undef TclGetIntForIndexM
#define TclGetIntForIndexM(interp, objPtr, endValue, idxPtr) \
    Tcl_GetIntForIndex((interp), (objPtr), (endValue), (idxPtr))

/* String of an abstract list: a copy in unicodeInit.c. */
#define TclAbstractListUpdateString UnicodeStubsUpdateString
MODULE_SCOPE void UnicodeStubsUpdateString(Tcl_Obj *objPtr);

#endif /* UNICODE_STUBS_H */
