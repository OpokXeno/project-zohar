/* The files of the card game. See x1_card_files.h. */
#include "x1_card_files.h"
#include "x1_nml.h"
#include "x1_options.h"
#include "main/xgl_cd.h"

#include "zohar/zlog.h"
#include "zohar/zmem.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CARD_FILE_PREFIX "data\\carddata\\"
#define CARD_FILE_NAME_BYTES 64
#define CARD_FILE_SECTOR 0x800
#define CARD_FILE_ALIGN 64

/* data\carddata holds 393 files. A few hundred of them are open at the same time at most. */
#define CARD_FILE_MAX 512

/* A .bin file is a chain of texture sets stored back to back: each starts with "XTX", the set
 * size is the word at +4. */
#define CARD_XTX_SIZE_OFFSET 4
#define CARD_XTX_HEADER_BYTES 16

typedef struct CardFile {
    char name[CARD_FILE_NAME_BYTES];
    void *data;
    int size;
} CardFile;

static CardFile sFiles[CARD_FILE_MAX];
static int sFileCount;
static ZmemScope *sScope;

static int log_channel(void) {
    static int channel = -1;

    if (channel < 0)
        channel = zlog_channel("x1.card");
    return channel;
}

/* Names compare without regard to case, as the disc's file system does. */
static int same_name(const char *a, const char *b) {
    for (;; a++, b++) {
        int ca = (unsigned char)*a;
        int cb = (unsigned char)*b;

        if (ca >= 'a' && ca <= 'z')
            ca -= 'a' - 'A';
        if (cb >= 'a' && cb <= 'z')
            cb -= 'a' - 'A';
        if (ca != cb)
            return 0;
        if (ca == 0)
            return 1;
    }
}

static CardFile *find(const char *name) {
    int i;

    if (!name)
        return NULL;
    for (i = 0; i < sFileCount; i++) {
        if (same_name(sFiles[i].name, name))
            return &sFiles[i];
    }
    return NULL;
}

static int has_suffix(const char *name, const char *suffix) {
    size_t length = strlen(name);
    size_t suffix_length = strlen(suffix);

    return length >= suffix_length && same_name(name + length - suffix_length, suffix);
}

static void drop_data(CardFile *file) {
    if (file->data) {
        x1_nml_twin_release_block(file->data);
        zmem_free(file->data);
    }
    file->data = NULL;
    file->size = -1;
}

/* Registers the twin of every texture set of a .bin chain, member k for the k-th set. */
static void register_chain(const char *path, const unsigned char *data, int size) {
    int offset = 0;
    int member = 0;

    while (offset + CARD_XTX_HEADER_BYTES <= size) {
        uint32_t set_size;

        if (data[offset] != 'X' || data[offset + 1] != 'T' || data[offset + 2] != 'X')
            break;
        memcpy(&set_size, data + offset + CARD_XTX_SIZE_OFFSET, sizeof(set_size));
        if (set_size < CARD_XTX_HEADER_BYTES || set_size > (uint32_t)(size - offset))
            break;
        x1_nml_note_member(path, member, data + offset, set_size);
        x1_nml_twin_register_member(path, member, ".xtx", data + offset);
        offset += (int)set_size;
        member++;
    }
}

void *x1_card_file_load(const char *name) {
    char path[CARD_FILE_NAME_BYTES + sizeof(CARD_FILE_PREFIX)];
    CardFile *file;
    void *block;
    int size;
    int rounded;

    if (!name || strlen(name) >= CARD_FILE_NAME_BYTES) {
        zlog_write(log_channel(), ZLOG_ERROR, "card file name too long or missing");
        return NULL;
    }
    snprintf(path, sizeof(path), CARD_FILE_PREFIX "%s", name);
    file = find(name);
    if (file) {
        drop_data(file);
    } else {
        if (sFileCount >= CARD_FILE_MAX) {
            zlog_write(log_channel(), ZLOG_ERROR, "more than %d card files: %s not loaded", CARD_FILE_MAX, name);
            return NULL;
        }
        file = &sFiles[sFileCount++];
        snprintf(file->name, sizeof(file->name), "%s", name);
        file->data = NULL;
        file->size = -1;
    }
    size = x1_xglCdGetFileSize(path);
    if (size < 0) {
        zlog_write(log_channel(), ZLOG_ERROR, "card file %s not found", path);
        return NULL;
    }
    if (!sScope) {
        sScope = zmem_scope_open(ZMEM_OVERLAY, "x1 card files");
        if (!sScope)
            return NULL;
    }
    /* The file layer reads whole sectors and clears the rest of the last one. */
    rounded = (size + CARD_FILE_SECTOR - 1) / CARD_FILE_SECTOR * CARD_FILE_SECTOR;
    if (rounded == 0)
        rounded = CARD_FILE_SECTOR;
    block = zmem_alloc(sScope, (size_t)rounded, CARD_FILE_ALIGN, "x1 card file");
    if (!block) {
        zlog_write(log_channel(), ZLOG_ERROR, "no memory for card file %s (%d bytes)", path, size);
        return NULL;
    }
    if (x1_xglCdReadFile(path, block, 0, 0) < 0) {
        zlog_write(log_channel(), ZLOG_ERROR, "read of card file %s failed", path);
        zmem_free(block);
        return NULL;
    }
    file->data = block;
    file->size = size;
    if (has_suffix(name, ".bin"))
        register_chain(path, block, size);
    else
        x1_nml_twin_register_file(path, block);
    return block;
}

void *x1_card_file(const char *name) {
    CardFile *file = find(name);

    return file ? file->data : NULL;
}

int x1_card_file_size(const char *name) {
    CardFile *file = find(name);

    return file && file->data ? file->size : -1;
}

void x1_card_file_drop(const char *name) {
    CardFile *file = find(name);

    if (file) {
        drop_data(file);
    }
}

void x1_card_files_release(void) {
    int i;

    for (i = 0; i < sFileCount; i++)
        drop_data(&sFiles[i]);
    sFileCount = 0;
    if (sScope) {
        zmem_scope_close(sScope);
        sScope = NULL;
    }
}

static int sAtacOverlap = 1;

/* game.x1.fix.card_attack_palette turns the overlap off. */
int x1_card_atac_overlap(void) {
    return sAtacOverlap && !x1_option(X1_OPTION_FIX_CARD_ATTACK_PALETTE);
}

void x1_card_set_atac_overlap(int enabled) {
    sAtacOverlap = enabled != 0;
}
