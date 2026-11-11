/* Saves of the original console: memory card images, folder cards and single-save files.
 *
 * Every source reads into the same thing, a card: a list of save folders, each with named
 * files, their bytes and their times. The writers take one save folder and write it as a
 * .psu file or into a card image. A .max file (one save folder, compressed) is read, never
 * written. It keeps no times: its folder and files get the file's modification time, or the
 * time of the read for a source in memory.
 *
 * The card image is the console's memory card file system: a superblock in the first page,
 * clusters of pages, a two-level allocation table and directories of 512-byte entries. An
 * image holds each page either alone (512 bytes) or followed by its 16-byte spare area, whose
 * first 12 bytes are an error correction code of three bytes for each 128 bytes of the page.
 * The code finds and repairs one flipped bit in each 128 bytes. The geometry comes from the
 * superblock, so cards larger than 8 MB read the same way.
 *
 * Every source is treated as hostile: each offset, count and chain is checked, and a damaged
 * source gives an error code, never a crash. Calls are for one thread at a time per card. */
#ifndef ZOHAR_ZSV_CARD_H
#define ZOHAR_ZSV_CARD_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

/* What a source was. */
enum {
    ZSV_CARD_UNKNOWN = 0,
    ZSV_CARD_IMAGE_ECC = 1, /* card image with a spare area after every page */
    ZSV_CARD_IMAGE_RAW = 2, /* card image of the pages alone */
    ZSV_CARD_FOLDER = 3,    /* a folder of the host that holds save folders, or one save folder */
    ZSV_CARD_PSU = 4,       /* one save folder in the .psu layout */
    ZSV_CARD_MAX = 5        /* one save folder in the compressed .max layout, read only */
};

/* Entry modes of the card file system. */
enum {
    ZSV_CARD_MODE_READ = 0x0001,
    ZSV_CARD_MODE_WRITE = 0x0002,
    ZSV_CARD_MODE_EXECUTE = 0x0004,
    ZSV_CARD_MODE_FILE = 0x0010,
    ZSV_CARD_MODE_DIRECTORY = 0x0020,
    ZSV_CARD_MODE_HIDDEN = 0x2000,
    ZSV_CARD_MODE_EXISTS = 0x8000,
    ZSV_CARD_MODE_SAVE_FOLDER = 0x8427, /* what the console writes for a save folder */
    ZSV_CARD_MODE_SAVE_FILE = 0x8497    /* and for a file inside it */
};

/* A time as the card keeps it: the console's clock, which runs in Japan time (UTC+9). */
typedef struct ZsvCardTime {
    uint8_t second, minute, hour, day, month; /* day and month count from 1 */
    uint16_t year;
} ZsvCardTime;

typedef struct ZsvCardFile {
    char name[33]; /* at most 31 characters and a terminator on a card */
    uint16_t mode;
    uint32_t attributes;
    ZsvCardTime created, modified;
    uint32_t size;
    const uint8_t *data; /* size bytes, owned by the card or by the writer's caller */
    bool damaged;        /* a page of the file had an error the code could not repair */
} ZsvCardFile;

typedef struct ZsvCardFolder {
    char name[33];
    uint16_t mode;
    uint32_t attributes;
    ZsvCardTime created, modified;
    int file_count;
    const ZsvCardFile *files; /* file_count entries, owned like the file data */
    bool damaged;             /* the folder's listing had an error the code could not repair */
} ZsvCardFolder;

typedef struct ZsvCard ZsvCard;

/* What reading a source met. */
typedef struct ZsvCardReadInfo {
    int format;                /* ZSV_CARD_ */
    uint32_t pages_corrected;  /* pages repaired by the error correction code */
    uint32_t pages_unreadable; /* pages with an error the code could not repair */
    uint32_t entries_skipped;  /* entries that were not save folders or could not be read */
    int checksum;              /* .max: 1 when the stored CRC-32 matches the file, -1 when it does
                                * not (the files are read anyway, with a note in message), 0 for
                                * the other formats, which have none */
    char message[160];         /* why the read failed, or a note about what was skipped */
} ZsvCardReadInfo;

/* Reads a card image, a folder card, a .psu file or a .max file, by its content. Returns the
 * card, owned by the caller, or null with info->message and *error set. info and error may be
 * null. A .max file whose decoded body would pass 64 MB is refused. */
ZsvCard *zsv_card_read(const char *path, ZsvCardReadInfo *info, int *error);
/* The same for a card image, a .psu or a .max file in memory. The bytes are copied. */
ZsvCard *zsv_card_read_memory(const void *data, size_t size, ZsvCardReadInfo *info, int *error);
void zsv_card_free(ZsvCard *card);
int zsv_card_folder_count(const ZsvCard *card);
/* A save folder of the card, valid until zsv_card_free. Null when index is out of range. */
const ZsvCardFolder *zsv_card_folder(const ZsvCard *card, int index);
/* The file of a folder with this name, or null. */
const ZsvCardFile *zsv_card_folder_file(const ZsvCardFolder *folder, const char *name);

/* Writes one save folder as a .psu file, through a temporary file that replaces path. */
int zsv_card_write_psu(const char *path, const ZsvCardFolder *folder);
/* Puts one save folder into the card image at path, replacing a folder of the same name.
 * When path does not exist, a new formatted 8 MB card with spare areas is made. The image is
 * written through a temporary file that replaces it, so a failed write leaves it as it was. An
 * image with damage the code cannot repair in its file system is refused (Z_ERROR_CORRUPT). */
int zsv_card_write_image(const char *path, const ZsvCardFolder *folder);

/* What a consistency walk of a card image found. */
typedef struct ZsvCardCheckReport {
    uint32_t pages;            /* pages of the card */
    uint32_t pages_bad_code;   /* pages whose error correction code does not match their bytes */
    uint32_t clusters_used;    /* clusters marked used in the allocation table */
    uint32_t clusters_reached; /* used clusters reached from the root directory */
    uint32_t clusters_shared;  /* clusters reached more than once */
    uint32_t clusters_lost;    /* clusters marked used and never reached */
    uint32_t chains_bad;       /* chains that leave the card, loop, end on a free cluster or are short */
    uint32_t folders, files;
    char message[160]; /* the first problem found */
} ZsvCardCheckReport;

/* Walks a card image: every page's code, every chain from the root directory, every cluster
 * marked used. Returns Z_OK when nothing is wrong, Z_ERROR_CORRUPT with the report filled when
 * something is, or another error when the file is not a card image. */
int zsv_card_check_image(const char *path, ZsvCardCheckReport *report);
int zsv_card_check_image_memory(const void *data, size_t size, ZsvCardCheckReport *report);

/* Converts between seconds since 1970 UTC and the card's clock. */
ZsvCardTime zsv_card_time_from_unix(uint64_t seconds);
uint64_t zsv_card_time_to_unix(const ZsvCardTime *time);

/* Computes the error correction code of 128 bytes into code[3]. */
void zsv_card_ecc_compute(const uint8_t chunk[128], uint8_t code[3]);
/* Checks 128 bytes against their code and repairs one flipped bit. Returns 0 when they match,
 * 1 when a bit of the data or of the code was repaired (both are updated) and -1 when the
 * error cannot be repaired. */
int zsv_card_ecc_repair(uint8_t chunk[128], uint8_t code[3]);

ZOHAR_EXTERN_C_END

#endif
