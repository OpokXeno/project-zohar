#include "common.h"
#include "shared.h"
#include "main/pad.h"
#include "main/xgl_menu.h"
#include "main/xgl_font.h"

#include "main/xgl_2.h"
typedef struct XglMenuListData {
    short position_x;
    short position_y;
    short position_z;
    unsigned char flags;
    unsigned char unmodeled_07;
    unsigned int current_index;
    XglMenuNode *items[8];
    short row_offsets[8];
} XglMenuListData;

typedef struct XglMenuDrawContext {
    unsigned char unmodeled_00[4];
    int x;
    int y;
} XglMenuDrawContext;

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

/* The per-type data of a menu entry: list menus and sprite menus share the space. */
typedef union XglMenuPayload {
    XglMenuListData list;
    XglMenuSpriteData sprite;
} XglMenuPayload;

/*
 * Partial view of one entry of the menutbl array (main 0x0021ce18/0x0021ce7c,
 * a 0x80-byte stride): xglMenuDrawType0 only touches the active flag at
 * offset 7, which xglMenuDraw (main 0x0019a7c8) reads first and skips the
 * entry when it is zero.
 */
typedef struct {
    XglMenuNode *root;          /* +0x00 */
    unsigned char type;         /* +0x04 */
    unsigned char select_flags; /* +0x05 */
    unsigned char unmodeled_06;
    unsigned char active; /* +0x07 */
    /*
     * xglMenuInitial (main 0x0019a858) indexes menutbl by this stride to
     * clear the active flag of every record; the rest of the record is not
     * recovered.
     */
    int default_result;
    int result_value;
    int *result_out;
    unsigned char unmodeled_14[0x0c];
    XglMenuPayload payload;
    short sprite_row_marks[18];
} XglMenuEntry;

/* The initial alpha and row mark of a sprite menu. */
#define XGL_MENU_SPRITE_ALPHA 100
#define XGL_MENU_SPRITE_ROW_MARK 0x3000

/* Functions and data used by other translation units. */

/* The draw position of xglMenuDraw. The original kept it at the start of the scratchpad memory. */
static XglMenuDrawContext xglMenuDrawContext;
#define MENU_LIST_INDENT 8
#define MENU_TABLE_COUNT 16

extern XglMenuEntry x2_menutbl[MENU_TABLE_COUNT];

/* XglMenuEntry.type: what the entry draws. */
#define XGL_MENU_TYPE_SPRITE 0

#define XGL_MENU_TYPE_LIST 1

/* XglMenuEntry.active for a list menu: the open animation grows each level's
 * row spacing, RUNNING takes input, CLOSE_LEVEL shrinks the top level back
 * out, CLOSE_ALL shrinks every level and then hands over the result. */
#define XGL_MENU_ACTIVE_OPEN 1

#define XGL_MENU_ACTIVE_RUNNING 2
#define XGL_MENU_ACTIVE_CLOSE_LEVEL 3
#define XGL_MENU_ACTIVE_CLOSE_ALL 4
#define XGL_MENU_LEVEL_COUNT 8         /* row_offsets / items depth */
#define XGL_MENU_NODE_WRAP 1           /* node->initial.flags: cursor wraps */
#define XGL_MENU_SELECT_WRITE_BACK 1   /* entry->select_flags: write result at once */
#define XGL_MENU_RESULT_LIMIT 0x100000 /* below: a result value; above: a node pointer */

static void xglMenuDrawType1(XglMenuEntry *entry, XglMenuDrawContext *context);

/* Text: {color #800000}%s */

/* Text: {color #303030}%s */

/* Text: {reset}%s */

/* Opens a menu from `params` in `slot`, or in the first inactive slot when `slot` is
 * XGL_MENU_SLOT_ANY. Returns the slot used, or -1 when no slot is free. */
int x2_xglMenuOpen(int slot, XglMenuParams *params) {
    XglMenuListData *list;
    XglMenuEntry *entry;
    XglMenuPayload *payload;
    int i;

    if (slot == XGL_MENU_SLOT_ANY) {
        slot = 0;
        while (slot < MENU_TABLE_COUNT && x2_menutbl[slot].active) {
            slot++;
        }
        if (slot == MENU_TABLE_COUNT) {
            return -1;
        }
    }

    entry = &x2_menutbl[slot];
    entry->type = params->type;
    entry->select_flags = params->select_flags;
    entry->active = XGL_MENU_ACTIVE_OPEN;
    entry->root = params->root;
    entry->default_result = params->default_result;
    entry->result_out = params->result_out;

    switch (params->type) {
    case XGL_MENU_TYPE_SPRITE:
        payload = &entry->payload;
        payload->sprite.alpha = XGL_MENU_SPRITE_ALPHA;
        payload->sprite.flags = 0;
        payload->sprite.x = x2_I2F(params->x);
        payload->sprite.y = x2_I2F(params->y);
        payload->sprite.z = x2_I2F(params->z);
        /* This store order (unit_params[4] last) reproduces the original instruction order. */
        payload->sprite.unit_params[0] = 1.0f;
        payload->sprite.unit_params[1] = 1.0f;
        payload->sprite.unit_params[2] = 1.0f;
        payload->sprite.unit_params[3] = 1.0f;
        payload->sprite.offsets[3] = 0;
        payload->sprite.offsets[0] = 0;
        payload->sprite.offsets[1] = 0;
        payload->sprite.offsets[2] = 0;
        payload->sprite.unit_params[4] = 1.0f;
        for (i = 0; i < entry->root->item_count; i++) {
            entry->sprite_row_marks[i] = XGL_MENU_SPRITE_ROW_MARK;
        }
        break;
    case XGL_MENU_TYPE_LIST:
        list = &entry->payload.list;
        list->current_index = 0;
        list->position_x = params->x;
        list->position_y = params->y;
        list->position_z = params->z;
        list->flags = 0;
        list->items[0] = params->root;
        break;
    }
    return slot;
}

static void xglMenuDrawType0(XglMenuEntry *entry, XglMenuDrawContext *context) {
    entry->active = 0;
}

static void xglMenuDrawType1Sub(XglMenuEntry *entry, XglMenuDrawContext *context, unsigned int level) {
    XglMenuListData *list;
    XglMenuNode *node;
    XglMenuRow *row;
    int row_index;

    row_index = 0;
    list = &entry->payload.list;
    node = list->items[level];
    while (row_index < node->item_count) {
        row = &node->rows[row_index];
        if (row_index == node->selected_item) {
            x2_xglFontDebugPrintf(context->x, context->y, "\x0c\x80\x00\x00%s", row->text);
        } else if (row->next.node == (XglMenuNode *)-1) {
            x2_xglFontDebugPrintf(context->x, context->y,
                               "\x0c"
                               "000%s",
                               row->text);
        } else {
            x2_xglFontDebugPrintf(context->x, context->y, "\x0b%s", row->text);
        }

        context->y += list->row_offsets[level];

        if (level < list->current_index && list->items[level + 1] == row->next.node) {
            context->x += MENU_LIST_INDENT;
            xglMenuDrawType1Sub(entry, context, level + 1);
            context->x -= MENU_LIST_INDENT;
        }
        row_index++;
    }
}

static void xglMenuDrawType1(XglMenuEntry *entry, XglMenuDrawContext *context) {
    XglMenuListData *list;
    XglMenuNode *node;
    XglMenuNode *next;
    short *row_offset;
    int level;
    int selected_item;
    int out_result;
    int i;
    int has_offset;

    list = &entry->payload.list;
    level = list->current_index;
    node = list->items[level];

    switch (entry->active) {
    case XGL_MENU_ACTIVE_OPEN:
        if (list->row_offsets[level] < node->initial.row_spacing) {
            list->row_offsets[level]++;
        } else {
            entry->active = XGL_MENU_ACTIVE_RUNNING;
        }
        break;
    case XGL_MENU_ACTIVE_RUNNING:
        if ((x2_PadData[0].directionRepeated & PAD_UP) != 0) {
            selected_item = node->selected_item;
            do {
                selected_item--;
                if (selected_item < 0) {
                    if ((node->initial.flags & XGL_MENU_NODE_WRAP) != 0) {
                        selected_item = node->item_count - 1;
                    } else {
                        selected_item = node->selected_item;
                    }
                    break;
                }
            } while (node->rows[selected_item].next.result == -1);
            node->selected_item = selected_item;
        }
        if ((x2_PadData[0].directionRepeated & PAD_DOWN) != 0) {
            selected_item = node->selected_item;
            do {
                selected_item++;
                if (selected_item >= node->item_count) {
                    selected_item = 0;
                    if ((node->initial.flags & XGL_MENU_NODE_WRAP) == 0) {
                        selected_item = node->selected_item;
                    }
                    break;
                }
            } while (node->rows[selected_item].next.result == -1);
            node->selected_item = selected_item;
        }
        if ((x2_PadData[0].directionPressed & PAD_CIRCLE) != 0) {
            if (node->rows[node->selected_item].next.result < XGL_MENU_RESULT_LIMIT) {
                entry->result_value = (int)node->rows[node->selected_item].next.result;
                if ((entry->select_flags & XGL_MENU_SELECT_WRITE_BACK) != 0) {
                    if (entry->result_out != 0) {
                        *entry->result_out = entry->result_value;
                    }
                } else {
                    entry->active = XGL_MENU_ACTIVE_CLOSE_ALL;
                }
            } else {
                next = node->rows[node->selected_item].next.node;
                list->current_index++;
                list->items[list->current_index] = next;
                if (next->initial.initial_selected_item >= 0) {
                    next->selected_item = next->initial.initial_selected_item;
                }
                if (entry->result_out != 0) {
                    out_result = next->enter_result;
                    *entry->result_out = out_result;
                }
                entry->active = XGL_MENU_ACTIVE_OPEN;
            }
        }
        if ((x2_PadData[0].directionPressed & PAD_CROSS) != 0) {
            if (entry->result_out != 0) {
                out_result = node->cancel_result;
                *entry->result_out = out_result;
            }
            if (list->current_index == 0) {
                entry->active = XGL_MENU_ACTIVE_CLOSE_ALL;
                entry->result_value = entry->default_result;
            } else {
                entry->active = XGL_MENU_ACTIVE_CLOSE_LEVEL;
            }
        }
        break;
    case XGL_MENU_ACTIVE_CLOSE_LEVEL:
        if (list->row_offsets[level] > 0) {
            list->row_offsets[level]--;
        } else {
            list->current_index = level - 1;
            entry->active = XGL_MENU_ACTIVE_RUNNING;
        }
        break;
    case XGL_MENU_ACTIVE_CLOSE_ALL:
        has_offset = 0;
        row_offset = list->row_offsets;
        i = XGL_MENU_LEVEL_COUNT - 1;
        do {
            if (*row_offset > 0) {
                has_offset = 1;
                (*row_offset)--;
            }
            i--;
            row_offset++;
        } while (i >= 0);
        if (has_offset == 0) {
            if (entry->result_out != 0) {
                *entry->result_out = entry->result_value;
            }
            entry->active = 0;
        }
        break;
    }

    context->x = list->position_x;
    context->y = list->position_y;
    xglMenuDrawType1Sub(entry, context, 0);
}

void x2_xglMenuDraw(void) {
    XglMenuEntry *entry = x2_menutbl;
    XglMenuDrawContext *context = &xglMenuDrawContext;
    int i;

    for (i = MENU_TABLE_COUNT - 1; i >= 0; i--, entry++) {
        if (entry->active) {
            switch (entry->type) {
            case XGL_MENU_TYPE_SPRITE: xglMenuDrawType0(entry, context); break;
            case XGL_MENU_TYPE_LIST: xglMenuDrawType1(entry, context); break;
            }
        }
    }
}

void x2_xglMenuInitial(void) {
    int i;

    for (i = MENU_TABLE_COUNT - 1; i >= 0; i--) {
        x2_menutbl[i].active = 0;
    }
}

XglMenuEntry x2_menutbl[MENU_TABLE_COUNT] = {0};
