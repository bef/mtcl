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
 *	[package require] error.
 *
 * Copyright © 2026 The Tcl Core Team.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

#include "tclInt.h"
#include "tclOOCore.h"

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

/*
 * The names TclOO creates with Tcl_NewObjectInstance, which fails if the
 * name exists: beginInit deletes any command a script put there.
 */

static const char *const ooObjectNames[] = {
    OO_NS "singleton",
    OO_NS "SingletonInstance",
    OO_NS "abstract",
    OO_NS "configurable",
    OO_NS "configuresupport::configurable",
    NULL
};

/*
 * The commands that beginInit deleted while other namespaces still imported
 * them, until endInit hands those imports to TclOO's commands of the same
 * name. Kept as AssocData under OO_PENDING_KEY.
 */

#define OO_PENDING_KEY "tcl::oo::pendingImports"

typedef struct PendingImports {
    Command *cmdPtr;		/* The deleted command; holds a
				 * reference, and still the list of its
				 * imports. */
    Tcl_Obj *nameObj;		/* Its fully qualified name. */
    struct PendingImports *nextPtr;
} PendingImports;

static int		IsOwnLazyCommand(Command *cmdPtr, const char *name);
static void		OoBeginInit(Tcl_Interp *interp,
			    const TclOOHooks *hooks);
static void		OoEndInit(Tcl_Interp *interp);
static Tcl_Namespace *	OoAdoptNamespace(Tcl_Interp *interp,
			    const char *name, void *clientData,
			    Tcl_NamespaceDeleteProc *deleteProc);
static Tcl_InterpDeleteProc PendingImportsDeleteProc;
#ifndef TCL_MOD_OO_OFF
static Tcl_ObjCmdProc2	OoLoadObjCmd;
#endif

static const TclOOCore ooCore = {
    OoBeginInit,
    OoEndInit,
    OoAdoptNamespace,
    TclRegisterCommandTypeName
    /* The core functions for the shared package (TclOOCore) go here. */
};

#ifndef TCL_MOD_OO_OFF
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
#endif

    Tcl_SetAssocData(interp, TCL_OO_CORE_KEY, NULL, (void *) &ooCore);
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
 *	other interpreter looks for the package's own [package ifneeded] entry
 *	with the [package unknown] handler, as [package require] does, and
 *	runs it.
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
    int index, code;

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
    if (iPtr->objectFoundation != NULL) {
	return TCL_OK;
    }
    if (Tcl_IsSafe(interp)) {
	return TclModuleRequire(interp, &tclOOModule);
    }

    /*
     * Run the [package unknown] handler as PkgRequireCoreStep1 does. It
     * replaces this entry with the package's own, if it finds one; changing
     * the entry that [package require] is running is safe, it runs a copy.
     */

    if (iPtr->packageUnknown != NULL) {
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
#endif /* !TCL_MOD_OO_OFF */

/*
 * A lazy command of this package that still has its own name in ::oo. One
 * that a script renamed within ::oo stays: it forwards to TclOO's command,
 * as a lazy command renamed out of ::oo does.
 */

static int
IsOwnLazyCommand(
    Command *cmdPtr,
    const char *name)		/* Its name in ::oo. */
{
    const TclLazyCommand *lazyPtr;

    if (cmdPtr->objProc2 != TclLazyObjCmd) {
	return 0;
    }
    lazyPtr = (const TclLazyCommand *) cmdPtr->objClientData2;
    return lazyPtr->module == &tclOOModule
	    && strncmp(lazyPtr->name, OO_NS, sizeof(OO_NS) - 1) == 0
	    && strcmp(lazyPtr->name + sizeof(OO_NS) - 1, name) == 0;
}

/*
 *----------------------------------------------------------------------
 *
 * OoBeginInit --
 *
 *	The package calls this (TclOOCore.beginInit) before it sets up TclOO
 *	in an interpreter. TclOO creates some of its commands with
 *	Tcl_NewObjectInstance, which fails if the name exists, so the lazy
 *	commands go first, and so does any command a script put at one of
 *	those names (ooObjectNames). The import references of a deleted
 *	command (from [namespace import oo::*] before first use) are kept for
 *	OoEndInit, as TclCreateObjCommandInNs keeps them when it replaces a
 *	command.
 *
 * Results:
 *	None.
 *
 * Side effects:
 *	Sets the process-wide hook table; deletes the lazy commands in ::oo
 *	that still have their own name (IsOwnLazyCommand) and any command at
 *	the names in ooObjectNames. Until OoEndInit, the imports of those
 *	commands must not be called.
 *
 *----------------------------------------------------------------------
 */

static void
OoBeginInit(
    Tcl_Interp *interp,
    const TclOOHooks *hooks)
{
    Namespace *nsPtr;
    Tcl_HashEntry *hPtr;
    Tcl_HashSearch search;
    Command **lazyPtrs, *cmdPtr;
    PendingImports *pendingPtr;
    Tcl_Size i, j, numLazy = 0;
    const char *const *namePtr;

    Tcl_MutexLock(&ooHooksMutex);
    if (ooHooks == NULL) {
	ooHooks = hooks;
    }
    Tcl_MutexUnlock(&ooHooksMutex);

    nsPtr = (Namespace *) Tcl_FindNamespace(interp, "::oo", NULL,
	    TCL_GLOBAL_ONLY);
    if (nsPtr == NULL) {
	return;
    }

    /*
     * Collect first: deleting a command changes the table.
     */

    lazyPtrs = (Command **) Tcl_Alloc((nsPtr->cmdTable.numEntries
	    + sizeof(ooObjectNames) / sizeof(ooObjectNames[0]))
	    * sizeof(Command *));
    for (hPtr = Tcl_FirstHashEntry(&nsPtr->cmdTable, &search); hPtr != NULL;
	    hPtr = Tcl_NextHashEntry(&search)) {
	cmdPtr = (Command *) Tcl_GetHashValue(hPtr);
	if (IsOwnLazyCommand(cmdPtr,
		(const char *) Tcl_GetHashKey(&nsPtr->cmdTable, hPtr))) {
	    cmdPtr->refCount++;
	    lazyPtrs[numLazy++] = cmdPtr;
	}
    }

    /*
     * Whatever is at a name TclOO creates an object with: TclOO takes
     * these names, as it replaces the commands at its other names.
     */

    for (namePtr = ooObjectNames; *namePtr != NULL; namePtr++) {
	cmdPtr = (Command *) Tcl_FindCommand(interp, *namePtr, NULL,
		TCL_GLOBAL_ONLY);
	if (cmdPtr == NULL) {
	    continue;
	}
	for (j = 0; j < numLazy && lazyPtrs[j] != cmdPtr; j++) {
	    /* Collected already? */
	}
	if (j == numLazy) {
	    cmdPtr->refCount++;
	    lazyPtrs[numLazy++] = cmdPtr;
	}
    }

    for (i = 0; i < numLazy; i++) {
	cmdPtr = lazyPtrs[i];
	if (cmdPtr->hPtr == NULL || (cmdPtr->flags & CMD_DYING)) {
	    /* Deleted by a trace of one deleted before. */
	    TclCleanupCommandMacro(cmdPtr);
	    continue;
	}
	if (cmdPtr->importRefPtr == NULL) {
	    Tcl_DeleteCommandFromToken(interp, (Tcl_Command) cmdPtr);
	    TclCleanupCommandMacro(cmdPtr);
	    continue;
	}

	/*
	 * Keep the imports and the reference to the command, whose list of
	 * imports DeleteImportedCmd still uses if an import is deleted.
	 */

	pendingPtr = (PendingImports *) Tcl_Alloc(sizeof(PendingImports));
	pendingPtr->cmdPtr = cmdPtr;
	TclNewObj(pendingPtr->nameObj);
	Tcl_GetCommandFullName(interp, (Tcl_Command) cmdPtr,
		pendingPtr->nameObj);
	Tcl_IncrRefCount(pendingPtr->nameObj);
	pendingPtr->nextPtr = (PendingImports *)
		Tcl_GetAssocData(interp, OO_PENDING_KEY, NULL);
	Tcl_SetAssocData(interp, OO_PENDING_KEY, PendingImportsDeleteProc,
		pendingPtr);
	cmdPtr->flags |= CMD_REDEF_IN_PROGRESS;
	Tcl_DeleteCommandFromToken(interp, (Tcl_Command) cmdPtr);
    }
    Tcl_Free(lazyPtrs);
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
 *	See PendingImportsDeleteProc. Once TclOO has provided tcl::oo, which
 *	replaces the core's [package ifneeded] entries, deletes
 *	::tcl::OoLoad.
 *
 *----------------------------------------------------------------------
 */

static void
OoEndInit(
    Tcl_Interp *interp)
{
#ifndef TCL_MOD_OO_OFF
    Tcl_InterpState state;
    Tcl_CmdInfo info;
    int provided;
#endif

    Tcl_DeleteAssocData(interp, OO_PENDING_KEY);

#ifndef TCL_MOD_OO_OFF
    state = Tcl_SaveInterpState(interp, TCL_OK);
    provided = Tcl_PkgPresentEx(interp, "tcl::oo", NULL, 0, NULL) != NULL;
    (void) Tcl_RestoreInterpState(interp, state);
    if (provided && Tcl_GetCommandInfo(interp, "::tcl::OoLoad", &info)
	    && info.objProc2 == OoLoadObjCmd) {
	Tcl_DeleteCommand(interp, "::tcl::OoLoad");
    }
#endif
}

/*
 *----------------------------------------------------------------------
 *
 * PendingImportsDeleteProc --
 *
 *	Hands the imports of the commands that OoBeginInit deleted to the
 *	commands TclOO created under the same names, as TclCreateObjCommandInNs
 *	does for a command it replaces. Imports of a name that TclOO did not
 *	create are deleted. When the interpreter is being deleted, only the
 *	references are released (its commands, imports included, go anyway).
 *
 * Results:
 *	None.
 *
 * Side effects:
 *	Changes or deletes imported commands; frees the list.
 *
 *----------------------------------------------------------------------
 */

static void
PendingImportsDeleteProc(
    void *clientData,
    Tcl_Interp *interp)
{
    PendingImports *pendingPtr = (PendingImports *) clientData, *nextPtr;
    Interp *iPtr = (Interp *) interp;
    int live = !(iPtr->flags & DELETED);
    Command *oldPtr, *newPtr;
    ImportRef *firstPtr, *refPtr, *nextRefPtr;
    ImportedCmdData *dataPtr;

    for (; pendingPtr != NULL; pendingPtr = nextPtr) {
	nextPtr = pendingPtr->nextPtr;
	oldPtr = pendingPtr->cmdPtr;
	newPtr = NULL;
	if (live) {
	    newPtr = (Command *) Tcl_FindCommand(interp,
		    TclGetString(pendingPtr->nameObj), NULL, TCL_GLOBAL_ONLY);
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
	TclCleanupCommandMacro(oldPtr);
	Tcl_DecrRefCount(pendingPtr->nameObj);
	Tcl_Free(pendingPtr);
    }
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
#endif /* TCL_MOD_OO */

/*
 * Local Variables:
 * mode: c
 * c-basic-offset: 4
 * fill-column: 78
 * End:
 */
