/*
 * tclPkgMap.c --
 *
 *	The package map (the mtcl profile key pkgmap, TCL_PKGMAP): map
 *	fragments that Tcl_Init reads before init.tcl runs, so that the
 *	packages they name load without the script machinery of [package
 *	unknown]. A fragment is a file whose name ends in ".map"; each line
 *	is a Tcl list
 *
 *	    <package> <version> load <file> ?<prefix>?
 *	    <package> <version> source <file>
 *
 *	and yields [package ifneeded <package> <version> <script>], with the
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
 *	Each directory is parsed into a snapshot (MapDir, MapFragment: plain
 *	C strings, never changed once built), and the interpreter keeps a
 *	reference to the snapshots of its Tcl_Init (pkgMapDirs) until it is
 *	deleted. The entries are registered from them on first use: when a
 *	package of a name is first asked for (TclPkgMapMaterialize, called by
 *	the package code in tclPkg.c), the line that wins for each of its
 *	versions is registered, unless the interpreter has an entry of its
 *	own for that version or forgot the name with [package forget]. So an
 *	interpreter's entries are those of the fragments at its Tcl_Init,
 *	whatever changes afterwards. The static package check runs then too,
 *	so a static package recorded after Tcl_Init also wins.
 *
 *	A safe interpreter reads no fragments. A child of the Safe Base gets
 *	entries from its parent's snapshots, when [package require] is about
 *	to run its "package unknown" script, for files in its access path
 *	(TclPkgMapFromParent).
 *
 *	From the second read of the process on (child interpreters, other
 *	threads), the snapshots are kept in a cache shared by the process, so
 *	that later interpreters need neither glob nor open a file while
 *	nothing changed. Before a cached snapshot is used, its directory and
 *	fragments are stat'ed again: a changed modification time, change time
 *	(ctime), size or inode means read again. The change time catches what
 *	keeps the modification time: tar and package managers, cp -p,
 *	rsync -a, touch, chmod. A file or directory whose newer time is not at
 *	least two seconds older than the second in which it was stat'ed is not
 *	settled and is always read again (git's "racy" rule, with a margin for
 *	file systems whose clock lags or that round to two seconds, such as
 *	vfat), so that a change within the same second is not missed. The
 *	first read keeps nothing in the cache, so that a process with one
 *	interpreter has no cache (only that interpreter's own references).
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

#include "tclInt.h"

#ifdef TCL_PKGMAP

typedef struct {
    Tcl_Interp *interp;
    int useCache;		/* Not the first read of the process. */
} MapReader;

/*
 * A valid line of a fragment. The four strings are in one block that starts
 * at package; prefix is NULL when the line has none.
 */

typedef struct {
    char *package;
    const char *version;
    const char *file;		/* Absolute. */
    const char *prefix;
    int isSource;
} MapLine;

/*
 * What a stat said about a fragment or directory: what tells whether it
 * changed (SameStat).
 */

typedef struct {
    long long mtime;
    long long ctime;
    unsigned long long size;
    unsigned ino;
} MapStat;

/*
 * A fragment as read: its name (the last component of its path), what stat
 * said before it was read, and its valid lines. statSec is the time in
 * whole seconds taken just before that stat; the fragment is settled when
 * its times are old enough (IsSettled).
 */

typedef struct {
    size_t refCount;
    char *name;
    MapStat stat;
    long long statSec;
    int settled;
    Tcl_Size lineCount;
    MapLine *lines;
} MapFragment;

/*
 * A directory as read: its normalized path, its stat, and its fragments in
 * byte order of their names. It is settled when its times are old enough
 * (IsSettled), its glob worked and every fragment could be read.
 */

typedef struct {
    size_t refCount;
    char *path;
    MapStat stat;
    long long statSec;
    int settled;
    Tcl_Size fragCount;
    MapFragment **frags;
} MapDir;

/*
 * An interpreter's references to the snapshots its Tcl_Init read, in the
 * order read (Interp.pkgMapDirs). Each holds one reference count.
 */

typedef struct {
    Tcl_Size dirCount;
    MapDir *dirs[TCLFLEXARRAY];
} MapRefs;

/*
 * Packages that the core provides or registers itself, whatever modules the
 * build has: never taken from a map. TclOO is the alias that the core
 * registers for tcl::oo (::tcl::OoLoad, tclOOCore.c).
 */

static const char *const corePackages[] = {"Tcl", "tcl", "TclOO", NULL};

/*
 * The cache: the snapshots of the directories that the second and later
 * reads of the process saw, keyed by normalized path, most recently used
 * first. Bound both storage and lookup time when each child has its own
 * TCL_PKGMAP_PATH. The mutex guards
 * the list, pkgMapReads and every reference count; the snapshots themselves
 * are never changed once built, so they are read without it.
 */

#define PKGMAP_CACHE_LIMIT 16

typedef struct MapCacheEntry {
    MapDir *dirPtr;
    struct MapCacheEntry *nextPtr;
} MapCacheEntry;

static MapCacheEntry *pkgMapCache = NULL;
static size_t pkgMapReads = 0;
static size_t pkgMapFragmentReads = 0;	/* Fragments opened, for tests. */
TCL_DECLARE_MUTEX(pkgMapMutex)

static int		CompareTails(const void *aPtr, const void *bPtr);
static int		DirStillValid(const MapDir *dirPtr, Tcl_Obj *normObj);
static MapCacheEntry *	FindCacheEntry(const char *path, int create);
static int		IsSettled(const MapStat *statPtr, long long statSec);
static void		KeepDir(Tcl_Interp *interp, MapDir *dirPtr);
static int		LineSkipped(const MapLine *linePtr);
static void		RecordStat(MapStat *statPtr, const Tcl_StatBuf *bufPtr);
static int		SameStat(const MapStat *statPtr,
			    const Tcl_StatBuf *bufPtr);
static void		LoadDirectory(MapReader *readerPtr, Tcl_Obj *dirObj);
static int		ParseLine(Tcl_Obj *dirObj, const char *line,
			    MapLine *linePtr);
static MapDir *		ReadDirSnapshot(Tcl_Interp *interp, Tcl_Obj *normObj,
			    MapDir *oldPtr);
static MapFragment *	ReadFragment(Tcl_Interp *interp, Tcl_Obj *dirObj,
			    Tcl_Obj *fileObj, const char *name);
static void		RegisterLine(Tcl_Interp *interp,
			    const MapLine *linePtr, const char *file);
static void		RegisterLines(Tcl_Interp *interp,
			    const MapLine **lines, Tcl_Size count);
static Tcl_Obj *	SafeBasePath(Tcl_Interp *parent, Tcl_Obj *childObj,
			    const char *file);
static void		ReleaseDir(MapDir *dirPtr);
static void		ReleaseFragment(MapFragment *fragPtr);
static long long	StatNow(Tcl_Obj *pathObj, Tcl_StatBuf *bufPtr,
			    int *okPtr);
static const char *	TailOf(const char *path);

/*
 *----------------------------------------------------------------------
 *
 * TclPkgMapLoad --
 *
 *	Reads the map fragments (see the top of this file) and keeps the
 *	snapshots in the interpreter, whose entries TclPkgMapMaterialize
 *	registers on first use. Called by Tcl_Init once tcl_library is set,
 *	before init.tcl runs. Does nothing in a safe interpreter.
 *
 * Results:
 *	None; errors are ignored.
 *
 * Side effects:
 *	Replaces the interpreter's references to snapshots, those of an
 *	earlier call included (TclPkgMapRelease drops them). The interpreter
 *	state is kept.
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

    /*
     * A repeated Tcl_Init replaces the snapshots of the one before: names
     * not used yet get the entries of the latest.
     */

    TclPkgMapRelease((Interp *) interp);
    if (Tcl_IsSafe(interp)) {
	return;
    }
    reader.interp = interp;
    Tcl_MutexLock(&pkgMapMutex);
    reader.useCache = (pkgMapReads++ > 0);
    Tcl_MutexUnlock(&pkgMapMutex);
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
	LoadDirectory(&reader, dirObj);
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
	LoadDirectory(&reader, dirObj);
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
		LoadDirectory(&reader, dirObj);
		Tcl_DecrRefCount(dirObj);
	    }
	    if (*end == ':') {
		end++;
	    }
	}
	Tcl_DecrRefCount(pathObj);
    }

    (void) Tcl_RestoreInterpState(interp, state);
}

/*
 *----------------------------------------------------------------------
 *
 * LoadDirectory --
 *
 *	Reads one directory into a snapshot that the interpreter keeps
 *	(KeepDir). The directory is made absolute first, so that the entries
 *	do not depend on a later [cd].
 *	Except in the first read of the process, the snapshot comes from the
 *	cache when it is still valid; otherwise it is read again, reusing
 *	the fragments that are still valid, and replaces the cached one.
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
LoadDirectory(
    MapReader *readerPtr,
    Tcl_Obj *dirObj)
{
    Tcl_Obj *normObj;
    MapDir *dirPtr, *oldPtr = NULL;
    MapCacheEntry *entryPtr;
    const char *path;

    normObj = Tcl_FSGetNormalizedPath(NULL, dirObj);
    if (normObj == NULL) {
	return;
    }
    Tcl_IncrRefCount(normObj);
    path = TclGetString(normObj);
    if (readerPtr->useCache) {
	Tcl_MutexLock(&pkgMapMutex);
	entryPtr = FindCacheEntry(path, 0);
	if (entryPtr != NULL) {
	    oldPtr = entryPtr->dirPtr;
	    oldPtr->refCount++;
	}
	Tcl_MutexUnlock(&pkgMapMutex);
    }
    if (oldPtr != NULL && DirStillValid(oldPtr, normObj)) {
	dirPtr = oldPtr;
    } else {
	dirPtr = ReadDirSnapshot(readerPtr->interp, normObj, oldPtr);
	Tcl_MutexLock(&pkgMapMutex);
	if (readerPtr->useCache) {
	    /*
	     * Looked up again: another thread may have replaced the entry
	     * meanwhile. The later replacement wins; both are correct.
	     */

	    entryPtr = FindCacheEntry(path, dirPtr != NULL);
	    if (dirPtr != NULL) {
		dirPtr->refCount++;
		if (entryPtr->dirPtr != NULL) {
		    ReleaseDir(entryPtr->dirPtr);
		}
		entryPtr->dirPtr = dirPtr;
	    } else if (entryPtr != NULL) {
		pkgMapCache = entryPtr->nextPtr;
		ReleaseDir(entryPtr->dirPtr);
		Tcl_Free(entryPtr);
	    }
	}
	if (oldPtr != NULL) {
	    ReleaseDir(oldPtr);
	}
	Tcl_MutexUnlock(&pkgMapMutex);
    }
    Tcl_DecrRefCount(normObj);
    if (dirPtr != NULL) {
	KeepDir(readerPtr->interp, dirPtr);
    }
}

/*
 * KeepDir --
 *
 *	Adds a snapshot to the interpreter's references (Interp.pkgMapDirs),
 *	taking over the caller's reference count; one without lines is
 *	released instead.
 */

static void
KeepDir(
    Tcl_Interp *interp,
    MapDir *dirPtr)
{
    Interp *iPtr = (Interp *) interp;
    MapRefs *refsPtr = (MapRefs *) iPtr->pkgMapDirs;
    Tcl_Size count = (refsPtr != NULL) ? refsPtr->dirCount : 0, f;

    for (f = 0; f < dirPtr->fragCount; f++) {
	if (dirPtr->frags[f]->lineCount > 0) {
	    break;
	}
    }
    if (f == dirPtr->fragCount) {
	Tcl_MutexLock(&pkgMapMutex);
	ReleaseDir(dirPtr);
	Tcl_MutexUnlock(&pkgMapMutex);
	return;
    }

    refsPtr = (MapRefs *)Tcl_Realloc(refsPtr,
	    offsetof(MapRefs, dirs) + (count + 1) * sizeof(MapDir *));
    refsPtr->dirs[count] = dirPtr;
    refsPtr->dirCount = count + 1;
    iPtr->pkgMapDirs = refsPtr;
}

/*
 *----------------------------------------------------------------------
 *
 * TclPkgMapRelease --
 *
 *	Drops the interpreter's references to its snapshots. Called by
 *	TclFreePackageInfo when the interpreter is deleted.
 *
 * Results:
 *	None.
 *
 * Side effects:
 *	A snapshot that nothing else holds (neither the cache nor another
 *	interpreter) is freed.
 *
 *----------------------------------------------------------------------
 */

void
TclPkgMapRelease(
    Interp *iPtr)
{
    MapRefs *refsPtr = (MapRefs *) iPtr->pkgMapDirs;
    Tcl_Size d;

    if (refsPtr == NULL) {
	return;
    }
    iPtr->pkgMapDirs = NULL;
    Tcl_MutexLock(&pkgMapMutex);
    for (d = 0; d < refsPtr->dirCount; d++) {
	ReleaseDir(refsPtr->dirs[d]);
    }
    Tcl_MutexUnlock(&pkgMapMutex);
    Tcl_Free(refsPtr);
}

/*
 * FindCacheEntry --
 *
 *	Move a hit to the front. On a miss return NULL unless create is
 *	set, in which case return a new entry at the front, recycling the
 *	least recently used entry if full. The caller holds the mutex and
 *	replaces the returned entry's snapshot on creation or refresh.
 */

static MapCacheEntry *
FindCacheEntry(
    const char *path,
    int create)
{
    MapCacheEntry **linkPtr = &pkgMapCache, *entryPtr;
    int count = 0;

    while ((entryPtr = *linkPtr) != NULL) {
	if (strcmp(entryPtr->dirPtr->path, path) == 0) {
	    break;
	}
	if (++count == PKGMAP_CACHE_LIMIT && create) {
	    break;		/* Reuse the tail. */
	}
	linkPtr = &entryPtr->nextPtr;
    }
    if (entryPtr != NULL) {
	*linkPtr = entryPtr->nextPtr;
    } else if (create) {
	entryPtr = (MapCacheEntry *)Tcl_Alloc(sizeof(MapCacheEntry));
	entryPtr->dirPtr = NULL;
    } else {
	return NULL;
    }
    entryPtr->nextPtr = pkgMapCache;
    pkgMapCache = entryPtr;
    return entryPtr;
}

/*
 *----------------------------------------------------------------------
 *
 * DirStillValid --
 *
 *	Tells whether a cached snapshot still describes the directory: it
 *	and every fragment in it are settled, and a new stat gives the same
 *	times, sizes and inodes. A file added or removed changes the
 *	directory's times.
 *
 * Results:
 *	1 if the snapshot can be used as it is, else 0.
 *
 * Side effects:
 *	None besides the stats.
 *
 *----------------------------------------------------------------------
 */

static int
DirStillValid(
    const MapDir *dirPtr,
    Tcl_Obj *normObj)
{
    Tcl_StatBuf buf;
    Tcl_Obj *nameObj, *fileObj;
    const MapFragment *fragPtr;
    Tcl_Size f;
    int ok;

    if (!dirPtr->settled || Tcl_FSStat(normObj, &buf) != 0
	    || !SameStat(&dirPtr->stat, &buf)) {
	return 0;
    }
    for (f = 0; f < dirPtr->fragCount; f++) {
	fragPtr = dirPtr->frags[f];
	if (!fragPtr->settled) {
	    return 0;
	}
	nameObj = Tcl_NewStringObj(fragPtr->name, TCL_AUTO_LENGTH);
	Tcl_IncrRefCount(nameObj);
	fileObj = Tcl_FSJoinToPath(normObj, 1, &nameObj);
	Tcl_IncrRefCount(fileObj);
	ok = Tcl_FSStat(fileObj, &buf) == 0 && SameStat(&fragPtr->stat, &buf);
	Tcl_DecrRefCount(fileObj);
	Tcl_DecrRefCount(nameObj);
	if (!ok) {
	    return 0;
	}
    }
    return 1;
}

/*
 * TclPkgMapFragmentReads --
 *
 *	The number of fragments the process has opened and read (the test
 *	command testpkgmapreads).
 */

size_t
TclPkgMapFragmentReads(void)
{
    size_t reads;

    Tcl_MutexLock(&pkgMapMutex);
    reads = pkgMapFragmentReads;
    Tcl_MutexUnlock(&pkgMapMutex);
    return reads;
}

/*
 *----------------------------------------------------------------------
 *
 * TclFinalizePkgMap --
 *
 *	Frees the cache. Called by Tcl_Finalize.
 *
 * Results:
 *	None.
 *
 * Side effects:
 *	The next read is again the first of the process.
 *
 *----------------------------------------------------------------------
 */

void
TclFinalizePkgMap(void)
{
    MapCacheEntry *entryPtr;

    Tcl_MutexLock(&pkgMapMutex);
    while (pkgMapCache != NULL) {
	entryPtr = pkgMapCache;
	pkgMapCache = entryPtr->nextPtr;
	ReleaseDir(entryPtr->dirPtr);
	Tcl_Free(entryPtr);
    }
    pkgMapReads = 0;
    Tcl_MutexUnlock(&pkgMapMutex);
    Tcl_MutexFinalize(&pkgMapMutex);
}

/*
 * StatNow --
 *
 *	Returns the current time in whole seconds, taken just before it stats
 *	pathObj into *bufPtr; *okPtr tells whether the stat worked.
 */

static long long
StatNow(
    Tcl_Obj *pathObj,
    Tcl_StatBuf *bufPtr,
    int *okPtr)
{
    Tcl_Time now;

    Tcl_GetTime(&now);
    *okPtr = (Tcl_FSStat(pathObj, bufPtr) == 0);
    return now.sec;
}

/*
 *----------------------------------------------------------------------
 *
 * ReadDirSnapshot --
 *
 *	Reads a directory's fragments, the regular files whose names end in
 *	".map", in byte order of their names. A fragment of oldPtr (may be
 *	NULL) that is settled and has the same times, size and inode is
 *	taken over instead of being read again.
 *
 * Results:
 *	A new snapshot with a reference count of 1, or NULL when the
 *	directory is missing or can't be stat'ed and has no fragments.
 *
 * Side effects:
 *	None besides reading files.
 *
 *----------------------------------------------------------------------
 */

static MapDir *
ReadDirSnapshot(
    Tcl_Interp *interp,
    Tcl_Obj *normObj,		/* The directory, normalized. */
    MapDir *oldPtr)
{
    Tcl_GlobTypeData types = {TCL_GLOB_TYPE_FILE, 0, NULL, NULL};
    Tcl_Obj *filesObj, **filev, **sortv;
    Tcl_StatBuf buf;
    Tcl_Size filec = 0, i, j;
    MapDir *dirPtr;
    MapFragment *fragPtr;
    const char *name, *path;
    Tcl_Size pathLen;
    int statOk, fragOk, globOk;
    long long statSec;

    /*
     * A glob in zipfs walks the whole archive, even for a missing
     * pkgmap.d. Leave no snapshot so the next interpreter checks again.
     */

    statSec = StatNow(normObj, &buf, &statOk);
    if (!statOk && Tcl_GetErrno() == ENOENT) {
	return NULL;
    }

    dirPtr = (MapDir *)Tcl_Alloc(sizeof(MapDir));
    dirPtr->refCount = 1;
    path = Tcl_GetStringFromObj(normObj, &pathLen);
    dirPtr->path = (char *)Tcl_Alloc(pathLen + 1);
    memcpy(dirPtr->path, path, pathLen + 1);
    dirPtr->statSec = statSec;
    memset(&dirPtr->stat, 0, sizeof(MapStat));
    if (statOk) {
	RecordStat(&dirPtr->stat, &buf);
    }
    dirPtr->settled = statOk && IsSettled(&dirPtr->stat, dirPtr->statSec);
    dirPtr->fragCount = 0;
    dirPtr->frags = NULL;

    TclNewObj(filesObj);
    Tcl_IncrRefCount(filesObj);
    globOk = Tcl_FSMatchInDirectory(interp, filesObj, normObj, "*.map",
	    &types) == TCL_OK && TclListObjGetElements(NULL, filesObj, &filec,
	    &filev) == TCL_OK;
    if (!globOk) {
	dirPtr->settled = 0;
    } else if (filec > 0) {
	sortv = (Tcl_Obj **)Tcl_Alloc(filec * sizeof(Tcl_Obj *));
	memcpy(sortv, filev, filec * sizeof(Tcl_Obj *));
	qsort(sortv, filec, sizeof(Tcl_Obj *), CompareTails);
	dirPtr->frags = (MapFragment **)Tcl_Alloc(filec * sizeof(MapFragment *));
	for (i = 0; i < filec; i++) {
	    name = TailOf(TclGetString(sortv[i]));
	    fragPtr = NULL;
	    for (j = 0; oldPtr != NULL && j < oldPtr->fragCount; j++) {
		MapFragment *oldFragPtr = oldPtr->frags[j];

		if (strcmp(oldFragPtr->name, name) == 0) {
		    if (oldFragPtr->settled && (StatNow(sortv[i], &buf,
			    &fragOk), fragOk)
			    && SameStat(&oldFragPtr->stat, &buf)) {
			fragPtr = oldFragPtr;
			Tcl_MutexLock(&pkgMapMutex);
			fragPtr->refCount++;
			Tcl_MutexUnlock(&pkgMapMutex);
		    }
		    break;
		}
	    }
	    if (fragPtr == NULL) {
		fragPtr = ReadFragment(interp, normObj, sortv[i], name);
	    }
	    if (fragPtr == NULL) {
		dirPtr->settled = 0;
	    } else {
		dirPtr->frags[dirPtr->fragCount++] = fragPtr;
	    }
	}
	Tcl_Free(sortv);
    }
    Tcl_DecrRefCount(filesObj);
    if (!statOk && dirPtr->fragCount == 0) {
	Tcl_MutexLock(&pkgMapMutex);
	ReleaseDir(dirPtr);
	Tcl_MutexUnlock(&pkgMapMutex);
	return NULL;
    }
    return dirPtr;
}

/*
 * RecordStat, SameStat, IsSettled --
 *
 *	Keep what a stat said; tell whether a new stat says the same; tell
 *	whether a file or directory is settled: its newer time is at least two
 *	seconds older than statSec, the second in which it was stat'ed (the
 *	time is taken before the stat). File times can lag the clock by a
 *	tick, and vfat rounds them down to two seconds.
 */

static void
RecordStat(
    MapStat *statPtr,
    const Tcl_StatBuf *bufPtr)
{
    statPtr->mtime = Tcl_GetModificationTimeFromStat(bufPtr);
    statPtr->ctime = Tcl_GetChangeTimeFromStat(bufPtr);
    statPtr->size = Tcl_GetSizeFromStat(bufPtr);
    statPtr->ino = Tcl_GetFSInodeFromStat(bufPtr);
}

static int
SameStat(
    const MapStat *statPtr,
    const Tcl_StatBuf *bufPtr)
{
    return Tcl_GetModificationTimeFromStat(bufPtr) == statPtr->mtime
	    && Tcl_GetChangeTimeFromStat(bufPtr) == statPtr->ctime
	    && Tcl_GetSizeFromStat(bufPtr) == statPtr->size
	    && Tcl_GetFSInodeFromStat(bufPtr) == statPtr->ino;
}

static int
IsSettled(
    const MapStat *statPtr,
    long long statSec)
{
    long long newer = (statPtr->ctime > statPtr->mtime)
	    ? statPtr->ctime : statPtr->mtime;

    return newer < statSec - 1;
}

/*
 * TailOf --
 *
 *	The last component of a path.
 */

static const char *
TailOf(
    const char *path)
{
    const char *tail = strrchr(path, '/');

    return (tail != NULL) ? tail + 1 : path;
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
    return strcmp(TailOf(TclGetString(*(Tcl_Obj *const *)aPtr)),
	    TailOf(TclGetString(*(Tcl_Obj *const *)bPtr)));
}

/*
 *----------------------------------------------------------------------
 *
 * ReadFragment --
 *
 *	Reads one fragment, as UTF-8 with any line ends; a byte order mark at
 *	its start is dropped. The bytes are read as they are and each line is
 *	decoded on its own, so that a line that is not valid UTF-8 is skipped
 *	and the lines after it still count. The fragment is stat'ed before it
 *	is read.
 *
 * Results:
 *	A new fragment with a reference count of 1, or NULL when the file
 *	can't be stat'ed or opened.
 *
 * Side effects:
 *	None besides reading the file.
 *
 *----------------------------------------------------------------------
 */

static MapFragment *
ReadFragment(
    Tcl_Interp *interp,
    Tcl_Obj *dirObj,		/* The fragment's directory, absolute. */
    Tcl_Obj *fileObj,		/* The fragment. */
    const char *name)		/* Its last component. */
{
    Tcl_Channel chan;
    Tcl_Encoding utf8;
    Tcl_DString ds;
    Tcl_StatBuf buf;
    Tcl_Obj *lineObj;
    MapFragment *fragPtr;
    MapLine line;
    const unsigned char *bytes;
    Tcl_Size length, room = 0;
    long long statSec;
    int first = 1, statOk;

    statSec = StatNow(fileObj, &buf, &statOk);
    if (!statOk) {
	return NULL;
    }
    utf8 = Tcl_GetEncoding(NULL, "utf-8");
    if (utf8 == NULL) {
	return NULL;
    }
    chan = Tcl_FSOpenFileChannel(interp, fileObj, "r", 0);
    if (chan == NULL) {
	Tcl_FreeEncoding(utf8);
	return NULL;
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
	return NULL;
    }

    Tcl_MutexLock(&pkgMapMutex);
    pkgMapFragmentReads++;
    Tcl_MutexUnlock(&pkgMapMutex);
    fragPtr = (MapFragment *)Tcl_Alloc(sizeof(MapFragment));
    fragPtr->refCount = 1;
    length = strlen(name);
    fragPtr->name = (char *)Tcl_Alloc(length + 1);
    memcpy(fragPtr->name, name, length + 1);
    RecordStat(&fragPtr->stat, &buf);
    fragPtr->statSec = statSec;
    fragPtr->settled = IsSettled(&fragPtr->stat, statSec);
    fragPtr->lineCount = 0;
    fragPtr->lines = NULL;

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
		    length, TCL_ENCODING_PROFILE_STRICT, &ds, NULL) == TCL_OK
		    && ParseLine(dirObj, Tcl_DStringValue(&ds), &line)) {
		if (fragPtr->lineCount == room) {
		    room = room ? 2 * room : 4;
		    fragPtr->lines = (MapLine *)Tcl_Realloc(fragPtr->lines,
			    room * sizeof(MapLine));
		}
		fragPtr->lines[fragPtr->lineCount++] = line;
	    }
	    Tcl_DStringFree(&ds);
	}
	first = 0;
	Tcl_DecrRefCount(lineObj);
    }
    (void) Tcl_Close(NULL, chan);
    Tcl_FreeEncoding(utf8);
    if (fragPtr->lineCount == 0) {
	Tcl_Free(fragPtr->lines);	/* Kept in the cache: no spare room. */
	fragPtr->lines = NULL;
    } else if (fragPtr->lineCount < room) {
	fragPtr->lines = (MapLine *)Tcl_Realloc(fragPtr->lines,
		fragPtr->lineCount * sizeof(MapLine));
    }
    return fragPtr;
}

/*
 *----------------------------------------------------------------------
 *
 * ParseLine --
 *
 *	Parses one line of a fragment, unless it is blank, a comment or
 *	malformed. A relative file is joined to the fragment's directory.
 *
 * Results:
 *	1 and *linePtr filled (its strings in one new block at
 *	linePtr->package) for a valid line, else 0.
 *
 * Side effects:
 *	None.
 *
 *----------------------------------------------------------------------
 */

static int
ParseLine(
    Tcl_Obj *dirObj,		/* The fragment's directory, absolute. */
    const char *line,
    MapLine *linePtr)
{
    Tcl_Obj *fileObj, *relObj;
    const char **argv, *file;
    Tcl_Size argc, len[4], fileLen;
    char *block;
    int isSource, ok = 0;

    while (TclIsSpaceProcM(*line)) {
	line++;
    }
    if (*line == '\0' || *line == '#') {
	return 0;
    }
    if (Tcl_SplitList(NULL, line, &argc, &argv) != TCL_OK) {
	return 0;
    }
    if (argc < 4 || argc > 5 || argv[3][0] == '\0') {
	goto done;
    }
    if (strcmp(argv[2], "load") == 0) {
	isSource = 0;
    } else if (strcmp(argv[2], "source") == 0 && argc == 4) {
	isSource = 1;
    } else {
	goto done;
    }

    fileObj = Tcl_NewStringObj(argv[3], TCL_AUTO_LENGTH);
    Tcl_IncrRefCount(fileObj);
    if (Tcl_FSGetPathType(fileObj) != TCL_PATH_ABSOLUTE) {
	relObj = fileObj;
	fileObj = Tcl_FSJoinToPath(dirObj, 1, &relObj);
	Tcl_IncrRefCount(fileObj);
	Tcl_DecrRefCount(relObj);
    }
    file = Tcl_GetStringFromObj(fileObj, &fileLen);

    len[0] = strlen(argv[0]) + 1;
    len[1] = strlen(argv[1]) + 1;
    len[2] = fileLen + 1;
    len[3] = (argc == 5) ? (Tcl_Size) strlen(argv[4]) + 1 : 0;
    block = (char *)Tcl_Alloc(len[0] + len[1] + len[2] + len[3]);
    linePtr->package = block;
    memcpy(block, argv[0], len[0]);
    block += len[0];
    linePtr->version = block;
    memcpy(block, argv[1], len[1]);
    block += len[1];
    linePtr->file = block;
    memcpy(block, file, len[2]);
    block += len[2];
    linePtr->prefix = NULL;
    if (argc == 5) {
	linePtr->prefix = block;
	memcpy(block, argv[4], len[3]);
    }
    linePtr->isSource = isSource;
    Tcl_DecrRefCount(fileObj);
    ok = 1;

  done:
    Tcl_Free((void *)argv);
    return ok;
}

/*
 * LineSkipped --
 *
 *	Tells whether a line is never registered: it names a package of the
 *	core itself or a core module of this build, or a static package with
 *	its version (the copy linked into the application wins; it is
 *	registered again after a scan; replacing it takes a higher version).
 *	The static check is made at each call, so a static package recorded
 *	after Tcl_Init counts too.
 */

static int
LineSkipped(
    const MapLine *linePtr)
{
    int i;

    for (i = 0; corePackages[i] != NULL; i++) {
	if (strcmp(linePtr->package, corePackages[i]) == 0) {
	    return 1;
	}
    }
#ifdef TCL_HAVE_CORE_MODULES
    if (TclFindCoreModule(linePtr->package) != NULL) {
	return 1;
    }
#endif
#ifdef TCL_HAVE_STATIC_PACKAGES
    if (TclIsStaticPackage(linePtr->package, linePtr->version)) {
	return 1;
    }
#endif
    return 0;
}

/*
 *----------------------------------------------------------------------
 *
 * TclPkgMapDeclares --
 *
 *	Tells whether the interpreter's snapshots have a line for a package
 *	name that is not skipped (LineSkipped): the package code tracks a
 *	[package forget] of such a name (tclPkg.c, IsBuiltinPackage).
 *
 * Results:
 *	1 if they have, else 0.
 *
 * Side effects:
 *	None.
 *
 *----------------------------------------------------------------------
 */

int
TclPkgMapDeclares(
    Tcl_Interp *interp,
    const char *name)
{
    const MapRefs *refsPtr = (const MapRefs *) ((Interp *) interp)->pkgMapDirs;
    const MapDir *dirPtr;
    const MapFragment *fragPtr;
    Tcl_Size d, f, l;

    for (d = 0; refsPtr != NULL && d < refsPtr->dirCount; d++) {
	dirPtr = refsPtr->dirs[d];
	for (f = 0; f < dirPtr->fragCount; f++) {
	    fragPtr = dirPtr->frags[f];
	    for (l = 0; l < fragPtr->lineCount; l++) {
		if (strcmp(fragPtr->lines[l].package, name) == 0
			&& !LineSkipped(&fragPtr->lines[l])) {
		    return 1;
		}
	    }
	}
    }
    return 0;
}

/*
 *----------------------------------------------------------------------
 *
 * TclPkgMapMaterialize --
 *
 *	Registers the [package ifneeded] entries of the interpreter's
 *	snapshots for a package name (NULL: for every name): for each name
 *	and version, the line that wins under the order of the snapshots
 *	(directories in order, fragments in byte order, the last line wins),
 *	unless the line is skipped (LineSkipped) or the interpreter has
 *	forgotten the name or has an entry of its own for that version
 *	(TclPkgBuiltinGap, tclPkg.c). Called by the package code
 *	(MaterializePackage) wherever it reads the package table for a name.
 *
 *	The verdict is the same for all lines of a name whose versions
 *	compare equal, and it is taken for every line before any is
 *	registered; the lines left are registered in order, so that the
 *	later one replaces the earlier one as [package ifneeded] does, and an
 *	earlier line never blocks a later one.
 *
 * Results:
 *	None; an entry that fails is skipped.
 *
 * Side effects:
 *	May define [package ifneeded] entries. The interpreter state is kept.
 *
 *----------------------------------------------------------------------
 */

void
TclPkgMapMaterialize(
    Tcl_Interp *interp,
    const char *name)		/* Package name, or NULL for all. */
{
    const MapRefs *refsPtr = (const MapRefs *) ((Interp *) interp)->pkgMapDirs;
    const MapDir *dirPtr;
    const MapFragment *fragPtr;
    const MapLine *linePtr, **lines = NULL;
    Tcl_Size d, f, l, count = 0, room = 0;

    for (d = 0; refsPtr != NULL && d < refsPtr->dirCount; d++) {
	dirPtr = refsPtr->dirs[d];
	for (f = 0; f < dirPtr->fragCount; f++) {
	    fragPtr = dirPtr->frags[f];
	    for (l = 0; l < fragPtr->lineCount; l++) {
		linePtr = &fragPtr->lines[l];
		if ((name != NULL && strcmp(linePtr->package, name) != 0)
			|| LineSkipped(linePtr) || !TclPkgBuiltinGap(interp,
			linePtr->package, linePtr->version)) {
		    continue;
		}
		if (count == room) {
		    room = room ? 2 * room : 4;
		    lines = (const MapLine **)Tcl_Realloc((void *) lines,
			    room * sizeof(const MapLine *));
		}
		lines[count++] = linePtr;
	    }
	}
    }
    if (count > 0) {
	RegisterLines(interp, lines, count);
    }
    Tcl_Free((void *) lines);
}

/*
 * RegisterLines, RegisterLine --
 *
 *	Register the [package ifneeded] entries of the lines, in order, or of
 *	one line with the given name of its file, in C (TclPkgSetIfNeeded),
 *	not through the command [package]; an invalid version is skipped. The
 *	script is built as a list, so that no character of the file name is
 *	substituted when it runs. The references to the snapshots that hold
 *	the lines are kept by the interpreter until it is deleted, or by
 *	TclPkgMapFromParent.
 */

static void
RegisterLines(
    Tcl_Interp *interp,
    const MapLine **lines,
    Tcl_Size count)
{
    Tcl_Size l;

    for (l = 0; l < count; l++) {
	RegisterLine(interp, lines[l], lines[l]->file);
    }
}

static void
RegisterLine(
    Tcl_Interp *interp,
    const MapLine *linePtr,
    const char *file)
{
    Tcl_DString script;

    Tcl_DStringInit(&script);
    if (linePtr->isSource) {
	/* source -encoding utf-8 <file> */
	Tcl_DStringAppendElement(&script, "source");
	Tcl_DStringAppendElement(&script, "-encoding");
	Tcl_DStringAppendElement(&script, "utf-8");
	Tcl_DStringAppendElement(&script, file);
    } else {
	/* load <file> ?<prefix>? */
	Tcl_DStringAppendElement(&script, "load");
	Tcl_DStringAppendElement(&script, file);
	if (linePtr->prefix != NULL) {
	    Tcl_DStringAppendElement(&script, linePtr->prefix);
	}
    }
    TclPkgSetIfNeeded(interp, linePtr->package, linePtr->version,
	    Tcl_DStringValue(&script));
    Tcl_DStringFree(&script);
}

/*
 *----------------------------------------------------------------------
 *
 * TclPkgMapFromParent --
 *
 *	Registers the [package ifneeded] entries that a child of the Safe
 *	Base (library/safe.tcl) gets from the package map of its parent, for
 *	one package name. A safe interpreter has no snapshots of its own;
 *	[package require] calls this just before the "package unknown"
 *	script, whose scan it saves.
 *
 *	Only a line whose file lies directly in a directory of the child's
 *	access path counts, and the entry names the file by the token of that
 *	directory (SafeBasePath), so the child learns no real path. The entry
 *	runs in the child, through the aliases "source" and "load" with all
 *	their checks: the child could have written it itself. The order of
 *	the lines and the entries that stay are as in TclPkgMapMaterialize.
 *
 *	The parent may run any script meanwhile (a trace, a replaced Safe
 *	Base command), so both interpreters are preserved and the snapshots
 *	are held here.
 *
 * Results:
 *	1 if it registered an entry, else 0: always for an interpreter that
 *	is not safe, whose parent is safe or that the Safe Base of its parent
 *	does not manage.
 *
 * Side effects:
 *	May define [package ifneeded] entries. The state of both interpreters
 *	is kept.
 *
 *----------------------------------------------------------------------
 */

int
TclPkgMapFromParent(
    Tcl_Interp *interp,
    const char *name)		/* Package name. */
{
    Tcl_Interp *parent = Tcl_GetParent(interp);
    const MapRefs *parentRefsPtr;
    MapRefs *refsPtr;
    const MapFragment *fragPtr;
    const MapLine *linePtr, **lines = NULL;
    Tcl_InterpState state;
    Tcl_Obj *childObj, *fileObj, *entriesObj;
    Tcl_Size d, f, l, size, count = 0, room = 0;
    int registered = 0;

    if (!Tcl_IsSafe(interp) || parent == NULL || Tcl_IsSafe(parent)
	    || Tcl_InterpDeleted(parent) || !TclPkgMapDeclares(parent, name)) {
	return 0;
    }

    Tcl_Preserve(interp);
    Tcl_Preserve(parent);
    parentRefsPtr = (const MapRefs *) ((Interp *) parent)->pkgMapDirs;
    size = offsetof(MapRefs, dirs) + parentRefsPtr->dirCount * sizeof(MapDir *);
    refsPtr = (MapRefs *)Tcl_Alloc(size);
    memcpy(refsPtr, parentRefsPtr, size);
    Tcl_MutexLock(&pkgMapMutex);
    for (d = 0; d < refsPtr->dirCount; d++) {
	refsPtr->dirs[d]->refCount++;
    }
    Tcl_MutexUnlock(&pkgMapMutex);
    state = Tcl_SaveInterpState(parent, TCL_OK);
    TclNewObj(entriesObj);
    Tcl_IncrRefCount(entriesObj);

    if (Tcl_GetInterpPath(parent, interp) != TCL_OK) {
	goto done;
    }
    childObj = Tcl_GetObjResult(parent);
    Tcl_IncrRefCount(childObj);

    /*
     * As in TclPkgMapMaterialize, the verdict is taken for every line
     * before any is registered.
     */

    for (d = 0; d < refsPtr->dirCount; d++) {
	for (f = 0; f < refsPtr->dirs[d]->fragCount; f++) {
	    fragPtr = refsPtr->dirs[d]->frags[f];
	    for (l = 0; l < fragPtr->lineCount; l++) {
		linePtr = &fragPtr->lines[l];
		if (strcmp(linePtr->package, name) != 0 || LineSkipped(linePtr)
			|| !TclPkgBuiltinGap(interp, name, linePtr->version)) {
		    continue;
		}
		fileObj = SafeBasePath(parent, childObj, linePtr->file);
		if (Tcl_InterpDeleted(interp) || Tcl_InterpDeleted(parent)) {
		    if (fileObj != NULL) {
			Tcl_DecrRefCount(fileObj);
		    }
		    count = 0;
		    goto addEntries;
		}
		if (fileObj == NULL) {
		    continue;
		}
		Tcl_ListObjAppendElement(NULL, entriesObj, fileObj);
		Tcl_DecrRefCount(fileObj);
		if (count == room) {
		    room = room ? 2 * room : 4;
		    lines = (const MapLine **)Tcl_Realloc((void *) lines,
			    room * sizeof(const MapLine *));
		}
		lines[count++] = linePtr;
	    }
	}
    }

  addEntries:
    for (l = 0; l < count; l++) {
	Tcl_ListObjIndex(NULL, entriesObj, l, &fileObj);
	RegisterLine(interp, lines[l], TclGetString(fileObj));
	registered = 1;
    }
    Tcl_Free((void *) lines);
    Tcl_DecrRefCount(childObj);

  done:
    Tcl_DecrRefCount(entriesObj);
    (void) Tcl_RestoreInterpState(parent, state);
    Tcl_MutexLock(&pkgMapMutex);
    for (d = 0; d < refsPtr->dirCount; d++) {
	ReleaseDir(refsPtr->dirs[d]);
    }
    Tcl_MutexUnlock(&pkgMapMutex);
    Tcl_Free(refsPtr);
    Tcl_Release(parent);
    Tcl_Release(interp);
    return registered;
}

/*
 * SafeBasePath --
 *
 *	The name by which a child of the Safe Base knows a file: the token of
 *	the file's directory, from ::safe::interpFindInAccessPath in the
 *	parent, and the file's last component. The directory is looked up as
 *	it is and then normalized, since the access path holds what its user
 *	wrote. NULL when it is not in the access path, the child is not one
 *	of the Safe Base, or the Safe Base is not loaded (it is not loaded
 *	for this). Keeps the parent's result and error state. The caller owns
 *	a reference to the object returned.
 */

static Tcl_Obj *
SafeBasePath(
    Tcl_Interp *parent,
    Tcl_Obj *childObj,		/* The child's path in the parent. */
    const char *file)		/* Absolute. */
{
    static const char findCmd[] = "::safe::interpFindInAccessPath";
    const char *tail = TailOf(file);
    Tcl_Obj *objv[3], *dirObj, *normObj, *resultObj = NULL;
    Tcl_InterpState state;
    int i;

    if (*tail == '\0' || tail == file) {
	return NULL;
    }
    dirObj = Tcl_NewStringObj(file, (tail - 1 > file) ? tail - 1 - file : 1);
    Tcl_IncrRefCount(dirObj);

    /*
     * The normalized path belongs to the internal representation of dirObj,
     * which the parent's command may change.
     */

    normObj = Tcl_FSGetNormalizedPath(NULL, dirObj);
    if (normObj != NULL) {
	Tcl_IncrRefCount(normObj);
    }
    objv[0] = Tcl_NewStringObj(findCmd, TCL_AUTO_LENGTH);
    Tcl_IncrRefCount(objv[0]);
    objv[1] = childObj;
    for (i = 0; i < 2 && resultObj == NULL; i++) {
	if (i == 1 && (normObj == NULL || strcmp(TclGetString(normObj),
		TclGetString(dirObj)) == 0)) {
	    break;
	}
	if (Tcl_InterpDeleted(parent)
		|| Tcl_FindCommand(parent, findCmd, NULL, 0) == NULL) {
	    break;
	}
	objv[2] = (i == 0) ? dirObj : normObj;

	/*
	 * Restored after each call: the next one would otherwise copy the
	 * error of this one to the parent's ::errorInfo and ::errorCode.
	 */

	state = Tcl_SaveInterpState(parent, TCL_OK);
	if (Tcl_EvalObjv(parent, 3, objv, TCL_EVAL_GLOBAL) == TCL_OK) {
	    resultObj = Tcl_DuplicateObj(Tcl_GetObjResult(parent));
	    Tcl_IncrRefCount(resultObj);
	    Tcl_AppendStringsToObj(resultObj, "/", tail, (char *)NULL);
	}
	(void) Tcl_RestoreInterpState(parent, state);
    }
    if (normObj != NULL) {
	Tcl_DecrRefCount(normObj);
    }
    Tcl_DecrRefCount(objv[0]);
    Tcl_DecrRefCount(dirObj);
    return resultObj;
}

/*
 * ReleaseFragment, ReleaseDir --
 *
 *	Drop a reference to a snapshot; the last one frees it (a directory
 *	releases its fragments). The caller holds the mutex.
 */

static void
ReleaseFragment(
    MapFragment *fragPtr)
{
    Tcl_Size l;

    if (--fragPtr->refCount > 0) {
	return;
    }
    for (l = 0; l < fragPtr->lineCount; l++) {
	Tcl_Free(fragPtr->lines[l].package);
    }
    Tcl_Free(fragPtr->lines);
    Tcl_Free(fragPtr->name);
    Tcl_Free(fragPtr);
}

static void
ReleaseDir(
    MapDir *dirPtr)
{
    Tcl_Size f;

    if (--dirPtr->refCount > 0) {
	return;
    }
    for (f = 0; f < dirPtr->fragCount; f++) {
	ReleaseFragment(dirPtr->frags[f]);
    }
    Tcl_Free(dirPtr->frags);
    Tcl_Free(dirPtr->path);
    Tcl_Free(dirPtr);
}

#endif /* TCL_PKGMAP */
