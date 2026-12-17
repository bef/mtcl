/*
 * socket_iosock.c --
 *
 *	Address lookup for the package tcl::socket: the core's tclIOSock.c,
 *	compiled with BUILD_socket, which leaves out everything but
 *	TclCreateSocketAddress.
 */

#include "socketInt.h"
#include "../../../generic/tclIOSock.c"
