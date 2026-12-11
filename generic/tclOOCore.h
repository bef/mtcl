/*
 * tclOOCore.h --
 *
 *	The interface between the core and TclOO when TclOO is the package
 *	tcl::oo (TCL_MOD_OO): the functions of TclOO that the core calls
 *	("hooks"), and the core functions a shared package cannot reach
 *	through a stubs table. See tclOOCore.c.
 *
 * Copyright © 2026 The Tcl Core Team.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

#ifndef TCL_OO_CORE_H
#define TCL_OO_CORE_H

#ifdef TCL_MOD_OO
#include "tclOOInt.h"

/*
 * The TclOO functions behind the core's TclOO instructions (tclExecute.c)
 * and [::tcl::unsupported::disassemble] (tclDisassemble.c). The table is
 * process-wide; the core uses it only in an interpreter that has set up
 * TclOO (TclOOGetHooks).
 */

typedef struct {
    Tcl_Object (*getObjectFromObj)(Tcl_Interp *, Tcl_Obj *);
				/* Tcl_GetObjectFromObj */
    Class *(*getClassFromObj)(Tcl_Interp *, Tcl_Obj *);
				/* TclOOGetClassFromObj */
    Tcl_Obj *(*objectName)(Tcl_Interp *, Object *);
				/* TclOOObjectName */
    const char *(*contextTypeName)(CallContext *);
				/* TclOOContextTypeName */
    Proc *(*getProcFromMethod)(Method *);
				/* TclOOGetProcFromMethod */
} TclOOHooks;

/*
 * What the core gives the package, as interpreter AssocData under
 * TCL_OO_CORE_KEY, so that the package finds it before it sets up TclOO,
 * however it was loaded.
 */

typedef struct TclOOCore {
    void (*beginInit)(Tcl_Interp *interp, const TclOOHooks *hooks);
				/* Called by the package before it sets up
				 * TclOO in interp: makes hooks the
				 * process-wide table, deletes the core's
				 * lazy commands in ::oo and sets aside other
				 * commands at TclOO's names, so that TclOO
				 * can create its own. */
    void (*endInit)(Tcl_Interp *interp);
				/* Called after setting up TclOO, also when
				 * that failed: moves the imports of the lazy
				 * commands to TclOO's commands, puts the
				 * commands set aside back over TclOO's and,
				 * once TclOO has provided tcl::oo, deletes
				 * ::tcl::OoLoad. */
    Tcl_Namespace *(*adoptNamespace)(Tcl_Interp *interp, const char *name,
	    void *clientData, Tcl_NamespaceDeleteProc *deleteProc);
				/* Tcl_CreateNamespace that also takes a
				 * namespace that exists, such as those the
				 * core creates for TclOO. */
    void (*registerCommandTypeName)(Tcl_ObjCmdProc2 *proc,
	    const char *name);	/* TclRegisterCommandTypeName */

    /*
     * The core functions and data TclOO uses that no stubs table has
     * follow here (for the shared package).
     */
} TclOOCore;

#define TCL_OO_CORE_KEY "tcl::oo::core"

MODULE_SCOPE const TclModule tclOOModule;
MODULE_SCOPE void	TclOOCoreInit(Tcl_Interp *interp);
MODULE_SCOPE const TclOOHooks *TclOOGetHooks(Tcl_Interp *interp, int load);
#endif /* TCL_MOD_OO */

#endif /* TCL_OO_CORE_H */

/*
 * Local Variables:
 * mode: c
 * c-basic-offset: 4
 * fill-column: 78
 * End:
 */
