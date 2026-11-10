#ifndef INCLUDE_MAIN_EW_SPRT_SET_CURSOR_UV_H
#define INCLUDE_MAIN_EW_SPRT_SET_CURSOR_UV_H

/* Screen the widgets are laid out in. */
#define EW_SCREEN_WIDTH 512
#define EW_SCREEN_HEIGHT 448

/* Number of slots in the ewComponent widget table. */
#define EW_SLOT_COUNT 64

/* Widget kinds (EwWidget.type), as dispatched by EW_drawComoponent. The
   *_TEXT_PASS kinds are drawn in the second (text) pass of EW_draw instead of
   the primitive pass. */
enum {
    EW_TYPE_PANEL = 0,          /* label_put: shaded panel with a border */
    EW_TYPE_FRAME = 1,          /* frame_put: nine-patch frame */
    EW_TYPE_CONTAINER = 4,      /* owns a children[] array */
    EW_TYPE_SPRITE = 5,         /* sprt_put */
    EW_TYPE_CLIP = 6,           /* set_clip in the primitive pass */
    EW_TYPE_LABEL = 7,          /* lines of text */
    EW_TYPE_MASK = 8,           /* mask_put in the primitive pass */
    EW_TYPE_CLIP_TEXT_PASS = 9, /* set_clip in the text pass */
    EW_TYPE_MASK_TEXT_PASS = 10 /* mask_put in the text pass */
};

/* EwWidget.drawValue: depth/order key the widget is queued with. */
#define EW_ORDER_FRAME 0x00FFFFF0 /* also the key of the EW_sendPacket pass */
#define EW_ORDER_MASK 0x00FFFFF1
#define EW_ORDER_TEXT 0x00FFFFFF

/* Neutral colour scale of a label. Any other value makes the label blend its text by the
 * alpha that a mask widget left in the frame. */
#define EW_COLOR_SCALE_NEUTRAL 128

/* EwMaskState.blend bit: the gradient runs horizontally instead of vertically. */
#define EW_MASK_GRADIENT_HORIZONTAL 0x100

/* EwMaskState.fix: the two fill intensities (bits 8-15 and 16-23). */
#define EW_MASK_FIX_FULL 0x00808000 /* both 0x80 */
#define EW_MASK_FIX_NONE 0x00010100 /* both 1 */

/* Widget flag bits (EwWidget.flags). Top-level widgets drawn by EW_draw have
   ALLOCATED and VISIBLE set and CHILD clear. */
#define EW_FLAG_CHILD 0x2000 /* owned by a container (EW_addComponent) */
#define EW_FLAG_VISIBLE 0x4000
#define EW_FLAG_ALLOCATED 0x8000 /* slot in use (EW_create) */
#define EW_FLAG_STATE_MASK 0xE000
#define EW_FLAG_TOP_LEVEL_VISIBLE (EW_FLAG_ALLOCATED | EW_FLAG_VISIBLE)

/*
 * The widget records. Every kind starts with the same header (flags, type,
 * position, order key, size) and continues with its own state. The original
 * kept each widget in a slot of 0x28 bytes: 0x10 of header and 0x18 of state.
 * A slot is a runtime record that holds pointers, so in the port it is the
 * union EwSlot below and as large as its largest kind. The offsets in the
 * comments are the original ones.
 */
typedef struct EwMaskState {
    /* +0x00: the blend code of the mask in its low byte, four selectors of two
       bits each as the font's control code 15 takes them (the original wrote
       this word and the next one to the hardware as one blend setting). Bit
       0x100 is not part of the code: it selects one of mask_put's two vertex
       orders. */
    int blend;
    /* +0x04: byte 0 is the constant of the blend code. Bytes 1 and 2 are the
       two fill intensities of the mask's gradient, which mask_put reads
       back out of this word. */
    int fix;
} EwMaskState;

typedef struct EwContainerState {
    /* +0x00: children[] slot count. Zeroed by EW_create. The container's owner
       sets the real value right after EW_create returns (TWIN_create2 sets 8,
       TMENU_init sets 16) and EW_addComponent, EW_drawContainer and
       EW_dispose all read it as the children[] bound. */
    short childCapacity;
    /* +0x04: caller-owned array of child widget pointers, set by the same
       owners and read by the same three functions. */
    struct EwWidget **children;
    /* +0x08/+0x0C: zeroed by EW_create and never read for a container. */
    int unusedByContainer[2];
} EwContainerState;

typedef struct EwContainerWidget {
    unsigned short flags;
    unsigned short type;
    short x;
    short y;
    int drawValue;
    short width;
    short height;
    EwContainerState x1_container;
} EwContainerWidget;

typedef struct EwMaskWidget {
    unsigned short flags;
    unsigned short type;
    short x;
    short y;
    int z;
    short width;
    short height;
    EwMaskState mask;
} EwMaskWidget;

typedef struct EwLabelWidget {
    unsigned short flags;
    unsigned short type;
    short x;
    short y;
    int z;
    short width;
    short height;
    unsigned char unmodeled_10[2];
    /* +0x12: line pitch in pixels. EW_drawComoponent advances the y position
       by it after each line. */
    short linePitch;
    /* +0x14: number of lines, or negative to count up to the first null entry
       of textLines[]. */
    short lineCount;
    /* +0x16: index of the first line drawn. */
    short firstLine;
    /* +0x18: colour scale. EW_drawComoponent compares it with 128 (the neutral
       value) and prints the destination-alpha blend command when it differs. */
    int colorScale;
    /* +0x1C: optional per-line widths used to centre each line. */
    unsigned short *lineWidths;
    /* +0x20: font control string printed before the lines. */
    const unsigned char *textStyle;
    /* +0x24: array of line strings. */
    char **textLines;
} EwLabelWidget;

typedef struct EwWidget {
    unsigned short flags;
    unsigned short type;
    short x;
    short y;
    int drawValue;
    short width;
    short height;
} EwWidget;

typedef struct EwSpriteState {
    /* +0x00/+0x02: cleared/set by sprt_init and not read again. */
    short flags;
    signed char alpha;
    /* +0x04/+0x06: texture cell origin in pixels of the window texture,
       written by EW_sprtSetCursorUV and read by sprt_put. */
    unsigned short u;
    unsigned short v;
} EwSpriteState;

typedef struct EwSpriteWidget {
    unsigned short flags;
    unsigned short type;
    short x;
    short y;
    int z;
    short width;
    short height;
    EwSpriteState sprite;
} EwSpriteWidget;

typedef struct EwFrameState {
    /* +0x00: cleared by frame_init and not read again. */
    short flags;
    /* +0x02: default alpha (0x80 is opaque). Not read again: frame_put draws
       with a constant alpha of the same value. */
    signed char alpha;
} EwFrameState;

typedef struct EwFrameWidget {
    unsigned short flags;
    unsigned short type;
    short x;
    short y;
    int drawValue;
    short width;
    short height;
    EwFrameState frame;
} EwFrameWidget;

/* One slot of the widget table. */
typedef union EwSlot {
    EwWidget widget;
    EwContainerWidget x1_container;
    EwMaskWidget mask;
    EwLabelWidget label;
    EwSpriteWidget sprite;
    EwFrameWidget frame;
} EwSlot;

/* Functions used by other translation units. */
void x1_EW_init(void);
EwWidget *x1_EW_create(int index, int type);
void x1_EW_dispose(EwContainerWidget *widget);
int x1_EW_addComponent(EwContainerWidget *widget, int index, EwWidget *child);
void x1_EW_sprtSetCursorUV(EwSpriteWidget *widget, int mode, int cell);
void x1_EW_draw(void);

#endif /* INCLUDE_MAIN_EW_SPRT_SET_CURSOR_UV_H */
