/*
 * socket_iocmd.c --
 *
 *	The [socket] command for the package tcl::socket: the core's
 *	tclIOCmd.c, compiled with BUILD_socket, which leaves out everything
 *	but the socket section, and the names of socketInt.h.
 */

#include "socketInt.h"
#include "../../../generic/tclIOCmd.c"
