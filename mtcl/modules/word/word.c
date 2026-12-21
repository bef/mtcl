/*
 * word.c --
 *
 *	tcl_wordBreakAfter, tcl_wordBreakBefore, tcl_endOfWord,
 *	tcl_startOfNextWord and tcl_startOfPreviousWord in C, with the
 *	results of tcl/library/word.tcl. The script matches five regular
 *	expressions built from ::tcl_wordchars (default \w, "letter") and
 *	::tcl_nonwordchars (default \W, "space"):
 *
 *	    after	letter space | space letter
 *	    before	^.*(letter space | space letter)
 *	    end		space* letter+ space
 *	    next	letter* space+ letter
 *	    previous	space* (letter+) space* $
 *
 *	With the default values, a letter is a character of Tcl's \w
 *	(Tcl_UniCharIsWordChar, as the regex engine's), and each command scans
 *	the string for what its expression finds, without compiling one: the
 *	scans below are what the expressions match, step by step. With any
 *	other value the same expressions are compiled and matched as the
 *	script does, on a new object that is freed again.
 */

#include "word.h"

#if TCL_UTF_MAX < 4
#   error "word.c needs characters of 32 bits (TCL_UTF_MAX 4)"
#endif

enum {
    AFTER, BEFORE, ENDOF, NEXT, PREVIOUS
};

static inline int
IsWord(
    int ch)
{
    return Tcl_UniCharIsWordChar(ch);
}

/*
 * The scans. u has n characters; start is an index as the script's
 * [regexp -start] clamps it (at least 0) or, for before and previous, as
 * [string range] takes it. Each returns what the script returns.
 */

static Tcl_Size
ScanAfter(
    const Tcl_UniChar *u,
    Tcl_Size n,
    Tcl_Size start)
{
    Tcl_Size i;

    for (i = (start < 0 ? 0 : start); i < n - 1; i++) {
	if (IsWord(u[i]) != IsWord(u[i + 1])) {
	    return i + 1;
	}
    }
    return -1;
}

static Tcl_Size
ScanBefore(
    const Tcl_UniChar *u,
    Tcl_Size n,
    Tcl_Size start)
{
    Tcl_Size j;

    /*
     * The last boundary in the characters 0 to start.
     */

    if (start < 0) {
	return -1;
    }
    for (j = (start < n ? start : n - 1); j >= 1; j--) {
	if (IsWord(u[j - 1]) != IsWord(u[j])) {
	    return j;
	}
    }
    return -1;
}

static Tcl_Size
ScanEnd(
    const Tcl_UniChar *u,
    Tcl_Size n,
    Tcl_Size start)
{
    Tcl_Size j = (start < 0 ? 0 : start);

    /*
     * Spaces, then letters, then a space: the position of that space. The
     * first start that gets this far gives the same result as the later
     * ones, so no match here means no match.
     */

    while (j < n && !IsWord(u[j])) {
	j++;
    }
    while (j < n && IsWord(u[j])) {
	j++;
    }
    return (j < n) ? j : -1;
}

static Tcl_Size
ScanNext(
    const Tcl_UniChar *u,
    Tcl_Size n,
    Tcl_Size start)
{
    Tcl_Size j = (start < 0 ? 0 : start);

    /*
     * Letters, then spaces, then a letter: the position of that letter.
     */

    while (j < n && IsWord(u[j])) {
	j++;
    }
    while (j < n && !IsWord(u[j])) {
	j++;
    }
    return (j < n) ? j : -1;
}

static Tcl_Size
ScanPrevious(
    const Tcl_UniChar *u,
    Tcl_Size n,
    Tcl_Size start)
{
    Tcl_Size i;

    /*
     * Of the characters before start, without the one at start, the start of
     * the last run of letters, if only spaces follow it.
     */

    if (start <= 0) {
	return -1;
    }
    i = (start < n ? start : n) - 1;
    while (i >= 0 && !IsWord(u[i])) {
	i--;
    }
    if (i < 0) {
	return -1;
    }
    while (i >= 0 && IsWord(u[i])) {
	i--;
    }
    return i + 1;
}

/*
 * Expression --
 *	The expression of kind for the given letter and space, as
 *	UpdateWordBreakREs builds it. Returns a new object, with a reference
 *	for the caller.
 */

static Tcl_Obj *
Expression(
    int kind,
    const char *letter,
    const char *space)
{
    Tcl_Obj *objPtr;

    switch (kind) {
    case AFTER:
	objPtr = Tcl_ObjPrintf("%s%s|%s%s", letter, space, space, letter);
	break;
    case BEFORE:
	objPtr = Tcl_ObjPrintf("^.*(%s%s|%s%s)", letter, space, space, letter);
	break;
    case ENDOF:
	objPtr = Tcl_ObjPrintf("%s*%s+%s", space, letter, space);
	break;
    case NEXT:
	objPtr = Tcl_ObjPrintf("%s*%s+%s", letter, space, letter);
	break;
    default:
	objPtr = Tcl_ObjPrintf("%s*(%s+)%s*$", space, letter, space);
	break;
    }
    Tcl_IncrRefCount(objPtr);
    return objPtr;
}

/*
 * Match --
 *	What the script does with other word characters: matches the
 *	expression of kind and returns, in *resultPtr, what the script
 *	returns. The expression's object is freed on every path.
 */

static int
Match(
    Tcl_Interp *interp,
    int kind,
    const char *letter,
    const char *space,
    Tcl_Obj *strObj,
    Tcl_Size n,
    Tcl_Size start,
    Tcl_Size *resultPtr)
{
    Tcl_Obj *patObj = Expression(kind, letter, space);
    Tcl_Obj *textObj = strObj, *rangeObj = NULL;
    Tcl_RegExp re;
    Tcl_RegExpInfo info;
    Tcl_Size offset = 0;
    int found, code = TCL_ERROR;

    *resultPtr = -1;
    if (kind == BEFORE || kind == PREVIOUS) {
	/*
	 * The script matches [string range $str 0 $start] (for previous
	 * without the character at start) and leaves out start < 0 (before)
	 * or start <= 0 (previous).
	 */

	if (kind == BEFORE) {
	    if (start < 0) {
		code = TCL_OK;
		goto done;
	    }
	    offset = start;
	} else {
	    if (start <= 0) {
		code = TCL_OK;
		goto done;
	    }
	    offset = (start < n ? start : n) - 1;
	}
	rangeObj = Tcl_GetRange(strObj, 0, offset);
	Tcl_IncrRefCount(rangeObj);
	textObj = rangeObj;
	offset = 0;
    } else {
	offset = (start < 0) ? 0 : (start > n ? n : start);
    }
    re = Tcl_GetRegExpFromObj(interp, patObj, TCL_REG_ADVANCED);
    if (re == NULL) {
	goto done;
    }
    found = Tcl_RegExpExecObj(interp, re, textObj, offset,
	    (kind == PREVIOUS) ? 2 : 1, 0);
    if (found < 0) {
	goto done;
    }
    code = TCL_OK;
    if (found > 0) {
	Tcl_RegExpGetInfo(re, &info);
	if (kind == PREVIOUS) {
	    *resultPtr = (info.matches[1].start >= 0) ? info.matches[1].start
		    : -1;
	} else {
	    *resultPtr = offset + info.matches[0].end - 1;
	}
    }

  done:
    if (rangeObj != NULL) {
	Tcl_DecrRefCount(rangeObj);
    }
    Tcl_DecrRefCount(patObj);
    return code;
}

/*
 * WordCmd --
 *	The command of kind: str start. With the default word characters,
 *	the scan; else the expression.
 */

static int
WordCmd(
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv,
    int kind)
{
    Tcl_Obj *letterObj, *spaceObj;
    const char *letter = "\\w", *space = "\\W";
    Tcl_Size n, start, result;

    if (objc != 3) {
	Tcl_WrongNumArgs(interp, 1, objv, "str start");
	return TCL_ERROR;
    }
    n = Tcl_GetCharLength(objv[1]);

    /*
     * The start is an index like those of [regexp -start], where "end" is
     * the length (after, end and next), and of [string range] (before and
     * previous), where it is the last character.
     */

    if (Tcl_GetIntForIndex(interp, objv[2],
	    (kind == BEFORE || kind == PREVIOUS) ? n - 1 : n, &start)
	    != TCL_OK) {
	Tcl_Size len;

	/*
	 * The script compares the start with 0 as an expression, where the
	 * empty string is less than 0 (word.test word-1.9).
	 */

	(void) Tcl_GetStringFromObj(objv[2], &len);
	if (len != 0) {
	    return TCL_ERROR;
	}
	Tcl_ResetResult(interp);
	start = -1;
    }

    letterObj = Tcl_GetVar2Ex(interp, "tcl_wordchars", NULL, TCL_GLOBAL_ONLY);
    spaceObj = Tcl_GetVar2Ex(interp, "tcl_nonwordchars", NULL,
	    TCL_GLOBAL_ONLY);
    if (letterObj != NULL) {
	letter = Tcl_GetString(letterObj);
    }
    if (spaceObj != NULL) {
	space = Tcl_GetString(spaceObj);
    }
    if (strcmp(letter, "\\w") != 0 || strcmp(space, "\\W") != 0) {
	if (Match(interp, kind, letter, space, objv[1], n, start, &result)
		!= TCL_OK) {
	    return TCL_ERROR;
	}
    } else {
	const Tcl_UniChar *u = Tcl_GetUnicodeFromObj(objv[1], &n);

	switch (kind) {
	case AFTER:
	    result = ScanAfter(u, n, start);
	    break;
	case BEFORE:
	    result = ScanBefore(u, n, start);
	    break;
	case ENDOF:
	    result = ScanEnd(u, n, start);
	    break;
	case NEXT:
	    result = ScanNext(u, n, start);
	    break;
	default:
	    result = ScanPrevious(u, n, start);
	    break;
	}
    }
    Tcl_SetObjResult(interp, Tcl_NewWideIntObj(result));
    return TCL_OK;
}

int
WordBreakAfterCmd(
    TCL_UNUSED(void *),
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    return WordCmd(interp, objc, objv, AFTER);
}

int
WordBreakBeforeCmd(
    TCL_UNUSED(void *),
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    return WordCmd(interp, objc, objv, BEFORE);
}

int
EndOfWordCmd(
    TCL_UNUSED(void *),
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    return WordCmd(interp, objc, objv, ENDOF);
}

int
StartOfNextWordCmd(
    TCL_UNUSED(void *),
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    return WordCmd(interp, objc, objv, NEXT);
}

int
StartOfPreviousWordCmd(
    TCL_UNUSED(void *),
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const *objv)
{
    return WordCmd(interp, objc, objv, PREVIOUS);
}
