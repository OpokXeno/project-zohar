#ifndef INCLUDE_MAIN_XGL_MENU_H
#define INCLUDE_MAIN_XGL_MENU_H

/*
 * The system library's debug menus: up to 16 menus drawn with the debug font. A list menu
 * is a tree of nodes. Each node has rows, and each row either opens a child node or ends
 * the menu with a result value.
 */

typedef struct XglMenuNode XglMenuNode;

/*
 * What a row leads to. The original kept one word that held either the child node's
 * address or a small result value and told them apart by size (a value below 0x100000
 * was a result). Here the two are separate: a row with a child node opens it, a row
 * without one ends the menu with its result. A row without a child whose result is -1
 * is disabled: it is drawn dimmed and the cursor skips it.
 */
typedef struct XglMenuRowLink {
    XglMenuNode *node;
    int result;
} XglMenuRowLink;

/* Initializers of a row's link: a child node, a result value, a disabled row. */
#define XGL_MENU_CHILD(child) {.node = (child)}
#define XGL_MENU_RESULT(value) {.node = 0, .result = (value)}
#define XGL_MENU_DISABLED {.node = 0, .result = -1}

typedef struct XglMenuRow {
    const char *text;
    XglMenuRowLink next;
} XglMenuRow;

struct XglMenuNode {
    unsigned char item_count;
    struct {
        signed char initial_selected_item; /* applied when the node is entered, unless negative */
        unsigned char flags;               /* XGL_MENU_NODE_WRAP */
        unsigned char row_spacing;         /* the line height the open animation grows to */
    } initial;
    signed char selected_item;
    unsigned char unmodeled_05[3];
    int enter_result;  /* written to the result when the node is entered */
    int cancel_result; /* written to the result when Cross leaves the node */
    unsigned char unmodeled_10[8];
    XglMenuRow *rows;
};

/* XglMenuNode.initial.flags: the cursor wraps around at the first and the last row. */
#define XGL_MENU_NODE_WRAP 1

/* XglMenuParams.type and XglMenuEntry.type: what the menu draws. The sprite menu of the
 * original draws nothing and closes at its first frame. */
#define XGL_MENU_TYPE_SPRITE 0
#define XGL_MENU_TYPE_LIST 1

/* XglMenuParams.select_flags: a confirmed result is written at once and the menu stays
 * open, instead of closing the menu and writing the result when it has shrunk away. */
#define XGL_MENU_SELECT_WRITE_BACK 1

typedef struct XglMenuListData {
    short position_x;
    short position_y;
    short position_z;
    unsigned char flags;
    unsigned char unmodeled_07;
    unsigned int current_index;  /* the level that takes input */
    XglMenuNode *items[8];       /* the node open at each level */
    short row_offsets[8];        /* each level's line height, animated by opening and closing */
} XglMenuListData;

typedef struct XglMenuSpriteData {
    unsigned char alpha;
    unsigned char flags;
    unsigned char unmodeled_02[14];
    float x;
    float y;
    float z;
    float unit_params[5];
    short offsets[4];
    unsigned char unmodeled_38[4];
} XglMenuSpriteData;

/* What xglMenuOpen takes. */
typedef struct XglMenuParams {
    unsigned char type;
    unsigned char select_flags;
    unsigned char unmodeled_02[2];
    short x;
    short y;
    short z;
    unsigned char unmodeled_0a[2];
    int default_result; /* the result when Cross leaves the top level */
    XglMenuNode *root;
    int *result_out;    /* where the result goes, or null */
} XglMenuParams;

/* One entry of the menu table. */
typedef struct {
    XglMenuNode *root;
    unsigned char type;
    unsigned char select_flags;
    unsigned char unmodeled_06;
    unsigned char active; /* 0 while the slot is free, else XGL_MENU_ACTIVE_ of xgl_menu.c */
    int default_result;
    int result_value;
    int *result_out;
    unsigned char unmodeled_14[0x0c];
    union {
        XglMenuListData list;
        XglMenuSpriteData sprite;
    } payload;
    short sprite_row_marks[18];
} XglMenuEntry;

/* Functions and data used by other translation units. */
extern const char x1_darkRedTextFormat[];
extern const char x1_dimTextFormat[];
extern const char x1_plainTextFormat[];
int x1_xglMenuOpen(int slot, XglMenuParams *params);
void x1_xglMenuDraw(void);
void x1_xglMenuInitial(void);

#endif /* INCLUDE_MAIN_XGL_MENU_H */
