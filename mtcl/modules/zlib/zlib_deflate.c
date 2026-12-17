/*
 * zlib_deflate.c --
 *
 *	zlib's deflate.c for the package tcl::zlib. A static module uses the same
 *	zlib as the core: the bundled one (TCL_WITH_INTERNAL_ZLIB, from
 *	configure), whose deflate half the core leaves to this package, or the
 *	system's, which the core links in whole (then this file is empty). The
 *	shared library always carries the bundled zlib.
 */

#if defined(TCL_WITH_INTERNAL_ZLIB) || defined(USE_TCL_STUBS)
#include "../../../compat/zlib/deflate.c"
#else
typedef int ZlibModEmptyFile;	/* ISO C wants something in a file. */
#endif
