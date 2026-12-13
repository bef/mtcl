/*
 * tclArithSeriesCore.c --
 *
 *	The core's part of [lseq] when it and the arithmetic series values
 *	are the package tcl::lseq (TCL_MOD_LSEQ): included by tclArithSeries.c
 *	in place of the implementation. The [lseq] command and
 *	TclNewArithSeriesObj, which the bytecode engine's arithSeries
 *	instruction calls for a compiled [lseq], call the package through its
 *	table of functions (TclGetModuleHooks). Both have an interpreter, so
 *	both load the package on first use. The series object type lives in
 *	the package, which is never unloaded.
 *
 * Copyright © 2026 The Tcl Core Team.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

static const void *lseqHooks = NULL;

static const TclModule lseqModule = {
    "tcl::lseq", "Lseq", &lseqHooks, NULL
};

/*
 * The table, loading the package if needed.
 */

static inline const TclLseqHooks *
LseqGetHooks(
    Tcl_Interp *interp)
{
    return (const TclLseqHooks *)TclGetModuleHooks(interp, &lseqModule);
}

int
Tcl_LseqObjCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    const TclLseqHooks *hooks = LseqGetHooks(interp);

    if (hooks == NULL) {
	return TCL_ERROR;
    }
    return hooks->lseqCmd(clientData, interp, objc, objv);
}

Tcl_Obj *
TclNewArithSeriesObj(
    Tcl_Interp *interp,
    bool useDoubles,
    Tcl_Obj *startObj,
    Tcl_Obj *endObj,
    Tcl_Obj *stepObj,
    Tcl_Obj *lenObj)
{
    const TclLseqHooks *hooks = LseqGetHooks(interp);

    if (hooks == NULL) {
	return NULL;
    }
    return hooks->newArithSeriesObj(interp, useDoubles, startObj, endObj,
	    stepObj, lenObj);
}
