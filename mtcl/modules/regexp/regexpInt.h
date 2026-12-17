/*
 * regexpInt.h --
 *
 *	Declarations shared by the files of the package tcl::regexp. Each
 *	wrapper (regexp_*.c) includes it before the core file it compiles:
 *	the core keeps the names of the Tcl_RegExp* functions (as forwarders
 *	to this package, tclRegexpCore.c), so the package's copies are
 *	renamed.
 */

#ifndef REGEXP_INT_H
#define REGEXP_INT_H

#ifdef USE_TCL_STUBS
#   include "regexpStubs.h"
#else
#   include "tclInt.h"
#endif

#undef Tcl_RegExpCompile
#define Tcl_RegExpCompile	RegexpCompile
#undef Tcl_RegExpExec
#define Tcl_RegExpExec		RegexpExec
#undef Tcl_RegExpMatch
#define Tcl_RegExpMatch		RegexpMatch
#undef Tcl_RegExpRange
#define Tcl_RegExpRange		RegexpRange
#undef Tcl_GetRegExpFromObj
#define Tcl_GetRegExpFromObj	RegexpGetFromObj
#undef Tcl_RegExpExecObj
#define Tcl_RegExpExecObj	RegexpExecObj
#undef Tcl_RegExpGetInfo
#define Tcl_RegExpGetInfo	RegexpGetInfo
#undef Tcl_RegExpMatchObj
#define Tcl_RegExpMatchObj	RegexpMatchObj
#undef TclRegExpExecObjEx
#define TclRegExpExecObjEx	RegexpExecObjEx
#undef TclRegAbout
#define TclRegAbout		RegexpAbout
#undef TclRegExpRangeUniChar
#define TclRegExpRangeUniChar	RegexpRangeUniChar
#undef TclRegError
#define TclRegError		RegexpError

MODULE_SCOPE Tcl_RegExp	RegexpCompile(Tcl_Interp *interp,
			    const char *pattern);
MODULE_SCOPE int	RegexpExec(Tcl_Interp *interp, Tcl_RegExp re,
			    const char *text, const char *start);
MODULE_SCOPE int	RegexpMatch(Tcl_Interp *interp, const char *text,
			    const char *pattern);
MODULE_SCOPE void	RegexpRange(Tcl_RegExp re, Tcl_Size index,
			    const char **startPtr, const char **endPtr);
MODULE_SCOPE Tcl_RegExp	RegexpGetFromObj(Tcl_Interp *interp,
			    Tcl_Obj *objPtr, int flags);
MODULE_SCOPE int	RegexpExecObj(Tcl_Interp *interp, Tcl_RegExp re,
			    Tcl_Obj *textObj, Tcl_Size offset,
			    Tcl_Size nmatches, int flags);
MODULE_SCOPE void	RegexpGetInfo(Tcl_RegExp regexp,
			    Tcl_RegExpInfo *infoPtr);
MODULE_SCOPE int	RegexpMatchObj(Tcl_Interp *interp, Tcl_Obj *textObj,
			    Tcl_Obj *patternObj);
MODULE_SCOPE int	RegexpExecObjEx(Tcl_Interp *interp, Tcl_RegExp re,
			    Tcl_Obj *textObj, Tcl_Size start, Tcl_Size offset,
			    Tcl_Size nmatches, int flags);
MODULE_SCOPE int	RegexpAbout(Tcl_Interp *interp, Tcl_RegExp re);
MODULE_SCOPE void	RegexpRangeUniChar(Tcl_RegExp re, Tcl_Size index,
			    Tcl_Size *startPtr, Tcl_Size *endPtr);
MODULE_SCOPE void	RegexpError(Tcl_Interp *interp, const char *msg,
			    int status);

#endif /* REGEXP_INT_H */
