/*
 * word.h --
 *
 *	The commands of the package tcl::word (word.c), which wordInit.c
 *	creates.
 */

#ifndef WORD_H
#define WORD_H

#include "tclInt.h"

MODULE_SCOPE Tcl_ObjCmdProc2 WordBreakAfterCmd;
MODULE_SCOPE Tcl_ObjCmdProc2 WordBreakBeforeCmd;
MODULE_SCOPE Tcl_ObjCmdProc2 EndOfWordCmd;
MODULE_SCOPE Tcl_ObjCmdProc2 StartOfNextWordCmd;
MODULE_SCOPE Tcl_ObjCmdProc2 StartOfPreviousWordCmd;

#endif
