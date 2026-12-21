/*
 * fileutil.c --
 *
 *	readFile, writeFile and foreachLine in C, with the results, messages
 *	and error codes of tcl/library/readfile.tcl, writefile.tcl and
 *	foreachline.tcl. Like the scripts, they open, read, write and close
 *	files only through the interpreter's own commands, called by name
 *	(open, read, puts, close; foreachLine reads its lines from the channel
 *	that [open] returned), so that they can do no more than a script can
 *	in the same interpreter: in a safe one, they fail through [open].
 */

#include "tclInt.h"

/*
 * Call --
 *	Evaluates the command cmd with the arguments objv (at most 3). With
 *	TCL_EVAL_GLOBAL, cmd is looked up in the global namespace, as the
 *	scripts' procs (in ::) look it up; else in the current frame, for a
 *	command that uses a variable of the caller.
 */

static int
Call(
    Tcl_Interp *interp,
    int flags,
    const char *cmd,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    Tcl_Obj *v[4];
    Tcl_Size i;
    int code;

    v[0] = Tcl_NewStringObj(cmd, TCL_AUTO_LENGTH);
    for (i = 0; i < objc; i++) {
	v[i + 1] = objv[i];
    }
    for (i = 0; i <= objc; i++) {
	Tcl_IncrRefCount(v[i]);
    }
    code = Tcl_EvalObjv(interp, objc + 1, v, flags);
    for (i = 0; i <= objc; i++) {
	Tcl_DecrRefCount(v[i]);
    }
    return code;
}

/*
 * FileName --
 *	A name, never a command pipeline: "|x" is the file ./|x. Returns the
 *	name with a reference for the caller.
 */

static Tcl_Obj *
FileName(
    Tcl_Obj *nameObj)
{
    if (Tcl_GetString(nameObj)[0] == '|') {
	nameObj = Tcl_ObjPrintf("./%s", Tcl_GetString(nameObj));
    }
    Tcl_IncrRefCount(nameObj);
    return nameObj;
}

/*
 * Open --
 *	[open <name> <access>] with FileName's rule; the channel name, with
 *	a reference for the caller, or NULL with the error in interp.
 */

static Tcl_Obj *
Open(
    Tcl_Interp *interp,
    Tcl_Obj *nameObj,
    const char *access)
{
    Tcl_Obj *args[2];
    int code;

    args[0] = FileName(nameObj);
    args[1] = Tcl_NewStringObj(access, TCL_AUTO_LENGTH);
    Tcl_IncrRefCount(args[1]);
    code = Call(interp, TCL_EVAL_GLOBAL, "open", 2, args);
    Tcl_DecrRefCount(args[0]);
    Tcl_DecrRefCount(args[1]);
    if (code != TCL_OK) {
	return NULL;
    }
    nameObj = Tcl_GetObjResult(interp);
    Tcl_IncrRefCount(nameObj);
    return nameObj;
}

/*
 * Close --
 *	[close <channel>] after a step that ended with code, as a script's
 *	[try ... finally {close $f}]: an error from close replaces the step's
 *	result, else the step's result and code stay. Releases chanObj.
 */

static int
Close(
    Tcl_Interp *interp,
    Tcl_Obj *chanObj,
    int code)
{
    Tcl_InterpState state = Tcl_SaveInterpState(interp, code);

    code = Call(interp, TCL_EVAL_GLOBAL, "close", 1, &chanObj);
    Tcl_DecrRefCount(chanObj);
    if (code != TCL_OK) {
	Tcl_DiscardInterpState(state);
	return code;
    }
    return Tcl_RestoreInterpState(interp, state);
}

/*
 * GetMode --
 *	The mode argument, binary or text or a prefix of one, with the
 *	message and error code of the scripts' [tcl::prefix match].
 */

static int
GetMode(
    Tcl_Interp *interp,
    Tcl_Obj *modeObj,
    int *binaryPtr)
{
    static const char *const modes[] = {"binary", "text", NULL};
    int index;

    if (Tcl_GetIndexFromObj(interp, modeObj, modes, "mode", 0,
	    &index) != TCL_OK) {
	Tcl_SetErrorCode(interp, "TCL", "LOOKUP", "MODE",
		Tcl_GetString(modeObj), (char *)NULL);
	return TCL_ERROR;
    }
    *binaryPtr = (index == 0);
    return TCL_OK;
}

/*
 * readFile filename ?mode?
 */

static int
ReadFileObjCmd(
    TCL_UNUSED(void *),
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    Tcl_Obj *chanObj;
    int binary = 0, code;

    if (objc != 2 && objc != 3) {
	Tcl_WrongNumArgs(interp, 1, objv, "filename ?mode?");
	return TCL_ERROR;
    }
    if (objc == 3 && GetMode(interp, objv[2], &binary) != TCL_OK) {
	return TCL_ERROR;
    }
    chanObj = Open(interp, objv[1], binary ? "rb" : "r");
    if (chanObj == NULL) {
	return TCL_ERROR;
    }
    code = Call(interp, TCL_EVAL_GLOBAL, "read", 1, &chanObj);
    return Close(interp, chanObj, code);
}

/*
 * writeFile filename ?mode? data
 */

static int
WriteFileObjCmd(
    TCL_UNUSED(void *),
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    Tcl_Obj *chanObj, *args[3];
    int binary = 0, code;

    if (objc != 3 && objc != 4) {
	Tcl_WrongNumArgs(interp, 1, objv, "filename ?mode? data");
	return TCL_ERROR;
    }
    if (objc == 4 && GetMode(interp, objv[2], &binary) != TCL_OK) {
	return TCL_ERROR;
    }
    chanObj = Open(interp, objv[1], binary ? "wb" : "w");
    if (chanObj == NULL) {
	return TCL_ERROR;
    }
    args[0] = Tcl_NewStringObj("-nonewline", TCL_AUTO_LENGTH);
    args[1] = chanObj;
    args[2] = objv[objc - 1];
    code = Call(interp, TCL_EVAL_GLOBAL, "puts", 3, args);
    if (code == TCL_OK) {
	Tcl_ResetResult(interp);
    }
    return Close(interp, chanObj, code);
}

/*
 * foreachLine varName filename body
 *
 * NRE-enabled, so that the body may yield. The body runs in the caller's
 * frame (the script's [uplevel 1]); each line goes into the caller's
 * variable, at the end of the file the empty string, as the script's
 * [gets] does. break, continue and other codes from the body act as in the
 * script's while loop; return passes up unchanged, which returns from the
 * caller as the script's [dict incr opt -level] does. The channel is closed
 * on every exit of the loop; a coroutine deleted while the body is
 * suspended leaves it open until the interpreter goes, as it leaves the
 * script's channel open (its [try ... finally] does not run either; test
 * fileutil-3.13).
 */

typedef struct {
    Tcl_Obj *varNameObj;
    Tcl_Obj *chanObj;
    Tcl_Obj *bodyObj;
} ForeachLine;

static Tcl_NRPostProc ForeachLineBody;

static int
ForeachLineEnd(
    Tcl_Interp *interp,
    ForeachLine *flPtr,
    int code)
{
    if (code == TCL_OK) {
	Tcl_ResetResult(interp);
    }
    code = Close(interp, flPtr->chanObj, code);
    Tcl_DecrRefCount(flPtr->varNameObj);
    Tcl_DecrRefCount(flPtr->bodyObj);
    Tcl_Free(flPtr);
    return code;
}

/*
 * SetLine --
 *	Sets the caller's variable to the line. An error names the variable
 *	"line", as the script's, which sets it through [upvar 1 $varName
 *	line].
 */

static int
SetLine(
    Tcl_Interp *interp,
    Tcl_Obj *varNameObj,
    Tcl_Obj *lineObj)
{
    Tcl_Obj *prefixObj;
    const char *msg, *prefix;
    Tcl_Size len;

    if (Tcl_ObjSetVar2(interp, varNameObj, NULL, lineObj,
	    TCL_LEAVE_ERR_MSG) != NULL) {
	return TCL_OK;
    }
    prefixObj = Tcl_ObjPrintf("can't set \"%s\": ",
	    Tcl_GetString(varNameObj));
    prefix = Tcl_GetStringFromObj(prefixObj, &len);
    msg = Tcl_GetString(Tcl_GetObjResult(interp));
    if (strncmp(msg, prefix, len) == 0) {
	Tcl_SetObjResult(interp, Tcl_ObjPrintf("can't set \"line\": %s",
		msg + len));
    }
    Tcl_BounceRefCount(prefixObj);
    return TCL_ERROR;
}

/*
 * ForeachLineNext --
 *	The script's [gets $f line] and the loop: reads the next line into
 *	the caller's variable (at the end of the file, the empty string),
 *	then runs the body, or ends.
 */

static int
ForeachLineNext(
    Tcl_Interp *interp,
    ForeachLine *flPtr)
{
    Tcl_Channel chan;
    Tcl_Obj *lineObj;
    Tcl_Size length;
    int mode;

    chan = Tcl_GetChannel(interp, Tcl_GetString(flPtr->chanObj), &mode);
    if (chan == NULL) {
	return ForeachLineEnd(interp, flPtr, TCL_ERROR);
    }
    lineObj = Tcl_NewObj();
    Tcl_IncrRefCount(lineObj);
    length = Tcl_GetsObj(chan, lineObj);
    if (length < 0 && !Tcl_Eof(chan) && !Tcl_InputBlocked(chan)) {
	Tcl_DecrRefCount(lineObj);
	Tcl_SetObjResult(interp, Tcl_ObjPrintf("error reading \"%s\": %s",
		Tcl_GetString(flPtr->chanObj), Tcl_PosixError(interp)));
	return ForeachLineEnd(interp, flPtr, TCL_ERROR);
    }
    if (SetLine(interp, flPtr->varNameObj, lineObj) != TCL_OK) {
	Tcl_DecrRefCount(lineObj);
	return ForeachLineEnd(interp, flPtr, TCL_ERROR);
    }
    Tcl_DecrRefCount(lineObj);
    if (length < 0) {
	return ForeachLineEnd(interp, flPtr, TCL_OK);
    }
    Tcl_NRAddCallback(interp, ForeachLineBody, flPtr, NULL, NULL, NULL);
    return Tcl_NREvalObj(interp, flPtr->bodyObj, 0);
}

static int
ForeachLineBody(
    void *data[],
    Tcl_Interp *interp,
    int result)
{
    ForeachLine *flPtr = (ForeachLine *)data[0];

    switch (result) {
    case TCL_OK:
    case TCL_CONTINUE:
	return ForeachLineNext(interp, flPtr);
    case TCL_BREAK:
	return ForeachLineEnd(interp, flPtr, TCL_OK);
    case TCL_ERROR:
	Tcl_AppendObjToErrorInfo(interp, Tcl_ObjPrintf(
		"\n    (\"foreachLine\" body line %d)",
		Tcl_GetErrorLine(interp)));
	return ForeachLineEnd(interp, flPtr, TCL_ERROR);
    default:
	return ForeachLineEnd(interp, flPtr, result);
    }
}

static int
ForeachLineNRObjCmd(
    TCL_UNUSED(void *),
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    ForeachLine *flPtr;
    Tcl_Obj *chanObj;

    if (objc != 4) {
	Tcl_WrongNumArgs(interp, 1, objv, "varName filename body");
	return TCL_ERROR;
    }
    chanObj = Open(interp, objv[2], "r");
    if (chanObj == NULL) {
	return TCL_ERROR;
    }
    flPtr = (ForeachLine *)Tcl_Alloc(sizeof(ForeachLine));
    flPtr->varNameObj = objv[1];
    flPtr->chanObj = chanObj;
    flPtr->bodyObj = objv[3];
    Tcl_IncrRefCount(flPtr->varNameObj);
    Tcl_IncrRefCount(flPtr->bodyObj);
    return ForeachLineNext(interp, flPtr);
}

static int
ForeachLineObjCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    return Tcl_NRCallObjProc2(interp, ForeachLineNRObjCmd, clientData,
	    objc, objv);
}

/*
 * The package's commands, in the order of the core's (tclFileutilCore.c).
 */

MODULE_SCOPE const TclModuleCommand fileutilCommands[];
const TclModuleCommand fileutilCommands[] = {
    {"::foreachLine",	ForeachLineObjCmd,	ForeachLineNRObjCmd},
    {"::readFile",	ReadFileObjCmd,		NULL},
    {"::writeFile",	WriteFileObjCmd,	NULL},
    {NULL, NULL, NULL}
};
