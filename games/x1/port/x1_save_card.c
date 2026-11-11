/* Saves of the original game on memory cards and the port's save slots (x1_save_card.h). */
#include "x1_save_card.h"

#include "main/save_block.h"
#include "zohar/zfs.h"
#include "zohar/zp.h"
#include "zohar/zsv_card.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The folder of every save starts with this text, the two digits of the slot follow
 * (main/xgl_mc.c, base_0_00491770). */
static const char kFolderPrefix[] = "BASLUS-20469Xeno";
#define FOLDER_PREFIX_LENGTH (sizeof(kFolderPrefix) - 1)

static const char kIconSysName[] = "icon.sys";

/* The save screen accepts a block of this version only (main/file.c, FILE_SAVE_VERSION). */
#define SAVE_VERSION 3

/* carddata.new: a header of 0x40 bytes, icon.sys at 0x40, the icon at 0x40 + start; end counts
 * from 0x40 too and includes 40 bytes after the icon that the game does not write. */
#define TEMPLATE_HEADER 0x40
#define TEMPLATE_TAIL 40
/* "PS2D", the first word of icon.sys, as a number so that it is no string of the program. */
#define ICON_SYS_MAGIC 0x44325350u
/* The two bytes of the title that the game changes: the second bytes of the two full-width
 * digits at the end of the title (main/xgl_mc.c, xglMcWriteMapName). */
#define TITLE_TENS 227
#define TITLE_ONES 229

static uint32_t get_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t get_u64(const uint8_t *p) {
    return (uint64_t)get_u32(p) | ((uint64_t)get_u32(p + 4) << 32);
}

const char *x1_save_card_icon_name(void) {
    /* The icon's name carries the game's title, which may not be a string of the program
     * (main/xgl_mc.c builds it the same way). Each letter is stored one step up. */
    static const volatile char shifted[] = {'y', 'f', 'o', 'p', 't', 'b', 'h', 'b', 0};
    static char name[16];

    if (name[0] == 0) {
        char stem[sizeof(shifted)];
        int i;

        for (i = 0; shifted[i]; i++)
            stem[i] = (char)(shifted[i] - 1);
        stem[i] = 0;
        snprintf(name, sizeof(name), "%s.ico", stem);
    }
    return name;
}

int x1_save_card_slot_of(const char *folder_name) {
    const char *digits;
    int slot;

    if (!folder_name || strncmp(folder_name, kFolderPrefix, FOLDER_PREFIX_LENGTH) != 0)
        return -1;
    digits = folder_name + FOLDER_PREFIX_LENGTH;
    if (digits[0] < '0' || digits[0] > '9' || digits[1] < '0' || digits[1] > '9' || digits[2] != 0)
        return -1;
    slot = (digits[0] - '0') * 10 + (digits[1] - '0');
    return slot < X1_SAVE_CARD_SLOTS ? slot : -1;
}

void x1_save_card_folder_name(int slot, char *name) {
    memcpy(name, kFolderPrefix, FOLDER_PREFIX_LENGTH);
    name[FOLDER_PREFIX_LENGTH] = (char)('0' + (slot / 10) % 10);
    name[FOLDER_PREFIX_LENGTH + 1] = (char)('0' + slot % 10);
    name[FOLDER_PREFIX_LENGTH + 2] = 0;
}

int64_t x1_save_card_checksum(const void *block) {
    const uint8_t *bytes = (const uint8_t *)block;
    uint64_t sum = 0;
    uint32_t i;

    /* Every byte weighted by its offset, plus 0x7CA per byte, with the stored checksum counted
     * as zero. The sum wraps as the game's 64-bit sum does. */
    for (i = 0; i < MC_SAVE_DATA_SIZE; i++) {
        uint32_t value = (i >= X1_SAVE_CHECKSUM && i < X1_SAVE_CHECKSUM + 8) ? 0 : bytes[i];
        sum += (uint64_t)value * i + 0x7CA;
    }
    return (int64_t)sum;
}

int x1_save_card_block_check(const void *block, size_t size) {
    const uint8_t *bytes = (const uint8_t *)block;

    if (!block || size != MC_SAVE_DATA_SIZE)
        return Z_ERROR_FORMAT;
    if (get_u64(bytes + X1_SAVE_VERSION) != SAVE_VERSION)
        return Z_ERROR_FORMAT;
    if (get_u64(bytes + X1_SAVE_CHECKSUM) != (uint64_t)x1_save_card_checksum(block))
        return Z_ERROR_CORRUPT;
    return Z_OK;
}

int x1_save_icons_from_template(const void *data, size_t size, X1SaveIcons *out) {
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t start, end;

    if (!data || !out || size < TEMPLATE_HEADER + X1_SAVE_CARD_ICON_SYS_SIZE)
        return Z_ERROR_FORMAT;
    start = get_u32(bytes + 4);
    end = get_u32(bytes + 8);
    if (get_u32(bytes + TEMPLATE_HEADER) != ICON_SYS_MAGIC || start < X1_SAVE_CARD_ICON_SYS_SIZE ||
        end < start + TEMPLATE_TAIL + 1 || end - start - TEMPLATE_TAIL > X1_SAVE_CARD_ICON_MAX ||
        (size_t)end + TEMPLATE_HEADER > size)
        return Z_ERROR_FORMAT;
    memcpy(out->icon_sys, bytes + TEMPLATE_HEADER, X1_SAVE_CARD_ICON_SYS_SIZE);
    out->icon_size = end - start - TEMPLATE_TAIL;
    memcpy(out->icon, bytes + TEMPLATE_HEADER + start, out->icon_size);
    return Z_OK;
}

static int name_is_template(const char *key) {
    static const char tail[] = "carddata.new";
    size_t length = strlen(key), i;

    if (length < sizeof(tail) - 1)
        return 0;
    for (i = 0; i < sizeof(tail) - 1; i++) {
        char c = key[length - (sizeof(tail) - 1) + i];
        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
        if (c != tail[i])
            return 0;
    }
    /* The file itself, not one of the files of the folder data\carddata. */
    return length == sizeof(tail) - 1 || key[length - sizeof(tail)] == '\\' || key[length - sizeof(tail)] == '/';
}

int x1_save_icons_load(const char *pack_path, X1SaveIcons *out) {
    int error = 0;
    ZpkPack *pack = zpk_open(pack_path, &error);
    int64_t index;
    ZpkEntryInfo info;
    uint8_t *data;
    int result;

    if (!pack)
        return error ? error : Z_ERROR_NOT_FOUND;
    index = zpk_find(pack, "data\\carddata.new", 0);
    if (index < 0) {
        uint64_t i, count = zpk_entry_count(pack);

        for (i = 0; i < count && index < 0; i++) {
            if (zpk_entry_info(pack, i, &info) == Z_OK && name_is_template(info.key))
                index = (int64_t)i;
        }
    }
    if (index < 0 || zpk_entry_info(pack, (uint64_t)index, &info) != Z_OK || info.size > (1u << 20)) {
        zpk_close(pack);
        return Z_ERROR_NOT_FOUND;
    }
    data = (uint8_t *)malloc((size_t)info.size);
    if (!data) {
        zpk_close(pack);
        return Z_ERROR_OUT_OF_MEMORY;
    }
    result = zpk_read(pack, (uint64_t)index, 0, data, (size_t)info.size);
    if (result == Z_OK)
        result = x1_save_icons_from_template(data, (size_t)info.size, out);
    free(data);
    zpk_close(pack);
    return result;
}

ZsvStore *x1_save_card_store_open(void) {
    char folder[1024];
    size_t length;

    /* The same folder and identity as the game's own store (x1_saves.c). */
    if (zp_path(ZP_PATH_USER_DATA, folder, sizeof(folder)) != Z_OK)
        return 0;
    length = strlen(folder);
    if (length + sizeof("x1/saves") > sizeof(folder))
        return 0;
    memcpy(folder + length, "x1/saves", sizeof("x1/saves"));
    return zsv_store_open(folder, "x1", "SLUS-20469", X1_SAVE_CARD_SLOTS);
}

int x1_save_card_import(ZsvStore *store, const char *source, int overwrite, X1SaveImportReport *report) {
    ZsvCardReadInfo info;
    ZsvCard *card;
    int error = Z_OK;
    int i;

    memset(report, 0, sizeof(*report));
    if (!store || !source)
        return Z_ERROR_INVALID_ARGUMENT;
    card = zsv_card_read(source, &info, &error);
    report->format = info.format;
    report->pages_corrected = info.pages_corrected;
    report->pages_unreadable = info.pages_unreadable;
    report->checksum = info.checksum;
    snprintf(report->message, sizeof(report->message), "%s", info.message);
    if (!card)
        return error;
    for (i = 0; i < zsv_card_folder_count(card); i++) {
        const ZsvCardFolder *folder = zsv_card_folder(card, i);
        const ZsvCardFile *data;
        X1SaveImportEntry *entry;
        ZsvSlotInfo slot_info;
        int slot = x1_save_card_slot_of(folder->name);

        if (slot < 0 || report->entry_count >= X1_SAVE_CARD_SLOTS) {
            report->folders_other++;
            continue;
        }
        entry = &report->entries[report->entry_count++];
        snprintf(entry->folder, sizeof(entry->folder), "%s", folder->name);
        entry->slot = slot;
        /* The block is the file named like its folder. */
        data = zsv_card_folder_file(folder, folder->name);
        if (!data) {
            entry->result = Z_ERROR_FORMAT;
            continue;
        }
        if (data->damaged) {
            entry->result = Z_ERROR_CORRUPT;
            continue;
        }
        entry->result = x1_save_card_block_check(data->data, data->size);
        if (entry->result != Z_OK)
            continue;
        if (!overwrite && zsv_slot_info(store, slot, &slot_info) == Z_OK && slot_info.state == ZSV_SLOT_VALID) {
            entry->result = Z_ERROR_BUSY;
            continue;
        }
        entry->result = zsv_slot_write(store, slot, data->data, data->size) == Z_OK ? Z_OK : Z_ERROR_IO;
        if (entry->result == Z_OK)
            report->imported++;
    }
    zsv_card_free(card);
    return Z_OK;
}

int x1_save_card_export(ZsvStore *store, int slot, const char *target, int format, const X1SaveIcons *icons) {
    static uint8_t block[MC_SAVE_DATA_SIZE];
    static uint8_t icon_sys[X1_SAVE_CARD_ICON_SYS_SIZE];
    ZsvSlotInfo slot_info;
    ZsvCardFile files[3];
    ZsvCardFolder folder;
    ZsvCardTime when;
    int result;
    int number;

    if (!store || !target || !icons || slot < 0 || slot >= X1_SAVE_CARD_SLOTS || icons->icon_size == 0 ||
        icons->icon_size > X1_SAVE_CARD_ICON_MAX)
        return Z_ERROR_INVALID_ARGUMENT;
    if (zsv_slot_info(store, slot, &slot_info) != Z_OK || slot_info.state == ZSV_SLOT_ABSENT)
        return Z_ERROR_NOT_FOUND;
    if (slot_info.state != ZSV_SLOT_VALID || slot_info.size != MC_SAVE_DATA_SIZE)
        return Z_ERROR_CORRUPT;
    result = zsv_slot_read(store, slot, block, sizeof(block));
    if (result != Z_OK)
        return result;
    result = x1_save_card_block_check(block, sizeof(block));
    if (result != Z_OK)
        return result;

    /* The title shows the slot number plus one, written as the game writes it. */
    memcpy(icon_sys, icons->icon_sys, sizeof(icon_sys));
    number = slot + 1;
    icon_sys[TITLE_ONES] = (uint8_t)(number % 10 + 'O');
    icon_sys[TITLE_TENS] = (uint8_t)(number / 10 % 10 + 'O');

    when = zsv_card_time_from_unix(slot_info.write_time);
    memset(files, 0, sizeof(files));
    memset(&folder, 0, sizeof(folder));
    x1_save_card_folder_name(slot, folder.name);
    folder.mode = ZSV_CARD_MODE_SAVE_FOLDER;
    folder.created = folder.modified = when;
    /* The files in the order the game creates them: the two icon files, then the block. */
    snprintf(files[0].name, sizeof(files[0].name), "%s", kIconSysName);
    files[0].size = sizeof(icon_sys);
    files[0].data = icon_sys;
    snprintf(files[1].name, sizeof(files[1].name), "%s", x1_save_card_icon_name());
    files[1].size = icons->icon_size;
    files[1].data = icons->icon;
    snprintf(files[2].name, sizeof(files[2].name), "%s", folder.name);
    files[2].size = sizeof(block);
    files[2].data = block;
    for (int i = 0; i < 3; i++) {
        files[i].mode = ZSV_CARD_MODE_SAVE_FILE;
        files[i].created = files[i].modified = when;
    }
    folder.file_count = 3;
    folder.files = files;
    if (format == X1_SAVE_CARD_PSU)
        return zsv_card_write_psu(target, &folder);
    if (format == X1_SAVE_CARD_IMAGE)
        return zsv_card_write_image(target, &folder);
    return Z_ERROR_INVALID_ARGUMENT;
}
