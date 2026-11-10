/* Disc reading: ISO 9660 images, compressed images and folders of extracted files.
 *
 * A disc object may be used from several threads. Reads are serialized inside. */
#ifndef ZOHAR_ZD_H
#define ZOHAR_ZD_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

#define ZD_SECTOR_SIZE 2048

typedef struct ZdDisc ZdDisc;

enum { ZD_KIND_ISO = 0, ZD_KIND_FOLDER = 1, ZD_KIND_CHD = 2, ZD_KIND_CSO = 3, ZD_KIND_ZSO = 4 };

typedef struct ZdDiscInfo {
    int kind;
    char volume_id[33];
    char boot_file[64];    /* name of the boot executable from SYSTEM.CNF, empty if absent */
    uint64_t sector_count; /* 0 for a folder */
    int layer_count;       /* 1 or 2, 1 for a folder */
    uint64_t layer_break;  /* first sector of the second layer, 0 with one layer */
} ZdDiscInfo;

typedef struct ZdExtent {
    uint64_t location; /* first sector, or an internal file index for a folder */
    uint64_t size;     /* bytes */
    bool is_directory;
} ZdExtent;

typedef void (*ZdListCallback)(void *user, const char *name, const ZdExtent *extent);

/* Opens an image file or a folder. Returns null and sets *error (a ZError) on failure. */
ZdDisc *zd_open(const char *path, int *error);
void zd_close(ZdDisc *disc);
int zd_info(ZdDisc *disc, ZdDiscInfo *out);
/* Raw sector access. Z_ERROR_UNSUPPORTED for a folder. */
int zd_read_sectors(ZdDisc *disc, uint64_t lba, uint32_t count, void *out);
/* Finds a file or directory by path. Separators may be '/' or '\\', case is
 * ignored and the ";1" version suffix is optional. */
int zd_find_file(ZdDisc *disc, const char *iso_path, ZdExtent *out);
/* Reads bytes of a file found with zd_find_file. */
int zd_read(ZdDisc *disc, const ZdExtent *extent, uint64_t offset, void *out, size_t size);
/* Calls the callback for every entry of a directory ("" or "/" is the root). */
int zd_list(ZdDisc *disc, const char *iso_path, ZdListCallback callback, void *user);
/* XXH3-128 of a file's bytes, in canonical (big-endian) form. */
int zd_hash_file(ZdDisc *disc, const char *iso_path, uint8_t out[16]);

ZOHAR_EXTERN_C_END

#endif
