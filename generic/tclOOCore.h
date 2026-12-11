/*
 * tclOOCore.h --
 *
 *	The interface between the core and TclOO when TclOO is the package
 *	tcl::oo (TCL_MOD_OO): the functions of TclOO that the core calls
 *	("hooks"), and the core functions a shared package cannot reach
 *	through a stubs table. See tclOOCore.c.
 *
 * Copyright © 2026 The Tcl Core Team.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

#ifndef TCL_OO_CORE_H
#define TCL_OO_CORE_H

#ifdef TCL_MOD_OO
#include "tclOOInt.h"

/*
 * The TclOO functions behind the core's TclOO instructions (tclExecute.c)
 * and [::tcl::unsupported::disassemble] (tclDisassemble.c). The table is
 * process-wide; the core uses it only in an interpreter that has set up
 * TclOO (TclOOGetHooks).
 */

typedef struct {
    Tcl_Object (*getObjectFromObj)(Tcl_Interp *, Tcl_Obj *);
				/* Tcl_GetObjectFromObj */
    Class *(*getClassFromObj)(Tcl_Interp *, Tcl_Obj *);
				/* TclOOGetClassFromObj */
    Tcl_Obj *(*objectName)(Tcl_Interp *, Object *);
				/* TclOOObjectName */
    const char *(*contextTypeName)(CallContext *);
				/* TclOOContextTypeName */
    Proc *(*getProcFromMethod)(Method *);
				/* TclOOGetProcFromMethod */
} TclOOHooks;

/*
 * What the core gives the package, as interpreter AssocData under
 * TCL_OO_CORE_KEY, so that the package finds it before it sets up TclOO,
 * however it was loaded. A core without the package (TCL_MOD_OO_OFF) has
 * none, so a package built for a core with it fails to load there.
 */

typedef struct TclOOCore {
    int (*beginInit)(Tcl_Interp *interp, const TclOOHooks *hooks);
				/* Called by the package before it sets up
				 * TclOO in interp: makes hooks the
				 * process-wide table, deletes the core's
				 * lazy commands in ::oo and sets aside other
				 * commands at TclOO's names and in TclOO's
				 * other namespaces, so that TclOO can create
				 * its own without running a script. Returns
				 * TCL_ERROR, changing nothing, while a
				 * command there is being renamed (error code
				 * TCL OO RENAME); the package must then not
				 * set up TclOO, nor call endInit. */
    void (*endInit)(Tcl_Interp *interp);
				/* Called after setting up TclOO, also when
				 * that failed: moves the imports and traces
				 * of the lazy commands to TclOO's commands
				 * without running them, puts the
				 * commands set aside back over TclOO's and,
				 * once TclOO has provided tcl::oo, deletes
				 * ::tcl::OoLoad. */
    Tcl_Namespace *(*adoptNamespace)(Tcl_Interp *interp, const char *name,
	    void *clientData, Tcl_NamespaceDeleteProc *deleteProc);
				/* Tcl_CreateNamespace that also takes a
				 * namespace that exists, such as those the
				 * core creates for TclOO. */
    void (*registerCommandTypeName)(Tcl_ObjCmdProc2 *proc,
	    const char *name);	/* TclRegisterCommandTypeName */

#ifndef TCL_MOD_OO_OFF
    /*
     * The core functions and data TclOO uses that no stubs table has, for
     * the shared package (modules/oo/ooStubs.h). The compile procs are
     * those of TclOO's commands and [info object|class] subcommands.
     * Without a package (TCL_MOD_OO_OFF), they would only keep the
     * compile procs linked.
     */

    int (*aliasCreate)(Tcl_Interp *interp, Tcl_Interp *childInterp,
	    Tcl_Interp *parentInterp, Tcl_Obj *namePtr, Tcl_Obj *targetPtr,
	    Tcl_Size objc, Tcl_Obj *const *objv);
				/* TclAliasCreate */
    Tcl_ObjCmdProc2 *applyObjCmd;
				/* Tcl_ApplyObjCmd */
    const Tcl_ObjType *byteCodeType;
				/* &tclByteCodeType */
    Tcl_NRPostProc *clearRootEnsemble;
				/* TclClearRootEnsemble */
    CompileProc *compileBasic1ArgCmd;
    CompileProc *compileBasic1Or2ArgCmd;
    CompileProc *compileBasic2ArgCmd;
    CompileProc *compileBasicMin1ArgCmd;
    CompileProc *compileInfoObjectClassCmd;
    CompileProc *compileInfoObjectCreationIdCmd;
    CompileProc *compileInfoObjectIsACmd;
    CompileProc *compileInfoObjectNamespaceCmd;
    CompileProc *compileObjectNextCmd;
    CompileProc *compileObjectNextToCmd;
    CompileProc *compileObjectSelfCmd;
				/* TclCompile...Cmd */
    int (*copyNamespaceProcedures)(Tcl_Interp *interp, Namespace *srcNsPtr,
	    Namespace *tgtNsPtr);
				/* TclCopyNamespaceProcedures */
    int (*copyNamespaceVariables)(Tcl_Interp *interp, Namespace *originNs,
	    Namespace *targetNs);
				/* TclCopyNamespaceVariables */
    int (*createConstantInNS)(Tcl_Interp *interp, Namespace *nsPtr,
	    Tcl_Obj *nameObj, Tcl_Obj *valueObj);
				/* TclCreateConstantInNS */
    Tcl_Command (*createObjCommandInNs)(Tcl_Interp *interp,
	    const char *cmdName, Tcl_Namespace *nsPtr, Tcl_ObjCmdProc2 *proc,
	    void *clientData, Tcl_CmdDeleteProc *deleteProc);
				/* TclCreateObjCommandInNs */
    int (*dictPutString)(Tcl_Interp *interp, Tcl_Obj *dictPtr,
	    const char *key, const char *value);
				/* TclDictPutString */
    char *(*dStringAppendObj)(Tcl_DString *dsPtr, Tcl_Obj *objPtr);
				/* TclDStringAppendObj */
    int (*listObjAppendElements)(Tcl_Interp *interp, Tcl_Obj *toObj,
	    Tcl_Size elemCount, Tcl_Obj *const elemObjv[]);
				/* TclListObjAppendElements */
    Tcl_Obj *(*listObjCopy)(Tcl_Interp *interp, Tcl_Obj *listPtr);
				/* TclListObjCopy */
    Tcl_Command (*makeEnsemble)(Tcl_Interp *interp, const char *name,
	    const EnsembleImplMap map[]);
				/* TclMakeEnsemble */
    Tcl_Obj *(*newNamespaceObj)(Tcl_Namespace *namespacePtr);
				/* TclNewNamespaceObj */
    Tcl_Command (*nrCreateCommandInNs)(Tcl_Interp *interp,
	    const char *cmdName, Tcl_Namespace *nsPtr, Tcl_ObjCmdProc2 *proc,
	    Tcl_ObjCmdProc2 *nreProc, void *clientData,
	    Tcl_CmdDeleteProc *deleteProc);
				/* TclNRCreateCommandInNs */
    void (*nsDecrRefCount)(Namespace *nsPtr);
				/* TclNsDecrRefCount */
    Var *(*objLookupVarEx)(Tcl_Interp *interp, Tcl_Obj *part1Ptr,
	    Tcl_Obj *part2Ptr, int flags, const char *msg, int createPart1,
	    int createPart2, Var **arrayPtrPtr);
				/* TclObjLookupVarEx */
    int (*ptrObjMakeUpvarIdx)(Tcl_Interp *interp, Var *otherPtr,
	    Tcl_Obj *myNamePtr, int myFlags, Tcl_Size index);
				/* TclPtrObjMakeUpvarIdx */
    void (*pushTailcallPoint)(Tcl_Interp *interp);
				/* TclPushTailcallPoint */
    Tcl_Size (*scanElement)(const char *string, Tcl_Size length,
	    char *flagPtr);	/* TclScanElement */
    int (*stringCmp)(Tcl_Obj *value1Ptr, Tcl_Obj *value2Ptr, int checkEq,
	    int nocase, Tcl_Size reqlength);
				/* TclStringCmp */
#endif /* !TCL_MOD_OO_OFF */
} TclOOCore;

#define TCL_OO_CORE_KEY "tcl::oo::core"

MODULE_SCOPE const TclModule tclOOModule;
MODULE_SCOPE void	TclOOCoreInit(Tcl_Interp *interp);
MODULE_SCOPE const TclOOHooks *TclOOGetHooks(Tcl_Interp *interp, int load);
#endif /* TCL_MOD_OO */

#endif /* TCL_OO_CORE_H */

/*
 * Local Variables:
 * mode: c
 * c-basic-offset: 4
 * fill-column: 78
 * End:
 */
