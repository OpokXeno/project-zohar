#include "common.h"
#include "shared.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_mc_request.h"
#include "engine/zgs_card.h"
#include "x3_release.h"
#include "x3_save_picture.h"
#include "x3_saves.h"
#include "zohar/zdbg_problems.h"
#include <stdint.h>

unsigned int x3_xglClockDayTime2UInt(XglClock *clock_time);

/* xglMcRequest commands (the callers in yajima_test.c use the same values). */
#define MC_REQ_FREE_SPACE 1
#define MC_REQ_EXIST 2
#define MC_REQ_LIST 3
#define MC_REQ_LOAD 4
#define MC_REQ_SAVE 5
#define MC_REQ_CREATE 6
#define MC_REQ_FORMAT 7
#define MC_REQ_CHECK_OLD 8
#define MC_REQ_UNFORMAT 9
/* The request queue holds 16 entries. */
#define MC_QUEUE_MASK 0xF

/* One queued request (xglMcQueue). The buffer is a real pointer. */
typedef struct McQueueEntry {
    short port;
    short command;
    int *callerResult;
    int file;
    void *bufferAddress;
    int contentsSize;
    int (*callback)(int code, void *work);
} McQueueEntry;

static unsigned char xglMcQueueTop;
static unsigned char xglMcQueueEnd;
static McQueueEntry xglMcQueue[16];

/* One entry of a listing. */
typedef ZgsCardEntry McDirectoryEntry;
/* Entries of the directory read that checks for icon.sys after a read or write request. */
#define MC_ICON_CHECK_ENTRIES 6

/* The state of the memory-card service. */
typedef struct XglMcCardState {
    unsigned char requestPhase; /* phase of the request state machine */
    unsigned char substate;     /* step inside the current state, cleared per request */
    unsigned char next_card;    /* bit 0 is the memory card slot the next status poll asks about */
    union {
        int combined;           /* the status word xglMcGetState returns */
        short perCardStatus[2]; /* one MC_STATUS_* halfword per card */
    } card_status;
    int fileDescriptor; /* the open file, or the card of a status poll */
    int card_type;      /* the card's type */
    int formatted;      /* the card's format flag */
    int create_index;   /* progress of the create request */
    unsigned char selector;         /* save number the search starts from (the nearest wanted one is taken) */
    unsigned char saveNumber;       /* save number (folder suffix 00..99) chosen by the search */
    unsigned char cardSearchStatus;
    char full_path[0x60];           /* full path of the current request (xglMcBuildPath) */
    McQueueEntry activeRequest;     /* the request being worked on; the card search reuses its file number as
                                     * the search mode (0..3) and bufferAddress as the work buffer */
    McIconSys icon;                 /* icon.sys contents kept by the create request */
    McDirectoryEntry iconCheckDirectory[MC_ICON_CHECK_ENTRIES]; /* the directory table of the icon.sys check */
} XglMcCardState;

static XglMcCardState xglMcCardState;

/* Save numbers xglMcBuildPath does not print as digits. */
#define MC_SAVE_NUMBER_NONE (-2)
#define MC_SAVE_NUMBER_ANY (-1)
/* Selectors of xglMcBuildPath: 1..5 are file names. The original also took the address of a name, only
 * ever the one of "*". That name is the code MC_PATH_ALL here, so no address travels in an integer. */
#define MC_PATH_REPEAT 0
#define MC_PATH_END (-1)
#define MC_PATH_ALL (-2)

/* File names of selectors 1..5: /icon.sys, /system.ico, /copy.ico, /delete.ico, /dummy.bin. */
static const char xglMcIconSysName[] = "/icon.sys";
static const char xglMcSystemIconName[] = "/system.ico";
static const char xglMcCopyIconName[] = "/copy.ico";
static const char xglMcDeleteIconName[] = "/delete.ico";
static const char xglMcDummyFileName[] = "/dummy.bin";
static const char *const xglMcFileNames[6] = {0, xglMcIconSysName, xglMcSystemIconName, xglMcCopyIconName,
                                              xglMcDeleteIconName, xglMcDummyFileName};

/* xglMcCardState.requestPhase while a request runs (set by xglMcStartQueuedRequest). */
#define MC_STATE_OPEN_CLOSE 2
#define MC_STATE_WRITE 3
#define MC_STATE_READ 4
#define MC_STATE_CREATE 5
#define MC_STATE_EXIST_SCAN 6
#define MC_STATE_LIST 7
#define MC_STATE_CHECK_OLD 8
/* The modes a card file is opened in and the directory read size. */
#define MC_OPEN_READ 1
#define MC_OPEN_WRITE_CREATE 0x202
#define MC_DIRECTORY_MAX_ENTRIES 100
/* Entries a directory scan of one card's folder reads (xglMcStartDirectoryScan). */
#define MC_SCAN_ENTRIES 0x10
/* Entries of a list / check-old work buffer's slot table, one per save number (McScanWork.folderState). */
#define MC_SLOT_COUNT 100
/* A listing writes its entry table into the request's work buffer, behind the MC_SLOT_COUNT slot
 * bytes rounded up to 64 bytes (the original rounded the address, of a buffer aligned to 64). */
#define MC_DIRECTORY_TABLE(work) ((McDirectoryEntry *)((unsigned char *)(work) + ((MC_SLOT_COUNT + 0x3F) & ~0x3F)))

/* The game's own folder, and the save folders of the check-old search, one per search mode
 * (xglMcCardState.activeRequest.file): /BISLPS-29002Xeno, /BISLPS-29005Xeno, /BISLPS-25353 and
 * /BASLUS-20892Xeno2 (Episode II). */
static const char xglMcBasePath[] = "/BASLUS-21389Xeno3";
static const char xglMcBasePathJapan[] = "/BISLPS-25640Xeno3";
static const char xglMcSaveDirBislps29002[] = "/BISLPS-29002Xeno";
static const char xglMcSaveDirBislps29005[] = "/BISLPS-29005Xeno";
static const char xglMcSaveDirBislps25353[] = "/BISLPS-25353";
static const char xglMcSaveDirBaslus20892[] = "/BASLUS-20892Xeno2";
static const char xglMcSaveDirBislps25368[] = "/BISLPS-25368Xeno2";
static const char *const xglMcBasePaths[4] = {xglMcSaveDirBislps29002, xglMcSaveDirBislps29005,
                                              xglMcSaveDirBislps25353, xglMcSaveDirBaslus20892};
static const char *const xglMcBasePathsJapan[4] = {xglMcSaveDirBislps29002, xglMcSaveDirBislps29005,
                                                   xglMcSaveDirBislps25353, xglMcSaveDirBislps25368};

static const char *mcBasePath(void) {
    return x3_release_is_japanese() ? xglMcBasePathJapan : xglMcBasePath;
}

static const char *mcOldBasePath(int mode) {
    return x3_release_is_japanese() ? xglMcBasePathsJapan[mode] : xglMcBasePaths[mode];
}

/*
 * The card the game sees (engine/zgs_card.h): one formatted card in port 0. Its save folders are
 * the valid slots of the game's own store, each listing the icon files the original wrote
 * beside the save, and those of Episode II's store, which the check for Episode II clear data reads. The
 * port keeps no saves of the other three folders the original looked for.
 */
#define CARD_FREE_KILOBYTES 0x10000

static void card_read_failed(int slot, int size) {
    zdbg_report_save_failed("the save of slot %d (%d bytes) cannot be read", slot, size);
}

static void card_write_failed(int slot, int size) {
    zdbg_report_save_failed("the save of slot %d (%d bytes) cannot be written", slot, size);
}

static const ZgsCardSideFile cardSideFiles[5] = {{xglMcIconSysName, sizeof(McIconSys)},
                                                 {xglMcSystemIconName, 0},
                                                 {xglMcCopyIconName, 0},
                                                 {xglMcDeleteIconName, 0},
                                                 {xglMcDummyFileName, 0}};
static const ZgsCardFamily cardFamilies[5] = {{xglMcBasePath, x3_saves_store, cardSideFiles, 5, 0},
                                              {xglMcSaveDirBaslus20892, x3_saves_episode2_store, 0, 0, 1},
                                              {xglMcSaveDirBislps29002, x3_saves_no_store, 0, 0, 1},
                                              {xglMcSaveDirBislps29005, x3_saves_no_store, 0, 0, 1},
                                              {xglMcSaveDirBislps25353, x3_saves_no_store, 0, 0, 1}};
static const ZgsCardFamily cardFamiliesJapan[5] = {{xglMcBasePathJapan, x3_saves_store, cardSideFiles, 5, 0},
                                                   {xglMcSaveDirBislps25368, x3_saves_episode2_store, 0, 0, 1},
                                                   {xglMcSaveDirBislps29002, x3_saves_no_store, 0, 0, 1},
                                                   {xglMcSaveDirBislps29005, x3_saves_no_store, 0, 0, 1},
                                                   {xglMcSaveDirBislps25353, x3_saves_no_store, 0, 0, 1}};
/* PORT: a save image is written with the sharper picture taken with its thumbnail (x3_save_picture.h). */
static int card_sections(int slot, const void *block, uint32_t size, ZsvSection *out, int max) {
    (void)slot;
    return zgs_save_picture_sections(x3_save_picture_game(), block, size, out, max);
}

static const ZgsCardConfig cardConfig = {cardFamilies, 5, CARD_FREE_KILOBYTES, card_read_failed, card_write_failed,
                                         card_sections};
static const ZgsCardConfig cardConfigJapan = {cardFamiliesJapan, 5, CARD_FREE_KILOBYTES, card_read_failed,
                                              card_write_failed, card_sections};

/* Starts the card: every file closed, no result waiting. */
void x3_xglMcCardInit(void) {
    zgs_card_init(x3_release_is_japanese() ? &cardConfigJapan : &cardConfig);
}

/* Queues a memory-card request (the parameters are copied for the commands that use them),
 * clears *result and runs one step of xglMcMain. */
int x3_xglMcRequest(int port, int command, McFileRequest *fileRequest, int *callerResult) {
    int queueIndex;
    McQueueEntry *queuedEntry;

    queueIndex = xglMcQueueEnd;
    *callerResult = 0;
    queuedEntry = &xglMcQueue[queueIndex];
    queuedEntry->port = port;
    queuedEntry->callerResult = callerResult;
    queuedEntry->command = command;
    switch (command) {
    case MC_REQ_FREE_SPACE:
    case MC_REQ_FORMAT:
    case MC_REQ_UNFORMAT: break;
    case MC_REQ_EXIST:
    case MC_REQ_LIST:
    case MC_REQ_LOAD:
    case MC_REQ_SAVE:
    case MC_REQ_CREATE:
    case MC_REQ_CHECK_OLD:
        queuedEntry->file = fileRequest->saveNumber;
        queuedEntry->bufferAddress = fileRequest->bufferAddress;
        queuedEntry->callback = fileRequest->callback;
        queuedEntry->contentsSize = fileRequest->contentsSize;
        break;
    }
    xglMcQueueEnd = (queueIndex + 1) & MC_QUEUE_MASK;
    x3_xglMcMain();
    return 0;
}

/* Returns the status word of the card state. */
int x3_xglMcGetState(void) {
    return xglMcCardState.card_status.combined;
}

/* Clears both queue indices and the request phase of the memory-card state. */
void x3_xglMcReset(void) {
    xglMcQueueTop = 0;
    xglMcCardState.requestPhase = 0;
    xglMcQueueEnd = 0;
}

/* Converts one character in place from the two EUC bytes (each stored with 0x80 added) to Shift-JIS; the
 * pair 0x8754 is mapped to 0x8250. */
void x3_xglMcEUC2SJIS(u8 *lead, u8 *trail) {
    int trail_adjusted;
    int trail_value;
    u32 lead_value;
    unsigned char lead_byte;
    u8 sjis_trail;
    u8 sjis_lead;
    lead_value = ((*lead) + 0x80) & 0xFF;
    trail_value = ((*trail) + 0x80) & 0xFF;
    lead_byte = lead_value;
    if (lead_byte & 1) {
        trail_adjusted = trail_value + 0x1F;
        sjis_lead = (lead_byte >> 1) + 0x71;
    } else {
        trail_adjusted = trail_value + 0x7D;
        sjis_lead = (lead_byte >> 1) + 0x70;
    }
    sjis_trail = trail_adjusted & 0xFF;
    if (sjis_lead >= 0xA0U) {
        sjis_lead = (sjis_lead + 0x40) & 0xFF;
    }
    if (sjis_trail >= 0x7FU) {
        sjis_trail = (sjis_trail + 1) & 0xFF;
    }
    if ((sjis_lead == 0x87) && (sjis_trail == 0x54)) {
        sjis_lead = 0x82;
        sjis_trail = 0x50;
    }
    *lead = sjis_lead;
    *trail = sjis_trail;
}

/* The save title in the icon.sys of a create request: characters 14 and 15 are a two-digit number
 * (only the trail bytes are written, the lead bytes are preset), characters 16 on a name of up to
 * 16 characters, converted to SJIS and zero padded to character 32. */
#define MC_TITLE_NUMBER_CHAR 14
#define MC_TITLE_NAME_CHAR 16
#define MC_TITLE_NAME_CHARS 16
#define SJIS_DIGIT_ZERO_TRAIL 0x4F /* trail byte of the full-width "0" (0x824F) */

/* Writes number (when positive) and the name text (when not null, in SJIS) into the save title of
 * the create request's icon.sys. */
void x3_xglMcSetIconTitle(McCreateFileTable *table, int number, const char *text) {
    McIconSys *icon;
    unsigned char *destination;
    int count;
    unsigned char sjis[2];
    unsigned char character;

    icon = &table->icon;
    if (number <= 0) {
        return;
    }
    icon->titleName[MC_TITLE_NUMBER_CHAR + 1][1] = number % 10 + SJIS_DIGIT_ZERO_TRAIL;
    icon->titleName[MC_TITLE_NUMBER_CHAR][1] = number / 10 % 10 + SJIS_DIGIT_ZERO_TRAIL;
    if (text == 0) {
        return;
    }
    destination = table->icon.titleName[MC_TITLE_NAME_CHAR];
    count = 0;
    sjis[0] = *text;
    character = sjis[0];
    while (sjis[0] != 0) {
        /* a single-byte character goes through the EUC table, a lead byte copies its pair */
        if ((signed char)character >= 0) {
            unsigned short euc;

            euc = x3_xglFontCharToEuc(character);
            text++;
            sjis[1] = euc;
            sjis[0] = euc >> 8;
        } else {
            sjis[1] = text[1];
            text += 2;
        }
        x3_xglMcEUC2SJIS(&sjis[0], &sjis[1]);
        count++;
        destination[0] = sjis[0];
        destination[1] = sjis[1];
        destination += 2;
        if (count >= MC_TITLE_NAME_CHARS) {
            break;
        }
        sjis[0] = *text;
        character = sjis[0];
    }
    while (count < MC_TITLE_NAME_CHARS + 1) {
        destination[0] = 0;
        destination[1] = 0;
        destination += 2;
        count++;
    }
}

/* Builds the full path in xglMcCardState.full_path: base, then the save number as two digits ("*" for
 * MC_SAVE_NUMBER_ANY, nothing for MC_SAVE_NUMBER_NONE), then by selector the path so far once more, one of the
 * file names 1..5, nothing, or "/*" for MC_PATH_ALL. Returns the path. */
static char *xglMcBuildPath(const char *basePath, int saveNumber, int selector) {
    char *pathCursor;
    const char *sourceCursor;
    const char *prefix_end;

    pathCursor = xglMcCardState.full_path;
    sourceCursor = basePath;
    while ((*pathCursor = *sourceCursor) != 0) {
        pathCursor++;
        sourceCursor++;
    }
    switch (saveNumber) {
    case MC_SAVE_NUMBER_NONE: break;
    case MC_SAVE_NUMBER_ANY:
        *pathCursor = '*';
        pathCursor++;
        break;
    default:
        pathCursor[1] = '0' + saveNumber % 10;
        pathCursor[0] = '0' + (saveNumber / 10) % 10;
        pathCursor += 2;
        break;
    }
    switch (selector) {
    case MC_PATH_REPEAT:
        prefix_end = pathCursor;
        for (sourceCursor = xglMcCardState.full_path; sourceCursor != prefix_end; sourceCursor++) {
            *pathCursor = *sourceCursor;
            pathCursor++;
        }
        *pathCursor = 0;
        break;
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
        sourceCursor = xglMcFileNames[selector];
        while ((*pathCursor = *sourceCursor) != 0) {
            pathCursor++;
            sourceCursor++;
        }
        break;
    case MC_PATH_END: *pathCursor = 0; break;
    case MC_PATH_ALL:
        *pathCursor = '/';
        pathCursor++;
        *pathCursor = '*';
        pathCursor++;
        *pathCursor = 0;
        break;
    }
    return xglMcCardState.full_path;
}

/* Full path for save number saveNumber (or -1 for the wildcard) with the suffix path, built on the base path
 * "/BASLUS-21389Xeno3". */
static char *xglMcSetFullPath(int saveNumber, int selector) {
    return xglMcBuildPath(mcBasePath(), saveNumber, selector);
}

/* Starts the queued request: the card call for the command and the state xglMcMain then follows. */
static void xglMcStartQueuedRequest(McQueueEntry *queuedRequest) {
    xglMcCardState.substate = 0;
    switch (queuedRequest->command) {
    case MC_REQ_FREE_SPACE: zgs_card_get_info(queuedRequest->port, 0, queuedRequest->callerResult, 0); return;
    case MC_REQ_EXIST:
        if (queuedRequest->file == -1) {
            xglMcSetFullPath(-1, -1);
            zgs_card_get_dir(queuedRequest->port, xglMcCardState.full_path, MC_DIRECTORY_MAX_ENTRIES,
                             MC_DIRECTORY_TABLE(queuedRequest->bufferAddress));
            xglMcCardState.requestPhase = MC_STATE_EXIST_SCAN;
        } else {
            xglMcSetFullPath(queuedRequest->file, 0);
            zgs_card_open(queuedRequest->port, xglMcCardState.full_path, MC_OPEN_READ);
            xglMcCardState.requestPhase = MC_STATE_OPEN_CLOSE;
        }
        return;
    case MC_REQ_LIST:
        xglMcSetFullPath(-1, -1);
        xglMcCardState.requestPhase = MC_STATE_LIST;
        zgs_card_get_dir(queuedRequest->port, xglMcCardState.full_path, MC_DIRECTORY_MAX_ENTRIES,
                         MC_DIRECTORY_TABLE(queuedRequest->bufferAddress));
        return;
    case MC_REQ_CHECK_OLD:
        xglMcCardState.activeRequest.file = 3;
        xglMcBuildPath(mcOldBasePath(3), MC_SAVE_NUMBER_ANY, MC_PATH_END);
        zgs_card_get_dir(queuedRequest->port, xglMcCardState.full_path, MC_DIRECTORY_MAX_ENTRIES,
                         MC_DIRECTORY_TABLE(queuedRequest->bufferAddress));
        xglMcCardState.requestPhase = MC_STATE_CHECK_OLD;
        return;
    case MC_REQ_CREATE:
        xglMcSetFullPath(queuedRequest->file, -1);
        zgs_card_mkdir(queuedRequest->port, xglMcCardState.full_path);
        xglMcCardState.create_index = 0;
        xglMcCardState.requestPhase = MC_STATE_CREATE;
        return;
    case MC_REQ_SAVE:
        xglMcSetFullPath(queuedRequest->file, 0);
        zgs_card_open(queuedRequest->port, xglMcCardState.full_path, MC_OPEN_WRITE_CREATE);
        xglMcCardState.requestPhase = MC_STATE_WRITE;
        return;
    case MC_REQ_LOAD:
        xglMcSetFullPath(queuedRequest->file, 0);
        zgs_card_open(queuedRequest->port, xglMcCardState.full_path, MC_OPEN_READ);
        xglMcCardState.requestPhase = MC_STATE_READ;
        return;
    case MC_REQ_FORMAT: zgs_card_format(queuedRequest->port); return;
    case MC_REQ_UNFORMAT: zgs_card_unformat(queuedRequest->port); break;
    }
}

/* Steps of the create request (xglMcCardState.substate). From MC_CREATE_FILES_START on, each file
 * takes three steps: open, write, close; step / 3 + 1 is its xglMcBuildPath selector
 * (2 system.ico, 3 copy.ico, 4 delete.ico, 5 dummy.bin). */
#define MC_CREATE_DELETE_SAVE 0
#define MC_CREATE_DELETE_DUMMY 1
#define MC_CREATE_COPY_ICON 2
#define MC_CREATE_FILES_START 3 /* no card operation; the delete steps before it accept MC_RESULT_NO_ENTRY */
#define MC_CREATE_OPEN_SYSTEM_ICO 4
#define MC_CREATE_WRITE_SYSTEM_ICO 5
#define MC_CREATE_CLOSE_SYSTEM_ICO 6
#define MC_CREATE_OPEN_COPY_ICO 7
#define MC_CREATE_WRITE_COPY_ICO 8
#define MC_CREATE_CLOSE_COPY_ICO 9
#define MC_CREATE_OPEN_DELETE_ICO 10
#define MC_CREATE_WRITE_DELETE_ICO 11
#define MC_CREATE_CLOSE_DELETE_ICO 12
#define MC_CREATE_OPEN_DUMMY 13
#define MC_CREATE_DUMMY_WRITE 14
#define MC_CREATE_LAST_CLOSE 15
#define MC_CREATE_STEPS_PER_FILE 3
/* The save folder is filled up to this many bytes by the dummy file. */
#define MC_CREATE_TOTAL_BYTES 0x42400
/* The card result the delete steps accept: the file did not exist. */
#define MC_RESULT_NO_ENTRY (-4)

/* Advances the create request by one step (xglMcCardState.substate): deletes the old files, copies
 * icon.sys, then opens, writes and closes each file. Returns 1 when the request is finished, -1
 * when the card result is an error, and 0 when the step ran. */
static int xglMcAdvanceCreateRequest(int cardResult) {
    int file;
    McCreateFileTable *fileTable;
    char *fileData;
    int *fileOffsetEntry;
    int fileOffset;
    int fileSize;

    file = xglMcCardState.activeRequest.file;
    if (cardResult >= 0 || (xglMcCardState.substate < MC_CREATE_FILES_START && cardResult == MC_RESULT_NO_ENTRY)) {
        fileTable = (McCreateFileTable *)xglMcCardState.activeRequest.bufferAddress;
        switch (xglMcCardState.substate) {
        case MC_CREATE_DELETE_SAVE:
            xglMcSetFullPath(file, 0);
            zgs_card_delete(xglMcCardState.activeRequest.port, xglMcCardState.full_path);
            break;
        case MC_CREATE_DELETE_DUMMY:
            xglMcSetFullPath(file, 5);
            zgs_card_delete(xglMcCardState.activeRequest.port, xglMcCardState.full_path);
            break;
        case MC_CREATE_COPY_ICON: xglMcCardState.icon = fileTable->icon; break;
        case MC_CREATE_FILES_START: break;
        case MC_CREATE_CLOSE_SYSTEM_ICO:
        case MC_CREATE_CLOSE_COPY_ICO:
        case MC_CREATE_CLOSE_DELETE_ICO:
        case MC_CREATE_LAST_CLOSE:
            zgs_card_close(xglMcCardState.fileDescriptor);
            /* An offset table that ends after system.ico (fileOffsets[3] == 0) has no copy.ico,
               delete.ico or dummy file. */
            if (fileTable->fileOffsets[3] == 0 && xglMcCardState.substate == MC_CREATE_CLOSE_SYSTEM_ICO) {
                return 1;
            }
            if (xglMcCardState.substate == MC_CREATE_LAST_CLOSE) {
                return 1;
            }
            break;
        case MC_CREATE_OPEN_SYSTEM_ICO:
        case MC_CREATE_OPEN_COPY_ICO:
        case MC_CREATE_OPEN_DELETE_ICO:
        case MC_CREATE_OPEN_DUMMY:
            xglMcSetFullPath(file, xglMcCardState.substate / MC_CREATE_STEPS_PER_FILE + 1);
            zgs_card_open(xglMcCardState.activeRequest.port, xglMcCardState.full_path, MC_OPEN_WRITE_CREATE);
            break;
        case MC_CREATE_WRITE_SYSTEM_ICO:
        case MC_CREATE_WRITE_COPY_ICO:
        case MC_CREATE_WRITE_DELETE_ICO:
            xglMcCardState.fileDescriptor = cardResult;
            fileData = (char *)fileTable + ((fileTable->fileOffsets[0] + 0x3F) & ~0x3F);
            fileOffsetEntry = &fileTable->fileOffsets[xglMcCardState.substate / MC_CREATE_STEPS_PER_FILE];
            fileOffset = (fileOffsetEntry[0] + 0x3F) & ~0x3F;
            fileSize = fileOffsetEntry[1] - fileOffset;
            xglMcCardState.create_index += (fileSize + 0x3FF) & ~0x3FF;
            zgs_card_write(cardResult, fileData + fileOffset, fileSize);
            break;
        case MC_CREATE_DUMMY_WRITE:
            xglMcCardState.fileDescriptor = cardResult;
            zgs_card_write(cardResult, fileTable, MC_CREATE_TOTAL_BYTES - xglMcCardState.create_index);
            break;
        }
        xglMcCardState.substate++;
        *xglMcCardState.activeRequest.callerResult = xglMcCardState.substate;
        return 0;
    }
    *xglMcCardState.activeRequest.callerResult = cardResult;
    return -1;
}

#define MC_SLOT_WANTED 1 /* the value the search looks for */
/* McScanWork.latest: the save number with the newest time stamp, behind the slot table (X1). */
#define MC_LATEST_SLOT_INDEX MC_SLOT_COUNT

/* Returns the index of the entry with value 1 in the 100-entry table nearest to index, searching
 * index, index+1, index-1, index+2, ...; -1 once both directions have run off the table. */
static int xglMcFindNearestSlot(unsigned char *folderState, int saveNumber) {
    int spiralStep;
    int misses;

    spiralStep = 1;
    misses = 0;
    while (folderState[saveNumber] != MC_SLOT_WANTED) {
        for (;;) {
            saveNumber += spiralStep;
            if (spiralStep > 0) {
                spiralStep = -spiralStep - 1;
            } else {
                spiralStep = 1 - spiralStep;
            }
            if ((unsigned int)saveNumber < MC_SLOT_COUNT) {
                break;
            }
            misses++;
            if (misses >= 2) {
                return -1;
            }
        }
        misses = 0;
    }
    return saveNumber;
}

/* Picks a save number for the request, then starts a directory scan of 16 entries on it. Returns 1 when no save number
 * fits. */
static int xglMcStartDirectoryScan(void) {
    int saveNumber;

    saveNumber = xglMcFindNearestSlot((unsigned char *)xglMcCardState.activeRequest.bufferAddress,
                                      xglMcCardState.selector);
    if (saveNumber < 0) {
        return 1;
    }
    xglMcCardState.saveNumber = saveNumber;
    xglMcCardState.cardSearchStatus = 0;
    /* "*": every file of the save folder */
    xglMcSetFullPath(saveNumber, MC_PATH_ALL);
    zgs_card_get_dir(xglMcCardState.activeRequest.port, xglMcCardState.full_path, MC_SCAN_ENTRIES,
                     MC_DIRECTORY_TABLE(xglMcCardState.activeRequest.bufferAddress));
    return 0;
}

/* Opens the save file of the wanted save number nearest to the selector. When none fits, the search mode
 * (activeRequest.file) moves on: mode 0 starts a directory read of up to 100 entries on the second base
 * path (returns -1), mode 1 opens the third base path, mode 2 starts a directory read on the
 * fourth (returns -1), mode 3 gives up (returns 1). Returns 0 when a file open was started. */
static int xglMcOpenNearestSave(void) {
    int saveNumber;

    saveNumber = xglMcFindNearestSlot((unsigned char *)xglMcCardState.activeRequest.bufferAddress,
                                      xglMcCardState.selector);
    if (saveNumber < 0) {
        switch ((unsigned int)xglMcCardState.activeRequest.file) {
        case 0:
            xglMcCardState.activeRequest.file = 1;
            xglMcBuildPath(xglMcBasePaths[1], MC_SAVE_NUMBER_ANY, MC_PATH_END);
            zgs_card_get_dir(xglMcCardState.activeRequest.port, xglMcCardState.full_path, MC_DIRECTORY_MAX_ENTRIES,
                             MC_DIRECTORY_TABLE(xglMcCardState.activeRequest.bufferAddress));
            return -1;
        case 1:
            xglMcCardState.activeRequest.file = 2;
            xglMcBuildPath(xglMcBasePaths[2], MC_SAVE_NUMBER_NONE, MC_PATH_REPEAT);
            zgs_card_open(xglMcCardState.activeRequest.port, xglMcCardState.full_path, MC_OPEN_READ);
            return 0;
        case 2:
            xglMcCardState.activeRequest.file = 3;
            xglMcBuildPath(mcOldBasePath(3), MC_SAVE_NUMBER_ANY, MC_PATH_END);
            zgs_card_get_dir(xglMcCardState.activeRequest.port, xglMcCardState.full_path, MC_DIRECTORY_MAX_ENTRIES,
                             MC_DIRECTORY_TABLE(xglMcCardState.activeRequest.bufferAddress));
            return -1;
        case 3: return 1;
        }
    }
    xglMcCardState.saveNumber = saveNumber;
    xglMcCardState.cardSearchStatus = 0;
    xglMcBuildPath(mcOldBasePath(xglMcCardState.activeRequest.file), saveNumber, MC_PATH_REPEAT);
    zgs_card_open(xglMcCardState.activeRequest.port, xglMcCardState.full_path, MC_OPEN_READ);
    return 0;
}

/* The last check-old search mode (the fourth base path, xglMcOpenNearestSave). */
#define MC_OLD_SEARCH_LAST 3
/* Check-old mode 3 (the Episode II folder): the byte of the save that is nonzero when the save holds clear data;
   the scan reports it to the callback as data[0] = 1. */
#define MC_OLD3_FLAG 0x50E6
/* McScanWork.folderState: the save of that number was read. */
#define MC_SLOT_READ 2
/* Scan step of a counting list request (activeRequest.file < 0): counts the save numbers with a full save. */
#define MC_SCAN_COUNT 5
/* McScanWork.iconFlags: the folder holds icon.sys (MC_ICON_SYS_FOUND) and the save file
 * (MC_SAVE_FILE_FOUND), each with its full size. */
#define MC_ICON_SYS_FOUND 1
#define MC_SAVE_FILE_FOUND 2
#define MC_SAVE_COMPLETE (MC_ICON_SYS_FOUND | MC_SAVE_FILE_FOUND)
/* The save file of this game: its name prefix (the folder name) and its size. */
#define MC_SAVE_NAME_LENGTH 17 /* "BASLUS-21389Xeno3" */
#define MC_SAVE_FILE_BYTES 0x130B0
/* Steps of a read or write request (xglMcCardState.substate). */
#define MC_RW_OPENED 0
#define MC_RW_TRANSFERRED 1
#define MC_RW_OPEN_ICON 2
#define MC_RW_WRITE_ICON 3
#define MC_RW_ICON_WRITTEN 4
#define MC_RW_LIST_FOLDER 5
#define MC_RW_CHECK_ICON 6

/* Result of xglMcMain / the card status word while a request is running. */
#define MC_STATUS_BUSY_BOTH 0xFF00FF
/* Per-card status halfwords (xglMcCardState.card_status.perCardStatus). */
#define MC_STATUS_NONE 0
#define MC_STATUS_READY 1
#define MC_STATUS_UNFORMATTED 2
#define MC_STATUS_ERROR 0x80
#define MC_STATUS_PS1_CARD 0x81
#define MC_STATUS_POCKETSTATION 0x82
/* Card types. */
#define MC_TYPE_PS1 1
#define MC_TYPE_PS2 2
#define MC_TYPE_POCKETSTATION 3
#define MC_STATE_IDLE 0
#define MC_STATE_POLL_INFO 1
/* Steps of a list / check-old scan (xglMcCardState.substate). */
#define MC_SCAN_DIRECTORY 0
#define MC_SCAN_NEXT_SAVE 1
#define MC_SCAN_READ 2
#define MC_SCAN_REPORT 3
#define MC_SCAN_ICON_CHECK 4
/* McScanWork.scanStatus values. */
#define MC_LIST_FOUND 1
#define MC_LIST_FAILED 2
/* Codes the scan callback gets instead of a save number. */
#define MC_CALLBACK_DIRECTORY (-1)
#define MC_CALLBACK_NO_DATA (-2)
#define MC_CALLBACK_ERROR (-3)
/* Card results below this one are hard errors for a scan. */
#define MC_RESULT_SOFT_LIMIT (-9)
/* Bytes read from a save of the other save folders (check-old). */
#define MC_OLD_SAVE_BYTES 0x163B0
/* Bytes of an old save the check-old scan reports, relative to the read data. */
#define MC_OLD_CLEAR_FLAG 0x10250
#define MC_OLD_CLEAR_VALUE 10
#define MC_OLD_INFO_1 0x10418
#define MC_OLD_INFO_2 0x10598
#define MC_OLD_INFO_3 0x10718
#define MC_OLD_INFO_5 0x10A18
#define MC_OLD_INFO_6 0x10B98
#define MC_OLD_INFO_7 0x10D18
#define MC_OLD2_FLAG 0xA4
#define MC_OLD2_INFO_1 0x50

/* The work buffer of a list / check-old request (activeRequest.bufferAddress): its slot table is indexed by save
   number, that is by the two-digit suffix of the save folder, not by memory card. */
typedef struct McScanWork {
    unsigned char folderState[100]; /* +0x00: per save number (folder suffix): 1 present, 2 read */
    unsigned char latest;           /* +0x64: save number with the newest time stamp */
    unsigned char scanStatus;       /* +0x65 */
    unsigned char saveCount;        /* +0x66: cards with a full save, counted by a counting list request */
    unsigned char iconFlags;        /* +0x67: MC_ICON_SYS_FOUND / MC_SAVE_FILE_FOUND of the card's folder */
    unsigned char unmodeled_68[0x2000 - 0x68];
    /* +0x2000: the file contents (up to MC_OLD_SAVE_BYTES for check-old), then the bytes reported
     * from them at the start. */
    unsigned char saveContents[MC_OLD_SAVE_BYTES];
} McScanWork;

/* One step of the memory-card service. Without a finished card operation it
 * returns the card status (busy while requests wait); otherwise it handles the result of the
 * operation for the current request phase, starts the next queued request or the next status
 * poll, and returns the status word. Episode III adds the save count of a counting list request, the
 * save-file check of the list scan, and the icon.sys check after a read or write. */
int x3_xglMcMain(void) {
    XglClock clock;
    int result;
    int sync;
    short *status;
    int stored;
    McScanWork *list;
    int (*callback)(int code, void *work);
    McDirectoryEntry *directory;
    McDirectoryEntry *scanEntry;
    McDirectoryEntry *folderEntry;
    int folderIndex;
    unsigned int latest;
    unsigned int timestamp;
    int latestSlot;
    int index;
    int entry;
    int slot;
    int created;
    int cardType;
    int scan;
    unsigned char card;
    unsigned char phase;
    void *transfer;
    int size;
    unsigned char *data;
    int chosen;
    int selected;
    char *end;
    McQueueEntry *request;
    unsigned char *clearSlot;
    int found;

    /* The original's sync could also say that the operation still ran, and then left with the status word or
     * the busy word. The card here always has its result ready. */
    sync = zgs_card_sync(&result);
    if (sync == -1) {
        result = 0;
    }
    switch (xglMcCardState.requestPhase) {
    case MC_STATE_POLL_INFO:
        if (xglMcQueueEnd == xglMcQueueTop) {
            status = &xglMcCardState.card_status.perCardStatus[xglMcCardState.fileDescriptor];
            switch (xglMcCardState.card_type) {
            case MC_TYPE_PS1: *status = MC_STATUS_PS1_CARD; break;
            case MC_TYPE_PS2: *status = MC_STATUS_READY; break;
            case MC_TYPE_POCKETSTATION: *status = MC_STATUS_POCKETSTATION; break;
            default: *status = MC_STATUS_NONE; break;
            }
            if (result == -1 || result == -2) {
                *status = MC_STATUS_ERROR;
            } else {
                cardType = xglMcCardState.card_type;
                if (cardType == MC_TYPE_PS2 && result == 0 && xglMcCardState.formatted == 0) {
                    *status = MC_STATUS_UNFORMATTED;
                }
            }
        }
        xglMcCardState.requestPhase = MC_STATE_IDLE;
    case MC_STATE_IDLE:
        if (xglMcQueueEnd != xglMcQueueTop) {
            request = &xglMcQueue[xglMcQueueTop];
            xglMcCardState.activeRequest = *request;
            xglMcStartQueuedRequest(request);
            xglMcQueueTop = (xglMcQueueTop + 1) & MC_QUEUE_MASK;
            return MC_STATUS_BUSY_BOTH;
        }
        card = xglMcCardState.next_card & 1;
        xglMcCardState.fileDescriptor = card;
        zgs_card_get_info(card, &xglMcCardState.card_type, 0, &xglMcCardState.formatted);
        xglMcCardState.requestPhase = MC_STATE_POLL_INFO;
        xglMcCardState.next_card ^= 1;
        break;
    case MC_STATE_OPEN_CLOSE:
        *xglMcCardState.activeRequest.callerResult = result;
        xglMcCardState.requestPhase = MC_STATE_IDLE;
        if (result < 0) {
            break;
        }
        zgs_card_close(result);
        return MC_STATUS_BUSY_BOTH;
    case MC_STATE_EXIST_SCAN:
    case MC_STATE_LIST:
    case MC_STATE_CHECK_OLD:
        list = (McScanWork *)xglMcCardState.activeRequest.bufferAddress;
        callback = xglMcCardState.activeRequest.callback;
        while ((stored = result) < 0) {
            if (xglMcCardState.requestPhase == MC_STATE_CHECK_OLD && xglMcCardState.substate == MC_SCAN_READ &&
                xglMcCardState.activeRequest.file == MC_OLD_SEARCH_LAST) {
                list->scanStatus = MC_LIST_FAILED;
                if (result >= MC_RESULT_SOFT_LIMIT) {
                    callback(MC_CALLBACK_NO_DATA, list);
                } else {
                    callback(MC_CALLBACK_ERROR, list);
                }
            } else {
                if (stored >= MC_RESULT_SOFT_LIMIT && (xglMcCardState.substate == MC_SCAN_REPORT ||
                                                       xglMcCardState.substate == MC_SCAN_ICON_CHECK)) {
                    break;
                }
                if (xglMcCardState.requestPhase == MC_STATE_EXIST_SCAN) {
                    break;
                }
                if (xglMcCardState.substate == MC_SCAN_READ) {
                    break;
                }
                if (xglMcCardState.substate == MC_SCAN_COUNT) {
                    break;
                }
                list->scanStatus = MC_LIST_FAILED;
                callback(MC_CALLBACK_ERROR, list);
            }
            xglMcCardState.requestPhase = MC_STATE_IDLE;
            return MC_STATUS_BUSY_BOTH;
        }
        switch (xglMcCardState.substate) {
        case MC_SCAN_DIRECTORY:
            *xglMcCardState.activeRequest.callerResult = stored;
            /* Clears the slot table, latest, status and the save count. */
            index = MC_LATEST_SLOT_INDEX + 2;
            clearSlot = &list->saveCount;
            do {
                index--;
                *clearSlot = 0;
                clearSlot--;
            } while (index >= 0);
            if (result > 0) {
                directory = MC_DIRECTORY_TABLE(list);
                latest = 0;
                index = 0;
                latestSlot = 0;
                while (index < result) {
                    slot = 0;
                    for (end = directory->name; *end != 0; end++) {
                    }
                    if ((end[-2] & 0xF0) == '0' && (end[-1] & 0xF0) == '0') {
                        slot = end[-2] * 10 + end[-1] - ('0' * 10 + '0');
                    }
                    list->folderState[slot] = MC_SLOT_WANTED;
                    clock.year = directory->year;
                    clock.month = directory->month;
                    clock.day = directory->day;
                    clock.hour = directory->hour;
                    clock.minute = directory->minute;
                    clock.second = directory->second;
                    clock.status = 0;
                    timestamp = x3_xglClockDayTime2UInt(&clock);
                    if (latest < timestamp) {
                        latest = timestamp;
                        latestSlot = slot;
                    }
                    index++;
                    directory++;
                }
                list->latest = latestSlot;
                list->scanStatus = MC_LIST_FOUND;
            }
            if (xglMcCardState.requestPhase == MC_STATE_EXIST_SCAN) {
                xglMcCardState.requestPhase = MC_STATE_IDLE;
            } else if (xglMcCardState.requestPhase == MC_STATE_LIST) {
                chosen = callback(MC_CALLBACK_DIRECTORY, list);
                if (chosen < 0) {
                    chosen = list->latest;
                }
                xglMcCardState.selector = chosen;
            } else {
                xglMcCardState.selector = list->latest;
            }
            xglMcCardState.substate = MC_SCAN_NEXT_SAVE;
            return MC_STATUS_BUSY_BOTH;
        case MC_SCAN_REPORT:
            selected = -1;
            if (xglMcCardState.fileDescriptor >= 0) {
                zgs_card_close(xglMcCardState.fileDescriptor);
            }
            list->folderState[xglMcCardState.saveNumber] = MC_SLOT_READ;
            if (xglMcCardState.requestPhase == MC_STATE_LIST) {
                if (list->iconFlags == 0) {
                    memset(list->saveContents, 0, xglMcCardState.activeRequest.contentsSize);
                }
                selected = callback(xglMcCardState.saveNumber, list->saveContents);
            } else {
                data = list->saveContents;
                switch ((unsigned int)xglMcCardState.activeRequest.file) {
                case 0:
                case 1:
                    data[0] = 0;
                    if (data[MC_OLD_CLEAR_FLAG] == MC_OLD_CLEAR_VALUE) {
                        data[0] = 1;
                    }
                    list->saveContents[1] = data[MC_OLD_INFO_1];
                    list->saveContents[2] = data[MC_OLD_INFO_2];
                    list->saveContents[3] = data[MC_OLD_INFO_3];
                    list->saveContents[4] = 0;
                    list->saveContents[5] = data[MC_OLD_INFO_5];
                    list->saveContents[6] = data[MC_OLD_INFO_6];
                    list->saveContents[7] = data[MC_OLD_INFO_7];
                    break;
                case 2:
                    data[0] = data[MC_OLD2_FLAG];
                    list->saveContents[1] = data[MC_OLD2_INFO_1];
                    break;
                case MC_OLD_SEARCH_LAST:
                    data[0] = 0;
                    if (data[MC_OLD3_FLAG] != 0) {
                        data[0] = 1;
                    }
                    break;
                }
                callback(xglMcCardState.activeRequest.file, data);
            }
            if (selected >= 0) {
                xglMcCardState.selector = selected;
            }
            xglMcCardState.substate = MC_SCAN_NEXT_SAVE;
            return MC_STATUS_BUSY_BOTH;
        case MC_SCAN_NEXT_SAVE:
            if (xglMcCardState.requestPhase == MC_STATE_LIST) {
                scan = xglMcStartDirectoryScan();
                xglMcCardState.substate = MC_SCAN_ICON_CHECK;
            } else {
                scan = xglMcOpenNearestSave();
                xglMcCardState.substate = MC_SCAN_READ;
            }
            switch (scan) {
            case 0: return MC_STATUS_BUSY_BOTH;
            case -1: xglMcCardState.substate = MC_SCAN_DIRECTORY; return MC_STATUS_BUSY_BOTH;
            case 1:
                list->scanStatus = MC_LIST_FAILED;
                callback(MC_CALLBACK_NO_DATA, list);
                if (xglMcCardState.activeRequest.file < 0) {
                    *xglMcCardState.activeRequest.callerResult = list->saveCount;
                }
                xglMcCardState.requestPhase = MC_STATE_IDLE;
                break;
            }
            break;
        case MC_SCAN_READ:
            xglMcCardState.fileDescriptor = result;
            if (result >= 0) {
                if (xglMcCardState.requestPhase == MC_STATE_LIST) {
                    zgs_card_read(stored, list->saveContents, xglMcCardState.activeRequest.contentsSize);
                } else {
                    zgs_card_read(stored, list->saveContents, MC_OLD_SAVE_BYTES);
                }
            } else {
                list->iconFlags = 0;
            }
            xglMcCardState.substate = MC_SCAN_REPORT;
            return MC_STATUS_BUSY_BOTH;
        case MC_SCAN_ICON_CHECK:
            list->iconFlags = 0;
            if (result >= 0) {
                scanEntry = MC_DIRECTORY_TABLE(list);
                for (entry = 0; entry < result; entry++, scanEntry++) {
                    if (strcmp(scanEntry->name, "icon.sys") == 0 && scanEntry->size == sizeof(McIconSys)) {
                        list->iconFlags |= MC_ICON_SYS_FOUND;
                    }
                    if (strncmp(scanEntry->name, mcBasePath() + 1, MC_SAVE_NAME_LENGTH) == 0 &&
                        scanEntry->size == MC_SAVE_FILE_BYTES) {
                        list->iconFlags |= MC_SAVE_FILE_FOUND;
                    }
                }
            }
            xglMcSetFullPath(xglMcCardState.saveNumber, 0);
            zgs_card_open(xglMcCardState.activeRequest.port, xglMcCardState.full_path, MC_OPEN_READ);
            xglMcCardState.substate = MC_SCAN_READ;
            if (xglMcCardState.activeRequest.file < 0) {
                xglMcCardState.substate = MC_SCAN_COUNT;
            }
            return MC_STATUS_BUSY_BOTH;
        case MC_SCAN_COUNT:
            list->folderState[xglMcCardState.saveNumber] = 0;
            if (result >= 0) {
                zgs_card_close(result);
                if (list->iconFlags == MC_SAVE_COMPLETE) {
                    list->folderState[xglMcCardState.saveNumber] = MC_SLOT_READ;
                    list->saveCount++;
                    chosen = callback(xglMcCardState.saveNumber, 0);
                    if (chosen >= 0) {
                        xglMcCardState.selector = chosen;
                    }
                }
            }
            xglMcCardState.substate = MC_SCAN_NEXT_SAVE;
            return MC_STATUS_BUSY_BOTH;
        }
        break;
    case MC_STATE_CREATE:
        created = xglMcAdvanceCreateRequest(result);
        if (created == 0) {
            return MC_STATUS_BUSY_BOTH;
        }
        xglMcCardState.requestPhase = MC_STATE_IDLE;
        if (created < 0) {
            xglMcCardState.card_status.combined = MC_STATUS_BUSY_BOTH;
        }
        break;
    case MC_STATE_WRITE:
    case MC_STATE_READ:
        if (result >= 0) {
            switch (xglMcCardState.substate) {
            case MC_RW_OPENED:
                xglMcCardState.fileDescriptor = result;
                phase = xglMcCardState.requestPhase;
                size = xglMcCardState.activeRequest.contentsSize;
                transfer = xglMcCardState.activeRequest.bufferAddress;
                switch (phase) {
                case MC_STATE_WRITE: zgs_card_write(result, transfer, size); break;
                case MC_STATE_READ: zgs_card_read(result, transfer, size); break;
                }
                xglMcCardState.substate = MC_RW_TRANSFERRED;
                break;
            case MC_RW_TRANSFERRED:
            case MC_RW_ICON_WRITTEN:
                zgs_card_close(xglMcCardState.fileDescriptor);
                if (xglMcCardState.requestPhase == MC_STATE_WRITE && xglMcCardState.substate == MC_RW_TRANSFERRED) {
                    xglMcCardState.substate = MC_RW_OPEN_ICON;
                } else {
                    xglMcCardState.substate = MC_RW_LIST_FOLDER;
                }
                break;
            case MC_RW_OPEN_ICON:
                xglMcSetFullPath(xglMcCardState.activeRequest.file, 1);
                zgs_card_open(xglMcCardState.activeRequest.port, xglMcCardState.full_path, MC_OPEN_WRITE_CREATE);
                xglMcCardState.substate = MC_RW_WRITE_ICON;
                break;
            case MC_RW_WRITE_ICON:
                xglMcCardState.fileDescriptor = result;
                memset(xglMcCardState.icon.reserved, 0, sizeof(xglMcCardState.icon.reserved));
                zgs_card_write(xglMcCardState.fileDescriptor, &xglMcCardState.icon, sizeof(McIconSys));
                xglMcCardState.substate = MC_RW_ICON_WRITTEN;
                break;
            case MC_RW_LIST_FOLDER:
                xglMcSetFullPath(xglMcCardState.activeRequest.file, MC_PATH_ALL);
                zgs_card_get_dir(xglMcCardState.activeRequest.port, xglMcCardState.full_path, MC_ICON_CHECK_ENTRIES,
                                 xglMcCardState.iconCheckDirectory);
                xglMcCardState.substate = MC_RW_CHECK_ICON;
                break;
            case MC_RW_CHECK_ICON:
                found = 0;
                if (result > 0) {
                    folderEntry = xglMcCardState.iconCheckDirectory;
                    for (folderIndex = 0; folderIndex < result; folderEntry++, folderIndex++) {
                        if (strcmp(folderEntry->name, "icon.sys") == 0 && folderEntry->size == sizeof(McIconSys)) {
                            found = 1;
                            break;
                        }
                    }
                }
                if (!found) {
                    memset(xglMcCardState.activeRequest.bufferAddress, 0, xglMcCardState.activeRequest.contentsSize);
                }
                xglMcCardState.requestPhase = MC_STATE_IDLE;
                break;
            }
            return MC_STATUS_BUSY_BOTH;
        }
        *xglMcCardState.activeRequest.callerResult = result;
        xglMcCardState.card_status.combined = MC_STATUS_BUSY_BOTH;
        xglMcCardState.requestPhase = MC_STATE_IDLE;
        break;
    }
    return xglMcCardState.card_status.combined;
}

/* Reads a save file at path into loadedContents: checks that a card is present, then opens, reads and closes the
 * file. Returns the bytes read, or a negative error. A call that left no result counts as 0. */
int x3_xglMcEasyLoad(const char *path, void *loadedContents, int loadedSize) {
    int card_type;
    int syncResult;
    int fileDescriptor;
    int loadedBytes;

    /* The format flag lands in card_type, as the original passed the pointer in the format place. */
    zgs_card_get_info(0, 0, 0, &card_type);
    if (zgs_card_sync(&syncResult) == -1) {
        syncResult = 0;
    }
    if (card_type == 0) {
        return -1;
    }
    if (syncResult < -1) {
        return syncResult;
    }

    zgs_card_open(0, path, MC_OPEN_READ);
    if (zgs_card_sync(&syncResult) == -1) {
        syncResult = 0;
    }
    fileDescriptor = syncResult;
    if (fileDescriptor < 0) {
        return fileDescriptor;
    }

    zgs_card_read(fileDescriptor, loadedContents, loadedSize);
    if (zgs_card_sync(&syncResult) == -1) {
        syncResult = 0;
    }
    loadedBytes = syncResult;
    if (loadedBytes < 0) {
        return loadedBytes;
    }

    zgs_card_close(fileDescriptor);
    if (zgs_card_sync(&syncResult) == -1) {
        syncResult = 0;
    }
    if (syncResult < 0) {
        return syncResult;
    }
    return loadedBytes;
}

/* Creates or overwrites the save file at path with saveSize bytes from contentsToSave (open, write, close).
 * Returns 0, or -1 when the card or any step fails. */
int x3_xglMcEasySave(const char *path, const void *contentsToSave, int saveSize) {
    int card_type;
    int syncResult;
    int fileDescriptor;

    zgs_card_get_info(0, 0, 0, &card_type);
    if (zgs_card_sync(&syncResult) == -1) {
        syncResult = 0;
    }
    if (syncResult < -1 || card_type == 0) {
        return -1;
    }

    zgs_card_open(0, path, MC_OPEN_WRITE_CREATE);
    if (zgs_card_sync(&syncResult) == -1) {
        syncResult = 0;
    }
    fileDescriptor = syncResult;
    if (fileDescriptor < 0) {
        return -1;
    }

    zgs_card_write(fileDescriptor, contentsToSave, saveSize);
    if (zgs_card_sync(&syncResult) == -1) {
        syncResult = 0;
    }
    if (syncResult < 0) {
        return -1;
    }

    zgs_card_close(fileDescriptor);
    if (zgs_card_sync(&syncResult) == -1) {
        syncResult = 0;
    }
    return syncResult >= 0 ? 0 : -1;
}
