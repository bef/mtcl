/*
 * tclRegexpCore.c --
 *
 *	The core's part of regular expressions when the regex engine and its
 *	binding are the package tcl::regexp (TCL_MOD_REGEXP): included by
 *	tclRegexp.c in place of the implementation. The Tcl_RegExp* API
 *	calls the package through its table of functions (TclGetModuleHooks).
 *	The functions that compile a pattern load the package on first use
 *	when they have an interpreter; without one they work only once some
 *	interpreter has loaded it, and fail as on a bad pattern before. The
 *	functions that take a compiled Tcl_RegExp run after a compile, so the
 *	package is there. The package registers the "regexp" object type.
 *
 * Copyright © 2026 The Tcl Core Team.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

static const void *regexpHooks = NULL;

/*
 * Core functions a shared package cannot reach through a stubs table.
 */

static const TclRegexpCore regexpCore = {
    TclReToGlob, TclStringMatchObj, TclpGetCStackLimit
};

static void
RegexpHooksFound(
    const void *hooks)
{
    const TclRegexpHooks *hooksPtr = (const TclRegexpHooks *)hooks;

    if (hooksPtr->setCore != NULL) {
	hooksPtr->setCore(&regexpCore);
    }
}

static const TclModule regexpModule = {
    "tcl::regexp", "Regexp", &regexpHooks, RegexpHooksFound
};

/*
 * The table, loading the package if needed; with interp == NULL only if
 * some interpreter has loaded it.
 */

static inline const TclRegexpHooks *
RegexpGetHooks(
    Tcl_Interp *interp)
{
    return (const TclRegexpHooks *)TclGetModuleHooks(interp, &regexpModule);
}

/*
 * The table for a function that takes a compiled expression: only the
 * package makes those.
 */

static const TclRegexpHooks *
RegexpHooksForCompiled(void)
{
    const TclRegexpHooks *hooks = RegexpGetHooks(NULL);

    if (hooks == NULL) {
	Tcl_Panic("Tcl_RegExp used before the package tcl::regexp was loaded");
    }
    return hooks;
}

Tcl_RegExp
Tcl_RegExpCompile(
    Tcl_Interp *interp,
    const char *pattern)
{
    const TclRegexpHooks *hooks = RegexpGetHooks(interp);

    if (hooks == NULL) {
	return NULL;
    }
    return hooks->regExpCompile(interp, pattern);
}

int
Tcl_RegExpExec(
    Tcl_Interp *interp,
    Tcl_RegExp re,
    const char *text,
    const char *start)
{
    return RegexpHooksForCompiled()->regExpExec(interp, re, text, start);
}

void
Tcl_RegExpRange(
    Tcl_RegExp re,
    Tcl_Size index,
    const char **startPtr,
    const char **endPtr)
{
    RegexpHooksForCompiled()->regExpRange(re, index, startPtr, endPtr);
}

void
TclRegExpRangeUniChar(
    Tcl_RegExp re,
    Tcl_Size index,
    Tcl_Size *startPtr,
    Tcl_Size *endPtr)
{
    RegexpHooksForCompiled()->regExpRangeUniChar(re, index, startPtr,
	    endPtr);
}

int
Tcl_RegExpMatch(
    Tcl_Interp *interp,
    const char *text,
    const char *pattern)
{
    const TclRegexpHooks *hooks = RegexpGetHooks(interp);

    if (hooks == NULL) {
	return -1;
    }
    return hooks->regExpMatch(interp, text, pattern);
}

int
Tcl_RegExpExecObj(
    Tcl_Interp *interp,
    Tcl_RegExp re,
    Tcl_Obj *textObj,
    Tcl_Size offset,
    Tcl_Size nmatches,
    int flags)
{
    return RegexpHooksForCompiled()->regExpExecObj(interp, re, textObj,
	    offset, nmatches, flags);
}

int
TclRegExpExecObjEx(
    Tcl_Interp *interp,
    Tcl_RegExp re,
    Tcl_Obj *textObj,
    Tcl_Size start,
    Tcl_Size offset,
    Tcl_Size nmatches,
    int flags)
{
    return RegexpHooksForCompiled()->regExpExecObjEx(interp, re, textObj,
	    start, offset, nmatches, flags);
}

int
Tcl_RegExpMatchObj(
    Tcl_Interp *interp,
    Tcl_Obj *textObj,
    Tcl_Obj *patternObj)
{
    const TclRegexpHooks *hooks = RegexpGetHooks(interp);

    if (hooks == NULL) {
	return -1;
    }
    return hooks->regExpMatchObj(interp, textObj, patternObj);
}

void
Tcl_RegExpGetInfo(
    Tcl_RegExp regexp,
    Tcl_RegExpInfo *infoPtr)
{
    RegexpHooksForCompiled()->regExpGetInfo(regexp, infoPtr);
}

Tcl_RegExp
Tcl_GetRegExpFromObj(
    Tcl_Interp *interp,
    Tcl_Obj *objPtr,
    int flags)
{
    const TclRegexpHooks *hooks = RegexpGetHooks(interp);

    if (hooks == NULL) {
	return NULL;
    }
    return hooks->getRegExpFromObj(interp, objPtr, flags);
}

int
TclRegAbout(
    Tcl_Interp *interp,
    Tcl_RegExp re)
{
    return RegexpHooksForCompiled()->regAbout(interp, re);
}

void
TclRegError(
    Tcl_Interp *interp,
    const char *msg,
    int status)
{
    const TclRegexpHooks *hooks = RegexpGetHooks(interp);

    if (hooks != NULL) {
	hooks->regError(interp, msg, status);
    }
}

/*
 * Local Variables:
 * mode: c
 * c-basic-offset: 4
 * fill-column: 78
 * End:
 */
