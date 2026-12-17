/*
 * regexp_binding.c --
 *
 *	The binding for the package tcl::regexp (the Tcl_RegExp* API, the
 *	"regexp" object type, the per-thread cache of compiled patterns): the
 *	core's tclRegexp.c, compiled with BUILD_regexp and the names of
 *	regexpInt.h.
 */

#include "regexpInt.h"
#include "../../../generic/tclRegexp.c"
