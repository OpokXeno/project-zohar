/* Replacements for what the console's runtime library gave the game code. */
#include "engine/zgs_compat.h"

#include "zohar/zlog.h"
#include "zohar/zrt.h"

#undef printf
#undef puts
#undef rand
#undef srand
#undef strcasecmp

static int game_channel(void) {
    static int channel = -1;
    if (channel < 0)
        channel = zlog_channel("game");
    return channel;
}

/* The characters of JIS X 0208 by their two-byte EUC-JP codes, in the order of the codes: the
 * table the converter reads the games' text with (engine/zgc_game_text.h). */
static const struct {
    uint16_t code, unicode;
} jis_chars[] = {
#include "../convert/zgc_jis_table.inc"
};

/* The character of a two-byte EUC-JP code, 0 for a code that is no character. */
static unsigned int jis_char(unsigned int code) {
    size_t count = sizeof(jis_chars) / sizeof(jis_chars[0]), low = 0, high = count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        if (jis_chars[middle].code < code)
            low = middle + 1;
        else
            high = middle;
    }
    return low < count && jis_chars[low].code == code ? jis_chars[low].unicode : 0;
}

static char *put_byte(char *out, unsigned int byte) {
    static const char hex[] = "0123456789abcdef";
    *out++ = '\\';
    *out++ = 'x';
    *out++ = hex[byte >> 4];
    *out++ = hex[byte & 15];
    return out;
}

/* The games print their messages in EUC-JP, as their source was written, and the log is
 * UTF-8. Writes length bytes of line to out: ASCII as it is, a two-byte character as the same
 * character in UTF-8 and every other byte above 0x7f as \xhh, so that the log stays UTF-8 and
 * the value of the byte stays visible. out has room for four bytes of each byte and the final
 * zero. Returns how many bytes of line it wrote: all of them, unless the line goes on (line_end
 * false) and its last byte is the first one of a character, which then waits for the second. */
static size_t line_to_utf8(const unsigned char *line, size_t length, bool line_end, char *out) {
    size_t at = 0;
    while (at < length) {
        unsigned int lead = line[at];
        bool two_byte = lead >= 0xa1 && lead <= 0xfe;
        if (lead < 0x80) {
            *out++ = (char)lead;
            at++;
        } else if (two_byte && at + 1 == length && !line_end) {
            break;
        } else if (two_byte && at + 1 < length && line[at + 1] >= 0xa1 && line[at + 1] <= 0xfe) {
            unsigned int c = jis_char((lead << 8) | line[at + 1]);
            if (c == 0) {
                out = put_byte(put_byte(out, lead), line[at + 1]);
            } else if (c < 0x800) {
                *out++ = (char)(0xc0 | (c >> 6));
                *out++ = (char)(0x80 | (c & 0x3f));
            } else {
                *out++ = (char)(0xe0 | (c >> 12));
                *out++ = (char)(0x80 | ((c >> 6) & 0x3f));
                *out++ = (char)(0x80 | (c & 0x3f));
            }
            at += 2;
        } else {
            out = put_byte(out, lead);
            at++;
        }
    }
    *out = '\0';
    return at;
}

/* The game prints whole lines and pieces of lines. A piece is held until its line ends; a line
 * longer than the buffer goes to the log in parts. Nothing guards the buffer: callers must not print
 * at the same time. The game code prints from its threads, which run one at a time (zrt.h). */
static char line_buffer[1023];
static size_t line_length;

/* Writes the held line to the log and keeps in the buffer what waits for the next part (a first byte
 * without its second). */
static void write_line(bool line_end) {
    char text[4 * sizeof(line_buffer) + 1];
    size_t length = line_length;
    size_t used = line_to_utf8((const unsigned char *)line_buffer, length, line_end, text);
    line_length = length - used;
    memmove(line_buffer, line_buffer + used, line_length);
    zlog_write(game_channel(), ZLOG_INFO, "%s", text);
}

static void emit(const char *text) {
    for (const char *p = text; *p; p++) {
        if (*p == '\n' || line_length == sizeof(line_buffer)) {
            write_line(*p == '\n');
            if (*p == '\n')
                continue;
        }
        line_buffer[line_length++] = *p;
    }
}

int zgs_printf(const char *format, ...) {
    char text[2048];
    va_list args;
    va_start(args, format);
    int length = vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    emit(text);
    return length;
}

int zgs_puts(const char *text) {
    emit(text);
    emit("\n");
    return 0;
}

/* The generator of the runtime library the game was linked with: a 64-bit linear
 * congruential generator that returns the upper bits. The game calls it at four places.
 * The exact generator has not been checked against the original program yet. */
static uint64_t rand_state = 1;

int zgs_rand(void) {
    rand_state = rand_state * 6364136223846793005ull + 1;
    return (int)((rand_state >> 32) & 0x7fffffff);
}

void zgs_srand(unsigned int seed) {
    rand_state = seed;
}

int zgs_strcasecmp(const char *left, const char *right) {
    for (;; left++, right++) {
        int a = (unsigned char)*left, b = (unsigned char)*right;
        if (a >= 'A' && a <= 'Z')
            a += 'a' - 'A';
        if (b >= 'A' && b <= 'Z')
            b += 'a' - 'A';
        if (a != b || a == 0)
            return a - b;
    }
}

/* Double arithmetic. The values are made volatile so that the compiler cannot fold the
 * operation across the change of rounding mode. */
#define ZGS_DOUBLE_OP(expression)                                                                                       \
    do {                                                                                                               \
        uint32_t mode = zrt_float_mode_suspend();                                                                      \
        volatile double result = (expression);                                                                         \
        zrt_float_mode_resume(mode);                                                                                   \
        return result;                                                                                                 \
    } while (0)

double zgs_dpadd(double left, double right) {
    volatile double a = left, b = right;
    ZGS_DOUBLE_OP(a + b);
}

double zgs_dpsub(double left, double right) {
    volatile double a = left, b = right;
    ZGS_DOUBLE_OP(a - b);
}

double zgs_dpmul(double left, double right) {
    volatile double a = left, b = right;
    ZGS_DOUBLE_OP(a * b);
}

double zgs_dpdiv(double left, double right) {
    volatile double a = left, b = right;
    ZGS_DOUBLE_OP(a / b);
}

/* Less than zero, zero or greater than zero. A comparison with a not-a-number gives one. */
int zgs_dpcmp(double left, double right) {
    if (left < right)
        return -1;
    if (left == right)
        return 0;
    return 1;
}

float zgs_dptofp(double value) {
    uint32_t mode = zrt_float_mode_suspend();
    volatile float result = (float)value;
    zrt_float_mode_resume(mode);
    return result;
}

double zgs_fptodp(float value) {
    return (double)value;
}

double zgs_litodp(int value) {
    return (double)value;
}

/* Toward zero, saturating at the ends of the integer range. */
int zgs_dptoli(double value) {
    if (value != value)
        return 0;
    if (value >= 2147483647.0)
        return INT32_MAX;
    if (value <= -2147483648.0)
        return INT32_MIN;
    return (int)value;
}
