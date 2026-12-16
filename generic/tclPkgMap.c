/*
 * tclPkgMap.c --
 *
 *	The package map (modular-tcl's profile key pkgmap, TCL_PKGMAP): map
 *	fragments that Tcl_Init reads before init.tcl runs, so that the
 *	packages they name load without the script machinery of [package
 *	unknown]. A fragment is a file whose name ends in ".map"; each line
 *	is a Tcl list
 *
 *	    <package> <version> load <file> ?<prefix>?
 *	    <package> <version> source <file>
 *
 *	and becomes [package ifneeded <package> <version> <script>], with the
 *	script [load <file> ?<prefix>?] or [source -encoding utf-8 <file>].
 *	<file> is relative to the fragment's directory or absolute. Blank
 *	lines and lines whose first non-blank character is '#' are ignored; a
 *	malformed line is skipped, as is a line that names a core module of
 *	this build (those are pinned, see tclPkg.c), a package of the core
 *	itself (Tcl, tcl, TclOO) or a static package with its version (the
 *	copy linked into the application wins).
 *
 *	The directories, in this order: pkgmap.d in the library, when the
 *	library is in zipfs; the directories in env(TCL_PKGMAP_PATH),
 *	separated by ':', or when it is not set, TCL_PKGMAP_DIR. A missing
 *	directory is skipped. Within a directory the fragments are read in
 *	byte order of their names; for the same package and version the last
 *	line wins.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

#include "tclInt.h"

#ifdef TCL_PKGMAP

/*
 * The words that the entries share, made once per call of TclPkgMapLoad.
 */

enum MapWords {
    W_PACKAGE, W_IFNEEDED, W_LOAD, W_SOURCE, W_ENCODING, W_UTF8, W_COUNT
};
static const char *const mapWords[W_COUNT] = {
    "::package", "ifneeded", "load", "source", "-encoding", "utf-8"
};

typedef struct {
    Tcl_Interp *interp;
    Tcl_Obj *words[W_COUNT];
} MapReader;

/*
 * Packages that the core provides or registers itself, whatever modules the
 * build has: never taken from a map. TclOO is the alias that the core
 * registers for tcl::oo (::tcl::OoLoad, tclOOCore.c).
 */

static const char *const corePackages[] = {"Tcl", "tcl", "TclOO", NULL};

static int		CompareTails(const void *aPtr, const void *bPtr);
static void		ReadDirectory(MapReader *readerPtr, Tcl_Obj *dirObj);
static void		ReadFragment(MapReader *readerPtr, Tcl_Obj *dirObj,
			    Tcl_Obj *fileObj);
static void		RegisterLine(MapReader *readerPtr, Tcl_Obj *dirObj,
			    const char *line);

/*
 *----------------------------------------------------------------------
 *
 * TclPkgMapLoad --
 *
 *	Reads the map fragments (see the top of this file) and registers a
 *	[package ifneeded] entry for each valid line. Called by Tcl_Init once
 *	tcl_library is set, before init.tcl runs. Each interpreter reads the
 *	files again; nothing is cached. Does nothing in a safe interpreter.
 *
 * Results:
 *	None; errors are ignored.
 *
 * Side effects:
 *	May define [package ifneeded] entries. The interpreter state is kept.
 *
 *----------------------------------------------------------------------
 */

void
TclPkgMapLoad(
    Tcl_Interp *interp)
{
    MapReader reader;
    Tcl_InterpState state;
    Tcl_Obj *libObj, *pathObj, *dirObj, *nameObj;
    const char *path, *end;
    int i;

    if (Tcl_IsSafe(interp)) {
	return;
    }
    reader.interp = interp;
    for (i = 0; i < W_COUNT; i++) {
	reader.words[i] = Tcl_NewStringObj(mapWords[i], TCL_AUTO_LENGTH);
	Tcl_IncrRefCount(reader.words[i]);
    }
    state = Tcl_SaveInterpState(interp, TCL_OK);

    /*
     * The image's fragments: pkgmap.d in a library in zipfs.
     */

    libObj = Tcl_GetVar2Ex(interp, "tcl_library", NULL, TCL_GLOBAL_ONLY);
    if (libObj != NULL && TclIsZipfsPath(TclGetString(libObj))) {
	Tcl_IncrRefCount(libObj);
	nameObj = Tcl_NewStringObj("pkgmap.d", TCL_AUTO_LENGTH);
	Tcl_IncrRefCount(nameObj);
	dirObj = Tcl_FSJoinToPath(libObj, 1, &nameObj);
	Tcl_IncrRefCount(dirObj);
	ReadDirectory(&reader, dirObj);
	Tcl_DecrRefCount(dirObj);
	Tcl_DecrRefCount(nameObj);
	Tcl_DecrRefCount(libObj);
    }

    /*
     * The fragments outside: env(TCL_PKGMAP_PATH) or the build's directory.
     * Empty elements of the path are skipped.
     */

    pathObj = Tcl_GetVar2Ex(interp, "env", "TCL_PKGMAP_PATH", TCL_GLOBAL_ONLY);
    if (pathObj == NULL) {
	dirObj = Tcl_NewStringObj(TCL_PKGMAP_DIR, TCL_AUTO_LENGTH);
	Tcl_IncrRefCount(dirObj);
	ReadDirectory(&reader, dirObj);
	Tcl_DecrRefCount(dirObj);
    } else {
	Tcl_IncrRefCount(pathObj);
	for (path = TclGetString(pathObj); *path != '\0'; path = end) {
	    end = strchr(path, ':');
	    if (end == NULL) {
		end = path + strlen(path);
	    }
	    if (end > path) {
		dirObj = Tcl_NewStringObj(path, end - path);
		Tcl_IncrRefCount(dirObj);
		ReadDirectory(&reader, dirObj);
		Tcl_DecrRefCount(dirObj);
	    }
	    if (*end == ':') {
		end++;
	    }
	}
	Tcl_DecrRefCount(pathObj);
    }

    (void) Tcl_RestoreInterpState(interp, state);
    for (i = 0; i < W_COUNT; i++) {
	Tcl_DecrRefCount(reader.words[i]);
    }
}

/*
 *----------------------------------------------------------------------
 *
 * ReadDirectory --
 *
 *	Reads the fragments of a directory, the regular files whose names end
 *	in ".map", in byte order of their names. The directory is made
 *	absolute first, so that the entries do not depend on a later [cd].
 *
 * Results:
 *	None; a missing or unreadable directory is skipped.
 *
 * Side effects:
 *	See TclPkgMapLoad.
 *
 *----------------------------------------------------------------------
 */

static void
ReadDirectory(
    MapReader *readerPtr,
    Tcl_Obj *dirObj)
{
    Tcl_GlobTypeData types = {TCL_GLOB_TYPE_FILE, 0, NULL, NULL};
    Tcl_Obj *normObj, *filesObj, **filev, **sortv;
    Tcl_Size filec, i;

    normObj = Tcl_FSGetNormalizedPath(NULL, dirObj);
    if (normObj == NULL) {
	return;
    }
    Tcl_IncrRefCount(normObj);
    TclNewObj(filesObj);
    Tcl_IncrRefCount(filesObj);
    if (Tcl_FSMatchInDirectory(readerPtr->interp, filesObj, normObj, "*.map",
	    &types) == TCL_OK && TclListObjGetElements(NULL, filesObj, &filec,
	    &filev) == TCL_OK && filec > 0) {
	sortv = (Tcl_Obj **)Tcl_Alloc(filec * sizeof(Tcl_Obj *));
	memcpy(sortv, filev, filec * sizeof(Tcl_Obj *));
	qsort(sortv, filec, sizeof(Tcl_Obj *), CompareTails);
	for (i = 0; i < filec; i++) {
	    ReadFragment(readerPtr, normObj, sortv[i]);
	}
	Tcl_Free(sortv);
    }
    Tcl_DecrRefCount(filesObj);
    Tcl_DecrRefCount(normObj);
}

/*
 * Orders the paths of a directory's fragments by their last component, in
 * byte order (qsort).
 */

static int
CompareTails(
    const void *aPtr,
    const void *bPtr)
{
    const char *a = TclGetString(*(Tcl_Obj *const *)aPtr);
    const char *b = TclGetString(*(Tcl_Obj *const *)bPtr);
    const char *tail;

    tail = strrchr(a, '/');
    if (tail != NULL) {
	a = tail + 1;
    }
    tail = strrchr(b, '/');
    if (tail != NULL) {
	b = tail + 1;
    }
    return strcmp(a, b);
}

/*
 *----------------------------------------------------------------------
 *
 * ReadFragment --
 *
 *	Reads one fragment, as UTF-8 with any line ends; a byte order mark at
 *	its start is dropped. The bytes are read as they are and each line is
 *	decoded on its own, so that a line that is not valid UTF-8 is skipped
 *	and the lines after it still count.
 *
 * Results:
 *	None; a file that can't be opened is skipped.
 *
 * Side effects:
 *	See TclPkgMapLoad.
 *
 *----------------------------------------------------------------------
 */

static void
ReadFragment(
    MapReader *readerPtr,
    Tcl_Obj *dirObj,		/* The fragment's directory, absolute. */
    Tcl_Obj *fileObj)		/* The fragment. */
{
    Tcl_Interp *interp = readerPtr->interp;
    Tcl_Channel chan;
    Tcl_Encoding utf8;
    Tcl_DString ds;
    Tcl_Obj *lineObj;
    const unsigned char *bytes;
    Tcl_Size length;
    int first = 1;

    utf8 = Tcl_GetEncoding(NULL, "utf-8");
    if (utf8 == NULL) {
	return;
    }
    chan = Tcl_FSOpenFileChannel(interp, fileObj, "r", 0);
    if (chan == NULL) {
	Tcl_FreeEncoding(utf8);
	return;
    }

    /*
     * One character per byte; the line ends are bytes of their own in
     * UTF-8, so they are found as in the decoded text.
     */

    if (Tcl_SetChannelOption(interp, chan, "-encoding", "iso8859-1")
	    != TCL_OK || Tcl_SetChannelOption(interp, chan, "-translation",
		    "auto") != TCL_OK) {
	(void) Tcl_Close(NULL, chan);
	Tcl_FreeEncoding(utf8);
	return;
    }
    while (1) {
	TclNewObj(lineObj);
	Tcl_IncrRefCount(lineObj);
	if (Tcl_GetsObj(chan, lineObj) < 0) {
	    Tcl_DecrRefCount(lineObj);
	    break;
	}
	bytes = Tcl_GetBytesFromObj(NULL, lineObj, &length);
	if (bytes != NULL) {
	    if (first && length >= 3
		    && memcmp(bytes, "\xEF\xBB\xBF", 3) == 0) {
		bytes += 3;		/* U+FEFF, byte order mark. */
		length -= 3;
	    }
	    if (Tcl_ExternalToUtfDStringEx(NULL, utf8, (const char *) bytes,
		    length, TCL_ENCODING_PROFILE_STRICT, &ds, NULL) == TCL_OK) {
		RegisterLine(readerPtr, dirObj, Tcl_DStringValue(&ds));
	    }
	    Tcl_DStringFree(&ds);
	}
	first = 0;
	Tcl_DecrRefCount(lineObj);
    }
    (void) Tcl_Close(NULL, chan);
    Tcl_FreeEncoding(utf8);
}

/*
 *----------------------------------------------------------------------
 *
 * RegisterLine --
 *
 *	Registers the [package ifneeded] entry of one line of a fragment,
 *	unless it is blank, a comment, malformed, names a core module or a
 *	package of the core itself, or names a static package with its
 *	version. The script is built as a list, so that no character of the
 *	file name is substituted when it runs; [package ifneeded] checks the
 *	version.
 *
 * Results:
 *	None; an invalid line is skipped.
 *
 * Side effects:
 *	May define a [package ifneeded] entry and change the interpreter's
 *	result.
 *
 *----------------------------------------------------------------------
 */

static void
RegisterLine(
    MapReader *readerPtr,
    Tcl_Obj *dirObj,		/* The fragment's directory, absolute. */
    const char *line)
{
    Tcl_Obj *const *words = readerPtr->words;
    Tcl_Obj *objv[5], *scriptv[4], *fileObj, *relObj;
    const char **argv;
    Tcl_Size argc, scriptc;
    int i;

    while (TclIsSpaceProcM(*line)) {
	line++;
    }
    if (*line == '\0' || *line == '#') {
	return;
    }
    if (Tcl_SplitList(NULL, line, &argc, &argv) != TCL_OK) {
	return;
    }
    if (argc < 4 || argc > 5 || argv[3][0] == '\0') {
	goto done;
    }
    if (strcmp(argv[2], "load") == 0) {
	scriptv[0] = words[W_LOAD];
	scriptc = argc - 2;		/* load <file> ?<prefix>? */
    } else if (strcmp(argv[2], "source") == 0 && argc == 4) {
	scriptv[0] = words[W_SOURCE];
	scriptv[1] = words[W_ENCODING];
	scriptv[2] = words[W_UTF8];
	scriptc = 4;			/* source -encoding utf-8 <file> */
    } else {
	goto done;
    }
    for (i = 0; corePackages[i] != NULL; i++) {
	if (strcmp(argv[0], corePackages[i]) == 0) {
	    goto done;
	}
    }
#ifdef TCL_HAVE_CORE_MODULES
    if (TclFindCoreModule(argv[0]) != NULL) {
	goto done;
    }
#endif

#ifdef TCL_HAVE_STATIC_PACKAGES
    /*
     * A static module of the same version: the copy linked into the
     * application wins (it is registered again after a scan). Replacing it
     * takes a higher version.
     */

    if (TclIsStaticPackage(argv[0], argv[1])) {
	goto done;
    }
#endif

    fileObj = Tcl_NewStringObj(argv[3], TCL_AUTO_LENGTH);
    Tcl_IncrRefCount(fileObj);
    if (Tcl_FSGetPathType(fileObj) != TCL_PATH_ABSOLUTE) {
	relObj = fileObj;
	fileObj = Tcl_FSJoinToPath(dirObj, 1, &relObj);
	Tcl_IncrRefCount(fileObj);
	Tcl_DecrRefCount(relObj);
    }
    if (scriptc == 4) {
	scriptv[3] = fileObj;
    } else {
	scriptv[1] = fileObj;
	if (argc == 5) {
	    scriptv[2] = Tcl_NewStringObj(argv[4], TCL_AUTO_LENGTH);
	}
    }

    objv[0] = words[W_PACKAGE];
    objv[1] = words[W_IFNEEDED];
    objv[2] = Tcl_NewStringObj(argv[0], TCL_AUTO_LENGTH);
    objv[3] = Tcl_NewStringObj(argv[1], TCL_AUTO_LENGTH);
    objv[4] = Tcl_NewListObj(scriptc, scriptv);
    Tcl_DecrRefCount(fileObj);
    for (i = 2; i < 5; i++) {
	Tcl_IncrRefCount(objv[i]);
    }
    (void) Tcl_EvalObjv(readerPtr->interp, 5, objv, TCL_EVAL_GLOBAL);
    for (i = 2; i < 5; i++) {
	Tcl_DecrRefCount(objv[i]);
    }

  done:
    Tcl_Free((void *)argv);
}

#endif /* TCL_PKGMAP */
