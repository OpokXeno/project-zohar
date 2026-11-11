/*
 * TU-local declarations of main/tu091 (src/main/xgl_menu.c).
 */

#ifndef SRC_MAIN_XGL_MENU_H
#define SRC_MAIN_XGL_MENU_H

#include "shared.h"
#include "main/xgl_menu.h"
#include "main/xgl_font.h"

/* The pen of the debug font while a list menu draws its rows. */
typedef struct XglMenuDrawContext {
    int x;
    int y;
} XglMenuDrawContext;

/* The indent of a sub-list under the row that opened it, in pixels. */
#define MENU_LIST_INDENT 8
#define MENU_TABLE_COUNT 16

extern XglMenuEntry x1_menutbl[MENU_TABLE_COUNT];

#endif
