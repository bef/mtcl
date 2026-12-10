/*
 * tclIORChanCore.c --
 *
 *	The core's part of reflected channels (TIP 219) and transforms
 *	(TIP 230) when they are the package tcl::refchan (TCL_MOD_REFCHAN):
 *	included by tclIORChan.c in place of the implementation. The
 *	subcommands [chan create], [chan postevent], [chan push], [chan pop]
 *	and TclChannelTransform (tclIOGT.c, internal stubs) call the package
 *	through its table of functions (TclGetModuleHooks), which loads it on
 *	first use.
 *
 * Copyright © 2026 The Tcl Core Team.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

static const void *refchanHooks = NULL;

/*
 * Core functions a shared package cannot reach through a stubs table.
 */

static const TclRefchanCore refchanCore = {
    TclChannelPreserve, TclChannelRelease, TclInThreadExit
};

static void
RefchanHooksFound(
    const void *hooks)
{
    const TclRefchanHooks *hooksPtr = (const TclRefchanHooks *)hooks;

    if (hooksPtr->setCore != NULL) {
	hooksPtr->setCore(&refchanCore);
    }
}

static const TclModule refchanModule = {
    "tcl::refchan", "Refchan", &refchanHooks, RefchanHooksFound
};

static inline const TclRefchanHooks *
RefchanGetHooks(
    Tcl_Interp *interp)
{
    return (const TclRefchanHooks *)TclGetModuleHooks(interp, &refchanModule);
}

int
TclChanCreateObjCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    const TclRefchanHooks *hooks = RefchanGetHooks(interp);

    if (hooks == NULL) {
	return TCL_ERROR;
    }
    return hooks->chanCreate(clientData, interp, objc, objv);
}

int
TclChanPostEventObjCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    const TclRefchanHooks *hooks = RefchanGetHooks(interp);

    if (hooks == NULL) {
	return TCL_ERROR;
    }
    return hooks->chanPostEvent(clientData, interp, objc, objv);
}

int
TclChanPushObjCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    const TclRefchanHooks *hooks = RefchanGetHooks(interp);

    if (hooks == NULL) {
	return TCL_ERROR;
    }
    return hooks->chanPush(clientData, interp, objc, objv);
}

int
TclChanPopObjCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    const TclRefchanHooks *hooks = RefchanGetHooks(interp);

    if (hooks == NULL) {
	return TCL_ERROR;
    }
    return hooks->chanPop(clientData, interp, objc, objv);
}

int
TclChannelTransform(
    Tcl_Interp *interp,
    Tcl_Channel chan,
    Tcl_Obj *cmdObjPtr)
{
    const TclRefchanHooks *hooks = RefchanGetHooks(interp);

    if (hooks == NULL) {
	return TCL_ERROR;
    }
    return hooks->channelTransform(interp, chan, cmdObjPtr);
}

/*
 * Local Variables:
 * mode: c
 * c-basic-offset: 4
 * fill-column: 78
 * End:
 */
