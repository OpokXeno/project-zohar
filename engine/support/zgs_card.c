/* The memory card that a game's card module sees (engine/zgs_card.h). */
#include "engine/zgs_card.h"

#include <stdlib.h>
#include <string.h>

#define CARD_FILE_MAX 4

/* What a path on the card names. */
#define CARD_PATH_OTHER 0
#define CARD_PATH_FOLDER 1    /* a save folder */
#define CARD_PATH_SAVE_DATA 2 /* the save block of a folder */
#define CARD_PATH_SIDE 3      /* one of the other files of a folder */
#define CARD_PATH_LISTING 4   /* a folder and "/*" */

#define CARD_SECONDS_PER_DAY 86400u
/* Seconds from 1970-01-01 to 2000-01-01, the start of the games' own clock. */
#define CARD_CLOCK_BASE_SECONDS 946684800u

typedef struct CardFile {
    unsigned char kind; /* CARD_PATH_, or 0 when the descriptor is free */
    unsigned char writable;
    short slot;
    const ZgsCardFamily *family;
} CardFile;

static const ZgsCardConfig *sConfig;
static CardFile sFiles[CARD_FILE_MAX];
static int sWaiting;
static int sResult;

/* Ends a card call: its result is what the next zgs_card_sync gives. */
static void card_finish(int result) {
    sResult = result;
    sWaiting = 1;
}

int zgs_card_sync(int *result) {
    if (!sWaiting)
        return -1;
    sWaiting = 0;
    *result = sResult;
    return 1;
}

void zgs_card_init(const ZgsCardConfig *config) {
    sConfig = config;
    memset(sFiles, 0, sizeof(sFiles));
    sWaiting = 0;
    sResult = 0;
}

/* Whether the port holds the card: the store of the game's own family is there. */
static int card_present(int port) {
    if (port != ZGS_CARD_PORT || sConfig == 0 || sConfig->family_count <= 0)
        return 0;
    return sConfig->families[0].store() != 0;
}

static int card_slot_valid(ZsvStore *store, int slot, ZsvSlotInfo *info) {
    ZsvSlotInfo local;

    if (info == 0)
        info = &local;
    return zsv_slot_info(store, slot, info) == Z_OK && info->state == ZSV_SLOT_VALID;
}

/* Writes the name of a slot's save folder, without the leading separator, and returns its length. */
static int card_folder_name(const ZgsCardFamily *family, int slot, char *name) {
    const char *source = family->base + 1;
    int length = 0;

    while (*source != 0 && length < 28)
        name[length++] = *source++;
    name[length++] = (char)('0' + (slot / 10) % 10);
    name[length++] = (char)('0' + slot % 10);
    name[length] = 0;
    return length;
}

/* Tells what a full path names: the family, the slot, and for a side file which one. The longest
 * base that fits wins, since one family's base can start another's. */
static int card_resolve(const char *path, const ZgsCardFamily **family_out, int *slot, int *side) {
    const ZgsCardFamily *family = 0;
    char folder[32];
    size_t best = 0;
    int number;
    const char *rest;
    int i;

    for (i = 0; sConfig != 0 && i < sConfig->family_count; i++) {
        const ZgsCardFamily *candidate = &sConfig->families[i];
        size_t length = strlen(candidate->base);

        if (length > best && strncmp(path, candidate->base, length) == 0 && path[length] >= '0' &&
            path[length] <= '9') {
            family = candidate;
            best = length;
        }
    }
    if (family == 0)
        return CARD_PATH_OTHER;
    rest = path + best;
    if (rest[0] < '0' || rest[0] > '9' || rest[1] < '0' || rest[1] > '9')
        return CARD_PATH_OTHER;
    number = (rest[0] - '0') * 10 + (rest[1] - '0');
    *family_out = family;
    *slot = number;
    rest += 2;
    if (rest[0] == 0)
        return CARD_PATH_FOLDER;
    if (rest[0] != '/')
        return CARD_PATH_OTHER;
    if (rest[1] == '*' && rest[2] == 0)
        return CARD_PATH_LISTING;
    card_folder_name(family, number, folder);
    if (strcmp(rest + 1, folder) == 0)
        return CARD_PATH_SAVE_DATA;
    for (i = 0; i < family->side_count; i++) {
        if (strcmp(rest, family->side[i].name) == 0) {
            if (side != 0)
                *side = i;
            return CARD_PATH_SIDE;
        }
    }
    return CARD_PATH_OTHER;
}

/* The store of a family when it holds the slot at all, else null. */
static ZsvStore *card_family_store(const ZgsCardFamily *family, int slot) {
    ZsvStore *store = family->store();

    if (store == 0 || slot < 0 || slot >= zsv_slot_count(store))
        return 0;
    return store;
}

/* Splits a time of the store, seconds since 1970, into the date and time of an entry. */
static void card_entry_time(ZgsCardEntry *entry, uint64_t seconds) {
    uint64_t days;
    uint64_t era;
    uint64_t year;
    unsigned int in_day;
    unsigned int day_of_era;
    unsigned int year_of_era;
    unsigned int day_of_year;
    unsigned int month_index;

    /* The games' clock starts in 2000 and cannot express an earlier time. */
    if (seconds < CARD_CLOCK_BASE_SECONDS)
        seconds = CARD_CLOCK_BASE_SECONDS;
    days = seconds / CARD_SECONDS_PER_DAY;
    in_day = (unsigned int)(seconds % CARD_SECONDS_PER_DAY);
    entry->hour = (unsigned char)(in_day / 3600);
    entry->minute = (unsigned char)(in_day / 60 % 60);
    entry->second = (unsigned char)(in_day % 60);

    /* Years are counted from March, in eras of 400 years, so that the leap day comes last. */
    days += 719468;
    era = days / 146097;
    day_of_era = (unsigned int)(days - era * 146097);
    year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
    day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
    month_index = (5 * day_of_year + 2) / 153;
    year = era * 400 + year_of_era;
    entry->day = (unsigned char)(day_of_year - (153 * month_index + 2) / 5 + 1);
    if (month_index < 10) {
        entry->month = (unsigned char)(month_index + 3);
    } else {
        entry->month = (unsigned char)(month_index - 9);
        year++;
    }
    entry->year = (unsigned short)year;
}

void zgs_card_get_info(int port, int *type, int *free_space, int *formatted) {
    int present = card_present(port);

    if (type != 0)
        *type = present ? ZGS_CARD_TYPE : 0;
    if (free_space != 0)
        *free_space = present ? sConfig->free_kilobytes : 0;
    if (formatted != 0)
        *formatted = present;
    card_finish(present ? 0 : ZGS_CARD_NO_CARD);
}

/* The folders of a family: one entry for each valid slot of its store. */
static int card_list_folders(const ZgsCardFamily *family, int max_entries, ZgsCardEntry *entries) {
    ZsvStore *store = family->store();
    ZsvSlotInfo info;
    int count = 0;
    int slot;

    if (store == 0)
        return 0;
    for (slot = 0; slot < zsv_slot_count(store) && slot < 100 && count < max_entries; slot++) {
        if (!card_slot_valid(store, slot, &info))
            continue;
        memset(&entries[count], 0, sizeof(entries[count]));
        card_folder_name(family, slot, entries[count].name);
        card_entry_time(&entries[count], info.write_time);
        entries[count].size = info.size;
        count++;
    }
    return count;
}

/* The files of one folder: the save block, then the side files. */
static int card_list_files(const ZgsCardFamily *family, int slot, int max_entries, ZgsCardEntry *entries) {
    ZsvStore *store = card_family_store(family, slot);
    ZsvSlotInfo info;
    int count = 0;
    int i;

    if (store == 0 || !card_slot_valid(store, slot, &info))
        return ZGS_CARD_NOT_FOUND;
    if (count < max_entries) {
        memset(&entries[count], 0, sizeof(entries[count]));
        card_folder_name(family, slot, entries[count].name);
        card_entry_time(&entries[count], info.write_time);
        entries[count].size = info.size;
        count++;
    }
    for (i = 0; i < family->side_count && count < max_entries; i++) {
        memset(&entries[count], 0, sizeof(entries[count]));
        strncpy(entries[count].name, family->side[i].name + 1, sizeof(entries[count].name) - 1);
        card_entry_time(&entries[count], info.write_time);
        entries[count].size = family->side[i].listed_size;
        count++;
    }
    return count;
}

void zgs_card_get_dir(int port, const char *pattern, int max_entries, ZgsCardEntry *entries) {
    const ZgsCardFamily *family = 0;
    int slot = 0;
    int i;

    if (!card_present(port)) {
        card_finish(ZGS_CARD_NO_CARD);
        return;
    }
    for (i = 0; i < sConfig->family_count; i++) {
        size_t length = strlen(sConfig->families[i].base);

        if (strncmp(pattern, sConfig->families[i].base, length) == 0 && pattern[length] == '*' &&
            pattern[length + 1] == 0) {
            card_finish(card_list_folders(&sConfig->families[i], max_entries, entries));
            return;
        }
    }
    if (card_resolve(pattern, &family, &slot, 0) == CARD_PATH_LISTING) {
        card_finish(card_list_files(family, slot, max_entries, entries));
        return;
    }
    card_finish(0);
}

void zgs_card_open(int port, const char *path, int mode) {
    const ZgsCardFamily *family = 0;
    ZsvStore *store;
    int slot = 0;
    int kind;
    int descriptor;

    if (!card_present(port)) {
        card_finish(ZGS_CARD_NO_CARD);
        return;
    }
    kind = card_resolve(path, &family, &slot, 0);
    store = family != 0 ? card_family_store(family, slot) : 0;
    if (store == 0 || (mode != ZGS_CARD_OPEN_READ && family->read_only))
        kind = CARD_PATH_OTHER;
    switch (kind) {
    case CARD_PATH_SAVE_DATA:
        if (mode == ZGS_CARD_OPEN_READ && !card_slot_valid(store, slot, 0)) {
            card_finish(ZGS_CARD_NOT_FOUND);
            return;
        }
        break;
    case CARD_PATH_SIDE:
        /* The side files were for the console's own browser. Writes are accepted and dropped, so
         * nothing is there to read. */
        if (mode == ZGS_CARD_OPEN_READ) {
            card_finish(ZGS_CARD_NOT_FOUND);
            return;
        }
        break;
    default:
        /* The stores hold save slots only. */
        card_finish(mode == ZGS_CARD_OPEN_READ ? ZGS_CARD_NOT_FOUND : ZGS_CARD_FAILED);
        return;
    }
    for (descriptor = 0; descriptor < CARD_FILE_MAX; descriptor++) {
        if (sFiles[descriptor].kind == 0) {
            sFiles[descriptor].kind = (unsigned char)kind;
            sFiles[descriptor].writable = mode != ZGS_CARD_OPEN_READ;
            sFiles[descriptor].slot = (short)slot;
            sFiles[descriptor].family = family;
            card_finish(descriptor);
            return;
        }
    }
    card_finish(ZGS_CARD_TOO_MANY_FILES);
}

static CardFile *card_file(int descriptor) {
    if (descriptor < 0 || descriptor >= CARD_FILE_MAX || sFiles[descriptor].kind == 0)
        return 0;
    return &sFiles[descriptor];
}

void zgs_card_close(int descriptor) {
    CardFile *file = card_file(descriptor);

    if (file == 0) {
        card_finish(ZGS_CARD_FAILED);
        return;
    }
    file->kind = 0;
    card_finish(0);
}

void zgs_card_read(int descriptor, void *buffer, int size) {
    CardFile *file = card_file(descriptor);
    ZsvStore *store = file != 0 ? card_family_store(file->family, file->slot) : 0;
    ZsvSlotInfo info;
    void *block;
    int read;

    if (file == 0 || store == 0 || file->kind != CARD_PATH_SAVE_DATA || file->writable || size < 0 ||
        !card_slot_valid(store, file->slot, &info)) {
        card_finish(ZGS_CARD_FAILED);
        return;
    }
    if ((unsigned int)size == info.size) {
        if (zsv_slot_read(store, file->slot, buffer, info.size) != Z_OK) {
            if (sConfig->read_failed != 0)
                sConfig->read_failed(file->slot, size);
            card_finish(ZGS_CARD_FAILED);
            return;
        }
        card_finish(size);
        return;
    }
    /* The store reads whole blocks. A request of another size gets the part that both hold. */
    block = malloc(info.size ? info.size : 1);
    if (block == 0 || zsv_slot_read(store, file->slot, block, info.size) != Z_OK) {
        if (block != 0 && sConfig->read_failed != 0)
            sConfig->read_failed(file->slot, size);
        free(block);
        card_finish(ZGS_CARD_FAILED);
        return;
    }
    read = (unsigned int)size < info.size ? size : (int)info.size;
    memcpy(buffer, block, (size_t)read);
    free(block);
    card_finish(read);
}

/* Writes a save block into its slot, with the sections the game gives for a block of its own family. */
static int card_write_block(const CardFile *file, ZsvStore *store, const void *buffer, int size) {
    ZsvSection sections[ZSV_SECTIONS_MAX];
    int count = 0;

    if (file->family == &sConfig->families[0] && sConfig->sections != 0)
        count = sConfig->sections(file->slot, buffer, (uint32_t)size, sections, ZSV_SECTIONS_MAX);
    if (count < 0 || count > ZSV_SECTIONS_MAX)
        count = 0;
    return zsv_slot_write_sections(store, file->slot, buffer, (uint32_t)size, sections, count);
}

void zgs_card_write(int descriptor, const void *buffer, int size) {
    CardFile *file = card_file(descriptor);
    ZsvStore *store = file != 0 ? card_family_store(file->family, file->slot) : 0;

    if (file == 0 || store == 0 || !file->writable || size < 0) {
        card_finish(ZGS_CARD_FAILED);
        return;
    }
    if (file->kind == CARD_PATH_SAVE_DATA && card_write_block(file, store, buffer, size) != Z_OK) {
        if (sConfig->write_failed != 0)
            sConfig->write_failed(file->slot, size);
        card_finish(ZGS_CARD_FAILED);
        return;
    }
    card_finish(size);
}

void zgs_card_mkdir(int port, const char *path) {
    const ZgsCardFamily *family = 0;
    ZsvStore *store;
    int slot = 0;

    if (!card_present(port)) {
        card_finish(ZGS_CARD_NO_CARD);
        return;
    }
    if (card_resolve(path, &family, &slot, 0) != CARD_PATH_FOLDER || family->read_only ||
        (store = card_family_store(family, slot)) == 0) {
        card_finish(ZGS_CARD_FAILED);
        return;
    }
    card_finish(card_slot_valid(store, slot, 0) ? ZGS_CARD_NOT_FOUND : 0);
}

void zgs_card_delete(int port, const char *path) {
    const ZgsCardFamily *family = 0;
    ZsvStore *store;
    int slot = 0;
    int kind;

    if (!card_present(port)) {
        card_finish(ZGS_CARD_NO_CARD);
        return;
    }
    kind = card_resolve(path, &family, &slot, 0);
    store = family != 0 ? card_family_store(family, slot) : 0;
    if (store == 0 || family->read_only)
        kind = CARD_PATH_OTHER;
    switch (kind) {
    case CARD_PATH_SAVE_DATA:
        switch (zsv_slot_delete(store, slot)) {
        case Z_OK: card_finish(0); break;
        case Z_ERROR_NOT_FOUND: card_finish(ZGS_CARD_NOT_FOUND); break;
        default: card_finish(ZGS_CARD_FAILED); break;
        }
        break;
    case CARD_PATH_SIDE: card_finish(0); break;
    default: card_finish(ZGS_CARD_NOT_FOUND); break;
    }
}

void zgs_card_format(int port) {
    card_finish(card_present(port) ? 0 : ZGS_CARD_NO_CARD);
}

void zgs_card_unformat(int port) {
    card_finish(card_present(port) ? 0 : ZGS_CARD_NO_CARD);
}
