/*
 * tclOOCore.c --
 *
 *	The core's part of TclOO when TclOO is the package tcl::oo
 *	(TCL_MOD_OO): the package sets up TclOO in an interpreter on its
 *	first use. Until then the interpreter has lazy commands for the
 *	commands in ::oo (TclLazyObjCmd), the [info object] and [info class]
 *	entries that lead to two of them, the namespaces where scripts add
 *	their own definition commands, and [package ifneeded] entries for
 *	tcl::oo and TclOO. The core's TclOO instructions and
 *	[::tcl::unsupported::disassemble] reach TclOO through a table of
 *	functions (TclOOGetHooks); the package gets the core functions it
 *	needs through a table stored as interpreter AssocData. With
 *	TCL_MOD_OO_OFF there is no package: the lazy commands fail with the
 *	[package require] error, and the core has no table for a package.
 *
 * Copyright © 2026 The Tcl Core Team.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

#include "tclInt.h"
#include "tclOOCore.h"
#include "tclCompile.h"

#ifdef TCL_MOD_OO

/*
 * The package's table of functions, the same in every interpreter. The
 * package sets it (beginInit) in each thread before it sets up TclOO in an
 * interpreter there, so a thread that has an interpreter with TclOO has
 * seen it under ooHooksMutex and may read it without the mutex
 * (TclOOGetHooks). TclGetModuleHooks reads it under its own mutex; only the
 * same value is ever stored.
 */

static const void *ooHooks = NULL;
TCL_DECLARE_MUTEX(ooHooksMutex)

const TclModule tclOOModule = {
    "tcl::oo", "Oo", &ooHooks, NULL
};

/*
 * The commands TclOO creates directly in ::oo: lazy commands until the
 * package is loaded.
 */

#define OO_NS "::oo::"
static const TclLazyCommand ooCommands[] = {
    {&tclOOModule, OO_NS "class"},
    {&tclOOModule, OO_NS "object"},
    {&tclOOModule, OO_NS "define"},
    {&tclOOModule, OO_NS "objdefine"},
    {&tclOOModule, OO_NS "copy"},
    {&tclOOModule, OO_NS "abstract"},
    {&tclOOModule, OO_NS "singleton"},
    {&tclOOModule, OO_NS "configurable"},
    {&tclOOModule, OO_NS "Slot"},
    {&tclOOModule, OO_NS "SingletonInstance"},
    {&tclOOModule, OO_NS "DelegateName"},
    {&tclOOModule, OO_NS "UnknownDefinition"},
    {&tclOOModule, OO_NS "InfoObject"},
    {&tclOOModule, OO_NS "InfoClass"},
    {NULL, NULL}
};

#ifndef TCL_MOD_OO_OFF
/*
 * The namespaces besides ::oo where TclOO creates commands. A script may
 * put commands there before first use (the core creates the first three
 * namespaces itself); TclOO would replace them and run their delete traces
 * while it sets itself up. OoBeginInit sets aside every command in these,
 * and in OO_SUBTREE and all namespaces below it (TclOO creates two there).
 */

static const char *const ooNamespaces[] = {
    OO_NS "define",
    OO_NS "objdefine",
    OO_NS "Helpers",
    OO_NS "InfoObject",
    OO_NS "InfoClass",
    NULL
};
#define OO_SUBTREE OO_NS "configuresupport"

/*
 * The core's lazy commands that beginInit deleted while other namespaces
 * still imported them, or while they had traces, until endInit hands those
 * imports and traces to TclOO's commands of the same name. Kept as
 * AssocData under OO_PENDING_KEY.
 */

#define OO_PENDING_KEY "tcl::oo::pending"

typedef struct PendingCommand {
    Command *cmdPtr;		/* The deleted lazy command; holds a
				 * reference, and still the list of its
				 * imports. */
    Tcl_Obj *nameObj;		/* Its fully qualified name. */
    CommandTrace *tracePtr;	/* Its traces, taken off it before it was
				 * deleted, so that none of them fired. */
    int execTraces;		/* Whether it had CMD_HAS_EXEC_TRACES. */
    struct PendingCommand *nextPtr;
} PendingCommand;

/*
 * The commands a script put at TclOO's names before first use. beginInit
 * moves them into a namespace of their own, so that TclOO can create its
 * commands; endInit moves them back over TclOO's, as if the script had
 * defined them after TclOO was set up, which is what a core with TclOO
 * built in shows. Their imports go along. Kept as AssocData under
 * OO_ASIDE_KEY.
 */

#define OO_ASIDE_KEY "tcl::oo::setAside"
#define OO_ASIDE_NS "::tcl::OoSetAside"

typedef struct AsideCommand {
    Command *cmdPtr;		/* The command; holds a reference. */
    Tcl_Obj *nameObj;		/* Its fully qualified name before. */
    struct AsideCommand *nextPtr;
} AsideCommand;

typedef struct SetAside {
    Tcl_Obj *nsNameObj;		/* The namespace that holds them. */
    Tcl_Size count;		/* Commands moved there so far. */
    AsideCommand *firstPtr;	/* In the order they were moved, */
    AsideCommand *lastPtr;	/* so the last one for a name wins. */
} SetAside;

static int		IsOwnLazyCommand(Command *cmdPtr,
			    const char *fullName);
static Tcl_HashEntry *	FindRenamedEntry(Namespace *nsPtr);
static int		CheckNoRename(Tcl_Interp *interp);
static Command *	FindExactCommand(Tcl_Interp *interp,
			    const char *fullName, int create,
			    Namespace **nsPtrPtr, const char **tailPtr);
static void		MoveCommand(Tcl_Interp *interp, Command *cmdPtr,
			    Namespace *nsPtr, const char *tail);
static void		TakeName(Tcl_Interp *interp, const char *fullName);
static void		SetNamespaceAside(Tcl_Interp *interp,
			    const char *nsName, int subtree);
static void		DeleteLazyCommand(Tcl_Interp *interp,
			    Command *cmdPtr, const char *fullName);
static void		ReleaseTraces(Tcl_Interp *interp, Command *cmdPtr,
			    CommandTrace *tracePtr, const char *fullName);
static void		SetCommandAside(Tcl_Interp *interp, Command *cmdPtr,
			    const char *fullName);
static int		OoBeginInit(Tcl_Interp *interp,
			    const TclOOHooks *hooks);
static void		OoEndInit(Tcl_Interp *interp);
static Tcl_Namespace *	OoAdoptNamespace(Tcl_Interp *interp,
			    const char *name, void *clientData,
			    Tcl_NamespaceDeleteProc *deleteProc);
static Tcl_InterpDeleteProc PendingDeleteProc;
static Tcl_InterpDeleteProc SetAsideDeleteProc;
static Tcl_ObjCmdProc2	OoLoadObjCmd;

static const TclOOCore ooCore = {
    OoBeginInit,
    OoEndInit,
    OoAdoptNamespace,
    TclRegisterCommandTypeName,
    TclAliasCreate,
    Tcl_ApplyObjCmd,
    &tclByteCodeType,
    TclClearRootEnsemble,
    TclCompileBasic1ArgCmd,
    TclCompileBasic1Or2ArgCmd,
    TclCompileBasic2ArgCmd,
    TclCompileBasicMin1ArgCmd,
    TclCompileInfoObjectClassCmd,
    TclCompileInfoObjectCreationIdCmd,
    TclCompileInfoObjectIsACmd,
    TclCompileInfoObjectNamespaceCmd,
    TclCompileObjectNextCmd,
    TclCompileObjectNextToCmd,
    TclCompileObjectSelfCmd,
    TclCopyNamespaceProcedures,
    TclCopyNamespaceVariables,
    TclCreateConstantInNS,
    TclCreateObjCommandInNs,
    TclDictPutString,
    TclDStringAppendObj,
    TclListObjAppendElements,
    TclListObjCopy,
    TclMakeEnsemble,
    TclNewNamespaceObj,
    TclNRCreateCommandInNs,
    TclNsDecrRefCount,
    TclObjLookupVarEx,
    TclPtrObjMakeUpvarIdx,
    TclPushTailcallPoint,
    TclScanElement,
    TclStringCmp
};

/*
 * Both names load the package (::tcl::OoLoad, below); setting up TclOO
 * then replaces these entries with its own.
 */

static const char ooIfNeededScript[] =
#ifndef TCL_NO_DEPRECATED
"package ifneeded TclOO " TCLOO_PATCHLEVEL " {::tcl::OoLoad TclOO};"
#endif
"package ifneeded tcl::oo " TCLOO_PATCHLEVEL " {::tcl::OoLoad tcl::oo}";
#define OO_IFNEEDED_LOAD "::tcl::OoLoad tcl::oo"
#endif /* !TCL_MOD_OO_OFF */

/*
 *----------------------------------------------------------------------
 *
 * TclOOCoreInit --
 *
 *	Called by Tcl_CreateInterp in place of TclOOInit: prepares the
 *	interpreter for setting up TclOO on first use.
 *
 * Results:
 *	None.
 *
 * Side effects:
 *	Creates the lazy commands in ::oo (exported as TclOO exports them),
 *	the namespaces ::oo::define, ::oo::objdefine and ::oo::Helpers,
 *	[info object] and [info class], the [package ifneeded] entries and
 *	::tcl::OoLoad, and the AssocData TCL_OO_CORE_KEY.
 *
 *----------------------------------------------------------------------
 */

void
TclOOCoreInit(
    Tcl_Interp *interp)
{
    Tcl_Namespace *ooNs;
    Tcl_Command infoCmd;
    Tcl_Obj *mapDict;

    /*
     * Tcl_CreateInterp does not clear the Interp structure; TclOOInit sets
     * this field when TclOO is built in, and here it means "TclOO is set
     * up" (TclOOGetHooks).
     */

    ((Interp *) interp)->objectFoundation = NULL;
    TclCreateLazyCommands(interp, ooCommands);
    ooNs = Tcl_FindNamespace(interp, "::oo", NULL, TCL_GLOBAL_ONLY);
    Tcl_Export(interp, ooNs, "[a-z]*", 1);

    /*
     * Scripts and packages add their own commands here before they use
     * TclOO ([proc ::oo::define::classmethod ...]).
     */

    Tcl_CreateNamespace(interp, "::oo::define", NULL, NULL);
    Tcl_CreateNamespace(interp, "::oo::objdefine", NULL, NULL);
    Tcl_CreateNamespace(interp, "::oo::Helpers", NULL, NULL);

    /*
     * [info object] and [info class], as TclOOInitInfo installs them.
     */

    infoCmd = Tcl_FindCommand(interp, "info", NULL, TCL_GLOBAL_ONLY);
    if (infoCmd) {
	Tcl_GetEnsembleMappingDict(NULL, infoCmd, &mapDict);
	TclDictPutString(NULL, mapDict, "object", "::oo::InfoObject");
	TclDictPutString(NULL, mapDict, "class", "::oo::InfoClass");
	Tcl_SetEnsembleMappingDict(interp, infoCmd, mapDict);
    }

#ifndef TCL_MOD_OO_OFF
    Tcl_CreateObjCommand2(interp, "::tcl::OoLoad", OoLoadObjCmd, NULL, NULL);
    if (Tcl_EvalEx(interp, ooIfNeededScript, TCL_INDEX_NONE, 0) != TCL_OK) {
	Tcl_Panic("%s", Tcl_GetStringResult(interp));
    }
    Tcl_ResetResult(interp);

    /*
     * Without a package (TCL_MOD_OO_OFF) there is no table: a tcl::oo
     * built for another mode then fails to load, with an error.
     */

    Tcl_SetAssocData(interp, TCL_OO_CORE_KEY, NULL, (void *) &ooCore);
#endif
}

/*
 *----------------------------------------------------------------------
 *
 * TclOOGetHooks --
 *
 *	The table of TclOO functions for an interpreter: only one that has
 *	set up TclOO may use them.
 *
 * Results:
 *	The table if TclOO is set up in interp. Otherwise NULL when load is 0
 *	(the interpreter result is untouched); else the table after loading
 *	the package, or NULL with the error in interp if that fails.
 *
 * Side effects:
 *	May load the package.
 *
 *----------------------------------------------------------------------
 */

const TclOOHooks *
TclOOGetHooks(
    Tcl_Interp *interp,
    int load)
{
    Tcl_InterpState state;

    if (((Interp *) interp)->objectFoundation == NULL) {
	if (!load) {
	    return NULL;
	}
	state = Tcl_SaveInterpState(interp, TCL_OK);
	if (TclModuleRequire(interp, &tclOOModule) != TCL_OK) {
	    Tcl_DiscardInterpState(state);
	    return NULL;
	}
	if (((Interp *) interp)->objectFoundation == NULL
		|| ooHooks == NULL) {
	    Tcl_DiscardInterpState(state);
	    Tcl_SetObjResult(interp, Tcl_NewStringObj(
		    "package tcl::oo did not set up TclOO", TCL_AUTO_LENGTH));
	    Tcl_SetErrorCode(interp, "TCL", "PACKAGE", "HOOKS", (char *)NULL);
	    return NULL;
	}
	(void) Tcl_RestoreInterpState(interp, state);
    }
    return (const TclOOHooks *) ooHooks;
}

#ifndef TCL_MOD_OO_OFF
/*
 *----------------------------------------------------------------------
 *
 * OoLoadObjCmd --
 *
 *	Implements [::tcl::OoLoad tcl::oo|TclOO], the script of the core's
 *	[package ifneeded] entries: loads the package. TclOO requires
 *	tcl::oo, which provides both. A safe interpreter loads tcl::oo
 *	through its nearest ancestor that is not safe (TclModuleRequire). Any
 *	other interpreter takes the package's own [package ifneeded] entry
 *	from the core modules of this build (TclRegisterCoreModules, when it
 *	finds their directory), or else looks for it with the [package
 *	unknown] handler, as [package require] does, and runs it.
 *
 * Results:
 *	A standard Tcl result.
 *
 * Side effects:
 *	Loads the package; the [package unknown] handler may define other
 *	packages too.
 *
 *----------------------------------------------------------------------
 */

static int
OoLoadObjCmd(
    TCL_UNUSED(void *),
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    static const char *const names[] = {"TclOO", "tcl::oo", NULL};
    Interp *iPtr = (Interp *) interp;
    Tcl_Obj *cmdObj, *scriptObj;
    const char *script;
    int index, code, scan = 1;

    if (objc != 2) {
	Tcl_WrongNumArgs(interp, 1, objv, "package");
	return TCL_ERROR;
    }
    if (Tcl_GetIndexFromObj(interp, objv[1], names, "package", 0,
	    &index) != TCL_OK) {
	return TCL_ERROR;
    }
    if (index == 0) {
	return (Tcl_PkgRequireEx(interp, "tcl::oo", TCLOO_PATCHLEVEL, 1,
		NULL) == NULL) ? TCL_ERROR : TCL_OK;
    }

    /*
     * Also when TclOO is set up already: then TclOOInit failed after
     * building TclOO, before it provided the packages, and loading the
     * package again provides them (Oo_Init).
     */

    if (Tcl_IsSafe(interp)) {
	return TclModuleRequire(interp, &tclOOModule);
    }

    /*
     * The core modules installed for this build come first: their entry
     * for tcl::oo replaces this one, and then no scan is needed. Asking for
     * the entry adds it (MaterializePackage, tclPkg.c).
     */

#ifdef TCL_HAVE_CORE_MODULES
    cmdObj = Tcl_NewStringObj(
	    "::package ifneeded tcl::oo " TCLOO_PATCHLEVEL, TCL_AUTO_LENGTH);
    Tcl_IncrRefCount(cmdObj);
    code = Tcl_EvalObjEx(interp, cmdObj, TCL_EVAL_GLOBAL);
    Tcl_DecrRefCount(cmdObj);
    if (code != TCL_OK) {
	return code;
    }
    script = TclGetString(Tcl_GetObjResult(interp));
    scan = (script[0] == '\0' || strcmp(script, OO_IFNEEDED_LOAD) == 0);
    Tcl_ResetResult(interp);
#endif

    /*
     * Run the [package unknown] handler as PkgRequireCoreStep1 does. It
     * replaces this entry with the package's own, if it finds one; changing
     * the entry that [package require] is running is safe, it runs a copy.
     */

    if (scan && iPtr->packageUnknown != NULL) {
	cmdObj = Tcl_ObjPrintf("%s tcl::oo %s", iPtr->packageUnknown,
		TCLOO_PATCHLEVEL);
	Tcl_IncrRefCount(cmdObj);
	code = Tcl_EvalObjEx(interp, cmdObj, TCL_EVAL_GLOBAL);
	Tcl_DecrRefCount(cmdObj);
	if (code != TCL_OK && code != TCL_ERROR) {
	    Tcl_SetObjResult(interp, Tcl_ObjPrintf(
		    "bad return code: %d", code));
	    Tcl_SetErrorCode(interp, "TCL", "PACKAGE", "BADRESULT",
		    (char *)NULL);
	    code = TCL_ERROR;
	}
	if (code != TCL_OK) {
	    Tcl_AddErrorInfo(interp, "\n    (\"package unknown\" script)");
	    return code;
	}
    }

    /*
     * The entry now, from [package ifneeded].
     */

    cmdObj = Tcl_NewStringObj(
	    "::package ifneeded tcl::oo " TCLOO_PATCHLEVEL, TCL_AUTO_LENGTH);
    Tcl_IncrRefCount(cmdObj);
    code = Tcl_EvalObjEx(interp, cmdObj, TCL_EVAL_GLOBAL);
    Tcl_DecrRefCount(cmdObj);
    if (code != TCL_OK) {
	return code;
    }
    scriptObj = Tcl_GetObjResult(interp);
    script = TclGetString(scriptObj);
    if (script[0] == '\0' || strcmp(script, OO_IFNEEDED_LOAD) == 0) {
	Tcl_SetObjResult(interp, Tcl_NewStringObj(
		"can't find package tcl::oo", TCL_AUTO_LENGTH));
	Tcl_SetErrorCode(interp, "TCL", "PACKAGE", "UNFOUND", (char *)NULL);
	return TCL_ERROR;
    }
    Tcl_IncrRefCount(scriptObj);
    Tcl_ResetResult(interp);
    code = Tcl_EvalObjEx(interp, scriptObj, TCL_EVAL_GLOBAL);
    Tcl_DecrRefCount(scriptObj);
    return code;
}

/*
 * A lazy command of this package under its own name. One that a script
 * renamed stays: it forwards to TclOO's command, as other lazy commands do.
 */

static int
IsOwnLazyCommand(
    Command *cmdPtr,
    const char *fullName)	/* The name it is found under. */
{
    const TclLazyCommand *lazyPtr;

    if (cmdPtr->objProc2 != TclLazyObjCmd) {
	return 0;
    }
    lazyPtr = (const TclLazyCommand *) cmdPtr->objClientData2;
    return lazyPtr->module == &tclOOModule
	    && strcmp(lazyPtr->name, fullName) == 0;
}

/*
 * The command at a fully qualified name, looked up in its namespace's
 * table, so that no command resolver can redirect the lookup. Also returns
 * the namespace (created if create is set, else NULL if it doesn't exist)
 * and the name's tail.
 */

static Command *
FindExactCommand(
    Tcl_Interp *interp,
    const char *fullName,
    int create,
    Namespace **nsPtrPtr,
    const char **tailPtr)
{
    const char *tail = fullName + strlen(fullName);
    Tcl_DString ds;
    Namespace *nsPtr;
    Tcl_HashEntry *hPtr;

    while (tail > fullName + 2 && !(tail[-1] == ':' && tail[-2] == ':')) {
	tail--;
    }
    *tailPtr = tail;
    Tcl_DStringInit(&ds);
    Tcl_DStringAppend(&ds, fullName, tail - 2 - fullName);
    nsPtr = (Namespace *) Tcl_FindNamespace(interp, Tcl_DStringValue(&ds),
	    NULL, TCL_GLOBAL_ONLY);
    if (nsPtr == NULL && create) {
	nsPtr = (Namespace *) Tcl_CreateNamespace(interp,
		Tcl_DStringValue(&ds), NULL, NULL);
    }
    Tcl_DStringFree(&ds);
    *nsPtrPtr = nsPtr;
    if (nsPtr == NULL) {
	return NULL;
    }
    hPtr = Tcl_FindHashEntry(&nsPtr->cmdTable, tail);
    return (hPtr == NULL) ? NULL : (Command *) Tcl_GetHashValue(hPtr);
}

/*
 * Moves a command to a free name in another namespace, as TclRenameCommand
 * does, but without rename traces: to the script it is the same command
 * under the same name. Its imports keep pointing to it.
 */

static void
MoveCommand(
    Tcl_Interp *interp,
    Command *cmdPtr,
    Namespace *nsPtr,		/* The namespace to move it to. */
    const char *tail)		/* Its name there; must be free. */
{
    Interp *iPtr = (Interp *) interp;
    Namespace *oldNsPtr = cmdPtr->nsPtr;
    Tcl_HashEntry *oldHPtr = cmdPtr->hPtr, *hPtr;
    int isNew;

    hPtr = Tcl_CreateHashEntry(&nsPtr->cmdTable, tail, &isNew);
    Tcl_SetHashValue(hPtr, cmdPtr);
    cmdPtr->hPtr = hPtr;
    cmdPtr->nsPtr = nsPtr;
    TclResetShadowedCmdRefs(interp, cmdPtr);
    TclInvalidateNsCmdLookup(oldNsPtr);
    TclInvalidateNsCmdLookup(nsPtr);
    TclInvalidateCmdLiteral(interp, tail, nsPtr);
    Tcl_DeleteHashEntry(oldHPtr);
    cmdPtr->cmdEpoch++;
    if (cmdPtr->compileProc != NULL) {
	iPtr->compileEpoch++;
    }
}

/*
 * Frees a name for OoBeginInit: deletes the core's lazy command there, or
 * sets aside whatever other command is there. Runs no script.
 */

static void
TakeName(
    Tcl_Interp *interp,
    const char *fullName)
{
    Namespace *nsPtr;
    const char *tail;
    Command *cmdPtr = FindExactCommand(interp, fullName, 0, &nsPtr, &tail);

    if (cmdPtr == NULL) {
	return;
    }
    if (cmdPtr->flags & CMD_DYING) {
	/* Being deleted: this frees the name at once. */
	Tcl_DeleteCommandFromToken(interp, (Tcl_Command) cmdPtr);
	return;
    }
    if (IsOwnLazyCommand(cmdPtr, fullName)) {
	DeleteLazyCommand(interp, cmdPtr, fullName);
	return;
    }
    SetCommandAside(interp, cmdPtr, fullName);
}

/*
 * Sets aside every command in a namespace (TakeName), and with subtree set
 * in all namespaces below it too, breadth first, without recursion.
 */

static void
SetNamespaceAside(
    Tcl_Interp *interp,
    const char *nsName,
    int subtree)
{
    Tcl_Obj *todoObj, *nsNameObj, *namesObj, *nameObj, **names;
    Tcl_HashTable *childTablePtr;
    Tcl_HashSearch search;
    Tcl_HashEntry *hPtr;
    Namespace *nsPtr;
    Tcl_Size i, j, count;

    TclNewObj(todoObj);
    Tcl_IncrRefCount(todoObj);
    Tcl_ListObjAppendElement(NULL, todoObj,
	    Tcl_NewStringObj(nsName, TCL_AUTO_LENGTH));
    for (i = 0; Tcl_ListObjIndex(NULL, todoObj, i, &nsNameObj) == TCL_OK
	    && nsNameObj != NULL; i++) {
	nsPtr = (Namespace *) Tcl_FindNamespace(interp,
		TclGetString(nsNameObj), NULL, TCL_GLOBAL_ONLY);
	if (nsPtr == NULL) {
	    continue;
	}

	/*
	 * Collect the names first: setting a command aside changes the
	 * table.
	 */

	TclNewObj(namesObj);
	Tcl_IncrRefCount(namesObj);
	for (hPtr = Tcl_FirstHashEntry(&nsPtr->cmdTable, &search);
		hPtr != NULL; hPtr = Tcl_NextHashEntry(&search)) {
	    TclNewObj(nameObj);
	    Tcl_GetCommandFullName(interp,
		    (Tcl_Command) Tcl_GetHashValue(hPtr), nameObj);
	    Tcl_ListObjAppendElement(NULL, namesObj, nameObj);
	}
	if (subtree) {
#ifndef BREAK_NAMESPACE_COMPAT
	    childTablePtr = &nsPtr->childTable;
#else
	    childTablePtr = nsPtr->childTablePtr;
#endif
	    if (childTablePtr != NULL) {
		for (hPtr = Tcl_FirstHashEntry(childTablePtr, &search);
			hPtr != NULL; hPtr = Tcl_NextHashEntry(&search)) {
		    Tcl_ListObjAppendElement(NULL, todoObj, Tcl_NewStringObj(
			    ((Namespace *) Tcl_GetHashValue(hPtr))->fullName,
			    TCL_AUTO_LENGTH));
		}
	    }
	}
	Tcl_ListObjGetElements(NULL, namesObj, &count, &names);
	for (j = 0; j < count; j++) {
	    TakeName(interp, TclGetString(names[j]));
	}
	Tcl_DecrRefCount(namesObj);
    }
    Tcl_DecrRefCount(todoObj);
}

/*
 * Deletes a lazy command of the core in ::oo without running a script. Its
 * import references (from [namespace import oo::*] before first use) are
 * kept for OoEndInit, as TclCreateObjCommandInNs keeps them when it
 * replaces a command, and so are its traces, taken off it first so that
 * none fires: upstream they are on TclOO's command from the start.
 */

static void
DeleteLazyCommand(
    Tcl_Interp *interp,
    Command *cmdPtr,
    const char *fullName)
{
    PendingCommand *pendingPtr;
    ActiveCommandTrace *activePtr;

    if (cmdPtr->importRefPtr == NULL && cmdPtr->tracePtr == NULL) {
	Tcl_DeleteCommandFromToken(interp, (Tcl_Command) cmdPtr);
	return;
    }

    /*
     * The core may be running the command's traces: first use from one of
     * them. A scan in reverse order (leave traces, TclCheckExecutionTraces)
     * starts again from the command's list for each trace, which is about
     * to be empty, so it has to end here. A scan in order goes on with the
     * next trace, which stays valid: it moves to TclOO's command, or
     * ReleaseTraces ends that scan too.
     */

    for (activePtr = ((Interp *) interp)->activeCmdTracePtr;
	    activePtr != NULL; activePtr = activePtr->nextPtr) {
	if (activePtr->cmdPtr == cmdPtr && activePtr->reverseScan) {
	    activePtr->nextTracePtr = NULL;
	}
    }

    /*
     * Keep the imports, the traces and the reference to the command, whose
     * list of imports DeleteImportedCmd still uses if an import is deleted.
     */

    cmdPtr->refCount++;
    pendingPtr = (PendingCommand *) Tcl_Alloc(sizeof(PendingCommand));
    pendingPtr->cmdPtr = cmdPtr;
    pendingPtr->nameObj = Tcl_NewStringObj(fullName, TCL_AUTO_LENGTH);
    Tcl_IncrRefCount(pendingPtr->nameObj);
    pendingPtr->tracePtr = cmdPtr->tracePtr;
    pendingPtr->execTraces = (cmdPtr->flags & CMD_HAS_EXEC_TRACES) != 0;
    cmdPtr->tracePtr = NULL;
    cmdPtr->flags &= ~CMD_HAS_EXEC_TRACES;
    pendingPtr->nextPtr = (PendingCommand *)
	    Tcl_GetAssocData(interp, OO_PENDING_KEY, NULL);
    Tcl_SetAssocData(interp, OO_PENDING_KEY, PendingDeleteProc,
	    pendingPtr);
    cmdPtr->flags |= CMD_REDEF_IN_PROGRESS;
    Tcl_DeleteCommandFromToken(interp, (Tcl_Command) cmdPtr);
}

/*
 * Moves a script's command at one of TclOO's names into the namespace
 * OO_ASIDE_NS (or a variant of that name that is free), which OoEndInit
 * deletes again.
 */

static void
SetCommandAside(
    Tcl_Interp *interp,
    Command *cmdPtr,
    const char *fullName)
{
    SetAside *asidePtr = (SetAside *)
	    Tcl_GetAssocData(interp, OO_ASIDE_KEY, NULL);
    AsideCommand *entryPtr;
    Namespace *nsPtr = NULL;
    char tail[TCL_INTEGER_SPACE];
    Tcl_Size i;

    if (asidePtr != NULL) {
	nsPtr = (Namespace *) Tcl_FindNamespace(interp,
		TclGetString(asidePtr->nsNameObj), NULL, TCL_GLOBAL_ONLY);
    } else {
	asidePtr = (SetAside *) Tcl_Alloc(sizeof(SetAside));
	asidePtr->nsNameObj = NULL;
	asidePtr->count = 0;
	asidePtr->firstPtr = asidePtr->lastPtr = NULL;
	Tcl_SetAssocData(interp, OO_ASIDE_KEY, SetAsideDeleteProc, asidePtr);
    }
    if (nsPtr == NULL) {
	if (asidePtr->nsNameObj != NULL) {
	    Tcl_DecrRefCount(asidePtr->nsNameObj);
	}
	asidePtr->nsNameObj = Tcl_NewStringObj(OO_ASIDE_NS, TCL_AUTO_LENGTH);
	for (i = 1; Tcl_FindNamespace(interp,
		TclGetString(asidePtr->nsNameObj), NULL,
		TCL_GLOBAL_ONLY) != NULL; i++) {
	    Tcl_SetObjLength(asidePtr->nsNameObj, sizeof(OO_ASIDE_NS) - 1);
	    Tcl_AppendPrintfToObj(asidePtr->nsNameObj, "%" TCL_SIZE_MODIFIER
		    "d", i);
	}
	Tcl_IncrRefCount(asidePtr->nsNameObj);
	nsPtr = (Namespace *) Tcl_CreateNamespace(interp,
		TclGetString(asidePtr->nsNameObj), NULL, NULL);
    }

    entryPtr = (AsideCommand *) Tcl_Alloc(sizeof(AsideCommand));
    entryPtr->cmdPtr = cmdPtr;
    cmdPtr->refCount++;
    entryPtr->nameObj = Tcl_NewStringObj(fullName, TCL_AUTO_LENGTH);
    Tcl_IncrRefCount(entryPtr->nameObj);
    entryPtr->nextPtr = NULL;
    if (asidePtr->lastPtr == NULL) {
	asidePtr->firstPtr = entryPtr;
    } else {
	asidePtr->lastPtr->nextPtr = entryPtr;
    }
    asidePtr->lastPtr = entryPtr;

    /*
     * Only this function puts commands in the namespace, and OoBeginInit
     * runs no script (the lazy commands' traces move without firing), so
     * the next number is free; skipping taken names is only a safeguard.
     */

    do {
	snprintf(tail, sizeof(tail), "%" TCL_SIZE_MODIFIER "d",
		asidePtr->count++);
    } while (Tcl_FindHashEntry(&nsPtr->cmdTable, tail) != NULL);
    MoveCommand(interp, cmdPtr, nsPtr, tail);
}

/*
 *----------------------------------------------------------------------
 *
 * OoBeginInit --
 *
 *	The package calls this (TclOOCore.beginInit) before it sets up TclOO
 *	in an interpreter. TclOO creates its commands in ::oo and in the
 *	namespaces of ooNamespaces and OO_SUBTREE, partly with
 *	Tcl_NewObjectInstance, which fails if the name exists, and otherwise
 *	replacing what is there. So the core's lazy commands in ::oo go, and
 *	any other command a script put at one of TclOO's names in ::oo, or
 *	anywhere in those namespaces, is set aside until OoEndInit. Not while
 *	a command there is being renamed (CheckNoRename).
 *
 * Results:
 *	TCL_OK. TCL_ERROR, with an error in interp (error code TCL OO
 *	RENAME), while a command there is being renamed; then nothing has
 *	changed, and the package must not set up TclOO.
 *
 * Side effects:
 *	Sets the process-wide hook table; deletes the lazy commands in ::oo
 *	that still have their own name (IsOwnLazyCommand) and moves the other
 *	commands away. Until OoEndInit, the imports of those commands must not
 *	be called.
 *
 *----------------------------------------------------------------------
 */

static int
OoBeginInit(
    Tcl_Interp *interp,
    const TclOOHooks *hooks)
{
    const TclLazyCommand *lazyPtr;
    const char *const *namePtr;

    if (CheckNoRename(interp) != TCL_OK) {
	return TCL_ERROR;
    }

    Tcl_MutexLock(&ooHooksMutex);
    if (ooHooks == NULL) {
	ooHooks = hooks;
    }
    Tcl_MutexUnlock(&ooHooksMutex);

    /*
     * None of this runs a script, so nothing can take a name again.
     */

    for (lazyPtr = ooCommands; lazyPtr->name != NULL; lazyPtr++) {
	TakeName(interp, lazyPtr->name);
    }
    for (namePtr = ooNamespaces; *namePtr != NULL; namePtr++) {
	SetNamespaceAside(interp, *namePtr, 0);
    }
    SetNamespaceAside(interp, OO_SUBTREE, 1);
    return TCL_OK;
}

/*
 * An entry of a namespace's command table whose command is being renamed:
 * TclRenameCommand gives the command its new entry, runs the rename traces
 * and only then deletes the old entry, which until then still points to
 * the command. NULL if there is none.
 */

static Tcl_HashEntry *
FindRenamedEntry(
    Namespace *nsPtr)
{
    Tcl_HashSearch search;
    Tcl_HashEntry *hPtr;

    for (hPtr = Tcl_FirstHashEntry(&nsPtr->cmdTable, &search);
	    hPtr != NULL; hPtr = Tcl_NextHashEntry(&search)) {
	if (((Command *) Tcl_GetHashValue(hPtr))->hPtr != hPtr) {
	    return hPtr;
	}
    }
    return NULL;
}

/*
 * For OoBeginInit: fails with an error (error code TCL OO RENAME) while a
 * command in ::oo, in the namespaces of ooNamespaces, or in OO_SUBTREE or a
 * namespace below it is being renamed (first use from a rename trace).
 * Deleting that command or setting it aside would leave its old entry to
 * TclOO, which TclRenameCommand deletes afterwards. Changes nothing.
 */

static int
CheckNoRename(
    Tcl_Interp *interp)
{
    const char *const *namePtr;
    Namespace *nsPtr, **todo;
    Tcl_HashTable *childTablePtr;
    Tcl_HashSearch search;
    Tcl_HashEntry *hPtr, *renamedPtr = NULL;
    Tcl_Size count = 0, size = 8;

    nsPtr = (Namespace *) Tcl_FindNamespace(interp, "::oo", NULL,
	    TCL_GLOBAL_ONLY);
    if (nsPtr != NULL) {
	renamedPtr = FindRenamedEntry(nsPtr);
    }
    for (namePtr = ooNamespaces; *namePtr != NULL && renamedPtr == NULL;
	    namePtr++) {
	nsPtr = (Namespace *) Tcl_FindNamespace(interp, *namePtr, NULL,
		TCL_GLOBAL_ONLY);
	if (nsPtr != NULL) {
	    renamedPtr = FindRenamedEntry(nsPtr);
	}
    }

    /*
     * OO_SUBTREE and the namespaces below it, depth first, with a stack of
     * those still to look at. No script runs here, so none goes away.
     */

    todo = (Namespace **) Tcl_Alloc(size * sizeof(Namespace *));
    if (renamedPtr == NULL) {
	todo[0] = (Namespace *) Tcl_FindNamespace(interp, OO_SUBTREE, NULL,
		TCL_GLOBAL_ONLY);
	count = (todo[0] != NULL);
    }
    while (count > 0 && renamedPtr == NULL) {
	nsPtr = todo[--count];
	renamedPtr = FindRenamedEntry(nsPtr);
#ifndef BREAK_NAMESPACE_COMPAT
	childTablePtr = &nsPtr->childTable;
#else
	childTablePtr = nsPtr->childTablePtr;
#endif
	if (childTablePtr == NULL) {
	    continue;
	}
	for (hPtr = Tcl_FirstHashEntry(childTablePtr, &search);
		hPtr != NULL; hPtr = Tcl_NextHashEntry(&search)) {
	    if (count == size) {
		size *= 2;
		todo = (Namespace **) Tcl_Realloc(todo,
			size * sizeof(Namespace *));
	    }
	    todo[count++] = (Namespace *) Tcl_GetHashValue(hPtr);
	}
    }
    Tcl_Free(todo);
    if (renamedPtr == NULL) {
	return TCL_OK;
    }

    /*
     * nsPtr is the namespace of the entry, and the entry's key the old
     * name there.
     */

    Tcl_SetObjResult(interp, Tcl_ObjPrintf(
	    "can't set up TclOO while \"%s::%s\" is being renamed",
	    nsPtr->fullName,
	    (const char *) Tcl_GetHashKey(&nsPtr->cmdTable, renamedPtr)));
    Tcl_SetErrorCode(interp, "TCL", "OO", "RENAME", (char *)NULL);
    return TCL_ERROR;
}

/*
 *----------------------------------------------------------------------
 *
 * OoEndInit --
 *
 *	The package calls this (TclOOCore.endInit) after it has set up TclOO
 *	in an interpreter, or failed to.
 *
 * Results:
 *	None.
 *
 * Side effects:
 *	See PendingDeleteProc and SetAsideDeleteProc. Once TclOO has
 *	provided tcl::oo, which replaces the core's [package ifneeded]
 *	entries, deletes ::tcl::OoLoad.
 *
 *----------------------------------------------------------------------
 */

static void
OoEndInit(
    Tcl_Interp *interp)
{
    Tcl_InterpState state;
    Tcl_CmdInfo info;
    int provided;

    Tcl_DeleteAssocData(interp, OO_PENDING_KEY);
    Tcl_DeleteAssocData(interp, OO_ASIDE_KEY);

    state = Tcl_SaveInterpState(interp, TCL_OK);
    provided = Tcl_PkgPresentEx(interp, "tcl::oo", NULL, 0, NULL) != NULL;
    (void) Tcl_RestoreInterpState(interp, state);
    if (provided && Tcl_GetCommandInfo(interp, "::tcl::OoLoad", &info)
	    && info.objProc2 == OoLoadObjCmd) {
	Tcl_DeleteCommand(interp, "::tcl::OoLoad");
    }
}

/*
 *----------------------------------------------------------------------
 *
 * PendingDeleteProc --
 *
 *	Hands the imports and traces of the lazy commands that OoBeginInit
 *	deleted to TclOO's commands of the same name, as
 *	TclCreateObjCommandInNs does for the imports of a command it
 *	replaces. Imports of a name that TclOO did not create are deleted,
 *	and the traces of such a name are released as deleting the command
 *	would have (ReleaseTraces). When the interpreter is being deleted,
 *	only the references are released (its commands, imports included, go
 *	anyway) and the traces too.
 *
 * Results:
 *	None.
 *
 * Side effects:
 *	Changes or deletes imported commands; adds traces to commands; frees
 *	the list.
 *
 *----------------------------------------------------------------------
 */

static void
PendingDeleteProc(
    void *clientData,
    Tcl_Interp *interp)
{
    PendingCommand *pendingPtr = (PendingCommand *) clientData, *nextPtr;
    Interp *iPtr = (Interp *) interp;
    int live = !(iPtr->flags & DELETED);
    Namespace *nsPtr;
    const char *tail;
    Command *oldPtr, *newPtr;
    ImportRef *firstPtr, *refPtr, *nextRefPtr;
    ImportedCmdData *dataPtr;
    CommandTrace *lastPtr;

    for (; pendingPtr != NULL; pendingPtr = nextPtr) {
	nextPtr = pendingPtr->nextPtr;
	oldPtr = pendingPtr->cmdPtr;
	newPtr = NULL;
	if (live) {
	    newPtr = FindExactCommand(interp,
		    TclGetString(pendingPtr->nameObj), 0, &nsPtr, &tail);
	}
	if (newPtr != NULL && oldPtr->importRefPtr != NULL) {
	    /*
	     * Each import holds a reference to its real command
	     * (DoImport, DeleteImportedCmd).
	     */

	    firstPtr = refPtr = oldPtr->importRefPtr;
	    oldPtr->importRefPtr = NULL;
	    while (1) {
		dataPtr = (ImportedCmdData *)
			refPtr->importedCmdPtr->objClientData2;
		newPtr->refCount++;
		TclCleanupCommandMacro(dataPtr->realCmdPtr);
		dataPtr->realCmdPtr = newPtr;
		if (refPtr->nextPtr == NULL) {
		    break;
		}
		refPtr = refPtr->nextPtr;
	    }
	    refPtr->nextPtr = newPtr->importRefPtr;
	    newPtr->importRefPtr = firstPtr;
	} else if (live) {
	    for (refPtr = oldPtr->importRefPtr; refPtr != NULL;
		    refPtr = nextRefPtr) {
		nextRefPtr = refPtr->nextPtr;
		Tcl_DeleteCommandFromToken(interp,
			(Tcl_Command) refPtr->importedCmdPtr);
	    }
	}

	if (pendingPtr->tracePtr != NULL && newPtr != NULL) {
	    /*
	     * In front of any traces the command has, in their order; as
	     * Tcl_TraceCommand does for an execution trace.
	     */

	    for (lastPtr = pendingPtr->tracePtr; lastPtr->nextPtr != NULL;
		    lastPtr = lastPtr->nextPtr) {
		/* Empty loop body. */
	    }
	    lastPtr->nextPtr = newPtr->tracePtr;
	    newPtr->tracePtr = pendingPtr->tracePtr;
	    if (pendingPtr->execTraces) {
		if (newPtr->compileProc != NULL
			&& !(newPtr->flags & CMD_HAS_EXEC_TRACES)) {
		    iPtr->compileEpoch++;
		}
		newPtr->flags |= CMD_HAS_EXEC_TRACES;
	    }
	} else if (pendingPtr->tracePtr != NULL) {
	    ReleaseTraces(interp, oldPtr, pendingPtr->tracePtr,
		    TclGetString(pendingPtr->nameObj));
	}
	TclCleanupCommandMacro(oldPtr);
	Tcl_DecrRefCount(pendingPtr->nameObj);
	Tcl_Free(pendingPtr);
    }
}

/*
 * Releases the traces of a lazy command that TclOO did not replace, as
 * deleting the command with them would have (Tcl_DeleteCommandFromToken,
 * CallCommandTraces): each trace that asked for deletion is called, which
 * runs no script in a deleted interpreter (TraceCommandProc). The traces
 * were taken off cmdPtr, which is on top of the active command traces
 * meanwhile, as in CallCommandTraces: TraceCommandProc removes its trace
 * from the command found there, and there is none left on cmdPtr.
 */

static void
ReleaseTraces(
    Tcl_Interp *interp,
    Command *cmdPtr,
    CommandTrace *tracePtr,
    const char *fullName)
{
    Interp *iPtr = (Interp *) interp;
    CommandTrace *nextPtr;
    ActiveCommandTrace active, *activePtr;
    Tcl_InterpState state = Tcl_SaveInterpState(interp, TCL_OK);

    active.cmdPtr = cmdPtr;
    active.nextTracePtr = NULL;
    active.reverseScan = false;
    active.nextPtr = iPtr->activeCmdTracePtr;
    iPtr->activeCmdTracePtr = &active;

    for (; tracePtr != NULL; tracePtr = nextPtr) {
	nextPtr = tracePtr->nextPtr;

	/*
	 * A scan of the lazy command's traces in order may still be on its
	 * way to this one (DeleteLazyCommand); the ones after it go too.
	 */

	for (activePtr = iPtr->activeCmdTracePtr;
		activePtr != NULL; activePtr = activePtr->nextPtr) {
	    if (activePtr->nextTracePtr == tracePtr) {
		activePtr->nextTracePtr = NULL;
	    }
	}
	if (tracePtr->flags & TCL_TRACE_DELETE) {
	    tracePtr->traceProc(tracePtr->clientData, interp, fullName, NULL,
		    TCL_TRACE_DELETE | TCL_TRACE_DESTROYED);
	}
	if (tracePtr->refCount-- <= 1) {
	    Tcl_Free(tracePtr);
	}
    }
    iPtr->activeCmdTracePtr = active.nextPtr;
    (void) Tcl_RestoreInterpState(interp, state);
}

/*
 *----------------------------------------------------------------------
 *
 * SetAsideDeleteProc --
 *
 *	Moves the commands that OoBeginInit set aside back to their names,
 *	replacing TclOO's commands there (as defining them after TclOO was
 *	set up would), then deletes the namespace that held them. A command
 *	that cannot go back keeps that namespace, so it is never lost. When
 *	the interpreter is being deleted, only the references are released.
 *
 * Results:
 *	None.
 *
 * Side effects:
 *	Deletes TclOO's commands at those names; moves commands; deletes a
 *	namespace; frees the list.
 *
 *----------------------------------------------------------------------
 */

static void
SetAsideDeleteProc(
    void *clientData,
    Tcl_Interp *interp)
{
    SetAside *asidePtr = (SetAside *) clientData;
    AsideCommand *entryPtr, *nextPtr;
    Interp *iPtr = (Interp *) interp;
    int live = !(iPtr->flags & DELETED), kept = 0;
    Command *cmdPtr, *occupantPtr;
    Namespace *nsPtr;
    Tcl_Namespace *asideNsPtr;
    const char *tail;

    for (entryPtr = asidePtr->firstPtr; entryPtr != NULL;
	    entryPtr = nextPtr) {
	nextPtr = entryPtr->nextPtr;
	cmdPtr = entryPtr->cmdPtr;
	if (live && cmdPtr->hPtr != NULL && !(cmdPtr->flags & CMD_DYING)) {
	    /*
	     * Deleting a command removes its name at once, even one that is
	     * being deleted already (Tcl_DeleteCommandFromToken).
	     */

	    while ((occupantPtr = FindExactCommand(interp,
		    TclGetString(entryPtr->nameObj), 1, &nsPtr,
		    &tail)) != NULL) {
		Tcl_DeleteCommandFromToken(interp, (Tcl_Command) occupantPtr);
	    }
	    if (nsPtr != NULL && cmdPtr->hPtr != NULL
		    && !(cmdPtr->flags & CMD_DYING)) {
		MoveCommand(interp, cmdPtr, nsPtr, tail);
	    } else if (cmdPtr->hPtr != NULL) {
		kept = 1;
	    }
	}
	TclCleanupCommandMacro(cmdPtr);
	Tcl_DecrRefCount(entryPtr->nameObj);
	Tcl_Free(entryPtr);
    }
    if (asidePtr->nsNameObj != NULL) {
	if (live && !kept) {
	    asideNsPtr = Tcl_FindNamespace(interp,
		    TclGetString(asidePtr->nsNameObj), NULL, TCL_GLOBAL_ONLY);
	    if (asideNsPtr != NULL) {
		Tcl_DeleteNamespace(asideNsPtr);
	    }
	}
	Tcl_DecrRefCount(asidePtr->nsNameObj);
    }
    Tcl_Free(asidePtr);
}

/*
 *----------------------------------------------------------------------
 *
 * OoAdoptNamespace --
 *
 *	TclOOCore.adoptNamespace: Tcl_CreateNamespace for TclOO's setup,
 *	which also takes a namespace that exists (the core created it, or a
 *	script did with [namespace eval]).
 *
 * Results:
 *	The namespace, or NULL with an error in interp.
 *
 * Side effects:
 *	Sets the namespace's client data and delete function.
 *
 *----------------------------------------------------------------------
 */

static Tcl_Namespace *
OoAdoptNamespace(
    Tcl_Interp *interp,
    const char *name,
    void *clientData,
    Tcl_NamespaceDeleteProc *deleteProc)
{
    Namespace *nsPtr = (Namespace *) Tcl_FindNamespace(interp, name, NULL,
	    TCL_GLOBAL_ONLY);

    if (nsPtr == NULL) {
	return Tcl_CreateNamespace(interp, name, clientData, deleteProc);
    }
    nsPtr->clientData = clientData;
    nsPtr->deleteProc = deleteProc;
    return (Tcl_Namespace *) nsPtr;
}
#endif /* !TCL_MOD_OO_OFF */
#endif /* TCL_MOD_OO */

/*
 * Local Variables:
 * mode: c
 * c-basic-offset: 4
 * fill-column: 78
 * End:
 */
