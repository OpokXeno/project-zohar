/* The models of the shooting game and their twins. See x1_xrg_models.h. */
#include "x1_xrg_models.h"
#include "x1_nml.h"
#include "engine/zgs_loaded.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* The layout of a link container (src/ov12/rg_linkdata.c): the name table's offset at +4,
 * the offset table's offset at +8, the number of entries at +0x14, names of 0x20 bytes. */
#define LINK_NAME_TABLE 0x04
#define LINK_OFFSET_TABLE 0x08
#define LINK_ENTRY_COUNT 0x14
#define LINK_NAME_SIZE 0x20
/* No container of the game has more entries (souko.rbg has 18). */
#define LINK_ENTRY_LIMIT 256

#define PATH_SIZE 128
/* The containers read at the same time: a stage, the shot models and the selection floor. */
#define CONTAINER_SLOTS 16

typedef struct Container {
    const unsigned char *data; /* null: free slot */
    char path[PATH_SIZE];
    int entries; /* model and set entries registered */
} Container;

static Container sContainers[CONTAINER_SLOTS];

/* The files registered by their own bytes (.lex and .xtx), for x1_xrg_models_range_freed. */
#define FILE_SLOTS 256
static const void *sFiles[FILE_SLOTS];

static void remember_file(const void *data) {
    int free_slot = -1;
    int i;

    for (i = 0; i < FILE_SLOTS; i++) {
        if (sFiles[i] == data)
            return;
        if (!sFiles[i] && free_slot < 0)
            free_slot = i;
    }
    if (free_slot >= 0)
        sFiles[free_slot] = data;
}

static void forget_file(const void *data) {
    int i;

    for (i = 0; i < FILE_SLOTS; i++)
        if (sFiles[i] == data)
            sFiles[i] = NULL;
}

static uint32_t read_u32(const unsigned char *bytes) {
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static int has_suffix(const char *text, const char *suffix) {
    size_t length = strlen(text);
    size_t suffix_length = strlen(suffix);
    size_t i;

    if (length < suffix_length)
        return 0;
    for (i = 0; i < suffix_length; i++) {
        char c = text[length - suffix_length + i];

        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
        if (c != suffix[i])
            return 0;
    }
    return 1;
}

/* Entry index of a container: its name (terminated in name) and its bytes. Null when the
 * tables say something the file cannot hold. */
static const unsigned char *container_entry(const unsigned char *data, unsigned index, char name[LINK_NAME_SIZE + 1]) {
    uint32_t names = read_u32(data + LINK_NAME_TABLE);
    uint32_t offsets = read_u32(data + LINK_OFFSET_TABLE);

    memcpy(name, data + names + (size_t)index * LINK_NAME_SIZE, LINK_NAME_SIZE);
    name[LINK_NAME_SIZE] = 0;
    return data + read_u32(data + offsets + (size_t)index * 4);
}

static unsigned container_count(const unsigned char *data) {
    uint32_t count = read_u32(data + LINK_ENTRY_COUNT);

    return count > LINK_ENTRY_LIMIT ? 0 : count;
}

/* Registers the model and set entries of the container at data under path. */
static int register_entries(const char *path, const unsigned char *data) {
    unsigned count = container_count(data);
    unsigned i;
    int registered = 0;

    for (i = 0; i < count; i++) {
        char name[LINK_NAME_SIZE + 1];
        const unsigned char *entry = container_entry(data, i, name);

        if (has_suffix(name, ".lex") || has_suffix(name, ".xtx")) {
            x1_nml_twin_register_member(path, (int)i, name, entry);
            registered++;
        }
    }
    return registered;
}

static Container *find_container(const void *data) {
    int i;

    for (i = 0; i < CONTAINER_SLOTS; i++)
        if (sContainers[i].data && sContainers[i].data == data)
            return &sContainers[i];
    return NULL;
}

static void add_container(const char *path, const unsigned char *data) {
    Container *slot = find_container(data);
    int i;

    for (i = 0; !slot && i < CONTAINER_SLOTS; i++)
        if (!sContainers[i].data)
            slot = &sContainers[i];
    if (!slot)
        return;
    slot->data = data;
    snprintf(slot->path, sizeof(slot->path), "%s", path);
    slot->entries = register_entries(path, data);
}

void x1_xrg_models_file_read(const char *path, const void *data) {
    if (!path || !data)
        return;
    if (has_suffix(path, ".lex") || has_suffix(path, ".xtx")) {
        x1_nml_twin_register_file(path, data);
        remember_file(data);
    } else if (has_suffix(path, ".rbg"))
        add_container(path, data);
}

void x1_xrg_models_file_copied(const void *from, const void *to) {
    Container *container;
    char path[PATH_SIZE];

    if (!from || !to)
        return;
    zgs_loaded_note_copy(from, to);
    container = find_container(from);
    if (container) {
        snprintf(path, sizeof(path), "%s", container->path);
        add_container(path, to);
        return;
    }
    x1_nml_twin_register_copy(from, to);
    if (x1_nml_twin_get(to))
        remember_file(to);
}

void x1_xrg_models_file_freed(const void *data) {
    Container *container;

    if (!data)
        return;
    container = find_container(data);
    if (container) {
        unsigned count = container_count(container->data);
        unsigned i;

        for (i = 0; i < count; i++) {
            char name[LINK_NAME_SIZE + 1];

            x1_nml_twin_release_data(container_entry(container->data, i, name));
        }
        container->data = NULL;
        container->entries = 0;
    }
    forget_file(data);
    x1_nml_twin_release_data(data);
}

void x1_xrg_models_files_read(const char *paths, int path_stride, void *const *buffers, int count) {
    int i;

    if (!paths || !buffers || path_stride <= 0)
        return;
    for (i = 0; i < count; i++)
        x1_xrg_models_file_read(paths + (size_t)i * (size_t)path_stride, buffers[i]);
}

void x1_xrg_models_range_freed(const void *base, unsigned long size) {
    const unsigned char *from = base;
    int i;

    if (!base)
        return;
    for (i = 0; i < CONTAINER_SLOTS; i++) {
        const unsigned char *data = sContainers[i].data;

        if (data && data >= from && (unsigned long)(data - from) < size)
            x1_xrg_models_file_freed(data);
    }
    for (i = 0; i < FILE_SLOTS; i++) {
        const unsigned char *data = sFiles[i];

        if (data && data >= from && (unsigned long)(data - from) < size)
            x1_xrg_models_file_freed(data);
    }
}

int x1_xrg_models_entry_count(void) {
    int total = 0;
    int i;

    for (i = 0; i < CONTAINER_SLOTS; i++)
        if (sContainers[i].data)
            total += sContainers[i].entries;
    return total;
}
