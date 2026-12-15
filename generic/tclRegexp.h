/*
 * tclRegexp.h --
 *
 *	This file contains definitions used internally by Henry Spencer's
 *	regular expression code.
 *
 * Copyright © 1998 by Sun Microsystems, Inc.
 * Copyright © 1998-1999 by Scriptics Corporation.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

#ifndef _TCLREGEXP
#define _TCLREGEXP

#include "regex.h"

/*
 * The TclRegexp structure encapsulates a compiled regex_t, the flags that
 * were used to compile it, and an array of pointers that are used to indicate
 * subexpressions after a call to Tcl_RegExpExec. Note that the string and
 * objPtr are mutually exclusive. These values are needed by Tcl_RegExpRange
 * in order to return pointers into the original string.
 */

typedef struct TclRegexp {
    int flags;			/* Regexp compile flags. */
    regex_t re;			/* Compiled re, includes number of
				 * subexpressions. */
    const char *string;		/* Last string passed to Tcl_RegExpExec. */
    Tcl_Obj *objPtr;		/* Last object passed to Tcl_RegExpExecObj. */
    Tcl_Obj *globObjPtr;	/* Glob pattern rep of RE or NULL if none. */
    regmatch_t *matches;	/* Array of indices into the Tcl_UniChar
				 * representation of the last string matched
				 * with this regexp to indicate the location
				 * of subexpressions. */
    rm_detail_t details;	/* Detailed information on match (currently
				 * used only for REG_EXPECT). */
    Tcl_Size refCount;		/* Count of number of references to this
				 * compiled regexp. */
} TclRegexp;

MODULE_SCOPE int	TclRegExpExecObjEx(Tcl_Interp *interp, Tcl_RegExp re,
			    Tcl_Obj *textObj, Tcl_Size start, Tcl_Size offset,
			    Tcl_Size nmatches, int flags);

/*
 * TclRegExpHold --
 *
 *	Tcl_GetRegExpFromObj returns the compiled expression without a
 *	reference: converting the pattern to another type and the cache
 *	dropping it free it. A command that runs scripts (traces, callbacks)
 *	or converts values while it uses the expression calls this right after
 *	Tcl_GetRegExpFromObj succeeded on patternObj: it returns a new object
 *	of its own, with a reference, whose internal representation holds the
 *	expression. Tcl_DecrRefCount on that object releases it. The object
 *	is only a holder; nothing else may use it.
 */

static inline Tcl_Obj *
TclRegExpHold(
    Tcl_Obj *patternObj)	/* Has just been converted by
				 * Tcl_GetRegExpFromObj. */
{
    Tcl_Obj *holdPtr;

    TclNewObj(holdPtr);
    patternObj->typePtr->dupIntRepProc(patternObj, holdPtr);
    Tcl_IncrRefCount(holdPtr);
    return holdPtr;
}

#endif /* _TCLREGEXP */

/*
 * Local Variables:
 * mode: c
 * c-basic-offset: 4
 * fill-column: 78
 * End:
 */
