/*
 * execInit.c --
 *
 *	The package tcl::exec: pipelines and child processes (exec_*.c), the
 *	table of functions through which the core calls them (TclExecHooks),
 *	and the init function. The core's [exec], [pid <channel>],
 *	[tcl::process] and the C API behind [open "|..."] load it on first
 *	use (tclPipeCore.c).
 */

#include "execInt.h"
#include "tclslimcore.h"

/* Must match "version" in module.conf. */
#define EXEC_PACKAGE_VERSION "1.0"

DLLEXPORT Tcl_LibraryInitProc Exec_Init;
DLLEXPORT Tcl_LibraryInitProc Exec_SafeInit;

#ifdef USE_TCL_STUBS
/*
 * The core functions no stubs table has (execStubs.h); the core hands them
 * over when it first finds the hook table, before it calls anything else
 * in this package.
 */

const TclExecCore *execCorePtr = NULL;

static void
ExecSetCore(
    const TclExecCore *core)
{
    execCorePtr = core;
}
#define EXEC_SET_CORE ExecSetCore
#else
#define EXEC_SET_CORE NULL
#endif

static int
ExecProcessWaitHook(
    Tcl_Pid pid,
    int options,
    int *codePtr,
    Tcl_Obj **msgObjPtr,
    Tcl_Obj **errorObjPtr)
{
    return (int) ExecProcessWait(pid, options, codePtr, msgObjPtr,
	    errorObjPtr);
}

static const TclExecHooks execHooks = {
    ExecExecObjCmd,
    ExecPidObjCmd,
    execProcessImplMap,
    ExecOpenCommandChannel,
    ExecCreatePipeline,
    ExecCleanupChildren,
    ExecCreateProcess,
    ExecCreateCommandChannel,
    ExecGetAndDetachPids,
    ExecProcessWaitHook,
    EXEC_SET_CORE
};

int
Exec_Init(
    Tcl_Interp *interp)
{
    /*
     * The sources use the core's internal structures, so the package only
     * works with the Tcl it was built for.
     */

    if (Tclslim_CoreInit(interp, "tcl::exec") != TCL_OK) {
	return TCL_ERROR;
    }
    TclProcessInitTables();
    Tcl_SetAssocData(interp, "tcl::exec", NULL, (void *)&execHooks);
    return Tcl_PkgProvideEx(interp, "tcl::exec", EXEC_PACKAGE_VERSION, NULL);
}

/*
 * The package only provides functions: whether a safe interpreter may run
 * [exec] or [open "|..."] is decided by the core, which hides those
 * commands there; [pid] and [tcl::process] are safe.
 */

int
Exec_SafeInit(
    Tcl_Interp *interp)
{
    return Exec_Init(interp);
}
