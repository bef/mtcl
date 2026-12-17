/*
 * clockStubs.h --
 *
 *	Included before each source of the shared build of the module clock
 *	(module.conf: shared_cflags = -include clockStubs.h). The engine's
 *	sources are core code: they use a few internal functions and
 *	variables that no stubs table has. This header maps each of them to
 *	the public API, to a copy, or to the core's table of functions for
 *	the package (TclClockCore), so that clock.so needs nothing from Tcl
 *	but the stubs tables and that table. The static build doesn't use it:
 *	there the engine calls the core directly.
 *
 *	The engine still uses the core's internal structures (Command, Dict
 *	internal reps through the types below), so clock.so only works with
 *	the Tcl it was built for; Clock_Init checks the exact version.
 */

#ifndef CLOCK_STUBS_H
#define CLOCK_STUBS_H

#include "tclInt.h"
#include "tclTomMath.h"

/*
 * Object types: the core's own type structures, looked up once by
 * Clock_Init (clockInit.c), so that the type checks and the macros of
 * tclInt.h that set a type still use the core's types.
 */

MODULE_SCOPE const Tcl_ObjType *clockStubsIntType;
MODULE_SCOPE const Tcl_ObjType *clockStubsBignumType;
MODULE_SCOPE const Tcl_ObjType *clockStubsListType;
MODULE_SCOPE char *clockStubsEmptyString;
MODULE_SCOPE int ClockStubsInit(Tcl_Interp *interp);

#define tclIntType	(*clockStubsIntType)
#define tclBignumType	(*clockStubsBignumType)
#define tclListType	(*clockStubsListType)
#define tclEmptyString	(*clockStubsEmptyString)

/*
 * Object allocation: Tcl_NewObj instead of the core's allocator (the
 * thread cache, TclThreadAllocObj). The macros of tclInt.h then fill in
 * the fields as usual.
 */

#undef TclAllocObjStorage
#define TclAllocObjStorage(objPtr) \
    ((objPtr) = Tcl_NewObj())
#undef TclNewObj
#define TclNewObj(objPtr) \
    ((objPtr) = Tcl_NewObj())
#undef TclNewUIntObj
#define TclNewUIntObj(objPtr, uw) \
    do {								\
	Tcl_WideUInt uw_ = (uw);					\
	if (uw_ > WIDE_MAX) {						\
	    mp_int bignumValue_;					\
	    if (mp_init_u64(&bignumValue_, uw_) != MP_OKAY) {		\
		Tcl_Panic("%s: memory overflow", "TclNewUIntObj");	\
	    }								\
	    (objPtr) = Tcl_NewBignumObj(&bignumValue_);			\
	} else {							\
	    (objPtr) = Tcl_NewWideIntObj((Tcl_WideInt)uw_);		\
	}								\
    } while (0)

/*
 * The bytecode compiler of [clock add|format|scan]
 * (TclCompileBasicMin1ArgCmd) only checks the argument count; without it
 * the commands are called as usual.
 */

#define TclCompileBasicMin1ArgCmd	NULL

/*
 * Small internal functions: copies, or the public equivalent.
 */

static inline Tcl_Command
ClockStubsCreateObjCommandInNs(
    Tcl_Interp *interp,
    const char *name,
    Tcl_Namespace *nsPtr,
    Tcl_ObjCmdProc2 *proc,
    void *clientData,
    Tcl_CmdDeleteProc *deleteProc)
{
    Tcl_DString ds;
    Tcl_Command cmd;

    Tcl_DStringInit(&ds);
    Tcl_DStringAppend(&ds, nsPtr->fullName, TCL_INDEX_NONE);
    Tcl_DStringAppend(&ds, "::", 2);
    Tcl_DStringAppend(&ds, name, TCL_INDEX_NONE);
    cmd = Tcl_CreateObjCommand2(interp, Tcl_DStringValue(&ds), proc,
	    clientData, deleteProc);
    Tcl_DStringFree(&ds);
    return cmd;
}
#define TclCreateObjCommandInNs	ClockStubsCreateObjCommandInNs

/*
 * The engine keeps a merged message catalogue as a dict that the Tcl side
 * (clock.tcl's cache) shares, and writes its cache entries through a second
 * object on the same dict ("smart reference"). Only the core can make one
 * (the Dict structure is private to tclDictObj.c): Clock_Init takes the
 * function from the core's table (TclClockCore). A copy of the dict does
 * not serve: the entries written into it are lost with the copy, and with
 * them the last reference to a localised format still in use.
 */

MODULE_SCOPE const TclClockCore *clockStubsCore;
#define TclDictObjSmartRef(interp, dictObj) \
    clockStubsCore->dictObjSmartRef((interp), (dictObj))

static inline void
ClockStubsDStringAppendObj(
    Tcl_DString *dsPtr,
    Tcl_Obj *objPtr)
{
    Tcl_Size length;
    const char *bytes = Tcl_GetStringFromObj(objPtr, &length);

    Tcl_DStringAppend(dsPtr, bytes, length);
}
#define TclDStringAppendObj	ClockStubsDStringAppendObj

/* As in tclParse.c: the whitespace of the Tcl parser. */
#define TclIsSpaceProc(byte) \
    ((byte) == ' ' || ((byte) >= '\t' && (byte) <= '\r'))

/* As in tclHash.c, for the string-keyed hash table of tclClockFmt.c. */
static inline size_t
ClockStubsHashStringKey(
    TCL_UNUSED(Tcl_HashTable *),
    void *keyPtr)
{
    const char *string = (const char *)keyPtr;
    size_t result;
    char c;

    if ((result = UCHAR(*string)) != 0) {
	while ((c = *++string) != 0) {
	    result += (result << 3) + UCHAR(c);
	}
    }
    return result;
}

static inline int
ClockStubsCompareStringKeys(
    void *keyPtr,
    Tcl_HashEntry *hPtr)
{
    return !strcmp((char *)keyPtr, hPtr->key.string);
}
#define TclHashStringKey	ClockStubsHashStringKey
#define TclCompareStringKeys	ClockStubsCompareStringKeys

/*
 * The core counts changes of ::env (TclEnvEpoch), so that the engine
 * notices a new TZ at once. That counter isn't reachable from here: a value
 * that never matches makes the engine look at TZ on every call instead of
 * at most once a second (a getenv and a string compare).
 */

static inline size_t
ClockStubsEnvEpoch(void)
{
    static size_t epoch = 0;

    return ++epoch;
}
#define TclEnvEpoch	ClockStubsEnvEpoch()

#endif /* CLOCK_STUBS_H */
