/*
 * ooInt.h --
 *
 *	Declarations shared by the files of the package tcl::oo. Each
 *	wrapper (oo_*.c) includes it before the core file it compiles. The
 *	core sets up TclOO on first use (tclOOCore.c), so TclOO's sources are
 *	compiled with TCL_MOD_OO: InitFoundation then takes the namespaces the
 *	core has created already (TclOOAdoptNamespace).
 */

#ifndef OO_INT_H
#define OO_INT_H

/*
 * The module is compiled without the core's flags (module.conf
 * core_cflags), so it says itself which core it is built for.
 */

#ifndef TCL_MOD_OO
#   define TCL_MOD_OO
#endif

#ifdef USE_TCL_STUBS
#   include "ooStubs.h"
#else
#   include "tclInt.h"
#   include "tclOOCore.h"
#endif

/*
 * The core's table for the package (TCL_OO_CORE_KEY), set by Oo_Init.
 */

MODULE_SCOPE const TclOOCore *ooCorePtr;

#define TclOOAdoptNamespace(interp, name, clientData, deleteProc) \
    ooCorePtr->adoptNamespace((interp), (name), (clientData), (deleteProc))

#endif /* OO_INT_H */
