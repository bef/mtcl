/*
 * tclLibIndex.c --
 *
 *	The autoload index of the script library as a table in C
 *	(TCL_LIB_AUTOINDEX, set by mtcl/tools/build.sh for init = minimal).
 *	The minimal init.tcl asks it, name by name, in place of reading the
 *	library's tclIndex into auto_index, so that auto_index only ever holds
 *	the entries of library files that were loaded. The table is
 *	tclLibIndex.h, generated from library/tclIndex.
 *
 *	    ::tcl::LibAutoIndex lookup <name>
 *		The auto_index entries of the file that defines <name>: a flat
 *		list of name and script for every name of that file, the script
 *		being [list ::tcl::Pkg::source [file join $tcl_library <file>]],
 *		as library/tclIndex gives it. Empty when <name> is not in the
 *		table or its file is not in $tcl_library.
 *	    ::tcl::LibAutoIndex names <pattern>
 *		The names that match <pattern> ([string match]) and whose file
 *		is in $tcl_library.
 *
 *	A safe interpreter gets empty results: it reads tclIndex through its
 *	own source command. The command keeps no state.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

#include "tclInt.h"

#ifdef TCL_LIB_AUTOINDEX
#include "tclLibIndex.h"

#define LIB_INDEX_SIZE	(sizeof(tclLibIndex) / sizeof(tclLibIndex[0]))
#define ENTRY_NAME(i)	(tclLibIndexNames + tclLibIndex[i].name)
#define ENTRY_FILE(i)	(tclLibIndexFiles + tclLibIndex[i].file)

static Tcl_ObjCmdProc2 LibAutoIndexObjCmd;

/*
 *----------------------------------------------------------------------
 *
 * LibFilePath --
 *
 *	The path of a library file, [file join $tcl_library <file>], when
 *	the file exists, with a reference count of 1 held by the caller.
 *
 * Results:
 *	The path, or NULL when tcl_library is unset or the file is absent.
 *
 *----------------------------------------------------------------------
 */

static Tcl_Obj *
LibFilePath(
    Tcl_Obj *libObj,		/* Value of tcl_library, or NULL. */
    const char *file)		/* File name in the library. */
{
    Tcl_Obj *fileObj, *pathObj;

    if (libObj == NULL) {
	return NULL;
    }
    fileObj = Tcl_NewStringObj(file, -1);
    Tcl_IncrRefCount(fileObj);
    pathObj = Tcl_FSJoinToPath(libObj, 1, &fileObj);
    Tcl_IncrRefCount(pathObj);
    Tcl_DecrRefCount(fileObj);
    if (Tcl_FSAccess(pathObj, F_OK) != 0) {
	Tcl_DecrRefCount(pathObj);
	return NULL;
    }
    return pathObj;
}

/*
 *----------------------------------------------------------------------
 *
 * LibAutoIndexObjCmd --
 *
 *	The command ::tcl::LibAutoIndex (see the top of the file).
 *
 * Results:
 *	A standard Tcl result.
 *
 *----------------------------------------------------------------------
 */

static int
LibAutoIndexObjCmd(
    TCL_UNUSED(void *),
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    static const char *const options[] = {"lookup", "names", NULL};
    enum { OPT_LOOKUP, OPT_NAMES };
    int index;
    size_t i;
    const char *arg;
    unsigned file, lastFile = 0;
    Tcl_Obj *libObj, *pathObj, *scriptObj, *resultObj;
    int lastOk = -1;

    if (objc != 3) {
	Tcl_WrongNumArgs(interp, 1, objv, "subcommand arg");
	return TCL_ERROR;
    }
    if (Tcl_GetIndexFromObj(interp, objv[1], options, "subcommand", 0,
	    &index) != TCL_OK) {
	return TCL_ERROR;
    }
    if (Tcl_IsSafe(interp)) {
	return TCL_OK;
    }
    arg = TclGetString(objv[2]);
    libObj = Tcl_GetVar2Ex(interp, "tcl_library", NULL, TCL_GLOBAL_ONLY);
    resultObj = Tcl_NewListObj(0, NULL);

    if (index == OPT_LOOKUP) {
	for (i = 0; i < LIB_INDEX_SIZE; i++) {
	    if (strcmp(ENTRY_NAME(i), arg) == 0) {
		break;
	    }
	}
	if (i == LIB_INDEX_SIZE) {
	    goto done;
	}
	file = tclLibIndex[i].file;
	pathObj = LibFilePath(libObj, ENTRY_FILE(i));
	if (pathObj == NULL) {
	    goto done;
	}
	scriptObj = Tcl_NewListObj(0, NULL);
	Tcl_ListObjAppendElement(NULL, scriptObj,
		Tcl_NewStringObj("::tcl::Pkg::source", -1));
	Tcl_ListObjAppendElement(NULL, scriptObj, pathObj);
	Tcl_DecrRefCount(pathObj);
	for (i = 0; i < LIB_INDEX_SIZE; i++) {
	    if (tclLibIndex[i].file == file) {
		Tcl_ListObjAppendElement(NULL, resultObj,
			Tcl_NewStringObj(ENTRY_NAME(i), -1));
		Tcl_ListObjAppendElement(NULL, resultObj, scriptObj);
	    }
	}
    } else {
	for (i = 0; i < LIB_INDEX_SIZE; i++) {
	    if (!Tcl_StringMatch(ENTRY_NAME(i), arg)) {
		continue;
	    }
	    file = tclLibIndex[i].file;
	    if (lastOk < 0 || file != lastFile) {
		pathObj = LibFilePath(libObj, ENTRY_FILE(i));
		lastOk = (pathObj != NULL);
		if (pathObj != NULL) {
		    Tcl_DecrRefCount(pathObj);
		}
		lastFile = file;
	    }
	    if (lastOk) {
		Tcl_ListObjAppendElement(NULL, resultObj,
			Tcl_NewStringObj(ENTRY_NAME(i), -1));
	    }
	}
    }
  done:
    Tcl_SetObjResult(interp, resultObj);
    return TCL_OK;
}

/*
 *----------------------------------------------------------------------
 *
 * TclLibIndexInit --
 *
 *	Creates ::tcl::LibAutoIndex in an interpreter (called by
 *	TclInterpInit).
 *
 * Results:
 *	None.
 *
 *----------------------------------------------------------------------
 */

void
TclLibIndexInit(
    Tcl_Interp *interp)
{
    Tcl_CreateObjCommand2(interp, "::tcl::LibAutoIndex", LibAutoIndexObjCmd,
	    NULL, NULL);
}

#endif /* TCL_LIB_AUTOINDEX */
