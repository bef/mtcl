/*
 * tclPipeCore.c --
 *
 *	The core's part of pipelines and child processes when they are the
 *	package tcl::exec (TCL_MOD_EXEC): included by tclPipe.c in place of
 *	the implementation. [exec], [pid <channel>], the [tcl::process]
 *	subcommands, and the functions behind [open "|..."] call the package
 *	through its table of functions (TclGetModuleHooks), which loads it on
 *	first use. The functions without an interpreter use the table only
 *	once some interpreter has loaded the package: before that, no pipe
 *	channel and no child process of Tcl's own can exist.
 *
 * Copyright © 2026 The Tcl Core Team.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

static const void *execHooks = NULL;

/*
 * Core functions a shared package cannot reach through a stubs table.
 */

static const TclExecCore execCore = {
    TclChanCaughtErrorBypass, TclUnixSetBlockingMode
};

static void
ExecHooksFound(
    const void *hooks)
{
    const TclExecHooks *hooksPtr = (const TclExecHooks *)hooks;

    if (hooksPtr->setCore != NULL) {
	hooksPtr->setCore(&execCore);
    }
}

static const TclModule execModule = {
    "tcl::exec", "Exec", &execHooks, ExecHooksFound
};

/*
 * The table, loading the package if needed; with interp == NULL only if
 * some interpreter has loaded it.
 */

static inline const TclExecHooks *
ExecGetHooks(
    Tcl_Interp *interp)
{
    return (const TclExecHooks *)TclGetModuleHooks(interp, &execModule);
}

int
Tcl_ExecObjCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    const TclExecHooks *hooks = ExecGetHooks(interp);

    if (hooks == NULL) {
	return TCL_ERROR;
    }
    return hooks->execCmd(clientData, interp, objc, objv);
}

/*
 * [pid]: without an argument, or before the package is loaded (when no
 * channel can be a pipe), the core answers itself.
 */

int
Tcl_PidObjCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    const TclExecHooks *hooks = ExecGetHooks(NULL);

    if (hooks != NULL) {
	return hooks->pidCmd(clientData, interp, objc, objv);
    }
    if (objc > 2) {
	Tcl_WrongNumArgs(interp, 1, objv, "?channel?");
	return TCL_ERROR;
    }
    if (objc == 1) {
	Tcl_SetObjResult(interp, Tcl_NewWideIntObj(getpid()));
    } else if (Tcl_GetChannel(interp, TclGetString(objv[1]), NULL) == NULL) {
	return TCL_ERROR;
    }
    return TCL_OK;
}

/*
 * [tcl::process]: the core keeps the ensemble; its subcommands call the
 * package's, at the same index of the package's map.
 */

static inline int
ProcessForward(
    int index,
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    const TclExecHooks *hooks = ExecGetHooks(interp);

    if (hooks == NULL) {
	return TCL_ERROR;
    }
    return hooks->processMap[index].proc2(clientData, interp, objc, objv);
}

#define PROCESS_FORWARDER(name, index) \
    static int								\
    name(								\
	void *clientData,						\
	Tcl_Interp *interp,						\
	Tcl_Size objc,							\
	Tcl_Obj *const *objv)						\
    {									\
	return ProcessForward(index, clientData, interp, objc, objv);	\
    }

PROCESS_FORWARDER(ProcessListObjCmd, 0)
PROCESS_FORWARDER(ProcessStatusObjCmd, 1)
PROCESS_FORWARDER(ProcessPurgeObjCmd, 2)
PROCESS_FORWARDER(ProcessAutopurgeObjCmd, 3)

const EnsembleImplMap tclProcessImplMap[] = {
    {"list",		ProcessListObjCmd,	TclCompileBasic0ArgCmd, NULL, NULL, 1},
    {"status",		ProcessStatusObjCmd,	TclCompileBasicMin0ArgCmd, NULL, NULL, 1},
    {"purge",		ProcessPurgeObjCmd,	TclCompileBasic0Or1ArgCmd, NULL, NULL, 1},
    {"autopurge",	ProcessAutopurgeObjCmd,	TclCompileBasic0Or1ArgCmd, NULL, NULL, 1},
    {NULL, NULL, NULL, NULL, NULL, 0}
};

int
TclSetUpProcessCmd(
    Tcl_Interp *interp,
    Tcl_Command ensemble)
{
    return Tcl_Export(interp, (Tcl_Namespace*)((Command *)ensemble)->nsPtr,
	    "process", 0);
}

/*
 * Used by Tcl_ReapDetachedProcs. Before the package is loaded, its process
 * table is empty, so a plain wait tells the same.
 */

TclProcessWaitStatus
TclProcessWait(
    Tcl_Pid pid,
    int options,
    int *codePtr,
    Tcl_Obj **msgObjPtr,
    Tcl_Obj **errorObjPtr)
{
    const TclExecHooks *hooks = ExecGetHooks(NULL);
    int waitStatus;

    if (hooks != NULL) {
	return (TclProcessWaitStatus) hooks->processWait(pid, options,
		codePtr, msgObjPtr, errorObjPtr);
    }
    if (msgObjPtr) {
	*msgObjPtr = NULL;
    }
    if (errorObjPtr) {
	*errorObjPtr = NULL;
    }
    pid = Tcl_WaitPid(pid, &waitStatus, options);
    if (pid == 0) {
	return TCL_PROCESS_UNCHANGED;
    }
    if (pid == (Tcl_Pid)-1) {
	if (codePtr) {
	    *codePtr = errno;
	}
	return TCL_PROCESS_ERROR;
    }
    if (codePtr) {
	*codePtr = WIFEXITED(waitStatus) ? WEXITSTATUS(waitStatus) : 0;
    }
    return WIFEXITED(waitStatus) ? TCL_PROCESS_EXITED
	    : WIFSIGNALED(waitStatus) ? TCL_PROCESS_SIGNALED
	    : WIFSTOPPED(waitStatus) ? TCL_PROCESS_STOPPED
	    : TCL_PROCESS_UNKNOWN_STATUS;
}

/*
 * The C API (stubs tables).
 */

Tcl_Channel
Tcl_OpenCommandChannel(
    Tcl_Interp *interp,
    Tcl_Size argc,
    const char **argv,
    int flags)
{
    const TclExecHooks *hooks = ExecGetHooks(interp);

    if (hooks == NULL) {
	return NULL;
    }
    return hooks->openCommandChannel(interp, argc, argv, flags);
}

Tcl_Size
TclCreatePipeline(
    Tcl_Interp *interp,
    Tcl_Size argc,
    const char **argv,
    Tcl_Pid **pidArrayPtr,
    TclFile *inPipePtr,
    TclFile *outPipePtr,
    TclFile *errFilePtr)
{
    const TclExecHooks *hooks = ExecGetHooks(interp);

    if (hooks == NULL) {
	return -1;
    }
    return hooks->createPipeline(interp, argc, argv, pidArrayPtr, inPipePtr,
	    outPipePtr, errFilePtr);
}

int
TclCleanupChildren(
    Tcl_Interp *interp,
    Tcl_Size numPids,
    Tcl_Pid *pidPtr,
    Tcl_Channel errorChan)
{
    const TclExecHooks *hooks = ExecGetHooks(interp);

    if (hooks == NULL) {
	return TCL_ERROR;
    }
    return hooks->cleanupChildren(interp, numPids, pidPtr, errorChan);
}

int
TclpCreateProcess(
    Tcl_Interp *interp,
    size_t argc,
    const char **argv,
    TclFile inputFile,
    TclFile outputFile,
    TclFile errorFile,
    Tcl_Pid *pidPtr)
{
    const TclExecHooks *hooks = ExecGetHooks(interp);

    if (hooks == NULL) {
	return TCL_ERROR;
    }
    return hooks->createProcess(interp, argc, argv, inputFile, outputFile,
	    errorFile, pidPtr);
}

Tcl_Channel
TclpCreateCommandChannel(
    TclFile readFile,
    TclFile writeFile,
    TclFile errorFile,
    size_t numPids,
    Tcl_Pid *pidPtr)
{
    const TclExecHooks *hooks = ExecGetHooks(NULL);

    if (hooks == NULL) {
	return NULL;
    }
    return hooks->createCommandChannel(readFile, writeFile, errorFile,
	    numPids, pidPtr);
}

void
TclGetAndDetachPids(
    Tcl_Interp *interp,
    Tcl_Channel chan)
{
    const TclExecHooks *hooks = ExecGetHooks(NULL);

    if (hooks != NULL) {
	hooks->getAndDetachPids(interp, chan);
    }
}

/*
 * Local Variables:
 * mode: c
 * c-basic-offset: 4
 * fill-column: 78
 * End:
 */
