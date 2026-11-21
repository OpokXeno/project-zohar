#ifndef INCLUDE_MAIN_CHOICE_MENU_H
#define INCLUDE_MAIN_CHOICE_MENU_H

/* Functions and records of src/main/choice_menu.c that other files use. */

#include "main/font_obj.h"
#include "main/cursor_buffer.h"

#define CHOICE_MENU_SLOTS 2    /* choiceMenuSlots holds two menus, index 0 and 1 */
#define TEXT_ENTRY_POOL_SIZE 4 /* textEntryPool holds four entries */

/* One text entry: an opening box with a list of pages (the same layout as text_marker.c reads). */
typedef struct TextEntry {
    int x;
    int y;
    int width;
    int height;
    unsigned char **pages;
    int page;
    unsigned char tick;        /* +0x18 opening step, 0..4 */
    unsigned char state;       /* +0x19 TextState: 0 free, 1 open, 2 opening, 3 closing (removed) */
    unsigned char style_index; /* +0x1A */
    unsigned char unmodeled_1b;
    union {
        const char *style_value; /* textStyleTable text of style_index */
        char *title;              /* +0x1C box title (text_marker.c), NULL for none */
    } word_1c;
    unsigned char count;      /* +0x20 voice cues started (choice_menu.c) or the page-cut count (text_marker.c) */
    unsigned char atLastPage; /* +0x21 set when the entry reaches its last page */
    unsigned char unmodeled_22[2];
} TextEntry;

/* A choice menu record on choiceMenuSlots: the layout words, the item, value and item flag lists, the flags word,
 * the track, the cursor, and the style index with its style text. */
typedef struct ChoiceMenuRecord {
    int x;
    int y;
    int width;
    int height;
    unsigned char **items;
    short *values;
    unsigned char *itemFlags;
    unsigned int flags;
    unsigned int unmodeled_20;
    struct FontTrack track; /* current_pair.y: scroll offset of the first row */
    ListCursor cursor;      /* cursor: the selected item; capacity: the item count; unit_size: the columns */
    unsigned char phase;    /* opening or closing step */
    unsigned char kind;     /* TextState */
    unsigned char style_index;
    unsigned char unmodeled_57;
    const char *style_value; /* the textStyleTable entry of style_index, 0 for style 0 */
} ChoiceMenuRecord;

extern ChoiceMenuRecord choiceMenuSlots[CHOICE_MENU_SLOTS];
extern TextEntry textEntryPool[TEXT_ENTRY_POOL_SIZE];

int x2_choiceMenuOpen(unsigned int index, int x, int y, int width, int height, int style_index, unsigned char unit_size,
                   unsigned int flags, unsigned char **items, short *values, unsigned char *itemFlags);
void x2_choiceMenuSetActive(int index, int enable);
TextEntry *x2_textEntryAlloc(int x, int y, int width, int height, signed char style_index, unsigned char **pages);
void x2_textEntryRemove(TextEntry *entry);
unsigned char x2_textEntryConfirmPoll(TextEntry *entry);
void x2_choiceMenuClose(int index);
int x2_choiceMenuIsOpen(int index);
int x2_choiceMenuGetResult(int index);
void x2_choiceMenuUpdate(unsigned int index);
int x2_textEncodeNewlines(unsigned char *text);
void x2_choiceMenuResetAll(void);
void x2_textEntryPoolReset(void);

#endif /* INCLUDE_MAIN_CHOICE_MENU_H */
