/*
 * lseq_cmd.c --
 *
 *	The [lseq] command for the package tcl::lseq: the core's tclCmdIL.c,
 *	compiled with BUILD_lseq, which leaves out everything but
 *	Tcl_LseqObjCmd, and the names of lseqInt.h.
 */

#include "lseqInt.h"
#include "../../../generic/tclCmdIL.c"
