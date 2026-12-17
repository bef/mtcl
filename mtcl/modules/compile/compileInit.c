/*
 * compileInit.c --
 *
 *	The package tcl::compile: the compilers of the cold set
 *	(tcl/generic/tclCompLean.h), the table through which the core's
 *	forwarders call them (TclCompileHooks) and the init function. The core
 *	loads it on the first compile of such a command.
 *
 *	Static build: the compilers are the core's own (tclCompCmds*.c in
 *	libtcl), this file only provides the table. Shared build: the
 *	compilers come from the core sources compiled into the package
 *	(compile_cmds*.c, see compileStubs.h).
 */

#include "compileInt.h"
#include "tclslimcore.h"

/* Must match "version" in module.conf. */
#define COMPILE_PACKAGE_VERSION "1.0"

DLLEXPORT Tcl_LibraryInitProc Compile_Init;
DLLEXPORT Tcl_LibraryInitProc Compile_SafeInit;

#ifdef USE_TCL_STUBS
/*
 * The core functions and data no stubs table has (compileStubs.h); the core
 * hands them over when it first finds the hook table, before it calls any
 * compiler.
 */

const TclCompileCore *compileCorePtr = NULL;
const InstructionDesc *compileInstructionTable = NULL;

static void
CompileSetCore(
    const TclCompileCore *core)
{
    compileCorePtr = core;
    compileInstructionTable = *core->tclInstructionTable;
}
#define COMPILE_SET_CORE CompileSetCore
#else
#define COMPILE_SET_CORE NULL
#endif

#define COMPILE_HOOK(name) TclCompile##name##Cmd,
static const TclCompileHooks compileHooks = {
    sizeof(TclCompileHooks),
    TCL_COLD_COMPILERS(COMPILE_HOOK)
    COMPILE_SET_CORE
};

int
Compile_Init(
    Tcl_Interp *interp)
{
    /*
     * The compilers emit the core's bytecode, so the package only works
     * with the Tcl it was built for.
     */

    if (Tclslim_CoreInit(interp, "tcl::compile") != TCL_OK) {
	return TCL_ERROR;
    }
    Tcl_SetAssocData(interp, "tcl::compile", NULL, (void *)&compileHooks);
    return Tcl_PkgProvideEx(interp, "tcl::compile", COMPILE_PACKAGE_VERSION,
	    NULL);
}

/*
 * Compiling is safe: the bytecode does what the command would do.
 */

int
Compile_SafeInit(
    Tcl_Interp *interp)
{
    return Compile_Init(interp);
}
