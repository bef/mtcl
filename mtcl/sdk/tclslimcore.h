/*
 * tclslimcore.h --
 *
 *	Init helper for core modules of mtcl (see
 *	sdk/README.md): modules built from the core's own sources, which use
 *	its internal structures and so work only with the core they were built
 *	with. tools/build.sh builds them with that core's tclBuildId.h, and the
 *	core reports its own build ID as interpreter AssocData.
 *
 *	Unlike tclslim.h this header also compiles without USE_TCL_STUBS, as
 *	the static objects of modules with "stubs = shared" are.
 */

#ifndef TCLSLIMCORE_H
#define TCLSLIMCORE_H

#include <string.h>
#include "tcl.h"
#include "tclBuildId.h"

/*
 * Tclslim_CoreInit --
 *	The first call of a core module's init function: initialises the
 *	stubs tables for exactly the Tcl version the module was built for, and
 *	refuses a core with another build ID (or none, as a stock Tcl) with an
 *	error naming both IDs and the error code TCL PACKAGE BUILDID. Returns
 *	TCL_OK or TCL_ERROR.
 */

static inline int
Tclslim_CoreInit(
    Tcl_Interp *interp,
    const char *package)
{
    const char *coreId;

    if (Tcl_InitStubs(interp, TCL_PATCH_LEVEL, 1) == NULL) {
	return TCL_ERROR;
    }
    coreId = (const char *) Tcl_GetAssocData(interp, "tcl::buildid", NULL);
    if (coreId != NULL && strcmp(coreId, TCL_BUILD_ID) == 0) {
	return TCL_OK;
    }
    if (coreId == NULL) {
	Tcl_SetObjResult(interp, Tcl_ObjPrintf(
		"%s was built for Tcl build %s but this Tcl has no build ID",
		package, TCL_BUILD_ID));
    } else {
	Tcl_SetObjResult(interp, Tcl_ObjPrintf(
		"%s was built for Tcl build %s but this is %s",
		package, TCL_BUILD_ID, coreId));
    }
    Tcl_SetErrorCode(interp, "TCL", "PACKAGE", "BUILDID", (char *) NULL);
    return TCL_ERROR;
}

#endif /* TCLSLIMCORE_H */
