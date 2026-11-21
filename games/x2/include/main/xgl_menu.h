#ifndef INCLUDE_MAIN_XGL_MENU_H
#define INCLUDE_MAIN_XGL_MENU_H

#include <stdint.h>

/* Menu descriptions and the functions of src/main/xgl_menu.c that other files call. */

typedef struct XglMenuNode XglMenuNode;

/*
 * The row's link word is either the child menu node pointer or, for a row that
 * ends the menu, a plain result value; xgl_menu.c reads it through both views.
 * result is pointer-sized so that a node pointer read through it keeps all its
 * bits: values below XGL_MENU_RESULT_LIMIT (xgl_menu.c) are results, -1 marks
 * a row that cannot be chosen, anything else is a node pointer.
 */
typedef union XglMenuRowLink {
    XglMenuNode *node;
    intptr_t result;
} XglMenuRowLink;

typedef struct XglMenuRow {
    const char *text;
    XglMenuRowLink next;
} XglMenuRow;

struct XglMenuNode {
    unsigned char item_count;
    struct {
        signed char initial_selected_item;
        unsigned char flags;
        unsigned char row_spacing;
    } initial;
    signed char selected_item;
    unsigned char unmodeled_05[3];
    int enter_result;
    int cancel_result;
    unsigned char unmodeled_10[8];
    XglMenuRow *rows;
};

/* xglMenuOpen's request: what to open, where, and where the result goes. */
typedef struct XglMenuParams {
    unsigned char type;
    unsigned char select_flags;
    unsigned char unmodeled_02[2];
    short x;
    short y;
    short z;
    unsigned char unmodeled_0a[2];
    int default_result;
    XglMenuNode *root;
    int *result_out;
} XglMenuParams;

/* xglMenuOpen slot: the first inactive one. */
#define XGL_MENU_SLOT_ANY (-1)

void x2_xglMenuInitial(void);
int x2_xglMenuOpen(int slot, XglMenuParams *params);
void x2_xglMenuDraw(void);

#endif /* INCLUDE_MAIN_XGL_MENU_H */
