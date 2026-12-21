/*
 * platform.c --
 *
 *	The package platform (1.2.0) in C, a slim module of mtcl:
 *	platform::generic, platform::identify and platform::patterns of
 *	tcl/library/platform/platform.tcl, with the same results and error
 *	messages.
 *
 *	One difference, on purpose: on Linux, platform::identify does not run
 *	"ldd --version" (a process, and the heap of [exec]) to find the libc.
 *	It reports the libc the module was compiled for: glibc, musl, and
 *	"unknown" with uClibc-ng, which is what the script gets from that
 *	libc's ldd. (On a system whose ldd belongs to another libc than the
 *	tclsh, the script is wrong and the module right.)
 *
 *	The regular expressions of the script are small parsers here, and the
 *	checks of the Tcl version are gone (the module needs Tcl 9).
 *
 * Copyright © 2005-2025 ActiveState Software Inc. and Andreas Kupries
 * (platform.tcl, which this follows).
 *
 * See the file "license.terms" for information on usage and redistribution
 * of this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

#include <stdlib.h>
#include <string.h>
#include "tclslim.h"

/*
 * Which libc this was compiled for: what the script learns from ldd. The ldd
 * of uClibc-ng prints its usage for --version, which names neither glibc nor
 * musl, so the script says "unknown" there.
 */
#if defined(__UCLIBC__)
#define PLATFORM_LIBC "unknown"
#elif defined(__GLIBC__)
#define PLATFORM_LIBC "glibc"
#else
#define PLATFORM_LIBC "musl"
#endif

/*
 *----------------------------------------------------------------------
 * Small helpers.
 *----------------------------------------------------------------------
 */

/*
 * PlatVar --
 *	The value of $tcl_platform(key), as an object (an error if unset).
 */

static Tcl_Obj *
PlatVar(
    Tcl_Interp *interp,
    const char *key)
{
    return Tcl_GetVar2Ex(interp, "tcl_platform", key,
	    TCL_GLOBAL_ONLY | TCL_LEAVE_ERR_MSG);
}

/*
 * WordSize --
 *	$tcl_platform(wordSize) as an int, for the script's "== 4"/"== 8".
 */

static int
WordSize(
    Tcl_Interp *interp,
    int *sizePtr)
{
    Tcl_Obj *obj = PlatVar(interp, "wordSize");

    if (obj == NULL) {
	return TCL_ERROR;
    }
    return Tcl_GetIntFromObj(interp, obj, sizePtr);
}

/*
 * Compare --
 *	The script's "$str > n" and friends: numbers as numbers, anything else
 *	as strings. Returns <0, 0 or >0 for str against n.
 */

static int
Compare(
    const char *str,
    int n)
{
    char *end;
    long v;

    if (*str != '\0') {
	v = strtol(str, &end, 10);
	if (*end == '\0') {
	    return (v < n) ? -1 : (v > n) ? 1 : 0;
	}
    }
    {
	char buf[16];

	snprintf(buf, sizeof(buf), "%d", n);
	return strcmp(str, buf);
    }
}

/*
 * Major --
 *	The part of an OS version before the first ".", a new string in ds.
 */

static const char *
Major(
    Tcl_DString *ds,
    const char *version)
{
    const char *dot = strchr(version, '.');

    Tcl_DStringInit(ds);
    Tcl_DStringAppend(ds, version, dot ? (Tcl_Size) (dot - version) : -1);
    return Tcl_DStringValue(ds);
}

/*
 * IntArg --
 *	A string that the script passes to [incr] or [expr]: an integer, else
 *	the error of [incr].
 */

static int
IntArg(
    Tcl_Interp *interp,
    const char *str,
    int *valuePtr)
{
    Tcl_Obj *obj = Tcl_NewStringObj(str, -1);
    int code;

    Tcl_IncrRefCount(obj);
    code = Tcl_GetIntFromObj(interp, obj, valuePtr);
    Tcl_DecrRefCount(obj);
    return code;
}

static void
SetDString(
    Tcl_DString *ds,
    const char *str)
{
    Tcl_DStringSetLength(ds, 0);
    Tcl_DStringAppend(ds, str, -1);
}

/*
 *----------------------------------------------------------------------
 * Generic --
 *	platform::generic: fills plat and cpu (initialised DStrings) with the
 *	two halves of the identifier.
 *----------------------------------------------------------------------
 */

static int
Generic(
    Tcl_Interp *interp,
    Tcl_DString *platPtr,
    Tcl_DString *cpuPtr)
{
    Tcl_Obj *osObj, *machineObj, *first;
    const char *cpu, *plat;
    int wordSize;

    osObj = PlatVar(interp, "os");
    if (osObj == NULL) {
	return TCL_ERROR;
    }
    if (Tcl_ListObjIndex(interp, osObj, 0, &first) != TCL_OK) {
	return TCL_ERROR;
    }
    SetDString(platPtr, first ? Tcl_GetString(first) : "");
    Tcl_DStringSetLength(platPtr,
	    Tcl_UtfToLower(Tcl_DStringValue(platPtr)));
    machineObj = PlatVar(interp, "machine");
    if (machineObj == NULL) {
	return TCL_ERROR;
    }
    SetDString(cpuPtr, Tcl_GetString(machineObj));
    cpu = Tcl_DStringValue(cpuPtr);

    if (Tcl_StringMatch(cpu, "sun4*")) {
	SetDString(cpuPtr, "sparc");
    } else if (strcmp(cpu, "intel") == 0 || Tcl_StringMatch(cpu, "ia32*")
	    || Tcl_StringMatch(cpu, "i*86*")) {
	SetDString(cpuPtr, "ix86");
    } else if (strcmp(cpu, "x86_64") == 0) {
	if (WordSize(interp, &wordSize) != TCL_OK) {
	    return TCL_ERROR;
	}
	if (wordSize == 4) {
	    SetDString(cpuPtr, "ix86");
	}
    } else if (strcmp(cpu, "ppc") == 0 || Tcl_StringMatch(cpu, "Power*")) {
	SetDString(cpuPtr, "powerpc");
    } else if (Tcl_StringMatch(cpu, "arm*")) {
	SetDString(cpuPtr, "arm");
    } else if (strcmp(cpu, "ia64") == 0) {
	if (WordSize(interp, &wordSize) != TCL_OK) {
	    return TCL_ERROR;
	}
	if (wordSize == 4) {
	    Tcl_DStringAppend(cpuPtr, "_32", -1);
	}
    }
    cpu = Tcl_DStringValue(cpuPtr);
    plat = Tcl_DStringValue(platPtr);

    if (strcmp(plat, "windows") == 0) {
	Tcl_Obj *p = PlatVar(interp, "platform");

	if (p == NULL) {
	    return TCL_ERROR;
	}
	SetDString(platPtr, strcmp(Tcl_GetString(p), "unix") == 0
		? "cygwin" : "win32");
	if (strcmp(cpu, "amd64") == 0) {
	    SetDString(cpuPtr, "x86_64");
	}
    } else if (strcmp(plat, "sunos") == 0) {
	SetDString(platPtr, "solaris");
	if (strcmp(cpu, "ix86") == 0) {
	    if (WordSize(interp, &wordSize) != TCL_OK) {
		return TCL_ERROR;
	    }
	    if (wordSize == 8) {
		SetDString(cpuPtr, "x86_64");
	    }
	} else if (!Tcl_StringMatch(cpu, "ia64*")) {
	    if (WordSize(interp, &wordSize) != TCL_OK) {
		return TCL_ERROR;
	    }
	    if (wordSize == 8) {
		Tcl_DStringAppend(cpuPtr, "64", -1);
	    }
	}
    } else if (strcmp(plat, "darwin") == 0) {
	Tcl_Obj *v = PlatVar(interp, "osVersion");
	Tcl_DString ds;

	if (v == NULL) {
	    return TCL_ERROR;
	}
	SetDString(platPtr, Compare(Major(&ds, Tcl_GetString(v)), 19) > 0
		? "macos" : "macosx");
	Tcl_DStringFree(&ds);
	if (strcmp(cpu, "ix86") == 0) {
	    if (WordSize(interp, &wordSize) != TCL_OK) {
		return TCL_ERROR;
	    }
	    if (wordSize == 8) {
		SetDString(cpuPtr, "x86_64");
	    }
	}
    } else if (strcmp(plat, "aix") == 0) {
	SetDString(cpuPtr, "powerpc");
	if (WordSize(interp, &wordSize) != TCL_OK) {
	    return TCL_ERROR;
	}
	if (wordSize == 8) {
	    Tcl_DStringAppend(cpuPtr, "64", -1);
	}
    } else if (strcmp(plat, "hp-ux") == 0) {
	SetDString(platPtr, "hpux");
	if (!Tcl_StringMatch(cpu, "ia64*")) {
	    SetDString(cpuPtr, "parisc");
	    if (WordSize(interp, &wordSize) != TCL_OK) {
		return TCL_ERROR;
	    }
	    if (wordSize == 8) {
		Tcl_DStringAppend(cpuPtr, "64", -1);
	    }
	}
    } else if (strcmp(plat, "osf1") == 0) {
	SetDString(platPtr, "tru64");
    } else {
	/* The first element of [split $plat _-]. */
	Tcl_Size len = (Tcl_Size) strcspn(plat, "_-");

	Tcl_DStringSetLength(platPtr, len);
    }
    return TCL_OK;
}

static int
GenericCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    (void) clientData;
    Tcl_DString plat, cpu;
    int code;

    if (objc != 1) {
	Tcl_WrongNumArgs(interp, 1, objv, NULL);
	return TCL_ERROR;
    }
    Tcl_DStringInit(&plat);
    Tcl_DStringInit(&cpu);
    code = Generic(interp, &plat, &cpu);
    if (code == TCL_OK) {
	Tcl_Obj *res = Tcl_NewStringObj(Tcl_DStringValue(&plat), -1);

	Tcl_AppendToObj(res, "-", 1);
	Tcl_AppendToObj(res, Tcl_DStringValue(&cpu), -1);
	Tcl_SetObjResult(interp, res);
    }
    Tcl_DStringFree(&plat);
    Tcl_DStringFree(&cpu);
    return code;
}

/*
 *----------------------------------------------------------------------
 * IdentifyCmd --
 *	platform::identify. Solaris and macOS add the OS version; Linux the
 *	libc this was compiled for (see the top of the file).
 *----------------------------------------------------------------------
 */

static int
IdentifyCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    (void) clientData;
    Tcl_DString plat, cpu, ds;
    const char *p;
    Tcl_Obj *res = NULL, *v;
    int code, major;

    if (objc != 1) {
	Tcl_WrongNumArgs(interp, 1, objv, NULL);
	return TCL_ERROR;
    }
    Tcl_DStringInit(&plat);
    Tcl_DStringInit(&cpu);
    Tcl_DStringInit(&ds);
    code = Generic(interp, &plat, &cpu);
    if (code != TCL_OK) {
	goto done;
    }
    p = Tcl_DStringValue(&plat);

    /*
     * regexp {^([^-]+)-([^-]+)$} $id -> plat cpu: with no match the script
     * stops at the unset variable.
     */

    if (*p == '\0' || *Tcl_DStringValue(&cpu) == '\0'
	    || strchr(p, '-') != NULL
	    || strchr(Tcl_DStringValue(&cpu), '-') != NULL) {
	Tcl_SetObjResult(interp, Tcl_NewStringObj(
		"can't read \"plat\": no such variable", -1));
	Tcl_SetErrorCode(interp, "TCL", "READ", "VARNAME", (char *) NULL);
	code = TCL_ERROR;
	goto done;
    }

    if (strcmp(p, "solaris") == 0) {
	const char *vs;

	v = PlatVar(interp, "osVersion");
	if (v == NULL) {
	    code = TCL_ERROR;
	    goto done;
	}
	/* regsub {^5} $osVersion 2 text */
	vs = Tcl_GetString(v);
	res = Tcl_NewStringObj("solaris", -1);
	if (*vs == '5') {
	    Tcl_AppendToObj(res, "2", 1);
	    vs++;
	}
	Tcl_AppendToObj(res, vs, -1);
    } else if (strncmp(p, "macos", 5) == 0) {
	v = PlatVar(interp, "osVersion");
	if (v == NULL) {
	    code = TCL_ERROR;
	    goto done;
	}
	Major(&ds, Tcl_GetString(v));
	if (Compare(Tcl_DStringValue(&ds), 19) > 0) {
	    if (IntArg(interp, Tcl_DStringValue(&ds), &major) != TCL_OK) {
		code = TCL_ERROR;
		goto done;
	    }
	    major++;
	    if (major < 26) {
		major -= 10;
	    }
	    res = Tcl_ObjPrintf("%s%d", p, major);
	} else {
	    if (IntArg(interp, Tcl_DStringValue(&ds), &major) != TCL_OK) {
		code = TCL_ERROR;
		goto done;
	    }
	    res = Tcl_ObjPrintf("%s10.%d", p, major - 4);
	}
    } else if (strcmp(p, "linux") == 0) {
	res = Tcl_ObjPrintf("linux-%s", PLATFORM_LIBC);
    }
    if (res == NULL) {
	res = Tcl_NewStringObj(p, -1);
    }
    Tcl_AppendToObj(res, "-", 1);
    Tcl_AppendToObj(res, Tcl_DStringValue(&cpu), -1);
    Tcl_SetObjResult(interp, res);

  done:
    Tcl_DStringFree(&plat);
    Tcl_DStringFree(&cpu);
    Tcl_DStringFree(&ds);
    return code;
}

/*
 *----------------------------------------------------------------------
 * PatternsCmd --
 *	platform::patterns id: the identifiers of the platforms whose
 *	packages load on the platform id, id first, "tcl" last.
 *----------------------------------------------------------------------
 */

static void
Add(
    Tcl_Obj *list,
    Tcl_Obj *obj)
{
    Tcl_ListObjAppendElement(NULL, list, obj);
}

/*
 * Field --
 *	Element index of str split at "." (a new string in ds; "" when there
 *	is no such element), as lassign gives it.
 */

static const char *
Field(
    Tcl_DString *ds,
    const char *str,
    int index)
{
    while (index-- > 0) {
	str = strchr(str, '.');
	if (str == NULL) {
	    str = "";
	    break;
	}
	str++;
    }
    Tcl_DStringInit(ds);
    Tcl_DStringAppend(ds, str, (Tcl_Size) strcspn(str, "."));
    return Tcl_DStringValue(ds);
}

/*
 * Solaris --
 *	solaris<major>.<minor>-<cpu>: solaris<major>.<j>-<cpu> for j from
 *	minor - 1 down to 6. A version-less id is the result as it is
 *	(*doneObjPtr set).
 */

static int
Solaris(
    Tcl_Interp *interp,
    const char *id,
    Tcl_Obj *res,
    int *donePtr)
{
    const char *dash = strchr(id + 7, '-');
    Tcl_DString v, major, minor;
    int j, m, code;

    *donePtr = 0;
    if (dash == id + 7) {
	*donePtr = 1;
	return TCL_OK;
    }
    Tcl_DStringInit(&v);
    Tcl_DStringAppend(&v, id + 7, (Tcl_Size) (dash - (id + 7)));
    Field(&major, Tcl_DStringValue(&v), 0);
    Field(&minor, Tcl_DStringValue(&v), 1);
    code = IntArg(interp, Tcl_DStringValue(&minor), &m);
    if (code == TCL_OK) {
	for (j = m - 1; j >= 6; j--) {
	    Add(res, Tcl_ObjPrintf("solaris%s.%d-%s", Tcl_DStringValue(&major),
		    j, dash + 1));
	}
    }
    Tcl_DStringFree(&v);
    Tcl_DStringFree(&major);
    Tcl_DStringFree(&minor);
    return code;
}

/*
 * Macos --
 *	The macos*-* case: res becomes the list of macos<major>-<cpu> and
 *	macosx10.<j>-<cpu> identifiers (and the alternative cpus).
 */

static int
Macos(
    Tcl_Interp *interp,
    const char *id,
    Tcl_Obj *res)
{
    const char *p = id + 5, *dash, *cpu;
    const char *alt[2] = {NULL, NULL};
    Tcl_DString v, majorDs, minorDs;
    const char *majorStr, *minorStr;
    char buf[32];
    int major, minor, j, a, code = TCL_OK;

    if (*p == 'x') {
	p++;
    }
    dash = strchr(p, '-');
    if (dash == NULL) {
	return TCL_OK;
    }
    cpu = dash + 1;
    Tcl_DStringInit(&v);
    Tcl_DStringAppend(&v, p, (Tcl_Size) (dash - p));
    /* lassign [split $v.15 .] major minor */
    Tcl_DStringAppend(&v, ".15", 3);
    majorStr = Field(&majorDs, Tcl_DStringValue(&v), 0);
    minorStr = Field(&minorDs, Tcl_DStringValue(&v), 1);

    if (strcmp(cpu, "ix86") == 0) {
	alt[0] = "i386-x86_64";
	alt[1] = "universal";
    } else if (strcmp(cpu, "x86_64") == 0) {
	if (Compare(majorStr, 11) < 0 && Compare(minorStr, 15) < 0) {
	    alt[0] = "i386-x86_64";
	}
    } else if (strcmp(cpu, "arm") == 0) {
	alt[0] = "x86_64";
    }

    if (dash == p) {
	/* No version: just the unversioned patterns. */
	for (a = 0; a < 2 && alt[a]; a++) {
	    Add(res, Tcl_ObjPrintf("macosx-%s", alt[a]));
	}
	goto done;
    }

    Tcl_SetListObj(res, 0, NULL);
    if (Compare(majorStr, 10) > 0) {
	code = IntArg(interp, majorStr, &major);
	if (code != TCL_OK) {
	    goto done;
	}
	for (; major > 10; ) {
	    Add(res, Tcl_ObjPrintf("macos%d-%s", major, cpu));
	    for (a = 0; a < 2 && alt[a]; a++) {
		Add(res, Tcl_ObjPrintf("macos%d-%s", major, alt[a]));
	    }
	    major--;
	    if (major == 25) {
		major = 15;
	    }
	}
	snprintf(buf, sizeof(buf), "%d", major);
	majorStr = buf;
    }
    if (Compare(minorStr, 9) >= 0) {
	code = IntArg(interp, minorStr, &minor);
	if (code != TCL_OK) {
	    goto done;
	}
	/* Add 10.9 to 10.minor to the patterns. */
	for (j = minor; j >= 9; j--) {
	    if (strcmp(cpu, "arm") != 0) {
		Add(res, Tcl_ObjPrintf("macosx%s.%d-%s", majorStr, j, cpu));
	    }
	    for (a = 0; a < 2 && alt[a]; a++) {
		Add(res, Tcl_ObjPrintf("macosx%s.%d-%s", majorStr, j, alt[a]));
	    }
	}
    }

  done:
    Tcl_DStringFree(&v);
    Tcl_DStringFree(&majorDs);
    Tcl_DStringFree(&minorDs);
    return code;
}

static int
PatternsCmd(
    void *clientData,
    Tcl_Interp *interp,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    (void) clientData;
    const char *id;
    Tcl_Obj *res;
    int done = 0, code = TCL_OK;

    if (objc != 2) {
	Tcl_WrongNumArgs(interp, 1, objv, "id");
	return TCL_ERROR;
    }
    id = Tcl_GetString(objv[1]);
    res = Tcl_NewListObj(1, objv + 1);
    if (strcmp(id, "tcl") == 0) {
	Tcl_SetObjResult(interp, res);
	return TCL_OK;
    }
    Tcl_IncrRefCount(res);

    if (Tcl_StringMatch(id, "solaris*-*")) {
	code = Solaris(interp, id, res, &done);
	if (done) {
	    Tcl_SetObjResult(interp, objv[1]);
	    goto out;
	}
    } else if (Tcl_StringMatch(id, "linux*-*")) {
	/* regexp {linux-(.*)-(.*)} $id -> c cpu, and $c ne "unknown" */
	const char *p = strstr(id, "linux-");
	const char *last = p ? strrchr(p + 6, '-') : NULL;

	if (last != NULL && (last - (p + 6) != 7
		|| strncmp(p + 6, "unknown", 7) != 0)) {
	    Add(res, Tcl_ObjPrintf("linux-unknown-%s", last + 1));
	}
    } else if (strcmp(id, "macosx-powerpc") == 0) {
	Add(res, Tcl_NewStringObj("macosx-universal", -1));
    } else if (strcmp(id, "macosx-x86_64") == 0) {
	Add(res, Tcl_NewStringObj("macosx-i386-x86_64", -1));
    } else if (strcmp(id, "macosx-ix86") == 0) {
	Add(res, Tcl_NewStringObj("macosx-universal", -1));
	Add(res, Tcl_NewStringObj("macosx-i386-x86_64", -1));
    } else if (Tcl_StringMatch(id, "macos*-*")) {
	code = Macos(interp, id, res);
    }
    if (code == TCL_OK) {
	Add(res, Tcl_NewStringObj("tcl", -1));
	Tcl_SetObjResult(interp, res);
    }
  out:
    Tcl_DecrRefCount(res);
    return code;
}

/*
 *----------------------------------------------------------------------
 * Setup, init --
 *----------------------------------------------------------------------
 */

static const Tclslim_Command commands[] = {
    {"generic", GenericCmd, 0},
    {"identify", IdentifyCmd, 0},
    {"patterns", PatternsCmd, 0},
    {NULL, NULL, 0}
};

static int
Setup(
    Tcl_Interp *interp,
    int safe)
{
    (void) safe;
    if (Tclslim_CreateCommands(interp, "::platform", commands, NULL)
	    == NULL) {
	return TCL_ERROR;
    }
    return Tcl_PkgProvideEx(interp, "platform", "1.2.0", NULL);
}

TCLSLIM_INIT(Platform, Setup)
