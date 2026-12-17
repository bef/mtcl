/*
 * socketInt.h --
 *
 *	Declarations shared by the files of the package tcl::socket. Each
 *	wrapper (socket_*.c) includes it before the core file it compiles:
 *	the core keeps the names of the functions it forwards to this package
 *	(tclUnixSockCore.c), so the package's copies are renamed, and the
 *	parts of the channel driver the sources use are the core's, reached
 *	through the table the core hands over (socketCorePtr, see
 *	socketInit.c), in the static and the shared build.
 */

#ifndef SOCKET_INT_H
#define SOCKET_INT_H

#ifdef USE_TCL_STUBS
#   include "socketStubs.h"
#else
#   include "tclInt.h"
#endif

/* The core's channel driver (TclSocketCore). */
MODULE_SCOPE const TclSocketCore *socketCorePtr;
#define tcpChannelType (*socketCorePtr->tcpChannelType)
#undef TclpMakeTcpClientChannelMode
#define TclpMakeTcpClientChannelMode(sock, mode) \
    (socketCorePtr->makeTcpClientChannelMode((sock), (mode)))
#undef TclUnixSetBlockingMode
#define TclUnixSetBlockingMode(fd, mode) \
    (socketCorePtr->unixSetBlockingMode((fd), (mode)))

/* The functions the core forwards to. */
#undef Tcl_SocketObjCmd
#define Tcl_SocketObjCmd	SocketObjCmd
#undef Tcl_OpenTcpClient
#define Tcl_OpenTcpClient	SocketOpenTcpClient
#undef Tcl_OpenTcpServerEx
#define Tcl_OpenTcpServerEx	SocketOpenTcpServerEx

MODULE_SCOPE Tcl_ObjCmdProc2 SocketObjCmd;
MODULE_SCOPE Tcl_Channel SocketOpenTcpClient(Tcl_Interp *interp, int port,
			    const char *host, const char *myaddr, int myport,
			    int async);
MODULE_SCOPE Tcl_Channel SocketOpenTcpServerEx(Tcl_Interp *interp,
			    const char *service, const char *myHost,
			    unsigned int flags, int backlog,
			    Tcl_TcpAcceptProc *acceptProc,
			    void *acceptProcData);
MODULE_SCOPE int	SocketTcpConnect(Tcl_Interp *interp, void *statePtr);
MODULE_SCOPE void	SocketTcpAsyncCallback(void *clientData, int mask);

/*
 * The core files declare static functions this package leaves out (they
 * stay in the core).
 */

#if defined(__GNUC__) || defined(__clang__)
#   pragma GCC diagnostic ignored "-Wunused-function"
#endif

#endif /* SOCKET_INT_H */
