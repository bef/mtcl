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
 *	TCL_NO_COLD_COMPILERS	the compilers of the commands that take no
 *				script body and no variable name, apart from
 *				the most common list commands.
 *	TCL_NO_COMPILERS	every compiler in these tables (implies the
 *				above); procs still become bytecode.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

#ifndef TCL_COMP_LEAN_H
#define TCL_COMP_LEAN_H

#if defined(TCL_NO_COMPILERS) && !defined(TCL_NO_COLD_COMPILERS)
#   define TCL_NO_COLD_COMPILERS
#endif

#ifdef TCL_NO_COLD_COMPILERS
/*
 * Commands that take no script body and no variable name, apart from the
 * most common list commands: uncompiled they give the same results, only
 * slower (and some error messages differ, see config/strip-tests.conf).
 */
/* tclBasic.c: builtInCmds */
#   define TclCompileConcatCmd			NULL
#   define TclCompileErrorCmd			NULL
#   define TclCompileFormatCmd			NULL
#   define TclCompileLinsertCmd			NULL
#   define TclCompileLrangeCmd			NULL
#   define TclCompileLreplaceCmd		NULL
#   define TclCompileLseqCmd			NULL
#   define TclCompileRegexpCmd			NULL
#   define TclCompileRegsubCmd			NULL
#   define TclCompileTailcallCmd		NULL
#   define TclCompileThrowCmd			NULL
#   define TclCompileYieldCmd			NULL
#   define TclCompileYieldToCmd			NULL
/* tclBasic.c: mathOpCmds (::tcl::mathop::*) */
#   define TclCompileAddOpCmd			NULL
#   define TclCompileAndOpCmd			NULL
#   define TclCompileDivOpCmd			NULL
#   define TclCompileEqOpCmd			NULL
#   define TclCompileGeqOpCmd			NULL
#   define TclCompileGreaterOpCmd		NULL
#   define TclCompileInOpCmd			NULL
#   define TclCompileInvertOpCmd		NULL
#   define TclCompileLeqOpCmd			NULL
#   define TclCompileLessOpCmd			NULL
#   define TclCompileLshiftOpCmd		NULL
#   define TclCompileMinusOpCmd			NULL
#   define TclCompileModOpCmd			NULL
#   define TclCompileMulOpCmd			NULL
#   define TclCompileNeqOpCmd			NULL
#   define TclCompileNiOpCmd			NULL
#   define TclCompileNotOpCmd			NULL
#   define TclCompileOrOpCmd			NULL
#   define TclCompilePowOpCmd			NULL
#   define TclCompileRshiftOpCmd		NULL
#   define TclCompileStrGeOpCmd			NULL
#   define TclCompileStrGtOpCmd			NULL
#   define TclCompileStrLeOpCmd			NULL
#   define TclCompileStrLtOpCmd			NULL
#   define TclCompileStreqOpCmd			NULL
#   define TclCompileStrneqOpCmd		NULL
#   define TclCompileXorOpCmd			NULL
/* tclCmdMZ.c: string */
#   define TclCompileStringCatCmd		NULL
#   define TclCompileStringCmpCmd		NULL
#   define TclCompileStringEqualCmd		NULL
#   define TclCompileStringFirstCmd		NULL
#   define TclCompileStringIndexCmd		NULL
#   define TclCompileStringInsertCmd		NULL
#   define TclCompileStringIsCmd		NULL
#   define TclCompileStringLastCmd		NULL
#   define TclCompileStringLenCmd		NULL
#   define TclCompileStringMapCmd		NULL
#   define TclCompileStringMatchCmd		NULL
#   define TclCompileStringRangeCmd		NULL
#   define TclCompileStringReplaceCmd		NULL
#   define TclCompileStringToLowerCmd		NULL
#   define TclCompileStringToTitleCmd		NULL
#   define TclCompileStringToUpperCmd		NULL
#   define TclCompileStringTrimCmd		NULL
#   define TclCompileStringTrimLCmd		NULL
#   define TclCompileStringTrimRCmd		NULL
/* tclDictObj.c: dict */
#   define TclCompileDictCreateCmd		NULL
#   define TclCompileDictExistsCmd		NULL
#   define TclCompileDictGetCmd			NULL
#   define TclCompileDictGetWithDefaultCmd	NULL
#   define TclCompileDictMergeCmd		NULL
#   define TclCompileDictRemoveCmd		NULL
#   define TclCompileDictReplaceCmd		NULL
/* tclCmdIL.c: info */
#   define TclCompileInfoCommandsCmd		NULL
#   define TclCompileInfoCoroutineCmd		NULL
#   define TclCompileInfoLevelCmd		NULL
/* tclNamesp.c: namespace */
#   define TclCompileNamespaceCodeCmd		NULL
#   define TclCompileNamespaceCurrentCmd	NULL
#   define TclCompileNamespaceOriginCmd		NULL
#   define TclCompileNamespaceQualifiersCmd	NULL
#   define TclCompileNamespaceTailCmd		NULL
#   define TclCompileNamespaceWhichCmd		NULL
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

#ifdef TCL_NO_COMPILERS
/*
 * Control flow and the commands that take a script body ([subst] included):
 * run uncompiled, the body loses its line numbers (errorInfo, info frame)
 * and each level of nesting counts against the recursion limit.
 * The commands that read or write a variable given by name: uncompiled,
 * the name goes through the namespace's variable resolvers first, so in a
 * TclOO method a parameter that has the name of a declared class variable
 * is not seen (the class variable is used); compiled, the parameter wins.
 * Also the most common list commands.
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
#   define TclCompileDictForCmd			NULL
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
#endif /* TCL_NO_COMPILERS */

#endif /* TCL_COMP_LEAN_H */
