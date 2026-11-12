#include "common.h"
#include "shared.h"
#include "main/xgl_cd.h"
#include "xgl_mc.h"
#include "main/xgl_mc.h"
#include "main/xgl_2.h"
#include "x1_detectors.h"
#include "x1_saves.h"
#include "zohar/zdbg_problems.h"
#include "zohar/zsv.h"

/* McRequestState.phase: what the next completed card call belongs to. */
#define MC_PHASE_IDLE 0
#define MC_PHASE_POLL_INFO 1  /* information of the polled card */
#define MC_PHASE_OPEN_CLOSE 2 /* open, then close, a file */
#define MC_PHASE_WRITE 3
#define MC_PHASE_READ 4
#define MC_PHASE_CREATE 5    /* create_sub2 steps */
#define MC_PHASE_DIRECTORY 6 /* directory listing */

/* Pending requests: a ring of eight entries. */
#define MC_QUEUE_SIZE 8
#define MC_QUEUE_MASK (MC_QUEUE_SIZE - 1)

/* Longest request path copied into a queue entry. */
#define MC_PATH_MAX 108

/* Size of the buffer the full path of a card file is built in. */
#define MC_FULL_PATH_SIZE 0x60

/* Map names are 16 double-byte characters plus a double-byte terminator. */
#define MC_MAP_NAME_CHARS 16

/* Entry limit for the save directory scan. */
#define MC_DIRECTORY_MAX_ENTRIES 100

/* Modes a card file is opened in. */
#define MC_OPEN_READ 1
#define MC_OPEN_WRITE_CREATE 0x202

/* x1_xglMcSetFullPath selectors. */
#define MC_PATH_FOLDER (-1)
#define MC_PATH_SAVE_DATA 0
#define MC_PATH_ICON_SYS 1
#define MC_PATH_ICON 2

/* The state machine uses both a word and per-card halfwords for the status. */
typedef struct McRequestState {
    unsigned char phase;
    unsigned char subphase;
    unsigned char next_card;
    union {
        int combined;
        short slots[2];
    } status;
    int descriptor;
    int card_type;
    int formatted;
} McRequestState;

/* The state and the buffer of the full path are stored together. */
typedef struct McRequestStorage {
    McRequestState state;
    char fullPath[MC_FULL_PATH_SIZE];
} McRequestStorage;

/* One queued memory-card request. The request routine fills the queue slot. */
typedef struct McRequestEntry {
    short card;
    short operation;
    int *result;
    int slot;
    void *buffer;
    int size;
    char path[MC_PATH_MAX + 1];
} McRequestEntry;

/* One entry of a directory listing: the time of the last write, the size and the name of a save folder. */
typedef struct McDirectoryEntry {
    unsigned char second;
    unsigned char minute;
    unsigned char hour;
    unsigned char day;
    unsigned char month;
    unsigned short year;
    unsigned int size;
    char name[32];
} McDirectoryEntry;

static void execute(McRequestEntry *request);
static int create_sub2(int result);

/* The complete save-data image, MC_SAVE_DATA_SIZE bytes, shared with the game's save code. */
unsigned char x1_SaveData[MC_SAVE_DATA_SIZE] = {0};

/* Every save folder is named with this text and the two digits of its slot. */
static char base_0_00491770[18] = "/BASLUS-20469Xeno";

static char n_1[10] = "/icon.sys";

/* The icon file's name on the card carries the game's title, which may not sit in the
 * program, so it is put together at start. */
static char n_2[14];
static void mc_icon_name_init(void) {
    /* Each letter is stored one step up the alphabet, and marked volatile so that the compiler
     * does not work the name out and put it into the program after all. */
    static const volatile char shifted[] = {'y', 'f', 'o', 'p', 't', 'b', 'h', 'b', 0};

    if (n_2[0] == 0) {
        char stem[sizeof(shifted)];
        int i;

        for (i = 0; shifted[i]; i++)
            stem[i] = shifted[i] - 1;
        stem[i] = 0;
        snprintf(n_2, sizeof(n_2), "/%s.ico", stem);
    }
}

static McRequestStorage mw;

static unsigned char queue_top;

static unsigned char queue_end;

static unsigned char mapNameBuffer[(MC_MAP_NAME_CHARS + 1) * 2];

static McRequestEntry queue[MC_QUEUE_SIZE];

/* The request in progress. */
static McRequestEntry savedMcRequest;

/* The listing of the directory request in progress. */
static McDirectoryEntry directoryEntries[MC_DIRECTORY_MAX_ENTRIES];

/*
 * The card.
 *
 * The functions below stand where the console's memory card library stood. The card they
 * present is the save store: one formatted card with free space in port 0, whose save
 * folders are the valid slots of the store, and an empty port 1.
 *
 * The library was asynchronous: a call started an operation and a later sync call gave its
 * result. That shape is kept. A card function does its work at once and holds the result,
 * and card_sync hands it over when the state machine asks, which is on the next
 * x1_xglMcMain call. Results follow the library's convention: zero or a positive value on
 * success and a negative value on failure. The game tests the sign, and CARD_NOT_FOUND
 * where a missing entry is not an error.
 */
#define CARD_NOT_FOUND (-4)
#define CARD_FAILED (-5)
#define CARD_TOO_MANY_FILES (-7)
#define CARD_NO_CARD (-10)

/* The port that holds the card. */
#define CARD_PORT 0

/* Free space reported, in kilobytes. A save takes 165 and there are 99 slots, so every
 * empty slot shows as free. */
#define CARD_FREE_KILOBYTES 0x10000

#define CARD_FILE_MAX 4

/* What a path on the card names. */
#define CARD_PATH_OTHER 0
#define CARD_PATH_FOLDER 1    /* a save folder */
#define CARD_PATH_SAVE_DATA 2 /* the save block of a folder */
#define CARD_PATH_ICON 3      /* one of the two icon files of a folder */

#define CARD_SECONDS_PER_DAY 86400u
/* Seconds from 1970-01-01 to 2000-01-01, the start of the game's own clock. */
#define CARD_CLOCK_BASE_SECONDS 946684800u

typedef struct CardFile {
    unsigned char kind; /* CARD_PATH_, or 0 when the descriptor is free */
    unsigned char writable;
    short slot;
} CardFile;

static CardFile cardFiles[CARD_FILE_MAX];
static int cardWaiting;
static int cardResult;

/* Ends a card call: its result is what the next card_sync gives. */
static void card_finish(int result) {
    cardResult = result;
    cardWaiting = 1;
}

/* Gives the result of the last card call. Returns 1 with the result, or -1 when no call is waiting. */
static int card_sync(int *result) {
    if (!cardWaiting) {
        return -1;
    }
    cardWaiting = 0;
    *result = cardResult;
    return 1;
}

static void card_init(void) {
    memset(cardFiles, 0, sizeof(cardFiles));
    cardWaiting = 0;
    cardResult = 0;
}

/* The store behind a port, or null when the port is empty. */
static ZsvStore *card_store(int port) {
    if (port != CARD_PORT) {
        return 0;
    }
    return x1_saves_store();
}

static int card_slot_valid(ZsvStore *store, int slot, ZsvSlotInfo *info) {
    ZsvSlotInfo local;

    if (info == 0) {
        info = &local;
    }
    return zsv_slot_info(store, slot, info) == Z_OK && info->state == ZSV_SLOT_VALID;
}

/* Writes the name of a slot's save folder, without the leading separator, and returns its length. */
static int card_folder_name(int slot, char *name) {
    const char *source = base_0_00491770 + 1;
    int length = 0;

    while (*source != 0) {
        name[length++] = *source++;
    }
    name[length++] = '0' + (slot / 10) % 10;
    name[length++] = '0' + slot % 10;
    name[length] = 0;
    return length;
}

/* Tells what a full path names and which slot it belongs to. */
static int card_resolve(ZsvStore *store, const char *path, int *slot) {
    char folder[32];
    int length;
    int number;
    const char *rest;

    length = (int)strlen(base_0_00491770);
    if (strncmp(path, base_0_00491770, length) != 0) {
        return CARD_PATH_OTHER;
    }
    rest = path + length;
    if (rest[0] < '0' || rest[0] > '9' || rest[1] < '0' || rest[1] > '9') {
        return CARD_PATH_OTHER;
    }
    number = (rest[0] - '0') * 10 + (rest[1] - '0');
    if (number >= zsv_slot_count(store)) {
        return CARD_PATH_OTHER;
    }
    *slot = number;
    rest += 2;
    if (rest[0] == 0) {
        return CARD_PATH_FOLDER;
    }
    if (rest[0] != '/') {
        return CARD_PATH_OTHER;
    }
    card_folder_name(number, folder);
    if (strcmp(rest + 1, folder) == 0) {
        return CARD_PATH_SAVE_DATA;
    }
    if (strcmp(rest, n_1) == 0 || strcmp(rest, n_2) == 0) {
        return CARD_PATH_ICON;
    }
    return CARD_PATH_OTHER;
}

/* Splits a time of the store, seconds since 1970, into the date and time of a directory entry. */
static void card_entry_time(McDirectoryEntry *entry, x1_u64 seconds) {
    x1_u64 days;
    x1_u64 era;
    x1_u64 year;
    unsigned int in_day;
    unsigned int day_of_era;
    unsigned int year_of_era;
    unsigned int day_of_year;
    unsigned int month_index;

    /* The game's clock starts in 2000 and cannot express an earlier time. */
    if (seconds < CARD_CLOCK_BASE_SECONDS) {
        seconds = CARD_CLOCK_BASE_SECONDS;
    }
    days = seconds / CARD_SECONDS_PER_DAY;
    in_day = (unsigned int)(seconds % CARD_SECONDS_PER_DAY);
    entry->hour = in_day / 3600;
    entry->minute = in_day / 60 % 60;
    entry->second = in_day % 60;

    /* Years are counted from March, in eras of 400 years, so that the leap day comes last. */
    days += 719468;
    era = days / 146097;
    day_of_era = (unsigned int)(days - era * 146097);
    year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
    day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
    month_index = (5 * day_of_year + 2) / 153;
    year = era * 400 + year_of_era;
    entry->day = day_of_year - (153 * month_index + 2) / 5 + 1;
    if (month_index < 10) {
        entry->month = month_index + 3;
    } else {
        entry->month = month_index - 9;
        year++;
    }
    entry->year = (unsigned short)year;
}

/* Reports the card in a port: its type, its free space in kilobytes and whether it is formatted. */
static void card_get_info(int port, int *type, int *free_space, int *formatted) {
    int present = card_store(port) != 0;

    if (type != 0) {
        *type = present ? MC_TYPE_PS2 : 0;
    }
    if (free_space != 0) {
        *free_space = present ? CARD_FREE_KILOBYTES : 0;
    }
    if (formatted != 0) {
        *formatted = present;
    }
    card_finish(present ? 0 : CARD_NO_CARD);
}

/*
 * Lists the save folders that match pattern, the folder name with '*' for the slot digits:
 * one entry for each valid slot of the store. The result is the number of entries.
 */
static void card_get_dir(int port, const char *pattern, int max_entries, McDirectoryEntry *entries) {
    ZsvStore *store = card_store(port);
    ZsvSlotInfo info;
    int length;
    int count;
    int slot;

    if (store == 0) {
        card_finish(CARD_NO_CARD);
        return;
    }
    length = (int)strlen(base_0_00491770);
    count = 0;
    if (strncmp(pattern, base_0_00491770, length) == 0 && pattern[length] == '*' && pattern[length + 1] == 0) {
        for (slot = 0; slot < zsv_slot_count(store) && count < max_entries; slot++) {
            if (!card_slot_valid(store, slot, &info)) {
                continue;
            }
            memset(&entries[count], 0, sizeof(entries[count]));
            card_folder_name(slot, entries[count].name);
            card_entry_time(&entries[count], info.write_time);
            entries[count].size = info.size;
            count++;
        }
    }
    card_finish(count);
}

/* Opens a file of the card. The result is its descriptor. */
static void card_open(int port, const char *path, int mode) {
    ZsvStore *store = card_store(port);
    int slot = 0;
    int kind;
    int descriptor;

    if (store == 0) {
        card_finish(CARD_NO_CARD);
        return;
    }
    kind = card_resolve(store, path, &slot);
    switch (kind) {
    case CARD_PATH_SAVE_DATA:
        if (mode == MC_OPEN_READ && !card_slot_valid(store, slot, 0)) {
            card_finish(CARD_NOT_FOUND);
            return;
        }
        break;
    case CARD_PATH_ICON:
        /* The icon files were for the console's own browser. Writes are accepted and dropped, so nothing is there to
         * read. */
        if (mode == MC_OPEN_READ) {
            card_finish(CARD_NOT_FOUND);
            return;
        }
        break;
    default:
        /* The store holds save slots only. */
        card_finish(mode == MC_OPEN_READ ? CARD_NOT_FOUND : CARD_FAILED);
        return;
    }
    for (descriptor = 0; descriptor < CARD_FILE_MAX; descriptor++) {
        if (cardFiles[descriptor].kind == 0) {
            cardFiles[descriptor].kind = kind;
            cardFiles[descriptor].writable = mode != MC_OPEN_READ;
            cardFiles[descriptor].slot = slot;
            card_finish(descriptor);
            return;
        }
    }
    card_finish(CARD_TOO_MANY_FILES);
}

static CardFile *card_file(int descriptor) {
    if (descriptor < 0 || descriptor >= CARD_FILE_MAX || cardFiles[descriptor].kind == 0) {
        return 0;
    }
    return &cardFiles[descriptor];
}

static void card_close(int descriptor) {
    CardFile *file = card_file(descriptor);

    if (file == 0) {
        card_finish(CARD_FAILED);
        return;
    }
    file->kind = 0;
    card_finish(0);
}

/* Reads the save block of the slot behind the descriptor. The result is the number of bytes read. */
static void card_read(int descriptor, void *buffer, int size) {
    CardFile *file = card_file(descriptor);
    ZsvStore *store = card_store(CARD_PORT);
    ZsvSlotInfo info;
    void *block;
    int read;

    if (file == 0 || store == 0 || file->kind != CARD_PATH_SAVE_DATA || file->writable || size < 0 ||
        !card_slot_valid(store, file->slot, &info)) {
        card_finish(CARD_FAILED);
        return;
    }
    if ((unsigned int)size == info.size) {
        if (zsv_slot_read(store, file->slot, buffer, info.size) != Z_OK) {
            x1_detect_save_read_failed(file->slot, size);
            card_finish(CARD_FAILED);
            return;
        }
        card_finish(size);
        return;
    }
    /* The store reads whole blocks. A request of another size gets the part that both hold. */
    block = malloc(info.size ? info.size : 1);
    if (block == 0 || zsv_slot_read(store, file->slot, block, info.size) != Z_OK) {
        if (block != 0)
            x1_detect_save_read_failed(file->slot, size);
        free(block);
        card_finish(CARD_FAILED);
        return;
    }
    read = (unsigned int)size < info.size ? size : (int)info.size;
    memcpy(buffer, block, read);
    free(block);
    card_finish(read);
}

/* Writes the save block of the slot behind the descriptor. The result is the number of bytes written. */
static void card_write(int descriptor, const void *buffer, int size) {
    CardFile *file = card_file(descriptor);
    ZsvStore *store = card_store(CARD_PORT);

    if (file == 0 || store == 0 || !file->writable || size < 0) {
        card_finish(CARD_FAILED);
        return;
    }
    if (file->kind == CARD_PATH_SAVE_DATA && zsv_slot_write(store, file->slot, buffer, size) != Z_OK) {
        zdbg_report_save_failed("the save of slot %d (%d bytes) cannot be written", file->slot, size);
        card_finish(CARD_FAILED);
        return;
    }
    card_finish(size);
}

/* Creates a save folder. A folder exists when its slot holds a save. */
static void card_mkdir(int port, const char *path) {
    ZsvStore *store = card_store(port);
    int slot = 0;

    if (store == 0) {
        card_finish(CARD_NO_CARD);
    } else if (card_resolve(store, path, &slot) != CARD_PATH_FOLDER) {
        card_finish(CARD_FAILED);
    } else {
        card_finish(card_slot_valid(store, slot, 0) ? CARD_NOT_FOUND : 0);
    }
}

/* Deletes a file of the card. Deleting the save block of a folder empties its slot. */
static void card_delete(int port, const char *path) {
    ZsvStore *store = card_store(port);
    int slot = 0;

    if (store == 0) {
        card_finish(CARD_NO_CARD);
        return;
    }
    switch (card_resolve(store, path, &slot)) {
    case CARD_PATH_SAVE_DATA:
        switch (zsv_slot_delete(store, slot)) {
        case Z_OK: card_finish(0); break;
        case Z_ERROR_NOT_FOUND: card_finish(CARD_NOT_FOUND); break;
        default: card_finish(CARD_FAILED); break;
        }
        break;
    case CARD_PATH_ICON: card_finish(0); break;
    default: card_finish(CARD_NOT_FOUND); break;
    }
}

/* The store needs no formatting and keeps its saves when asked to unformat: both succeed and change nothing. */
static void card_format(int port) {
    card_finish(card_store(port) != 0 ? 0 : CARD_NO_CARD);
}

static void card_unformat(int port) {
    card_finish(card_store(port) != 0 ? 0 : CARD_NO_CARD);
}

/*
 * Queues a memory-card request for card in the next free slot and copies its
 * arguments there. result receives the outcome. Paths are copied up to
 * MC_PATH_MAX bytes.
 */
int x1_xglMcRequest(int card, int operation, const McRequestArguments *arguments, int *result) {
    int entry_index = queue_end;
    McRequestEntry *entry;
    int copied;

    *result = 0;
    entry = &queue[entry_index];
    entry->card = card;
    entry->result = result;
    entry->operation = operation;
    switch (operation) {
    case MC_REQUEST_FREE_SPACE:
    case MC_REQUEST_FORMAT:
    case MC_REQUEST_UNFORMAT: break;
    case MC_REQUEST_DIRECTORY:
    case MC_REQUEST_LOAD:
    case MC_REQUEST_SAVE:
    case MC_REQUEST_CREATE:
        entry->slot = arguments->slot;
        entry->buffer = arguments->buffer;
        entry->size = arguments->size;
        break;
    case MC_REQUEST_PATH_EXISTS:
    case MC_REQUEST_LOAD_PATH:
    case MC_REQUEST_SAVE_PATH:
        entry->slot = arguments->slot;
        entry->buffer = arguments->buffer;
        entry->size = arguments->size;
        copied = 0;
        if (arguments->path != 0) {
            while (copied < MC_PATH_MAX && arguments->path[copied] != 0) {
                entry->path[copied] = arguments->path[copied];
                copied++;
            }
        }
        entry->path[copied] = 0;
        break;
    }
    queue_end = (entry_index + 1) & MC_QUEUE_MASK;
    return 0;
}

int x1_xglMcGetState(void) {
    return mw.state.status.combined;
}

/* Clears the request queue and the request phase, and resets the map name. */
void x1_xglMcReset(void) {
    queue_top = 0;
    queue_end = 0;
    x1_xglMcSetMapName(0, 0);
    mw.state.phase = MC_PHASE_IDLE;
}

/*
 * Converts one EUC-JP double-byte character to Shift-JIS in place: hi and
 * lo hold the character's lead and trail byte, EUC-encoded on entry and
 * Shift-JIS on return. Called from xglMcSetMapName while building a memory
 * card map name.
 */
static void xglMcEUC2SJIS(u8 *hi, u8 *lo) {
    u32 hi_byte;
    int lo_byte;
    u8 sjis_hi;
    u8 sjis_lo;

    hi_byte = ((*hi) + 0x80) & 0xFF;
    lo_byte = ((*lo) + 0x80) & 0xFF;
    sjis_hi = hi_byte;
    if (sjis_hi & 1) {
        lo_byte = lo_byte + 0x1F;
        sjis_hi = (sjis_hi >> 1) + 0x71;
    } else {
        lo_byte = lo_byte + 0x7D;
        sjis_hi = (sjis_hi >> 1) + 0x70;
    }
    sjis_lo = lo_byte & 0xFF;
    if (sjis_hi >= 0xA0U) {
        sjis_hi = (sjis_hi + 0x40) & 0xFF;
    }
    if (sjis_lo >= 0x7FU) {
        sjis_lo = (sjis_lo + 1) & 0xFF;
    }
    if ((sjis_hi == 0x87) && (sjis_lo == 0x54)) {
        sjis_hi = 0x82;
        sjis_lo = 0x50;
    }
    *hi = sjis_hi;
    *lo = sjis_lo;
}

/*
 * Fills mapNameBuffer with the Shift-JIS map name made from the two EUC-JP names:
 * the primary name, a 0x8145 separator when the secondary name also fits, the
 * secondary name, then zero characters up to MC_MAP_NAME_CHARS + 1 entries.
 */
void x1_xglMcSetMapName(const unsigned char *primary_euc_name, const unsigned char *secondary_euc_name) {
    const unsigned char *primary;
    unsigned char *destination;
    int character_count;
    unsigned char lead;
    unsigned char trail;

    primary = primary_euc_name;
    destination = mapNameBuffer;
    character_count = 0;

    /* Primary name, converted up to the character limit. */
    if (primary != 0) {
        lead = primary[0];
        if (lead != 0) {
            do {
                trail = primary[1];
                primary += 2;
                xglMcEUC2SJIS(&lead, &trail);
                character_count++;
                destination[0] = lead;
                destination[1] = trail;
                destination += 2;
                if (character_count >= MC_MAP_NAME_CHARS) {
                    break;
                }
                lead = ((const volatile unsigned char *)primary)[0];
            } while (lead != 0);
        }

        if ((character_count < MC_MAP_NAME_CHARS) && (secondary_euc_name != 0) &&
            (((const signed char *)secondary_euc_name)[0] != 0)) {
            destination[0] = 0x81;
            destination[1] = 0x45;
            destination += 2;
            character_count++;
        }
    }

    /* Secondary name, converted into the room left. */
    if ((secondary_euc_name != 0) && (character_count < MC_MAP_NAME_CHARS)) {
        lead = secondary_euc_name[0];
        if (lead != 0) {
            do {
                trail = secondary_euc_name[1];
                secondary_euc_name += 2;
                xglMcEUC2SJIS(&lead, &trail);
                character_count++;
                destination[0] = lead;
                destination[1] = trail;
                destination += 2;
                if (character_count >= MC_MAP_NAME_CHARS) {
                    break;
                }
                lead = secondary_euc_name[0];
            } while (lead != 0);
        }
    }

    /* Zero-fill the rest of the buffer. */
    while (character_count < MC_MAP_NAME_CHARS + 1) {
        destination[0] = 0;
        destination[1] = 0;
        destination += 2;
        character_count++;
    }
}

/* Writes the slot number (slot + 1) as two digit codes starting at 'O', at buffer[227] and buffer[229]. */
void x1_xglMcWriteMapName(char *buffer, int slot) {
    int value = slot + 1;
    int digit = value % 10;

    buffer[229] = digit + 'O';
    value /= 10;
    buffer[227] = value % 10 + 'O';
}

/*
 * Builds the path in mw.fullPath from the base name and card (two digits, or '*'
 * when card is negative). selector 0 repeats the prefix, 1 appends /icon.sys,
 * 2 appends /xenosaga.ico and -1 ends the path. With a name, selector is not used:
 * '/' and the name are appended, cut at the end of the buffer. Returns mw.fullPath.
 */
static char *set_full_path(int card, int selector, const char *name) {
    char *dest;
    const char *source;
    const char *prefix_end;
    const char *limit;

    dest = mw.fullPath;
    source = base_0_00491770;
    while ((*dest = *source) != 0) {
        dest++;
        source++;
    }

    if (card < 0) {
        *dest = '*';
        dest++;
    } else {
        dest[1] = '0' + card % 10;
        dest[0] = '0' + (card / 10) % 10;
        dest += 2;
    }

    if (name != 0) {
        limit = mw.fullPath + MC_FULL_PATH_SIZE - 1;
        *dest = '/';
        dest++;
        while (dest < limit && *name != 0) {
            *dest = *name;
            dest++;
            name++;
        }
        *dest = 0;
        return mw.fullPath;
    }

    switch (selector) {
    case MC_PATH_SAVE_DATA:
        prefix_end = dest;
        for (source = mw.fullPath; source != prefix_end; source++) {
            *dest = *source;
            dest++;
        }
        *dest = 0;
        break;
    case MC_PATH_ICON_SYS:
        source = n_1;
        while ((*dest = *source) != 0) {
            dest++;
            source++;
        }
        break;
    case MC_PATH_ICON:
        source = n_2;
        while ((*dest = *source) != 0) {
            dest++;
            source++;
        }
        break;
    default: *dest = 0; break;
    }
    return mw.fullPath;
}

char *x1_xglMcSetFullPath(int card, int selector) {
    return set_full_path(card, selector, 0);
}

/* Starts a queued request: issues the first memory-card call for it and sets the phase its completion is handled in. */
static void execute(McRequestEntry *request) {
    int command = request->operation;

    /* Each case issues one card call and sets the phase its completion uses. */
    switch (command) {
    case MC_REQUEST_FREE_SPACE: card_get_info(request->card, 0, request->result, 0); return;
    case MC_REQUEST_DIRECTORY:
        if (request->slot == -1) {
            x1_xglMcSetFullPath(-1, MC_PATH_FOLDER);
            card_get_dir(request->card, mw.fullPath, MC_DIRECTORY_MAX_ENTRIES, directoryEntries);
            mw.state.phase = MC_PHASE_DIRECTORY;
            return;
        }
        x1_xglMcSetFullPath(request->slot, MC_PATH_SAVE_DATA);
        card_open(request->card, mw.fullPath, MC_OPEN_READ);
        mw.state.phase = MC_PHASE_OPEN_CLOSE;
        return;
    case MC_REQUEST_PATH_EXISTS:
        set_full_path(0, 0, request->path);
        card_open(request->card, mw.fullPath, MC_OPEN_READ);
        mw.state.phase = MC_PHASE_OPEN_CLOSE;
        return;
    case MC_REQUEST_LOAD_PATH:
    case MC_REQUEST_SAVE_PATH:
        set_full_path(0, 0, request->path);
        if (request->operation == MC_REQUEST_SAVE_PATH) {
            card_open(request->card, mw.fullPath, MC_OPEN_WRITE_CREATE);
            mw.state.phase = MC_PHASE_WRITE;
        } else {
            card_open(request->card, mw.fullPath, MC_OPEN_READ);
            mw.state.phase = MC_PHASE_READ;
        }
        mw.state.subphase = 0;
        return;
    case MC_REQUEST_CREATE:
        x1_xglMcSetFullPath(request->slot, MC_PATH_FOLDER);
        card_mkdir(request->card, mw.fullPath);
        mw.state.subphase = 0;
        mw.state.phase = MC_PHASE_CREATE;
        return;
    case MC_REQUEST_SAVE:
        x1_xglMcSetFullPath(request->slot, MC_PATH_SAVE_DATA);
        card_open(request->card, mw.fullPath, MC_OPEN_WRITE_CREATE);
        mw.state.subphase = 0;
        mw.state.phase = MC_PHASE_WRITE;
        return;
    case MC_REQUEST_LOAD:
        x1_xglMcSetFullPath(request->slot, MC_PATH_SAVE_DATA);
        card_open(request->card, mw.fullPath, MC_OPEN_READ);
        mw.state.subphase = 0;
        mw.state.phase = MC_PHASE_READ;
        return;
    case MC_REQUEST_FORMAT: card_format(request->card); return;
    case MC_REQUEST_UNFORMAT: card_unformat(request->card); return;
    default: return;
    }
}

/*
 * Steps the save-folder creation: delete the old save data, then open, write and close the
 * two icon files. Returns 1 when the sequence is finished, -1 on error and 0 while steps
 * remain. The caller's result counts the steps done, which the save screen shows as a gauge.
 *
 * The icon files described the save to the console's own browser and were written from the
 * template in the request's buffer. The card accepts and drops them, so the template is not
 * read here and the request needs no buffer.
 */
static int create_sub2(int result) {
    int slot = savedMcRequest.slot;

    if (mw.state.subphase < 2 && (result >= 0 || result == CARD_NOT_FOUND)) {
        if (mw.state.subphase == 0) {
            x1_xglMcSetFullPath(slot, MC_PATH_SAVE_DATA);
            card_delete(savedMcRequest.card, mw.fullPath);
        } else {
            x1_xglMcSetFullPath(slot, MC_PATH_ICON_SYS);
            card_open(savedMcRequest.card, mw.fullPath, MC_OPEN_WRITE_CREATE);
        }
    } else {
        /* Subphases: 2 writes the system icon file, 3 closes it, 4 opens the icon file, 5 writes it, 6 closes it. */
        if (result < 0)
            goto store_error;
        switch (mw.state.subphase) {
        case 0:
        case 1:
        case 2:
            mw.state.descriptor = result;
            card_write(mw.state.descriptor, 0, MC_ICON_SYS_SIZE);
            break;
        case 3: card_close(mw.state.descriptor); break;
        case 4:
            x1_xglMcSetFullPath(slot, MC_PATH_ICON);
            card_open(savedMcRequest.card, mw.fullPath, MC_OPEN_WRITE_CREATE);
            break;
        case 5:
            mw.state.descriptor = result;
            /* Each save folder animated its icon at a random speed. The speed is not needed, but the draw
             * from the game's random sequence is kept so that the sequence stays the original's. */
            (void)x1_xglFRand();
            card_write(mw.state.descriptor, 0, 0);
            break;
        case 6: card_close(mw.state.descriptor); return 1;
        default: break;
        }
    }
    mw.state.subphase++;
    *savedMcRequest.result = mw.state.subphase;
    return 0;

store_error:
    *savedMcRequest.result = result;
    return -1;
}

/*
 * Advances the memory-card state machine once per call: completes the current
 * phase from the result of its card call, then starts the next queued request or
 * polls the next card. Returns the card status.
 *
 * A request never completes inside x1_xglMcRequest. Each card call of a request ends
 * on the call of this function after the one that started it, so a request takes as
 * many calls as it has card calls and the callers see MC_STATUS_BUSY_BOTH in between,
 * as they did on the console. No call waits.
 */
int x1_xglMcMain(void) {
    XglClock clock;
    int result;
    short *status;
    unsigned char *slots;
    McDirectoryEntry *directory;
    unsigned int latest;
    unsigned int timestamp;
    int latest_slot;
    int digits_at;
    int index;
    int slot;
    int created;
    int card_type;
    unsigned char card;
    McRequestEntry *request;

    if (card_sync(&result) == -1) {
        result = 0;
    }
    /* Each phase handles the completion of the call it started. */
    switch (mw.state.phase) {
    case MC_PHASE_POLL_INFO:
        if (queue_end == queue_top) {
            status = &mw.state.status.slots[mw.state.descriptor];
            switch (mw.state.card_type) {
            case MC_TYPE_PS1: *status = MC_STATUS_PS1_CARD; break;
            case MC_TYPE_PS2: *status = MC_STATUS_READY; break;
            case MC_TYPE_POCKETSTATION: *status = MC_STATUS_POCKETSTATION; break;
            default: *status = MC_STATUS_NONE; break;
            }
            /* These two results told that the card had been exchanged. The store's card never is. */
            if (result == -1 || result == -2) {
                *status = MC_STATUS_ERROR;
            } else {
                card_type = mw.state.card_type;
                if (card_type == MC_TYPE_PS2 && result == 0 && mw.state.formatted == 0)
                    *status = MC_STATUS_UNFORMATTED;
            }
        }
        mw.state.phase = MC_PHASE_IDLE;
    /* Idle, also reached after a finished info poll. Start a queued request or poll the next card. */
    case MC_PHASE_IDLE:
        if (queue_end != queue_top) {
            request = &queue[queue_top];
            savedMcRequest = *request;
            execute(&savedMcRequest);
            queue_top = (queue_top + 1) & MC_QUEUE_MASK;
            return MC_STATUS_BUSY_BOTH;
        }
        card = mw.state.next_card & 1;
        mw.state.descriptor = card;
        card_get_info(card, &mw.state.card_type, 0, &mw.state.formatted);
        mw.state.phase = MC_PHASE_POLL_INFO;
        mw.state.next_card ^= 1;
        break;
    case MC_PHASE_OPEN_CLOSE:
        *savedMcRequest.result = result;
        mw.state.phase = MC_PHASE_IDLE;
        if (result < 0)
            break;
        card_close(result);
        return MC_STATUS_BUSY_BOTH;
    case MC_PHASE_DIRECTORY:
        /* Clear the slot table, then mark each listed save's slot and record the latest save. */
        *savedMcRequest.result = result;
        slots = savedMcRequest.buffer;
        for (index = MC_LATEST_SLOT_INDEX; index >= 0; index--) {
            slots[index] = 0;
        }
        if (result > 0) {
            latest = 0;
            index = 0;
            latest_slot = 0;
            directory = directoryEntries;
            /* The slot is the two digits that end the folder name: '0' * 11 is 528. */
            digits_at = (int)strlen(base_0_00491770) - 1;
            while (index < result) {
                slot = directory->name[digits_at] * 10 + directory->name[digits_at + 1] - 528;
                slots[slot] = 1;
                clock.year = directory->year;
                clock.month = directory->month;
                clock.day = directory->day;
                clock.hour = directory->hour;
                clock.minute = directory->minute;
                clock.second = directory->second;
                clock.status = 0;
                timestamp = x1_xglClockDayTime2UInt(&clock);
                if (latest < timestamp) {
                    latest = timestamp;
                    latest_slot = slot;
                }
                index++;
                directory++;
            }
            slots[MC_LATEST_SLOT_INDEX] = latest_slot;
        }
        mw.state.phase = MC_PHASE_IDLE;
        break;
    case MC_PHASE_CREATE:
        created = create_sub2(result);
        if (created == 0)
            return MC_STATUS_BUSY_BOTH;
        mw.state.phase = MC_PHASE_IDLE;
        if (created < 0)
            mw.state.status.combined = MC_STATUS_BUSY_BOTH;
        break;
    case MC_PHASE_WRITE:
    case MC_PHASE_READ:
        if (result >= 0) {
            if (mw.state.subphase == 0) {
                mw.state.descriptor = result;
                switch (mw.state.phase) {
                case MC_PHASE_WRITE: card_write(result, savedMcRequest.buffer, savedMcRequest.size); break;
                case MC_PHASE_READ: card_read(result, savedMcRequest.buffer, savedMcRequest.size); break;
                }
                mw.state.subphase = 1;
                return MC_STATUS_BUSY_BOTH;
            }
            card_close(mw.state.descriptor);
        } else {
            /* The open, or the read or write, failed. */
            *savedMcRequest.result = result;
            if (mw.state.subphase != 0)
                card_close(mw.state.descriptor);
            mw.state.status.combined = MC_STATUS_BUSY_BOTH;
        }
        mw.state.phase = MC_PHASE_IDLE;
        break;
    }
    /* The status of the request that ended, even with requests still queued: the next call
     * starts the next one. A save shows READY for one call between its SAVE and FREE_SPACE
     * requests, which file.c's save step expects (its second substate). */
    return mw.state.status.combined;
}

int x1_xglMcQueued(void) {
    return queue_end != queue_top;
}

/*
 * Loads size bytes of the file at path into buffer, waiting for each card call.
 * Returns the bytes read, or a negative error.
 */
int x1_xglMcEasyLoad(const char *path, void *buffer, int size) {
    int formatted = 0;
    int result = 0;
    int descriptor;
    int read_result;

    card_get_info(CARD_PORT, 0, 0, &formatted);
    card_sync(&result);
    if (formatted == 0) {
        return -1;
    }
    if (result < -1) {
        return result;
    }

    card_open(CARD_PORT, path, MC_OPEN_READ);
    card_sync(&result);
    descriptor = result;
    if (descriptor < 0) {
        return descriptor;
    }

    card_read(descriptor, buffer, size);
    card_sync(&result);
    read_result = result;
    if (read_result < 0) {
        card_close(descriptor);
        card_sync(&result);
        return read_result;
    }

    card_close(descriptor);
    card_sync(&result);
    if (result < 0) {
        return result;
    }
    return read_result;
}

/* Writes size bytes from buffer to a file at path, waiting for each card call. Returns 0, or -1 on failure. */
int x1_xglMcEasySave(const char *path, const void *buffer, int size) {
    int formatted = 0;
    int result = 0;
    int descriptor;
    int write_result;

    card_get_info(CARD_PORT, 0, 0, &formatted);
    card_sync(&result);
    if (result < -1 || formatted == 0) {
        return -1;
    }

    card_open(CARD_PORT, path, MC_OPEN_WRITE_CREATE);
    card_sync(&result);
    descriptor = result;
    if (descriptor < 0) {
        return -1;
    }

    card_write(descriptor, buffer, size);
    card_sync(&result);
    write_result = result;

    card_close(descriptor);
    card_sync(&result);
    return write_result >= 0 && result >= 0 ? 0 : -1;
}

/* Resets the card layer and the request queue. */
void x1_xglMcInitial(void) {
    mc_icon_name_init();
    card_init();
    x1_xglMcReset();
}
