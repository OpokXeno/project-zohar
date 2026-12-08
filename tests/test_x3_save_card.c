/* Episode III's saves on the console's memory cards (x3_save_card.h), on a synthetic save image
 * and synthetic icon.bin data that the test builds itself, and on out/x3/main.zpk when present:
 *   - the save screen's check: size, formatMark == 1 and the checksum of main/mcSaveImage.c
 *   - the files of a folder as the game writes them: the icons of the offset table, the dummy file
 *     that fills the folder to 0x42400 bytes, the image, and icon.sys with the save's number
 *   - a table that ends after system.ico gives that icon alone, without the dummy file (as in the
 *     retail mnu\us\icon.bin)
 *   - slot to .psu to slot and slot to card image to slot through zohar/zsv_transfer.h
 *   - when ZOHAR_X3_DATA_DIR/main.zpk is present, a real export and import round trip using the
 *     pack's mnu\us\icon.bin through x3_save_transfer */
#include "x3_save_card.h"
#include "ztest.h"
#include "zohar/zsv.h"
#include "zohar/zsv_card.h"

#include <stdio.h>
#include <string.h>

#define CARD_SIZE 0x9000

static unsigned char image[X3_SAVE_IMAGE_SIZE];
static unsigned char card_data[CARD_SIZE];
static char work[512];

static unsigned int seed = 23;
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

/* The checksum as main/mcSaveImage.c computes it: complemented weighted sum of complemented bytes,
 * with the stored checksum counted as 1. */
static long long checksum_formula(const unsigned char *bytes) {
    unsigned long long sum = 0;
    for (int i = 0; i < X3_SAVE_IMAGE_SIZE; i++) {
        unsigned char value = bytes[i];
        if (i >= 8 && i < 16)
            value = (i == 8) ? 1 : 0;
        sum += (unsigned long long)(unsigned char)~value * (unsigned long long)(i + 1);
    }
    return (long long)~sum;
}

static void make_image(void) {
    for (int i = 0; i < X3_SAVE_IMAGE_SIZE; i++)
        image[i] = next_byte();
    put_u64(image + 0x00, 1);
    put_u64(image + 0x08, (unsigned long long)checksum_formula(image));
}

/* Synthetic icon.bin: the offset table (offset[0] header size, then one or three icons), icon.sys
 * at 0x40 with "PS2D", and the icons' bytes from the rounded header size on. */
static void make_card_data(int icons) {
    for (int i = 0; i < CARD_SIZE; i++)
        card_data[i] = next_byte();
    memset(card_data, 0, 0x40);
    if (icons == 3) {
        put_u32(card_data + 0, 0x404);
        put_u32(card_data + 4, 0);
        put_u32(card_data + 8, 0x1000);
        put_u32(card_data + 12, 0x1810);
        put_u32(card_data + 16, 0x2400);
    } else {
        /* Matches retail mnu\us\icon.bin: base 0x40, system.ico from +0x400 to +0x1400, offsets[3] == 0. */
        put_u32(card_data + 0, 0x8);
        put_u32(card_data + 4, 0x3C4);
        put_u32(card_data + 8, 0x1400);
        put_u32(card_data + 12, 0);
        put_u32(card_data + 16, 0);
    }
    memcpy(card_data + 0x40, "PS2D", 4);
}

static void test_check(void) {
    make_image();
    ZTEST_CHECK(x3_save_card_checksum(image) == checksum_formula(image));
    ZTEST_CHECK_EQ(x3_save_card_block_check(image, X3_SAVE_IMAGE_SIZE), Z_OK);
    ZTEST_CHECK_EQ(x3_save_card_block_check(image, X3_SAVE_IMAGE_SIZE - 1), Z_ERROR_FORMAT);
    image[0x3000] ^= 1;
    ZTEST_CHECK_EQ(x3_save_card_block_check(image, X3_SAVE_IMAGE_SIZE), Z_ERROR_CORRUPT);
    image[0x3000] ^= 1;
    put_u64(image + 0x00, 2);
    ZTEST_CHECK_EQ(x3_save_card_block_check(image, X3_SAVE_IMAGE_SIZE), Z_ERROR_FORMAT);
    put_u64(image + 0x00, 1);
    ZTEST_CHECK_EQ(x3_save_card_block_check(image, X3_SAVE_IMAGE_SIZE), Z_OK);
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

    make_image();
    make_card_data(3);
    /* Slot 7 is save number 08 on screen (slot + 1). */
    ZTEST_CHECK_EQ(x3_save_card_folder_files(card_data, CARD_SIZE, 7, image, X3_SAVE_IMAGE_SIZE, files, 8, &count),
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
    ZTEST_CHECK(files[2].size == 0x2400 - 0x1840 &&
                memcmp(files[2].data, card_data + 0x440 + 0x1840, 0x2400 - 0x1840) == 0);
    /* The dummy file fills the folder: 0x42400 minus each icon rounded up to 1 KiB. */
    ZTEST_CHECK_EQ(files[3].size, 0x42400u - 0x1000u - 0xC00u - 0xC00u);
    ZTEST_CHECK(files[4].data == image && files[4].size == X3_SAVE_IMAGE_SIZE);
    f = find(files, count, "icon.sys");
    ZTEST_CHECK(f && f->size == 0x3C4 && memcmp(f->data, "PS2D", 4) == 0);
    if (f) {
        /* Save number 08 (slot 7 + 1) at title characters 14 and 15 (0xC0 + 29 and 0xC0 + 31). */
        ZTEST_CHECK_EQ(f->data[0xDD], 0x4F + 0);
        ZTEST_CHECK_EQ(f->data[0xDF], 0x4F + 8);
        /* The dummy file starts with the buffer, save number included. */
        ZTEST_CHECK(memcmp(files[3].data + 0x40, f->data, 0x3C4) == 0);
    }

    /* Slot 49 is save number 50 on screen. */
    ZTEST_CHECK_EQ(x3_save_card_folder_files(card_data, CARD_SIZE, 49, image, X3_SAVE_IMAGE_SIZE, files, 8, &count),
                   Z_OK);
    f = find(files, count, "icon.sys");
    ZTEST_CHECK(f && f->data[0xDD] == 0x4F + 5 && f->data[0xDF] == 0x4F + 0);

    /* A table that ends after system.ico (offsets[3] == 0, as in retail mnu\us\icon.bin). */
    make_card_data(1);
    ZTEST_CHECK_EQ(x3_save_card_folder_files(card_data, CARD_SIZE, 0, image, X3_SAVE_IMAGE_SIZE, files, 8, &count),
                   Z_OK);
    ZTEST_CHECK_EQ(count, 3);
    ZTEST_CHECK_STR(files[0].name, "system.ico");
    ZTEST_CHECK(files[0].size == 0x1000 && memcmp(files[0].data, card_data + 0x440, 0x1000) == 0);
    ZTEST_CHECK(files[1].data == image && files[1].size == X3_SAVE_IMAGE_SIZE);
    ZTEST_CHECK_STR(files[2].name, "icon.sys");
    ZTEST_CHECK(find(files, count, "dummy.bin") == NULL);
    f = find(files, count, "icon.sys");
    ZTEST_CHECK(f && f->data[0xDD] == 0x4F + 0 && f->data[0xDF] == 0x4F + 1);
}

/* The transfer of the module with the test's icon data in place of the converted pack's. */
static int test_folder_files(const char *main_pack, int slot, const uint8_t *block, uint32_t size, ZsvCardFile *files,
                             int max, int *count) {
    (void)main_pack;
    return x3_save_card_folder_files(card_data, CARD_SIZE, slot, block, size, files, max, count);
}

static ZsvStore *open_store(const char *name) {
    char folder[600];
    snprintf(folder, sizeof(folder), "%s/%s", work, name);
    ZsvStore *store = zsv_store_open(folder, "x3", "SLUS-21389", 100);
    ZTEST_CHECK(store != NULL);
    for (int i = 0; store && i < 100; i++)
        zsv_slot_delete(store, i);
    return store;
}

static void round_trip_with(const ZsvTransfer *transfer, const char *main_pack, const char *target, int format,
                            int slot) {
    char file[600];
    ZsvStore *from = open_store("from");
    ZsvStore *to = open_store("to");
    static ZsvTransferReport report;
    static unsigned char loaded[X3_SAVE_IMAGE_SIZE];

    make_image();
    snprintf(file, sizeof(file), "%s/%s", work, target);
    remove(file);
    ZTEST_CHECK_EQ(zsv_slot_write(from, slot, image, X3_SAVE_IMAGE_SIZE), Z_OK);
    ZTEST_CHECK_EQ(zsv_transfer_export(transfer, from, slot, file, format, main_pack), Z_OK);
    ZTEST_CHECK_EQ(zsv_transfer_export(transfer, from, slot == 49 ? 48 : slot + 1, file, format, main_pack),
                   Z_ERROR_NOT_FOUND);
    ZTEST_CHECK_EQ(zsv_transfer_import(transfer, to, file, 0, &report), Z_OK);
    ZTEST_CHECK_EQ(report.imported, 1);
    ZTEST_CHECK_EQ(report.entries[0].slot, slot);
    ZTEST_CHECK_EQ(zsv_slot_read(to, slot, loaded, X3_SAVE_IMAGE_SIZE), Z_OK);
    ZTEST_CHECK(memcmp(loaded, image, X3_SAVE_IMAGE_SIZE) == 0);
    /* A second import finds the slot taken. */
    ZTEST_CHECK_EQ(zsv_transfer_import(transfer, to, file, 0, &report), Z_OK);
    ZTEST_CHECK_EQ(report.imported, 0);
    ZTEST_CHECK_EQ(report.entries[0].result, Z_ERROR_BUSY);
    zsv_store_close(from);
    zsv_store_close(to);
    remove(file);
}

static void round_trip(const char *target, int format, int slot) {
    ZsvTransfer t = x3_save_transfer;
    t.folder_files = test_folder_files;
    make_card_data(3);
    round_trip_with(&t, "", target, format, slot);
}

#ifdef ZOHAR_X3_DATA_DIR
static void test_real_pack(void) {
    static const unsigned char ps2_icon_magic[4] = {0x00, 0x00, 0x01, 0x00};
    const char *main_pack = ZOHAR_X3_DATA_DIR "/main.zpk";
    FILE *probe = fopen(main_pack, "rb");
    ZsvCardFile files[8];
    const ZsvCardFile *f;
    int count = 0;

    if (!probe)
        return;
    fclose(probe);

    make_image();
    ZTEST_CHECK_EQ(x3_save_transfer.folder_files(main_pack, 12, image, X3_SAVE_IMAGE_SIZE, files, 8, &count), Z_OK);
    /* Retail mnu\us\icon.bin has offsets[3] == 0: system.ico, save image, and icon.sys. */
    ZTEST_CHECK_EQ(count, 3);
    ZTEST_CHECK_STR(files[0].name, "system.ico");
    ZTEST_CHECK(files[0].size > 4 && memcmp(files[0].data, ps2_icon_magic, 4) == 0);
    ZTEST_CHECK(files[1].data == image && files[1].size == X3_SAVE_IMAGE_SIZE);
    f = find(files, count, "icon.sys");
    ZTEST_CHECK(f && f->size == 0x3C4 && memcmp(f->data, "PS2D", 4) == 0);
    if (f) {
        /* Slot 12 writes save number 13 into title positions 14 and 15. */
        ZTEST_CHECK_EQ(f->data[0xDD], 0x4F + 1);
        ZTEST_CHECK_EQ(f->data[0xDF], 0x4F + 3);
    }

    round_trip_with(&x3_save_transfer, main_pack, "real.psu", ZSV_TRANSFER_PSU, 12);
    round_trip_with(&x3_save_transfer, main_pack, "real.mcd", ZSV_TRANSFER_IMAGE, 0);
}
#endif

int main(int argc, char **argv) {
    snprintf(work, sizeof(work), "%s/test_x3_save_card_work", argc > 1 ? argv[1] : ".");
    zsv_store_close(open_store("from"));
    test_check();
    test_files();
    ZTEST_CHECK_EQ(zsv_transfer_slot_of(&x3_save_transfer, "BASLUS-21389Xeno300"), 0);
    ZTEST_CHECK_EQ(zsv_transfer_slot_of(&x3_save_transfer, "BASLUS-21389Xeno349"), 49);
    ZTEST_CHECK_EQ(zsv_transfer_slot_of(&x3_save_transfer, "BASLUS-21389Xeno350"), -1);
    ZTEST_CHECK_EQ(zsv_transfer_slot_of(&x3_save_transfer, "BASLUS-21389Xeno399"), -1);
    round_trip("slot.psu", ZSV_TRANSFER_PSU, 0);
    round_trip("slot.mcd", ZSV_TRANSFER_IMAGE, 49);
#ifdef ZOHAR_X3_DATA_DIR
    test_real_pack();
#endif
    ZTEST_END();
}
