/*
 * socket_unixsock.c --
 *
 *	Connecting, listening and accepting for the package tcl::socket: the
 *	core's tclUnixSock.c, compiled with BUILD_socket, which leaves out the
 *	channel driver (it stays in the core). The driver procedures the
 *	moved code calls, and the entry points of the hook table for the two
 *	statics the core's driver calls back, follow.
 */

#include "socketInt.h"
#include "../../../unix/tclUnixSock.c"

static int
TcpCloseProc(
    void *instanceData,
    Tcl_Interp *interp)
{
    return socketCorePtr->tcpClose(instanceData, interp);
}

static void
TcpWatchProc(
    void *instanceData,
    int mask)
{
    socketCorePtr->tcpWatch(instanceData, mask);
}

int
SocketTcpConnect(
    Tcl_Interp *interp,
    void *statePtr)
{
    return TcpConnect(interp, (TcpState *)statePtr);
}

void
SocketTcpAsyncCallback(
    void *clientData,
    int mask)
{
    TcpAsyncCallback(clientData, mask);
}
