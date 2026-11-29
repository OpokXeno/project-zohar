/* The second game's saves on the console's memory cards (x2_save_card.h), on a synthetic save image
 * and a synthetic carddata.bin that the test builds itself:
 *   - the save screen's check: size, the marker 200 and the checksum of main/pt_member.c
 *   - the files of a folder as the game writes them: the icons of the offset table, the dummy file
 *     that fills the folder to 0x42400 bytes, the image, and icon.sys with the save's number and
 *     its play time (days counted into hours, at most 99:59)
 *   - a table that ends after system.ico gives that icon alone, without the dummy file
 *   - slot to .psu to slot and slot to card image to slot through zohar/zsv_transfer.h
 * No game data is used. */
#include "x2_save_card.h"
#include "ztest.h"
#include "zohar/zsv.h"
#include "zohar/zsv_card.h"

#include <stdio.h>
#include <string.h>

#define CARD_SIZE 0x9000

static unsigned char image[X2_SAVE_IMAGE_SIZE];
static unsigned char card_data[CARD_SIZE];
static char work[512];

static unsigned int seed = 11;
static unsigned char next_byte(void) {
    seed = seed * 1103515245u + 12345u;
    return (unsigned char)(seed >> 16);
}

static void put_u32(unsigned char *p, unsigned int v) {
    for (int i = 0; i < 4; i++)
        p[i] = (unsigned char)(v >> (8 * i));
}

static void put_u64(unsigned char *p, unsigned long long v) {
    put_u32(p, (unsigned int)v);
    put_u32(p + 4, (unsigned int)(v >> 32));
}

/* The checksum as main/pt_member.c computes it: positions from 1, 0x793 per byte. */
static long long checksum_formula(const unsigned char *bytes) {
    unsigned long long sum = 0;
    for (int i = 0; i < X2_SAVE_IMAGE_SIZE; i++) {
        int value = (i >= 8 && i < 16) ? 0 : bytes[i];
        sum += (unsigned long long)value * (unsigned long long)(i + 1) + 0x793;
    }
    return (long long)sum;
}

/* An image with a play time of day days and hour:minute. */
static void make_image(int day, int hour, int minute) {
    for (int i = 0; i < X2_SAVE_IMAGE_SIZE; i++)
        image[i] = next_byte();
    put_u64(image + 0x50, 200);
    image[0x68 + 1] = 30;
    image[0x68 + 2] = (unsigned char)minute;
    image[0x68 + 3] = (unsigned char)hour;
    image[0x68 + 4] = (unsigned char)day;
    put_u64(image + 8, (unsigned long long)checksum_formula(image));
}

/* carddata.bin: the offset table (offset[0] the header's size, then the three icons), icon.sys at
 * 0x40 with "PS2D", and the icons' bytes from the rounded header size on. */
static void make_card_data(int icons) {
    for (int i = 0; i < CARD_SIZE; i++)
        card_data[i] = next_byte();
    memset(card_data, 0, 0x40);
    put_u32(card_data + 0, 0x404);
    put_u32(card_data + 4, 0);
    put_u32(card_data + 8, 0x1000);
    put_u32(card_data + 12, icons == 3 ? 0x1810 : 0);
    put_u32(card_data + 16, icons == 3 ? 0x2400 : 0);
    memcpy(card_data + 0x40, "PS2D", 4);
}

static void test_check(void) {
    make_image(1, 3, 7);
    ZTEST_CHECK(x2_save_card_checksum(image) == checksum_formula(image));
    ZTEST_CHECK_EQ(x2_save_card_block_check(image, X2_SAVE_IMAGE_SIZE), Z_OK);
    ZTEST_CHECK_EQ(x2_save_card_block_check(image, X2_SAVE_IMAGE_SIZE - 1), Z_ERROR_FORMAT);
    image[0x3000] ^= 1;
    ZTEST_CHECK_EQ(x2_save_card_block_check(image, X2_SAVE_IMAGE_SIZE), Z_ERROR_CORRUPT);
    image[0x3000] ^= 1;
    put_u64(image + 0x50, 199);
    ZTEST_CHECK_EQ(x2_save_card_block_check(image, X2_SAVE_IMAGE_SIZE), Z_ERROR_FORMAT);
    put_u64(image + 0x50, 200);
    ZTEST_CHECK_EQ(x2_save_card_block_check(image, X2_SAVE_IMAGE_SIZE), Z_OK);
}

static const ZsvCardFile *find(const ZsvCardFile *files, int count, const char *name) {
    for (int i = 0; i < count; i++)
        if (!strcmp(files[i].name, name))
            return &files[i];
    return NULL;
}

static void test_files(void) {
    ZsvCardFile files[8];
    int count = 0;
    const ZsvCardFile *f;

    /* Two days and 5:42: 29 hours. */
    make_image(2, 5, 42);
    make_card_data(3);
    ZTEST_CHECK_EQ(x2_save_card_folder_files(card_data, CARD_SIZE, 7, image, X2_SAVE_IMAGE_SIZE, files, 8, &count),
                   Z_OK);
    ZTEST_CHECK_EQ(count, 6);
    ZTEST_CHECK_STR(files[0].name, "system.ico");
    ZTEST_CHECK_STR(files[1].name, "copy.ico");
    ZTEST_CHECK_STR(files[2].name, "delete.ico");
    ZTEST_CHECK_STR(files[3].name, "dummy.bin");
    ZTEST_CHECK_STR(files[5].name, "icon.sys");
    /* The icons from the rounded header size 0x440, each start rounded up to 64 bytes. */
    ZTEST_CHECK(files[0].size == 0x1000 && memcmp(files[0].data, card_data + 0x440, 0x1000) == 0);
    ZTEST_CHECK(files[1].size == 0x1810 - 0x1000 && memcmp(files[1].data, card_data + 0x440 + 0x1000, 0x810) == 0);
    ZTEST_CHECK(files[2].size == 0x2400 - 0x1840 && memcmp(files[2].data, card_data + 0x440 + 0x1840, 0x2400 - 0x1840) == 0);
    /* The dummy file fills the folder: 0x42400 minus each icon rounded up to 1 KiB. */
    ZTEST_CHECK_EQ(files[3].size, 0x42400u - 0x1000u - 0xC00u - 0xC00u);
    ZTEST_CHECK(files[4].data == image && files[4].size == X2_SAVE_IMAGE_SIZE);
    f = find(files, count, "icon.sys");
    ZTEST_CHECK(f && f->size == 0x3C4 && memcmp(f->data, "PS2D", 4) == 0);
    if (f) {
        /* The number 07 and the time 29:42, in full-width digits. */
        ZTEST_CHECK_EQ(f->data[0xDB], 0x4F + 0);
        ZTEST_CHECK_EQ(f->data[0xDD], 0x4F + 7);
        ZTEST_CHECK_EQ(f->data[0xE0], 0x82);
        ZTEST_CHECK_EQ(f->data[0xE1], 0x4F + 2);
        ZTEST_CHECK_EQ(f->data[0xE3], 0x4F + 9);
        ZTEST_CHECK_EQ(f->data[0xE7], 0x4F + 4);
        ZTEST_CHECK_EQ(f->data[0xE9], 0x4F + 2);
        /* The dummy file starts with the buffer, numbers included. */
        ZTEST_CHECK(memcmp(files[3].data + 0x40, f->data, 0x3C4) == 0);
    }
    /* Six days and an hour, 121 hours: past 99 hours the time shows 99:59. */
    make_image(6, 1, 0);
    ZTEST_CHECK_EQ(x2_save_card_folder_files(card_data, CARD_SIZE, 12, image, X2_SAVE_IMAGE_SIZE, files, 8, &count),
                   Z_OK);
    f = find(files, count, "icon.sys");
    ZTEST_CHECK(f && f->data[0xE1] == 0x4F + 9 && f->data[0xE3] == 0x4F + 9 && f->data[0xE7] == 0x4F + 5 &&
                f->data[0xE9] == 0x4F + 9);
    /* Under ten hours, a full-width space before the digit. */
    make_image(1, 4, 5);
    ZTEST_CHECK_EQ(x2_save_card_folder_files(card_data, CARD_SIZE, 1, image, X2_SAVE_IMAGE_SIZE, files, 8, &count),
                   Z_OK);
    f = find(files, count, "icon.sys");
    ZTEST_CHECK(f && f->data[0xE0] == 0x81 && f->data[0xE1] == 0x40 && f->data[0xE3] == 0x4F + 4);
    /* A table that ends after system.ico. */
    make_card_data(1);
    ZTEST_CHECK_EQ(x2_save_card_folder_files(card_data, CARD_SIZE, 1, image, X2_SAVE_IMAGE_SIZE, files, 8, &count),
                   Z_OK);
    ZTEST_CHECK_EQ(count, 3);
    ZTEST_CHECK_STR(files[0].name, "system.ico");
    ZTEST_CHECK(find(files, count, "dummy.bin") == NULL);
}

/* The transfer of the module with the test's carddata.bin in place of the converted data's. */
static int test_folder_files(const char *main_pack, int slot, const uint8_t *block, uint32_t size, ZsvCardFile *files,
                             int max, int *count) {
    (void)main_pack;
    return x2_save_card_folder_files(card_data, CARD_SIZE, slot, block, size, files, max, count);
}

static ZsvStore *open_store(const char *name) {
    char folder[600];
    snprintf(folder, sizeof(folder), "%s/%s", work, name);
    ZsvStore *store = zsv_store_open(folder, "x2", "SLUS-20892", 100);
    ZTEST_CHECK(store != NULL);
    for (int i = 0; store && i < 100; i++)
        zsv_slot_delete(store, i);
    return store;
}

static void round_trip(const char *target, int format, int slot) {
    ZsvTransfer t = x2_save_transfer;
    t.folder_files = test_folder_files;
    char file[600];
    ZsvStore *from = open_store("from");
    ZsvStore *to = open_store("to");
    static ZsvTransferReport report;
    static unsigned char loaded[X2_SAVE_IMAGE_SIZE];

    make_card_data(3);
    make_image(1, 12, 30);
    snprintf(file, sizeof(file), "%s/%s", work, target);
    remove(file);
    ZTEST_CHECK_EQ(zsv_slot_write(from, slot, image, X2_SAVE_IMAGE_SIZE), Z_OK);
    ZTEST_CHECK_EQ(zsv_transfer_export(&t, from, slot, file, format, ""), Z_OK);
    ZTEST_CHECK_EQ(zsv_transfer_export(&t, from, slot == 20 ? 19 : slot + 1, file, format, ""), Z_ERROR_NOT_FOUND);
    ZTEST_CHECK_EQ(zsv_transfer_import(&t, to, file, 0, &report), Z_OK);
    ZTEST_CHECK_EQ(report.imported, 1);
    ZTEST_CHECK_EQ(report.entries[0].slot, slot);
    ZTEST_CHECK_EQ(zsv_slot_read(to, slot, loaded, X2_SAVE_IMAGE_SIZE), Z_OK);
    ZTEST_CHECK(memcmp(loaded, image, X2_SAVE_IMAGE_SIZE) == 0);
    /* A second import finds the slot taken. */
    ZTEST_CHECK_EQ(zsv_transfer_import(&t, to, file, 0, &report), Z_OK);
    ZTEST_CHECK_EQ(report.imported, 0);
    ZTEST_CHECK_EQ(report.entries[0].result, Z_ERROR_BUSY);
    zsv_store_close(from);
    zsv_store_close(to);
    remove(file);
}

int main(int argc, char **argv) {
    snprintf(work, sizeof(work), "%s/test_x2_save_card_work", argc > 1 ? argv[1] : ".");
    zsv_store_close(open_store("from"));
    test_check();
    test_files();
    ZTEST_CHECK_EQ(zsv_transfer_slot_of(&x2_save_transfer, "BASLUS-20892Xeno201"), 1);
    ZTEST_CHECK_EQ(zsv_transfer_slot_of(&x2_save_transfer, "BASLUS-20892Xeno220"), 20);
    ZTEST_CHECK_EQ(zsv_transfer_slot_of(&x2_save_transfer, "BASLUS-20892Xeno200"), -1);
    ZTEST_CHECK_EQ(zsv_transfer_slot_of(&x2_save_transfer, "BASLUS-20892Xeno221"), -1);
    round_trip("slot.psu", ZSV_TRANSFER_PSU, 3);
    round_trip("slot.mcd", ZSV_TRANSFER_IMAGE, 20);
    ZTEST_END();
}
