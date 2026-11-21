/* Which flags the loaded scripts read and write. See x2_script_flags.h. */
#include "x2_script_flags.h"

#include "x2_script_debug.h"
#include "x2_script_hooks.h"
#include "ov01/sb_vm.h"

#include "zohar/zdbg_content.h"
#include "zohar/zlog.h"

#include <stdio.h>
#include <string.h>

#define OP_PUSH 3
#define OP_PUSH_4 4
#define OP_CALL_NATIVE 21
#define OP_SWITCH 37
#define OP_CONST_FIRST 38
#define OP_CONST_LAST 45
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

/* One instruction as the pass saw it: whether it pushed a constant, and which. */
typedef struct Seen {
    int known;
    int value;
} Seen;

static FlagRef sRefs[REF_MAX];
static int sRefCount, sImages, sComputed;

static int word_at(const unsigned char *code, int halfword) {
    int value;

    memcpy(&value, code + (size_t)halfword * 2, sizeof(value));
    return value;
}

static void scan_image(const struct SbImageHeader *image, int number) {
    const unsigned char *code = (const unsigned char *)image + image->code_offset;
    int length = (image->global_offset - image->code_offset) / 2;
    Seen seen[LOOKBACK];
    int position, i;

    memset(seen, 0, sizeof(seen));
    for (position = 0; position < length;) {
        int op = code[position * 2] | (code[position * 2 + 1] << 8);
        int step = x2_sbOpLength((unsigned short)op, op == OP_SWITCH ? word_at(code, position + 1) : 0);
        Seen now = {0, 0};

        if (step <= 0)
            step = 1;
        if (op == OP_PUSH || op == OP_PUSH_4) {
            now.known = 1;
            now.value = word_at(code, position + 1);
        } else if (op >= OP_CONST_FIRST && op <= OP_CONST_LAST) {
            static const int values[8] = {0, 0, 1, 2, 3, 4, 5, 6};

            now.known = 1;
            now.value = values[op - OP_CONST_FIRST];
        } else if (op == OP_CALL_NATIVE) {
            const char *owner, *method;

            if (x2_sbNativeName(word_at(code, position + 1), &owner, &method) && strcmp(owner, "runtime") == 0 &&
                (strcmp(method, "getFlag") == 0 || strcmp(method, "setFlag") == 0)) {
                int write = method[0] == 's';
                int args = seen[LOOKBACK - 1].known ? seen[LOOKBACK - 1].value : -1;
                int bit = 0, count = 1, bit_ok = 0, count_ok = 1;

                /* The pushes before the call: each argument's value and then its tag, and last the count. The value
                 * of argument k is j = 3 + 2 * (args - k) instructions back, its tag one less. */
                if (args >= 1 && args <= 3 && seen[LOOKBACK - (3 + 2 * (args - 1))].known) {
                    bit_ok = 1;
                    bit = seen[LOOKBACK - (3 + 2 * (args - 1))].value;
                }
                if (args >= 2) {
                    const Seen *tag = &seen[LOOKBACK - (2 + 2 * (args - 2))];
                    const Seen *low = &seen[LOOKBACK - (3 + 2 * (args - 2))];

                    if (!tag->known || !low->known)
                        count_ok = 0;
                    else if (tag->value != 0)
                        count = low->value;
                }
                if (bit_ok && count_ok && count >= 1 && count <= 31 && sRefCount < REF_MAX) {
                    sRefs[sRefCount].image = number;
                    sRefs[sRefCount].position = position;
                    sRefs[sRefCount].bit = bit;
                    sRefs[sRefCount].count = count;
                    sRefs[sRefCount].write = write;
                    sRefCount++;
                } else {
                    sComputed++;
                }
            }
        }
        for (i = 0; i + 1 < LOOKBACK; i++)
            seen[i] = seen[i + 1];
        seen[LOOKBACK - 1] = now;
        position += step;
    }
}

int x2_script_flags_scan(void) {
    const struct SbThread *thread;
    const struct SbImageHeader *done[IMAGE_LIMIT];
    int finished = 0, i;

    sRefCount = sImages = sComputed = 0;
    for (thread = x2_script_thread_next(0); thread != 0; thread = x2_script_thread_next(thread)) {
        for (i = 0; i < finished && done[i] != thread->image; i++) {
        }
        if (i < finished || finished >= IMAGE_LIMIT)
            continue;
        done[finished++] = thread->image;
        scan_image(thread->image, x2_script_image_number(thread->image));
        sImages++;
    }
    return sRefCount;
}

int x2_script_flags_images(void) {
    return sImages;
}

int x2_script_flags_computed(void) {
    return sComputed;
}

int x2_script_flags_get(int index, int *image, int *position, int *bit, int *count, int *write) {
    if (index < 0 || index >= sRefCount)
        return 0;
    *image = sRefs[index].image;
    *position = sRefs[index].position;
    *bit = sRefs[index].bit;
    *count = sRefs[index].count;
    *write = sRefs[index].write;
    return 1;
}

int x2_script_flags_text(int bit, int count, char *out, size_t size) {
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
    int total = x2_script_flags_scan(), i, shown = 0;

    (void)user;
    (void)texts;
    for (i = 0; i < total && shown < 200; i++) {
        int image, position, bit, count, write;

        x2_script_flags_get(i, &image, &position, &bit, &count, &write);
        if (values[0] >= 0 && (bit + count <= values[0] || bit > values[0]))
            continue;
        zlog_write(zlog_channel("x2.script"), ZLOG_INFO, "flag bits %d..%d %s by img%d at 0x%x", bit, bit + count - 1,
                   write ? "written" : "read", image, (unsigned int)position);
        shown++;
    }
    if (values[0] >= 0) {
        int found = x2_script_flags_text(values[0], 1, line, sizeof(line));

        snprintf(result, size, "Flag bit %d: %d call(s) in the running scripts%s%s.", values[0], found, found ? ": " : "", line);
    } else {
        snprintf(result, size, "%d flag call(s) with constant bits in %d image(s), %d with computed bits; %d listed in the log.", total,
                 x2_script_flags_images(), x2_script_flags_computed(), shown);
    }
    return Z_OK;
}

void x2_script_flags_register(void) {
    static const ZdbgParam params[] = {{"bit", ZDBG_PARAM_INT, -1, 2047, -1, 0}};
    ZdbgActionDesc a;

    memset(&a, 0, sizeof(a));
    a.id = "x2.script_flags";
    a.label_key = "Find the flag calls of the running scripts";
    a.help_key = "x2.script_flags bit=N lists the scripts of the running place that read or write script flag N; without a bit it lists every flag call with constant arguments.";
    a.audience = ZDBG_FOR_DEVELOPER;
    a.params = params;
    a.param_count = 1;
    a.safe_point = ZDBG_AT_ANY_FRAME;
    a.run = run_flags;
    zdbg_add_action(&a);
}
