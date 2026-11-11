/* English labels for the original's developer tools (x1_debug_text.h). */
#include "x1_debug_text.h"

#include "x1_options.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct DebugTextPair {
    const char *original;
    const char *english;
    /* Bytes of the original as the font reads them: a colour or other control code may hold
     * zero bytes among its operands, so the text can run on behind its first zero byte. */
    size_t length;
} DebugTextPair;

static const DebugTextPair pairs[] = {
#define X1_DEBUG_TEXT(original, english) {original, english, sizeof(original) - 1},
#include "x1_debug_text_table.inc"
#undef X1_DEBUG_TEXT
};

#define PAIR_COUNT (sizeof(pairs) / sizeof(pairs[0]))
/* Open addressing with at most a quarter of the slots used. A slot holds a pair's index + 1. */
#define SLOT_BITS 11
#define SLOT_COUNT (1u << SLOT_BITS)
_Static_assert(PAIR_COUNT * 4 <= SLOT_COUNT, "the lookup table needs more slots");
_Static_assert(PAIR_COUNT < 0xFFFF, "a slot holds a pair index in 16 bits");

static uint16_t slots[SLOT_COUNT];
static int slotsBuilt;

/* FNV-1a over the text up to its first zero byte. Texts that differ only behind it share a
 * slot chain and are told apart by the comparison. */
static uint32_t text_hash(const char *text) {
    uint32_t hash = 2166136261u;

    for (const unsigned char *p = (const unsigned char *)text; *p != 0; p++)
        hash = (hash ^ *p) * 16777619u;
    return hash;
}

/* True when `text` is the pair's original: the same bytes over the original's length, compared
 * one by one so that a shorter text is never read past its end, then the end of the text. */
static int same_text(const DebugTextPair *pair, const char *text) {
    for (size_t i = 0; i < pair->length; i++) {
        if (text[i] != pair->original[i])
            return 0;
    }
    return text[pair->length] == 0;
}

static void build_slots(void) {
    for (size_t i = 0; i < PAIR_COUNT; i++) {
        uint32_t slot = text_hash(pairs[i].original) & (SLOT_COUNT - 1);

        while (slots[slot] != 0)
            slot = (slot + 1) & (SLOT_COUNT - 1);
        slots[slot] = (uint16_t)(i + 1);
    }
    slotsBuilt = 1;
}

const char *x1_debug_text_lookup(const char *original) {
    uint32_t slot;

    if (original == NULL)
        return NULL;
    if (!slotsBuilt)
        build_slots();
    slot = text_hash(original) & (SLOT_COUNT - 1);
    while (slots[slot] != 0) {
        const DebugTextPair *pair = &pairs[slots[slot] - 1];

        if (same_text(pair, original))
            return pair->english;
        slot = (slot + 1) & (SLOT_COUNT - 1);
    }
    return NULL;
}

/* The second way of finding a label: by its shape, the text with the operand bytes of its font
 * control codes left out. A few test programs write into the operands of a label before they
 * print it (an alpha rate, a colour), so its bytes are no longer the original's. */
static uint16_t shapeSlots[SLOT_COUNT];
static int shapeSlotsBuilt;

/* Operand bytes of each font control code, as the font's x1_xglFontGetSPcodeSize gives them
 * (main/xgl_font.c, test_x1_debug_text compares the two). 255: code 8 takes its length from the
 * flag byte that follows (parameters of 2, 2, 3, 2 and 2 bytes), code 21 from a count byte.
 * The port library keeps its own copy so that it does not pull the font into programs that
 * link it without the game. */
static const unsigned char controlOperands[32] = {0, 1, 1, 1, 1, 1, 3, 0, 255, 0, 0, 0, 3, 1, 5, 3,
                                                  5, 6, 2, 2, 0, 255, 0, 7, 1, 1, 0, 1, 0, 0, 0, 0};
static const unsigned char positionParameters[8] = {2, 2, 3, 2, 2, 0, 0, 0};

size_t x1_debug_text_operands(const unsigned char *code) {
    size_t size;

    if (*code >= 32)
        return 0;
    size = controlOperands[*code];
    if (size == 255) {
        if (*code == 8) {
            size = 1;
            for (int bit = 0; bit < 8; bit++) {
                if (code[1] >> bit & 1)
                    size += positionParameters[bit];
            }
        } else {
            size = (unsigned char)(code[1] + 1);
        }
    }
    return size;
}

/* Operand bytes of the control code at `p`, bounded by `end`. */
static size_t operand_count(const unsigned char *p, const unsigned char *end) {
    size_t operands = x1_debug_text_operands(p);

    return operands < (size_t)(end - p) ? operands : (size_t)(end - p - 1);
}

/* The font's end of a text: control codes with their operands, then the zero byte. */
static const unsigned char *font_end(const unsigned char *p) {
    while (*p != 0)
        p += *p < 32 ? 1 + x1_debug_text_operands(p) : 1;
    return p;
}

static uint32_t shape_hash(const unsigned char *p, const unsigned char *end) {
    uint32_t hash = 2166136261u;

    while (p < end) {
        hash = (hash ^ *p) * 16777619u;
        p += *p < 32 ? 1 + operand_count(p, end) : 1;
    }
    return hash;
}

static int same_shape(const unsigned char *a, const unsigned char *a_end, const unsigned char *b,
                      const unsigned char *b_end) {
    while (a < a_end && b < b_end) {
        if (*a != *b)
            return 0;
        if (*a < 32) {
            a += 1 + operand_count(a, a_end);
            b += 1 + operand_count(b, b_end);
        } else {
            a++;
            b++;
        }
    }
    return a == a_end && b == b_end;
}

static void build_shape_slots(void) {
    for (size_t i = 0; i < PAIR_COUNT; i++) {
        const unsigned char *p = (const unsigned char *)pairs[i].original;
        uint32_t slot = shape_hash(p, p + pairs[i].length) & (SLOT_COUNT - 1);

        while (shapeSlots[slot] != 0)
            slot = (slot + 1) & (SLOT_COUNT - 1);
        shapeSlots[slot] = (uint16_t)(i + 1);
    }
    shapeSlotsBuilt = 1;
}

/* The English of a label whose control code operands were changed, with the text's own
 * operands put into the English's control codes in order. The result lives in a ring of
 * buffers that the next texts of this kind reuse. */
static const char *lookup_by_shape(const char *text) {
    static char ring[8][512];
    static unsigned int next;
    const unsigned char *t = (const unsigned char *)text;
    const unsigned char *t_end = font_end(t);
    uint32_t slot;

    if (!shapeSlotsBuilt)
        build_shape_slots();
    slot = shape_hash(t, t_end) & (SLOT_COUNT - 1);
    while (shapeSlots[slot] != 0) {
        const DebugTextPair *pair = &pairs[shapeSlots[slot] - 1];
        const unsigned char *o = (const unsigned char *)pair->original;

        if (same_shape(o, o + pair->length, t, t_end)) {
            const unsigned char *e = (const unsigned char *)pair->english;
            const unsigned char *e_end = font_end(e);
            char *out = ring[next++ & 7];
            size_t n = 0;

            while (e < e_end && n + 1 < sizeof(ring[0])) {
                if (*e < 32) {
                    size_t count;

                    /* The skeletons are the same, so the text's next control code is this one. */
                    while (t < t_end && *t >= 32)
                        t++;
                    count = t < t_end ? 1 + operand_count(t, t_end) : 0;
                    if (n + count + 1 >= sizeof(ring[0]))
                        break;
                    memcpy(out + n, t, count);
                    n += count;
                    t += count;
                    e += 1 + operand_count(e, e_end);
                } else {
                    out[n++] = (char)*e++;
                }
            }
            out[n] = 0;
            return out;
        }
        slot = (slot + 1) & (SLOT_COUNT - 1);
    }
    return NULL;
}

const char *x1_debug_text(const char *original) {
    const char *english;

    if (original == NULL || !x1_option(X1_OPTION_DEBUG_ENGLISH))
        return original;
    english = x1_debug_text_lookup(original);
    if (english == NULL)
        english = lookup_by_shape(original);
    return english != NULL ? english : original;
}

size_t x1_debug_text_count(void) {
    return PAIR_COUNT;
}

/* Appends the formatted piece to the buffer, cut at its end. */
static void append(char *buffer, size_t size, size_t *used, int written) {
    if (written > 0)
        *used += (size_t)written;
    if (*used >= size)
        *used = size - 1;
}

int x1_debug_text_vsprintf(char *buffer, size_t size, const char *format, va_list arguments) {
    const char *p;
    size_t used = 0;

    if (!x1_option(X1_OPTION_DEBUG_ENGLISH))
        return vsprintf(buffer, format, arguments);
    if (size == 0)
        return 0;
    buffer[0] = 0;
    p = x1_debug_text(format);
    while (*p != 0) {
        char spec[32];
        size_t n = 0;
        int star_width = 0, star_precision = 0, have_width = 0, have_precision = 0;
        int width = 0, precision = 0;
        char length[3] = {0, 0, 0};
        char conversion;

        if (*p != '%') {
            if (used + 1 < size)
                buffer[used++] = *p;
            buffer[used] = 0;
            p++;
            continue;
        }
        spec[n++] = *p++;
        while (*p != 0 && strchr("-+ #0", *p) != NULL && n < 8)
            spec[n++] = *p++;
        if (*p == '*') {
            star_width = 1;
            spec[n++] = *p++;
        } else {
            while (*p >= '0' && *p <= '9' && n < 16)
                spec[n++] = *p++;
        }
        if (*p == '.') {
            spec[n++] = *p++;
            if (*p == '*') {
                star_precision = 1;
                spec[n++] = *p++;
            } else {
                while (*p >= '0' && *p <= '9' && n < 24)
                    spec[n++] = *p++;
            }
        }
        if (*p == 'h' || *p == 'l') {
            length[0] = *p;
            spec[n++] = *p++;
            if (*p == length[0]) {
                length[1] = *p;
                spec[n++] = *p++;
            }
        } else if (*p == 'j' || *p == 'z' || *p == 't' || *p == 'L') {
            length[0] = *p;
            spec[n++] = *p++;
        }
        conversion = *p;
        if (conversion == 0)
            break;
        spec[n++] = *p++;
        spec[n] = 0;
        if (star_width) {
            width = va_arg(arguments, int);
            have_width = 1;
        }
        if (star_precision) {
            precision = va_arg(arguments, int);
            have_precision = 1;
        }
#define PIECE(value)                                                                                   \
    do {                                                                                               \
        int written_;                                                                                  \
        if (have_width && have_precision)                                                              \
            written_ = snprintf(buffer + used, size - used, spec, width, precision, value);            \
        else if (have_width)                                                                           \
            written_ = snprintf(buffer + used, size - used, spec, width, value);                       \
        else if (have_precision)                                                                       \
            written_ = snprintf(buffer + used, size - used, spec, precision, value);                   \
        else                                                                                           \
            written_ = snprintf(buffer + used, size - used, spec, value);                              \
        append(buffer, size, &used, written_);                                                         \
    } while (0)
        switch (conversion) {
        case 'd':
        case 'i':
        case 'c':
            if (length[0] == 'l' && length[1] == 'l')
                PIECE(va_arg(arguments, long long));
            else if (length[0] == 'l')
                PIECE(va_arg(arguments, long));
            else if (length[0] == 'j')
                PIECE(va_arg(arguments, intmax_t));
            else if (length[0] == 'z' || length[0] == 't')
                PIECE(va_arg(arguments, ptrdiff_t));
            else
                PIECE(va_arg(arguments, int));
            break;
        case 'o':
        case 'u':
        case 'x':
        case 'X':
            if (length[0] == 'l' && length[1] == 'l')
                PIECE(va_arg(arguments, unsigned long long));
            else if (length[0] == 'l')
                PIECE(va_arg(arguments, unsigned long));
            else if (length[0] == 'j')
                PIECE(va_arg(arguments, uintmax_t));
            else if (length[0] == 'z' || length[0] == 't')
                PIECE(va_arg(arguments, size_t));
            else
                PIECE(va_arg(arguments, unsigned int));
            break;
        case 'e':
        case 'E':
        case 'f':
        case 'F':
        case 'g':
        case 'G':
        case 'a':
        case 'A':
            if (length[0] == 'L')
                PIECE(va_arg(arguments, long double));
            else
                PIECE(va_arg(arguments, double));
            break;
        case 's': {
            const char *text = va_arg(arguments, const char *);
            PIECE(text != NULL ? x1_debug_text(text) : "(null)");
            break;
        }
        case 'p': PIECE(va_arg(arguments, void *)); break;
        case 'n': (void)va_arg(arguments, void *); break;
        case '%':
            if (used + 1 < size)
                buffer[used++] = '%';
            buffer[used] = 0;
            break;
        default: break;
        }
#undef PIECE
    }
    return (int)used;
}
