/*
 * tclPkgConfig.c --
 *
 *	This file contains the configuration information to embed into the tcl
 *	library.
 *
 * Copyright © 2002 Andreas Kupries <andreas_kupries@users.sourceforge.net>
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

/* Note, the definitions in this module are influenced by the following C
 * preprocessor macros:
 *
 * OSCMa  = shortcut for "old style configuration macro activates"
 * NSCMdt = shortcut for "new style configuration macro declares that"
 *
 * - TCL_THREADS		OSCMa compilation as threaded core.
 * - TCL_MEM_DEBUG		OSCMa memory debugging.
 * - TCL_COMPILE_DEBUG		OSCMa debugging of bytecode compiler.
 * - TCL_COMPILE_STATS		OSCMa bytecode compiler statistics.
 *
 * - TCL_CFG_DO64BIT		NSCMdt tcl is compiled for a 64bit system.
 * - NDEBUG			NSCMdt tcl is compiled with symbol info off.
 * - TCL_CFG_OPTIMIZED		NSCMdt tcl is compiled with cc optimizations on
 * - TCL_CFG_PROFILED		NSCMdt tcl is compiled with profiling info.
 *
 * - CFG_RUNTIME_*		Paths to various stuff at runtime.
 * - CFG_INSTALL_*		Paths to various stuff at installation time.
 *
 * - TCL_CFGVAL_ENCODING	string containing the encoding used for the
 *				configuration values.
 */

#include "tclInt.h"

#ifndef TCL_CFGVAL_ENCODING
#   define TCL_CFGVAL_ENCODING "utf-8"
#endif

/*
 * Use C preprocessor statements to define the various values for the embedded
 * configuration information.
 */

#if TCL_THREADS
#  define  CFG_THREADED		"1"
#else
#  define  CFG_THREADED		"0"
#endif

#ifdef TCL_MEM_DEBUG
#  define CFG_MEMDEBUG		"1"
#else
#  define CFG_MEMDEBUG		"0"
#endif

#ifdef TCL_COMPILE_DEBUG
#  define CFG_COMPILE_DEBUG	"1"
#else
#  define CFG_COMPILE_DEBUG	"0"
#endif

#ifdef TCL_COMPILE_STATS
#  define CFG_COMPILE_STATS	"1"
#else
#  define CFG_COMPILE_STATS	"0"
#endif

#ifdef TCL_CFG_DO64BIT
#  define CFG_64		"1"
#else
#  define CFG_64		"0"
#endif

#ifndef NDEBUG
#  define CFG_DEBUG		"1"
#else
#  define CFG_DEBUG		"0"
#endif

#ifdef TCL_CFG_OPTIMIZED
#  define CFG_OPTIMIZED		"1"
#else
#  define CFG_OPTIMIZED		"0"
#endif

#ifdef TCL_CFG_PROFILED
#  define CFG_PROFILED		"1"
#else
#  define CFG_PROFILED		"0"
#endif

/*
 * The macOS framework build first installs the framework in the build
 * directory and then copies it to /Library/Frameworks/Tcl.framework.
 * Without these macros the pkgconfig paths point into the build
 * directory instead of into the installed framework.
 */

#if defined(MAC_OSX_TCL) && defined(TCL_FRAMEWORK)
  #define VERSION_DIR "/Library/Frameworks/Tcl.framework/Versions/"TCL_VERSION
  #undef CFG_INSTALL_LIBDIR
  #undef CFG_RUNTIME_LIBDIR
  #undef CFG_INSTALL_BINDIR
  #undef CFG_RUNTIME_BINDIR
  #undef CFG_INSTALL_DOCDIR
  #undef CFG_RUNTIME_DOCDIR
  #undef CFG_INSTALL_SCRDIR
  #undef CFG_RUNTIME_SCRDIR
  #undef CFG_INSTALL_INCDIR
  #undef CFG_RUNTIME_INCDIR
  #undef CFG_INSTALL_DEMODIR
  #undef CFG_RUNTIME_DEMODIR
  #define CFG_INSTALL_LIBDIR VERSION_DIR
  #define CFG_RUNTIME_LIBDIR CFG_INSTALL_LIBDIR
  #define CFG_INSTALL_BINDIR VERSION_DIR
  #define CFG_RUNTIME_BINDIR CFG_INSTALL_BINDIR
  #define CFG_INSTALL_DOCDIR VERSION_DIR "/Resources/Documentation"
  #define CFG_RUNTIME_DOCDIR CFG_INSTALL_DOCDIR
  #define CFG_INSTALL_SCRDIR VERSION_DIR "/Resources/Scripts"
  #define CFG_RUNTIME_SCRDIR CFG_INSTALL_SCRDIR
  #define CFG_INSTALL_INCDIR VERSION_DIR "/Headers"
  #define CFG_RUNTIME_INCDIR CFG_INSTALL_INCDIR
#endif

/*
 * The build ID (modular-tcl's tools/build.sh): a hash of what the core is
 * built from. Modules that use the core's internal structures compare it
 * with their own (AssocData TCL_BUILD_ID_KEY) and refuse another core.
 */

#ifdef TCL_HAVE_BUILD_ID
#   include "tclBuildId.h"
#endif

/*
 * The core modules of the build (modular-tcl's tools/build.sh, which writes
 * tclCoreModules.h): their package names, for scripts and tests.
 */

#ifdef TCL_HAVE_CORE_MODULES
#   include "tclCoreModules.h"
#endif

static Tcl_Config const cfg[] = {
    {"debug",			CFG_DEBUG},
    {"threaded",		CFG_THREADED},
    {"profiled",		CFG_PROFILED},
    {"64bit",			CFG_64},
    {"optimized",		CFG_OPTIMIZED},
    {"mem_debug",		CFG_MEMDEBUG},
    {"compile_debug",		CFG_COMPILE_DEBUG},
    {"compile_stats",		CFG_COMPILE_STATS},

    /* Runtime paths to various stuff */

    {"libdir,runtime",		CFG_RUNTIME_LIBDIR},
    {"bindir,runtime",		CFG_RUNTIME_BINDIR},
    {"scriptdir,runtime",	CFG_RUNTIME_SCRDIR},
    {"includedir,runtime",	CFG_RUNTIME_INCDIR},
    {"docdir,runtime",		CFG_RUNTIME_DOCDIR},
#if !defined(STATIC_BUILD) && defined(CFG_RUNTIME_DLLFILE)
    {"dllfile,runtime",		CFG_RUNTIME_DLLFILE},
#endif

    /* Installation paths to various stuff */

    {"libdir,install",		CFG_INSTALL_LIBDIR},
    {"bindir,install",		CFG_INSTALL_BINDIR},
    {"scriptdir,install",	CFG_INSTALL_SCRDIR},
    {"includedir,install",	CFG_INSTALL_INCDIR},
    {"docdir,install",		CFG_INSTALL_DOCDIR},

#ifdef TCL_HAVE_BUILD_ID
    {"buildid",			TCL_BUILD_ID},
#endif
#ifdef TCL_HAVE_CORE_MODULES
    {"coremodules",		TCL_CORE_MODULE_NAMES},
#endif
#ifdef TCL_HAVE_STATIC_PACKAGES
    /* The code for packages linked into the application (tclPkg.c). */
    {"staticpackages",		"1"},
#endif
#ifdef TCL_PKGMAP
    /* The package map's outside directory (tclPkgMap.c). */
    {"pkgmapdir,install",	TCL_PKGMAP_DIR},
#endif

    /* Last entry, closes the array */
    {NULL, NULL}
};

void
TclInitEmbeddedConfigurationInformation(
    Tcl_Interp *interp)		/* Interpreter the configuration command is
				 * registered in. */
{
    Tcl_RegisterConfig(interp, "tcl", cfg, TCL_CFGVAL_ENCODING);
#ifdef TCL_HAVE_BUILD_ID
    Tcl_SetAssocData(interp, TCL_BUILD_ID_KEY, NULL, (void *) TCL_BUILD_ID);
#endif
}

#ifdef TCL_HAVE_CORE_MODULES
/*
 *----------------------------------------------------------------------
 *
 * TclGetInstallScriptDir --
 *
 *	The configured install directory of the script library, as
 *	[::tcl::pkgconfig get scriptdir,install] gives it, without evaluating
 *	a command (tclPkg.c looks for the core modules there).
 *
 * Results:
 *	A new object without a reference, or NULL if the encoding of the
 *	configuration values isn't available.
 *
 * Side effects:
 *	None.
 *
 *----------------------------------------------------------------------
 */

Tcl_Obj *
TclGetInstallScriptDir(void)
{
    Tcl_Encoding enc = Tcl_GetEncoding(NULL, TCL_CFGVAL_ENCODING);
    Tcl_DString ds;
    Tcl_Obj *dirObj;

    if (enc == NULL) {
	return NULL;
    }
    (void) Tcl_ExternalToUtfDString(enc, CFG_INSTALL_SCRDIR, TCL_INDEX_NONE,
	    &ds);
    Tcl_FreeEncoding(enc);
    dirObj = Tcl_NewStringObj(Tcl_DStringValue(&ds), Tcl_DStringLength(&ds));
    Tcl_DStringFree(&ds);
    return dirObj;
}
#endif

/*
 * Local Variables:
 * mode: c
 * c-basic-offset: 4
 * fill-column: 78
 * End:
 */
