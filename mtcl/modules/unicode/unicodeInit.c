/*
 * unicodeInit.c --
 *
 *	Init function of the package tcl::unicode: utf8proc and the grapheme
 *	commands, built from the core's utf8proc.c and tclGrapheme.c with
 *	TCL_MOD_UNICODE and BUILD_unicode (see module.conf). The core loads it
 *	on the first Unicode normalization (through TclGetModuleHooks) or the
 *	first call of a grapheme command (lazy commands).
 */

#include "tclInt.h"
#include "tclslimcore.h"
#include "../../../utf8proc/utf8proc.h"

/* Must match "version" in module.conf. */
#define UNICODE_PACKAGE_VERSION "1.0"

/* tclGrapheme.c with BUILD_unicode. */
MODULE_SCOPE const EnsembleImplMap TclUnicodeGraphemeImplMap[];

DLLEXPORT Tcl_LibraryInitProc Unicode_Init;
DLLEXPORT Tcl_LibraryInitProc Unicode_SafeInit;

/*
 * The functions the core's normalization calls (TclUnicodeHooks).
 */

static Tcl_Size
UnicodeMapCustom(
    const unsigned char *str,
    Tcl_Size strLen,
    unsigned char **dstPtr,
    int options)
{
    return utf8proc_map_custom(str, strLen, dstPtr,
	    (utf8proc_option_t) options, NULL, NULL);
}

static const char *
UnicodeErrmsg(
    Tcl_Size errcode)
{
    return utf8proc_errmsg(errcode);
}

static void
UnicodeFree(
    void *ptr)
{
    utf8proc_free((utf8proc_uint8_t *)ptr);
}

static const TclUnicodeHooks unicodeHooks = {
    UnicodeMapCustom, UnicodeErrmsg, UnicodeFree
};

#ifdef USE_TCL_STUBS
/*
 * Shared build: the string of an abstract list (the grapheme list type), as
 * TclAbstractListUpdateString in tclListTypes.c makes it: the string of a
 * plain list with the same elements.
 */

void
UnicodeStubsUpdateString(
    Tcl_Obj *objPtr)
{
    Tcl_Obj *listPtr = Tcl_NewListObj(0, NULL), *elemPtr;
    Tcl_Size numElems, i, length;
    const char *bytes;

    (void) Tcl_ListObjLength(NULL, objPtr, &numElems);
    for (i = 0; i < numElems; i++) {
	(void) Tcl_ListObjIndex(NULL, objPtr, i, &elemPtr);
	(void) Tcl_ListObjAppendElement(NULL, listPtr, elemPtr);
    }
    bytes = Tcl_GetStringFromObj(listPtr, &length);
    objPtr->bytes = (char *)Tcl_Alloc(length + 1);
    memcpy(objPtr->bytes, bytes, length + 1);
    objPtr->length = length;
    Tcl_BounceRefCount(listPtr);
}
#endif /* USE_TCL_STUBS */

int
Unicode_Init(
    Tcl_Interp *interp)
{
    const EnsembleImplMap *mapPtr;
    Tcl_DString ds;

    /*
     * tclGrapheme.c uses the core's internal structures, so the package only
     * works with the Tcl it was built for.
     */

    if (Tclslim_CoreInit(interp, "tcl::unicode") != TCL_OK) {
	return TCL_ERROR;
    }

    /*
     * Replace the core's lazy commands in the [::tcl::unsupported::grapheme]
     * ensemble.
     */

    Tcl_DStringInit(&ds);
    for (mapPtr = TclUnicodeGraphemeImplMap; mapPtr->name != NULL; mapPtr++) {
	Tcl_DStringSetLength(&ds, 0);
	Tcl_DStringAppend(&ds, "::tcl::unsupported::grapheme::", -1);
	Tcl_DStringAppend(&ds, mapPtr->name, -1);
	Tcl_CreateObjCommand2(interp, Tcl_DStringValue(&ds), mapPtr->proc2,
		mapPtr->clientData, NULL);
    }
    Tcl_DStringFree(&ds);

    Tcl_SetAssocData(interp, "tcl::unicode", NULL, (void *)&unicodeHooks);
    return Tcl_PkgProvideEx(interp, "tcl::unicode", UNICODE_PACKAGE_VERSION,
	    NULL);
}

/*
 * The grapheme commands are safe (CMD_IS_SAFE in tclBasic.c), and so is
 * normalization.
 */

int
Unicode_SafeInit(
    Tcl_Interp *interp)
{
    return Unicode_Init(interp);
}
