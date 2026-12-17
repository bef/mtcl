/*
 * compileInt.h --
 *
 *	Included first by the files of the package tcl::compile: the core's
 *	compiler declarations, the cold set and the table types
 *	(tclCompLean.h), and in the shared build the names of compileStubs.h.
 */

#ifndef COMPILE_INT_H
#define COMPILE_INT_H

#ifdef USE_TCL_STUBS
#   include "compileStubs.h"
#else
#   include "tclInt.h"
#   include "tclCompile.h"
#   define TCL_COMP_LEAN_NO_REMAP
#   include "tclCompLean.h"
#endif

#endif /* COMPILE_INT_H */
