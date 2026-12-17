/*
 * lseqInt.h --
 *
 *	Declarations shared by the files of the package tcl::lseq. Each
 *	wrapper (lseq_*.c) includes it before the core file it compiles: the
 *	core keeps the names of the functions it forwards to this package
 *	(tclArithSeriesCore.c), so the package's copies are renamed.
 */

#ifndef LSEQ_INT_H
#define LSEQ_INT_H

#ifdef USE_TCL_STUBS
#   include "lseqStubs.h"
#else
#   include "tclInt.h"
#endif

#undef Tcl_LseqObjCmd
#define Tcl_LseqObjCmd		LseqObjCmd
#undef TclNewArithSeriesObj
#define TclNewArithSeriesObj	LseqNewArithSeriesObj

MODULE_SCOPE Tcl_ObjCmdProc2 LseqObjCmd;
MODULE_SCOPE Tcl_Obj *	LseqNewArithSeriesObj(Tcl_Interp *interp,
			    bool useDoubles, Tcl_Obj *startObj,
			    Tcl_Obj *endObj, Tcl_Obj *stepObj,
			    Tcl_Obj *lenObj);

#endif /* LSEQ_INT_H */
