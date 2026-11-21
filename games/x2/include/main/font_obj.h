#ifndef INCLUDE_MAIN_FONT_OBJ_H
#define INCLUDE_MAIN_FONT_OBJ_H

#include "shared.h"
#include "main/xgl_tick.h"

/* FontObject.flags: FONT_OBJ_EASE selects fontTrackEase over fontTrackAdvance; FONT_OBJ_ACTIVE is set while moving. */
#define FONT_OBJ_EASE 0x2
#define FONT_OBJ_ACTIVE 0x10000
/* FontObject.flags bit set while an opening or closing step runs (fontObjUpdate, fontObjGetQuadCorners). */
#define FONT_OBJ_PHASE_RUNNING 0x20000

/* FontObject.move_phase. */
enum FontMovePhase { FONT_PHASE_IDLE, FONT_PHASE_OPENING, FONT_PHASE_CLOSING };

/* Four tracks at 0x00, then the words and bytes the callers touch. draw_bits is the Q word
 * fontObjDrawQuad receives; move_phase is 0 idle, 1 opening and 2 closing. The active flag
 * 0x10000 in flags is set when an opening starts and cleared when a closing ends or
 * fontObjAdvanceTracks runs. */
struct FontObject {
    struct FontTrack tracks[4];
    int draw_bits;
    int flags;
    unsigned char move_phase;
    unsigned char aux_state;
};

/* FontDrawItem.flags bits that fontObjDraw tests. */
enum FontDrawFlag {
    FONT_DRAW_COLOR_ALPHA = 0x4, /* alpha = colour alpha * opacity; else the opacity alone */
    FONT_DRAW_USE_SIZE = 0x8,    /* draw size from size_w and size_h instead of the cell */
    FONT_DRAW_OFFSET = 0x20,     /* add offset_x and offset_y to the cell position */
    FONT_DRAW_TRIM_BOTH = 0x100, /* shrink the far corner by 16 in x and y */
    FONT_DRAW_TRIM_X = 0x800,    /* shrink the far corner by 16 in x */
    FONT_DRAW_TRIM_Y = 0x1000,   /* shrink the far corner by 16 in y */
    FONT_DRAW_FLIP_X = 0x200,    /* swap the left and right screen edges */
    FONT_DRAW_FLIP_Y = 0x400     /* swap the top and bottom screen edges */
};

/* The cursor record of a text block or of a cursor buffer entry: the text pointer at +0x10 is
 * stored by fontObjSetText and cursorBufferSetText. */
/* local view: unit_size and text are pointers here (text at 0x10 is mode_flags in the shared CursorBuffer of
 * cursor_buffer.h). */
struct FontBlockCursor {
    int cursor;
    int previous_cursor;
    int capacity;
    unsigned char *unit_size;
    unsigned char *text;
    int status_flags;
    int count;
    int state;
    int aux_value;
    unsigned char mode;
    unsigned char step;
};

/* One 0xD4-byte text block (a slot of a text box stack): the origin track at +0x00 (its target y at
 * +0x0C is the scroll offset textBoxUpdate lowers one line at a time), the cursor record at +0x30 and
 * the sub-object, a FontObject, at +0x58. flags is zeroed by fontObjInitBlock, as are the four corner words. */
typedef struct FontTextBlock {
    struct FontTrack origin;
    unsigned int flags;
    int corners[4];
    struct FontBlockCursor cursor;
    struct FontObject sub_object;
} FontTextBlock;

union FontCursorCounter {
    unsigned char bytes[4];
    unsigned int packed;
};

/* One 0xD8-byte cursor buffer entry: a text block with a counter word at +0x30. */
struct FontCursorEntry {
    struct FontTrack origin;
    unsigned int flags;
    int corners[4];
    union FontCursorCounter counter;
    struct FontBlockCursor record;
    struct FontObject sub_object;
};

/* Functions of src/main/font_obj.c that other files call. */

void x2_fontObjSetPosition(struct FontObject *obj, int x, int y);
void x2_fontObjSetSize(struct FontObject *obj, int x, int y);
void x2_fontObjSetText(FontTextBlock *block, unsigned char *text);
void x2_fontObjSubStartOpen(FontTextBlock *block);

void x2_fontTrackSetPoint(struct FontTrack *track, int x, int y);
void x2_fontTrackSetBoth(struct FontTrack *track, int x, int y);
void x2_fontTrackAdvance(struct FontTrack *track);
int x2_fontTrackAtTarget(struct FontTrack *track);
void x2_fontObjAdvanceTracks(struct FontObject *object);
void **x2_fontObjClearRunLists(void);
void x2_fontObjClearSlots(void);
void x2_fontObjInitGlobals(void);
int x2_fontObjLoadTexture(int texture_index);
void x2_fontObjMarkSlotLoaded(unsigned char slot);
int x2_fontObjBuildBaseVifPacket(void);
void x2_fontObjResetState(void);
void x2_fontObjResetAndBuild(void);
void x2_fontObjResetBufferSlots(void);
void x2_fontObjResetColor(void);
void x2_fontObjResetOpacity(void);
void x2_fontObjSetColor(unsigned long long colour);
void x2_fontObjSetColorRgba(int r, int g, int b, int a);
void x2_fontObjSetAlpha(u64 alpha);
u64 x2_fontObjGetColor(void);
void x2_fontObjSetDepth(int depth);
void x2_fontObjSetOpacity(int opacity);
u8 x2_fontObjGetOpacity(void);
u16 x2_fontObjCellOffsetX(int index);
u16 x2_fontObjCellOffsetY(int index);
void x2_fontObjDrawQuad(int x0, int y0, int x1, int y1, int rgba_bits, int z_bits);
void x2_fontObjStartClose(struct FontObject *object);
void x2_fontObjStartOpen(struct FontObject *object);
void x2_fontObjSetDrawBits(struct FontObject *obj, int draw_bits);
struct FontTrack *x2_fontObjGetOriginTrack(struct FontObject *object);
struct FontTrack *x2_fontObjGetSizeTrack(struct FontObject *object);
void x2_fontObjInitBlock(FontTextBlock *block);
void x2_fontObjDrawText(FontTextBlock *block);
void x2_fontObjSubStartClose(FontTextBlock *block);
void x2_fontObjSubAdvanceTracks(FontTextBlock *block);
void x2_cursorBufferInitEntry(struct FontCursorEntry *entry);
void x2_cursorBufferSetText(struct FontCursorEntry *entry, unsigned char *text);
void x2_cursorBufferUpdateEntry(struct FontCursorEntry *entry);

/* The draw request fontObjDraw reads: cell index, screen position, offsets, size and flags. */
struct FontDrawItem {
    int cell_index;
    int x;
    int y;
    int offset_x;
    int offset_y;
    int size_w;
    int size_h;
    int flags;
};

void x2_fontObjDraw(struct FontDrawItem *item);

#endif /* INCLUDE_MAIN_FONT_OBJ_H */
