/*
 * refchanInt.h --
 *
 *	Declarations shared by the files of the package tcl::refchan. Each
 *	wrapper (refchan_*.c) includes it before the core file it compiles:
 *	the core keeps the names of the [chan] subcommands' functions and of
 *	TclChannelTransform (as forwarders to this package), so the package's
 *	copies are renamed.
 */

#ifndef REFCHAN_INT_H
#define REFCHAN_INT_H

#ifdef USE_TCL_STUBS
#   include "refchanStubs.h"
#else
#   include "tclInt.h"
#endif

#undef TclChanCreateObjCmd
#define TclChanCreateObjCmd	RefchanCreateObjCmd
#undef TclChanPostEventObjCmd
#define TclChanPostEventObjCmd	RefchanPostEventObjCmd
#undef TclChanPushObjCmd
#define TclChanPushObjCmd	RefchanPushObjCmd
#undef TclChanPopObjCmd
#define TclChanPopObjCmd	RefchanPopObjCmd
#undef TclChannelTransform
#define TclChannelTransform	RefchanChannelTransform

MODULE_SCOPE Tcl_ObjCmdProc2 RefchanCreateObjCmd;
MODULE_SCOPE Tcl_ObjCmdProc2 RefchanPostEventObjCmd;
MODULE_SCOPE Tcl_ObjCmdProc2 RefchanPushObjCmd;
MODULE_SCOPE Tcl_ObjCmdProc2 RefchanPopObjCmd;
MODULE_SCOPE int	RefchanChannelTransform(Tcl_Interp *interp,
			    Tcl_Channel chan, Tcl_Obj *cmdObjPtr);

#endif /* REFCHAN_INT_H */
