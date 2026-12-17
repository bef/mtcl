/*
 * encodingInt.h --
 *
 *	Declarations shared by the files of the package tcl::encoding. The
 *	wrapper (encoding_encoding.c) includes it before the core file it
 *	compiles: the statics of the core that the table and escape
 *	encodings use are the core's, reached through the table the core
 *	hands over (encodingCorePtr, see encodingInit.c), in the static and
 *	the shared build.
 */

#ifndef ENCODING_INT_H
#define ENCODING_INT_H

#ifdef USE_TCL_STUBS
#   include "encodingStubs.h"
#else
#   include "tclInt.h"
#endif

/* The core's statics (TclEncodingCore); FreeEncoding is in the wrapper. */
MODULE_SCOPE const TclEncodingCore *encodingCorePtr;
#define encodingsInitialized	(*encodingCorePtr->initializedPtr)
#define Iso88591ToUtfProc	(encodingCorePtr->iso88591ToUtf)

/* The function the core calls with an open encoding file. */
MODULE_SCOPE Tcl_Encoding EncodingLoadFile(Tcl_Interp *interp,
			    const char *name, Tcl_Channel chan);

#endif /* ENCODING_INT_H */
