/*
 * socketInit.c --
 *
 *	The package tcl::socket: connecting, listening, accepting and the
 *	[socket] command (socket_*.c), the table of functions through which
 *	the core calls them (TclSocketHooks), and the init function. The
 *	core's [socket], Tcl_OpenTcpClient and Tcl_OpenTcpServerEx load it on
 *	first use (tclUnixSockCore.c); the core keeps the channel driver.
 */

#include "socketInt.h"
#include "tclslimcore.h"

/* Must match "version" in module.conf. */
#define SOCKET_PACKAGE_VERSION "1.0"

DLLEXPORT Tcl_LibraryInitProc Socket_Init;
DLLEXPORT Tcl_LibraryInitProc Socket_SafeInit;

/*
 * The core's channel type and driver procedures (socketInt.h); the core
 * hands them over when it first finds the hook table, before it calls
 * anything else in this package.
 */

const TclSocketCore *socketCorePtr = NULL;

static void
SocketSetCore(
    const TclSocketCore *core)
{
    socketCorePtr = core;
}

static const TclSocketHooks socketHooks = {
    SocketObjCmd,
    SocketOpenTcpClient,
    SocketOpenTcpServerEx,
    SocketTcpConnect,
    SocketTcpAsyncCallback,
    SocketSetCore
};

int
Socket_Init(
    Tcl_Interp *interp)
{
    /*
     * The sources share the core's socket state structure, so the package
     * only works with the Tcl it was built for.
     */

    if (Tclslim_CoreInit(interp, "tcl::socket") != TCL_OK) {
	return TCL_ERROR;
    }
    Tcl_SetAssocData(interp, "tcl::socket", NULL, (void *)&socketHooks);
    return Tcl_PkgProvideEx(interp, "tcl::socket", SOCKET_PACKAGE_VERSION,
	    NULL);
}

/*
 * The package only provides functions: whether a safe interpreter may open
 * sockets is decided by the core, which hides [socket] there.
 */

int
Socket_SafeInit(
    Tcl_Interp *interp)
{
    return Socket_Init(interp);
}
