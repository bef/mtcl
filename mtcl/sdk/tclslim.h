/*
 * tclslim.h --
 *
 *	Helpers for slim C modules of mtcl (see
 *	sdk/README.md). Header only: every helper is a small static inline
 *	function, so a module carries only the helpers it calls.
 *
 *	A module is a regular stubs-enabled Tcl 9 extension. Compile it with
 *	-DUSE_TCL_STUBS; the same object is linked into tclsh (static) or
 *	into a shared library, and also loads into a stock Tcl 9 tclsh.
 */

#ifndef TCLSLIM_H
#define TCLSLIM_H

#include <string.h>
#include "tcl.h"

#ifndef USE_TCL_STUBS
#   error "compile modules with -DUSE_TCL_STUBS"
#endif

/*
 * TCLSLIM_INIT(Prefix, Setup) defines Prefix_Init and Prefix_SafeInit, the
 * entry points that [load] and Tcl_StaticLibrary use. Both initialise the
 * stubs table and call Setup(interp, safe), which creates the commands and
 * provides the package.
 */

#define TCLSLIM_INIT(Prefix, Setup)					\
    DLLEXPORT int Prefix##_Init(Tcl_Interp *interp)			\
    {									\
	if (Tcl_InitStubs(interp, "9.0", 0) == NULL) {			\
	    return TCL_ERROR;						\
	}								\
	return Setup(interp, 0);					\
    }									\
    DLLEXPORT int Prefix##_SafeInit(Tcl_Interp *interp)		\
    {									\
	if (Tcl_InitStubs(interp, "9.0", 0) == NULL) {			\
	    return TCL_ERROR;						\
	}								\
	return Setup(interp, 1);					\
    }

/*
 * Command tables. A table ends with an entry whose name is NULL. Names are
 * relative to the namespace given to Tclslim_CreateCommands; "exported"
 * commands are added to the namespace's export list.
 */

typedef struct {
    const char *name;
    Tcl_ObjCmdProc2 *proc;
    int exported;
} Tclslim_Command;

/*
 * Tclslim_CreateCommands --
 *	Create the namespace nsName (if needed) and every command of the table
 *	in it, all with the same clientData. Returns the namespace, or NULL
 *	with an error in the interpreter.
 */

static inline Tcl_Namespace *
Tclslim_CreateCommands(
    Tcl_Interp *interp,
    const char *nsName,
    const Tclslim_Command *table,
    void *clientData)
{
    Tcl_Namespace *nsPtr = Tcl_FindNamespace(interp, nsName, NULL, 0);
    Tcl_Obj *name;

    if (nsPtr == NULL) {
	nsPtr = Tcl_CreateNamespace(interp, nsName, NULL, NULL);
	if (nsPtr == NULL) {
	    return NULL;
	}
    }
    for (; table->name != NULL; table++) {
	name = Tcl_ObjPrintf("%s::%s", nsPtr->fullName, table->name);
	Tcl_IncrRefCount(name);
	Tcl_CreateObjCommand2(interp, Tcl_GetString(name), table->proc,
		clientData, NULL);
	Tcl_DecrRefCount(name);
	if (table->exported
		&& Tcl_Export(interp, nsPtr, table->name, 0) != TCL_OK) {
	    return NULL;
	}
    }
    return nsPtr;
}

/*
 * Tclslim_CreateEnsemble --
 *	Create the commands of the table in the namespace ensName and make
 *	that namespace an ensemble command of the same name, with unique
 *	prefixes off (like [namespace ensemble create -prefix 0]).
 */

static inline Tcl_Command
Tclslim_CreateEnsemble(
    Tcl_Interp *interp,
    const char *ensName,
    const Tclslim_Command *table,
    void *clientData)
{
    Tcl_Namespace *nsPtr = Tclslim_CreateCommands(interp, ensName, table,
	    clientData);

    if (nsPtr == NULL) {
	return NULL;
    }
    return Tcl_CreateEnsemble(interp, nsPtr->fullName, nsPtr, 0);
}

/*
 * Per-interpreter state. Tclslim_InterpData returns the block stored under
 * key, or allocates a zeroed block of size bytes, stores it and returns it.
 * The block is freed when the interpreter is deleted, after cleanup (may be
 * NULL) has released what the block refers to.
 */

typedef void (Tclslim_CleanupProc)(void *data);

typedef struct {
    Tclslim_CleanupProc *cleanup;
    /* the module's data follows, suitably aligned */
} Tclslim_DataHeader_;

#define TCLSLIM_HEADER_SIZE_ \
    ((sizeof(Tclslim_DataHeader_) + 15) & ~(size_t)15)

static inline void
Tclslim_DeleteData_(
    void *clientData,
    Tcl_Interp *interp)
{
    Tclslim_DataHeader_ *hdr = (Tclslim_DataHeader_ *) clientData;

    (void) interp;
    if (hdr->cleanup != NULL) {
	hdr->cleanup((char *) hdr + TCLSLIM_HEADER_SIZE_);
    }
    Tcl_Free(hdr);
}

static inline void *
Tclslim_InterpData(
    Tcl_Interp *interp,
    const char *key,
    size_t size,
    Tclslim_CleanupProc *cleanup)
{
    Tclslim_DataHeader_ *hdr = (Tclslim_DataHeader_ *)
	    Tcl_GetAssocData(interp, key, NULL);

    if (hdr == NULL) {
	hdr = (Tclslim_DataHeader_ *) Tcl_Alloc(TCLSLIM_HEADER_SIZE_ + size);
	memset(hdr, 0, TCLSLIM_HEADER_SIZE_ + size);
	hdr->cleanup = cleanup;
	Tcl_SetAssocData(interp, key, Tclslim_DeleteData_, hdr);
    }
    return (char *) hdr + TCLSLIM_HEADER_SIZE_;
}

/*
 * Errors. Tclslim_Error sets the interpreter result to msg (consumed) and,
 * when errorCode is not NULL, -errorcode to that list (a string such as
 * "MSGCAT badLocale"; further words may be appended by the caller). Returns
 * TCL_ERROR, so a command can "return Tclslim_Error(...);".
 */

static inline int
Tclslim_Error(
    Tcl_Interp *interp,
    Tcl_Obj *msg,
    Tcl_Obj *errorCode)
{
    Tcl_SetObjResult(interp, msg);
    if (errorCode != NULL) {
	Tcl_SetObjErrorCode(interp, errorCode);
    }
    return TCL_ERROR;
}

/*
 * Tclslim_EvalInNamespace --
 *	Evaluate the command prefix cmd (a list) with objc extra arguments in
 *	the namespace ns, exactly as [namespace inscope ns cmd arg ...] does:
 *	in a new namespace frame, with the arguments appended as list
 *	elements. Leaves the result in the interpreter.
 */

static inline int
Tclslim_EvalInNamespace(
    Tcl_Interp *interp,
    Tcl_Obj *ns,
    Tcl_Obj *cmd,
    Tcl_Size objc,
    Tcl_Obj *const objv[])
{
    Tcl_Obj *list = Tcl_NewListObj(0, NULL);
    int code;

    Tcl_IncrRefCount(list);
    Tcl_ListObjAppendElement(NULL, list,
	    Tcl_NewStringObj("::namespace", -1));
    Tcl_ListObjAppendElement(NULL, list, Tcl_NewStringObj("inscope", -1));
    Tcl_ListObjAppendElement(NULL, list, ns);
    Tcl_ListObjAppendElement(NULL, list, cmd);
    if (objc > 0) {
	Tcl_ListObjReplace(NULL, list, 4, 0, objc, objv);
    }
    code = Tcl_EvalObjEx(interp, list, TCL_EVAL_DIRECT);
    Tcl_DecrRefCount(list);
    return code;
}

/*
 * Tclslim_ListContains --
 *	1 if the list contains an element equal (as a string) to value.
 */

static inline int
Tclslim_ListContains(
    Tcl_Obj *list,
    Tcl_Obj *value)
{
    Tcl_Size i, n, len;
    Tcl_Obj **elems;
    const char *s = Tcl_GetStringFromObj(value, &len);
    const char *e;
    Tcl_Size elen;

    if (Tcl_ListObjGetElements(NULL, list, &n, &elems) != TCL_OK) {
	return 0;
    }
    for (i = 0; i < n; i++) {
	e = Tcl_GetStringFromObj(elems[i], &elen);
	if (elen == len && memcmp(e, s, len) == 0) {
	    return 1;
	}
    }
    return 0;
}

#endif /* TCLSLIM_H */
