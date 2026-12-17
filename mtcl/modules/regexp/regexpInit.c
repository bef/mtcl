/*
 * regexpInit.c --
 *
 *	The package tcl::regexp: the regex engine and its binding
 *	(regexp_*.c), the table of functions through which the core's
 *	Tcl_RegExp* API calls them (TclRegexpHooks), and the init function.
 *	The core loads it on the first pattern it has to compile
 *	(tclRegexpCore.c).
 */

#include "regexpInt.h"
#include "tclslimcore.h"

/* Must match "version" in module.conf. */
#define REGEXP_PACKAGE_VERSION "1.0"

DLLEXPORT Tcl_LibraryInitProc Regexp_Init;
DLLEXPORT Tcl_LibraryInitProc Regexp_SafeInit;

#ifdef USE_TCL_STUBS
/*
 * The core functions no stubs table has (regexpStubs.h); the core hands
 * them over when it first finds the hook table, before it calls anything
 * else in this package.
 */

const TclRegexpCore *regexpCorePtr = NULL;

static void
RegexpSetCore(
    const TclRegexpCore *core)
{
    regexpCorePtr = core;
}
#define REGEXP_SET_CORE RegexpSetCore
#else
#define REGEXP_SET_CORE NULL
#endif

static const TclRegexpHooks regexpHooks = {
    RegexpCompile,
    RegexpExec,
    RegexpMatch,
    RegexpRange,
    RegexpGetFromObj,
    RegexpExecObj,
    RegexpGetInfo,
    RegexpMatchObj,
    RegexpExecObjEx,
    RegexpAbout,
    RegexpRangeUniChar,
    RegexpError,
    REGEXP_SET_CORE
};

int
Regexp_Init(
    Tcl_Interp *interp)
{
    /*
     * The sources use the core's internal structures, so the package only
     * works with the Tcl it was built for.
     */

    if (Tclslim_CoreInit(interp, "tcl::regexp") != TCL_OK) {
	return TCL_ERROR;
    }

    /*
     * The core leaves the type out of its table (tclObj.c); registering it
     * again replaces the entry with the same type.
     */

    Tcl_RegisterObjType(&tclRegexpType);
    Tcl_SetAssocData(interp, "tcl::regexp", NULL, (void *)&regexpHooks);
    return Tcl_PkgProvideEx(interp, "tcl::regexp", REGEXP_PACKAGE_VERSION,
	    NULL);
}

/*
 * Regular expressions are safe: the package only provides functions.
 */

int
Regexp_SafeInit(
    Tcl_Interp *interp)
{
    return Regexp_Init(interp);
}

/*
 * Local Variables:
 * mode: c
 * c-basic-offset: 4
 * fill-column: 78
 * End:
 */
