/* Definitions that every file of the game code sees: the types the scripted passes rely on
 * and, through the engine's support header, the host's C library and the replacements for
 * what the console's runtime library provided. */
#ifndef X3_PORT_H
#define X3_PORT_H

#include "engine/zgs_compat.h"

/* The type long had 64 bits on the console. */
typedef int64_t x3_s64;
typedef uint64_t x3_u64;

/* The debug windows that no file of the game holds (port/x3_pending.c). Episode II has stand-ins of the same
 * names, and the linker of Windows takes only one weak function of a name. */
#define testWindowCreate x3_testWindowCreate
#define testWindowFindByName x3_testWindowFindByName
#define testWindowShow x3_testWindowShow
#define testWindowGetUserData x3_testWindowGetUserData
#define testWindowGetInfo x3_testWindowGetInfo
#define testWindowDrawLine x3_testWindowDrawLine
#define testWindowAddRow x3_testWindowAddRow
#define testWindowClearRows x3_testWindowClearRows
#define testWindowSetColumnTable x3_testWindowSetColumnTable
#define testWindowSetRefreshCallback x3_testWindowSetRefreshCallback
#define debugWindowPrintf x3_debugWindowPrintf
#define testOverlayMenuOpen x3_testOverlayMenuOpen

/* The C library of Windows has no bcopy. */
#ifdef _WIN32
#define bcopy(from, to, size) memmove((to), (from), (size))
#endif

#endif
