/*
 * tclZlibCore.c --
 *
 *	The core's part of the zlib binding when it is the package tcl::zlib
 *	(TCL_MOD_ZLIB): included by tclZlib.c in place of the binding. The core
 *	keeps zlib's inflate half (zipfs reads archives with it) and with it
 *	Tcl_ZlibCRC32 and Tcl_ZlibAdler32. The other Tcl_Zlib* functions call
 *	the package through its table of functions (TclGetModuleHooks), and the
 *	subcommands of [zlib] are lazy commands that load it. zipfs writes
 *	archives with the package's deflate (TclZlibGetHooks).
 *
 * Copyright © 2026 The Tcl Core Team.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

static const void *zlibHooks = NULL;

/*
 * [info cmdtype] reports "zlibStream" for the package's stream commands;
 * registered as soon as the core knows the command's function.
 */

static void
ZlibHooksFound(
    const void *hooks)
{
    TclRegisterCommandTypeName(((const TclZlibHooks *)hooks)->streamCmdProc,
	    "zlibStream");
}

static const TclModule zlibModule = {
    "tcl::zlib", "Zlib", &zlibHooks, ZlibHooksFound
};

const TclZlibHooks *
TclZlibGetHooks(
    Tcl_Interp *interp)		/* May be NULL: then only a table found
				 * before is returned. */
{
    return (const TclZlibHooks *)TclGetModuleHooks(interp, &zlibModule);
}

#define ZLIB_HOOKS(interp)	TclZlibGetHooks(interp)

/*
 * The subcommands of [zlib]: lazy commands until the package is loaded.
 */

#define ZLIB_NS "::tcl::zlib::"
static const TclLazyCommand zlibCommands[] = {
    {&zlibModule, ZLIB_NS "adler32"},
    {&zlibModule, ZLIB_NS "compress"},
    {&zlibModule, ZLIB_NS "crc32"},
    {&zlibModule, ZLIB_NS "decompress"},
    {&zlibModule, ZLIB_NS "deflate"},
    {&zlibModule, ZLIB_NS "gunzip"},
    {&zlibModule, ZLIB_NS "gzip"},
    {&zlibModule, ZLIB_NS "inflate"},
    {&zlibModule, ZLIB_NS "push"},
    {&zlibModule, ZLIB_NS "stream"}
};
#define ZLIB_LAZY(name, i) \
    {name, TclLazyObjCmd, NULL, NULL, (void *)&zlibCommands[i], 0}
const EnsembleImplMap tclZlibImplMap[] = {
    ZLIB_LAZY("adler32", 0),
    ZLIB_LAZY("compress", 1),
    ZLIB_LAZY("crc32", 2),
    ZLIB_LAZY("decompress", 3),
    ZLIB_LAZY("deflate", 4),
    ZLIB_LAZY("gunzip", 5),
    ZLIB_LAZY("gzip", 6),
    ZLIB_LAZY("inflate", 7),
    ZLIB_LAZY("push", 8),
    ZLIB_LAZY("stream", 9),
    {NULL, NULL, NULL, NULL, NULL, 0}
};

/*
 * [::zlib::pkgconfig] describes the bundled zlib, which stays in the core.
 * The package sets up the rest of what TclZlibInit does in a default build
 * (the ::tcl::zlib namespace, [package provide tcl::zlib]); until it is
 * loaded, tcl::zlib is not present.
 */

int
TclZlibInit(
    Tcl_Interp *interp)
{
    Tcl_Config cfg[2];

    cfg[0].key = "zlibVersion";
    cfg[0].value = zlibVersion();
    cfg[1].key = NULL;
    Tcl_RegisterConfig(interp, "zlib", cfg, "utf-8");
    return TCL_OK;
}

/*
 * The checksums stay in the core: zipfs needs zlib's crc32 anyway.
 */

unsigned int
Tcl_ZlibCRC32(
    unsigned int crc,
    const unsigned char *buf,
    Tcl_Size len)
{
    return crc32(crc, (Bytef *) buf, len);
}

unsigned int
Tcl_ZlibAdler32(
    unsigned int adler,
    const unsigned char *buf,
    Tcl_Size len)
{
    return adler32(adler, (Bytef *) buf, len);
}

/*
 * The rest of the C API, through the package. Functions with an interpreter
 * load the package; the stream functions take a handle that only the
 * package can have made, so the table is known by then.
 */

int
Tcl_ZlibDeflate(
    Tcl_Interp *interp,
    int format,
    Tcl_Obj *data,
    int level,
    Tcl_Obj *gzipHeaderDictObj)
{
    const TclZlibHooks *hooks = ZLIB_HOOKS(interp);

    return hooks ? hooks->zlibDeflate(interp, format, data, level,
	    gzipHeaderDictObj) : TCL_ERROR;
}

int
Tcl_ZlibInflate(
    Tcl_Interp *interp,
    int format,
    Tcl_Obj *data,
    Tcl_Size bufferSize,
    Tcl_Obj *gzipHeaderDictObj)
{
    const TclZlibHooks *hooks = ZLIB_HOOKS(interp);

    return hooks ? hooks->zlibInflate(interp, format, data, bufferSize,
	    gzipHeaderDictObj) : TCL_ERROR;
}

int
Tcl_ZlibStreamInit(
    Tcl_Interp *interp,
    int mode,
    int format,
    int level,
    Tcl_Obj *dictObj,
    Tcl_ZlibStream *zshandlePtr)
{
    const TclZlibHooks *hooks = ZLIB_HOOKS(interp);

    return hooks ? hooks->streamInit(interp, mode, format, level, dictObj,
	    zshandlePtr) : TCL_ERROR;
}

Tcl_Obj *
Tcl_ZlibStreamGetCommandName(
    Tcl_ZlibStream zshandle)
{
    const TclZlibHooks *hooks = ZLIB_HOOKS(NULL);

    return hooks ? hooks->streamGetCommandName(zshandle) : NULL;
}

int
Tcl_ZlibStreamEof(
    Tcl_ZlibStream zshandle)
{
    const TclZlibHooks *hooks = ZLIB_HOOKS(NULL);

    return hooks ? hooks->streamEof(zshandle) : 1;
}

int
Tcl_ZlibStreamChecksum(
    Tcl_ZlibStream zshandle)
{
    const TclZlibHooks *hooks = ZLIB_HOOKS(NULL);

    return hooks ? hooks->streamChecksum(zshandle) : 0;
}

void
Tcl_ZlibStreamSetCompressionDictionary(
    Tcl_ZlibStream zshandle,
    Tcl_Obj *compressionDictionaryObj)
{
    const TclZlibHooks *hooks = ZLIB_HOOKS(NULL);

    if (hooks) {
	hooks->streamSetCompressionDictionary(zshandle,
		compressionDictionaryObj);
    }
}

int
Tcl_ZlibStreamPut(
    Tcl_ZlibStream zshandle,
    Tcl_Obj *data,
    int flush)
{
    const TclZlibHooks *hooks = ZLIB_HOOKS(NULL);

    return hooks ? hooks->streamPut(zshandle, data, flush) : TCL_ERROR;
}

int
Tcl_ZlibStreamGet(
    Tcl_ZlibStream zshandle,
    Tcl_Obj *data,
    Tcl_Size count)
{
    const TclZlibHooks *hooks = ZLIB_HOOKS(NULL);

    return hooks ? hooks->streamGet(zshandle, data, count) : TCL_ERROR;
}

int
Tcl_ZlibStreamClose(
    Tcl_ZlibStream zshandle)
{
    const TclZlibHooks *hooks = ZLIB_HOOKS(NULL);

    return hooks ? hooks->streamClose(zshandle) : TCL_ERROR;
}

int
Tcl_ZlibStreamReset(
    Tcl_ZlibStream zshandle)
{
    const TclZlibHooks *hooks = ZLIB_HOOKS(NULL);

    return hooks ? hooks->streamReset(zshandle) : TCL_ERROR;
}

/*
 * Local Variables:
 * mode: c
 * c-basic-offset: 4
 * fill-column: 78
 * End:
 */
