/* The English labels of the original's developer tools (x1_debug_text.h, setting
 * game.x1.debug.english).
 *
 * The setting is off by default and takes effect at once. Off, every text is given back as it
 * is. On, a known label gives its English and any other text itself. Every pair of the table is
 * found by its original, and its English keeps the original's printf conversions, line breaks
 * and font control codes in the same order (what tools/port/x1_debug_text_gen.py checks when it
 * writes the table), so the call's arguments fit it. The debug cursor's formatter gives the C
 * library's result with the setting off and translates the format and the %s arguments with it
 * on. No game data is needed. */
#include "strings/english.h"
#include "main/xgl_font.h"
#include "x1_debug_text.h"
#include "x1_options.h"
#include "zohar/zcfg.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stdout, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                                       \
        }                                                                                                              \
    } while (0)

typedef struct Pair {
    const char *original;
    const char *english;
    size_t original_length;
    size_t english_length;
} Pair;

static const Pair table[] = {
#define X1_DEBUG_TEXT(original, english) {original, english, sizeof(original) - 1, sizeof(english) - 1},
#include "x1_debug_text_table.inc"
#undef X1_DEBUG_TEXT
};

/* The pause debug page's "yes" (EUC-JP), a label without a comment in the sources. */
static const char yes_original[] = "\244\317\244\244";

/* The skeleton of a text of `length` bytes as the font reads it: control codes with their
 * operands and printf conversions, in order, written one after the other. Returns its length.
 * An operand past the end is the zero the font reads there (YajimaTest's ruby label ends with a
 * control code whose operand is the literal's terminating zero, and its English writes that
 * zero out). */
static size_t skeleton(const char *text, size_t length, char *out, size_t size) {
    const unsigned char *p = (const unsigned char *)text;
    const unsigned char *end = p + length;
    size_t n = 0;

    while (p < end) {
        if (*p < 32) {
            int operands = x1_xglFontGetSPcodeSize(*p, p);

            for (int i = 0; i <= operands && n + 1 < size; i++)
                out[n++] = p + i < end ? (char)p[i] : 0;
            p += operands + 1;
        } else if (*p == '%') {
            out[n++] = (char)*p++;
            while (*p != 0 && strchr("-+ #0123456789.hljztL", *p) != NULL && n + 1 < size)
                out[n++] = (char)*p++;
            if (*p != 0 && n + 1 < size)
                out[n++] = (char)*p++;
        } else if (*p >= 0x80 && p[1] != 0) {
            p += 2;
        } else {
            p++;
        }
    }
    out[n] = 0;
    return n;
}

static int is_japanese(const unsigned char *p) {
    return *p == 0x8E || *p == 0xA4 || *p == 0xA5 || *p >= 0xB0;
}

static void check_table(void) {
    size_t count = sizeof(table) / sizeof(table[0]);

    CHECK(count > 300);
    CHECK(x1_debug_text_count() == count);
    for (size_t i = 0; i < count; i++) {
        char a[512], b[512];
        size_t la = skeleton(table[i].original, table[i].original_length, a, sizeof(a));
        size_t lb = skeleton(table[i].english, table[i].english_length, b, sizeof(b));
        const unsigned char *p;
        const char *found;
        int japanese = 0;

        /* Found by its original. Two originals may differ only behind the font's end. */
        found = x1_debug_text_lookup(table[i].original);
        CHECK(found != 0 && strcmp(found, table[i].english) == 0);
        /* The same conversions and control codes in the same order. */
        CHECK(la == lb && memcmp(a, b, la) == 0);
        if (la != lb || memcmp(a, b, la) != 0)
            fprintf(stdout, "  pair %zu: %s\n", i, table[i].english);
        /* The original holds Japanese, the English none, and no # or backslash outside the
         * control codes. */
        for (p = (const unsigned char *)table[i].original;
             p < (const unsigned char *)table[i].original + table[i].original_length;) {
            if (*p < 32) {
                p += x1_xglFontGetSPcodeSize(*p, p) + 1;
            } else if (*p >= 0x80 && p[1] != 0) {
                japanese |= is_japanese(p);
                p += 2;
            } else {
                p++;
            }
        }
        CHECK(japanese);
        for (p = (const unsigned char *)table[i].english;
             p < (const unsigned char *)table[i].english + table[i].english_length;) {
            if (*p < 32) {
                p += x1_xglFontGetSPcodeSize(*p, p) + 1;
            } else if (*p >= 0x80 && p[1] != 0) {
                CHECK(!is_japanese(p));
                if (is_japanese(p))
                    fprintf(stdout, "  japanese in %zu: %s\n", i, table[i].english);
                p += 2;
            } else {
                CHECK(*p != '#' && *p != '\\' && *p < 0x7F);
                p++;
            }
        }
    }
}

static int format(char *buffer, size_t size, const char *text, ...) {
    va_list arguments;
    int n;

    va_start(arguments, text);
    n = x1_debug_text_vsprintf(buffer, size, text, arguments);
    va_end(arguments);
    return n;
}

static void check_lookup_and_setting(void) {
    ZcfgRegistry *registry = zcfg_registry_create();
    ZcfgOption *o;
    const char *yes;
    char buffer[256];
    char expected[256];

    yes = x1_debug_text_lookup(yes_original);
    CHECK(yes != 0 && strcmp(yes, "Yes") == 0);
    CHECK(x1_debug_text_lookup("plain ASCII") == 0);
    CHECK(x1_debug_text_lookup("\244\317\244\244\244\317") == 0);
    CHECK(x1_debug_text_lookup(0) == 0);

    /* Without a registry: the default, off. */
    x1_options_register(0);
    CHECK(x1_debug_text(yes_original) == yes_original);

    x1_options_register(registry);
    o = zcfg_find(registry, "game.x1.debug.english");
    CHECK(o != 0);
    if (o == 0) {
        zcfg_registry_destroy(registry);
        return;
    }
    CHECK(zcfg_is_default(o) && !zcfg_get_bool(o));
    CHECK(zcfg_apply(o) == ZCFG_APPLY_NOW);
    lang_english_register();
    CHECK(zcfg_description(o) != 0 && strstr(zcfg_description(o), "changes nothing else") != 0);

    /* Off: every text comes back as it is, and the formatter is the C library's. */
    CHECK(x1_debug_text(yes_original) == yes_original);
    CHECK(x1_debug_text(0) == 0);
    format(buffer, sizeof(buffer), "%s=%d %5.2f", yes_original, 7, 1.5);
    snprintf(expected, sizeof(expected), "%s=%d %5.2f", yes_original, 7, 1.5);
    CHECK(strcmp(buffer, expected) == 0);

    /* On: a known label gives its English at once, any other text itself. */
    CHECK(zcfg_set_bool(o, true) == Z_OK);
    CHECK(x1_debug_text(yes_original) == yes);
    CHECK(strcmp(x1_debug_text("plain ASCII"), "plain ASCII") == 0);
    CHECK(x1_debug_text(0) == 0);
    format(buffer, sizeof(buffer), "%s=%d %5.2f %x %c %ld %%", yes_original, 7, 1.5, 0xabu, 'q', 123456789L);
    CHECK(strcmp(buffer, "Yes=7  1.50 ab q 123456789 %") == 0);
    format(buffer, sizeof(buffer), yes_original);
    CHECK(strcmp(buffer, "Yes") == 0);
    format(buffer, sizeof(buffer), "%-*s|%.*s|", 5, "ab", 2, "xyz");
    CHECK(strcmp(buffer, "ab   |xy|") == 0);
    /* The result is cut at the buffer's end. */
    format(buffer, 4, "%s", "abcdef");
    CHECK(strcmp(buffer, "abc") == 0);

    /* A label whose control code operands the code changed (YajimaTest writes an alpha rate and
     * a colour into its labels) is found by its shape, and its English carries the changed
     * operands. The original: colour 0x0f with three operands, then a kana label. */
    {
        static const char english_alpha[] = "\017\104\000\007\r\002\016\004\004\000\000\000Alpha\013";
        unsigned char changed[] = "\017\000\000\000\r\002\016\004\004\000\000\000\245\242\245\353\245\325\245\241\013";
        const char *found;

        changed[1] = 0x44;
        changed[3] = 7;
        found = x1_debug_text((const char *)changed);
        CHECK(found != (const char *)changed && memcmp(found, english_alpha, sizeof(english_alpha)) == 0);
    }

    CHECK(zcfg_set_bool(o, false) == Z_OK);
    CHECK(x1_debug_text(yes_original) == yes_original);
    x1_options_register(0);
    zcfg_registry_destroy(registry);
}

/* The lookup's copy of the font's operand sizes is the font's. */
static void check_operands(void) {
    for (int code = 0; code < 32; code++) {
        for (int operand = 0; operand < 256; operand += 17) {
            unsigned char text[4] = {(unsigned char)code, (unsigned char)operand, 0, 0};

            CHECK(x1_debug_text_operands(text) == (size_t)x1_xglFontGetSPcodeSize(code, text));
        }
    }
}

int main(void) {
    check_operands();
    check_table();
    check_lookup_and_setting();
    if (failures) {
        fprintf(stdout, "%d check(s) failed\n", failures);
        return 1;
    }
    fprintf(stdout, "debug text: all checks passed\n");
    return 0;
}
