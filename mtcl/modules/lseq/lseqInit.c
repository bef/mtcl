/*
 * lseqInit.c --
 *
 *	The package tcl::lseq: [lseq] and the arithmetic series values
 *	(lseq_*.c), the table of functions through which the core calls them
 *	(TclLseqHooks), and the init function. The core's [lseq] and the
 *	bytecode engine's arithSeries instruction load it on first use
 *	(tclArithSeriesCore.c). There is no unload function: series values
 *	can outlive every interpreter that loaded the package, and their type
 *	lives here.
 */

#include "lseqInt.h"
#include "tclslimcore.h"

/* Must match "version" in module.conf. */
#define LSEQ_PACKAGE_VERSION "1.0"

DLLEXPORT Tcl_LibraryInitProc Lseq_Init;
DLLEXPORT Tcl_LibraryInitProc Lseq_SafeInit;

#ifdef USE_TCL_STUBS
/*
 * The core's double type and empty string (lseqStubs.h).
 */

const Tcl_ObjType *lseqStubsDoubleType = NULL;
char *lseqStubsEmptyString = NULL;
#endif

static const TclLseqHooks lseqHooks = {
    LseqObjCmd,
    LseqNewArithSeriesObj
};

int
Lseq_Init(
    Tcl_Interp *interp)
{
    /*
     * The sources use the core's internal structures, so the package only
     * works with the Tcl it was built for.
     */

    if (Tclslim_CoreInit(interp, "tcl::lseq") != TCL_OK) {
	return TCL_ERROR;
    }
#ifdef USE_TCL_STUBS
    if (lseqStubsDoubleType == NULL) {
	Tcl_Obj *objPtr = Tcl_NewObj();

	lseqStubsEmptyString = objPtr->bytes;
	Tcl_BounceRefCount(objPtr);
	lseqStubsDoubleType = Tcl_GetObjType("double");
	if (lseqStubsDoubleType == NULL || lseqStubsEmptyString == NULL) {
	    Tcl_Panic("tcl::lseq: core object type or empty string not found");
	}
    }
#endif
    Tcl_SetAssocData(interp, "tcl::lseq", NULL, (void *)&lseqHooks);
    return Tcl_PkgProvideEx(interp, "tcl::lseq", LSEQ_PACKAGE_VERSION, NULL);
}

/*
 * [lseq] is safe.
 */

int
Lseq_SafeInit(
    Tcl_Interp *interp)
{
    return Lseq_Init(interp);
}
