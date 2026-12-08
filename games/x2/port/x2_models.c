/* The twins of the models and texture files the game holds in memory, see x2_models.h. */
#include "x2_models.h"

#include "engine/zgs_loaded.h"
#include "x2_files.h"
#include "x2_frame.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MODEL_SLOTS 512
#define SET_SLOTS 1024
#define KEY_BYTES 16
/* The parts of the two headers that say what a file is: a model's first 0x100 bytes, a
 * texture file's 0x90. An address that holds other bytes than before holds another file. */
#define MODEL_HEADER_BYTES 0x100
#define MODEL_SIZE_OFFSET 0x0c
#define TEXTURE_HEADER_BYTES 0x90
#define TEXTURE_SIZE_OFFSET 0x08
#define TEXTURE_SET_SLOTS 32

typedef struct ModelSlot {
    const void *address;
    unsigned char header[KEY_BYTES]; /* the content key of the header */
    ZrModel *model;                  /* null: looked for and not found */
    ZrContext *context;
    uint64_t last_used;
} ModelSlot;

typedef struct SetSlot {
    const void *address;
    unsigned int set;
    unsigned char header[KEY_BYTES];
    ZrTextureSet *textures;
    ZrContext *context;
    uint64_t last_used;
} SetSlot;

static ModelSlot models[MODEL_SLOTS];
static SetSlot sets[SET_SLOTS];
static uint64_t use_clock;

static int log_channel(void) {
    static int channel = -1;
    if (channel < 0)
        channel = zlog_channel("x2.models");
    return channel;
}

static ZrContext *render_context(void) {
    const ZGameRunArgs *session = x2_frame_session();
    return session ? session->render : 0;
}

static unsigned int get_u32(const unsigned char *p) {
    return p[0] | (unsigned int)p[1] << 8 | (unsigned int)p[2] << 16 | (unsigned int)p[3] << 24;
}

static void close_model(ModelSlot *slot) {
    /* A twin of a context that was destroyed went with it. */
    if (slot->model && slot->context == render_context())
        zr_model_close(slot->model);
    memset(slot, 0, sizeof(*slot));
}

static void close_set(SetSlot *slot) {
    if (slot->textures && slot->context == render_context())
        zr_texture_set_close(slot->textures);
    memset(slot, 0, sizeof(*slot));
}

ZrModel *x2_model_twin(const void *model) {
    const unsigned char *bytes = model;
    ZrContext *context = render_context();
    ZfsSystem *files = x2_files_system();
    unsigned char header[KEY_BYTES], key[KEY_BYTES];
    ModelSlot *slot = 0, *free_slot = 0, *oldest_slot = 0;
    int i;

    if (!bytes || !context || !files || memcmp(bytes, "pxy", 4) != 0)
        return 0;
    zfs_content_key(bytes + 0x10, 0x70, header);
    for (i = 0; i < MODEL_SLOTS; i++) {
        if (models[i].address == model) {
            slot = &models[i];
            break;
        }
        if (!models[i].address || models[i].context != context) {
            if (!free_slot)
                free_slot = &models[i];
        } else if (!oldest_slot || models[i].last_used < oldest_slot->last_used) {
            oldest_slot = &models[i];
        }
    }
    if (slot && memcmp(slot->header, header, KEY_BYTES) == 0 && slot->context == context) {
        slot->last_used = ++use_clock;
        return slot->model;
    }
    if (slot) {
        close_model(slot);
    } else if (free_slot) {
        if (free_slot->address)
            close_model(free_slot);
        slot = free_slot;
    } else if (oldest_slot) {
        close_model(oldest_slot);
        slot = oldest_slot;
    }
    if (!slot) {
        zlog_write(log_channel(), ZLOG_ERROR, "no room for the twin of another model");
        return 0;
    }
    {
        /* The key of a model: its header from +0x10 to +0x80 and its mesh data, the parts the
         * game leaves alone (games/x2/convert/x2_model_twin.h). */
        unsigned char parts[2 * KEY_BYTES];
        size_t begin = get_u32(bytes + 0x4c), end = get_u32(bytes + 0x3c);

        memset(parts, 0, sizeof(parts));
        zfs_content_key(bytes + 0x10, 0x70, parts);
        if (begin <= end && end <= get_u32(bytes + MODEL_SIZE_OFFSET))
            zfs_content_key(bytes + begin, end - begin, parts + KEY_BYTES);
        zfs_content_key(parts, sizeof(parts), key);
    }
    slot->address = model;
    memcpy(slot->header, header, KEY_BYTES);
    slot->context = context;
    slot->last_used = ++use_clock;
    slot->model = zr_model_open(context, files, key);
    if (!slot->model)
        zlog_write(log_channel(), ZLOG_ERROR, "the render pack has no twin of the model '%.32s'",
                   (const char *)bytes + 0x10);
    return slot->model;
}

ZrTextureSet *x2_texture_set_twin(const void *textures, unsigned int set) {
    const unsigned char *bytes = textures;
    ZrContext *context = render_context();
    ZfsSystem *files = x2_files_system();
    unsigned char header[KEY_BYTES], seed[KEY_BYTES + 4], key[KEY_BYTES];
    SetSlot *slot = 0, *free_slot = 0, *oldest_slot = 0;
    int i;

    if (!bytes || !context || !files || memcmp(bytes, "txy", 4) != 0 || set >= TEXTURE_SET_SLOTS ||
        set >= get_u32(bytes + 4))
        return 0;
    zfs_content_key(bytes, TEXTURE_HEADER_BYTES, header);
    for (i = 0; i < SET_SLOTS; i++) {
        if (sets[i].address == textures && sets[i].set == set) {
            slot = &sets[i];
            break;
        }
        if (!sets[i].address || sets[i].context != context) {
            if (!free_slot)
                free_slot = &sets[i];
        } else if (!oldest_slot || sets[i].last_used < oldest_slot->last_used) {
            oldest_slot = &sets[i];
        }
    }
    if (slot && memcmp(slot->header, header, KEY_BYTES) == 0 && slot->context == context) {
        slot->last_used = ++use_clock;
        return slot->textures;
    }
    if (slot) {
        close_set(slot);
    } else if (free_slot) {
        if (free_slot->address)
            close_set(free_slot);
        slot = free_slot;
    } else if (oldest_slot) {
        close_set(oldest_slot);
        slot = oldest_slot;
    }
    if (!slot) {
        zlog_write(log_channel(), ZLOG_ERROR, "no room for the twin of another texture set");
        return 0;
    }
    /* The key of a set: the file's content key, then the set's index as four bytes. */
    zfs_content_key(bytes, get_u32(bytes + TEXTURE_SIZE_OFFSET), seed);
    seed[KEY_BYTES] = (unsigned char)set;
    seed[KEY_BYTES + 1] = (unsigned char)(set >> 8);
    seed[KEY_BYTES + 2] = (unsigned char)(set >> 16);
    seed[KEY_BYTES + 3] = (unsigned char)(set >> 24);
    zfs_content_key(seed, sizeof(seed), key);
    slot->address = textures;
    slot->set = set;
    memcpy(slot->header, header, KEY_BYTES);
    slot->context = context;
    slot->last_used = ++use_clock;
    slot->textures = zr_texture_set_open(context, files, key);
    /* The images are replaced by the game path of the texture file the game read and the set's
     * index in it, the name of the twin's path entry (<path>#<set>). */
    if (slot->textures && zr_context_images_named(context)) {
        char path[ZGS_LOADED_PATH_BYTES], name[ZGS_LOADED_PATH_BYTES + 16];

        /* A texture file of its own is named by its bytes, wherever the game moved them; one inside
         * another file by the file the game read. */
        if (zfs_path_of_content(files, seed, path, sizeof(path)) ||
            zgs_loaded_path(files, textures, get_u32(bytes + TEXTURE_SIZE_OFFSET), path, sizeof(path)) == 0) {
            snprintf(name, sizeof(name), "%s#%u", path, set);
            zr_texture_set_set_path(slot->textures, name);
        }
    }
    if (!slot->textures)
        zlog_write(log_channel(), ZLOG_ERROR, "the render pack has no twin of set %u of a texture file", set);
    return slot->textures;
}

void x2_models_release_range(const void *start, size_t size) {
    const unsigned char *low = start;
    int i;

    if (!start)
        return;
    for (i = 0; i < MODEL_SLOTS; i++) {
        const unsigned char *address = models[i].address;
        if (address && address >= low && (size_t)(address - low) < size)
            close_model(&models[i]);
    }
    for (i = 0; i < SET_SLOTS; i++) {
        const unsigned char *address = sets[i].address;
        if (address && address >= low && (size_t)(address - low) < size)
            close_set(&sets[i]);
    }
}

void x2_models_release_all(void) {
    int i;

    for (i = 0; i < MODEL_SLOTS; i++)
        if (models[i].address)
            close_model(&models[i]);
    for (i = 0; i < SET_SLOTS; i++)
        if (sets[i].address)
            close_set(&sets[i]);
}
