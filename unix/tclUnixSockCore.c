/*
 * tclUnixSockCore.c --
 *
 *	The core's part of TCP sockets when connecting, listening and
 *	accepting are the package tcl::socket (TCL_MOD_SOCKET): included by
 *	tclUnixSock.c in place of that code. The core keeps the TCP channel
 *	driver, so a socket on stdio (inetd) is a TCP channel without the
 *	package. [socket], Tcl_OpenTcpClient and Tcl_OpenTcpServerEx call the
 *	package through its table of functions (TclGetModuleHooks), which
 *	loads it on first use; without an interpreter they use the table only
 *	once some interpreter has loaded the package. When they can't (no
 *	interpreter yet, or the package fails to load), the two C functions
 *	fail like a failed open, with errno set (ENOSYS). The driver reaches
 *	TcpConnect and TcpAsyncCallback only for a socket in the middle of an
 *	asynchronous connect, which only the package creates, so those two
 *	never load it.
 *
 * Copyright © 2026 The Tcl Core Team.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

static const void *socketHooks = NULL;

/*
 * The parts of the core the package uses to make and drive its channels.
 * They are statics of this file, so even a package linked into the core's
 * program gets them through this table.
 */

static const TclSocketCore socketCore = {
    &tcpChannelType, TclpMakeTcpClientChannelMode, TclUnixSetBlockingMode,
    TcpCloseProc, TcpWatchProc
};

static void
SocketHooksFound(
    const void *hooks)
{
    ((const TclSocketHooks *)hooks)->setCore(&socketCore);
}

static const TclModule socketModule = {
    "tcl::socket", "Socket", &socketHooks, SocketHooksFound
};

/*
 * The table, loading the package if needed; with interp == NULL only if
 * some interpreter has loaded it.
 */

static inline const TclSocketHooks *
SocketGetHooks(
    Tcl_Interp *interp)
{
    return (const TclSocketHooks *)TclGetModuleHooks(interp, &socketModule);
}

int
Tcl_SocketObjCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    const TclSocketHooks *hooks = SocketGetHooks(interp);

    if (hooks == NULL) {
	return TCL_ERROR;
    }
    return hooks->socketCmd(clientData, interp, objc, objv);
}

Tcl_Channel
Tcl_OpenTcpClient(
    Tcl_Interp *interp,
    int port,
    const char *host,
    const char *myaddr,
    int myport,
    int async)
{
    const TclSocketHooks *hooks = SocketGetHooks(interp);

    if (hooks == NULL) {
	Tcl_SetErrno(ENOSYS);
	return NULL;
    }
    return hooks->openTcpClient(interp, port, host, myaddr, myport, async);
}

Tcl_Channel
Tcl_OpenTcpServerEx(
    Tcl_Interp *interp,
    const char *service,
    const char *myHost,
    unsigned int flags,
    int backlog,
    Tcl_TcpAcceptProc *acceptProc,
    void *acceptProcData)
{
    const TclSocketHooks *hooks = SocketGetHooks(interp);

    if (hooks == NULL) {
	Tcl_SetErrno(ENOSYS);
	return NULL;
    }
    return hooks->openTcpServerEx(interp, service, myHost, flags, backlog,
	    acceptProc, acceptProcData);
}

static int
TcpConnect(
    Tcl_Interp *interp,
    TcpState *statePtr)
{
    const TclSocketHooks *hooks = SocketGetHooks(NULL);

    if (hooks == NULL) {
	return TCL_ERROR;
    }
    return hooks->tcpConnect(interp, statePtr);
}

static void
TcpAsyncCallback(
    void *clientData,
    int mask)
{
    const TclSocketHooks *hooks = SocketGetHooks(NULL);

    if (hooks != NULL) {
	hooks->tcpAsyncCallback(clientData, mask);
    }
}

/*
 * Local Variables:
 * mode: c
 * c-basic-offset: 4
 * fill-column: 78
 * End:
 */
