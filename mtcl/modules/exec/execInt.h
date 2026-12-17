/*
 * execInt.h --
 *
 *	Declarations shared by the files of the package tcl::exec. Each
 *	wrapper (exec_*.c) includes it before the core file it compiles: the
 *	core keeps the names of the functions it forwards to this package
 *	(tclPipeCore.c), so the package's copies are renamed.
 */

#ifndef EXEC_INT_H
#define EXEC_INT_H

#ifdef USE_TCL_STUBS
#   include "execStubs.h"
#else
#   include "tclInt.h"
#endif

#undef Tcl_ExecObjCmd
#define Tcl_ExecObjCmd		ExecExecObjCmd
#undef Tcl_PidObjCmd
#define Tcl_PidObjCmd		ExecPidObjCmd
#undef tclProcessImplMap
#define tclProcessImplMap	execProcessImplMap
#undef TclSetUpProcessCmd
#define TclSetUpProcessCmd	ExecSetUpProcessCmd
#undef TclProcessWait
#define TclProcessWait		ExecProcessWait
#undef Tcl_OpenCommandChannel
#define Tcl_OpenCommandChannel	ExecOpenCommandChannel
#undef TclCreatePipeline
#define TclCreatePipeline	ExecCreatePipeline
#undef TclCleanupChildren
#define TclCleanupChildren	ExecCleanupChildren
#undef TclpCreateProcess
#define TclpCreateProcess	ExecCreateProcess
#undef TclpCreateCommandChannel
#define TclpCreateCommandChannel ExecCreateCommandChannel
#undef TclGetAndDetachPids
#define TclGetAndDetachPids	ExecGetAndDetachPids

MODULE_SCOPE Tcl_ObjCmdProc2 ExecExecObjCmd;
MODULE_SCOPE Tcl_ObjCmdProc2 ExecPidObjCmd;
MODULE_SCOPE const EnsembleImplMap execProcessImplMap[];
MODULE_SCOPE int	ExecSetUpProcessCmd(Tcl_Interp *interp,
			    Tcl_Command processEnsemble);
MODULE_SCOPE TclProcessWaitStatus ExecProcessWait(Tcl_Pid pid, int options,
			    int *codePtr, Tcl_Obj **msgObjPtr,
			    Tcl_Obj **errorObjPtr);
MODULE_SCOPE void	TclProcessInitTables(void);
MODULE_SCOPE Tcl_Channel ExecOpenCommandChannel(Tcl_Interp *interp,
			    Tcl_Size argc, const char **argv, int flags);
MODULE_SCOPE Tcl_Size	ExecCreatePipeline(Tcl_Interp *interp, Tcl_Size argc,
			    const char **argv, Tcl_Pid **pidArrayPtr,
			    TclFile *inPipePtr, TclFile *outPipePtr,
			    TclFile *errFilePtr);
MODULE_SCOPE int	ExecCleanupChildren(Tcl_Interp *interp,
			    Tcl_Size numPids, Tcl_Pid *pidPtr,
			    Tcl_Channel errorChan);
MODULE_SCOPE int	ExecCreateProcess(Tcl_Interp *interp, size_t argc,
			    const char **argv, TclFile inputFile,
			    TclFile outputFile, TclFile errorFile,
			    Tcl_Pid *pidPtr);
MODULE_SCOPE Tcl_Channel ExecCreateCommandChannel(TclFile readFile,
			    TclFile writeFile, TclFile errorFile,
			    size_t numPids, Tcl_Pid *pidPtr);
MODULE_SCOPE void	ExecGetAndDetachPids(Tcl_Interp *interp,
			    Tcl_Channel chan);

#endif /* EXEC_INT_H */
