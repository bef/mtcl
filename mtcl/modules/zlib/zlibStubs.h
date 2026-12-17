/*
 * zlibStubs.h --
 *
 *	Included by zlibBinding.c in the shared build of the module zlib,
 *	before tclZlib.c. tclZlib.c is core code and uses internal functions
 *	and macros that no stubs table has; this header maps each to the public
 *	API or to a copy, so that zlib.so needs nothing from Tcl but the stubs
 *	tables. The static build doesn't use it: there tclZlib.c calls the core
 *	directly.
 */

#ifndef ZLIB_STUBS_H
#define ZLIB_STUBS_H

#include "tclInt.h"

/* Object macros of tclInt.h that use the core's allocator or types. */

#undef TclNewObj
#define TclNewObj(objPtr) \
    ((objPtr) = Tcl_NewObj())
#undef TclNewLiteralStringObj
#define TclNewLiteralStringObj(objPtr, sLiteral) \
    ((objPtr) = Tcl_NewStringObj((sLiteral), sizeof(sLiteral "") - 1))
#undef TclNewStringObj
#define TclNewStringObj(objPtr, s, len) \
    ((objPtr) = Tcl_NewStringObj((s), (len)))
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

/* Internal functions: the public equivalent, or a copy. */

static inline int
ZlibStubsDictGet(
    Tcl_Interp *interp,
    Tcl_Obj *dictPtr,
    const char *key,
    Tcl_Obj **valuePtrPtr)
{
    Tcl_Obj *keyPtr = Tcl_NewStringObj(key, TCL_INDEX_NONE);
    int code;

    Tcl_IncrRefCount(keyPtr);
    code = Tcl_DictObjGet(interp, dictPtr, keyPtr, valuePtrPtr);
    Tcl_DecrRefCount(keyPtr);
    return code;
}
#define TclDictGet	ZlibStubsDictGet

static inline int
ZlibStubsDictPut(
    Tcl_Interp *interp,
    Tcl_Obj *dictPtr,
    const char *key,
    Tcl_Obj *valuePtr)
{
    return Tcl_DictObjPut(interp, dictPtr,
	    Tcl_NewStringObj(key, TCL_INDEX_NONE), valuePtr);
}
#define TclDictPut	ZlibStubsDictPut

static inline int
ZlibStubsDictPutString(
    Tcl_Interp *interp,
    Tcl_Obj *dictPtr,
    const char *key,
    const char *value)
{
    return Tcl_DictObjPut(interp, dictPtr,
	    Tcl_NewStringObj(key, TCL_INDEX_NONE),
	    Tcl_NewStringObj(value, TCL_INDEX_NONE));
}
#define TclDictPutString	ZlibStubsDictPutString

static inline char *
ZlibStubsDStringAppendObj(
    Tcl_DString *dsPtr,
    Tcl_Obj *objPtr)
{
    Tcl_Size length;
    const char *bytes = Tcl_GetStringFromObj(objPtr, &length);

    return Tcl_DStringAppend(dsPtr, bytes, length);
}
#define TclDStringAppendObj	ZlibStubsDStringAppendObj

/* [incr] on a variable that holds an integer (the stream command counter). */
static inline Tcl_Obj *
ZlibStubsIncrObjVar2(
    Tcl_Interp *interp,
    Tcl_Obj *part1Ptr,
    Tcl_Obj *part2Ptr,
    Tcl_Obj *incrPtr,
    int flags)
{
    Tcl_Obj *valuePtr = Tcl_ObjGetVar2(interp, part1Ptr, part2Ptr,
	    flags & ~TCL_LEAVE_ERR_MSG);
    Tcl_WideInt value = 0, incr;

    if ((valuePtr != NULL
	    && Tcl_GetWideIntFromObj(interp, valuePtr, &value) != TCL_OK)
	    || Tcl_GetWideIntFromObj(interp, incrPtr, &incr) != TCL_OK) {
	return NULL;
    }
    return Tcl_ObjSetVar2(interp, part1Ptr, part2Ptr,
	    Tcl_NewWideIntObj(value + incr), flags);
}
#define TclIncrObjVar2	ZlibStubsIncrObjVar2

static inline int
ZlibStubsGetChannelFromObj(
    Tcl_Interp *interp,
    Tcl_Obj *objPtr,
    Tcl_Channel *chanPtr,
    int *modePtr,
    TCL_UNUSED(int) /*flags*/)
{
    *chanPtr = Tcl_GetChannel(interp, Tcl_GetString(objPtr), modePtr);
    return (*chanPtr == NULL) ? TCL_ERROR : TCL_OK;
}
#define TclGetChannelFromObj	ZlibStubsGetChannelFromObj

/*
 * The core registers the stream command's type name ("zlibStream") itself,
 * from the package's hook table (tclZlibCore.c).
 */
#define TclRegisterCommandTypeName(proc, name)	((void) 0)

#endif /* ZLIB_STUBS_H */
