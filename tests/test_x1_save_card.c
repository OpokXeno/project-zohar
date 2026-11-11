/* The first game's saves on the console's memory cards (x1_save_card.h), on a synthetic save
 * block and a synthetic icon template that the test builds itself:
 *   - the folder names of the slots and the block check of the save screen (size, version 3,
 *     the checksum of docs/formats/x1-save-block.md)
 *   - slot to .psu to slot and slot to card image to slot, the block identical, the folder's
 *     files and the slot number in the icon title as the game writes them
 *   - an import that would replace a save only with overwrite, a folder of another game left
 *     alone, and a block with a wrong checksum refused
 *   - a .max file made by the test's LZARI encoder from an exported save: the same block in the
 *     slot as from the .psu, and a .max with a wrong CRC that still imports with a note
 * No game data is used. */
#include "lzari_encode.h"
#include "x1_save_card.h"
#include "ztest.h"
#include "zohar/zsv.h"
#include "zohar/zsv_card.h"

#include <stdio.h>
#include <string.h>

#define BLOCK_SIZE 0x163B0
#define ICON_SIZE 71320

static unsigned char block[BLOCK_SIZE];
static unsigned char loaded[BLOCK_SIZE];
static unsigned char template_data[0x40 + 0x400 + ICON_SIZE + 40];
static X1SaveIcons icons;
static X1SaveImportReport report;
static char work[512];

static unsigned int seed = 7;
static unsigned char next_byte(void) {
    seed = seed * 1103515245u + 12345u;
    return (unsigned char)(seed >> 16);
}

static void put_u32(unsigned char *p, unsigned int v) {
    int i;
    for (i = 0; i < 4; i++)
        p[i] = (unsigned char)(v >> (8 * i));
}

static void put_u64(unsigned char *p, unsigned long long v) {
    put_u32(p, (unsigned int)v);
    put_u32(p + 4, (unsigned int)(v >> 32));
}

/* The checksum as docs/formats/x1-save-block.md gives it. */
static long long checksum_formula(const unsigned char *bytes) {
    unsigned long long sum = 0;
    int i;
    for (i = 0; i < BLOCK_SIZE; i++) {
        int value = (i >= 8 && i < 16) ? 0 : bytes[i];
        sum += (unsigned long long)value * (unsigned long long)i + 0x7CA;
    }
    return (long long)sum;
}

/* A block that passes the save screen's check. */
static void make_block(void) {
    int i;
    for (i = 0; i < BLOCK_SIZE; i++)
        block[i] = next_byte();
    put_u64(block, 3);
    put_u64(block + 8, (unsigned long long)checksum_formula(block));
}

/* A template in the layout of data\carddata.new: the header, icon.sys at 0x40 with its title
 * ending in two full-width zeros, the icon at 0x440 and 40 bytes after it. */
static void make_template(void) {
    unsigned char *icon_sys = template_data + 0x40;
    size_t i;
    for (i = 0; i < sizeof(template_data); i++)
        template_data[i] = next_byte();
    memset(template_data, 0, 0x40);
    put_u32(template_data, 8);
    put_u32(template_data + 4, 0x400);
    put_u32(template_data + 8, 0x400 + ICON_SIZE + 40);
    icon_sys[0] = 'P';
    icon_sys[1] = 'S';
    icon_sys[2] = '2';
    icon_sys[3] = 'D';
    icon_sys[226] = 0x82;
    icon_sys[227] = 0x4F;
    icon_sys[228] = 0x82;
    icon_sys[229] = 0x4F;
}

static void path(char *out, size_t size, const char *name) {
    snprintf(out, size, "%s/%s", work, name);
}

static void check_folder(const ZsvCardFolder *folder, int slot) {
    char name[32];
    const ZsvCardFile *f;

    x1_save_card_folder_name(slot, name);
    ZTEST_CHECK(folder && strcmp(folder->name, name) == 0 && folder->file_count == 3);
    if (!folder)
        return;
    ZTEST_CHECK_STR(folder->files[0].name, "icon.sys");
    ZTEST_CHECK_STR(folder->files[1].name, x1_save_card_icon_name());
    ZTEST_CHECK_STR(folder->files[2].name, name);
    f = zsv_card_folder_file(folder, "icon.sys");
    ZTEST_CHECK(f && f->size == X1_SAVE_CARD_ICON_SYS_SIZE);
    if (f) {
        /* The title's digits are the slot number plus one, the rest is the template's. */
        ZTEST_CHECK_EQ(f->data[227], 'O' + (slot + 1) / 10 % 10);
        ZTEST_CHECK_EQ(f->data[229], 'O' + (slot + 1) % 10);
        ZTEST_CHECK(memcmp(f->data, template_data + 0x40, 227) == 0);
        ZTEST_CHECK(memcmp(f->data + 230, template_data + 0x40 + 230, X1_SAVE_CARD_ICON_SYS_SIZE - 230) == 0);
    }
    f = zsv_card_folder_file(folder, x1_save_card_icon_name());
    ZTEST_CHECK(f && f->size == ICON_SIZE && memcmp(f->data, template_data + 0x440, ICON_SIZE) == 0);
    f = zsv_card_folder_file(folder, name);
    ZTEST_CHECK(f && f->size == BLOCK_SIZE && memcmp(f->data, block, BLOCK_SIZE) == 0);
}

static ZsvStore *open_store(const char *name) {
    char folder[600];
    int i;
    path(folder, sizeof(folder), name);
    ZsvStore *store = zsv_store_open(folder, "x1", "SLUS-20469", X1_SAVE_CARD_SLOTS);
    ZTEST_CHECK(store != NULL);
    for (i = 0; store && i < X1_SAVE_CARD_SLOTS; i++)
        zsv_slot_delete(store, i);
    return store;
}

static void test_names_and_check(void) {
    char name[32];
    ZTEST_CHECK_EQ(x1_save_card_slot_of("BASLUS-20469Xeno00"), 0);
    ZTEST_CHECK_EQ(x1_save_card_slot_of("BASLUS-20469Xeno98"), 98);
    ZTEST_CHECK_EQ(x1_save_card_slot_of("BASLUS-20469Xeno99"), -1);
    ZTEST_CHECK_EQ(x1_save_card_slot_of("BASLUS-20469Xeno1"), -1);
    ZTEST_CHECK_EQ(x1_save_card_slot_of("BASLUS-20469Xeno123"), -1);
    ZTEST_CHECK_EQ(x1_save_card_slot_of("BASLUS-20470Xeno01"), -1);
    x1_save_card_folder_name(7, name);
    ZTEST_CHECK_STR(name, "BASLUS-20469Xeno07");
    ZTEST_CHECK_EQ(strlen(x1_save_card_icon_name()), 12);

    ZTEST_CHECK(x1_save_card_checksum(block) == checksum_formula(block));
    ZTEST_CHECK_EQ(x1_save_card_block_check(block, BLOCK_SIZE), Z_OK);
    ZTEST_CHECK_EQ(x1_save_card_block_check(block, BLOCK_SIZE - 1), Z_ERROR_FORMAT);
    block[0x12345] ^= 1;
    ZTEST_CHECK_EQ(x1_save_card_block_check(block, BLOCK_SIZE), Z_ERROR_CORRUPT);
    block[0x12345] ^= 1;
    put_u64(block, 2);
    ZTEST_CHECK_EQ(x1_save_card_block_check(block, BLOCK_SIZE), Z_ERROR_FORMAT);
    put_u64(block, 3);
    ZTEST_CHECK_EQ(x1_save_card_block_check(block, BLOCK_SIZE), Z_OK);

    ZTEST_CHECK_EQ(x1_save_icons_from_template(template_data, sizeof(template_data), &icons), Z_OK);
    ZTEST_CHECK_EQ(icons.icon_size, ICON_SIZE);
    ZTEST_CHECK_EQ(x1_save_icons_from_template(template_data, sizeof(template_data) - 41, &icons), Z_ERROR_FORMAT);
    template_data[0x40] = 'X';
    ZTEST_CHECK_EQ(x1_save_icons_from_template(template_data, sizeof(template_data), &icons), Z_ERROR_FORMAT);
    template_data[0x40] = 'P';
    ZTEST_CHECK_EQ(x1_save_icons_from_template(template_data, sizeof(template_data), &icons), Z_OK);
}

static void round_trip(const char *target, int format, int slot) {
    char file[600];
    ZsvStore *from = open_store("from");
    ZsvStore *to = open_store("to");
    ZsvCardReadInfo info;
    ZsvCard *card;
    int error = 0;

    path(file, sizeof(file), target);
    remove(file);
    ZTEST_CHECK_EQ(zsv_slot_write(from, slot, block, BLOCK_SIZE), Z_OK);
    ZTEST_CHECK_EQ(x1_save_card_export(from, slot, file, format, &icons), Z_OK);
    ZTEST_CHECK_EQ(x1_save_card_export(from, slot - 1, file, format, &icons), Z_ERROR_NOT_FOUND);
    card = zsv_card_read(file, &info, &error);
    ZTEST_CHECK(card && zsv_card_folder_count(card) == 1);
    check_folder(zsv_card_folder(card, 0), slot);
    zsv_card_free(card);
    if (format == X1_SAVE_CARD_IMAGE) {
        ZsvCardCheckReport check;
        ZTEST_CHECK_EQ(zsv_card_check_image(file, &check), Z_OK);
    }
    ZTEST_CHECK_EQ(x1_save_card_import(to, file, 0, &report), Z_OK);
    ZTEST_CHECK(report.entry_count == 1 && report.imported == 1 && report.entries[0].slot == slot &&
                report.entries[0].result == Z_OK);
    memset(loaded, 0, sizeof(loaded));
    ZTEST_CHECK_EQ(zsv_slot_read(to, slot, loaded, BLOCK_SIZE), Z_OK);
    ZTEST_CHECK(memcmp(loaded, block, BLOCK_SIZE) == 0);
    /* A second import does not replace the save without overwrite. */
    ZTEST_CHECK_EQ(x1_save_card_import(to, file, 0, &report), Z_OK);
    ZTEST_CHECK(report.imported == 0 && report.entries[0].result == Z_ERROR_BUSY);
    ZTEST_CHECK_EQ(x1_save_card_import(to, file, 1, &report), Z_OK);
    ZTEST_CHECK(report.imported == 1);
    zsv_store_close(from);
    zsv_store_close(to);
}

/* A slot exported as .psu, its files wrapped into a .max as the save tools write it, imported
 * into another store: the block arrives unchanged. */
static void test_max_import(void) {
    char psu[600], max[600];
    ZsvStore *from = open_store("from");
    ZsvStore *to = open_store("to");
    ZsvCardReadInfo info;
    ZsvCard *card;
    int error = 0;
    const int slot = 31;

    path(psu, sizeof(psu), "for_max.psu");
    path(max, sizeof(max), "slot.max");
    remove(psu);
    ZTEST_CHECK_EQ(zsv_slot_write(from, slot, block, BLOCK_SIZE), Z_OK);
    ZTEST_CHECK_EQ(x1_save_card_export(from, slot, psu, X1_SAVE_CARD_PSU, &icons), Z_OK);
    card = zsv_card_read(psu, &info, &error);
    ZTEST_CHECK(card && zsv_card_folder_count(card) == 1);
    if (card) {
        const ZsvCardFolder *folder = zsv_card_folder(card, 0);
        const char *names[3];
        const uint8_t *data[3];
        uint32_t sizes[3];
        size_t size = 0;
        uint8_t *bytes;
        int i, pass;
        for (i = 0; i < folder->file_count && i < 3; i++) {
            names[i] = folder->files[i].name;
            data[i] = folder->files[i].data;
            sizes[i] = folder->files[i].size;
        }
        bytes = tlz_build_max(folder->name, "Saved game", folder->file_count, names, data, sizes, &size);
        for (pass = 0; pass < 2; pass++) {
            FILE *f = fopen(max, "wb");
            if (pass == 1)
                bytes[0x0C] ^= 0x5A; /* a wrong CRC */
            if (f) {
                fwrite(bytes, 1, size, f);
                fclose(f);
            }
            ZTEST_CHECK_EQ(x1_save_card_import(to, max, 1, &report), Z_OK);
            ZTEST_CHECK_EQ(report.format, ZSV_CARD_MAX);
            ZTEST_CHECK_EQ(report.checksum, pass == 0 ? 1 : -1);
            ZTEST_CHECK(pass == 0 ? report.message[0] == 0 : report.message[0] != 0);
            ZTEST_CHECK(report.entry_count == 1 && report.imported == 1 && report.entries[0].slot == slot &&
                        report.entries[0].result == Z_OK);
            memset(loaded, 0, sizeof(loaded));
            ZTEST_CHECK_EQ(zsv_slot_read(to, slot, loaded, BLOCK_SIZE), Z_OK);
            ZTEST_CHECK(memcmp(loaded, block, BLOCK_SIZE) == 0);
        }
        free(bytes);
    }
    zsv_card_free(card);
    zsv_store_close(from);
    zsv_store_close(to);
}

static void test_card_with_others(void) {
    char file[600];
    ZsvStore *from = open_store("from");
    ZsvStore *to = open_store("to");
    static unsigned char other[3000];
    ZsvCardFile files[1];
    ZsvCardFolder folder;

    path(file, sizeof(file), "mixed.ps2");
    remove(file);
    /* A folder of another game, then two of this game's slots, one of them damaged. */
    memset(files, 0, sizeof(files));
    memset(&folder, 0, sizeof(folder));
    snprintf(folder.name, sizeof(folder.name), "BXOTHER-00000GAME");
    snprintf(files[0].name, sizeof(files[0].name), "data");
    files[0].size = sizeof(other);
    files[0].data = other;
    folder.file_count = 1;
    folder.files = files;
    ZTEST_CHECK_EQ(zsv_card_write_image(file, &folder), Z_OK);
    ZTEST_CHECK_EQ(zsv_slot_write(from, 0, block, BLOCK_SIZE), Z_OK);
    ZTEST_CHECK_EQ(x1_save_card_export(from, 0, file, X1_SAVE_CARD_IMAGE, &icons), Z_OK);
    /* The store refuses to export a block that does not pass the check, so the damaged save is
     * written into the card directly. */
    {
        ZsvCardFile damaged[1];
        ZsvCardFolder damaged_folder;
        memcpy(loaded, block, BLOCK_SIZE);
        loaded[0x100] ^= 0xFF;
        memset(damaged, 0, sizeof(damaged));
        memset(&damaged_folder, 0, sizeof(damaged_folder));
        x1_save_card_folder_name(42, damaged_folder.name);
        x1_save_card_folder_name(42, damaged[0].name);
        damaged[0].size = BLOCK_SIZE;
        damaged[0].data = loaded;
        damaged_folder.file_count = 1;
        damaged_folder.files = damaged;
        ZTEST_CHECK_EQ(zsv_card_write_image(file, &damaged_folder), Z_OK);
    }
    ZTEST_CHECK_EQ(x1_save_card_import(to, file, 0, &report), Z_OK);
    ZTEST_CHECK_EQ(report.folders_other, 1);
    ZTEST_CHECK_EQ(report.entry_count, 2);
    ZTEST_CHECK_EQ(report.imported, 1);
    {
        ZsvSlotInfo info;
        ZTEST_CHECK(zsv_slot_info(to, 0, &info) == Z_OK && info.state == ZSV_SLOT_VALID);
        ZTEST_CHECK(zsv_slot_info(to, 42, &info) == Z_OK && info.state == ZSV_SLOT_ABSENT);
    }
    ZTEST_CHECK(report.entries[0].result == Z_ERROR_CORRUPT || report.entries[1].result == Z_ERROR_CORRUPT);
    /* An export into the same card replaces the folder of the slot. */
    ZTEST_CHECK_EQ(x1_save_card_export(from, 0, file, X1_SAVE_CARD_IMAGE, &icons), Z_OK);
    {
        ZsvCardCheckReport check;
        ZTEST_CHECK_EQ(zsv_card_check_image(file, &check), Z_OK);
        ZTEST_CHECK_EQ(check.folders, 3);
    }
    /* A source that is not a save: an error and a message. */
    path(file, sizeof(file), "nothing.bin");
    {
        FILE *f = fopen(file, "wb");
        if (f) {
            fwrite(other, 1, 100, f);
            fclose(f);
        }
    }
    ZTEST_CHECK(x1_save_card_import(to, file, 0, &report) == Z_ERROR_FORMAT && report.message[0] != 0);
    zsv_store_close(from);
    zsv_store_close(to);
}

int main(int argc, char **argv) {
    snprintf(work, sizeof(work), "%s/test_x1_save_card_work", argc > 1 ? argv[1] : ".");
    /* Opening a store makes the folders. */
    zsv_store_close(open_store("from"));
    make_block();
    make_template();
    test_names_and_check();
    round_trip("slot.psu", X1_SAVE_CARD_PSU, 12);
    round_trip("slot.ps2", X1_SAVE_CARD_IMAGE, 98);
    test_card_with_others();
    test_max_import();
    {
        static const char *const made[] = {"slot.psu",    "slot.ps2",    "mixed.ps2",
                                           "nothing.bin", "for_max.psu", "slot.max"};
        char file[600];
        size_t i;
        for (i = 0; i < sizeof(made) / sizeof(made[0]); i++) {
            path(file, sizeof(file), made[i]);
            remove(file);
        }
        zsv_store_close(open_store("from"));
        zsv_store_close(open_store("to"));
    }
    ZTEST_END();
}
