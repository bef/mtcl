/*
 * regexpStubs.h --
 *
 *	Included by the shared build of the module regexp (regexpInt.h, with
 *	USE_TCL_STUBS). The sources are core code and use internal names that
 *	no stubs table has: this header maps them to the public API, and the
 *	core functions the package cannot do without to the table the core
 *	hands over (regexpCorePtr, see regexpInit.c), so that regexp.so needs
 *	nothing from Tcl but the stubs tables. The static build doesn't use
 *	it: there the sources call the core directly.
 */

#ifndef REGEXP_STUBS_H
#define REGEXP_STUBS_H

#include "tclInt.h"

/* Core functions, from the core (TclRegexpCore). */
MODULE_SCOPE const TclRegexpCore *regexpCorePtr;
#undef TclReToGlob
#define TclReToGlob(interp, reStr, reStrLen, dsPtr, flagsPtr, quantPtr) \
    (regexpCorePtr->reToGlob((interp), (reStr), (reStrLen), (dsPtr), \
	    (flagsPtr), (quantPtr)))
#undef TclStringMatchObj
#define TclStringMatchObj(stringObj, patternObj, flags) \
    (regexpCorePtr->stringMatchObj((stringObj), (patternObj), (flags)))
#undef TclpGetCStackLimit
#define TclpGetCStackLimit() \
    (regexpCorePtr->getCStackLimit())

/* Macros on core types and allocators: the public API instead. */
#undef TclNewObj
#define TclNewObj(objPtr) \
    ((objPtr) = Tcl_NewObj())
#undef TclNewIndexObj
#define TclNewIndexObj(objPtr, w) \
    ((objPtr) = Tcl_NewWideIntObj((Tcl_WideInt)(w)))
#undef TclDecrRefCount
#define TclDecrRefCount(objPtr) \
    Tcl_DecrRefCount(objPtr)
#undef TclGetString
#define TclGetString(objPtr) \
    Tcl_GetString(objPtr)
#undef TclGetStringFromObj
#define TclGetStringFromObj(objPtr, lenPtr) \
    Tcl_GetStringFromObj((objPtr), (lenPtr))
#undef TclFetchInternalRep
#define TclFetchInternalRep(objPtr, typePtr) \
    Tcl_FetchInternalRep((objPtr), (typePtr))

#endif /* REGEXP_STUBS_H */
