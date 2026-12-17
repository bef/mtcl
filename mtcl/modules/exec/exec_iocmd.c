/*
 * exec_iocmd.c --
 *
 *	The [exec] command for the package tcl::exec: the core's tclIOCmd.c,
 *	compiled with BUILD_exec, which leaves out everything but
 *	Tcl_ExecObjCmd, and the names of execInt.h.
 */

#include "execInt.h"
#include "../../../generic/tclIOCmd.c"
