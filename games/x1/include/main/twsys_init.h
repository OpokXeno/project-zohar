#ifndef INCLUDE_MAIN_TWSYS_INIT_H
#define INCLUDE_MAIN_TWSYS_INIT_H

#include "main/ew_sprt_set_cursor_uv.h"
#include "main/msg_init.h"
#include "main/xgl_font.h"
#include "shared.h"

/* Number of slots in the tcomponent table (0x5B0 bytes each in the original). */
#define TWSYS_SLOT_COUNT 4

/* TComponent.kindAndGroup: bits 0-3 kind, bits 4-5 group, bits 8+ slot index. */
#define TCOMP_KIND_MASK 0xF
#define TCOMP_SLOT_MASK 0xFF00 /* the slot index byte, kept when the kind is replaced */
enum {
    TCOMP_KIND_TEXT = 0, /* default text window */
    TCOMP_KIND_MENU = 1,
    TCOMP_KIND_SLIDER = 2,
    TCOMP_KIND_TEXT_FIELD = 3, /* field-conversation text window */
    TCOMP_KIND_TEXT_SCENE = 4  /* scene-message text window */
};

/* groupStatus[] bits of a component group. */
#define TWSYS_GROUP_UPDATE_OFF 1
#define TWSYS_GROUP_DRAW_OFF 2

/* TComponent.flags bits. */
#define TCOMP_FLAG_OPEN 0x01         /* open animation finished */
#define TCOMP_FLAG_WAIT 0x02         /* a state is running and the next text pop waits */
#define TCOMP_FLAG_RUN 0x04          /* the running state's handler is armed */
#define TCOMP_FLAG_ACTIVE 0x10       /* slot in use */
#define TCOMP_FLAG_FOLLOW_OWNER 0x40 /* TW_setPos places it next to the owner */
#define TCOMP_FLAG_PRESELECT 0x200   /* menu: opening copies requestedSelection into selectedItem */

/* TComponent.state values shared by text windows, menus and sliders. */
enum {
    TCOMP_STATE_IDLE = 0,
    TCOMP_STATE_OPENING = 1,
    TCOMP_STATE_CLOSING = 2,
    TCOMP_STATE_WAIT_RESULT = 8,  /* text window: Circle closes with pendingMessage as result */
    TCOMP_STATE_CLEAR_TEXT = 9,   /* text window: clear the lines */
    TCOMP_STATE_SCROLL_LINE = 10, /* text window: scroll up one line */
    TCOMP_STATE_WAIT_CLEAR = 11,  /* text window: Circle clears the lines */
    TCOMP_STATE_WAIT_SCENE = 12,  /* scene window: Circle clears the lines */
    TCOMP_STATE_WAIT_FRAMES = 13, /* waitFrames countdown, then idle (menu: reveal) */
    TCOMP_STATE_INPUT = 14,       /* menu selecting / slider adjusting */
    TCOMP_STATE_DONE = 15,        /* menu chosen / slider confirmed */
    TCOMP_STATE_REVEAL = 16,      /* menu: query text reveal */
    TCOMP_STATE_WAIT_SCROLL = 17  /* text window: Circle scrolls one line */
};

/* waitFrames the opening and closing states count (OPENING counts up to the
 * first, CLOSING counts down from the second). */
#define TCOMP_OPEN_FRAMES 11
#define TCOMP_CLOSE_FRAMES 10

/* Control codes MSG_queuePop reports in queue.last (>= 128) for the commands
 * of a message script: "[waitkey(n)]", "[close()]", "[wait(n)]" etc. */
enum {
    MSG_CTRL_WAITKEY = 128, /* label.value is the close result */
    MSG_CTRL_CLEAR = 129,
    MSG_CTRL_WAIT = 131, /* label.value is the frame count */
    MSG_CTRL_CLOSE = 132,
    MSG_CTRL_CAPTION = 133 /* label.text becomes the window caption */
};

/* Text window geometry: the field-conversation (CF) and scene variants. */
#define TWIN_LINE_COUNT 3
/* The most lines whose pointers, buffers and caption fit a slot. The original had room for
 * four and checked nothing: a larger count ran past the slot. */
#define TWIN_LINE_COUNT_MAX 4
#define TWIN_LINE_BUFFER_SIZE 0xC0    /* bytes reserved per text line */
#define TWIN_CAPTION_BUFFER_SIZE 0x80 /* bytes reserved for the caption (textOutput) */
#define TWIN_CF_LINE_PITCH 0x18
#define TWIN_CF_LAYOUT_OFFSET 0x2A
#define TWIN_CF_WIDTH 0x1CC
#define TWIN_CF_HEIGHT 0x50
#define TWIN_SCENE_LINE_PITCH 0x1A
#define TWIN_SCENE_LAYOUT_OFFSET 0x30
#define TWIN_SCENE_WIDTH 0x1E0
#define TWIN_SCENE_HEIGHT 0x56
/* The scene window of the Japanese release: lines 34 pixels apart, for its glyphs of 24 rows. */
#define TWIN_SCENE_LINE_PITCH_JAPAN 0x22
#define TWIN_SCENE_HEIGHT_JAPAN 0x66
#define TWIN_SCENE_Y 324.0f /* screen row TWIN_initScene places the scene window at */

/* Widget slots of a text window (TWIN_create2). */
enum {
    TWIN_WIDGET_CLIP = 0,
    TWIN_WIDGET_MASK = 1,
    TWIN_WIDGET_LABEL = 2,
    TWIN_WIDGET_SCREEN_CLIP = 3,
    TWIN_WIDGET_FRAME = 4,
    TWIN_WIDGET_CURSOR = 5,
    TWIN_WIDGET_COUNT = 8
};

/* Widget slots of a menu (TMENU_init). */
enum {
    TMENU_WIDGET_CLIP = 0,
    TMENU_WIDGET_MASK = 1,
    TMENU_WIDGET_ITEMS = 2,
    TMENU_WIDGET_QUERY = 3,
    TMENU_WIDGET_SCREEN_CLIP = 4,
    TMENU_WIDGET_FRAME = 5,
    TMENU_WIDGET_ARROW_UP = 6,
    TMENU_WIDGET_ARROW_DOWN = 7,
    TMENU_WIDGET_CURSOR = 8,
    TMENU_WIDGET_COUNT = 16
};

/* Menu capacity: item rows, rows of the query text, and the height of a row. */
#define TMENU_ITEM_CAPACITY 16
#define TMENU_QUERY_LINES 3
#define TMENU_LINE_HEIGHT 24

/*
 * Inline storage of a slot, in pointer-sized units so that it is aligned for the pointer
 * tables that both kinds keep at its start.
 *
 * A text window lays out its line pointers, its line buffers (TWIN_LINE_BUFFER_SIZE each),
 * its caption (TWIN_CAPTION_BUFFER_SIZE) and a scratch area in it: 0x428 bytes in the
 * original, where a pointer took four bytes. A menu keeps the text of its items and of its
 * query there, and TMENU_addQuery2 the row pointers and rows of a query: 0x40C bytes in the
 * original. Both are sized here so that the larger pointers leave the same room for text.
 */
#define TWIN_LINE_DATA_SIZE 0x440
#define TMENU_TEXT_SIZE 0x480

/*
 * One slot of the `tcomponent` table that TWSYS_createComponent hands out, as every kind
 * but the menu reads it: the fields all kinds share, then those of the text window (the
 * layout and line fields) and of the slider (value, limits, digits). The menu kind is TMenu
 * below: it shares the fields up to ownerPosition and continues with its own.
 *
 * The record is a runtime structure with pointers. Its size and the place of its fields
 * differ from the original, whose offsets the comments give for reference. One thing is
 * fixed: the first word is the class word of a script object. A window or a menu is handed
 * to scripts as a xeno/util/Window or xeno/util/Menu instance, so the table lies in the
 * game's memory range (see x1_script_mem.h) and the word is a 32-bit reference.
 */
typedef struct TComponent {
    union {
        zref class_ref; /* +0x00: the dispatch table of the script class, set by x1_JNI_bindRecord */
        int class_word; /* +0x00: the same word as the Window natives store it */
    };
    unsigned char unmodeled_04[0x8];
    unsigned short pixelWidth;   /* +0xC: box width. Read as a signed halfword by TW_setPos and TWIN_popScene */
    unsigned short pixelHeight;  /* +0xE: box height */
    unsigned int flags;          /* +0x10: TCOMP_FLAG_ bits */
    unsigned short state;        /* +0x14: TCOMP_STATE_ */
    unsigned short kindAndGroup; /* +0x16: low nibble kind, bits 4-5 group, high byte slot index */
    unsigned char unmodeled_18[0x20 - 0x18];
    float x;          /* +0x20: screen location of every kind (TW_setPos, TMENU_create) */
    float y;          /* +0x24 */
    float brightness; /* +0x28: slider, subtracted from the order key of its digits */
    unsigned char unmodeled_2c[0x30 - 0x2c];
    short waitFrames;          /* +0x30: timer of the current state */
    unsigned short closeState; /* +0x32: result for the script: the waitkey value, 255 after closing */
    unsigned char unmodeled_34[0x40 - 0x34];
    int valueOffset;        /* +0x40: slider, the place of `value` in the record */
    Vector4 *ownerPosition; /* +0x44: TW_setPos's owner anchor */
    unsigned char unmodeled_48[0x50 - 0x48];
    /* The fields of the text window and of the slider. The original overlaid the two. */
    unsigned short textVerticalOffset;    /* +0x50: text window, scroll offset of the label */
    unsigned int options;                 /* +0x50: slider */
    EwContainerWidget *rootWidget;        /* +0x54: text window, root of its widget tree */
    unsigned char max_digits;             /* +0x54: slider */
    int value;                            /* +0x58: slider */
    int min_value;                        /* +0x5C: slider */
    int max_value;                        /* +0x60: slider */
    MsgBuffer *messageBuffer[2];          /* +0x9C: released by TWIN_dispose */
    short currentPage;                    /* +0xA4: lines shown since the last clear */
    short line_pitch;                     /* +0xA6: pixels between lines */
    char *textOutput;                     /* +0xA8: the caption buffer */
    MsgQueue queue;                       /* +0xAC: the pending text */
    unsigned int frameCounter;            /* +0xCC */
    EwWidget *widgets[TWIN_WIDGET_COUNT]; /* +0xD0 */
    unsigned int initializationWord0;     /* +0xF0 */
    unsigned int initializationWord1;     /* +0x108 */
    int pendingMessage;                   /* +0x120: the waitkey value */
    unsigned short lineWidths[24];        /* +0x14C: pixel width of each line */
    char **lineBufferPointers;            /* +0x17C: one pointer per line, in lineData */
    char *textScratchBuffer;              /* +0x180: the rest of lineData behind the caption */
    unsigned char lineCharacterOffset;    /* +0x184: write position in the current line */
    unsigned char currentLineIndex;       /* +0x185 */
    unsigned char layout_offset;          /* +0x186: set by the script's setSize, not read by the toolkit */
    unsigned char line_count;             /* +0x187 */
    char *lineData[TWIN_LINE_DATA_SIZE / sizeof(char *)]; /* +0x188: line pointers, then the buffers */
} TComponent;

/*
 * The menu kind of a slot, which TMENU_create returns as a TComponent. Its fields up to
 * ownerPosition are those of TComponent at the same places (checked below), so that the
 * code shared by all kinds reads a menu through TComponent.
 */
typedef struct TMenu {
    union {
        zref class_ref; /* +0x00 */
        int class_word;
    };
    unsigned char unmodeled_04[0x8];
    short width;                 /* +0x0C */
    short height;                /* +0x0E */
    unsigned int flags;          /* +0x10 */
    unsigned short state;        /* +0x14 */
    unsigned short kindAndGroup; /* +0x16 */
    unsigned char unmodeled_18[0x20 - 0x18];
    float x; /* +0x20 */
    float y; /* +0x24 */
    unsigned char unmodeled_28[0x30 - 0x28];
    short waitFrames;          /* +0x30: signed opening and countdown frames */
    unsigned short closeState; /* +0x32 */
    unsigned char unmodeled_34[0x44 - 0x34];
    Vector4 *ownerPosition; /* +0x44 */
    unsigned char unmodeled_48[0x50 - 0x48];
    unsigned int closePolicy;                     /* +0x50: bit 0 selects terminal state */
    signed char selectedItem;                     /* +0x54 */
    signed char selectionResult;                  /* +0x55: -1 for cancelled selection */
    unsigned char itemCount;                      /* +0x56 */
    unsigned char rowWidth;                       /* +0x57: TMENU_addQuery2, bytes of the widest query row */
    short firstVisibleItem;                       /* +0x58 */
    short visibleLineCount;                       /* +0x5A */
    MsgBuffer *msgBuffer[2];                      /* +0x60: released by TMENU_dispose */
    int requestedSelection;                       /* +0x68: opening flag 0x200 copies its low byte into selectedItem */
    MsgQueue queryQueue;                          /* +0xD8: the query text, converted */
    unsigned int frameCounter;                    /* +0xF8: cursor animation frame */
    EwContainerWidget *rootWidget;                /* +0xFC: root of its widget tree */
    EwWidget *widgets[TMENU_WIDGET_COUNT];        /* +0x100 */
    unsigned char itemCapacity;                   /* +0x140 */
    unsigned char queryLineCount;                 /* +0x141: lines of the query */
    signed char currentQueryLine;                 /* +0x142: signed index read by text reveal */
    signed char queryCharacterOffset;             /* +0x143: signed byte offset within a query line */
    char **queryLines;                            /* +0x144 */
    char *activeQueryId;                          /* +0x148: start of the active query text */
    const char **itemTexts;                       /* +0x14C */
    char *nextQueryId;                            /* +0x154: write position in queryText */
    const char *itemStorage[TMENU_ITEM_CAPACITY]; /* +0x158 */
    char *queryLineStorage[TMENU_QUERY_LINES];    /* +0x198 */
    union {
        char queryText[TMENU_TEXT_SIZE]; /* +0x1A4: inline string workspace */
        char *queryTextAlignment;        /* TMENU_addQuery2 keeps row pointers in the workspace */
    };
} TMenu;

#define TWSYS_SHARED_FIELD(component_field, menu_field)                                                                \
    _Static_assert(offsetof(TComponent, component_field) == offsetof(TMenu, menu_field),                               \
                   "TMenu shares " #component_field " with TComponent")
TWSYS_SHARED_FIELD(class_ref, class_ref);
TWSYS_SHARED_FIELD(pixelWidth, width);
TWSYS_SHARED_FIELD(pixelHeight, height);
TWSYS_SHARED_FIELD(flags, flags);
TWSYS_SHARED_FIELD(state, state);
TWSYS_SHARED_FIELD(kindAndGroup, kindAndGroup);
TWSYS_SHARED_FIELD(x, x);
TWSYS_SHARED_FIELD(y, y);
TWSYS_SHARED_FIELD(waitFrames, waitFrames);
TWSYS_SHARED_FIELD(closeState, closeState);
TWSYS_SHARED_FIELD(ownerPosition, ownerPosition);
#undef TWSYS_SHARED_FIELD

/* Functions and data used by other translation units. */
void x1_TWSYS_init(void);
void x1_TWSYS_update(void);
void x1_TWSYS_draw(void);
/* A piece of the field's frame that starts no logic frame: the windows' fades and scroll move
 * on, and on a frame without a logic frame the presses of the frame pad reach the windows,
 * menus and sliders that wait for them. */
void x1_TWSYS_piece(void);
void x1_TWSYS_setGRPStatus(int group, int status);
unsigned char x1_TWSYS_getGRPStatus(int group);
TComponent *x1_TWSYS_createComponent(int slotIndex, int kindAndGroup);
int x1_WIN_checkActiveWindow(void);

TComponent *x1_TWIN_create2(int index);
void x1_TWIN_init2(TComponent *window);
void x1_TWIN_dispose(TComponent *window);

TComponent *x1_TMENU_create(int slotIndex);
void x1_TMENU_dispose(TMenu *menu);
void x1_TMENU_addQuery(TMenu *menu, const char *text);
void x1_TMENU_setItem(TMenu *menu, int itemIndex, const char *text);
void x1_TMENU_addItem(TMenu *menu, const char *text);

unsigned char *x1_STRING_int(unsigned char *destination, int value);
void x1_STRING_h2zEUC(char *destination, const char *source);
int x1_PARSE_int(const char *text, int length, int radix);

#endif /* INCLUDE_MAIN_TWSYS_INIT_H */
