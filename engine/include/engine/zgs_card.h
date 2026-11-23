/* The memory card that a game's card module sees.
 *
 * The functions here stand where the console's memory card library stood. The card they present
 * is made of save stores (zohar/zsv.h): one formatted card with free space in port 0 and an
 * empty port 1. A game names the kinds of save folder its card can hold, each kind a "family":
 * a base name, the store that holds its saves, and the other files of a folder.
 *
 * A save folder of a family is its base name and the two digits of a slot, and exists when the
 * slot holds a save. Inside it, the file with the folder's own name is the save block: the
 * slot's payload. The other files (the icons the console's own browser showed) are accepted
 * when written and dropped; a folder lists them with the size the family gives so that a game
 * that looks for them finds them, and reading one fails as a missing file.
 *
 * The library was asynchronous: a call started an operation and a later sync call gave its
 * result. That shape is kept. A function does its work at once and holds the result, and
 * zgs_card_sync hands it over when the game's state machine asks. Results follow the
 * library's convention: zero or a positive value on success and a negative value on failure. */
#ifndef ENGINE_ZGS_CARD_H
#define ENGINE_ZGS_CARD_H

#include "zohar/zsv.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ZGS_CARD_NOT_FOUND (-4)
#define ZGS_CARD_FAILED (-5)
#define ZGS_CARD_TOO_MANY_FILES (-7)
#define ZGS_CARD_NO_CARD (-10)

/* The port that holds the card, and the type it reports (the console's own card). */
#define ZGS_CARD_PORT 0
#define ZGS_CARD_TYPE 2

/* The modes a file is opened in. */
#define ZGS_CARD_OPEN_READ 1
#define ZGS_CARD_OPEN_WRITE_CREATE 0x202

/* A file of a save folder beside the save block. */
typedef struct ZgsCardSideFile {
    const char *name;     /* with its leading separator, "/icon.sys" */
    uint32_t listed_size; /* the size a listing of the folder gives it */
} ZgsCardSideFile;

typedef struct ZgsCardFamily {
    const char *base;          /* with its leading separator; a folder is this and two digits */
    ZsvStore *(*store)(void);  /* null result: the family has no folders */
    const ZgsCardSideFile *side;
    int side_count;
    int read_only;             /* saves of another game: nothing is written or deleted */
} ZgsCardFamily;

typedef struct ZgsCardConfig {
    const ZgsCardFamily *families; /* the first is the game's own: its store decides whether a card is there */
    int family_count;
    int free_kilobytes;            /* the free space reported */
    void (*read_failed)(int slot, int size);
    void (*write_failed)(int slot, int size);
    /* The sections (zsv.h) to write beside a save block of the game's own family: fills out with at most
     * max of them and returns their count. Null, or 0, for none. */
    int (*sections)(int slot, const void *block, uint32_t size, ZsvSection *out, int max);
} ZgsCardConfig;

/* One entry of a listing: the time of the last write, the size and the name. */
typedef struct ZgsCardEntry {
    unsigned char second;
    unsigned char minute;
    unsigned char hour;
    unsigned char day;
    unsigned char month;
    unsigned short year;
    unsigned int size;
    char name[32];
} ZgsCardEntry;

/* Takes the configuration (kept by pointer) and closes every file. */
void zgs_card_init(const ZgsCardConfig *config);
/* Gives the result of the last card call: 1 with the result, or -1 when no call is waiting. */
int zgs_card_sync(int *result);

/* Reports the card in a port: its type, its free space in kilobytes, whether it is formatted. */
void zgs_card_get_info(int port, int *type, int *free_space, int *formatted);
/* Lists what matches pattern: a family's base and '*' lists its save folders, one entry for
 * each valid slot; a folder and "/*" lists the files of that folder. The result is the number
 * of entries. */
void zgs_card_get_dir(int port, const char *pattern, int max_entries, ZgsCardEntry *entries);
/* Opens a file. The result is its descriptor. */
void zgs_card_open(int port, const char *path, int mode);
void zgs_card_close(int descriptor);
/* Reads or writes the save block behind the descriptor. The result is the number of bytes. */
void zgs_card_read(int descriptor, void *buffer, int size);
void zgs_card_write(int descriptor, const void *buffer, int size);
/* Creates a save folder: succeeds when the slot is empty, ZGS_CARD_NOT_FOUND when it holds a save. */
void zgs_card_mkdir(int port, const char *path);
/* Deletes a file. Deleting the save block of a folder empties its slot. */
void zgs_card_delete(int port, const char *path);
/* The stores need no formatting and keep their saves: both succeed and change nothing. */
void zgs_card_format(int port);
void zgs_card_unformat(int port);

#ifdef __cplusplus
}
#endif

#endif
