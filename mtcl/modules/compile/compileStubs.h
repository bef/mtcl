/*
 * compileStubs.h --
 *
 *	Included by the shared build of the package tcl::compile
 *	(compileInt.h, with USE_TCL_STUBS). The sources are the core's
 *	compilers (tclCompCmds*.c) and use internal names that no stubs table
 *	has: this header maps the object macros to the public API, and the
 *	core functions and data the compilers can't do without to the table
 *	the core hands over (compileCorePtr, see compileInit.c), so that
 *	compile.so needs nothing from Tcl but the stubs tables. The static
 *	build doesn't use it: there the compilers are the core's own.
 */

#ifndef COMPILE_STUBS_H
#define COMPILE_STUBS_H

#include "tclInt.h"

/* tclCompCmds.c defines this internal stub; the package's copy is its own. */
#undef TclGetAuxDataType
#define TclGetAuxDataType	CompileModGetAuxDataType

/* The table of instructions, through a pointer (tclCompile.h). */
#define TCL_INSTRUCTION_TABLE_PTR	compileInstructionTable

#include "tclCompile.h"
#define TCL_COMP_LEAN_NO_REMAP
#include "tclCompLean.h"

/* Core functions and data, from the core (TclCompileCore). */
MODULE_SCOPE const TclCompileCore *compileCorePtr;
#undef TclAddLoopBreakFixup
#define TclAddLoopBreakFixup	(*compileCorePtr->TclAddLoopBreakFixup)
#undef TclAddLoopContinueFixup
#define TclAddLoopContinueFixup	(*compileCorePtr->TclAddLoopContinueFixup)
#undef TclCleanupStackForBreakContinue
#define TclCleanupStackForBreakContinue	(*compileCorePtr->TclCleanupStackForBreakContinue)
#undef TclCompileBasic0ArgCmd
#define TclCompileBasic0ArgCmd	(*compileCorePtr->TclCompileBasic0ArgCmd)
#undef TclCompileBasic1ArgCmd
#define TclCompileBasic1ArgCmd	(*compileCorePtr->TclCompileBasic1ArgCmd)
#undef TclCompileBasic1To3ArgCmd
#define TclCompileBasic1To3ArgCmd	(*compileCorePtr->TclCompileBasic1To3ArgCmd)
#undef TclCompileBasicMin0ArgCmd
#define TclCompileBasicMin0ArgCmd	(*compileCorePtr->TclCompileBasicMin0ArgCmd)
#undef TclCompileBasicMin2ArgCmd
#define TclCompileBasicMin2ArgCmd	(*compileCorePtr->TclCompileBasicMin2ArgCmd)
#undef TclCompileTokens
#define TclCompileTokens	(*compileCorePtr->TclCompileTokens)
#undef TclCreateExceptRange
#define TclCreateExceptRange	(*compileCorePtr->TclCreateExceptRange)
#undef TclDictPut
#define TclDictPut	(*compileCorePtr->TclDictPut)
#undef TclEmitInvoke
#define TclEmitInvoke	(*compileCorePtr->TclEmitInvoke)
#undef TclErrorStackResetIf
#define TclErrorStackResetIf	(*compileCorePtr->TclErrorStackResetIf)
#undef TclFindCompiledLocal
#define TclFindCompiledLocal	(*compileCorePtr->TclFindCompiledLocal)
#undef TclGetInnermostExceptionRange
#define TclGetInnermostExceptionRange	(*compileCorePtr->TclGetInnermostExceptionRange)
#undef TclIndexEncode
#define TclIndexEncode	(*compileCorePtr->TclIndexEncode)
#undef TclNoErrorStack
#define TclNoErrorStack	(*compileCorePtr->TclNoErrorStack)
#undef TclReToGlob
#define TclReToGlob	(*compileCorePtr->TclReToGlob)
#undef TclWordKnownAtCompileTime
#define TclWordKnownAtCompileTime	(*compileCorePtr->TclWordKnownAtCompileTime)
#undef tclEmptyString
#define tclEmptyString	(*compileCorePtr->tclEmptyString)
#undef tclListType
#define tclListType	(*compileCorePtr->tclListType)

/* Object macros that use the core's allocator: the public API instead. */
#undef TclNewObj
#define TclNewObj(objPtr) \
    ((objPtr) = Tcl_NewObj())
#undef TclDecrRefCount
#define TclDecrRefCount(objPtr) \
    Tcl_DecrRefCount(objPtr)
#undef TclNewIntObj
#define TclNewIntObj(objPtr, w) \
    ((objPtr) = Tcl_NewWideIntObj((Tcl_WideInt)(w)))
#undef TclNewIndexObj
#define TclNewIndexObj(objPtr, w) \
    TclNewIntObj(objPtr, w)
#undef TclNewDoubleObj
#define TclNewDoubleObj(objPtr, d) \
    ((objPtr) = Tcl_NewDoubleObj(d))
#undef TclNewStringObj
#define TclNewStringObj(objPtr, s, len) \
    ((objPtr) = Tcl_NewStringObj((s), (len)))

/*
 * The character classes of [string is] (tclStringClassTable) are a table
 * of function addresses, which must be constants: small local functions
 * that call the stubs.
 */

#define COMPILE_UNICHAR(name) \
    static inline int CompileMod##name(int ch) {			\
	return tclStubsPtr->tcl_##name(ch);				\
    }
COMPILE_UNICHAR(UniCharIsAlnum)
COMPILE_UNICHAR(UniCharIsAlpha)
COMPILE_UNICHAR(UniCharIsControl)
COMPILE_UNICHAR(UniCharIsDigit)
COMPILE_UNICHAR(UniCharIsGraph)
COMPILE_UNICHAR(UniCharIsLower)
COMPILE_UNICHAR(UniCharIsPrint)
COMPILE_UNICHAR(UniCharIsPunct)
COMPILE_UNICHAR(UniCharIsSpace)
COMPILE_UNICHAR(UniCharIsUpper)
COMPILE_UNICHAR(UniCharIsWordChar)
#undef COMPILE_UNICHAR
#undef Tcl_UniCharIsAlnum
#define Tcl_UniCharIsAlnum	CompileModUniCharIsAlnum
#undef Tcl_UniCharIsAlpha
#define Tcl_UniCharIsAlpha	CompileModUniCharIsAlpha
#undef Tcl_UniCharIsControl
#define Tcl_UniCharIsControl	CompileModUniCharIsControl
#undef Tcl_UniCharIsDigit
#define Tcl_UniCharIsDigit	CompileModUniCharIsDigit
#undef Tcl_UniCharIsGraph
#define Tcl_UniCharIsGraph	CompileModUniCharIsGraph
#undef Tcl_UniCharIsLower
#define Tcl_UniCharIsLower	CompileModUniCharIsLower
#undef Tcl_UniCharIsPrint
#define Tcl_UniCharIsPrint	CompileModUniCharIsPrint
#undef Tcl_UniCharIsPunct
#define Tcl_UniCharIsPunct	CompileModUniCharIsPunct
#undef Tcl_UniCharIsSpace
#define Tcl_UniCharIsSpace	CompileModUniCharIsSpace
#undef Tcl_UniCharIsUpper
#define Tcl_UniCharIsUpper	CompileModUniCharIsUpper
#undef Tcl_UniCharIsWordChar
#define Tcl_UniCharIsWordChar	CompileModUniCharIsWordChar

#endif /* COMPILE_STUBS_H */
