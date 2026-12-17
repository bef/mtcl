/*
 * encodingInit.c --
 *
 *	The package tcl::encoding: the table and escape encodings
 *	(encoding_encoding.c), the table of functions through which the core
 *	calls them (TclEncodingHooks), and the init function. The core loads
 *	it for the first encoding that has a file (tclEncodingCore.c); the
 *	built-in encodings stay in the core.
 */

#include "encodingInt.h"
#include "tclslimcore.h"

/* Must match "version" in module.conf. */
#define ENCODING_PACKAGE_VERSION "1.0"

DLLEXPORT Tcl_LibraryInitProc Encoding_Init;
DLLEXPORT Tcl_LibraryInitProc Encoding_SafeInit;

/*
 * The core's statics (encodingInt.h); the core hands them over when it
 * first finds the hook table, before it calls anything else in this
 * package.
 */

const TclEncodingCore *encodingCorePtr = NULL;

static void
EncodingSetCore(
    const TclEncodingCore *core)
{
    encodingCorePtr = core;
}

static const TclEncodingHooks encodingHooks = {
    EncodingLoadFile,
    EncodingSetCore
};

int
Encoding_Init(
    Tcl_Interp *interp)
{
    /*
     * The source shares the core's encoding structures, so the package
     * only works with the Tcl it was built for.
     */

    if (Tclslim_CoreInit(interp, "tcl::encoding") != TCL_OK) {
	return TCL_ERROR;
    }
    Tcl_SetAssocData(interp, "tcl::encoding", NULL, (void *)&encodingHooks);
    return Tcl_PkgProvideEx(interp, "tcl::encoding", ENCODING_PACKAGE_VERSION,
	    NULL);
}

/*
 * The package only provides encodings, which safe interpreters may use as
 * they use the built-in ones.
 */

int
Encoding_SafeInit(
    Tcl_Interp *interp)
{
    return Encoding_Init(interp);
}
