/* The button symbols that Episode I shows, see x1_buttons.h. */
#include "x1_buttons.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "x1_debug_text.h"
#include "x1_font.h"
#include "x1_frame.h"
#include "zohar/zi.h"

int x1_buttons_xbox(void) {
    return zi_button_symbols() == ZI_SYMBOLS_XBOX;
}

/* The Xbox buttons, in the order of their glyph cells. */
enum { BUTTON_A, BUTTON_B, BUTTON_X, BUTTON_Y };

/* Two-byte codes of the font: the shapes of the face buttons, the full-width space and the
 * full-width X that one dialogue line of the original writes for the cross. */
#define CODE_CROSS 0xA1DFu
#define CODE_CIRCLE 0xA1FBu
#define CODE_SQUARE 0xA2A2u
#define CODE_TRIANGLE 0xA2A4u
#define CODE_WIDE_X 0xA3D8u
#define CODE_WIDE_SPACE 0xA1A1u
#define FONT_CODE_COLOR 12

/* ---- Texts ---------------------------------------------------------------------------------- */

static int is_alnum(unsigned char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static int lower(unsigned char c) {
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

/* The two-byte code at p, or 0. */
static unsigned int code_at(const unsigned char *p) {
    return p[0] >= 0xA1 && p[1] >= 0xA1 ? (unsigned int)p[0] << 8 | p[1] : 0;
}

/* The Xbox button of the face button shape at p, by position, or -1. */
static int shape_button(const unsigned char *p) {
    switch (code_at(p)) {
    case CODE_CROSS: return BUTTON_A;
    case CODE_CIRCLE: return BUTTON_B;
    case CODE_SQUARE: return BUTTON_X;
    case CODE_TRIANGLE: return BUTTON_Y;
    default: return -1;
    }
}

static size_t word_length(const unsigned char *p) {
    size_t length = 0;

    while (is_alnum(p[length]))
        length++;
    return length;
}

/* True when the word of `length` bytes at p is `word`, in any case. */
static int word_is(const unsigned char *p, size_t length, const char *word) {
    size_t i;

    if (strlen(word) != length)
        return 0;
    for (i = 0; i < length; i++)
        if (lower(p[i]) != (unsigned char)word[i])
            return 0;
    return 1;
}

/* The shoulder and stick buttons the texts name as words, with their Xbox names. */
static const char *const shoulder_words[][2] = {
    {"L1", "LB"}, {"R1", "RB"}, {"L2", "LT"}, {"R2", "RT"}, {"L3", "LS"}, {"R3", "RS"},
};
#define SHOULDER_WORDS (sizeof(shoulder_words) / sizeof(shoulder_words[0]))

static int shoulder_word(const unsigned char *p, size_t length) {
    size_t i;

    for (i = 0; i < SHOULDER_WORDS; i++)
        if (length == 2 && p[0] == (unsigned char)shoulder_words[i][0][0] &&
            p[1] == (unsigned char)shoulder_words[i][0][1])
            return (int)i;
    return -1;
}

/* "Button" or "Buttons" in any case, or the Japanese word for button. */
static int button_word(const unsigned char *p) {
    static const unsigned char japanese[] = {0xA5, 0xDC, 0xA5, 0xBF, 0xA5, 0xF3};
    size_t length = word_length(p);

    if (word_is(p, length, "button") || word_is(p, length, "buttons"))
        return 1;
    return memcmp(p, japanese, sizeof(japanese)) == 0;
}

/* Steps over spaces, line breaks and control codes. */
static const unsigned char *skip_gap(const unsigned char *p) {
    for (;;) {
        if (*p == ' ' || *p == '\n')
            p++;
        else if (code_at(p) == CODE_WIDE_SPACE)
            p += 2;
        else if (*p != 0 && *p < 32)
            p += 1 + x1_debug_text_operands(p);
        else
            return p;
    }
}

/* What follows a button's name: 1 when the word Button ends a list of button names ("the L1 and
 * R1 Buttons", "the R1/L1 Buttons", "the {colour}○ Button"), 2 when the text ends first (a
 * message window prints each line alone, and a line may end between a name and its word), 0
 * otherwise. */
static int button_list_follows(const unsigned char *p) {
    int step;

    for (step = 0; step < 16; step++) {
        size_t length;

        p = skip_gap(p);
        if (*p == 0)
            return 2;
        if (button_word(p))
            return 1;
        if (*p == '/' || *p == ',' || *p == '&') {
            p++;
            continue;
        }
        if (shape_button(p) >= 0) {
            p += 2;
            continue;
        }
        length = word_length(p);
        if (word_is(p, length, "and") || word_is(p, length, "or") || shoulder_word(p, length) >= 0) {
            p += length;
            continue;
        }
        return 0;
    }
    return 0;
}

/* The colour of an Xbox button made from the colour the original gave the shape at its place:
 * the strongest and the weakest of its three values, arranged as green, red, blue or yellow. The
 * brightness and the saturation of each place's palette stay as they were. */
static void button_colour(int button, unsigned char *rgb) {
    unsigned char high = rgb[0], low = rgb[0];
    int i;

    for (i = 1; i < 3; i++) {
        if (rgb[i] > high)
            high = rgb[i];
        if (rgb[i] < low)
            low = rgb[i];
    }
    rgb[0] = button == BUTTON_B || button == BUTTON_Y ? high : low;
    rgb[1] = button == BUTTON_A || button == BUTTON_Y ? high : low;
    rgb[2] = button == BUTTON_X ? high : low;
}

/* Writes `word` in the case pattern of the `length` bytes at `model`: all capitals, a capital
 * first, or all small letters. */
static unsigned char *put_cased(unsigned char *out, const char *word, const unsigned char *model, size_t length) {
    int all_capitals = 1;
    size_t i;

    for (i = 0; i < length; i++)
        if (model[i] >= 'a' && model[i] <= 'z')
            all_capitals = 0;
    for (i = 0; word[i] != 0; i++) {
        unsigned char c = (unsigned char)word[i];

        if (all_capitals || (i == 0 && model[0] >= 'A' && model[0] <= 'Z'))
            c = c >= 'a' && c <= 'z' ? c - ('a' - 'A') : c;
        *out++ = c;
    }
    return out;
}

const char *x1_buttons_text_xbox(const char *text, char *buffer, size_t size) {
    const unsigned char *p = (const unsigned char *)text;
    unsigned char *out = (unsigned char *)buffer;
    unsigned char *end;
    /* The operands of a colour code written just before, which a shape behind it takes. */
    unsigned char *colour = 0;
    /* The word before, when only spaces and control codes lie between it and here. */
    const unsigned char *last_word = 0;
    size_t last_length = 0;
    /* Shapes still to come of a run of different shapes: a button sequence such as a tech
     * attack's. A run of one shape is a placeholder of a hidden word ("○○○○G"). */
    int run = 0;
    int changed = 0;

    if (!text || !buffer || size < 2)
        return text;
    end = out + size - 1;
    while (*p != 0) {
        if (*p < 32) {
            size_t length = 1 + x1_debug_text_operands(p);

            if ((size_t)(end - out) < length)
                return text;
            memcpy(out, p, length);
            colour = *p == FONT_CODE_COLOR && length == 4 ? out + 1 : 0;
            out += length;
            p += length;
            continue;
        }
        if (code_at(p) != 0) {
            int button = shape_button(p);

            if ((size_t)(end - out) < 2)
                return text;
            if (button >= 0 && run == 0) {
                const unsigned char *q = p;
                unsigned int shapes = 0;
                int count = 0;

                while (shape_button(q) >= 0) {
                    shapes |= 1u << shape_button(q);
                    count++;
                    q += 2;
                }
                if (count >= 2 && (shapes & (shapes - 1)) != 0)
                    run = count;
            }
            if (button < 0 && code_at(p) == CODE_WIDE_X && button_list_follows(p + 2) == 1)
                button = BUTTON_A;
            else if (button >= 0 && run == 0 && !colour &&
                     !(last_word &&
                       (word_is(last_word, last_length, "press") || word_is(last_word, last_length, "the"))) &&
                     button_list_follows(p + 2) != 1)
                button = -1;
            if (run > 0)
                run--;
            if (button >= 0) {
                const unsigned int code = X1_BUTTONS_GLYPH_FIRST + (unsigned int)button;

                out[0] = (unsigned char)(code >> 8);
                out[1] = (unsigned char)code;
                if (colour)
                    button_colour(button, colour);
                changed = 1;
            } else {
                out[0] = p[0];
                out[1] = p[1];
            }
            if (code_at(p) != CODE_WIDE_SPACE)
                last_word = 0;
            out += 2;
            p += 2;
            colour = 0;
            continue;
        }
        colour = 0;
        run = 0;
        if (is_alnum(*p)) {
            const unsigned char *word = p;
            size_t length = word_length(p);
            const unsigned char *next = p + length;
            int shoulder = shoulder_word(word, length);

            if ((size_t)(end - out) < length)
                return text;
            if (shoulder >= 0 && button_list_follows(next) != 0) {
                memcpy(out, shoulder_words[shoulder][1], 2);
                out += 2;
                changed = 1;
            } else if (word_is(word, length, "select") && button_list_follows(next) == 1) {
                out = put_cased(out, "back", word, length);
                changed = 1;
            } else if (word_is(word, length, "analog") && *next == ' ' &&
                       (word_is(next + 1, word_length(next + 1), "stick") ||
                        word_is(next + 1, word_length(next + 1), "sticks"))) {
                /* "Left Analog Stick": the Xbox controller's sticks are just sticks. */
                next++;
                changed = 1;
            } else if (word_is(word, length, "directional") && (*next == ' ' || *next == '\n') &&
                       (word_is(next + 1, word_length(next + 1), "button") ||
                        word_is(next + 1, word_length(next + 1), "buttons"))) {
                /* "Directional Buttons", which the help pages may break between the two words. */
                const unsigned char *second = next + 1;
                const size_t second_length = word_length(second);

                memcpy(out, word, length);
                out += length;
                *out++ = *next;
                out = put_cased(out, "pad", second, second_length);
                next = second + second_length;
                changed = 1;
            } else {
                memcpy(out, word, length);
                out += length;
            }
            last_word = word;
            last_length = length;
            p = next;
            continue;
        }
        if (out == end)
            return text;
        if (*p != ' ')
            last_word = 0;
        *out++ = *p++;
    }
    *out = 0;
    return changed ? buffer : text;
}

const char *x1_buttons_text(const char *text, char *buffer, size_t size) {
    if (!text || !x1_buttons_xbox())
        return text;
    return x1_buttons_text_xbox(text, buffer, size);
}

/* ---- The glyphs of the font ----------------------------------------------------------------- */

/*
 * A glyph is a ring with the button's letter inside, drawn in thin lines as the font draws its
 * own shapes: a one-pixel line with a lighter edge where it crosses pixels at a slant. The ring
 * stands on the rows of the font's circle (rows 5 to 19 of the cell) and is a little wider than
 * that circle, to leave the letter room. Lines are given in pixels of the cell, the letters as segments.
 */
#define RING_CENTER_X 9.5f
#define RING_CENTER_Y 12.0f
#define RING_RADIUS_X 6.0f
#define RING_RADIUS_Y 7.5f
/* Half the width of a line, and the share of a pixel's samples inside a line that makes it a
 * full or a light pixel. */
#define LINE_HALF_WIDTH 0.5f
#define FULL_SHARE 0.55f
#define LIGHT_SHARE 0.2f
#define SAMPLES 4

typedef struct Segment {
    float x0, y0, x1, y1;
} Segment;

/* The letters in a box of 0 to 1 each way, as segments. A is as wide as its box, the others a
 * little narrower, as letters of one height are. */
static const Segment letter_a[] = {{0.5f, 0.0f, 0.0f, 1.0f}, {0.5f, 0.0f, 1.0f, 1.0f}, {0.22f, 0.64f, 0.78f, 0.64f}};
static const Segment letter_b[] = {
    {0.17f, 0.0f, 0.17f, 1.0f},   {0.17f, 0.0f, 0.67f, 0.0f},   {0.67f, 0.0f, 0.83f, 0.14f},
    {0.83f, 0.14f, 0.83f, 0.29f}, {0.83f, 0.29f, 0.67f, 0.43f}, {0.17f, 0.43f, 0.67f, 0.43f},
    {0.67f, 0.43f, 0.88f, 0.61f}, {0.88f, 0.61f, 0.88f, 0.83f}, {0.88f, 0.83f, 0.67f, 1.0f},
    {0.17f, 1.0f, 0.67f, 1.0f},
};
static const Segment letter_x[] = {{0.08f, 0.0f, 0.92f, 1.0f}, {0.92f, 0.0f, 0.08f, 1.0f}};
static const Segment letter_y[] = {{0.08f, 0.0f, 0.5f, 0.5f}, {0.92f, 0.0f, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f, 1.0f}};

static const struct {
    const Segment *segments;
    int count;
} letters[X1_BUTTONS_GLYPH_COUNT] = {
    {letter_a, sizeof(letter_a) / sizeof(letter_a[0])},
    {letter_b, sizeof(letter_b) / sizeof(letter_b[0])},
    {letter_x, sizeof(letter_x) / sizeof(letter_x[0])},
    {letter_y, sizeof(letter_y) / sizeof(letter_y[0])},
};

/* A box in pixels: left, top, right, bottom. */
typedef struct Box {
    float left, top, right, bottom;
} Box;

/* The box of the letters in a glyph cell of the font. */
static const Box glyph_letter_box = {6.5f, 8.5f, 12.5f, 15.5f};

static float segment_distance(const Segment *s, float x, float y) {
    const float dx = s->x1 - s->x0;
    const float dy = s->y1 - s->y0;
    const float length = dx * dx + dy * dy;
    float t = length > 0.0f ? ((x - s->x0) * dx + (y - s->y0) * dy) / length : 0.0f;

    if (t < 0.0f)
        t = 0.0f;
    if (t > 1.0f)
        t = 1.0f;
    return hypotf(x - (s->x0 + t * dx), y - (s->y0 + t * dy));
}

/* Distance from the nearest line of a button's letter drawn in `box`. */
static float letter_distance(int button, const Box *box, float x, float y) {
    const float width = box->right - box->left;
    const float height = box->bottom - box->top;
    float distance = 1e9f;
    int i;

    for (i = 0; i < letters[button].count; i++) {
        const Segment *unit = &letters[button].segments[i];
        const Segment s = {box->left + unit->x0 * width, box->top + unit->y0 * height, box->left + unit->x1 * width,
                           box->top + unit->y1 * height};
        const float d = segment_distance(&s, x, y);

        if (d < distance)
            distance = d;
    }
    return distance;
}

/* Distance from the ring's line: how far the point lies from the ellipse in its scaled radius,
 * divided by how fast that changes there, near enough for a ring this round. */
static float ring_distance(float x, float y) {
    const float dx = x - RING_CENTER_X;
    const float dy = y - RING_CENTER_Y;
    const float r = hypotf(dx / RING_RADIUS_X, dy / RING_RADIUS_Y);
    float slope;

    if (r <= 0.0f)
        return RING_RADIUS_X;
    slope = hypotf(dx / (RING_RADIUS_X * RING_RADIUS_X), dy / (RING_RADIUS_Y * RING_RADIUS_Y)) / r;
    return fabsf(r - 1.0f) / slope;
}

static unsigned char glyph_coverage[X1_BUTTONS_GLYPH_HEIGHT][X1_BUTTONS_GLYPH_WIDTH * X1_BUTTONS_GLYPH_COUNT];
static int glyphs_drawn;

static void draw_glyphs(void) {
    int cell, x, y, sx, sy;

    for (cell = 0; cell < X1_BUTTONS_GLYPH_COUNT; cell++) {
        for (y = 0; y < X1_BUTTONS_GLYPH_HEIGHT; y++) {
            for (x = 0; x < X1_BUTTONS_GLYPH_WIDTH; x++) {
                int inside = 0;
                float share;

                for (sy = 0; sy < SAMPLES; sy++) {
                    for (sx = 0; sx < SAMPLES; sx++) {
                        const float px = (float)x + ((float)sx + 0.5f) / SAMPLES;
                        const float py = (float)y + ((float)sy + 0.5f) / SAMPLES;
                        const float ring = ring_distance(px, py);
                        const float letter = letter_distance(cell, &glyph_letter_box, px, py);

                        inside += (ring < letter ? ring : letter) <= LINE_HALF_WIDTH;
                    }
                }
                share = (float)inside / (SAMPLES * SAMPLES);
                glyph_coverage[y][cell * X1_BUTTONS_GLYPH_WIDTH + x] = share >= FULL_SHARE    ? 255
                                                                       : share >= LIGHT_SHARE ? 85
                                                                                              : 0;
            }
        }
    }
    glyphs_drawn = 1;
}

int x1_buttons_glyph_cell(unsigned int code) {
    return code >= X1_BUTTONS_GLYPH_FIRST && code < X1_BUTTONS_GLYPH_FIRST + X1_BUTTONS_GLYPH_COUNT
               ? (int)(code - X1_BUTTONS_GLYPH_FIRST)
               : -1;
}

const unsigned char *x1_buttons_glyph_coverage(int *width, int *height) {
    if (!glyphs_drawn)
        draw_glyphs();
    if (width)
        *width = X1_BUTTONS_GLYPH_WIDTH * X1_BUTTONS_GLYPH_COUNT;
    if (height)
        *height = X1_BUTTONS_GLYPH_HEIGHT;
    return &glyph_coverage[0][0];
}

static struct {
    ZrContext *context;
    ZrImage *image;
} glyph_image;

ZrImage *x1_buttons_glyph_image(int *width, int *height) {
    const ZGameRunArgs *session = x1_frame_session();
    int w, h;
    const unsigned char *coverage = x1_buttons_glyph_coverage(&w, &h);

    if (width)
        *width = w;
    if (height)
        *height = h;
    if (!session || !session->render)
        return 0;
    /* An image of another session belongs to a context that is gone. */
    if (glyph_image.context != session->render)
        glyph_image.image = 0;
    if (!glyph_image.image) {
        unsigned char *rgba = malloc((size_t)w * (size_t)h * 4);
        int i;

        if (!rgba)
            return 0;
        glyph_image.image = zr_image_create(session->render, w, h);
        if (!glyph_image.image) {
            free(rgba);
            return 0;
        }
        glyph_image.context = session->render;
        for (i = 0; i < w * h; i++) {
            rgba[i * 4 + 0] = coverage[i];
            rgba[i * 4 + 1] = coverage[i];
            rgba[i * 4 + 2] = coverage[i];
            rgba[i * 4 + 3] = coverage[i] ? X1_FONT_OPAQUE_ALPHA : 0;
        }
        zr_image_update(glyph_image.image, rgba);
        free(rgba);
    }
    return glyph_image.image;
}

/* ---- The pictures --------------------------------------------------------------------------- */

/* The parts of the pictures that show buttons, by the file of the texture set, the block of the
 * picture's texels in the set and the palette it is read through (ANY_PALETTE: any). Windows are
 * texels of the window the picture lies in. All the pictures named here start at block 0. */
#define ANY_PALETTE 0
#define ONE_PALETTE 1
#define FACE_CELLS 4
#define CELL_MAX 24

/* A row of the four face buttons, cells side by side in the order circle, square, triangle,
 * cross. The letter is drawn in letter_box of each cell. */
typedef struct FacePart {
    const char *file;
    int palette_rule;
    unsigned int palette_block;
    int left, top, cell_width, cell_height;
    Box letter_box;
} FacePart;

/* The Xbox buttons of the cells, by position: circle B, square X, triangle Y, cross A. */
static const int face_buttons[FACE_CELLS] = {BUTTON_B, BUTTON_X, BUTTON_Y, BUTTON_A};

static const FacePart face_parts[] = {
    /* The pad buttons of the window textures (end_print.c pad_uv 0 to 3, palette block 0x378). */
    {"endou\\cfwin.xtx", ONE_PALETTE, 0x378, 0, 208, 22, 24, {6.0f, 5.5f, 15.0f, 17.0f}},
    {"endou\\menu01.xtx", ONE_PALETTE, 0x378, 0, 208, 22, 24, {6.0f, 5.5f, 15.0f, 17.0f}},
    /* The key guide of the battle menus (menu.c uvTbl), bright and dim, in every palette. */
    {"yamamoto\\stat\\stat.xtx", ANY_PALETTE, 0, 0, 192, 24, 24, {7.0f, 6.0f, 16.0f, 17.5f}},
    {"yamamoto\\stat\\stat.xtx", ANY_PALETTE, 0, 0, 216, 24, 24, {7.0f, 6.0f, 16.0f, 17.5f}},
};

/* A shoulder button's name, L1 for instance, whose digit becomes the letter of the Xbox name
 * (B for 1, T for 2). The digit is the bright core inside digit_box (left, top, right, bottom,
 * inclusive) with its outline. The letter is drawn at letter_x, letter_y, letter_width by
 * letter_height, its upright strokes stroke texels wide and its level ones one texel high, as
 * the letters beside it are drawn. core_level is the least brightness (0 to 255) of a texel of
 * a letter's core. part is the sprite's window, what is drawn from the changed picture. */
typedef struct LabelPart {
    const char *file;
    int palette_rule;
    unsigned int palette_block;
    int part[4];
    int digit_box[4];
    char letter;
    int letter_x, letter_y, letter_width, letter_height, stroke;
    int core_level;
} LabelPart;

static const LabelPart label_parts[] = {
    /* The tabs of the menu pages (end_print.c others_uv 16, 18, 20 and 22). */
    {"endou\\menu01.xtx", ONE_PALETTE, 0x378, {160, 20, 29, 20}, {171, 24, 176, 36}, 'B', 171, 25, 6, 11, 2, 200},
    {"endou\\menu01.xtx", ONE_PALETTE, 0x378, {160, 60, 29, 20}, {180, 64, 186, 76}, 'B', 181, 65, 6, 11, 2, 200},
    {"endou\\menu01.xtx", ONE_PALETTE, 0x378, {189, 20, 29, 20}, {199, 24, 205, 36}, 'T', 200, 25, 6, 11, 2, 200},
    {"endou\\menu01.xtx", ONE_PALETTE, 0x378, {189, 60, 29, 20}, {208, 64, 215, 76}, 'T', 209, 65, 6, 11, 2, 200},
    /* The shoulder buttons of the text icons (end_print.c pad2_uv 12, 13, 18 and 19). */
    {"endou\\menu01.xtx", ONE_PALETTE, 0x37C, {256, 115, 22, 24}, {268, 127, 275, 137}, 'B', 269, 128, 6, 9, 2, 180},
    {"endou\\menu01.xtx", ONE_PALETTE, 0x37C, {278, 115, 22, 24}, {289, 127, 297, 137}, 'B', 290, 128, 6, 9, 2, 180},
    {"endou\\menu01.xtx", ONE_PALETTE, 0x37C, {256, 139, 22, 24}, {268, 151, 275, 161}, 'T', 269, 152, 6, 9, 2, 180},
    {"endou\\menu01.xtx", ONE_PALETTE, 0x37C, {278, 139, 22, 24}, {289, 151, 297, 161}, 'T', 290, 152, 6, 9, 2, 180},
    /* L1 and R1 of the boost line under the battle menu (menu.c, "L1 CHANGE BOOST R1"). */
    {"yamamoto\\stat\\stat.xtx", ANY_PALETTE, 0, {76, 175, 179, 12}, {88, 175, 95, 185}, 'B', 89, 176, 6, 9, 1, 150},
    {"yamamoto\\stat\\stat.xtx", ANY_PALETTE, 0, {76, 175, 179, 12}, {245, 175, 252, 185}, 'B', 245, 176, 6, 9, 1, 150},
};

#define FACE_PARTS (sizeof(face_parts) / sizeof(face_parts[0]))
#define LABEL_PARTS (sizeof(label_parts) / sizeof(label_parts[0]))

/* Whether game_path names file: the end of the path, without regard to case or to the kind of
 * slash. */
static int path_is(const char *game_path, const char *file) {
    size_t path_length = strlen(game_path), file_length = strlen(file), i;

    if (path_length < file_length)
        return 0;
    game_path += path_length - file_length;
    if (path_length > file_length && game_path[-1] != '\\' && game_path[-1] != '/')
        return 0;
    for (i = 0; i < file_length; i++) {
        char a = game_path[i] == '/' ? '\\' : game_path[i];

        if (lower((unsigned char)a) != lower((unsigned char)file[i]))
            return 0;
    }
    return 1;
}

static int part_applies(const char *game_path, unsigned int base_block, unsigned int palette_block, const char *file,
                        int palette_rule, unsigned int part_palette) {
    return base_block == 0 && path_is(game_path, file) &&
           (palette_rule == ANY_PALETTE || palette_block == part_palette);
}

/* Whether the rectangle u0, v0 to u1, v1 (the end beyond the last texel, or on it) lies in
 * the window left, top, width by height. */
static int rectangle_inside(int u0, int v0, int u1, int v1, int left, int top, int width, int height) {
    int low_u = u0 < u1 ? u0 : u1, high_u = u0 < u1 ? u1 : u0;
    int low_v = v0 < v1 ? v0 : v1, high_v = v0 < v1 ? v1 : v0;

    return low_u >= left && low_v >= top && high_u <= left + width + 1 && high_v <= top + height + 1;
}

int x1_buttons_picture_part(const char *game_path, unsigned int base_block, unsigned int palette_block, int u0, int v0,
                            int u1, int v1) {
    size_t i;

    if (!game_path)
        return 0;
    for (i = 0; i < FACE_PARTS; i++) {
        const FacePart *p = &face_parts[i];

        if (part_applies(game_path, base_block, palette_block, p->file, p->palette_rule, p->palette_block) &&
            rectangle_inside(u0, v0, u1, v1, p->left, p->top, p->cell_width * FACE_CELLS, p->cell_height))
            return 1;
    }
    for (i = 0; i < LABEL_PARTS; i++) {
        const LabelPart *p = &label_parts[i];

        if (part_applies(game_path, base_block, palette_block, p->file, p->palette_rule, p->palette_block) &&
            rectangle_inside(u0, v0, u1, v1, p->part[0], p->part[1], p->part[2], p->part[3]))
            return 1;
    }
    return 0;
}

/* The pixels of a picture being painted: rgba of width by height, its top left texel at
 * (left, top) of the window. */
typedef struct Picture {
    unsigned char *rgba;
    int left, top, width, height;
} Picture;

/* The pixel of window texel (u, v), or null outside the picture. */
static unsigned char *texel(const Picture *picture, int u, int v) {
    int x = u - picture->left, y = v - picture->top;

    if (x < 0 || y < 0 || x >= picture->width || y >= picture->height)
        return 0;
    return picture->rgba + ((size_t)y * (size_t)picture->width + (size_t)x) * 4;
}

static int brightness(const unsigned char *p) {
    return (p[0] * 3 + p[1] * 6 + p[2]) / 10;
}

/* The middle value of count values (count at most CELL_MAX * CELL_MAX). */
static float middle_value(float *values, int count) {
    int i, j;

    for (i = 1; i < count; i++) {
        float v = values[i];

        for (j = i; j > 0 && values[j - 1] > v; j--)
            values[j] = values[j - 1];
        values[j] = v;
    }
    return values[count / 2];
}

/* The colour of hue (degrees) at the saturation and value of rgb (0 to 1). */
static void set_hue(float *rgb, float hue) {
    float high = rgb[0], low = rgb[0], chroma, sector, x;
    int i;

    for (i = 1; i < 3; i++) {
        high = rgb[i] > high ? rgb[i] : high;
        low = rgb[i] < low ? rgb[i] : low;
    }
    chroma = high - low;
    sector = hue / 60.0f;
    x = chroma * (1.0f - fabsf(fmodf(sector, 2.0f) - 1.0f));
    switch ((int)sector % 6) {
    case 0: rgb[0] = chroma, rgb[1] = x, rgb[2] = 0.0f; break;
    case 1: rgb[0] = x, rgb[1] = chroma, rgb[2] = 0.0f; break;
    case 2: rgb[0] = 0.0f, rgb[1] = chroma, rgb[2] = x; break;
    case 3: rgb[0] = 0.0f, rgb[1] = x, rgb[2] = chroma; break;
    case 4: rgb[0] = x, rgb[1] = 0.0f, rgb[2] = chroma; break;
    default: rgb[0] = chroma, rgb[1] = 0.0f, rgb[2] = x; break;
    }
    for (i = 0; i < 3; i++)
        rgb[i] += low;
}

/* Two texels differ when their channels differ by more than this in sum. */
#define FACE_DIFFERENCE 24
/* A shape is the texels of a cell that differ from the same texel of every other cell: a cell
 * with fewer than this many is not a button. */
#define FACE_SHAPE_LEAST 12
/* The shapes of a row have colours of their own when each is at least this saturated and their
 * hues are at least FACE_HUES_APART degrees apart. */
#define FACE_HUE_SATURATION 0.25f
#define FACE_HUES_APART 30.0f
/* Half the width of the letter's lines, in texels. */
#define FACE_LINE_HALF_WIDTH 0.85f

/* The hue of rgb (0 to 1) in degrees, or -1 when it is less saturated than FACE_HUE_SATURATION. */
static float hue_of(const float *rgb) {
    const float high = fmaxf(rgb[0], fmaxf(rgb[1], rgb[2]));
    const float low = fminf(rgb[0], fminf(rgb[1], rgb[2]));
    const float chroma = high - low;
    float hue;

    if (high <= 0.0f || chroma / high < FACE_HUE_SATURATION)
        return -1.0f;
    if (high == rgb[0])
        hue = fmodf((rgb[1] - rgb[2]) / chroma + 6.0f, 6.0f);
    else if (high == rgb[1])
        hue = (rgb[2] - rgb[0]) / chroma + 2.0f;
    else
        hue = (rgb[0] - rgb[1]) / chroma + 4.0f;
    return hue * 60.0f;
}

/* The hues of the Xbox buttons, in degrees: green A, red B, blue X, yellow Y. */
static const float button_hues[X1_BUTTONS_GLYPH_COUNT] = {120.0f, 0.0f, 215.0f, 52.0f};

/* Paints the letters of the Xbox buttons over the shapes of a row of face buttons. The cells
 * show one button with four shapes, so the bare button is what the four agree on: a texel of a
 * cell's shape takes the texel of a cell whose shape does not cover it, or the mean of its
 * neighbours where all four shapes do. The letter is drawn over the bare button in the colour of
 * the shape, turned to the hue of the Xbox button. 1 when painted, 0 when the cells are not
 * buttons. */
static int paint_faces(const Picture *picture, const FacePart *part) {
    const int w = part->cell_width, h = part->cell_height;
    static float cells[FACE_CELLS][CELL_MAX * CELL_MAX][4];
    static float bare[FACE_CELLS][CELL_MAX * CELL_MAX][4];
    static unsigned char shape[FACE_CELLS][CELL_MAX * CELL_MAX];
    static unsigned char known[CELL_MAX * CELL_MAX];
    static float distances[CELL_MAX * CELL_MAX];
    static float channel[CELL_MAX * CELL_MAX];
    float inks[FACE_CELLS][3];
    int shapes[FACE_CELLS];
    int coloured, c, i, k, x, y;

    if (w > CELL_MAX || h > CELL_MAX)
        return 0;
    for (c = 0; c < FACE_CELLS; c++)
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++) {
                const unsigned char *p = texel(picture, part->left + c * w + x, part->top + y);

                if (!p)
                    return 0;
                for (k = 0; k < 4; k++)
                    cells[c][y * w + x][k] = p[k];
            }
    for (c = 0; c < FACE_CELLS; c++) {
        int count = 0;

        for (i = 0; i < w * h; i++) {
            float least = 1e9f;
            int other;

            for (other = 0; other < FACE_CELLS; other++) {
                float d = 0.0f;

                if (other == c)
                    continue;
                for (k = 0; k < 4; k++)
                    d += fabsf(cells[c][i][k] - cells[other][i][k]);
                least = d < least ? d : least;
            }
            shape[c][i] = least > FACE_DIFFERENCE;
            count += shape[c][i];
        }
        if (count < FACE_SHAPE_LEAST)
            return 0;
        shapes[c] = count;
    }
    for (c = 0; c < FACE_CELLS; c++) {
        int pass;

        for (i = 0; i < w * h; i++) {
            int other;

            /* The cell's own texel first, so that the bare button is the cell where its shape is not. */
            known[i] = !shape[c][i];
            if (known[i])
                memcpy(bare[c][i], cells[c][i], sizeof(bare[c][i]));
            for (other = 0; other < FACE_CELLS && !known[i]; other++)
                if (!shape[other][i]) {
                    memcpy(bare[c][i], cells[other][i], sizeof(bare[c][i]));
                    known[i] = 1;
                }
        }
        for (pass = 0; pass < CELL_MAX; pass++) {
            int unknown = 0;

            for (y = 0; y < h; y++)
                for (x = 0; x < w; x++) {
                    float sum[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                    int n = 0, j;
                    const int around[4][2] = {{x - 1, y}, {x + 1, y}, {x, y - 1}, {x, y + 1}};

                    if (known[y * w + x])
                        continue;
                    for (j = 0; j < 4; j++) {
                        const int ax = around[j][0], ay = around[j][1];

                        if (ax < 0 || ay < 0 || ax >= w || ay >= h || known[ay * w + ax] != 1)
                            continue;
                        for (k = 0; k < 4; k++)
                            sum[k] += bare[c][ay * w + ax][k];
                        n++;
                    }
                    if (n == 0) {
                        unknown = 1;
                        continue;
                    }
                    for (k = 0; k < 4; k++)
                        bare[c][y * w + x][k] = sum[k] / (float)n;
                    known[y * w + x] = 2;
                }
            /* Filled texels count as known from the next pass on. */
            for (i = 0; i < w * h; i++)
                known[i] = known[i] ? 1 : 0;
            if (!unknown)
                break;
        }
    }
    for (c = 0; c < FACE_CELLS; c++) {
        /* The colour of the shape: the middle colour of the half of its texels farthest from the
         * bare button, its core without the edges blended into the button. */
        const int ink_count = shapes[c] / 2 > 0 ? shapes[c] / 2 : 1;
        float threshold;

        for (i = 0; i < w * h; i++) {
            distances[i] = 0.0f;
            for (k = 0; k < 3; k++)
                distances[i] += fabsf(cells[c][i][k] - bare[c][i][k]);
            channel[i] = distances[i];
        }
        /* The ink_count farthest texels: middle_value leaves the distances sorted. */
        middle_value(channel, w * h);
        threshold = channel[w * h - ink_count];
        for (k = 0; k < 3; k++) {
            int n = 0;

            for (i = 0; i < w * h; i++)
                if (distances[i] >= threshold)
                    channel[n++] = cells[c][i][k] / 255.0f;
            inks[c][k] = middle_value(channel, n);
        }
    }
    /* A row whose shapes have colours of their own (the bright row) gets the Xbox colours. A row
     * of one colour (the dim row of the key guide) keeps it. */
    coloured = 1;
    for (c = 0; c < FACE_CELLS; c++)
        for (i = c + 1; i < FACE_CELLS; i++) {
            float a = hue_of(inks[c]), b = hue_of(inks[i]), apart = fabsf(a - b);

            apart = apart > 180.0f ? 360.0f - apart : apart;
            if (a < 0.0f || b < 0.0f || apart < FACE_HUES_APART)
                coloured = 0;
        }
    for (c = 0; c < FACE_CELLS; c++) {
        const int button = face_buttons[c];
        float ink[3] = {inks[c][0], inks[c][1], inks[c][2]};

        if (coloured)
            set_hue(ink, button_hues[button]);
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++) {
                unsigned char *p = texel(picture, part->left + c * w + x, part->top + y);
                const float *b = bare[c][y * w + x];
                int inside = 0, sx, sy;
                float share;

                for (sy = 0; sy < SAMPLES; sy++)
                    for (sx = 0; sx < SAMPLES; sx++) {
                        const float px = (float)x + ((float)sx + 0.5f) / SAMPLES;
                        const float py = (float)y + ((float)sy + 0.5f) / SAMPLES;

                        inside += letter_distance(button, &part->letter_box, px, py) <= FACE_LINE_HALF_WIDTH;
                    }
                share = (float)inside / (SAMPLES * SAMPLES);
                for (k = 0; k < 3; k++)
                    p[k] = (unsigned char)lroundf(b[k] * (1.0f - share) + ink[k] * 255.0f * share);
                p[3] = (unsigned char)lroundf(b[3]);
            }
    }
    return 1;
}

/* Whether texel (x, y) of letter (B or T) of width by height is part of its core. */
static int letter_texel(char letter, int width, int height, int stroke, int x, int y) {
    const int last = height - 1, middle = (height - 1) / 2;

    if (letter == 'T')
        return y == 0 || (x >= (width - stroke) / 2 && x < (width - stroke) / 2 + stroke);
    /* B: three level lines that stop one texel short of the right, joined by upright strokes. */
    if (y == 0 || y == middle || y == last)
        return x < width - 1;
    return x < stroke || x >= width - stroke;
}

#define LABEL_SPAN 32

/* Paints the letter of the Xbox name over the digit of a shoulder button's name. The digit's
 * core and outline become the plate around them, each row filled between the nearest texels of
 * the plate on either side. The letter is then drawn in the colour of the digit's core with an
 * outline in the colour of the digit's outline. 1 when painted, 0 when the digit is not found. */
static int paint_label(const Picture *picture, const LabelPart *part) {
    const int left = part->digit_box[0] - 1, top = part->digit_box[1] - 1;
    const int width = part->digit_box[2] - part->digit_box[0] + 3;
    const int height = part->digit_box[3] - part->digit_box[1] + 3;
    unsigned char core[LABEL_SPAN][LABEL_SPAN], clear[LABEL_SPAN][LABEL_SPAN], near_core[LABEL_SPAN][LABEL_SPAN];
    unsigned char before[LABEL_SPAN][LABEL_SPAN][4];
    float core_values[4][LABEL_SPAN * LABEL_SPAN], edge_values[4][LABEL_SPAN * LABEL_SPAN];
    float core_colour[4], edge_colour[4];
    int core_count = 0, edge_count = 0, x, y, k, dx, dy;

    if (width > LABEL_SPAN || height > LABEL_SPAN)
        return 0;
    /* The texels around the digit box, one more each side, before painting. */
    for (y = 0; y < height; y++)
        for (x = 0; x < width; x++) {
            const unsigned char *p = texel(picture, left + x, top + y);

            if (!p)
                return 0;
            memcpy(before[y][x], p, 4);
            core[y][x] = brightness(p) >= part->core_level && p[3] != 0;
        }
    /* What is cleared: the digit's core inside the box and its neighbours. */
    memset(clear, 0, sizeof(clear));
    for (y = 1; y < height - 1; y++)
        for (x = 1; x < width - 1; x++)
            if (core[y][x])
                for (dy = -1; dy <= 1; dy++)
                    for (dx = -1; dx <= 1; dx++)
                        clear[y + dy][x + dx] = 1;
    for (y = 0; y < height; y++)
        for (x = 0; x < width; x++) {
            near_core[y][x] = 0;
            for (dy = -1; dy <= 1; dy++)
                for (dx = -1; dx <= 1; dx++) {
                    const unsigned char *p = texel(picture, left + x + dx, top + y + dy);

                    if (p && brightness(p) >= part->core_level && p[3] != 0)
                        near_core[y][x] = 1;
                }
            if (!clear[y][x])
                continue;
            for (k = 0; k < 4; k++) {
                if (core[y][x] && y > 0 && y < height - 1 && x > 0 && x < width - 1)
                    core_values[k][core_count] = before[y][x][k];
                else if (!core[y][x])
                    edge_values[k][edge_count] = before[y][x][k];
            }
            if (core[y][x] && y > 0 && y < height - 1 && x > 0 && x < width - 1)
                core_count++;
            else if (!core[y][x])
                edge_count++;
        }
    if (core_count < part->letter_height || edge_count == 0)
        return 0;
    for (k = 0; k < 4; k++) {
        core_colour[k] = middle_value(core_values[k], core_count);
        edge_colour[k] = middle_value(edge_values[k], edge_count);
    }
    /* The plate under the digit, row by row from the nearest plate texels on either side. */
    for (y = 0; y < height; y++)
        for (x = 0; x < width; x++) {
            const unsigned char *from[2] = {0, 0};
            int distance[2] = {0, 0}, side;
            unsigned char *p;

            if (!clear[y][x])
                continue;
            for (side = 0; side < 2; side++) {
                int step = side == 0 ? -1 : 1, u;

                for (u = x + step; u >= -LABEL_SPAN && u < width + LABEL_SPAN; u += step) {
                    const unsigned char *q = texel(picture, left + u, top + y);
                    int plate;

                    if (!q)
                        break;
                    if (u >= 0 && u < width)
                        plate = !clear[y][u] && !near_core[y][u];
                    else {
                        plate = 1;
                        for (dy = -1; dy <= 1 && plate; dy++)
                            for (dx = -1; dx <= 1 && plate; dx++) {
                                const unsigned char *n = texel(picture, left + u + dx, top + y + dy);

                                if (n && brightness(n) >= part->core_level && n[3] != 0)
                                    plate = 0;
                            }
                    }
                    if (plate) {
                        from[side] = u >= 0 && u < width ? before[y][u] : q;
                        distance[side] = u > x ? u - x : x - u;
                        break;
                    }
                }
            }
            p = texel(picture, left + x, top + y);
            for (k = 0; k < 4; k++) {
                if (from[0] && from[1])
                    p[k] = (unsigned char)((from[0][k] * distance[1] + from[1][k] * distance[0] +
                                            (distance[0] + distance[1]) / 2) /
                                           (distance[0] + distance[1]));
                else if (from[0] || from[1])
                    p[k] = (from[0] ? from[0] : from[1])[k];
            }
        }
    /* The letter, then its outline where nothing else of the name is. */
    for (y = -1; y <= part->letter_height; y++)
        for (x = -1; x <= part->letter_width; x++) {
            unsigned char *p = texel(picture, part->letter_x + x, part->letter_y + y);
            int is_core = x >= 0 && y >= 0 && x < part->letter_width && y < part->letter_height &&
                          letter_texel(part->letter, part->letter_width, part->letter_height, part->stroke, x, y);
            int is_edge = 0;

            if (!p)
                continue;
            for (dy = -1; dy <= 1 && !is_core && !is_edge; dy++)
                for (dx = -1; dx <= 1 && !is_edge; dx++) {
                    const int lx = x + dx, ly = y + dy;

                    is_edge = lx >= 0 && ly >= 0 && lx < part->letter_width && ly < part->letter_height &&
                              letter_texel(part->letter, part->letter_width, part->letter_height, part->stroke, lx, ly);
                }
            if (is_core)
                for (k = 0; k < 4; k++)
                    p[k] = (unsigned char)lroundf(core_colour[k]);
            else if (is_edge && brightness(p) < part->core_level)
                for (k = 0; k < 4; k++)
                    p[k] = (unsigned char)lroundf(edge_colour[k]);
        }
    return 1;
}

int x1_buttons_paint(const char *game_path, unsigned int base_block, unsigned int palette_block, int left, int top,
                     int width, int height, unsigned char *rgba) {
    const Picture picture = {rgba, left, top, width, height};
    int painted = 0;
    size_t i;

    if (!game_path)
        return 0;
    for (i = 0; i < FACE_PARTS; i++)
        if (part_applies(game_path, base_block, palette_block, face_parts[i].file, face_parts[i].palette_rule,
                         face_parts[i].palette_block))
            painted += paint_faces(&picture, &face_parts[i]);
    for (i = 0; i < LABEL_PARTS; i++)
        if (part_applies(game_path, base_block, palette_block, label_parts[i].file, label_parts[i].palette_rule,
                         label_parts[i].palette_block))
            painted += paint_label(&picture, &label_parts[i]);
    return painted;
}
