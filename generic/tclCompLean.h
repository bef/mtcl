/*
 * tclCompLean.h --
 *
 *	Leaves the inline compilers (compile procs) of commands out of a build
 *	that is optimised for size. Included by the files that hold the command
 *	tables, after tclInt.h: each name defined here as NULL leaves its table
 *	entry without a compile proc, so the bytecode compiler emits a plain
 *	invocation of the command, and the linker drops the compile proc unless
 *	another compile proc still calls it. The commands themselves and their
 *	results stay the same for the cold set (see below for the others); only
 *	speed is traded for size.
 *
 *	TCL_NO_COLD_COMPILERS	the cold set below: compilers of commands
 *				that take no script body and no variable
 *				name and are rarely in inner loops.
 *	TCL_MOD_COMPILE		the cold set comes from the module
 *				tcl::compile (modules/compile), loaded on
 *				the first compile of such a command.
 *	TCL_NO_COMPILERS	every compiler in these tables (implies
 *				TCL_NO_COLD_COMPILERS); procs still become
 *				bytecode.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

#ifndef TCL_COMP_LEAN_H
#define TCL_COMP_LEAN_H

#if defined(TCL_NO_COMPILERS) && !defined(TCL_NO_COLD_COMPILERS)
#   define TCL_NO_COLD_COMPILERS
#endif

/*
 * The cold set: the compilers of commands that take no script body and no
 * variable name and are rarely in inner loops. Uncompiled, these commands
 * give the same results, only slower (one error message differs, see
 * config/strip-tests.conf). TCL_COLD_COMPILERS lists them for the module
 * tcl::compile (X(name) for TclCompile<name>Cmd), in the order of its table.
 */
#define TCL_COLD_COMPILERS(X) \
    X(Concat) \
    X(Error) \
    X(Format) \
    X(Linsert) \
    X(Lrange) \
    X(Lreplace) \
    X(Lseq) \
    X(Regexp) \
    X(Regsub) \
    X(Tailcall) \
    X(Throw) \
    X(Yield) \
    X(YieldTo) \
    X(AddOp) \
    X(AndOp) \
    X(DivOp) \
    X(EqOp) \
    X(GeqOp) \
    X(GreaterOp) \
    X(InOp) \
    X(InvertOp) \
    X(LeqOp) \
    X(LessOp) \
    X(LshiftOp) \
    X(MinusOp) \
    X(ModOp) \
    X(MulOp) \
    X(NeqOp) \
    X(NiOp) \
    X(NotOp) \
    X(OrOp) \
    X(PowOp) \
    X(RshiftOp) \
    X(StrGeOp) \
    X(StrGtOp) \
    X(StrLeOp) \
    X(StrLtOp) \
    X(StreqOp) \
    X(StrneqOp) \
    X(XorOp) \
    X(StringInsert) \
    X(StringIs) \
    X(StringReplace) \
    X(StringToTitle) \
    X(DictCreate) \
    X(DictMerge) \
    X(DictRemove) \
    X(DictReplace) \
    X(InfoCommands) \
    X(InfoCoroutine) \
    X(InfoLevel) \
    X(NamespaceCode) \
    X(NamespaceCurrent) \
    X(NamespaceOrigin) \
    X(NamespaceQualifiers) \
    X(NamespaceTail) \
    X(NamespaceWhich)

/*
 * TCL_NO_COLD_COMPILERS (strip part cold_compilers, and the module
 * tcl::compile "off"): the cold set is left out, and so are the compilers of
 * the TclCompileBasic*ArgCmd helpers, which compile ensemble subcommands
 * (file, binary, chan, ...) to a direct call. TCL_MOD_COMPILE (the module
 * tcl::compile, static or shared): the table entries of the cold set point
 * to forwarders (tclCompile.c) that load the module on the first compile of
 * such a command and call its compiler; if the module can't be loaded, the
 * command is compiled as a plain invocation. TCL_COMP_LEAN_NO_REMAP: only
 * the list, for the file that defines the forwarders.
 */
#if defined(TCL_NO_COLD_COMPILERS)
#   define TCL_COLD_COMPILER(name)	NULL
#elif defined(TCL_MOD_COMPILE)
#   define TCL_COLD_COMPILER(name)	TclFwdCompile##name
#   define TCL_FWD_DECLARE(name)	MODULE_SCOPE CompileProc TclFwdCompile##name;
TCL_COLD_COMPILERS(TCL_FWD_DECLARE)
#   undef TCL_FWD_DECLARE
#endif

/*
 * The module's table of compilers, in the order of TCL_COLD_COMPILERS, and
 * the core functions and data its shared build needs that no stubs table
 * has (TCL_COMPILE_CORE; each entry is a pointer to the object). Only
 * where tclCompile.h is included: the core's forwarders (tclCompile.c) and
 * the module.
 */
#if (defined(TCL_MOD_COMPILE) || defined(BUILD_compile)) \
	&& defined(_TCLCOMPILATION) && !defined(TCL_COMPILE_HOOKS_DEFINED)
#define TCL_COMPILE_HOOKS_DEFINED
#define TCL_COMPILE_CORE(X) \
    X(TclAddLoopBreakFixup) \
    X(TclAddLoopContinueFixup) \
    X(TclCleanupStackForBreakContinue) \
    X(TclCompileBasic0ArgCmd) \
    X(TclCompileBasic1ArgCmd) \
    X(TclCompileBasic1To3ArgCmd) \
    X(TclCompileBasicMin0ArgCmd) \
    X(TclCompileBasicMin2ArgCmd) \
    X(TclCompileTokens) \
    X(TclCreateExceptRange) \
    X(TclDictPut) \
    X(TclEmitInvoke) \
    X(TclErrorStackResetIf) \
    X(TclFindCompiledLocal) \
    X(TclGetInnermostExceptionRange) \
    X(TclIndexEncode) \
    X(TclNoErrorStack) \
    X(TclReToGlob) \
    X(TclWordKnownAtCompileTime) \
    X(tclEmptyString) \
    X(tclInstructionTable) \
    X(tclListType)
#define TCL_COMPILE_CORE_FIELD(name) __typeof__(name) *name;
typedef struct {
    TCL_COMPILE_CORE(TCL_COMPILE_CORE_FIELD)
    int end;
} TclCompileCore;
#undef TCL_COMPILE_CORE_FIELD
#define TCL_COMPILE_HOOK_FIELD(name) CompileProc *name;
typedef struct {
    size_t size;		/* sizeof(TclCompileHooks): the package must
				 * have been built for this core. */
    TCL_COLD_COMPILERS(TCL_COMPILE_HOOK_FIELD)
    void (*setCore)(const TclCompileCore *core);
				/* Shared build: receives the core's
				 * functions; NULL in the static build. */
} TclCompileHooks;
#undef TCL_COMPILE_HOOK_FIELD
#endif

#if defined(TCL_COLD_COMPILER) && !defined(TCL_COMP_LEAN_NO_REMAP)
/* tclBasic.c: builtInCmds */
#   define TclCompileConcatCmd			TCL_COLD_COMPILER(Concat)
#   define TclCompileErrorCmd			TCL_COLD_COMPILER(Error)
#   define TclCompileFormatCmd			TCL_COLD_COMPILER(Format)
#   define TclCompileLinsertCmd			TCL_COLD_COMPILER(Linsert)
#   define TclCompileLrangeCmd			TCL_COLD_COMPILER(Lrange)
#   define TclCompileLreplaceCmd		TCL_COLD_COMPILER(Lreplace)
#   define TclCompileLseqCmd			TCL_COLD_COMPILER(Lseq)
#   define TclCompileRegexpCmd			TCL_COLD_COMPILER(Regexp)
#   define TclCompileRegsubCmd			TCL_COLD_COMPILER(Regsub)
#   define TclCompileTailcallCmd		TCL_COLD_COMPILER(Tailcall)
#   define TclCompileThrowCmd			TCL_COLD_COMPILER(Throw)
#   define TclCompileYieldCmd			TCL_COLD_COMPILER(Yield)
#   define TclCompileYieldToCmd			TCL_COLD_COMPILER(YieldTo)
/* tclBasic.c: mathOpCmds (::tcl::mathop::*) */
#   define TclCompileAddOpCmd			TCL_COLD_COMPILER(AddOp)
#   define TclCompileAndOpCmd			TCL_COLD_COMPILER(AndOp)
#   define TclCompileDivOpCmd			TCL_COLD_COMPILER(DivOp)
#   define TclCompileEqOpCmd			TCL_COLD_COMPILER(EqOp)
#   define TclCompileGeqOpCmd			TCL_COLD_COMPILER(GeqOp)
#   define TclCompileGreaterOpCmd		TCL_COLD_COMPILER(GreaterOp)
#   define TclCompileInOpCmd			TCL_COLD_COMPILER(InOp)
#   define TclCompileInvertOpCmd		TCL_COLD_COMPILER(InvertOp)
#   define TclCompileLeqOpCmd			TCL_COLD_COMPILER(LeqOp)
#   define TclCompileLessOpCmd			TCL_COLD_COMPILER(LessOp)
#   define TclCompileLshiftOpCmd		TCL_COLD_COMPILER(LshiftOp)
#   define TclCompileMinusOpCmd			TCL_COLD_COMPILER(MinusOp)
#   define TclCompileModOpCmd			TCL_COLD_COMPILER(ModOp)
#   define TclCompileMulOpCmd			TCL_COLD_COMPILER(MulOp)
#   define TclCompileNeqOpCmd			TCL_COLD_COMPILER(NeqOp)
#   define TclCompileNiOpCmd			TCL_COLD_COMPILER(NiOp)
#   define TclCompileNotOpCmd			TCL_COLD_COMPILER(NotOp)
#   define TclCompileOrOpCmd			TCL_COLD_COMPILER(OrOp)
#   define TclCompilePowOpCmd			TCL_COLD_COMPILER(PowOp)
#   define TclCompileRshiftOpCmd		TCL_COLD_COMPILER(RshiftOp)
#   define TclCompileStrGeOpCmd			TCL_COLD_COMPILER(StrGeOp)
#   define TclCompileStrGtOpCmd			TCL_COLD_COMPILER(StrGtOp)
#   define TclCompileStrLeOpCmd			TCL_COLD_COMPILER(StrLeOp)
#   define TclCompileStrLtOpCmd			TCL_COLD_COMPILER(StrLtOp)
#   define TclCompileStreqOpCmd			TCL_COLD_COMPILER(StreqOp)
#   define TclCompileStrneqOpCmd		TCL_COLD_COMPILER(StrneqOp)
#   define TclCompileXorOpCmd			TCL_COLD_COMPILER(XorOp)
/* tclCmdMZ.c: string */
#   define TclCompileStringInsertCmd		TCL_COLD_COMPILER(StringInsert)
#   define TclCompileStringIsCmd		TCL_COLD_COMPILER(StringIs)
#   define TclCompileStringReplaceCmd		TCL_COLD_COMPILER(StringReplace)
#   define TclCompileStringToTitleCmd		TCL_COLD_COMPILER(StringToTitle)
/* tclDictObj.c: dict */
#   define TclCompileDictCreateCmd		TCL_COLD_COMPILER(DictCreate)
#   define TclCompileDictMergeCmd		TCL_COLD_COMPILER(DictMerge)
#   define TclCompileDictRemoveCmd		TCL_COLD_COMPILER(DictRemove)
#   define TclCompileDictReplaceCmd		TCL_COLD_COMPILER(DictReplace)
/* tclCmdIL.c: info */
#   define TclCompileInfoCommandsCmd		TCL_COLD_COMPILER(InfoCommands)
#   define TclCompileInfoCoroutineCmd		TCL_COLD_COMPILER(InfoCoroutine)
#   define TclCompileInfoLevelCmd		TCL_COLD_COMPILER(InfoLevel)
/* tclNamesp.c: namespace */
#   define TclCompileNamespaceCodeCmd		TCL_COLD_COMPILER(NamespaceCode)
#   define TclCompileNamespaceCurrentCmd	TCL_COLD_COMPILER(NamespaceCurrent)
#   define TclCompileNamespaceOriginCmd		TCL_COLD_COMPILER(NamespaceOrigin)
#   define TclCompileNamespaceQualifiersCmd	TCL_COLD_COMPILER(NamespaceQualifiers)
#   define TclCompileNamespaceTailCmd		TCL_COLD_COMPILER(NamespaceTail)
#   define TclCompileNamespaceWhichCmd		TCL_COLD_COMPILER(NamespaceWhich)
#endif /* TCL_COLD_COMPILER */

#if defined(TCL_NO_COLD_COMPILERS) && !defined(TCL_COMP_LEAN_NO_REMAP)
/* Ensemble subcommands compiled to a direct call (tclEnsemble.c) */
#   define TclCompileBasic0ArgCmd		NULL
#   define TclCompileBasic1ArgCmd		NULL
#   define TclCompileBasic2ArgCmd		NULL
#   define TclCompileBasic3ArgCmd		NULL
#   define TclCompileBasic0Or1ArgCmd		NULL
#   define TclCompileBasic1Or2ArgCmd		NULL
#   define TclCompileBasic2Or3ArgCmd		NULL
#   define TclCompileBasic0To2ArgCmd		NULL
#   define TclCompileBasic1To3ArgCmd		NULL
#   define TclCompileBasicMin0ArgCmd		NULL
#   define TclCompileBasicMin1ArgCmd		NULL
#   define TclCompileBasicMin2ArgCmd		NULL
#endif /* TCL_NO_COLD_COMPILERS */

#if defined(TCL_NO_COMPILERS) && !defined(TCL_COMP_LEAN_NO_REMAP)
/*
 * Control flow and the commands that take a script body ([subst] included):
 * run uncompiled, the body loses its line numbers (errorInfo, info frame)
 * and each level of nesting counts against the recursion limit.
 * The commands that read or write a variable given by name: uncompiled,
 * the name goes through the namespace's variable resolvers first, so in a
 * TclOO method a parameter that has the name of a declared class variable
 * is not seen (the class variable is used); compiled, the parameter wins.
 * Also the most common list, string and dict commands.
 */
/* tclBasic.c: builtInCmds */
#   define TclCompileAppendCmd			NULL
#   define TclCompileBreakCmd			NULL
#   define TclCompileCatchCmd			NULL
#   define TclCompileConstCmd			NULL
#   define TclCompileContinueCmd		NULL
#   define TclCompileExprCmd			NULL
#   define TclCompileForCmd			NULL
#   define TclCompileForeachCmd			NULL
#   define TclCompileGlobalCmd			NULL
#   define TclCompileIfCmd			NULL
#   define TclCompileIncrCmd			NULL
#   define TclCompileLappendCmd			NULL
#   define TclCompileLassignCmd			NULL
#   define TclCompileLeditCmd			NULL
#   define TclCompileLfilterCmd			NULL
#   define TclCompileLindexCmd			NULL
#   define TclCompileListCmd			NULL
#   define TclCompileLlengthCmd			NULL
#   define TclCompileLmapCmd			NULL
#   define TclCompileLpopCmd			NULL
#   define TclCompileLsetCmd			NULL
#   define TclCompileReturnCmd			NULL
#   define TclCompileSetCmd			NULL
#   define TclCompileSubstCmd			NULL
#   define TclCompileSwitchCmd			NULL
#   define TclCompileTryCmd			NULL
#   define TclCompileUnsetCmd			NULL
#   define TclCompileUplevelCmd			NULL
#   define TclCompileUpvarCmd			NULL
#   define TclCompileVariableCmd		NULL
#   define TclCompileWhileCmd			NULL
/* tclDictObj.c: dict */
#   define TclCompileDictAppendCmd		NULL
#   define TclCompileDictExistsCmd		NULL
#   define TclCompileDictForCmd			NULL
#   define TclCompileDictGetCmd			NULL
#   define TclCompileDictGetWithDefaultCmd	NULL
#   define TclCompileDictIncrCmd		NULL
#   define TclCompileDictLappendCmd		NULL
#   define TclCompileDictMapCmd			NULL
#   define TclCompileDictSetCmd			NULL
#   define TclCompileDictUnsetCmd		NULL
#   define TclCompileDictUpdateCmd		NULL
#   define TclCompileDictWithCmd		NULL
/* tclVar.c: array */
#   define TclCompileArrayExistsCmd		NULL
#   define TclCompileArraySetCmd		NULL
#   define TclCompileArrayUnsetCmd		NULL
/* tclCmdIL.c: info */
#   define TclCompileInfoExistsCmd		NULL
/* tclNamesp.c: namespace */
#   define TclCompileNamespaceUpvarCmd		NULL
/* tclCmdMZ.c: string */
#   define TclCompileStringCatCmd		NULL
#   define TclCompileStringCmpCmd		NULL
#   define TclCompileStringEqualCmd		NULL
#   define TclCompileStringFirstCmd		NULL
#   define TclCompileStringIndexCmd		NULL
#   define TclCompileStringLastCmd		NULL
#   define TclCompileStringLenCmd		NULL
#   define TclCompileStringMapCmd		NULL
#   define TclCompileStringMatchCmd		NULL
#   define TclCompileStringRangeCmd		NULL
#   define TclCompileStringToLowerCmd		NULL
#   define TclCompileStringToUpperCmd		NULL
#   define TclCompileStringTrimCmd		NULL
#   define TclCompileStringTrimLCmd		NULL
#   define TclCompileStringTrimRCmd		NULL
#endif /* TCL_NO_COMPILERS */

#endif /* TCL_COMP_LEAN_H */
