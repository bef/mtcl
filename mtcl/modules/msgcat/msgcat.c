/*
 * msgcat.c --
 *
 *	The msgcat package (1.7.2) in C, a slim module of mtcl. It
 *	follows tcl/library/msgcat/msgcat.tcl procedure by procedure and keeps
 *	its behaviour, error messages included, with these differences:
 *
 *	- No regular expressions: locale names are checked and converted by
 *	  small parsers (UnsafeLocale, ConvertLocale).
 *	- mcutil getsystemlocale does not read the Windows registry.
 *
 *	The catalogue stays in the namespace variable ::msgcat::Msgs, a dict
 *	"namespace locale src -> translation", because clock.tcl reads it
 *	directly. The rest of the state (locale preferences, loaded locales,
 *	package configuration, the locale of the catalogue file being loaded)
 *	is kept per interpreter in C.
 *
 * Copyright © 2010-2018 Harald Oehlmann (msgcat.tcl, which this follows).
 * Copyright © 1998-2000 Ajuba Solutions.
 * Copyright © 1998 Mark Harrison.
 *
 * See the file "license.terms" for information on usage and redistribution
 * of this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

#include <stdlib.h>
#include "tclslim.h"

#define MSGCAT_VERSION "1.7.2"
#define MSGS_VAR "::msgcat::Msgs"

typedef struct {
    Tcl_Obj *loclist;		/* Locales to search, most preferred first. */
    Tcl_Obj *loadedLocales;	/* Locales whose catalogues were loaded. */
    Tcl_Obj *packageConfig;	/* dict: option -> namespace -> value. */
    Tcl_Obj *fileLocale;	/* Locale of the .msg file being sourced, or
				 * NULL outside of one. */
    Tcl_Namespace *nsPtr;	/* ::msgcat */
} McData;

/*
 *----------------------------------------------------------------------
 * Small helpers for objects, lists and dicts.
 *----------------------------------------------------------------------
 */

static void
SetSlot(
    Tcl_Obj **slot,
    Tcl_Obj *value)		/* May be NULL. */
{
    if (value != NULL) {
	Tcl_IncrRefCount(value);
    }
    if (*slot != NULL) {
	Tcl_DecrRefCount(*slot);
    }
    *slot = value;
}

static Tcl_Obj *
Str(
    const char *s)
{
    return Tcl_NewStringObj(s, -1);
}

static int
StrEq(
    Tcl_Obj *a,
    const char *b)
{
    return strcmp(Tcl_GetString(a), b) == 0;
}

/* [string tolower] */
static Tcl_Obj *
ToLower(
    Tcl_Obj *objPtr)
{
    Tcl_Size len;
    const char *s = Tcl_GetStringFromObj(objPtr, &len);
    Tcl_Obj *resultPtr = Tcl_NewStringObj(s, len);

    len = Tcl_UtfToLower(Tcl_GetString(resultPtr));
    Tcl_SetObjLength(resultPtr, len);
    return resultPtr;
}

static Tcl_Size
ListLength(
    Tcl_Obj *listPtr)
{
    Tcl_Size n = 0;

    if (Tcl_ListObjLength(NULL, listPtr, &n) != TCL_OK) {
	return 0;
    }
    return n;
}

static Tcl_Obj *
ListIndex(
    Tcl_Obj *listPtr,
    Tcl_Size i)			/* Out of range gives the empty string. */
{
    Tcl_Obj *elemPtr = NULL;

    if (Tcl_ListObjIndex(NULL, listPtr, i, &elemPtr) != TCL_OK
	    || elemPtr == NULL) {
	return Tcl_NewObj();
    }
    return elemPtr;
}

/* ListEqualString: same length and the elements are equal as strings. */
static int
ListEqualString(
    Tcl_Obj *list1,
    Tcl_Obj *list2)
{
    Tcl_Size n1, n2, i, l1, l2;
    const char *s1, *s2;

    if (Tcl_ListObjLength(NULL, list1, &n1) != TCL_OK
	    || Tcl_ListObjLength(NULL, list2, &n2) != TCL_OK || n1 != n2) {
	return 0;
    }
    for (i = 0; i < n1; i++) {
	s1 = Tcl_GetStringFromObj(ListIndex(list1, i), &l1);
	s2 = Tcl_GetStringFromObj(ListIndex(list2, i), &l2);
	if (l1 != l2 || memcmp(s1, s2, l1) != 0) {
	    return 0;
	}
    }
    return 1;
}

/* ListComplement: the elements of list2 that are not in list1. */
static Tcl_Obj *
ListComplement(
    Tcl_Obj *list1,
    Tcl_Obj *list2)
{
    Tcl_Obj *outPtr = Tcl_NewListObj(0, NULL);
    Tcl_Size n, i;

    n = ListLength(list2);
    for (i = 0; i < n; i++) {
	Tcl_Obj *itemPtr = ListIndex(list2, i);

	if (!Tclslim_ListContains(list1, itemPtr)) {
	    Tcl_ListObjAppendElement(NULL, outPtr, itemPtr);
	}
    }
    return outPtr;
}

/* dict get d k1 k2 ..., NULL when a key is missing or d is no dict. */
static Tcl_Obj *
DictGet(
    Tcl_Obj *dictPtr,
    Tcl_Size keyc,
    Tcl_Obj *const keyv[])
{
    Tcl_Size i;

    for (i = 0; i < keyc && dictPtr != NULL; i++) {
	Tcl_Obj *valuePtr = NULL;

	if (Tcl_DictObjGet(NULL, dictPtr, keyv[i], &valuePtr) != TCL_OK) {
	    return NULL;
	}
	dictPtr = valuePtr;
    }
    return dictPtr;
}

static Tcl_Obj *
DictGet2(
    Tcl_Obj *dictPtr,
    Tcl_Obj *k1,
    Tcl_Obj *k2)
{
    Tcl_Obj *keys[2];

    keys[0] = k1;
    keys[1] = k2;
    return DictGet(dictPtr, 2, keys);
}

/* The keys of a dict as a new list (a snapshot). */
static Tcl_Obj *
DictKeys(
    Tcl_Obj *dictPtr)		/* May be NULL. */
{
    Tcl_Obj *listPtr = Tcl_NewListObj(0, NULL);
    Tcl_DictSearch search;
    Tcl_Obj *keyPtr;
    int done;

    if (dictPtr == NULL || Tcl_DictObjFirst(NULL, dictPtr, &search, &keyPtr,
	    NULL, &done) != TCL_OK) {
	return listPtr;
    }
    for (; !done; Tcl_DictObjNext(&search, &keyPtr, NULL, &done)) {
	Tcl_ListObjAppendElement(NULL, listPtr, keyPtr);
    }
    Tcl_DictObjDone(&search);
    return listPtr;
}

/*
 * The package configuration: dict set/unset on a private copy when the
 * current one is shared (e.g. while a snapshot of it is iterated).
 */

static Tcl_Obj *
ConfigForWrite(
    McData *d)
{
    if (Tcl_IsShared(d->packageConfig)) {
	SetSlot(&d->packageConfig, Tcl_DuplicateObj(d->packageConfig));
    }
    return d->packageConfig;
}

static Tcl_Obj *
ConfigGet(
    McData *d,
    const char *option,
    Tcl_Obj *ns)
{
    Tcl_Obj *opt = Str(option), *valuePtr;

    Tcl_IncrRefCount(opt);
    valuePtr = DictGet2(d->packageConfig, opt, ns);
    Tcl_DecrRefCount(opt);
    return valuePtr;
}

static void
ConfigSet(
    McData *d,
    const char *option,
    Tcl_Obj *ns,
    Tcl_Obj *value)
{
    Tcl_Obj *keys[2];

    keys[0] = Str(option);
    keys[1] = ns;
    Tcl_IncrRefCount(keys[0]);
    Tcl_DictObjPutKeyList(NULL, ConfigForWrite(d), 2, keys, value);
    Tcl_DecrRefCount(keys[0]);
}

static void
ConfigUnset(
    McData *d,
    Tcl_Obj *option,
    Tcl_Obj *ns)
{
    Tcl_Obj *keys[2];

    keys[0] = option;
    keys[1] = ns;
    Tcl_DictObjRemoveKeyList(NULL, ConfigForWrite(d), 2, keys);
}

/*
 * The catalogue, ::msgcat::Msgs. MsgsGet may return NULL (variable unset);
 * MsgsForWrite returns an unshared dict that is the variable's value.
 */

static Tcl_Obj *
MsgsGet(
    Tcl_Interp *interp)
{
    return Tcl_GetVar2Ex(interp, MSGS_VAR, NULL, TCL_GLOBAL_ONLY);
}

static Tcl_Obj *
MsgsForWrite(
    Tcl_Interp *interp)
{
    Tcl_Obj *msgs = MsgsGet(interp);

    if (msgs == NULL || Tcl_IsShared(msgs)) {
	msgs = (msgs == NULL) ? Tcl_NewDictObj() : Tcl_DuplicateObj(msgs);
	msgs = Tcl_SetVar2Ex(interp, MSGS_VAR, NULL, msgs, TCL_GLOBAL_ONLY);
    }
    return msgs;
}

static int
MsgsExists(
    Tcl_Interp *interp,
    Tcl_Obj *ns,
    Tcl_Obj *loc,
    Tcl_Obj *src,
    Tcl_Obj **valuePtr)		/* If not NULL, receives the value. */
{
    Tcl_Obj *keys[3], *v;

    keys[0] = ns;
    keys[1] = loc;
    keys[2] = src;
    v = DictGet(MsgsGet(interp), 3, keys);
    if (valuePtr != NULL) {
	*valuePtr = v;
    }
    return v != NULL;
}

static int
MsgsSet(
    Tcl_Interp *interp,
    Tcl_Obj *ns,
    Tcl_Obj *loc,
    Tcl_Obj *src,
    Tcl_Obj *dest)
{
    Tcl_Obj *msgs = MsgsForWrite(interp), *keys[3];

    if (msgs == NULL) {
	return TCL_ERROR;
    }
    keys[0] = ns;
    keys[1] = loc;
    keys[2] = src;
    return Tcl_DictObjPutKeyList(interp, msgs, 3, keys, dest);
}

/* Remove the locales of Msgs(ns) that are not in keep. */
static void
MsgsPrune(
    Tcl_Interp *interp,
    Tcl_Obj *ns,
    Tcl_Obj *keep)
{
    Tcl_Obj *msgs = MsgsGet(interp), *locales, *keys[2];
    Tcl_Size i, n;

    if (msgs == NULL || DictGet(msgs, 1, &ns) == NULL) {
	return;
    }
    locales = DictKeys(DictGet(msgs, 1, &ns));
    Tcl_IncrRefCount(locales);
    n = ListLength(locales);
    for (i = 0; i < n; i++) {
	keys[0] = ns;
	keys[1] = ListIndex(locales, i);
	if (!Tclslim_ListContains(keep, keys[1])) {
	    msgs = MsgsForWrite(interp);
	    if (msgs != NULL) {
		Tcl_DictObjRemoveKeyList(NULL, msgs, 2, keys);
	    }
	}
    }
    Tcl_DecrRefCount(locales);
}

/*
 *----------------------------------------------------------------------
 * Locale names (msgcat.tcl: UnsafeLocale, mcutil::ConvertLocale,
 * mcutil::getpreferences), without regular expressions.
 *----------------------------------------------------------------------
 */

/*
 * UnsafeLocale: 1 if the lowercased locale could leave the catalogue
 * directory as a file name: it starts with / \ or ~, starts with letters
 * a-z followed by a colon, or has ".." at its start or after / or \.
 */
static int
UnsafeLocale(
    Tcl_Obj *locale)
{
    Tcl_Obj *lower = ToLower(locale);
    const char *s, *p;
    int unsafe = 0;

    Tcl_IncrRefCount(lower);
    s = Tcl_GetString(lower);
    if (*s == '/' || *s == '\\' || *s == '~') {
	unsafe = 1;
    } else {
	for (p = s; *p >= 'a' && *p <= 'z'; p++) {
	    /* letters */
	}
	if (p > s && *p == ':') {
	    unsafe = 1;
	}
    }
    for (p = s; !unsafe && *p != '\0'; p++) {
	if (p[0] == '.' && p[1] == '.'
		&& (p == s || p[-1] == '/' || p[-1] == '\\')) {
	    unsafe = 1;
	}
    }
    Tcl_DecrRefCount(lower);
    return unsafe;
}

static int
BadLocaleError(
    Tcl_Interp *interp,
    Tcl_Obj *locale)		/* Already lowercase. */
{
    Tcl_Obj *code = Tcl_NewListObj(0, NULL);

    Tcl_ListObjAppendElement(NULL, code, Str("MSGCAT"));
    Tcl_ListObjAppendElement(NULL, code, Str("badLocale"));
    Tcl_ListObjAppendElement(NULL, code, locale);
    return Tclslim_Error(interp, Tcl_ObjPrintf("locale \"%s\" not valid",
	    Tcl_GetString(locale)), code);
}

/*
 * ConvertLocale: language[_territory][.codeset][@modifier] ->
 * language[_territory][_modifier]. The language must not be empty and
 * contains none of "_.@"; the territory none of ".@"; the codeset no "@".
 */
static int
ConvertLocale(
    Tcl_Interp *interp,
    Tcl_Obj *value,
    Tcl_Obj **resultPtr)
{
    Tcl_Size len;
    const char *s = Tcl_GetStringFromObj(value, &len), *end = s + len;
    const char *lang = s, *terr = NULL, *mod = NULL;
    Tcl_Size langLen, terrLen = 0, modLen = 0;
    Tcl_Obj *resPtr;

    while (s < end && *s != '_' && *s != '.' && *s != '@') {
	s++;
    }
    langLen = s - lang;
    if (langLen == 0) {
	if (interp != NULL) {
	    Tcl_SetObjResult(interp, Tcl_ObjPrintf(
		    "invalid locale '%s': empty language part",
		    Tcl_GetString(value)));
	}
	return TCL_ERROR;
    }
    if (s < end && *s == '_') {
	terr = ++s;
	while (s < end && *s != '.' && *s != '@') {
	    s++;
	}
	terrLen = s - terr;
    }
    if (s < end && *s == '.') {
	while (s < end && *s != '@') {
	    s++;
	}
    }
    if (s < end && *s == '@') {
	mod = ++s;
	modLen = end - mod;
    }
    resPtr = Tcl_NewStringObj(lang, langLen);
    if (terrLen > 0) {
	Tcl_AppendToObj(resPtr, "_", 1);
	Tcl_AppendToObj(resPtr, terr, terrLen);
    }
    if (modLen > 0) {
	Tcl_AppendToObj(resPtr, "_", 1);
	Tcl_AppendToObj(resPtr, mod, modLen);
    }
    *resultPtr = resPtr;
    return TCL_OK;
}

/*
 * GetPreferences: "de_ch_spec" -> {de_ch_spec de_ch de {}}. The locale is
 * lowercased; several "_" count as one separator.
 */
static int
GetPreferences(
    Tcl_Interp *interp,
    Tcl_Obj *localeIn,
    Tcl_Obj **resultPtr)
{
    Tcl_Obj *locale = ToLower(localeIn), *result, *el, *parts;
    Tcl_Size i, n, elLen;
    int code = TCL_OK;

    Tcl_IncrRefCount(locale);
    if (UnsafeLocale(locale)) {
	code = BadLocaleError(interp, locale);
	Tcl_DecrRefCount(locale);
	return code;
    }
    result = Tcl_NewListObj(0, NULL);
    Tcl_ListObjAppendElement(NULL, result, Tcl_NewObj());
    el = Tcl_NewObj();
    Tcl_IncrRefCount(el);
    parts = Tcl_NewListObj(0, NULL);
    Tcl_IncrRefCount(parts);
    {
	/* [split $locale _]; an empty string gives an empty list */
	const char *s = Tcl_GetString(locale), *start = s;

	for (; *start != '\0'; s++) {
	    if (*s == '_' || *s == '\0') {
		Tcl_ListObjAppendElement(NULL, parts,
			Tcl_NewStringObj(start, s - start));
		if (*s == '\0') {
		    break;
		}
		start = s + 1;
	    }
	}
    }
    n = ListLength(parts);
    for (i = 0; i < n; i++) {
	Tcl_Obj *e = ListIndex(parts, i);
	Tcl_Obj *next;
	const char *es;

	Tcl_GetStringFromObj(el, &elLen);
	if (elLen == 0) {
	    next = Tcl_DuplicateObj(e);
	} else {
	    next = Tcl_DuplicateObj(el);
	    Tcl_AppendToObj(next, "_", 1);
	    Tcl_AppendObjToObj(next, e);
	}
	SetSlot(&el, next);
	es = Tcl_GetStringFromObj(el, &elLen);
	if (elLen == 0 || es[elLen - 1] != '_') {
	    Tcl_ListObjReplace(NULL, result, 0, 0, 1, &el);
	}
    }
    Tcl_DecrRefCount(parts);
    Tcl_DecrRefCount(el);
    Tcl_DecrRefCount(locale);
    *resultPtr = result;
    return code;
}

/*
 *----------------------------------------------------------------------
 * Package namespaces and callbacks.
 *----------------------------------------------------------------------
 */

/*
 * PackageNamespaceGet: the namespace of the caller, which for a C command
 * is the current namespace. Inside TclOO the class's (or the object's)
 * namespace qualifiers are used, as in msgcat.tcl.
 */
static Tcl_Obj *
PackageNamespaceGet(
    Tcl_Interp *interp)
{
    Tcl_Namespace *cur = Tcl_GetCurrentNamespace(interp);
    Tcl_Obj *ns = Str(cur->fullName), *which;
    Tcl_InterpState state;

    if (strncmp(cur->fullName, "::oo::", 6) != 0) {
	return ns;
    }
    state = Tcl_SaveInterpState(interp, TCL_OK);
    if (Tcl_EvalEx(interp, "namespace which -command self", -1, 0) == TCL_OK) {
	const char *script = NULL;

	which = Tcl_GetObjResult(interp);
	if (StrEq(which, "::oo::define::self")) {
	    script = "namespace qualifiers [self]";
	} else if (StrEq(which, "::oo::Helpers::self")) {
	    script = "if {[info object class [self]] eq {::oo::object}} {"
		    "namespace qualifiers [self]} else {"
		    "namespace qualifiers [info object class [self]]}";
	}
	if (script != NULL && Tcl_EvalEx(interp, script, -1, 0) == TCL_OK) {
	    ns = Tcl_DuplicateObj(Tcl_GetObjResult(interp));
	}
    }
    Tcl_RestoreInterpState(interp, state);
    return ns;
}

/* [namespace exists ns], relative to ::msgcat as in msgcat.tcl. */
static int
NamespaceExists(
    Tcl_Interp *interp,
    McData *d,
    Tcl_Obj *ns)
{
    return Tcl_FindNamespace(interp, Tcl_GetString(ns), d->nsPtr, 0) != NULL;
}

/* [namespace parent ns], relative to ::msgcat. */
static int
NamespaceParent(
    Tcl_Interp *interp,
    McData *d,
    Tcl_Obj *ns,
    Tcl_Obj **parentPtr)
{
    Tcl_Namespace *nsPtr = Tcl_FindNamespace(interp, Tcl_GetString(ns),
	    d->nsPtr, 0);

    if (nsPtr == NULL) {
	/* as TclGetNamespaceFromObj words it */
	const char *name = Tcl_GetString(ns);

	Tcl_SetObjResult(interp, Tcl_ObjPrintf(
		"namespace \"%s\" not found%s", name,
		(name[0] == ':' && name[1] == ':') ? "" : " in \"::msgcat\""));
	Tcl_SetErrorCode(interp, "TCL", "LOOKUP", "NAMESPACE",
		name, (char *) NULL);
	return TCL_ERROR;
    }
    *parentPtr = (nsPtr->parentPtr == NULL) ? Tcl_NewObj()
	    : Str(nsPtr->parentPtr->fullName);
    return TCL_OK;
}

static Tcl_Obj *
PackagePreferences(
    McData *d,
    Tcl_Obj *ns)
{
    Tcl_Obj *v = ConfigGet(d, "loclist", ns);

    return (v != NULL) ? v : d->loclist;
}

static Tcl_Obj *
PackageLocales(
    McData *d,
    Tcl_Obj *ns)
{
    Tcl_Obj *v = ConfigGet(d, "loadedlocales", ns);

    return (v != NULL) ? v : d->loadedLocales;
}

/*
 * BgError: report the error in the interpreter as msgcat.tcl does, with
 * [after idle [concat [::interp bgerror ""] [list $err $derr]]]: the
 * handler is the one set when the error happens, not when the event loop
 * runs it (Tcl_BackgroundException would take the later one).
 */
static void
BgError(
    Tcl_Interp *interp,
    int code)
{
    Tcl_Obj *opts = Tcl_GetReturnOptions(interp, code);
    Tcl_Obj *err = Tcl_GetObjResult(interp), *handler, *objv[3];

    Tcl_IncrRefCount(opts);
    Tcl_IncrRefCount(err);
    if (Tcl_EvalEx(interp, "::interp bgerror {}", -1, TCL_EVAL_GLOBAL)
	    == TCL_OK) {
	handler = Tcl_DuplicateObj(Tcl_GetObjResult(interp));
	Tcl_ListObjAppendElement(NULL, handler, err);
	Tcl_ListObjAppendElement(NULL, handler, opts);
	objv[0] = Str("::after");
	objv[1] = Str("idle");
	objv[2] = handler;
	Tcl_IncrRefCount(objv[0]);
	Tcl_IncrRefCount(objv[1]);
	Tcl_IncrRefCount(objv[2]);
	Tcl_EvalObjv(interp, 3, objv, TCL_EVAL_GLOBAL);
	Tcl_DecrRefCount(objv[0]);
	Tcl_DecrRefCount(objv[1]);
	Tcl_DecrRefCount(objv[2]);
    }
    Tcl_DecrRefCount(err);
    Tcl_DecrRefCount(opts);
    Tcl_ResetResult(interp);
}

/*
 * Invoke: call the callback "index" (loadcmd, changecmd, unknowncmd) of
 * the package ns, or of every package when ns is NULL, with the elements
 * of arglist as arguments. Returns 0 if no callback is configured, 1 if
 * one is configured empty, 2 if one ran, 3 if one failed (reported as a
 * background error), or -1 when failError is set and the callback failed
 * (its error is left in the interpreter). With failError, *resultPtr gets
 * the result (a new reference) when a callback ran.
 */
static int
Invoke(
    Tcl_Interp *interp,
    McData *d,
    const char *index,
    Tcl_Obj *arglist,
    Tcl_Obj *ns,
    Tcl_Obj **resultPtr,
    int failError)
{
    Tcl_Obj *packages, *opt = Str(index);
    Tcl_Size i, n, argc;
    Tcl_Obj **argv;
    int ret = 0;

    Tcl_IncrRefCount(opt);
    if (ns == NULL) {
	packages = DictKeys(DictGet(d->packageConfig, 1, &opt));
    } else {
	packages = Tcl_NewListObj(1, &ns);
    }
    Tcl_IncrRefCount(packages);
    Tcl_IncrRefCount(arglist);
    n = ListLength(packages);
    for (i = 0; i < n; i++) {
	Tcl_Obj *pkg = ListIndex(packages, i), *cmd;
	int code;

	cmd = DictGet2(d->packageConfig, opt, pkg);
	if (cmd == NULL || !NamespaceExists(interp, d, pkg)) {
	    continue;
	}
	if (Tcl_GetCharLength(cmd) == 0) {
	    if (ret == 0) {
		ret = 1;
	    }
	    continue;
	}
	Tcl_IncrRefCount(cmd);
	Tcl_IncrRefCount(pkg);
	Tcl_ListObjGetElements(NULL, arglist, &argc, &argv);
	code = Tclslim_EvalInNamespace(interp, pkg, cmd, argc, argv);
	Tcl_DecrRefCount(pkg);
	Tcl_DecrRefCount(cmd);
	if (failError) {
	    if (code != TCL_OK) {
		ret = -1;
		break;
	    }
	    if (resultPtr != NULL) {
		SetSlot(resultPtr, Tcl_GetObjResult(interp));
	    }
	    ret = 2;
	} else if (code == TCL_ERROR) {
	    BgError(interp, code);
	    ret = 3;
	} else if (code == TCL_OK && ret < 2) {
	    ret = 2;
	}
	if (ret != -1) {
	    Tcl_ResetResult(interp);
	}
    }
    Tcl_DecrRefCount(arglist);
    Tcl_DecrRefCount(packages);
    Tcl_DecrRefCount(opt);
    return ret;
}

/* [file exists path] / [file normalize path] through the interpreter's
 * own [file] command, so a safe interpreter's restrictions apply. */
static int
FileCmd(
    Tcl_Interp *interp,
    const char *sub,
    Tcl_Obj *path,
    Tcl_Obj **resultPtr)
{
    Tcl_Obj *objv[3];
    int code;

    objv[0] = Str("::file");
    objv[1] = Str(sub);
    objv[2] = path;
    Tcl_IncrRefCount(objv[0]);
    Tcl_IncrRefCount(objv[1]);
    Tcl_IncrRefCount(path);
    code = Tcl_EvalObjv(interp, 3, objv, TCL_EVAL_GLOBAL);
    Tcl_DecrRefCount(objv[0]);
    Tcl_DecrRefCount(objv[1]);
    Tcl_DecrRefCount(path);
    if (code == TCL_OK) {
	*resultPtr = Tcl_GetObjResult(interp);
	Tcl_IncrRefCount(*resultPtr);
	Tcl_ResetResult(interp);
    }
    return code;
}

/*
 * Load: run the package's loadcmd for the locales and, unless callbackOnly,
 * source <mcfolder>/<locale>.msg (ROOT.msg for the empty locale) in the
 * package namespace for each locale that has a file. Returns the number of
 * files sourced, or -1 with an error in the interpreter.
 */
static int
Load(
    Tcl_Interp *interp,
    McData *d,
    Tcl_Obj *ns,
    Tcl_Obj *locales,
    int callbackOnly)
{
    Tcl_Obj *langdir, *nested = NULL;
    Tcl_Size i, n;
    int count = 0;

    n = ListLength(locales);
    if (n == 0) {
	return 0;
    }
    Tcl_IncrRefCount(ns);
    Tcl_IncrRefCount(locales);
    Invoke(interp, d, "loadcmd", locales, ns, NULL, 0);
    langdir = ConfigGet(d, "mcfolder", ns);
    if (callbackOnly || langdir == NULL) {
	goto done;
    }
    Tcl_IncrRefCount(langdir);
    if (d->fileLocale != NULL) {
	nested = d->fileLocale;
	Tcl_IncrRefCount(nested);
    }
    for (i = 0; i < n; i++) {
	Tcl_Obj *p = ListIndex(locales, i), *file, *exists = NULL, *cmd;
	const char *ps, *tail;
	int yes = 0, code;

	if (Tcl_GetCharLength(p) == 0) {
	    p = Str("ROOT");
	} else if (UnsafeLocale(p)) {
	    continue;
	}
	Tcl_IncrRefCount(p);
	file = Tcl_ObjPrintf("%s.msg", Tcl_GetString(p));
	file = Tcl_FSJoinToPath(langdir, 1, &file);
	Tcl_IncrRefCount(file);
	if (FileCmd(interp, "exists", file, &exists) != TCL_OK) {
	    Tcl_DecrRefCount(file);
	    Tcl_DecrRefCount(p);
	    count = -1;
	    break;
	}
	Tcl_GetBooleanFromObj(NULL, exists, &yes);
	Tcl_DecrRefCount(exists);
	if (yes) {
	    count++;
	    /* [file tail [file rootname $langfile]], lowercased */
	    ps = Tcl_GetString(p);
	    tail = strrchr(ps, '/');
	    SetSlot(&d->fileLocale, ToLower(Str(tail ? tail + 1 : ps)));
	    if (StrEq(d->fileLocale, "root")) {
		SetSlot(&d->fileLocale, Tcl_NewObj());
	    }
	    cmd = Tcl_NewListObj(0, NULL);
	    Tcl_ListObjAppendElement(NULL, cmd, Str("::source"));
	    Tcl_ListObjAppendElement(NULL, cmd, Str("-encoding"));
	    Tcl_ListObjAppendElement(NULL, cmd, Str("utf-8"));
	    Tcl_ListObjAppendElement(NULL, cmd, file);
	    Tcl_IncrRefCount(cmd);
	    code = Tclslim_EvalInNamespace(interp, ns, cmd, 0, NULL);
	    Tcl_DecrRefCount(cmd);
	    if (code != TCL_OK) {
		Tcl_DecrRefCount(file);
		Tcl_DecrRefCount(p);
		count = -1;
		break;
	    }
	    Tcl_ResetResult(interp);
	    SetSlot(&d->fileLocale, NULL);
	}
	Tcl_DecrRefCount(file);
	Tcl_DecrRefCount(p);
    }
    if (count >= 0 && nested != NULL) {
	SetSlot(&d->fileLocale, nested);
    }
    if (nested != NULL) {
	Tcl_DecrRefCount(nested);
    }
    Tcl_DecrRefCount(langdir);
  done:
    Tcl_DecrRefCount(locales);
    Tcl_DecrRefCount(ns);
    return count;
}

static int
CompareStrings(
    const void *a,
    const void *b)
{
    return strcmp(Tcl_GetString(*(Tcl_Obj *const *) a),
	    Tcl_GetString(*(Tcl_Obj *const *) b));
}

/* LoadAll: load the locales not loaded yet for every package that has a
 * loadcmd or mcfolder and no package locale of its own. */
static int
LoadAll(
    Tcl_Interp *interp,
    McData *d,
    Tcl_Obj *localesIn)
{
    Tcl_Obj *locales, *all, **elems, *opt;
    Tcl_Size i, n;
    int code = TCL_OK;

    if (ListLength(localesIn) == 0) {
	return TCL_OK;
    }
    locales = ListComplement(d->loadedLocales, localesIn);
    Tcl_IncrRefCount(locales);
    if (ListLength(locales) == 0) {
	Tcl_DecrRefCount(locales);
	return TCL_OK;
    }
    if (Tcl_IsShared(d->loadedLocales)) {
	SetSlot(&d->loadedLocales, Tcl_DuplicateObj(d->loadedLocales));
    }
    Tcl_ListObjAppendList(NULL, d->loadedLocales, locales);

    /* lsort -unique [concat [dict keys loadcmd] [dict keys mcfolder]] */
    opt = Str("loadcmd");
    Tcl_IncrRefCount(opt);
    all = DictKeys(DictGet(d->packageConfig, 1, &opt));
    Tcl_IncrRefCount(all);
    Tcl_DecrRefCount(opt);
    opt = Str("mcfolder");
    Tcl_IncrRefCount(opt);
    Tcl_ListObjAppendList(NULL, all,
	    DictKeys(DictGet(d->packageConfig, 1, &opt)));
    Tcl_DecrRefCount(opt);
    Tcl_ListObjGetElements(NULL, all, &n, &elems);
    if (n > 1) {
	qsort(elems, n, sizeof(Tcl_Obj *), CompareStrings);
    }
    for (i = 0; i < n; i++) {
	Tcl_Obj *pkg = ListIndex(all, i);

	if (i > 0 && strcmp(Tcl_GetString(pkg),
		Tcl_GetString(ListIndex(all, i - 1))) == 0) {
	    continue;
	}
	if (ConfigGet(d, "loclist", pkg) == NULL
		&& Load(interp, d, pkg, locales, 0) < 0) {
	    code = TCL_ERROR;
	    break;
	}
    }
    Tcl_DecrRefCount(all);
    Tcl_DecrRefCount(locales);
    return code;
}

/* DefaultUnknown: [format src {*}args], or src without args. */
static int
DefaultUnknown(
    Tcl_Interp *interp,
    Tcl_Obj *src,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    Tcl_Obj *resultPtr;

    if (objc == 0) {
	Tcl_SetObjResult(interp, src);
	return TCL_OK;
    }
    resultPtr = Tcl_NewObj();
    Tcl_IncrRefCount(src);
    if (Tcl_AppendFormatToObj(interp, resultPtr, Tcl_GetString(src),
	    objc, objv) != TCL_OK) {
	Tcl_DecrRefCount(src);
	Tcl_DecrRefCount(resultPtr);
	return TCL_ERROR;
    }
    Tcl_DecrRefCount(src);
    Tcl_SetObjResult(interp, resultPtr);
    return TCL_OK;
}

/*
 *----------------------------------------------------------------------
 * Commands.
 *----------------------------------------------------------------------
 */

#define MC_CMD(name) \
    static int name(void *clientData, Tcl_Interp *interp, \
	    Tcl_Size objc, Tcl_Obj *const objv[])

static int
PlainError(
    Tcl_Interp *interp,
    Tcl_Obj *msg)
{
    return Tclslim_Error(interp, msg, NULL);
}

/* "wrong # args: should be \"<first n words> rest\"", errorcode NONE, as
 * msgcat.tcl builds them with [lrange [info level 0] ...]. */
static int
WrongArgsPlain(
    Tcl_Interp *interp,
    Tcl_Size n,
    Tcl_Obj *const objv[],
    const char *rest)
{
    Tcl_Obj *words = Tcl_NewListObj(n, objv), *msg;

    Tcl_IncrRefCount(words);
    msg = Tcl_ObjPrintf("wrong # args: should be \"%s%s%s\"",
	    Tcl_GetString(words), rest ? " " : "", rest ? rest : "");
    Tcl_DecrRefCount(words);
    return PlainError(interp, msg);
}

/* mcn ns src ?arg ...? */
static int
Mcn(
    Tcl_Interp *interp,
    McData *d,
    Tcl_Obj *ns,
    Tcl_Obj *src,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    Tcl_Obj *loclist = PackagePreferences(d, ns), *nscur, *value, *args;
    Tcl_Obj *result = NULL;
    Tcl_Size i, n;
    int code = TCL_OK, ret;

    Tcl_IncrRefCount(loclist);
    nscur = ns;
    Tcl_IncrRefCount(nscur);
    n = ListLength(loclist);
    while (Tcl_GetCharLength(nscur) > 0) {
	Tcl_Obj *parent;

	for (i = 0; i < n; i++) {
	    if (MsgsExists(interp, nscur, ListIndex(loclist, i), src, &value)) {
		Tcl_IncrRefCount(value);
		code = DefaultUnknown(interp, value, objc, objv);
		Tcl_DecrRefCount(value);
		goto done;
	    }
	}
	if (NamespaceParent(interp, d, nscur, &parent) != TCL_OK) {
	    code = TCL_ERROR;
	    goto done;
	}
	SetSlot(&nscur, parent);
    }

    /* Not found: the package's unknowncmd, mcunknown or DefaultUnknown,
     * each with "locale src ?arg ...?". */
    args = Tcl_NewListObj(0, NULL);
    Tcl_IncrRefCount(args);
    Tcl_ListObjAppendElement(NULL, args, ListIndex(loclist, 0));
    Tcl_ListObjAppendElement(NULL, args, src);
    for (i = 0; i < objc; i++) {
	Tcl_ListObjAppendElement(NULL, args, objv[i]);
    }
    ret = Invoke(interp, d, "unknowncmd", args, ns, &result, 1);
    if (ret == -1) {
	code = TCL_ERROR;
    } else if (ret == 0) {
	/* Call ::msgcat::mcunknown by name, in the caller's frame, so an
	 * application's own mcunknown sees the same level as in msgcat.tcl. */
	Tcl_Size argc;
	Tcl_Obj **argv, *cmd = Tcl_NewListObj(0, NULL);

	Tcl_ListObjAppendElement(NULL, cmd, Str("::msgcat::mcunknown"));
	Tcl_ListObjAppendList(NULL, cmd, args);
	Tcl_IncrRefCount(cmd);
	Tcl_ListObjGetElements(NULL, cmd, &argc, &argv);
	code = Tcl_EvalObjv(interp, argc, argv, 0);
	Tcl_DecrRefCount(cmd);
    } else if (ret == 1) {
	code = DefaultUnknown(interp, src, objc, objv);
    } else {
	Tcl_SetObjResult(interp, result ? result : Tcl_NewObj());
    }
    if (result != NULL) {
	Tcl_DecrRefCount(result);
    }
    Tcl_DecrRefCount(args);
  done:
    Tcl_DecrRefCount(nscur);
    Tcl_DecrRefCount(loclist);
    return code;
}

MC_CMD(McCmd)
{
    McData *d = (McData *) clientData;
    Tcl_Obj *ns;
    int code;

    if (objc < 2) {
	Tcl_SetObjResult(interp,
		Str("wrong # args: should be \"mcn ns src ?arg ...?\""));
	Tcl_SetErrorCode(interp, "TCL", "WRONGARGS", (char *) NULL);
	return TCL_ERROR;
    }
    ns = PackageNamespaceGet(interp);
    Tcl_IncrRefCount(ns);
    code = Mcn(interp, d, ns, objv[1], objc - 2, objv + 2);
    Tcl_DecrRefCount(ns);
    return code;
}

MC_CMD(McnCmd)
{
    McData *d = (McData *) clientData;

    if (objc < 3) {
	Tcl_WrongNumArgs(interp, 1, objv, "ns src ?arg ...?");
	return TCL_ERROR;
    }
    return Mcn(interp, d, objv[1], objv[2], objc - 3, objv + 3);
}

MC_CMD(McexistsCmd)
{
    McData *d = (McData *) clientData;
    Tcl_Obj *ns = NULL, *src, *loclist;
    Tcl_Size i = 1, n;
    int exactNs = 0, exactLoc = 0, found = 0;

    while (objc - i != 1) {
	const char *opt = (i < objc) ? Tcl_GetString(objv[i]) : "";

	if (i < objc) {
	    i++;
	}
	if (strcmp(opt, "-exactnamespace") == 0) {
	    exactNs = 1;
	} else if (strcmp(opt, "-exactlocale") == 0) {
	    exactLoc = 1;
	} else if (strcmp(opt, "-namespace") == 0) {
	    if (objc - i < 2) {
		return PlainError(interp,
			Str("Argument missing for switch \"-namespace\""));
	    }
	    ns = objv[i++];
	} else if (opt[0] == '-') {
	    return PlainError(interp,
		    Tcl_ObjPrintf("unknown option \"%s\"", opt));
	} else {
	    return PlainError(interp, Tcl_ObjPrintf("wrong # args: should be"
		    " \"%s ?-exactnamespace? ?-exactlocale? ?-namespace ns?"
		    " src\"", Tcl_GetString(objv[0])));
	}
    }
    src = objv[i];
    ns = (ns == NULL) ? PackageNamespaceGet(interp) : ns;
    Tcl_IncrRefCount(ns);
    loclist = PackagePreferences(d, ns);
    Tcl_IncrRefCount(loclist);
    n = exactLoc ? (ListLength(loclist) > 0 ? 1 : 0) : ListLength(loclist);
    while (Tcl_GetCharLength(ns) > 0) {
	Tcl_Obj *parent;

	for (i = 0; i < n; i++) {
	    if (MsgsExists(interp, ns, ListIndex(loclist, i), src, NULL)) {
		found = 1;
		goto done;
	    }
	}
	if (exactNs) {
	    goto done;
	}
	if (NamespaceParent(interp, d, ns, &parent) != TCL_OK) {
	    Tcl_DecrRefCount(loclist);
	    Tcl_DecrRefCount(ns);
	    return TCL_ERROR;
	}
	SetSlot(&ns, parent);
    }
  done:
    Tcl_DecrRefCount(loclist);
    Tcl_DecrRefCount(ns);
    Tcl_SetObjResult(interp, Tcl_NewBooleanObj(found));
    return TCL_OK;
}

/* mcpreferences with a new list: set it, load what is missing and run the
 * changecmd callbacks. */
static int
SetPreferences(
    Tcl_Interp *interp,
    McData *d,
    Tcl_Obj *list)
{
    if (ListEqualString(list, d->loclist)) {
	return TCL_OK;
    }
    SetSlot(&d->loclist, list);
    if (LoadAll(interp, d, d->loclist) != TCL_OK) {
	return TCL_ERROR;
    }
    Invoke(interp, d, "changecmd", d->loclist, NULL, NULL, 0);
    return TCL_OK;
}

MC_CMD(MclocaleCmd)
{
    McData *d = (McData *) clientData;

    if (objc > 2) {
	return PlainError(interp, Tcl_ObjPrintf(
		"wrong # args: should be \"%s ?newLocale?\"",
		Tcl_GetString(objv[0])));
    }
    if (objc == 2) {
	Tcl_Obj *prefs;
	int code;

	if (GetPreferences(interp, objv[1], &prefs) != TCL_OK) {
	    return TCL_ERROR;
	}
	Tcl_IncrRefCount(prefs);
	code = SetPreferences(interp, d, prefs);
	Tcl_DecrRefCount(prefs);
	if (code != TCL_OK) {
	    return code;
	}
    }
    Tcl_SetObjResult(interp, ListIndex(d->loclist, 0));
    return TCL_OK;
}

MC_CMD(McpreferencesCmd)
{
    McData *d = (McData *) clientData;

    if (objc > 1) {
	Tcl_Obj *list = Tcl_NewListObj(objc - 1, objv + 1);
	int code;

	Tcl_IncrRefCount(list);
	code = SetPreferences(interp, d, list);
	Tcl_DecrRefCount(list);
	if (code != TCL_OK) {
	    return code;
	}
    }
    Tcl_SetObjResult(interp, d->loclist);
    return TCL_OK;
}

MC_CMD(McloadedlocalesCmd)
{
    McData *d = (McData *) clientData;
    const char *sub;

    if (objc != 2) {
	Tcl_WrongNumArgs(interp, 1, objv, "subcommand");
	return TCL_ERROR;
    }
    sub = Tcl_GetString(objv[1]);
    if (strcmp(sub, "clear") == 0) {
	Tcl_Obj *msgs = MsgsGet(interp), *nss, *loclistKey = Str("loclist");
	Tcl_Size i, n;

	SetSlot(&d->loadedLocales, d->loclist);
	nss = DictKeys(msgs);
	Tcl_IncrRefCount(nss);
	Tcl_IncrRefCount(loclistKey);
	n = ListLength(nss);
	for (i = 0; i < n; i++) {
	    Tcl_Obj *ns = ListIndex(nss, i);

	    if (DictGet2(d->packageConfig, loclistKey, ns) == NULL) {
		MsgsPrune(interp, ns, d->loclist);
	    }
	}
	Tcl_DecrRefCount(loclistKey);
	Tcl_DecrRefCount(nss);
    } else if (strcmp(sub, "loaded") == 0) {
	Tcl_SetObjResult(interp, d->loadedLocales);
	return TCL_OK;
    } else {
	return PlainError(interp, Tcl_ObjPrintf("unknown subcommand \"%s\":"
		" must be clear, or loaded", sub));
    }
    Tcl_ResetResult(interp);
    return TCL_OK;
}

MC_CMD(McpackagelocaleCmd)
{
    McData *d = (McData *) clientData;
    Tcl_Obj *ns;
    const char *sub;
    Tcl_Size argc;
    int code = TCL_OK;

    if (objc < 2) {
	Tcl_WrongNumArgs(interp, 1, objv, "subcommand ?arg ...?");
	return TCL_ERROR;
    }
    sub = Tcl_GetString(objv[1]);
    argc = objc - 2;
    if (argc > 0 && (!strcmp(sub, "get") || !strcmp(sub, "isset")
	    || !strcmp(sub, "unset") || !strcmp(sub, "loaded")
	    || !strcmp(sub, "clear"))) {
	return WrongArgsPlain(interp, 2, objv, NULL);
    }
    ns = PackageNamespaceGet(interp);
    Tcl_IncrRefCount(ns);
    Tcl_ResetResult(interp);
    if (!strcmp(sub, "get")) {
	Tcl_SetObjResult(interp, ListIndex(PackagePreferences(d, ns), 0));
    } else if (!strcmp(sub, "loaded")) {
	Tcl_SetObjResult(interp, PackageLocales(d, ns));
    } else if (!strcmp(sub, "present")) {
	if (argc != 1) {
	    code = WrongArgsPlain(interp, 2, objv, "locale");
	} else {
	    Tcl_Obj *lower = ToLower(objv[2]);

	    Tcl_IncrRefCount(lower);
	    Tcl_SetObjResult(interp, Tcl_NewBooleanObj(
		    Tclslim_ListContains(PackageLocales(d, ns), lower)));
	    Tcl_DecrRefCount(lower);
	}
    } else if (!strcmp(sub, "isset")) {
	Tcl_SetObjResult(interp,
		Tcl_NewBooleanObj(ConfigGet(d, "loclist", ns) != NULL));
    } else if (!strcmp(sub, "set") || !strcmp(sub, "preferences")) {
	int fSet = (sub[0] == 's');
	Tcl_Obj *loclist = NULL, *pkgLoclist, *loaded, *toLoad;

	if (fSet && argc > 1) {
	    code = WrongArgsPlain(interp, 2, objv, "?locale?");
	    goto done;
	}
	if (!fSet && argc == 0) {
	    Tcl_SetObjResult(interp, PackagePreferences(d, ns));
	    goto done;
	}
	if (ConfigGet(d, "loclist", ns) == NULL) {
	    ConfigSet(d, "loclist", ns, d->loclist);
	    ConfigSet(d, "loadedlocales", ns, d->loadedLocales);
	}
	if (argc == 0) {
	    Tcl_SetObjResult(interp,
		    ListIndex(ConfigGet(d, "loclist", ns), 0));
	    goto done;
	}
	if (fSet) {
	    if (GetPreferences(interp, objv[2], &loclist) != TCL_OK) {
		code = TCL_ERROR;
		goto done;
	    }
	} else {
	    Tcl_Size i;

	    for (i = 2; i < objc; i++) {
		if (UnsafeLocale(objv[i])) {
		    code = BadLocaleError(interp, ToLower(objv[i]));
		    goto done;
		}
	    }
	    loclist = Tcl_NewListObj(argc, objv + 2);
	}
	Tcl_IncrRefCount(loclist);
	pkgLoclist = ConfigGet(d, "loclist", ns);
	if (!ListEqualString(loclist, pkgLoclist)) {
	    ConfigSet(d, "loclist", ns, loclist);
	    loaded = ConfigGet(d, "loadedlocales", ns);
	    loaded = (loaded == NULL) ? Tcl_NewListObj(0, NULL)
		    : Tcl_DuplicateObj(loaded);
	    Tcl_IncrRefCount(loaded);
	    toLoad = ListComplement(loaded, loclist);
	    Tcl_IncrRefCount(toLoad);
	    Tcl_ListObjAppendList(NULL, loaded, toLoad);
	    ConfigSet(d, "loadedlocales", ns, loaded);
	    if (Load(interp, d, ns, toLoad, 0) < 0) {
		code = TCL_ERROR;
	    }
	    Tcl_DecrRefCount(toLoad);
	    Tcl_DecrRefCount(loaded);
	}
	if (code == TCL_OK) {
	    Tcl_SetObjResult(interp, fSet ? ListIndex(loclist, 0) : loclist);
	}
	Tcl_DecrRefCount(loclist);
    } else if (!strcmp(sub, "clear")) {
	Tcl_Obj *loclist = ConfigGet(d, "loclist", ns);

	if (loclist == NULL) {
	    code = PlainError(interp,
		    Str("clear only when package locale set"));
	} else {
	    Tcl_IncrRefCount(loclist);
	    ConfigSet(d, "loadedlocales", ns, loclist);
	    MsgsPrune(interp, ns, loclist);
	    Tcl_DecrRefCount(loclist);
	}
    } else if (!strcmp(sub, "unset")) {
	if (ConfigGet(d, "loclist", ns) != NULL) {
	    Tcl_Obj *toLoad = ListComplement(ConfigGet(d, "loadedlocales", ns),
		    d->loadedLocales);
	    Tcl_Obj *k;

	    Tcl_IncrRefCount(toLoad);
	    k = Str("loadedlocales");
	    Tcl_IncrRefCount(k);
	    ConfigUnset(d, k, ns);
	    Tcl_DecrRefCount(k);
	    k = Str("loclist");
	    Tcl_IncrRefCount(k);
	    ConfigUnset(d, k, ns);
	    Tcl_DecrRefCount(k);
	    MsgsPrune(interp, ns, d->loadedLocales);
	    if (Load(interp, d, ns, toLoad, 0) < 0) {
		code = TCL_ERROR;
	    } else {
		Tcl_ResetResult(interp);
	    }
	    Tcl_DecrRefCount(toLoad);
	}
    } else {
	code = PlainError(interp, Tcl_ObjPrintf("unknown subcommand \"%s\":"
		" must be clear, get, isset, loaded, present, set, or unset",
		sub));
    }
  done:
    Tcl_DecrRefCount(ns);
    return code;
}

MC_CMD(McforgetpackageCmd)
{
    McData *d = (McData *) clientData;
    Tcl_Obj *ns, *msgs, *options;
    Tcl_Size i, n;

    if (objc != 1) {
	Tcl_WrongNumArgs(interp, 1, objv, NULL);
	return TCL_ERROR;
    }
    ns = PackageNamespaceGet(interp);
    Tcl_IncrRefCount(ns);
    msgs = MsgsGet(interp);
    if (msgs != NULL && DictGet(msgs, 1, &ns) != NULL) {
	msgs = MsgsForWrite(interp);
	if (msgs != NULL) {
	    Tcl_DictObjRemove(NULL, msgs, ns);
	}
    }
    options = DictKeys(d->packageConfig);
    Tcl_IncrRefCount(options);
    n = ListLength(options);
    for (i = 0; i < n; i++) {
	ConfigUnset(d, ListIndex(options, i), ns);
    }
    Tcl_DecrRefCount(options);
    Tcl_DecrRefCount(ns);
    Tcl_ResetResult(interp);
    return TCL_OK;
}

MC_CMD(McpackagenamespacegetCmd)
{
    (void) clientData;
    if (objc != 1) {
	Tcl_WrongNumArgs(interp, 1, objv, NULL);
	return TCL_ERROR;
    }
    Tcl_SetObjResult(interp, PackageNamespaceGet(interp));
    return TCL_OK;
}

/* mcpackageconfig set for the namespace ns (also used by mcload). */
static int
PackageConfigSet(
    Tcl_Interp *interp,
    McData *d,
    Tcl_Obj *ns,
    const char *option,
    Tcl_Obj *value)
{
    Tcl_Obj *old;
    int count = 0;

    Tcl_IncrRefCount(value);
    if (strcmp(option, "mcfolder") == 0) {
	Tcl_Obj *normalized;

	if (FileCmd(interp, "normalize", value, &normalized) != TCL_OK) {
	    Tcl_DecrRefCount(value);
	    return TCL_ERROR;
	}
	Tcl_DecrRefCount(value);
	value = normalized;
    }
    old = ConfigGet(d, option, ns);
    if (old != NULL && strcmp(Tcl_GetString(old), Tcl_GetString(value)) == 0) {
	Tcl_DecrRefCount(value);
	Tcl_SetObjResult(interp, Tcl_NewIntObj(0));
	return TCL_OK;
    }
    ConfigSet(d, option, ns, value);
    Tcl_DecrRefCount(value);
    if (strcmp(option, "mcfolder") == 0 || strcmp(option, "loadcmd") == 0) {
	Tcl_Obj *locales = PackageLocales(d, ns);

	Tcl_IncrRefCount(locales);
	count = Load(interp, d, ns, locales, option[0] == 'l');
	Tcl_DecrRefCount(locales);
	if (count < 0) {
	    return TCL_ERROR;
	}
    }
    Tcl_SetObjResult(interp, Tcl_NewIntObj(count));
    return TCL_OK;
}

MC_CMD(McpackageconfigCmd)
{
    McData *d = (McData *) clientData;
    Tcl_Obj *ns, *value;
    const char *sub, *option;
    int code = TCL_OK;

    if (objc < 3 || objc > 4) {
	Tcl_WrongNumArgs(interp, 1, objv, "subcommand option ?value?");
	return TCL_ERROR;
    }
    ns = PackageNamespaceGet(interp);
    Tcl_IncrRefCount(ns);
    sub = Tcl_GetString(objv[1]);
    option = Tcl_GetString(objv[2]);
    if (strcmp(option, "mcfolder") && strcmp(option, "loadcmd")
	    && strcmp(option, "changecmd") && strcmp(option, "unknowncmd")) {
	code = PlainError(interp, Tcl_ObjPrintf("bad option \"%s\": must be"
		" mcfolder, loadcmd, changecmd, or unknowncmd", option));
	goto done;
    }
    if (objc == 4) {
	if (!strcmp(sub, "get") || !strcmp(sub, "isset")
		|| !strcmp(sub, "unset")) {
	    code = WrongArgsPlain(interp, 3, objv, "value");
	    goto done;
	}
    } else if (!strcmp(sub, "set")) {
	code = WrongArgsPlain(interp, 3, objv, NULL);
	goto done;
    }
    Tcl_ResetResult(interp);
    if (!strcmp(sub, "get")) {
	value = ConfigGet(d, option, ns);
	if (value == NULL) {
	    code = PlainError(interp, Tcl_ObjPrintf(
		    "package option \"%s\" not set", option));
	} else {
	    Tcl_SetObjResult(interp, value);
	}
    } else if (!strcmp(sub, "isset")) {
	Tcl_SetObjResult(interp,
		Tcl_NewBooleanObj(ConfigGet(d, option, ns) != NULL));
    } else if (!strcmp(sub, "unset")) {
	ConfigUnset(d, objv[2], ns);
    } else if (!strcmp(sub, "set")) {
	code = PackageConfigSet(interp, d, ns, option, objv[3]);
    } else {
	code = PlainError(interp, Tcl_ObjPrintf("unknown subcommand \"%s\":"
		" must be get, isset, set, or unset", sub));
    }
  done:
    Tcl_DecrRefCount(ns);
    return code;
}

MC_CMD(McloadCmd)
{
    McData *d = (McData *) clientData;
    Tcl_Obj *ns;
    int code;

    if (objc != 2) {
	Tcl_WrongNumArgs(interp, 1, objv, "langdir");
	return TCL_ERROR;
    }
    ns = PackageNamespaceGet(interp);
    Tcl_IncrRefCount(ns);
    code = PackageConfigSet(interp, d, ns, "mcfolder", objv[1]);
    Tcl_DecrRefCount(ns);
    return code;
}

/* mcset locale src ?dest? for the namespace ns. */
static int
McSet(
    Tcl_Interp *interp,
    Tcl_Obj *locale,
    Tcl_Obj *src,
    Tcl_Obj *dest)
{
    Tcl_Obj *ns = PackageNamespaceGet(interp), *lower = ToLower(locale);
    int code;

    Tcl_IncrRefCount(ns);
    Tcl_IncrRefCount(lower);
    Tcl_IncrRefCount(dest);
    code = MsgsSet(interp, ns, lower, src, dest);
    if (code == TCL_OK) {
	Tcl_SetObjResult(interp, dest);
    }
    Tcl_DecrRefCount(dest);
    Tcl_DecrRefCount(lower);
    Tcl_DecrRefCount(ns);
    return code;
}

MC_CMD(McsetCmd)
{
    (void) clientData;
    if (objc < 3 || objc > 4) {
	Tcl_WrongNumArgs(interp, 1, objv, "locale src ?dest?");
	return TCL_ERROR;
    }
    return McSet(interp, objv[1], objv[2], objc == 4 ? objv[3] : objv[2]);
}

static int
NotInCatalog(
    Tcl_Interp *interp)
{
    return PlainError(interp, Str("must only be used inside a message"
	    " catalog loaded with ::msgcat::mcload"));
}

MC_CMD(McflsetCmd)
{
    McData *d = (McData *) clientData;

    if (objc < 2 || objc > 3) {
	Tcl_WrongNumArgs(interp, 1, objv, "src ?dest?");
	return TCL_ERROR;
    }
    if (d->fileLocale == NULL) {
	return NotInCatalog(interp);
    }
    /* msgcat.tcl passes dest on with its default "", so no dest means an
     * empty translation, not src. */
    return McSet(interp, d->fileLocale, objv[1],
	    objc == 3 ? objv[2] : Tcl_NewObj());
}

/* mcmset locale pairs; cmdName for the error message. */
static int
McMset(
    Tcl_Interp *interp,
    const char *cmdName,
    Tcl_Obj *locale,
    Tcl_Obj *pairs)
{
    Tcl_Obj *ns, *lower, **elems;
    Tcl_Size n, i;
    int code = TCL_OK;

    if (Tcl_ListObjGetElements(interp, pairs, &n, &elems) != TCL_OK) {
	return TCL_ERROR;
    }
    if (n % 2) {
	return PlainError(interp, Tcl_ObjPrintf("bad translation list:"
		" should be \"%s locale {src dest ...}\"", cmdName));
    }
    Tcl_IncrRefCount(pairs);
    ns = PackageNamespaceGet(interp);
    Tcl_IncrRefCount(ns);
    lower = ToLower(locale);
    Tcl_IncrRefCount(lower);
    for (i = 0; i < n && code == TCL_OK; i += 2) {
	code = MsgsSet(interp, ns, lower, elems[i], elems[i + 1]);
    }
    Tcl_DecrRefCount(lower);
    Tcl_DecrRefCount(ns);
    Tcl_DecrRefCount(pairs);
    if (code == TCL_OK) {
	Tcl_SetObjResult(interp, Tcl_NewWideIntObj(n / 2));
    }
    return code;
}

MC_CMD(McmsetCmd)
{
    (void) clientData;
    if (objc != 3) {
	Tcl_WrongNumArgs(interp, 1, objv, "locale pairs");
	return TCL_ERROR;
    }
    return McMset(interp, Tcl_GetString(objv[0]), objv[1], objv[2]);
}

MC_CMD(McflmsetCmd)
{
    McData *d = (McData *) clientData;

    if (objc != 2) {
	Tcl_WrongNumArgs(interp, 1, objv, "pairs");
	return TCL_ERROR;
    }
    if (d->fileLocale == NULL) {
	return NotInCatalog(interp);
    }
    return McMset(interp, "mcmset", d->fileLocale, objv[1]);
}

MC_CMD(McunknownCmd)
{
    (void) clientData;
    if (objc < 3) {
	Tcl_SetObjResult(interp, Str("wrong # args: should be"
		" \"DefaultUnknown locale src ?arg ...?\""));
	Tcl_SetErrorCode(interp, "TCL", "WRONGARGS", (char *) NULL);
	return TCL_ERROR;
    }
    return DefaultUnknown(interp, objv[2], objc - 3, objv + 3);
}

MC_CMD(McmaxCmd)
{
    McData *d = (McData *) clientData;
    Tcl_Obj *ns;
    Tcl_Size i, max = 0;
    int code = TCL_OK;

    ns = PackageNamespaceGet(interp);
    Tcl_IncrRefCount(ns);
    for (i = 1; i < objc; i++) {
	code = Mcn(interp, d, ns, objv[i], 0, NULL);
	if (code != TCL_OK) {
	    break;
	}
	if (Tcl_GetCharLength(Tcl_GetObjResult(interp)) > max) {
	    max = Tcl_GetCharLength(Tcl_GetObjResult(interp));
	}
    }
    Tcl_DecrRefCount(ns);
    if (code == TCL_OK) {
	Tcl_SetObjResult(interp, Tcl_NewWideIntObj(max));
    }
    return code;
}

/* mcutil getpreferences locale */
MC_CMD(GetpreferencesCmd)
{
    Tcl_Obj *result;

    (void) clientData;
    if (objc != 2) {
	Tcl_WrongNumArgs(interp, 1, objv, "locale");
	return TCL_ERROR;
    }
    if (GetPreferences(interp, objv[1], &result) != TCL_OK) {
	return TCL_ERROR;
    }
    Tcl_SetObjResult(interp, result);
    return TCL_OK;
}

/* mcutil getsystemlocale: from LC_ALL, LC_MESSAGES, LANG, then
 * ::tcl::mac::locale; otherwise C. */
static Tcl_Obj *
SystemLocale(
    Tcl_Interp *interp)
{
    static const char *const names[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
    Tcl_Obj *value, *locale;
    size_t i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
	value = Tcl_GetVar2Ex(interp, "::env", names[i], TCL_GLOBAL_ONLY);
	if (value != NULL && Tcl_GetCharLength(value) > 0
		&& ConvertLocale(NULL, value, &locale) == TCL_OK) {
	    return locale;
	}
    }
    value = Tcl_GetVar2Ex(interp, "::tcl::mac::locale", NULL,
	    TCL_GLOBAL_ONLY);
    if (value != NULL && Tcl_GetCharLength(value) > 0
	    && ConvertLocale(NULL, value, &locale) == TCL_OK) {
	return locale;
    }
    return Str("C");
}

MC_CMD(GetsystemlocaleCmd)
{
    (void) clientData;
    if (objc != 1) {
	Tcl_WrongNumArgs(interp, 1, objv, NULL);
	return TCL_ERROR;
    }
    Tcl_SetObjResult(interp, SystemLocale(interp));
    return TCL_OK;
}

MC_CMD(ConvertLocaleCmd)
{
    Tcl_Obj *result;

    (void) clientData;
    if (objc != 2) {
	Tcl_WrongNumArgs(interp, 1, objv, "value");
	return TCL_ERROR;
    }
    if (ConvertLocale(interp, objv[1], &result) != TCL_OK) {
	return TCL_ERROR;
    }
    Tcl_SetObjResult(interp, result);
    return TCL_OK;
}

/*
 *----------------------------------------------------------------------
 * Initialisation.
 *----------------------------------------------------------------------
 */

static const Tclslim_Command msgcatCommands[] = {
    {"mc", McCmd, 1},
    {"mcn", McnCmd, 1},
    {"mcexists", McexistsCmd, 1},
    {"mcload", McloadCmd, 1},
    {"mclocale", MclocaleCmd, 1},
    {"mcmax", McmaxCmd, 1},
    {"mcmset", McmsetCmd, 1},
    {"mcpreferences", McpreferencesCmd, 1},
    {"mcset", McsetCmd, 1},
    {"mcunknown", McunknownCmd, 1},
    {"mcflset", McflsetCmd, 1},
    {"mcflmset", McflmsetCmd, 1},
    {"mcloadedlocales", McloadedlocalesCmd, 1},
    {"mcforgetpackage", McforgetpackageCmd, 1},
    {"mcpackagenamespaceget", McpackagenamespacegetCmd, 1},
    {"mcpackageconfig", McpackageconfigCmd, 1},
    {"mcpackagelocale", McpackagelocaleCmd, 1},
    {NULL, NULL, 0}
};

static const Tclslim_Command mcutilCommands[] = {
    {"getsystemlocale", GetsystemlocaleCmd, 1},
    {"getpreferences", GetpreferencesCmd, 1},
    {"ConvertLocale", ConvertLocaleCmd, 0},
    {NULL, NULL, 0}
};

static void
FreeData(
    void *ptr)
{
    McData *d = (McData *) ptr;

    SetSlot(&d->loclist, NULL);
    SetSlot(&d->loadedLocales, NULL);
    SetSlot(&d->packageConfig, NULL);
    SetSlot(&d->fileLocale, NULL);
}

static int
Setup(
    Tcl_Interp *interp,
    int safe)
{
    McData *d = (McData *) Tclslim_InterpData(interp, "msgcat",
	    sizeof(McData), FreeData);
    Tcl_Obj *config, *locale, *prefs;
    static const char *const options[] = {
	"mcfolder", "loadcmd", "changecmd", "unknowncmd", "loadedlocales",
	"loclist"
    };
    size_t i;

    (void) safe;
    if (Tcl_PkgRequireEx(interp, "Tcl", "9.0-", 0, NULL) == NULL) {
	return TCL_ERROR;
    }

    /* A second [package require] after [package forget] starts afresh, as
     * re-sourcing msgcat.tcl does. */
    FreeData(d);
    SetSlot(&d->loclist, Tcl_NewListObj(0, NULL));
    SetSlot(&d->loadedLocales, Tcl_NewListObj(0, NULL));
    config = Tcl_NewDictObj();
    for (i = 0; i < sizeof(options) / sizeof(options[0]); i++) {
	Tcl_DictObjPut(NULL, config, Str(options[i]), Tcl_NewDictObj());
    }
    SetSlot(&d->packageConfig, config);

    d->nsPtr = Tclslim_CreateCommands(interp, "::msgcat", msgcatCommands, d);
    if (d->nsPtr == NULL || Tcl_Export(interp, d->nsPtr, "mcutil", 0) != TCL_OK
	    || Tclslim_CreateEnsemble(interp, "::msgcat::mcutil",
		    mcutilCommands, d) == NULL) {
	return TCL_ERROR;
    }
    if (Tcl_SetVar2Ex(interp, MSGS_VAR, NULL, Tcl_NewDictObj(),
	    TCL_GLOBAL_ONLY | TCL_LEAVE_ERR_MSG) == NULL) {
	return TCL_ERROR;
    }
    if (Tcl_PkgProvideEx(interp, "msgcat", MSGCAT_VERSION, NULL) != TCL_OK) {
	return TCL_ERROR;
    }

    /* msgcat::mclocale [msgcat::mcutil getsystemlocale] */
    locale = SystemLocale(interp);
    Tcl_IncrRefCount(locale);
    if (GetPreferences(interp, locale, &prefs) != TCL_OK) {
	Tcl_DecrRefCount(locale);
	return TCL_ERROR;
    }
    Tcl_DecrRefCount(locale);
    Tcl_IncrRefCount(prefs);
    if (SetPreferences(interp, d, prefs) != TCL_OK) {
	Tcl_DecrRefCount(prefs);
	return TCL_ERROR;
    }
    Tcl_DecrRefCount(prefs);
    Tcl_ResetResult(interp);
    return TCL_OK;
}

TCLSLIM_INIT(Msgcat, Setup)
