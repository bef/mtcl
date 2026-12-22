/*
 * ooStubs.h --
 *
 *	Included by the shared build of the module oo (ooInt.h, with
 *	USE_TCL_STUBS). TclOO's sources are core code and use internal names
 *	that no stubs table has: this header maps the object macros to the
 *	public API, and the core functions and data TclOO cannot do without to
 *	the table the core stores as AssocData (TclOOCore, ooCorePtr, see
 *	ooInit.c), so that oo.so needs nothing from Tcl but the stubs tables.
 *	The static build doesn't use it: there the sources call the core
 *	directly.
 */

#ifndef OO_STUBS_H
#define OO_STUBS_H

#include "tclInt.h"

/*
 * TclOO's own API stays direct calls inside the package: tclOODecls.h
 * routes it through TclOO's stubs table whenever USE_TCL_STUBS is set.
 */

#undef USE_TCL_STUBS
#include "tclOOCore.h"
#define USE_TCL_STUBS 1

/* Core functions and data, from the core (TclOOCore). */
MODULE_SCOPE const TclOOCore *ooCorePtr;
#undef TclAliasCreate
#define TclAliasCreate		(*ooCorePtr->aliasCreate)
#undef Tcl_ApplyObjCmd
#define Tcl_ApplyObjCmd		(*ooCorePtr->applyObjCmd)
#undef tclByteCodeType
#define tclByteCodeType		(*ooCorePtr->byteCodeType)
#undef TclClearRootEnsemble
#define TclClearRootEnsemble	(*ooCorePtr->clearRootEnsemble)
#undef TclCopyNamespaceProcedures
#define TclCopyNamespaceProcedures	(*ooCorePtr->copyNamespaceProcedures)
#undef TclCopyNamespaceVariables
#define TclCopyNamespaceVariables	(*ooCorePtr->copyNamespaceVariables)
#undef TclCreateConstantInNS
#define TclCreateConstantInNS	(*ooCorePtr->createConstantInNS)
#undef TclCreateObjCommandInNs
#define TclCreateObjCommandInNs	(*ooCorePtr->createObjCommandInNs)
#undef TclDictPutString
#define TclDictPutString	(*ooCorePtr->dictPutString)
#undef TclDStringAppendObj
#define TclDStringAppendObj	(*ooCorePtr->dStringAppendObj)
#undef TclListObjAppendElements
#define TclListObjAppendElements	(*ooCorePtr->listObjAppendElements)
#undef TclListObjCopy
#define TclListObjCopy		(*ooCorePtr->listObjCopy)
#undef TclMakeEnsemble
#define TclMakeEnsemble		(*ooCorePtr->makeEnsemble)
#undef TclNewNamespaceObj
#define TclNewNamespaceObj	(*ooCorePtr->newNamespaceObj)
#undef TclNRCreateCommandInNs
#define TclNRCreateCommandInNs	(*ooCorePtr->nrCreateCommandInNs)
#undef TclNsDecrRefCount
#define TclNsDecrRefCount	(*ooCorePtr->nsDecrRefCount)
#undef TclObjLookupVarEx
#define TclObjLookupVarEx	(*ooCorePtr->objLookupVarEx)
#undef TclPtrObjMakeUpvarIdx
#define TclPtrObjMakeUpvarIdx	(*ooCorePtr->ptrObjMakeUpvarIdx)
#undef TclPushTailcallPoint
#define TclPushTailcallPoint	(*ooCorePtr->pushTailcallPoint)
#undef TclScanElement
#define TclScanElement		(*ooCorePtr->scanElement)
#undef TclStringCmp
#define TclStringCmp		(*ooCorePtr->stringCmp)

/*
 * The compile procs are in tables of command definitions (tclOO.c,
 * tclOOInfo.c), which need constant addresses: small local functions that
 * call the core's.
 */

#define OO_COMPILE_PROC(name, member) \
    static inline int OoStubs##name(Tcl_Interp *interp,		\
	    Tcl_Parse *parsePtr, struct Command *cmdPtr,		\
	    struct CompileEnv *compEnvPtr) {				\
	return ooCorePtr->member(interp, parsePtr, cmdPtr, compEnvPtr);	\
    }
OO_COMPILE_PROC(CompileBasic1ArgCmd, compileBasic1ArgCmd)
OO_COMPILE_PROC(CompileBasic1Or2ArgCmd, compileBasic1Or2ArgCmd)
OO_COMPILE_PROC(CompileBasic2ArgCmd, compileBasic2ArgCmd)
OO_COMPILE_PROC(CompileBasicMin1ArgCmd, compileBasicMin1ArgCmd)
OO_COMPILE_PROC(CompileInfoObjectClassCmd, compileInfoObjectClassCmd)
OO_COMPILE_PROC(CompileInfoObjectCreationIdCmd,
	compileInfoObjectCreationIdCmd)
OO_COMPILE_PROC(CompileInfoObjectIsACmd, compileInfoObjectIsACmd)
OO_COMPILE_PROC(CompileInfoObjectNamespaceCmd, compileInfoObjectNamespaceCmd)
OO_COMPILE_PROC(CompileObjectNextCmd, compileObjectNextCmd)
OO_COMPILE_PROC(CompileObjectNextToCmd, compileObjectNextToCmd)
OO_COMPILE_PROC(CompileObjectSelfCmd, compileObjectSelfCmd)
#undef OO_COMPILE_PROC
#undef TclCompileBasic1ArgCmd
#define TclCompileBasic1ArgCmd	OoStubsCompileBasic1ArgCmd
#undef TclCompileBasic1Or2ArgCmd
#define TclCompileBasic1Or2ArgCmd	OoStubsCompileBasic1Or2ArgCmd
#undef TclCompileBasic2ArgCmd
#define TclCompileBasic2ArgCmd	OoStubsCompileBasic2ArgCmd
#undef TclCompileBasicMin1ArgCmd
#define TclCompileBasicMin1ArgCmd	OoStubsCompileBasicMin1ArgCmd
#undef TclCompileInfoObjectClassCmd
#define TclCompileInfoObjectClassCmd	OoStubsCompileInfoObjectClassCmd
#undef TclCompileInfoObjectCreationIdCmd
#define TclCompileInfoObjectCreationIdCmd \
	OoStubsCompileInfoObjectCreationIdCmd
#undef TclCompileInfoObjectIsACmd
#define TclCompileInfoObjectIsACmd	OoStubsCompileInfoObjectIsACmd
#undef TclCompileInfoObjectNamespaceCmd
#define TclCompileInfoObjectNamespaceCmd \
	OoStubsCompileInfoObjectNamespaceCmd
#undef TclCompileObjectNextCmd
#define TclCompileObjectNextCmd	OoStubsCompileObjectNextCmd
#undef TclCompileObjectNextToCmd
#define TclCompileObjectNextToCmd	OoStubsCompileObjectNextToCmd
#undef TclCompileObjectSelfCmd
#define TclCompileObjectSelfCmd	OoStubsCompileObjectSelfCmd

/*
 * Macros on core types and allocators: the public API instead. Objects and
 * NRE callbacks come from the core's allocator, which the core also frees
 * them with.
 */

#undef TclNewObj
#define TclNewObj(objPtr) \
    ((objPtr) = Tcl_NewObj())
#undef TclNewLiteralStringObj
#define TclNewLiteralStringObj(objPtr, sLiteral) \
    ((objPtr) = Tcl_NewStringObj((sLiteral), sizeof(sLiteral "") - 1))
#undef TclNewIndexObj
#define TclNewIndexObj(objPtr, w) \
    ((objPtr) = Tcl_NewWideIntObj((Tcl_WideInt)(w)))
#undef TclDecrRefCount
#define TclDecrRefCount(objPtr) \
    Tcl_DecrRefCount(objPtr)
#undef TclInvalidateStringRep
#define TclInvalidateStringRep(objPtr) \
    Tcl_InvalidateStringRep(objPtr)
#undef TclListObjGetElements
#define TclListObjGetElements(interp, listObj, objcPtr, objvPtr) \
    Tcl_ListObjGetElements((interp), (listObj), (objcPtr), (objvPtr))
#undef TclListObjLength
#define TclListObjLength(interp, listObj, lenPtr) \
    Tcl_ListObjLength((interp), (listObj), (lenPtr))

/*
 * Every method call registers several NRE callbacks, so TclNRAddCallback
 * stays the core's inline macro, and only the allocation of the record
 * differs: from the interpreter's object cache as in TclAllocObjStorageEx,
 * else with Tcl_NewObj. The core frees the records as object storage in
 * both cases. A core without the threaded allocator has no cache (NULL),
 * also when only its configure options say so (--enable-symbols=mem), which
 * the module is not compiled with.
 */

#if TCL_THREADS && defined(USE_THREAD_ALLOC) && NRE_USE_SMALL_ALLOC
#undef TCLNR_ALLOC
#define TCLNR_ALLOC(interp, ptr) \
    do {								\
	AllocCache *_cachePtr = ((Interp *)(interp))->allocCache;	\
	Tcl_Obj *_recordPtr;						\
	TCL_CT_ASSERT(sizeof(NRE_callback) <= sizeof(Tcl_Obj));		\
	if (_cachePtr != NULL && _cachePtr->numObjects != 0) {		\
	    _recordPtr = _cachePtr->firstObjPtr;			\
	    _cachePtr->firstObjPtr = (Tcl_Obj *)			\
		    _recordPtr->internalRep.twoPtrValue.ptr1;		\
	    --_cachePtr->numObjects;					\
	} else {							\
	    _recordPtr = Tcl_NewObj();					\
	}								\
	(ptr) = (NRE_callback *)(void *)_recordPtr;			\
    } while (0)
#else
#undef TclNRAddCallback
#define TclNRAddCallback(interp, postProcPtr, data0, data1, data2, data3) \
    Tcl_NRAddCallback((interp), (postProcPtr), (void *)(data0), \
	    (void *)(data1), (void *)(data2), (void *)(data3))
#endif

#endif /* OO_STUBS_H */
