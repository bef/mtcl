/*
 * encoding_encoding.c --
 *
 *	The table and escape encodings for the package tcl::encoding: the
 *	core's tclEncoding.c, compiled with BUILD_encoding, which leaves out
 *	everything that stays in the core. FreeEncoding, which escape
 *	encodings call for their sub-tables, is the core's, and so is opening
 *	the file: EncodingLoadFile repeats the rest of upstream's
 *	LoadEncodingFile, which reads the file's type and hands it to
 *	LoadTableEncoding or LoadEscapeEncoding.
 */

#include "encodingInt.h"
#include "../../../generic/tclEncoding.c"

static void
FreeEncoding(
    Tcl_Encoding encoding)
{
    encodingCorePtr->freeEncoding(encoding);
}

Tcl_Encoding
EncodingLoadFile(
    Tcl_Interp *interp,		/* Interp for error reporting, if not NULL. */
    const char *name,		/* The name of both the encoding file
				 * and the new encoding. */
    Tcl_Channel chan)		/* The file, open for reading with -encoding
				 * utf-8. Not closed here. */
{
    Tcl_Encoding encoding = NULL;
    int ch;

    while (1) {
	Tcl_DString ds;

	Tcl_DStringInit(&ds);
	Tcl_Gets(chan, &ds);
	ch = Tcl_DStringValue(&ds)[0];
	Tcl_DStringFree(&ds);
	if (ch != '#') {
	    break;
	}
    }

    switch (ch) {
    case 'S':
	encoding = LoadTableEncoding(name, ENCODING_SINGLEBYTE, chan);
	break;
    case 'D':
	encoding = LoadTableEncoding(name, ENCODING_DOUBLEBYTE, chan);
	break;
    case 'M':
	encoding = LoadTableEncoding(name, ENCODING_MULTIBYTE, chan);
	break;
    case 'E':
	encoding = LoadEscapeEncoding(name, chan);
	break;
    }
    if ((encoding == NULL) && (interp != NULL)) {
	Tcl_SetObjResult(interp, Tcl_ObjPrintf(
		"invalid encoding file \"%s\"", name));
	Tcl_SetErrorCode(interp, "TCL", "LOOKUP", "ENCODING", name, (char *)NULL);
    }
    return encoding;
}
