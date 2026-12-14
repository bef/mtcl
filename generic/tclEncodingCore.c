/*
 * tclEncodingCore.c --
 *
 *	The core's part of the encodings that are read from files, when the
 *	table and escape encodings are the package tcl::encoding
 *	(TCL_MOD_ENCODING): included by tclEncoding.c. The core keeps the
 *	built-in encodings and the search for <name>.enc on the encoding
 *	search path, so a name without a file fails with the usual "unknown
 *	encoding" error and never loads the package. For a file it found, it
 *	calls the package through its table of functions (TclGetModuleHooks),
 *	which loads it on first use; without an interpreter it uses the table
 *	only once some interpreter has loaded the package, and the lookup
 *	fails before that. Tcl_Init loads the package when the encoding the
 *	environment names is such a file (TclEncodingLoadForSystem), so that
 *	the system encoding can be set.
 *
 * Copyright © 2026 The Tcl Core Team.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

static const void *encodingHooks = NULL;

/*
 * The statics of the core the package's code uses (escape encodings free
 * their sub-tables with encodingMutex held, and check for the built-in
 * iso8859-1 table). Even a package linked into the core's program gets
 * them through this table.
 */

static const TclEncodingCore encodingCore = {
    FreeEncoding, &encodingsInitialized, Iso88591ToUtfProc
};

static void
EncodingHooksFound(
    const void *hooks)
{
    ((const TclEncodingHooks *)hooks)->setCore(&encodingCore);
}

static const TclModule encodingModule = {
    "tcl::encoding", "Encoding", &encodingHooks, EncodingHooksFound
};

/*
 *-------------------------------------------------------------------------
 *
 * LoadEncodingFile --
 *
 *	Finds the file of an encoding that is neither built in nor loaded,
 *	and has the package read it.
 *
 * Results:
 *	The new encoding, or NULL: no such file ("unknown encoding"), the
 *	package can't be loaded (with interp NULL: not loaded yet), or the
 *	file is no encoding. With interp, an error message is left in it.
 *
 * Side effects:
 *	May load the package tcl::encoding.
 *
 *-------------------------------------------------------------------------
 */

static Tcl_Encoding
LoadEncodingFile(
    Tcl_Interp *interp,		/* Interp for error reporting, if not NULL. */
    const char *name)		/* The name of both the encoding file
				 * and the new encoding. */
{
    Tcl_Channel chan = OpenEncodingFileChannel(interp, name);
    const TclEncodingHooks *hooks;
    Tcl_Encoding encoding = NULL;

    if (chan == NULL) {
	return NULL;
    }
    Tcl_SetChannelOption(NULL, chan, "-encoding", "utf-8");
    hooks = (const TclEncodingHooks *)
	    TclGetModuleHooks(interp, &encodingModule);
    if (hooks != NULL) {
	encoding = hooks->loadFile(interp, name, chan);
    }
    Tcl_CloseEx(NULL, chan, 0);
    return encoding;
}

/*
 *-------------------------------------------------------------------------
 *
 * TclEncodingIsKnown --
 *
 *	Whether name is an encoding: built in, loaded, or with a file on the
 *	encoding search path. The same answer whether the package is loaded
 *	or not; doesn't load it.
 *
 *-------------------------------------------------------------------------
 */

int
TclEncodingIsKnown(
    const char *name)
{
    Tcl_Channel chan;
    int known;

    Tcl_MutexLock(&encodingMutex);
    known = (Tcl_FindHashEntry(&encodingTable, name) != NULL);
    Tcl_MutexUnlock(&encodingMutex);
    if (known) {
	return 1;
    }
    chan = OpenEncodingFileChannel(NULL, name);
    if (chan == NULL) {
	return 0;
    }
    Tcl_CloseEx(NULL, chan, 0);
    return 1;
}

/*
 *-------------------------------------------------------------------------
 *
 * TclEncodingSetStdChannels --
 *
 *	Called by Tcl_SetSystemEncoding once it has changed the system
 *	encoding. The lookup of the new encoding may have loaded the package
 *	tcl::encoding, and the scripts that the load ran (a [package unknown]
 *	scan) may have created standard channels, with the old system
 *	encoding. Without the package they would have been created later,
 *	with the new one: give them that. "before" is TclStdChannelsCreated()
 *	from before the lookup.
 *
 *-------------------------------------------------------------------------
 */

void
TclEncodingSetStdChannels(
    int before)
{
    static const int types[] = {TCL_STDIN, TCL_STDOUT, TCL_STDERR};
    int created = TclStdChannelsCreated() & ~before;
    int i;

    for (i = 0; i < 3; i++) {
	if (created & (1 << i)) {
	    Tcl_Channel chan = Tcl_GetStdChannel(types[i]);

	    if (chan != NULL) {
		Tcl_SetChannelOption(NULL, chan, "-encoding",
			Tcl_GetEncodingName(NULL));
	    }
	}
    }
}

/*
 *-------------------------------------------------------------------------
 *
 * TclEncodingLoadForSystem --
 *
 *	Called by Tcl_Init before it sets the system encoding from the
 *	environment again. If the first attempt (at Tcl_FindExecutable) left
 *	the default in place and the encoding the environment names is
 *	neither built in nor loaded but has a file, sets it here, through
 *	interp, which loads the package tcl::encoding. If the first attempt
 *	settled on an encoding, Tcl_Init won't change it, so nothing is
 *	loaded. A failure leaves the system encoding as it is and is tried
 *	again by the next Tcl_Init; otherwise later calls return at once, as
 *	TclpSetInitialEncodings does, without asking the environment (which
 *	calls setlocale). The interpreter's result, return options and error
 *	information are left as they were, so an error of the init script
 *	that ran before survives.
 *
 *-------------------------------------------------------------------------
 */

void
TclEncodingLoadForSystem(
    Tcl_Interp *interp)
{
    static int done = 0;	/* Protected by encodingMutex. */
    Tcl_DString ds;
    const char *name;
    int unset, loaded;

    Tcl_MutexLock(&encodingMutex);
    unset = !done && (systemEncoding == defaultEncoding);
    done = 1;
    Tcl_MutexUnlock(&encodingMutex);
    if (!unset) {
	return;
    }
    name = Tcl_GetEncodingNameFromEnvironment(&ds);
    Tcl_MutexLock(&encodingMutex);
    loaded = (Tcl_FindHashEntry(&encodingTable, name) != NULL);
    Tcl_MutexUnlock(&encodingMutex);
    if (!loaded && TclEncodingIsKnown(name)) {
	/*
	 * Keep the interpreter's result: Tcl_Init reports the error of its
	 * init script through it, and that error must survive a failed load.
	 */

	Tcl_InterpState state = Tcl_SaveInterpState(interp, TCL_OK);

	if (Tcl_SetSystemEncoding(interp, name) != TCL_OK) {
	    Tcl_MutexLock(&encodingMutex);
	    done = 0;
	    Tcl_MutexUnlock(&encodingMutex);
	}
	(void) Tcl_RestoreInterpState(interp, state);
    }
    Tcl_DStringFree(&ds);
}

/*
 * Local Variables:
 * mode: c
 * c-basic-offset: 4
 * fill-column: 78
 * End:
 */
