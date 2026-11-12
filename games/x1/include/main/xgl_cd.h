#ifndef INCLUDE_MAIN_XGL_CD_H
#define INCLUDE_MAIN_XGL_CD_H

#include "shared.h"

/* Where a file is read from (CdFilePosition.source, CdStreamParam.mode). */
#define CD_SOURCE_DISC 0
#define CD_SOURCE_HOST 1
#define CD_SOURCE_HDD 2

/* xglCdDiskCheck() failures. Success is the mask of discs found. The port always
 * reports the dual-layer disc. */
#define CD_CHECK_UNSUPPORTED (-1)
#define CD_CHECK_SHELL_OPEN (-2)
#define CD_CHECK_NOT_READY (-3)

/* xglCdDiskCheck() success mask: which disc is in the drive (disc N has the
 * xenosaga.N0 archive). A dual-layer disc reports all of them. */
#define CD_DISC_FLAG_DISC1 1
#define CD_DISC_FLAG_DISC2 2
#define CD_DISC_FLAG_DISC3 4
#define CD_DISC_FLAGS_DUAL_LAYER 127

typedef void CdCompletionCallback(int event, int value);

typedef struct CdStreamParam CdStreamParam;

struct StreamRing {
    unsigned char *buffer;
    int capacity;
    int write_position;
    int read_position;
};

struct StreamXssBuffer {
    unsigned char *source;
    unsigned char *position;
    unsigned char value;
    unsigned char mode;
    short sectors;
};

/* The layout of this record is shared with the movie module, which keeps its own copy of
 * it at the start of a larger record. */
struct CdStreamParam {
    int iop_buffer; /* Was a buffer in the sound processor's memory. Always 0 in the port. */
    short sector_count;
    short block_count;
    unsigned char state;
    unsigned char mode; /* CD_SOURCE_DISC for every stream of the port. */
    StreamXssBuffer *xss;
    int descriptor; /* Handle of the open file, -1 when closed. */
    int file_byte_count;
    int remaining; /* Bytes not yet transferred into the stream rings. */
    int ring_size;
    StreamRing ring;
    StreamRing alternate_ring;
};

/* The record x1_xglCdGetFileData fills. It described a place on the disc. The port fills
 * the sizes, the disc as the source and no packing, and leaves the rest zero. */
typedef struct CdFilePosition {
    unsigned int lbn;
    int stored_bytes;
    unsigned char unmodeled_08[0x1c];
    unsigned char source;
    unsigned char unmodeled_25;
    unsigned char packed;
    unsigned char unmodeled_27;
    int descriptor;
    int size_bytes;
} CdFilePosition;

/*
 * Converts a calendar record to the number of seconds elapsed since
 * 2000-01-01 00:00:00.  monthday[12..23] holds the cumulative day offset of
 * each month. The leap day of the current year counts from March onwards,
 * and ((year - 1997) >> 2) counts the leap days of the whole years before it.
 */
unsigned int x1_xglClockDayTime2UInt(XglClock *clock_time);

/*
 * Reads a whole file into buffer. Bit 0 of mode makes the read asynchronous. Bit 1 asked
 * for packed data as stored and has no effect in the port, where every file is expanded.
 * flags selects the callback: CD_NOTIFY_GLOBAL, CD_NOTIFY_NONE or CD_NOTIFY_NONE_2. A
 * caller with its own callback uses x1_xglCdReadFileCallback, because the address of a
 * function does not fit an int.
 */
#define CD_NOTIFY_GLOBAL 0 /* the callback set with x1_xglCdSetCallback */
#define CD_NOTIFY_NONE 1
#define CD_NOTIFY_NONE_2 2
extern int x1_xglCdReadFile(const char *name, void *buffer, int mode, int flags);
int x1_xglCdReadFileCallback(const char *name, void *buffer, int mode, CdCompletionCallback *notify);
void x1_xglClockRead(XglClock *clock);
extern int x1_xglCdGetFileSize(const char *name);

/* A null callback selects the global callback. */
extern int x1_xglCdReadFilePart(const char *name, void *buffer, int mode, CdCompletionCallback *callback, int offset,
                             int length);

/* A callback that does nothing. */
void x1_xglCdNoCallback(int event, int value);
/* The global callback, for a caller that wants to read it without changing it. */
CdCompletionCallback *x1_xglCdGetCallback(void);
/* The name of the last lookup, for a callback that handles CD_EVENT_LOOKUP. */
const char *x1_xglCdLookupName(void);

/* Events passed to a completion callback (int event, int value). */
#define CD_EVENT_LOOKUP 0 /* value: 0. The name is x1_xglCdLookupName() */
#define CD_EVENT_SIZE 1 /* value: bytes of the read, in whole sectors */
#define CD_EVENT_PROGRESS 2 /* value: bytes read so far */
#define CD_EVENT_PROGRESS_ASYNC 3
#define CD_EVENT_DONE 4 /* value: requests still queued */
#define CD_EVENT_NOT_FOUND (-1) /* never sent: a missing file shows in the return value */
#define CD_EVENT_READ_ERROR (-2) /* value: the error code */

/*
 * The state of the debug file browser x1_xglCdFileSelect. The owner fills x, y, rows,
 * directory, list, list_size and print and sets state to 0, which makes the next call read
 * the list again. The browser reads the list from the file `.filelist` of directory, one
 * entry per line, and fills path with the entry that Circle chooses.
 */
typedef struct CdFileSelect {
    int x;
    int y;
    int rows;
    int state;
    char directory[0x100];
    char *list;
    unsigned int list_size;
    void (*print)(int x, int y, const char *format, ...);
    char path[0x100];
    unsigned short entry_count;
    short first_row;
    short x1_cursor;
    int list_index;
    char *list_position;
} CdFileSelect;

/* Runs one frame of the browser. Returns 1 when Circle chose a file (its path relative to
 * directory is in path), 2 when Cross closes the browser, 0 otherwise. */
int x1_xglCdFileSelect(CdFileSelect *select);

/* Functions and data used by other translation units. */
void x1_xglCdPowerOffCB(void);
void x1_xglCdInitial(void);
int x1_xglCdSync(void);
/* True while a read of a file (not a stream) is in progress. */
int x1_xglCdReading(void);
void x1_xglCdReset(void);
void x1_xglCdArcCheck(void);
void x1_xglClockUInt2DayTime(XglClock *clock_time, unsigned int elapsed);
int x1_xglCdStreamClose(CdStreamParam *stream);
void x1_xglCdStreamParamInit(CdStreamParam *param);
void x1_xglCdStreamReadRingCore(CdStreamParam *stream);
int x1_xglCdStreamReadRing(CdStreamParam *stream, int bytes);
int x1_xglCdStreamOpen(CdStreamParam *stream, const char *path);
int x1_xglCdStreamRewind(CdStreamParam *stream);

#endif /* INCLUDE_MAIN_XGL_CD_H */
