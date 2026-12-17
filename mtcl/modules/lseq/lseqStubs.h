/*
 * lseqStubs.h --
 *
 *	Included by the shared build of the module lseq (lseqInt.h, with
 *	USE_TCL_STUBS). The sources are core code and use internal names
 *	that no stubs table has: this header maps them to the public API, so
 *	that lseq.so needs nothing from Tcl but the stubs tables. The static
 *	build doesn't use it: there the sources call the core directly.
 *
 *	The sources still use the core's internal structures (Interp, the
 *	abstract list type), so lseq.so only works with the Tcl it was built
 *	for; Lseq_Init checks the exact version.
 */

#ifndef LSEQ_STUBS_H
#define LSEQ_STUBS_H

#include "tclInt.h"

/*
 * The core's double type and empty string, looked up once by Lseq_Init
 * (lseqInit.c), so that the type checks and the macros of tclInt.h that
 * set an empty string rep still use the core's.
 */

MODULE_SCOPE const Tcl_ObjType *lseqStubsDoubleType;
MODULE_SCOPE char *lseqStubsEmptyString;
#define tclDoubleType	(*lseqStubsDoubleType)
#define tclEmptyString	(*lseqStubsEmptyString)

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

#endif /* LSEQ_STUBS_H */
