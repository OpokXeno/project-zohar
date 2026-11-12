/* Which scripts read and write each story flag (x1_debug_actions.h), found in the script
 * volumes of the pack.
 *
 * The scripts reach the story flags through two natives of xeno/util/Runtime: getFlags(bit,
 * count) and setFlags(bit, count, value). Almost every call gives the bit and the count as
 * constants pushed right before the call, so a pass over the bytecode of every method finds
 * them. A call whose bit or count is computed is counted apart and not listed.
 *
 * A script volume (".evt") is an FL00 container of class files: the container is
 * little-endian, the class files big-endian. The volumes are the scene scripts that the scene
 * texts name (data\scene\cfNNNN.txt and evNNNN.txt, their "script" line) and the two libraries
 * data\base.evt and data\system.evt. Nothing here touches the game's state: the volumes are read
 * through the file layer into memory of this file and freed again. */
#include "x1_debug_actions.h"

#include "x1_files.h"

#include "zohar/zbc.h"
#include "zohar/zdbg.h"
#include "zohar/zfs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef printf

#define FLAG_BITS 0x80000

/* The class file's constant tags (the Java class file format, version 45.3). */
enum {
    TAG_UTF8 = 1,
    TAG_INTEGER = 3,
    TAG_FLOAT = 4,
    TAG_LONG = 5,
    TAG_DOUBLE = 6,
    TAG_CLASS = 7,
    TAG_STRING = 8,
    TAG_FIELD = 9,
    TAG_METHOD = 10,
    TAG_INTERFACE_METHOD = 11,
    TAG_NAME_AND_TYPE = 12
};

/* Opcodes the pass looks at. */
enum {
    OP_ICONST_M1 = 0x02,
    OP_ICONST_5 = 0x08,
    OP_BIPUSH = 0x10,
    OP_SIPUSH = 0x11,
    OP_LDC = 0x12,
    OP_LDC_W = 0x13,
    OP_ILOAD = 0x15,
    OP_ILOAD_0 = 0x1A,
    OP_ILOAD_3 = 0x1D,
    OP_INVOKESTATIC = 0xB8
};

typedef struct FlagRef {
    int bit;
    unsigned short count;
    unsigned short volume;
    unsigned char write;
} FlagRef;

#define VOLUME_NAME 24

static FlagRef *sRefs;
static int sRefCount, sRefCapacity;
static char (*sVolumes)[VOLUME_NAME];
static int sVolumeCount, sVolumeCapacity;
static int sComputed;   /* calls whose bit or count is not a constant */
static int sState;      /* 0 not built, 1 built, -1 no file system */

/* ---- Bytes ---- */

static unsigned int be16(const unsigned char *p) {
    return (unsigned int)(p[0] << 8 | p[1]);
}

static unsigned int be32(const unsigned char *p) {
    return (unsigned int)p[0] << 24 | (unsigned int)p[1] << 16 | (unsigned int)p[2] << 8 | p[3];
}

static unsigned int le16(const unsigned char *p) {
    return (unsigned int)(p[0] | p[1] << 8);
}

static unsigned int le32(const unsigned char *p) {
    return (unsigned int)p[0] | (unsigned int)p[1] << 8 | (unsigned int)p[2] << 16 | (unsigned int)p[3] << 24;
}

/* ---- Class files ---- */

typedef struct Constant {
    unsigned char tag;
    unsigned int a, b;   /* indices, or the bits of an Integer */
    const unsigned char *text;
    unsigned int length; /* of a Utf8, without the terminating zero the volumes count */
} Constant;

typedef struct ClassReader {
    const unsigned char *data;
    size_t size, at;
    int failed;
    Constant *constants;
    unsigned int constant_count;
} ClassReader;

static int need(ClassReader *r, size_t count) {
    if (r->failed || count > r->size - r->at) {
        r->failed = 1;
        return 0;
    }
    return 1;
}

static unsigned int u2(ClassReader *r) {
    unsigned int v;
    if (!need(r, 2))
        return 0;
    v = be16(r->data + r->at);
    r->at += 2;
    return v;
}

static unsigned int u4(ClassReader *r) {
    unsigned int v;
    if (!need(r, 4))
        return 0;
    v = be32(r->data + r->at);
    r->at += 4;
    return v;
}

static int utf8_is(const ClassReader *r, unsigned int index, const char *text) {
    size_t n = strlen(text);
    const Constant *c;

    if (index == 0 || index >= r->constant_count)
        return 0;
    c = &r->constants[index];
    return c->tag == TAG_UTF8 && c->length == n && memcmp(c->text, text, n) == 0;
}

/* Which flag native a method reference names: 1 getFlags, 2 setFlags, 0 another. */
static int flag_native(const ClassReader *r, unsigned int index) {
    const Constant *method, *owner, *pair;

    if (index == 0 || index >= r->constant_count)
        return 0;
    method = &r->constants[index];
    if (method->tag != TAG_METHOD || method->a >= r->constant_count || method->b >= r->constant_count)
        return 0;
    owner = &r->constants[method->a];
    pair = &r->constants[method->b];
    if (owner->tag != TAG_CLASS || pair->tag != TAG_NAME_AND_TYPE || !utf8_is(r, owner->a, "xeno/util/Runtime"))
        return 0;
    if (utf8_is(r, pair->a, "getFlags") && utf8_is(r, pair->b, "(II)I"))
        return 1;
    if (utf8_is(r, pair->a, "setFlags") && utf8_is(r, pair->b, "(III)V"))
        return 2;
    return 0;
}

static void add_ref(int bit, int count, int volume, int write) {
    if (bit < 0 || count <= 0 || count > 32 || bit > FLAG_BITS - count)
        return;
    if (sRefCount == sRefCapacity) {
        int capacity = sRefCapacity ? sRefCapacity * 2 : 4096;
        FlagRef *grown = realloc(sRefs, (size_t)capacity * sizeof(*grown));
        if (!grown)
            return;
        sRefs = grown;
        sRefCapacity = capacity;
    }
    sRefs[sRefCount].bit = bit;
    sRefs[sRefCount].count = (unsigned short)count;
    sRefs[sRefCount].volume = (unsigned short)volume;
    sRefs[sRefCount].write = (unsigned char)write;
    sRefCount++;
}

/* What an instruction leaves on the stack, for the pass: a known constant (1), one value of a
 * plain load (2) or anything else (0). */
typedef struct Pushed {
    int kind;
    int value;
} Pushed;

static Pushed pushed(const ClassReader *r, const ZbcInstruction *in) {
    Pushed p = {0, 0};

    if (!in->known)
        return p;
    if (in->opcode >= OP_ICONST_M1 && in->opcode <= OP_ICONST_5) {
        p.kind = 1;
        p.value = (int)in->opcode - 3;
    } else if (in->opcode == OP_BIPUSH || in->opcode == OP_SIPUSH) {
        p.kind = 1;
        p.value = in->value;
    } else if (in->opcode == OP_LDC || in->opcode == OP_LDC_W) {
        unsigned int index = (unsigned int)in->value;
        if (index < r->constant_count && r->constants[index].tag == TAG_INTEGER) {
            p.kind = 1;
            p.value = (int)r->constants[index].a;
        }
    } else if (in->opcode == OP_ILOAD || (in->opcode >= OP_ILOAD_0 && in->opcode <= OP_ILOAD_3)) {
        p.kind = 2;
    }
    return p;
}

static void scan_code(const ClassReader *r, const unsigned char *code, unsigned int length, int volume) {
    Pushed history[3] = {{0, 0}, {0, 0}, {0, 0}};
    unsigned int pc = 0;

    while (pc < length) {
        ZbcInstruction in;
        int native;

        zbc_decode(code, length, pc, &in);
        if (in.length == 0)
            break;
        native = in.opcode == OP_INVOKESTATIC ? flag_native(r, (unsigned int)in.value) : 0;
        if (native == 1) {
            if (history[1].kind == 1 && history[2].kind == 1)
                add_ref(history[1].value, history[2].value, volume, 0);
            else
                sComputed++;
        } else if (native == 2) {
            if (history[0].kind == 1 && history[1].kind == 1 && history[2].kind != 0)
                add_ref(history[0].value, history[1].value, volume, 1);
            else
                sComputed++;
        }
        history[0] = history[1];
        history[1] = history[2];
        history[2] = pushed(r, &in);
        pc += in.length;
    }
}

static void skip_attributes(ClassReader *r) {
    unsigned int count = u2(r), i;
    for (i = 0; i < count && !r->failed; i++) {
        unsigned int length;
        u2(r);
        length = u4(r);
        if (need(r, length))
            r->at += length;
    }
}

static void scan_class(const unsigned char *data, size_t size, int volume) {
    ClassReader r;
    unsigned int i, count, pass;

    memset(&r, 0, sizeof(r));
    r.data = data;
    r.size = size;
    if (u4(&r) != 0xCAFEBABEu)
        return;
    u2(&r);
    u2(&r);
    r.constant_count = u2(&r);
    r.constants = calloc(r.constant_count ? r.constant_count : 1, sizeof(Constant));
    if (!r.constants)
        return;
    for (i = 1; i < r.constant_count && !r.failed; i++) {
        Constant *c = &r.constants[i];
        c->tag = (unsigned char)(need(&r, 1) ? data[r.at++] : 0);
        switch (c->tag) {
        case TAG_UTF8: {
            unsigned int length = u2(&r);
            if (!need(&r, length))
                break;
            c->text = data + r.at;
            c->length = length > 0 ? length - 1 : 0;
            r.at += length;
            break;
        }
        case TAG_INTEGER:
        case TAG_FLOAT: c->a = u4(&r); break;
        case TAG_LONG:
        case TAG_DOUBLE:
            u4(&r);
            u4(&r);
            i++;
            break;
        case TAG_CLASS:
        case TAG_STRING: c->a = u2(&r); break;
        case TAG_FIELD:
        case TAG_METHOD:
        case TAG_INTERFACE_METHOD:
        case TAG_NAME_AND_TYPE:
            c->a = u2(&r);
            c->b = u2(&r);
            break;
        default: r.failed = 1; break;
        }
    }
    u2(&r);
    u2(&r);
    u2(&r);
    count = u2(&r);
    for (i = 0; i < count && !r.failed; i++)
        u2(&r);
    for (pass = 0; pass < 2 && !r.failed; pass++) {
        unsigned int members = u2(&r), m;
        for (m = 0; m < members && !r.failed; m++) {
            unsigned int attributes, a;
            u2(&r);
            u2(&r);
            u2(&r);
            if (pass == 0) {
                skip_attributes(&r);
                continue;
            }
            attributes = u2(&r);
            for (a = 0; a < attributes && !r.failed; a++) {
                unsigned int name = u2(&r), length = u4(&r);
                size_t end = r.at + length;
                if (!need(&r, length))
                    break;
                if (utf8_is(&r, name, "Code") && length >= 8) {
                    unsigned int code_length = be32(data + r.at + 4);
                    if (code_length <= length - 8)
                        scan_code(&r, data + r.at + 8, code_length, volume);
                }
                r.at = end;
            }
        }
    }
    free(r.constants);
}

/* ---- Volumes ---- */

static unsigned char *read_file(const char *path, size_t *size) {
    ZfsSystem *fs = x1_files_system();
    ZfsFile *file = fs ? zfs_open(fs, path) : 0;
    unsigned char *data = 0;
    int64_t length;

    if (!file)
        return 0;
    length = zfs_size(file);
    if (length > 0 && length < (64 << 20))
        data = malloc((size_t)length + 1);
    if (data && zfs_read(file, 0, data, length) != Z_OK) {
        free(data);
        data = 0;
    }
    if (data) {
        data[length] = 0;
        *size = (size_t)length;
    }
    zfs_close(file);
    return data;
}

static void scan_volume(const char *path, int volume) {
    size_t size = 0, at;
    unsigned char *data = read_file(path, &size);
    unsigned int groups, g;

    if (!data)
        return;
    if (size < 12 || memcmp(data, "FL00", 4) != 0) {
        free(data);
        return;
    }
    groups = le16(data + 6);
    at = 12;
    for (g = 0; g < groups && at + 8 <= size; g++) {
        unsigned int entries = le16(data + at + 6), e;
        at += 8;
        for (e = 0; e < entries && at + 16 <= size; e++) {
            unsigned int offset = le32(data + at + 8), length = le32(data + at + 12);
            if (offset <= size && length <= size - offset)
                scan_class(data + offset, length, volume);
            at += 16;
        }
    }
    free(data);
}

static int add_volume(const char *name) {
    int i;

    for (i = 0; i < sVolumeCount; i++) {
        if (strcmp(sVolumes[i], name) == 0)
            return -1;
    }
    if (sVolumeCount == sVolumeCapacity) {
        int capacity = sVolumeCapacity ? sVolumeCapacity * 2 : 256;
        char (*grown)[VOLUME_NAME] = realloc(sVolumes, (size_t)capacity * sizeof(*grown));
        if (!grown)
            return -1;
        sVolumes = grown;
        sVolumeCapacity = capacity;
    }
    snprintf(sVolumes[sVolumeCount], VOLUME_NAME, "%s", name);
    return sVolumeCount++;
}

/* The volume name of a scene text's "script" line, or 0. */
static int scene_script(const char *text, char *name, size_t size) {
    const char *line = text;

    while (line && *line) {
        if (strncmp(line, "script", 6) == 0 && (line[6] == ' ' || line[6] == '\t')) {
            const char *p = line + 6;
            size_t n = 0;
            while (*p == ' ' || *p == '\t')
                p++;
            while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && *p != ';' && n + 1 < size)
                name[n++] = *p++;
            name[n] = 0;
            return n > 0;
        }
        line = strchr(line, '\n');
        if (line)
            line++;
    }
    return 0;
}

static int compare_refs(const void *a, const void *b) {
    const FlagRef *x = a, *y = b;
    if (x->bit != y->bit)
        return x->bit < y->bit ? -1 : 1;
    if (x->count != y->count)
        return x->count < y->count ? -1 : 1;
    if (x->volume != y->volume)
        return x->volume < y->volume ? -1 : 1;
    return (int)x->write - (int)y->write;
}

int x1_debug_flag_scripts_build(void) {
    static ZdbgChoice scenes[1200];
    int count, i, volume;
    char path[96], name[VOLUME_NAME];

    if (sState != 0)
        return sState > 0 ? sRefCount : 0;
    if (!x1_files_system()) {
        sState = -1;
        return 0;
    }
    sState = 1;
    volume = add_volume("base");
    snprintf(path, sizeof(path), "data\\base.evt");
    scan_volume(path, volume);
    volume = add_volume("system");
    snprintf(path, sizeof(path), "data\\system.evt");
    scan_volume(path, volume);
    count = x1_debug_scene_choices(scenes, (int)(sizeof(scenes) / sizeof(scenes[0])));
    for (i = 0; i < count; i++) {
        size_t size = 0;
        unsigned char *text;
        snprintf(path, sizeof(path), "data\\scene\\%s.txt", scenes[i].name);
        text = read_file(path, &size);
        if (!text)
            continue;
        if (scene_script((const char *)text, name, sizeof(name)) && (volume = add_volume(name)) >= 0) {
            snprintf(path, sizeof(path), "data\\scene\\%s.evt", name);
            scan_volume(path, volume);
        }
        free(text);
    }
    if (sRefCount > 1)
        qsort(sRefs, (size_t)sRefCount, sizeof(sRefs[0]), compare_refs);
    return sRefCount;
}

int x1_debug_flag_scripts_volumes(void) {
    return sVolumeCount;
}

int x1_debug_flag_scripts_computed(void) {
    return sComputed;
}

/* The first reference whose field ends after bit (the fields are short, so a field that covers
 * bit starts at most 32 bits before it). */
static int first_ref(int bit) {
    int low = 0, high = sRefCount;
    while (low < high) {
        int middle = (low + high) / 2;
        if (sRefs[middle].bit < bit - 32)
            low = middle + 1;
        else
            high = middle;
    }
    return low;
}

int x1_debug_flag_scripts_text(int bit, int count, int english, char *out, size_t size) {
    int volumes[64], modes[64];
    int found = 0, i, k;
    size_t used = 0;

    if (size == 0)
        return 0;
    out[0] = 0;
    for (i = first_ref(bit); i < sRefCount && sRefs[i].bit < bit + count; i++) {
        const FlagRef *r = &sRefs[i];
        if (r->bit + r->count <= bit)
            continue;
        for (k = 0; k < found && volumes[k] != r->volume; k++) {
        }
        if (k == found) {
            if (found == 64)
                continue;
            volumes[found] = r->volume;
            modes[found++] = 0;
        }
        modes[k] |= r->write ? 2 : 1;
    }
    for (k = 0; k < found && used < size; k++) {
        char word[64];
        x1_debug_format(word, sizeof(word), english,
                        modes[k] == 3   ? "x1.debug.flags.reads_writes"
                        : modes[k] == 2 ? "x1.debug.flags.writes"
                                        : "x1.debug.flags.reads",
                        0, 0);
        used += (size_t)snprintf(out + used, size - used, "%s%s (%s)", k ? ", " : "", sVolumes[volumes[k]], word);
    }
    return found;
}

/* The distinct fields the scripts name, in bit order, made once after the build. */
static int *sFields; /* bit << 6 | count */
static int sFieldCount = -1;

int x1_debug_flag_scripts_field_count(void) {
    int i;

    if (sFieldCount >= 0 || sState != 1)
        return sFieldCount > 0 ? sFieldCount : 0;
    sFieldCount = 0;
    sFields = malloc((size_t)(sRefCount ? sRefCount : 1) * sizeof(int));
    for (i = 0; sFields && i < sRefCount; i++) {
        int field = sRefs[i].bit << 6 | sRefs[i].count;
        if (sFieldCount == 0 || sFields[sFieldCount - 1] != field)
            sFields[sFieldCount++] = field;
    }
    return sFieldCount;
}

int x1_debug_flag_scripts_used(int index, int *bit, int *count) {
    if (index < 0 || index >= x1_debug_flag_scripts_field_count())
        return 0;
    *bit = sFields[index] >> 6;
    *count = sFields[index] & 63;
    return 1;
}
