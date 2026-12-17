/*
 * refchanInit.c --
 *
 *	The package tcl::refchan: reflected channels and transforms
 *	(refchan_*.c), the table of functions through which the core calls
 *	them (TclRefchanHooks), and the init function. The core's [chan
 *	create|postevent|push|pop] and TclChannelTransform load it on first use.
 */

#include "refchanInt.h"
#include "tclslimcore.h"

/* Must match "version" in module.conf. */
#define REFCHAN_PACKAGE_VERSION "1.0"

DLLEXPORT Tcl_LibraryInitProc Refchan_Init;
DLLEXPORT Tcl_LibraryInitProc Refchan_SafeInit;

#ifdef USE_TCL_STUBS
/*
 * The core functions no stubs table has (refchanStubs.h); the core hands
 * them over when it first finds the hook table, before it calls anything
 * else in this package.
 */

const TclRefchanCore *refchanCorePtr = NULL;

static void
RefchanSetCore(
    const TclRefchanCore *core)
{
    refchanCorePtr = core;
}
#define REFCHAN_SET_CORE RefchanSetCore
#else
#define REFCHAN_SET_CORE NULL
#endif

static const TclRefchanHooks refchanHooks = {
    RefchanCreateObjCmd,
    RefchanPostEventObjCmd,
    RefchanPushObjCmd,
    RefchanPopObjCmd,
    RefchanChannelTransform,
    REFCHAN_SET_CORE
};

int
Refchan_Init(
    Tcl_Interp *interp)
{
    /*
     * The sources use the core's internal structures (tclIO.h), so the
     * package only works with the Tcl it was built for.
     */

    if (Tclslim_CoreInit(interp, "tcl::refchan") != TCL_OK) {
	return TCL_ERROR;
    }
    Tcl_SetAssocData(interp, "tcl::refchan", NULL, (void *)&refchanHooks);
    return Tcl_PkgProvideEx(interp, "tcl::refchan", REFCHAN_PACKAGE_VERSION,
	    NULL);
}

/*
 * [chan create] and [chan push] are safe: their scripts run in the
 * interpreter that called them.
 */

int
Refchan_SafeInit(
    Tcl_Interp *interp)
{
    return Refchan_Init(interp);
}
