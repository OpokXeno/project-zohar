/* The console output of the game code (engine/zgs_compat.h): zgs_printf and zgs_puts write whole
 * lines to the log's channel "game", the two-byte characters of the games' EUC-JP text as UTF-8
 * and every other byte above 0x7f as \xhh. The Japanese line is one of Episode I's movie unit
 * ("Loading mvs%04d"), which the log showed as bytes that are no UTF-8. */
#include "ztest.h"

#include "engine/zgs_compat.h"
#include "zohar/zlog.h"

/* The test itself prints with the C library. */
#undef printf
#undef puts

/* The characters of JIS X 0208 by their EUC-JP codes, as the converter reads them. */
static const struct {
    uint16_t code, unicode;
} jis[] = {
#include "../engine/convert/zgc_jis_table.inc"
};

static int game;
static char lines[2][4200];
static int line_count, not_utf8;

/* Whether text is UTF-8: every sequence complete, none longer than needed, no surrogate. */
static int is_utf8(const char *text) {
    const unsigned char *p = (const unsigned char *)text;
    while (*p) {
        unsigned int c = *p, value, n, i;
        if (c < 0x80) {
            p++;
            continue;
        }
        if (c >= 0xc2 && c <= 0xdf)
            n = 1;
        else if (c >= 0xe0 && c <= 0xef)
            n = 2;
        else if (c >= 0xf0 && c <= 0xf4)
            n = 3;
        else
            return 0;
        value = c & (0x3fu >> n);
        for (i = 1; i <= n; i++) {
            if ((p[i] & 0xc0) != 0x80)
                return 0;
            value = value << 6 | (p[i] & 0x3fu);
        }
        if ((n == 2 && value < 0x800) || (n == 3 && (value < 0x10000 || value > 0x10ffff)) ||
            (value >= 0xd800 && value <= 0xdfff))
            return 0;
        p += n + 1;
    }
    return 1;
}

static void capture(void *user, int channel, int level, const char *text) {
    (void)user;
    if (channel != game || level != ZLOG_INFO)
        return;
    if (line_count < 2)
        snprintf(lines[line_count], sizeof(lines[0]), "%s", text);
    line_count++;
    not_utf8 += !is_utf8(text);
}

int main(void) {
    char text[1100];
    size_t next = 0, count = sizeof(jis) / sizeof(jis[0]);
    int high, low, wrong = 0;

    game = zlog_channel("game");
    zlog_add_sink(capture, 0);

    /* ASCII goes to the log as it is, control codes and backslashes too. */
    line_count = 0;
    zgs_printf("fm%04d %s\n", 17, "data\\endou\\savemap.bin\t\033[0m");
    ZTEST_CHECK_EQ(line_count, 1);
    ZTEST_CHECK_STR(lines[0], "fm0017 data\\endou\\savemap.bin\t\033[0m");

    /* A line of the game in EUC-JP. */
    line_count = 0;
    zgs_printf("mvs%04d \244\362\306\311\244\337\271\376\244\337\244\336\244\271\n", 3015);
    ZTEST_CHECK_EQ(line_count, 1);
    ZTEST_CHECK_STR(lines[0],
                    "mvs3015 \xe3\x82\x92\xe8\xaa\xad\xe3\x81\xbf\xe8\xbe\xbc\xe3\x81\xbf\xe3\x81\xbe\xe3\x81\x99");

    /* A line printed in pieces, with a character split between two of them, and a line of puts. */
    line_count = 0;
    zgs_printf("fm%04d \244", 17);
    zgs_printf("\362\306\311");
    ZTEST_CHECK_EQ(line_count, 0);
    zgs_printf("\n");
    zgs_puts("\244\242");
    ZTEST_CHECK_EQ(line_count, 2);
    ZTEST_CHECK_STR(lines[0], "fm0017 \xe3\x82\x92\xe8\xaa\xad");
    ZTEST_CHECK_STR(lines[1], "\xe3\x81\x82");

    /* Bytes that are no EUC-JP character keep their values: a first byte without its second, one at
     * the end of the line, a code that holds no character, and bytes outside 0xa1 to 0xfe, such as
     * 0x82 0xa0 (a Shift-JIS character), 0x80 and 0xff. The two bytes after 0xff are a character. */
    line_count = 0;
    zgs_printf("\244A|\251\241|\202\240|\200|\377\241\241|\244\n");
    ZTEST_CHECK_EQ(line_count, 1);
    ZTEST_CHECK_STR(lines[0], "\\xa4A|\\xa9\\xa1|\\x82\\xa0|\\x80|\\xff\xe3\x80\x80|\\xa4");

    /* A line longer than the buffer goes in parts of 1023 bytes, and a character at the cut stays
     * whole in the second part. */
    memset(text, 'a', 1023);
    strcpy(text + 1023, "b\n");
    line_count = 0;
    zgs_printf("%s", text);
    ZTEST_CHECK_EQ(line_count, 2);
    ZTEST_CHECK_EQ(strlen(lines[0]), 1023);
    ZTEST_CHECK_STR(lines[1], "b");
    strcpy(text + 1022, "\244\362\n");
    line_count = 0;
    zgs_printf("%s", text);
    ZTEST_CHECK_EQ(line_count, 2);
    ZTEST_CHECK_EQ(strlen(lines[0]), 1022);
    ZTEST_CHECK_STR(lines[1], "\xe3\x82\x92");

    /* Every two-byte code: the character the table gives it, else both bytes as \xhh. */
    for (high = 0xa1; high <= 0xfe; high++)
        for (low = 0xa1; low <= 0xfe; low++) {
            char code[3] = {(char)high, (char)low, 0}, expected[16];
            if (next < count && jis[next].code == ((high << 8) | low)) {
                unsigned int c = jis[next++].unicode;
                if (c < 0x800)
                    snprintf(expected, sizeof(expected), "%c%c", (int)(0xc0 | (c >> 6)), (int)(0x80 | (c & 0x3f)));
                else
                    snprintf(expected, sizeof(expected), "%c%c%c", (int)(0xe0 | (c >> 12)),
                             (int)(0x80 | ((c >> 6) & 0x3f)), (int)(0x80 | (c & 0x3f)));
            } else {
                snprintf(expected, sizeof(expected), "\\x%02x\\x%02x", high, low);
            }
            line_count = 0;
            zgs_puts(code);
            if (line_count != 1 || strcmp(lines[0], expected) != 0) {
                if (wrong++ == 0)
                    fprintf(stderr, "code %02x%02x gives \"%s\"\n", high, low, lines[0]);
            }
        }
    ZTEST_CHECK_EQ(wrong, 0);
    ZTEST_CHECK_EQ(next, count);
    ZTEST_CHECK_EQ(not_utf8, 0);

    ZTEST_END();
}
