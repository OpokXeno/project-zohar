/* The game's saves on the console's memory cards (x3_save_card.h). */
#include "x3_save_card.h"

#include "x3_saves.h"
#include "main/mcSaveImage.h"
#include "zohar/zfs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The save image's fields the check reads (main/mcSaveImage.h, SaveImage). */
#define IMAGE_MARK 0x00
#define IMAGE_CHECKSUM 0x08

/* mnu\us\icon.bin: a table of 16 file offsets, then icon.sys at 0x40 (McCreateFileTable). */
#define CARD_DATA_OFFSETS 16
#define CARD_DATA_ICON_SYS 0x40
#define ICON_SYS_SIZE 0x3C4
#define ICON_SYS_TITLE 0xC0 /* the SJIS title, two bytes a character */
#define TITLE_NUMBER_CHAR 14
#define FOLDER_TOTAL_BYTES 0x42400
#define CARD_DATA_BUFFER 0x42000 /* the save screen's buffer for the file */

static uint64_t get_u64(const uint8_t *p) {
    uint64_t value = 0;
    for (int i = 7; i >= 0; i--)
        value = (value << 8) | p[i];
    return value;
}

static uint32_t get_u32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int64_t x3_save_card_checksum(const void *image) {
    const uint8_t *bytes = (const uint8_t *)image;
    uint64_t sum = 0;

    /* The complement of the sum of every byte's complement weighted by its position from 1, with the stored
     * checksum counted as 1 (main/mcSaveImage.c, xglMcImageChecksum). */
    for (uint32_t i = 0; i < X3_SAVE_IMAGE_SIZE; i++) {
        uint8_t value = bytes[i];

        if (i >= IMAGE_CHECKSUM && i < IMAGE_CHECKSUM + 8)
            value = (i == IMAGE_CHECKSUM) ? 1 : 0;
        sum += (uint64_t)(uint8_t)~value * (i + 1);
    }
    return (int64_t)~sum;
}

int x3_save_card_block_check(const void *image, size_t size) {
    const uint8_t *bytes = (const uint8_t *)image;

    if (!image || size != X3_SAVE_IMAGE_SIZE || get_u64(bytes + IMAGE_MARK) != 1)
        return Z_ERROR_FORMAT;
    if (get_u64(bytes + IMAGE_CHECKSUM) != (uint64_t)x3_save_card_checksum(image))
        return Z_ERROR_CORRUPT;
    return Z_OK;
}

/* The number of the save in the title of icon.sys (xglMcSetIconTitle): two full-width digits. The leader's name and
 * level that the save screen adds after it are not known here and stay as the template has them. */
static void set_entry_number(uint8_t *object, int value) {
    uint8_t *title = object + CARD_DATA_ICON_SYS + ICON_SYS_TITLE;

    if (value <= 0)
        return;
    title[(TITLE_NUMBER_CHAR + 1) * 2 + 1] = (uint8_t)(value % 10 + 0x4F);
    title[TITLE_NUMBER_CHAR * 2 + 1] = (uint8_t)(value / 10 % 10 + 0x4F);
}

int x3_save_card_folder_files(const uint8_t *card_data, size_t card_size, int slot, const uint8_t *image,
                              uint32_t size, ZsvCardFile *files, int max, int *count) {
    static uint8_t buffer[CARD_DATA_BUFFER];
    static const char *const names[3] = {"system.ico", "copy.ico", "delete.ico"};
    uint32_t offsets[CARD_DATA_OFFSETS], base, created = 0;
    int n = 0;

    if (!card_data || card_size < CARD_DATA_ICON_SYS + ICON_SYS_SIZE || card_size > sizeof(buffer) || !image ||
        size != X3_SAVE_IMAGE_SIZE || max < 6)
        return Z_ERROR_INVALID_ARGUMENT;
    /* The save screen reads the file into a buffer of its own; what the file does not fill is zero. */
    memset(buffer, 0, sizeof(buffer));
    memcpy(buffer, card_data, card_size);
    /* The save screen writes the number into the buffer before the create request (the save screen shows the
     * file index plus one). */
    set_entry_number(buffer, slot + 1);
    for (int i = 0; i < CARD_DATA_OFFSETS; i++)
        offsets[i] = get_u32(buffer + i * 4);
    base = (offsets[0] + 0x3F) & ~0x3Fu;
    memset(files, 0, sizeof(*files) * (size_t)max);
    /* The create request: the icon files of the offset table, then the dummy file that fills the
     * folder. A table that ends after system.ico has neither the other two nor the dummy. */
    for (int k = 1; k <= 3; k++) {
        uint32_t start = (offsets[k] + 0x3F) & ~0x3Fu;
        uint32_t length = offsets[k + 1] - start;
        if (offsets[k + 1] < start || (size_t)base + start + length > sizeof(buffer))
            return Z_ERROR_FORMAT;
        snprintf(files[n].name, sizeof(files[n].name), "%s", names[k - 1]);
        files[n].size = length;
        files[n].data = buffer + base + start;
        n++;
        created += (length + 0x3FF) & ~0x3FFu;
        if (k == 1 && offsets[3] == 0)
            break;
    }
    if (offsets[3] != 0) {
        uint32_t dummy = FOLDER_TOTAL_BYTES - created;
        if (created > FOLDER_TOTAL_BYTES || dummy > sizeof(buffer))
            return Z_ERROR_FORMAT;
        snprintf(files[n].name, sizeof(files[n].name), "dummy.bin");
        files[n].size = dummy;
        files[n].data = buffer;
        n++;
    }
    /* The save request: the image, then icon.sys with the number. */
    files[n].size = size;
    files[n].data = image;
    n++;
    snprintf(files[n].name, sizeof(files[n].name), "icon.sys");
    files[n].size = ICON_SYS_SIZE;
    files[n].data = buffer + CARD_DATA_ICON_SYS;
    n++;
    *count = n;
    return Z_OK;
}

static int name_is_card_data(const char *key) {
    static const char tail[] = "icon.bin";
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
    return length == sizeof(tail) - 1 || key[length - sizeof(tail)] == '\\' || key[length - sizeof(tail)] == '/';
}

static int transfer_folder_files(const char *main_pack, int slot, const uint8_t *block, uint32_t size,
                                 ZsvCardFile *files, int max, int *count) {
    int error = 0, result;
    ZpkPack *pack = zpk_open(main_pack, &error);
    ZpkEntryInfo info;
    int64_t index;
    uint8_t *data;

    if (!pack)
        return error ? error : Z_ERROR_NOT_FOUND;
    index = zpk_find(pack, "mnu\\us\\icon.bin", 0);
    if (index < 0) {
        for (uint64_t i = 0, n = zpk_entry_count(pack); i < n && index < 0; i++) {
            if (zpk_entry_info(pack, i, &info) == Z_OK && name_is_card_data(info.key))
                index = (int64_t)i;
        }
    }
    if (index < 0 || zpk_entry_info(pack, (uint64_t)index, &info) != Z_OK || info.size > CARD_DATA_BUFFER) {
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
        result = x3_save_card_folder_files(data, (size_t)info.size, slot, block, size, files, max, count);
    free(data);
    zpk_close(pack);
    return result;
}

const ZsvTransfer x3_save_transfer = {"BASLUS-21389Xeno3",     X3_SAVE_CARD_FIRST,       X3_SAVE_CARD_COUNT,
                                      x3_save_card_block_check, x3_saves_store_open, transfer_folder_files};
