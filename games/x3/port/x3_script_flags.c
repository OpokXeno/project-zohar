/* Which flags the loaded scripts read and write. See x3_script_flags.h. */
#include "x3_script_flags.h"

#include "x3_script_debug.h"
#include "x3_script_hooks.h"
#include "main/sb_vm.h"

#include "zohar/zdbg_content.h"
#include "zohar/zlog.h"

#include <stdio.h>
#include <string.h>

/* x3_sbOpLength (main/sb_vm.c). */
int x3_sbOpLength(unsigned char opcode, int operandCount);

#define OP_PUSH_FIRST 19
#define OP_PUSH_LAST 60
#define OP_PUSH_32 19
#define OP_PUSH_S8 20
#define OP_PUSH_S16 21
#define OP_PUSH_M1 22
#define OP_PUSH_SMALL_FIRST 23
#define OP_PUSH_SMALL_LAST 31
#define OP_PUSH_U16 32
#define OP_PUSH_U8 33
#define OP_PUSH_RESULT 75
#define OP_SWITCH 98
#define REF_MAX 1024
#define LOOKBACK 8
#define IMAGE_LIMIT 16

typedef struct FlagRef {
    int image;
    int position;
    int bit;
    int count;
    int write;
} FlagRef;

/* One instruction as the pass saw it: whether it pushed one word (a constant, a variable, a name or a string), and
 * whether that word is a constant, and which. */
typedef struct Seen {
    int pushes;
    int known;
    int value;
} Seen;

static FlagRef sRefs[REF_MAX];
static int sRefCount, sImages, sComputed;

/* count code bytes from a position, the first one the most significant. */
static int code_be(const unsigned char *code, int position, int count) {
    unsigned int value = 0;
    int i;

    for (i = 0; i < count; i++)
        value = (value << 8) | code[position + i];
    return (int)value;
}

/* The word an instruction pushes when it is a constant: 0 when it is not one. */
static int constant_of(const unsigned char *code, int position, int op, int *value) {
    int width = op == OP_PUSH_32 ? 4 : (op == OP_PUSH_S16 || op == OP_PUSH_U16) ? 2 : (op == OP_PUSH_S8 || op == OP_PUSH_U8) ? 1 : 0;

    if (op == OP_PUSH_M1) {
        *value = -1;
        return 1;
    }
    if (op >= OP_PUSH_SMALL_FIRST && op <= OP_PUSH_SMALL_LAST) {
        *value = op - OP_PUSH_SMALL_FIRST;
        return 1;
    }
    if (width == 0)
        return 0;
    *value = code_be(code, position + 1, width);
    if (op == OP_PUSH_S8)
        *value = (signed char)*value;
    else if (op == OP_PUSH_S16)
        *value = (short)*value;
    return 1;
}

/* The script calls its natives as: the arguments, one push each, then the count as a push, then the call. The pushes
 * before the call give the arguments when every one of them is a single push. */
static void scan_image(const struct SbImageHeader *image, int number) {
    const unsigned char *code = (const unsigned char *)x3_script_code_base(image);
    int length = x3_script_code_length(image);
    Seen seen[LOOKBACK];
    int position, i;

    memset(seen, 0, sizeof(seen));
    for (position = 0; code != 0 && position < length;) {
        int op = code[position];
        int step = op < 99 ? x3_sbOpLength((unsigned char)op, op == OP_SWITCH ? code_be(code, position + 1, 1) : 0) : 1;
        Seen now = {0, 0, 0};
        const char *owner, *method;

        if (step <= 0)
            step = 1;
        if ((op >= OP_PUSH_FIRST && op <= OP_PUSH_LAST) || op == OP_PUSH_RESULT) {
            now.pushes = 1;
            now.known = constant_of(code, position, op, &now.value);
        } else if (x3_script_image_native_at(image, position, &owner, &method) && strcmp(owner, "runtime") == 0 &&
                   (strcmp(method, "getFlag") == 0 || strcmp(method, "setFlag") == 0)) {
            int write = method[0] == 's';
            int args = seen[LOOKBACK - 1].pushes && seen[LOOKBACK - 1].known ? seen[LOOKBACK - 1].value : -1;
            int ok = args == (write ? 2 : 1);

            /* Argument k of args lies args - k + 1 pushes before the count. All of them must be single pushes, or
             * the one that was taken for the flag could belong to a computed word. */
            for (i = 1; ok && i <= args; i++)
                ok = seen[LOOKBACK - 1 - i].pushes;
            if (ok && seen[LOOKBACK - 1 - args].known && sRefCount < REF_MAX) {
                sRefs[sRefCount].image = number;
                sRefs[sRefCount].position = position;
                sRefs[sRefCount].bit = seen[LOOKBACK - 1 - args].value;
                sRefs[sRefCount].count = 1;
                sRefs[sRefCount].write = write;
                sRefCount++;
            } else {
                sComputed++;
            }
        }
        for (i = 0; i + 1 < LOOKBACK; i++)
            seen[i] = seen[i + 1];
        seen[LOOKBACK - 1] = now;
        position += step;
    }
}

int x3_script_flags_scan(void) {
    const struct SbThread *thread;
    const struct SbImageHeader *done[IMAGE_LIMIT];
    int finished = 0, i;

    sRefCount = sImages = sComputed = 0;
    for (thread = x3_script_thread_next(0); thread != 0; thread = x3_script_thread_next(thread)) {
        for (i = 0; i < finished && done[i] != thread->image; i++) {
        }
        if (i < finished || finished >= IMAGE_LIMIT)
            continue;
        done[finished++] = thread->image;
        scan_image(thread->image, x3_script_image_number(thread->image));
        sImages++;
    }
    return sRefCount;
}

int x3_script_flags_images(void) {
    return sImages;
}

int x3_script_flags_computed(void) {
    return sComputed;
}

int x3_script_flags_get(int index, int *image, int *position, int *bit, int *count, int *write) {
    if (index < 0 || index >= sRefCount)
        return 0;
    *image = sRefs[index].image;
    *position = sRefs[index].position;
    *bit = sRefs[index].bit;
    *count = sRefs[index].count;
    *write = sRefs[index].write;
    return 1;
}

int x3_script_flags_text(int bit, int count, char *out, size_t size) {
    int found = 0, i;
    size_t used = 0;

    if (size == 0)
        return 0;
    out[0] = 0;
    for (i = 0; i < sRefCount && used < size; i++) {
        const FlagRef *r = &sRefs[i];

        if (r->bit + r->count <= bit || r->bit >= bit + count)
            continue;
        used += (size_t)snprintf(out + used, size - used, "%simg%d@0x%x (%s)", found ? ", " : "", r->image, (unsigned int)r->position,
                                 r->write ? "writes" : "reads");
        found++;
    }
    return found;
}

/* ---- The action ---- */

static int run_flags(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char line[512];
    int total = x3_script_flags_scan(), i, shown = 0;

    (void)user;
    (void)texts;
    for (i = 0; i < total && shown < 200; i++) {
        int image, position, bit, count, write;

        x3_script_flags_get(i, &image, &position, &bit, &count, &write);
        if (values[0] >= 0 && (bit + count <= values[0] || bit > values[0]))
            continue;
        zlog_write(zlog_channel("x3.script"), ZLOG_INFO, "flag %s %d %s by img%d at 0x%x",
                   bit & X3_SCRIPT_FLAG_SAVE_BYTE ? "save byte" : "bit", bit & ~X3_SCRIPT_FLAG_SAVE_BYTE,
                   write ? "written" : "read", image, (unsigned int)position);
        shown++;
    }
    if (values[0] >= 0) {
        int found = x3_script_flags_text(values[0], 1, line, sizeof(line));

        snprintf(result, size, "Flag %d: %d call(s) in the running scripts%s%s.", values[0], found, found ? ": " : "", line);
    } else {
        snprintf(result, size, "%d flag call(s) with constant numbers in %d image(s), %d with computed numbers, %d listed in the log.", total,
                 x3_script_flags_images(), x3_script_flags_computed(), shown);
    }
    return Z_OK;
}

void x3_script_flags_register(void) {
    static const ZdbgParam params[] = {{"bit", ZDBG_PARAM_INT, -1, 8191, -1, 0}};
    ZdbgActionDesc a;

    memset(&a, 0, sizeof(a));
    a.id = "x3.script_flags";
    a.label_key = "Find the flag calls of the running scripts";
    a.help_key = "x3.script_flags bit=N lists the scripts of the running place that read or write script flag N (4096 and up are the save flag bytes, N - 4096); without a number it lists every flag call with a constant number.";
    a.audience = ZDBG_FOR_DEVELOPER;
    a.params = params;
    a.param_count = 1;
    a.safe_point = ZDBG_AT_ANY_FRAME;
    a.run = run_flags;
    zdbg_add_action(&a);
}
