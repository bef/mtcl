/*
 * zlibBinding.c --
 *
 *	The package tcl::zlib: the core's zlib binding (tclZlib.c), compiled
 *	with TCL_MOD_ZLIB and BUILD_zlib (see module.conf), plus the table of
 *	functions through which the core calls it (TclZlibHooks) and the init
 *	function. The core's lazy [zlib] subcommands, its Tcl_Zlib* functions
 *	and zipfs's archive writing load it on first use.
 *
 *	The core keeps the public names Tcl_Zlib* (as forwarders to this
 *	package), so tclZlib.c's definitions are renamed here.
 */

#ifdef USE_TCL_STUBS
#   include "zlibStubs.h"
#else
#   include "tclInt.h"
#endif

/* Must match "version" in module.conf and TCL_ZLIB_VERSION in tclZlib.c. */
#define ZLIB_PACKAGE_VERSION "2.0.1"

#undef Tcl_ZlibDeflate
#define Tcl_ZlibDeflate			ZlibModDeflate
#undef Tcl_ZlibInflate
#define Tcl_ZlibInflate			ZlibModInflate
#undef Tcl_ZlibCRC32
#define Tcl_ZlibCRC32			ZlibModCRC32
#undef Tcl_ZlibAdler32
#define Tcl_ZlibAdler32			ZlibModAdler32
#undef Tcl_ZlibStreamInit
#define Tcl_ZlibStreamInit		ZlibModStreamInit
#undef Tcl_ZlibStreamGetCommandName
#define Tcl_ZlibStreamGetCommandName	ZlibModStreamGetCommandName
#undef Tcl_ZlibStreamEof
#define Tcl_ZlibStreamEof		ZlibModStreamEof
#undef Tcl_ZlibStreamChecksum
#define Tcl_ZlibStreamChecksum		ZlibModStreamChecksum
#undef Tcl_ZlibStreamPut
#define Tcl_ZlibStreamPut		ZlibModStreamPut
#undef Tcl_ZlibStreamGet
#define Tcl_ZlibStreamGet		ZlibModStreamGet
#undef Tcl_ZlibStreamClose
#define Tcl_ZlibStreamClose		ZlibModStreamClose
#undef Tcl_ZlibStreamReset
#define Tcl_ZlibStreamReset		ZlibModStreamReset
#undef Tcl_ZlibStreamSetCompressionDictionary
#define Tcl_ZlibStreamSetCompressionDictionary \
					ZlibModStreamSetCompressionDictionary
#define TclZlibInit			ZlibModInit
#define tclZlibImplMap			zlibModImplMap

#include "../../../generic/tclZlib.c"
#include "tclslimcore.h"

DLLEXPORT Tcl_LibraryInitProc Zlib_Init;
DLLEXPORT Tcl_LibraryInitProc Zlib_SafeInit;

/*
 * zlib's deflate for zipfs, with the stream as void * (TclZlibHooks).
 */

static int
ZlibModDeflateInit2(
    void *strm,
    int level,
    int method,
    int windowBits,
    int memLevel,
    int strategy)
{
    return deflateInit2((z_streamp)strm, level, method, windowBits, memLevel,
	    strategy);
}

static int
ZlibModDeflateCall(
    void *strm,
    int flush)
{
    return deflate((z_streamp)strm, flush);
}

static int
ZlibModDeflateEnd(
    void *strm)
{
    return deflateEnd((z_streamp)strm);
}

static const TclZlibHooks zlibHooks = {
    ZlibModDeflate, ZlibModInflate, ZlibModStreamInit,
    ZlibModStreamGetCommandName, ZlibModStreamEof, ZlibModStreamChecksum,
    ZlibModStreamPut, ZlibModStreamGet, ZlibModStreamClose,
    ZlibModStreamReset, ZlibModStreamSetCompressionDictionary,
    ZlibStreamImplCmd,
    ZlibModDeflateInit2, ZlibModDeflateCall, ZlibModDeflateEnd
};

int
Zlib_Init(
    Tcl_Interp *interp)
{
    const EnsembleImplMap *mapPtr;
    Tcl_DString ds;

    /*
     * tclZlib.c uses the core's internal structures, so the package only
     * works with the Tcl it was built for.
     */

    if (Tclslim_CoreInit(interp, "tcl::zlib") != TCL_OK) {
	return TCL_ERROR;
    }

    /*
     * Replace the core's lazy commands in the [zlib] ensemble.
     */

    Tcl_DStringInit(&ds);
    for (mapPtr = zlibModImplMap; mapPtr->name != NULL; mapPtr++) {
	Tcl_DStringSetLength(&ds, 0);
	Tcl_DStringAppend(&ds, "::tcl::zlib::", -1);
	Tcl_DStringAppend(&ds, mapPtr->name, -1);
	Tcl_CreateObjCommand2(interp, Tcl_DStringValue(&ds), mapPtr->proc2,
		mapPtr->clientData, NULL);
    }
    Tcl_DStringFree(&ds);

    Tcl_SetAssocData(interp, "tcl::zlib", NULL, (void *)&zlibHooks);

    /*
     * The rest of the default build's TclZlibInit: the command counter,
     * [::zlib::pkgconfig], [package provide tcl::zlib].
     */

    return ZlibModInit(interp);
}

/* [zlib] is a safe command (CMD_IS_SAFE in tclBasic.c). */

int
Zlib_SafeInit(
    Tcl_Interp *interp)
{
    return Zlib_Init(interp);
}
