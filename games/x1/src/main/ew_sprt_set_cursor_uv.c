#include "common.h"

#include "main/ew_sprt_set_cursor_uv.h"
#include "ew_sprt_set_cursor_uv.h"

#include "shared.h"
#include "main/xgl_font.h"
#include "x1_window.h"
#include "x1_frame.h"
#include "zohar/zr.h"

/*
 * Drawing of the widgets.
 *
 * The original built a hardware packet for every frame, sprite, mask and clip and sent it
 * from inside the font queue. The port draws the same primitives into the frame that the
 * font's draw cursor carries, through the 2D interface of the render services: the same
 * corners, colors, texture regions, blend and order.
 *
 * Widget coordinates are pixels of the 512 by 448 picture. The original added the place of
 * the picture in the hardware's drawing space (1792, 1824) to every vertex. The render
 * services take picture coordinates, so nothing is added here. Positions have 4 fraction
 * bits on both sides. A texture position is a texel with 4 fraction bits in the original
 * and a fraction of the image's size here.
 */

/* Draw passes: the primitive pass (EW_sendPacket) and the text pass (EW_draw). */
#define EW_PASS_PACKET 1
#define EW_PASS_TEXT 2

/* Default line pitch of a new label. */
#define EW_LABEL_LINE_HEIGHT 24
/* Default alpha of a new frame (0x80 is opaque). */
#define EW_FRAME_ALPHA_DEFAULT 0x60
/* Border pieces of the frame (rows of frameUV) drawn by frame_put/label_put. */
#define EW_FRAME_PIECE_COUNT 8
/* label_put draws the border pieces whose bit is set (bit i = piece i). */
#define EW_LABEL_PIECE_MASK 0x3D
/* A border piece reaches this far out of the widget's rectangle, with 4 fraction bits. */
#define EW_FRAME_BORDER 256

/* The blend code of the frames, sprites and panels: (Cs - Cd) * As + Cd. */
#define EW_BLEND_NORMAL 0x44
/* The vertex color that leaves a texel as it is, and the alpha of frames and panels. */
#define EW_COLOR_NEUTRAL 128
#define EW_FRAME_ALPHA 96
/* The middle of a frame repeats this many texels of the window texture's corner in both
 * directions (the original's region repeat with a mask of 127 and an offset of 0). */
#define EW_FRAME_TILE 128

void x1_EW_drawComoponent(FontDrawCursor *x1_cursor, EwWidget *widget);

static void container_init(EwContainerState *x1_container);

static void frame_put(FontDrawCursor *x1_cursor, EwWidget *widget);

/* mask_put and set_clip are called back by the font queue in the text pass,
 * with the widget as argument. EW_draw queues EW_sendPacket with a null
 * argument. */
static void label_put(FontDrawCursor *x1_cursor, EwLabelWidget *widget);
static void mask_put(FontDrawCursor *x1_cursor, void *arg);
static void set_clip(FontDrawCursor *x1_cursor, void *arg);
static void sprt_put(FontDrawCursor *x1_cursor, EwSpriteWidget *widget);
static void mask_draw(FontDrawCursor *x1_cursor, EwMaskWidget *widget);
static void clip_set(FontDrawCursor *x1_cursor, EwWidget *widget);
static int ew_send_mode = 0;

/* Mutable font colour command. Opcode 0x0f consumes three parameter bytes,
 * including the embedded zero, before the terminal zero. */
char x1_mutableFontColorCommand[5] = "\017D\000\200";

static char *tmp_0 = x1_mutableFontColorCommand;

/* Texture rectangles of the eight border pieces, in texels with 4 fraction bits: left,
 * top, right, bottom. Top and bottom edge, left and right edge, then the four corners. */
static unsigned int frameUV[8][4] = {
    {0x000, 0x800, 0x800, 0x900}, {0x000, 0x900, 0x800, 0xA00}, {0x800, 0x000, 0x900, 0x800},
    {0x900, 0x000, 0xA00, 0x800}, {0x800, 0x800, 0x900, 0x900}, {0x900, 0x800, 0xA00, 0x900},
    {0x800, 0x900, 0x900, 0xA00}, {0x900, 0x900, 0xA00, 0xA00},
};

/* The widget table: 64 slots of 0x28 bytes in the original. */
EwSlot x1_ewComponent[EW_SLOT_COUNT];

/*
 * The clip rectangle that set_clip left, for the primitives drawn behind it. The original
 * set the hardware's clip, which stayed until the next set_clip or the next frame. Here it
 * is part of the state of every draw of this file, and it starts each frame open.
 */
static struct {
    int enabled;
    short x, y, width, height;
} ewClip;

/* The window texture during a pass, with its size in texels. */
static struct {
    ZrImage *image;
    int width, height;
} ewTexture;

/* Font style a new label starts with. */
const unsigned char x1_labelFontStyleTable[0x20] = {0x0D, 0x02, 0x0E, 0x02, 0x03, 0x18, 0x18, 0x18, 0x0F, 0x00, 0x00,
                                                    0x80, 0x0C, 0x80, 0x80, 0x80, 0x15, 0x02, 0x02, 0x04, 0x19, 0x03,
                                                    0x15, 0x03, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

/* Sets the sprite's texture origin (u, v) to a cell of an atlas grid. mode
 * selects the atlas region and the grid shift and mask used for the cell. */
void x1_EW_sprtSetCursorUV(EwSpriteWidget *widget, int mode, int cell) {
    EwSpriteState *sprite = &widget->sprite;
    int vCoord;
    int uBase;
    int mask = 3;
    int shift = 2;

    switch (mode) {
    case 0:
    default:
        uBase = 0;
        vCoord = 0xC0;
        mask = 7;
        shift = 1;
        break;
    case 1:
        uBase = 0x40;
        vCoord = 0xA0;
        break;
    case 2:
        uBase = 0;
        vCoord = 0xB0;
        break;
    case 3:
        uBase = 0x40;
        vCoord = 0xB0;
        break;
    }
    sprite->v = vCoord;
    sprite->u = uBase + (((cell >> shift) & mask) << 4);
}

static void frame_init(EwFrameState *frame) {
    frame->flags = 0;
    frame->alpha = EW_FRAME_ALPHA_DEFAULT;
}

static void sprt_init(EwSpriteState *sprite) {
    sprite->flags = 0;
    sprite->alpha = -0x80;
}

static void mask_init(EwMaskState *mask) {
    mask->blend = 0x60;
    mask->fix = 0x80 << 8;
}

/*
 * The named blend of a blend code: four selectors of two bits each, A, B, C and D of
 * (A - B) * C + D, where 0 is the source color (for C the source alpha), 1 the destination
 * and 2 nothing (for C the constant). The toolkit uses 0x44 for its textured primitives and
 * a mask starts with 0x60, which leaves the color as it is. Other codes that a caller may
 * store in a mask are mapped as far as the render services name them.
 */
static int blend_from_code(unsigned int code) {
    unsigned int a = code & 3, b = (code >> 2) & 3, c = (code >> 4) & 3, d = (code >> 6) & 3;

    if (a == b) {
        return d == 0 ? ZR_BLEND_NONE : d == 1 ? ZR_BLEND_KEEP : ZR_BLEND_ZERO;
    }
    if (a == 0 && b == 1 && d == 1) {
        return c == 2 ? ZR_BLEND_FIXED : ZR_BLEND_NORMAL;
    }
    if (a == 0 && b == 2 && d == 1) {
        return c == 2 ? ZR_BLEND_FIXED_ADD : ZR_BLEND_ADD;
    }
    if (a == 2 && b == 0 && d == 1) {
        return c == 2 ? ZR_BLEND_FIXED_SUBTRACT : ZR_BLEND_SUBTRACT;
    }
    if (a == 1 && b == 0 && c == 1 && d == 0) {
        return ZR_BLEND_DEST_ALPHA;
    }
    return ZR_BLEND_NORMAL;
}

/*
 * The state of a draw of this file.
 *
 * In the primitive pass the original's test setting let every pixel through, wrote color
 * and alpha and left the depth alone (an alpha test that always fails and then writes the
 * picture only, a depth test that always passes). In the text pass a mask is drawn with the
 * font's setting: the depth test is "nearer than what is there" and the depth is written.
 *
 * The frame's alpha is written as computed. Its top bit is the mask of the render services,
 * so the mask follows the alpha of each pixel.
 */
static void ew_state(ZrState *state, unsigned int blend_code, unsigned int fix, int textured) {
    zr_state_default(state);
    state->blend = blend_from_code(blend_code);
    state->fixed_alpha = fix;
    state->alpha_test = ZR_ATEST_ALWAYS;
    if (ew_send_mode & EW_PASS_PACKET) {
        state->depth_test = ZR_DEPTH_ALWAYS;
        state->depth_write = 0;
    } else {
        state->depth_test = ZR_DEPTH_GREATER;
        state->depth_write = 1;
    }
    state->mask_write = ZR_MASK_FROM_ALPHA;
    state->texture_function = ZR_TFX_MODULATE;
    state->texture_alpha = 1;
    /* Enlarged texels are not smoothed, and nothing here is drawn smaller. */
    state->filter_linear = 0;
    if (textured) {
        state->texture.kind = ZR_TEXTURE_IMAGE;
        state->texture.image = ewTexture.image;
        /* PORT: filter high-resolution replacement pictures (scale > 1) linearly. */
        state->filter_linear = ewTexture.image != 0 && zr_image_scale(ewTexture.image) > 1;
    }
    if (ewClip.enabled) {
        state->scissor_enable = 1;
        state->scissor[0] = ewClip.x;
        state->scissor[1] = ewClip.y;
        state->scissor[2] = ewClip.width;
        state->scissor[3] = ewClip.height;
    }
}

static unsigned int ew_color(unsigned int red, unsigned int green, unsigned int blue, unsigned int alpha) {
    return (red & 0xff) | (green & 0xff) << 8 | (blue & 0xff) << 16 | (alpha & 0xff) << 24;
}

/* One vertex: a position with 4 fraction bits and a texture position in sixteenths of a texel. */
static void ew_vertex(Zr2dVertex *vertex, int x, int y, int z, int u, int v, unsigned int rgba) {
    memset(vertex, 0, sizeof(*vertex));
    vertex->x = x;
    vertex->y = y;
    vertex->z = (unsigned int)z & 0xFFFFFFu;
    vertex->rgba = rgba;
    if (ewTexture.image != 0) {
        vertex->s = (float)u / (float)(ewTexture.width * 16);
        vertex->t = (float)v / (float)(ewTexture.height * 16);
    }
    vertex->q = 1.0f;
    vertex->fog = 255;
}

/* One sprite of the window texture between two corners. It takes its color and depth from
 * the second corner, as the original's sprites did. */
static void ew_sprite(ZrFrame *frame, int x0, int y0, int u0, int v0, int x1, int y1, int u1, int v1, int z,
                      unsigned int rgba) {
    Zr2dVertex corners[2];
    /* PORT: when promoted to linear filtering for an HD replacement, align corners to pixel-area
     * boundaries (-0.5 pixel) so texel centres stay aligned without shifting or bleeding. */
    const int half = ewTexture.image != 0 && zr_image_scale(ewTexture.image) > 1 ? 8 : 0;

    ew_vertex(&corners[0], x0 - half, y0 - half, z, u0, v0, rgba);
    ew_vertex(&corners[1], x1 - half, y1 - half, z, u1, v1, rgba);
    zr_2d_sprite(frame, corners);
}

/* The corners of the eight border pieces around a rectangle, two per piece in the order of
 * frameUV: each piece lies outside the rectangle and is 16 pixels thick. */
static void border_corners(int xs[16], int ys[16], int left, int top, int right, int bottom) {
    xs[0] = xs[2] = left;
    xs[1] = xs[3] = right;
    xs[4] = left - EW_FRAME_BORDER;
    xs[5] = left;
    xs[6] = right;
    xs[7] = right + EW_FRAME_BORDER;
    xs[8] = left - EW_FRAME_BORDER;
    xs[9] = left;
    xs[10] = right;
    xs[11] = right + EW_FRAME_BORDER;
    xs[12] = left - EW_FRAME_BORDER;
    xs[13] = left;
    xs[14] = right;
    xs[15] = right + EW_FRAME_BORDER;
    ys[0] = top - EW_FRAME_BORDER;
    ys[1] = top;
    ys[2] = bottom;
    ys[3] = bottom + EW_FRAME_BORDER;
    ys[4] = ys[6] = top;
    ys[5] = ys[7] = bottom;
    ys[10] = top - EW_FRAME_BORDER;
    ys[11] = top;
    ys[14] = bottom;
    ys[15] = bottom + EW_FRAME_BORDER;
    ys[8] = top - EW_FRAME_BORDER;
    ys[9] = top;
    ys[12] = bottom;
    ys[13] = bottom + EW_FRAME_BORDER;
}

/*
 * Allocates a ewComponent slot and initializes it for the given type.
 * index < 0 takes the first free slot. Each slot holds the shared header
 * (flags, widget type, position, order key, size) followed by the state of
 * its type, which the corresponding *_init function sets up.
 */
EwWidget *x1_EW_create(int index, int type) {
    EwWidget *widget;
    int i;

    widget = 0;
    if (index < 0) {
        for (i = 0; i < EW_SLOT_COUNT; i++) {
            if ((x1_ewComponent[i].widget.flags & EW_FLAG_ALLOCATED) == 0) {
                index = i;
                break;
            }
        }
    }
    if ((unsigned int)index < EW_SLOT_COUNT) {
        widget = &x1_ewComponent[index].widget;
        widget->type = type;
        widget->flags = EW_FLAG_ALLOCATED;
        switch (widget->type) {
        case EW_TYPE_FRAME: frame_init(&((EwFrameWidget *)widget)->frame); break;
        case EW_TYPE_SPRITE: sprt_init(&((EwSpriteWidget *)widget)->sprite); break;
        case EW_TYPE_CONTAINER: container_init(&((EwContainerWidget *)widget)->x1_container); break;
        case EW_TYPE_MASK:
        case EW_TYPE_MASK_TEXT_PASS: mask_init(&((EwMaskWidget *)widget)->mask); break;
        case EW_TYPE_LABEL: {
            EwLabelWidget *label = (EwLabelWidget *)widget;

            label->lineCount = -1;
            label->linePitch = EW_LABEL_LINE_HEIGHT;
            label->textStyle = x1_labelFontStyleTable;
            label->colorScale = EW_COLOR_SCALE_NEUTRAL;
            label->textLines = 0;
            label->firstLine = 0;
            label->lineWidths = 0;
            break;
        }
        }
    }
    return widget;
}

/* Clears the allocated flag of a container's children, then of the container. */
void x1_EW_dispose(EwContainerWidget *widget) {
    EwWidget **firstChild;
    EwWidget **children;
    EwWidget *child;
    int capacity;
    int remaining;

    if (widget->type == EW_TYPE_CONTAINER) {
        firstChild = widget->x1_container.children;
        if (firstChild != 0) {
            capacity = widget->x1_container.childCapacity;
            if (capacity > 0) {
                children = firstChild;
                remaining = capacity;
                do {
                    child = *children;
                    children++;
                    if (child != 0) {
                        child->flags = 0;
                    }
                    remaining--;
                } while (remaining != 0);
            }
        }
    }
    widget->flags = 0;
}

/*
 * Stores child in a container's children array and returns the slot used,
 * or -1 on failure. index -1 takes the first empty slot, other negative
 * values the last empty slot, and 0 or more that slot.
 */
int x1_EW_addComponent(EwContainerWidget *widget, int index, EwWidget *child) {
    EwWidget **children;
    int capacity;
    int i;

    if (widget->type != EW_TYPE_CONTAINER || (children = widget->x1_container.children) == 0) {
        return -1;
    }
    if (child == 0) {
        return -1;
    }
    capacity = widget->x1_container.childCapacity;
    if (index < 0) {
        if (index == -1) {
            for (i = 0; i < capacity; i++) {
                if (children[i] == 0) {
                    index = i;
                    break;
                }
            }
        } else {
            for (i = capacity - 1; i >= 0; i--) {
                if (children[i] == 0) {
                    index = i;
                    break;
                }
            }
        }
    }
    if (index >= 0 && index < capacity) {
        child->flags |= EW_FLAG_CHILD;
        children[index] = child;
    } else {
        index = -1;
    }
    return index;
}

/* Draws each visible child of a container. */
void x1_EW_drawContainer(FontDrawCursor *x1_cursor, EwContainerState *x1_container) {
    EwWidget **firstChild;
    EwWidget **children;
    EwWidget *child;
    short capacity;
    int count;

    firstChild = x1_container->children;
    if (firstChild != 0) {
        capacity = x1_container->childCapacity;
        if (capacity > 0) {
            children = firstChild;
            count = capacity;
            do {
                child = *children;
                children++;
                if (child != 0 && (child->flags & EW_FLAG_VISIBLE)) {
                    x1_EW_drawComoponent(x1_cursor, child);
                }
                count--;
            } while (count != 0);
        }
    }
}

/* Draws one widget according to its type. Each case runs only in the pass(es)
 * selected by ew_send_mode. */
void x1_EW_drawComoponent(FontDrawCursor *x1_cursor, EwWidget *widget) {
    switch (widget->type) {
    case EW_TYPE_PANEL:
        if (ew_send_mode & EW_PASS_PACKET) {
            label_put(x1_cursor, (EwLabelWidget *)widget);
        }
        break;
    case EW_TYPE_FRAME:
        if (ew_send_mode & EW_PASS_PACKET) {
            frame_put(x1_cursor, widget);
        }
        break;
    case EW_TYPE_CONTAINER: x1_EW_drawContainer(x1_cursor, &((EwContainerWidget *)widget)->x1_container); break;
    case EW_TYPE_SPRITE:
        if (ew_send_mode & EW_PASS_PACKET) {
            sprt_put(x1_cursor, (EwSpriteWidget *)widget);
        }
        break;
    case EW_TYPE_CLIP:
        if (ew_send_mode & EW_PASS_PACKET) {
            clip_set(x1_cursor, widget);
        }
        break;
    case EW_TYPE_MASK:
        if (ew_send_mode & EW_PASS_PACKET) {
            mask_draw(x1_cursor, (EwMaskWidget *)widget);
        }
        break;
    case EW_TYPE_CLIP_TEXT_PASS:
        if (ew_send_mode & EW_PASS_TEXT) {
            x1_xglFontPrintExtFunc(widget->drawValue, set_clip, widget);
        }
        break;
    case EW_TYPE_MASK_TEXT_PASS:
        if (ew_send_mode & EW_PASS_TEXT) {
            x1_xglFontPrintExtFunc(widget->drawValue, mask_put, widget);
        }
        break;
    case EW_TYPE_LABEL: {
        EwLabelWidget *label;
        char **lines;
        unsigned short *lineWidths;
        int lineHeight;
        int firstLine;
        int endLine;
        const unsigned char *fontStyle;
        int colorScale;
        int x;
        int y;
        int i;
        int centeredX;

        /* Text pass: prints the lines from firstLine, advancing y by the line pitch. */
        if ((ew_send_mode & EW_PASS_TEXT) == 0) {
            return;
        }
        label = (EwLabelWidget *)widget;
        lines = label->textLines;
        x = label->x;
        y = label->y;
        fontStyle = label->textStyle;
        colorScale = label->colorScale;
        if (lines == 0) {
            return;
        }
        lineHeight = label->linePitch;
        firstLine = label->firstLine;
        lineWidths = label->lineWidths;
        endLine = label->lineCount;
        if (endLine < 0) {
            i = firstLine;
            while (lines[i] != 0) {
                i++;
            }
            endLine = i;
        } else {
            endLine += firstLine;
        }
        x1_xglFontPrint(x, y, label->z, (const char *)fontStyle);
        /* A scale other than the neutral one switches the text to the blend with the
         * frame's alpha, (Cd - Cs) * Ad + Cs: the text shows where the mask widget left a
         * low alpha and is hidden where it left a full one. */
        if (colorScale != EW_COLOR_SCALE_NEUTRAL) {
            tmp_0[1] = 0x11;
            x1_xglFontPrint(0, 0, label->z, tmp_0);
        }
        for (i = firstLine; i < endLine; i++) {
            x = label->x;
            if (lines[i] != 0) {
                if (lineWidths != 0) {
                    centeredX = x + label->width / 2;
                    /* PORT: centred by the width of the line as it is shown, which the button
                     * names of the Xbox set can make shorter than the game measured it. */
                    centeredX -= ((short)lineWidths[i] + x1_xglFontButtonsWidthChange(lines[i])) / 2;
                    x1_xglFontPrint(centeredX, y, label->z, lines[i]);
                } else {
                    x1_xglFontPrint(x, y, label->z, lines[i]);
                }
            }
            y += lineHeight;
        }
        break;
    }
    case 2:
    case 3:
    default: break;
    }
}

/* Clears the flags of every widget slot. */
void x1_EW_init(void) {
    int i;

    for (i = EW_SLOT_COUNT - 1; i >= 0; i--) {
        x1_ewComponent[i].widget.flags = 0;
    }
}

/*
 * Font-queue callback for the primitive pass: draws the visible top-level widgets. The
 * original uploaded the window texture over the glyph sheets before the pass and the glyph
 * sheets again behind it. Here the pass takes the image of the window texture, and the
 * font module gets its own draw state back at the end.
 */
void x1_EW_sendPacket(FontDrawCursor *x1_cursor, void *argument) {
    int i;

    x1_xglFontReloadTexture(x1_cursor, 2);
    ew_send_mode = EW_PASS_PACKET;
    ewClip.enabled = 0;
    ewTexture.image = x1_window_texture(&ewTexture.width, &ewTexture.height);
    x1_frame_layer_begin(ZR_LAYER_INTERFACE);
    for (i = 0; i < EW_SLOT_COUNT; i++) {
        if ((x1_ewComponent[i].widget.flags & EW_FLAG_STATE_MASK) == EW_FLAG_TOP_LEVEL_VISIBLE) {
            x1_EW_drawComoponent(x1_cursor, &x1_ewComponent[i].widget);
        }
    }
    x1_frame_layer_end();
    x1_xglFontReloadTexture(x1_cursor, 1);
    ew_send_mode = 0;
}

/* Queues the primitive pass, then runs the text pass over the visible top-level widgets. */
void x1_EW_draw(void) {
    int i;

    x1_xglFontPrintExtFunc(EW_ORDER_FRAME, x1_EW_sendPacket, 0);
    ew_send_mode = EW_PASS_TEXT;
    for (i = 0; i < EW_SLOT_COUNT; i++) {
        if ((x1_ewComponent[i].widget.flags & EW_FLAG_STATE_MASK) == EW_FLAG_TOP_LEVEL_VISIBLE) {
            x1_EW_drawComoponent(0, &x1_ewComponent[i].widget);
        }
    }
}

static void container_init(EwContainerState *x1_container) {
    x1_container->children = 0;
    x1_container->childCapacity = 0;
    x1_container->unusedByContainer[0] = 0;
    x1_container->unusedByContainer[1] = 0;
}

/*
 * Draws a mask widget: four vertices over its rectangle, without a texture, with the blend
 * of its blend word. The two colors come from bits 16-23 and 8-15 of the fix word, as red,
 * green, blue and alpha alike. Bit 0x100 of the blend word sets the vertex order: when it is
 * set, the top two vertices take the first color and the bottom two the second. When it is
 * clear, the left two take the first color and the right two the second.
 *
 * With the blend code a mask starts with (0x60) the picture's color stays as it is, and the
 * mask only writes the frame's alpha and the depth: a label drawn behind it with the
 * destination-alpha blend then shows through where that alpha is low.
 */
static void mask_draw(FontDrawCursor *x1_cursor, EwMaskWidget *widget) {
    EwMaskState *mask = &widget->mask;
    ZrState state;
    Zr2dVertex strip[4];
    int left;
    int top;
    int width;
    int height;
    int z;
    unsigned int first;
    unsigned int second;

    if (x1_cursor == 0 || x1_cursor->frame == 0) {
        return;
    }
    width = widget->width << 4;
    height = widget->height << 4;
    left = widget->x << 4;
    top = widget->y << 4;
    z = widget->z;
    first = (unsigned char)(mask->fix >> 16);
    first = ew_color(first, first, first, first);
    second = (unsigned char)(mask->fix >> 8);
    second = ew_color(second, second, second, second);
    if ((mask->blend & EW_MASK_GRADIENT_HORIZONTAL) == 0) {
        ew_vertex(&strip[0], left, top, z, 0, 0, first);
        ew_vertex(&strip[1], left, top + height, z, 0, 0, first);
        ew_vertex(&strip[2], left + width, top, z, 0, 0, second);
        ew_vertex(&strip[3], left + width, top + height, z, 0, 0, second);
    } else {
        ew_vertex(&strip[0], left, top, z, 0, 0, first);
        ew_vertex(&strip[1], left + width, top, z, 0, 0, first);
        ew_vertex(&strip[2], left, top + height, z, 0, 0, second);
        ew_vertex(&strip[3], left + width, top + height, z, 0, 0, second);
    }
    ew_state(&state, (unsigned int)mask->blend & 0xff, (unsigned int)mask->fix & 0xff, 0);
    zr_2d_set_state(x1_cursor->frame, &state);
    zr_2d_strip(x1_cursor->frame, strip, 4);
}

/*
 * The mask as a callback of the font queue. The draw changed the frame's state, so the font
 * module gets its own back. The original left its blend setting in place for the glyphs
 * behind it. Every label sets the blend itself before its first line, so the texts of the
 * toolkit come out the same.
 */
static void mask_put(FontDrawCursor *x1_cursor, void *arg) {
    x1_frame_layer_begin(ZR_LAYER_INTERFACE);
    mask_draw(x1_cursor, (EwMaskWidget *)arg);
    x1_frame_layer_end();
    x1_xglFontReloadTexture(x1_cursor, 0);
}

/* Draws a sprite widget: one cell of the window texture at its own size, blended by its alpha. */
static void sprt_put(FontDrawCursor *x1_cursor, EwSpriteWidget *widget) {
    ZrState state;
    EwSpriteState *sprite;
    int texU;
    int texV;
    int width;
    int height;
    int screenX;
    int screenY;
    int z;

    if (x1_cursor == 0 || x1_cursor->frame == 0 || ewTexture.image == 0) {
        return;
    }
    sprite = &widget->sprite;
    texU = sprite->u << 4;
    texV = sprite->v << 4;
    screenX = widget->x << 4;
    screenY = widget->y << 4;
    width = widget->width << 4;
    height = widget->height << 4;
    z = widget->z;
    /* The texture repeats, which a cell inside the texture never needs. */
    ew_state(&state, EW_BLEND_NORMAL, 0, 1);
    state.clamp_u = 0;
    state.clamp_v = 0;
    zr_2d_set_state(x1_cursor->frame, &state);
    ew_sprite(x1_cursor->frame, screenX, screenY, texU, texV, screenX + width, screenY + height, texU + width,
              texV + height, z, ew_color(EW_COLOR_NEUTRAL, EW_COLOR_NEUTRAL, EW_COLOR_NEUTRAL, EW_COLOR_NEUTRAL));
}

/*
 * Sets the clip to the widget rectangle, clamped to the screen, for the primitives of this
 * file and for the text. The last two rows of the rectangle are left out, as the original
 * wrote the bottom limit as bottom - 2.
 */
static void clip_set(FontDrawCursor *x1_cursor, EwWidget *widget) {
    int top;
    int left;
    int bottom;
    int right;
    int extend;

    left = widget->x;
    top = widget->y;
    right = left + widget->width - 1;
    bottom = top + widget->height - 1;
    extend = x1_frame_picture_extend();
    if (left == 0 && widget->width == EW_SCREEN_WIDTH && top == 0 && widget->height == EW_SCREEN_HEIGHT) {
        /* The clip of the whole picture covers a wide picture too. */
        left -= extend;
        right += extend;
    }
    if (top < 0) {
        top = 0;
    }
    /* The picture runs from -extend to the original width plus extend. */
    if (left < -extend) {
        left = -extend;
    }
    if (right > EW_SCREEN_WIDTH - 1 + extend) {
        right = EW_SCREEN_WIDTH - 1 + extend;
    }
    if (bottom > EW_SCREEN_HEIGHT - 1) {
        bottom = EW_SCREEN_HEIGHT - 1;
    }
    bottom -= 2;
    ewClip.enabled = 1;
    ewClip.x = left;
    ewClip.y = top;
    ewClip.width = right >= left ? right - left + 1 : 0;
    ewClip.height = bottom >= top ? bottom - top + 1 : 0;
    x1_font_clip(x1_cursor, ewClip.x, ewClip.y, ewClip.width, ewClip.height);
}

static void set_clip(FontDrawCursor *x1_cursor, void *arg) {
    clip_set(x1_cursor, (EwWidget *)arg);
}

/* Returns the bit index when value is a power of two, else 0 (also for 1). */
static int checkN2(int value) {
    int bitIndex;
    unsigned int bitMask;

    bitIndex = 0;
    do {
        bitMask = 1U << bitIndex;
        if ((unsigned int)value == bitMask) {
            return bitIndex;
        }
        bitIndex++;
    } while (bitIndex < 32);

    return 0;
}

/* The eight border pieces around a rectangle, or those whose bit is set in `pieces`. */
static void border_put(ZrFrame *frame, int left, int top, int right, int bottom, int z, int pieces) {
    int xs[16];
    int ys[16];
    ZrState state;
    int i;

    /* The pieces are drawn with clamped texture positions. */
    ew_state(&state, EW_BLEND_NORMAL, 0, 1);
    state.clamp_u = 1;
    state.clamp_v = 1;
    zr_2d_set_state(frame, &state);
    border_corners(xs, ys, left, top, right, bottom);
    for (i = 0; i < EW_FRAME_PIECE_COUNT; i++) {
        if (pieces & 1) {
            ew_sprite(frame, xs[i * 2], ys[i * 2], frameUV[i][0], frameUV[i][1], xs[i * 2 + 1], ys[i * 2 + 1],
                      frameUV[i][2], frameUV[i][3], z,
                      ew_color(EW_COLOR_NEUTRAL, EW_COLOR_NEUTRAL, EW_COLOR_NEUTRAL, EW_FRAME_ALPHA));
        }
        pieces >>= 1;
    }
}

/*
 * Draws a frame widget as nine patches: the middle over the widget rectangle and eight
 * border pieces around it, with texture rectangles from frameUV. A side whose length is a
 * power of two is drawn one pixel longer.
 *
 * The middle shows the window texture from texel (0, 0) on, one texel per pixel, and the
 * original let the texture repeat every 128 texels in both directions. The render services
 * repeat a whole image only, so the middle is drawn as one sprite per repetition.
 */
static void frame_put(FontDrawCursor *x1_cursor, EwWidget *widget) {
    ZrFrame *frame;
    ZrState state;
    int rawWidth;
    int rawHeight;
    int widthIsPow2;
    int heightIsPow2;
    int width;
    int height;
    int left;
    int top;
    int z;
    int tileX;
    int tileY;
    unsigned int rgba;

    if (x1_cursor == 0 || x1_cursor->frame == 0 || ewTexture.image == 0) {
        return;
    }
    frame = x1_cursor->frame;
    rawWidth = widget->width;
    rawHeight = widget->height;
    width = rawWidth << 4;
    widthIsPow2 = checkN2(rawWidth);
    if (widthIsPow2 != 0) {
        width += 16;
    }
    heightIsPow2 = checkN2(rawHeight);
    left = widget->x << 4;
    top = widget->y << 4;
    z = widget->drawValue;
    height = rawHeight << 4;
    if (heightIsPow2 != 0) {
        height += 16;
    }

    rgba = ew_color(EW_COLOR_NEUTRAL, EW_COLOR_NEUTRAL, EW_COLOR_NEUTRAL, EW_FRAME_ALPHA);
    ew_state(&state, EW_BLEND_NORMAL, 0, 1);
    state.clamp_u = 1;
    state.clamp_v = 1;
    zr_2d_set_state(frame, &state);
    for (tileY = 0; tileY < height; tileY += EW_FRAME_TILE * 16) {
        int tileHeight = height - tileY < EW_FRAME_TILE * 16 ? height - tileY : EW_FRAME_TILE * 16;

        for (tileX = 0; tileX < width; tileX += EW_FRAME_TILE * 16) {
            int tileWidth = width - tileX < EW_FRAME_TILE * 16 ? width - tileX : EW_FRAME_TILE * 16;

            ew_sprite(frame, left + tileX, top + tileY, 0, 0, left + tileX + tileWidth, top + tileY + tileHeight,
                      tileWidth, tileHeight, z, rgba);
        }
    }

    /* The border lies around the same, possibly lengthened, rectangle. Its pieces have depth 0. */
    border_put(frame, left, top, left + width, top + height, 0, (1 << EW_FRAME_PIECE_COUNT) - 1);
}

/*
 * Draws a panel widget: a four-vertex strip without a texture over the widget rectangle,
 * shaded from left to right (a power-of-two side is one pixel longer, as in frame_put),
 * then the frameUV border pieces selected by EW_LABEL_PIECE_MASK around the rectangle at
 * its own size.
 */
static void label_put(FontDrawCursor *x1_cursor, EwLabelWidget *widget) {
    ZrFrame *frame;
    ZrState state;
    Zr2dVertex strip[4];
    int rawWidth;
    int rawHeight;
    int width;
    int height;
    int left;
    int top;
    int z;
    unsigned int leftColor;
    unsigned int rightColor;

    if (x1_cursor == 0 || x1_cursor->frame == 0) {
        return;
    }
    frame = x1_cursor->frame;
    rawWidth = widget->width;
    rawHeight = widget->height;
    width = rawWidth << 4;
    if (checkN2(rawWidth) != 0) {
        width += 16;
    }
    height = rawHeight << 4;
    if (checkN2(rawHeight) != 0) {
        height += 16;
    }
    left = widget->x << 4;
    top = widget->y << 4;
    z = widget->z;

    leftColor = ew_color(80, 64, 112, EW_FRAME_ALPHA);
    rightColor = ew_color(32, 32, 80, EW_FRAME_ALPHA);
    ew_vertex(&strip[0], left, top, z, 0, 0, leftColor);
    ew_vertex(&strip[1], left, top + height, z, 0, 0, leftColor);
    ew_vertex(&strip[2], left + width, top, z, 0, 0, rightColor);
    ew_vertex(&strip[3], left + width, top + height, z, 0, 0, rightColor);
    ew_state(&state, EW_BLEND_NORMAL, 0, 0);
    zr_2d_set_state(frame, &state);
    zr_2d_strip(frame, strip, 4);

    if (ewTexture.image != 0) {
        width = rawWidth << 4;
        height = rawHeight << 4;
        border_put(frame, left, top, left + width, top + height, z, EW_LABEL_PIECE_MASK);
    }
}

/* The original default resource path is stored with this file's read-only data. */
const char x1_EWDefaultResourcePath[23] = "host0:/home/xeno/work/";
