/*
 * refchanStubs.h --
 *
 *	Included by the shared build of the module refchan (refchanInt.h,
 *	with USE_TCL_STUBS). The sources are core code and use internal names
 *	that no stubs table has: this header maps them to the public API, and
 *	the three core functions the package cannot do without to the table
 *	the core hands over (refchanCorePtr, see refchanInit.c), so that
 *	refchan.so needs nothing from Tcl but the stubs tables. The static
 *	build doesn't use it: there the sources call the core directly.
 */

#ifndef REFCHAN_STUBS_H
#define REFCHAN_STUBS_H

#include "tclInt.h"

/* Core functions, from the core (TclRefchanCore). */
MODULE_SCOPE const TclRefchanCore *refchanCorePtr;
#undef TclChannelPreserve
#define TclChannelPreserve(chan)	(refchanCorePtr->channelPreserve(chan))
#undef TclChannelRelease
#define TclChannelRelease(chan)		(refchanCorePtr->channelRelease(chan))
#undef TclInThreadExit
#define TclInThreadExit()		(refchanCorePtr->inThreadExit())

/* Macros on core types and allocators: the public API instead. */
#undef TclNewObj
#define TclNewObj(objPtr) \
    ((objPtr) = Tcl_NewObj())
#undef TclNewLiteralStringObj
#define TclNewLiteralStringObj(objPtr, sLiteral) \
    ((objPtr) = Tcl_NewStringObj((sLiteral), sizeof(sLiteral "") - 1))
#undef TclNewIntObj
#define TclNewIntObj(objPtr, w) \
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
#undef TclDStringAppendLiteral
#define TclDStringAppendLiteral(dsPtr, sLiteral) \
    Tcl_DStringAppend((dsPtr), (sLiteral), sizeof(sLiteral "") - 1)

/* A copy of a list (NULL and an error if it is none). */
static inline Tcl_Obj *
RefchanStubsListObjCopy(
    Tcl_Interp *interp,
    Tcl_Obj *listObj)
{
    Tcl_Size length;

    if (Tcl_ListObjLength(interp, listObj, &length) != TCL_OK) {
	return NULL;
    }
    return Tcl_DuplicateObj(listObj);
}
#define TclListObjCopy	RefchanStubsListObjCopy

static inline char *
RefchanStubsDStringAppendObj(
    Tcl_DString *dsPtr,
    Tcl_Obj *objPtr)
{
    Tcl_Size length;
    const char *bytes = Tcl_GetStringFromObj(objPtr, &length);

    return Tcl_DStringAppend(dsPtr, bytes, length);
}
#define TclDStringAppendObj	RefchanStubsDStringAppendObj

#endif /* REFCHAN_STUBS_H */
