#ifndef INCLUDE_MAIN_XGL_CD_H
#define INCLUDE_MAIN_XGL_CD_H

/* Functions of src/main/xgl_cd.c that other files call. */

/* The clock reading xglClockRead fills and xglClockDayTime2UInt / xglClockUInt2DayTime convert. */
typedef struct XglClock {
    unsigned char status;
    unsigned char second;
    unsigned char minute;
    unsigned char hour;
    unsigned char day;
    unsigned char month;
    unsigned short year;
} XglClock;

/* xglClockRead fills clock from the PS2's real-time clock (read again every few calls);
 * xglClockDayTime2UInt turns a reading into seconds since 2000-01-01 00:00:00 and xglClockUInt2DayTime
 * does the reverse for a duration elapsed since then. */
void x2_xglClockRead(XglClock *clock);
unsigned int x2_xglClockDayTime2UInt(XglClock *clock_time);
void x2_xglClockUInt2DayTime(XglClock *clock_time, unsigned int elapsed);

/* xglCdGetFilePos and xglCdGetFileData fill a 0x30-byte file-position record;
 * only its leading lbn word is evidenced by the callers in xgl_cd.c. */
typedef struct CdFilePosition {
    unsigned int lbn;
    int stored_bytes;
    unsigned char unmodeled_08[0x1c];
    unsigned char source;
    unsigned char unmodeled_25;
    /* Set to 1 for every loose ISO file too, so it does not mean "is packed" there: the read takes the extract path
     * and checks the ARX signature. */
    unsigned char packed;
    unsigned char unmodeled_27;
    int descriptor;
    int size_bytes;
} CdFilePosition;

/* Where a file is read from (CdFilePosition.source, CdStreamParam.source). */
#define CD_SOURCE_DISC 0
#define CD_SOURCE_HOST 1
#define CD_SOURCE_HDD 2

typedef struct StreamXssBuffer StreamXssBuffer;

typedef struct StreamRing StreamRing;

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
    /* The current byte of the interleave map and how many of its bits are left. */
    unsigned char map_byte;
    unsigned char bits_left;
    short sectors;
};

/* A stream record; xgl_1.c reads movies through one. */
struct CdStreamParam {
    /* The XSS interleave state; a stream that has one reads through
     * StreamReadRingCoreXss (xglCdStreamReadRingCore). */
    StreamXssBuffer *xss; /* +0x00 */
    /* Set once the stream has no bytes left (xglCdStreamRead and the ring
     * readers); cleared by xglCdStreamSeek and xglCdStreamParamInit. */
    unsigned char exhausted; /* +0x04 */
    /* CD_SOURCE_*: xglCdStreamSeek, xglCdStreamClose, xglCdStreamStat and
     * StreamReadRingCoreSub switch on this byte. */
    unsigned char source; /* +0x05 */
    short block_count;
    int sector_position; /* +0x08: advanced by StreamReadRingCoreSub */
    int block_size;      /* +0x0c: xglCdStreamRead pads reads to it */
    int descriptor;      /* +0x10 */
    int file_byte_count; /* +0x14 */
    int remaining;       /* +0x18: bytes not yet transferred into the stream rings. */
    int ring_size;
    StreamRing ring;           /* +0x20 */
    StreamRing alternate_ring; /* +0x30 */
};

/* A CD sector is 2048 bytes (1 << CD_SECTOR_SHIFT). */
#define CD_SECTOR_SHIFT 11

/* Fills position for path without reading: -1 when the file is missing, 0 otherwise. */
int x2_xglCdGetFileData(const char *path, CdFilePosition *position);
void x2_xglCdArcCheck(void);
/* Opens path for a reader of its own (a movie): the caller closes the file. Null when it does not exist. */
struct ZfsFile;
struct ZfsFile *x2_xglCdOpenStream(const char *path);
/* A callback gets the event, its value and the read tag that was current when the read was asked for. */
typedef void CdCompletionCallback(int event, int value, int tag);

/* The two built-in callbacks, which ignore every event. */
void x2_xglCdDummyCallback(int event, int value, int tag);
void x2_xglCdDefaultCallback(int event, int value, int tag);
/* The name of the lookup that a callback is told about with its first event. */
const char *x2_xglCdLookupName(void);

/* What a read may name in place of a callback of its own: the current global callback, or one
 * of the built-in ones. */
#define CD_NOTIFY_CURRENT ((CdCompletionCallback *)0)
#define CD_NOTIFY_DUMMY x2_xglCdDummyCallback
#define CD_NOTIFY_DEFAULT x2_xglCdDefaultCallback
/* xglCdReadFilePart mode bits: queue or start the read and return at once; leave the data packed
 * where it was read; read even while another read is active (only as the whole mode). */
#define CD_READ_SYNC 0
#define CD_READ_ASYNC 1
#define CD_READ_NO_EXTRACT 2
#define CD_READ_WHILE_BUSY 4

/* Overlay numbers for xglCdLoadOverlay. */
#define OVERLAY_TITLE 2

int x2_xglCdReadFilePart(const char *name, void *buffer, int mode, CdCompletionCallback *notify, int offset, int length);
int x2_xglCdReadFile(const char *name, void *buffer, int mode, CdCompletionCallback *notify);
int x2_xglCdSifLoadModule(const char *path, const char *args);
void x2_xglCdInitial(void);
void x2_xglCdOpenDevice(void);
void x2_xglCdControlThread(void);
void x2_xglCdLoadOverlay(int overlay);
int x2_xglCdServiceIfPending(void);
/* The disc's archive flags, 0 with no disc, or a negative value while it cannot be used. */
/* What xglCdDiskCheck returns: the story archives a disc holds (one flag for each retail disc),
 * the value of a disc that holds everything, or a negative code while no usable disc is ready. */
#define CD_DISC_FLAG_ARC10 1
#define CD_DISC_FLAG_ARC20 2
#define CD_DISC_FLAGS_DUAL_LAYER 0x7f
#define CD_CHECK_UNSUPPORTED (-1)
int x2_xglCdDiskCheck(void);
/* The stream-service flag; nonzero while a stream is being serviced. */
signed char x2_xglCdGetServicePending(void);
/* Nonzero when the CD side has finished its last request. */
int x2_xglCdSyncDone(void);
void x2_xglCdSetReadTag(int value);
int x2_xglCdGetFileSize(const char *path);
void x2_xglCdReadCancel(int immediate);
int x2_xglCdStreamOpen(CdStreamParam *stream, const char *path);
int x2_xglCdStreamClose(CdStreamParam *stream);
int x2_xglCdStreamRead(CdStreamParam *stream, unsigned char *buffer, int byte_count);
int x2_xglCdStreamReadRing(CdStreamParam *stream, int bytes);
int x2_xglCdStreamSeek(CdStreamParam *stream, int sector);
void x2_xglCdStreamRewind(CdStreamParam *stream);
int x2_xglCdStreamStat(CdStreamParam *stream);
void x2_xglCdStreamParamInit(CdStreamParam *stream);
void x2_xglCdStreamReadRingCore(CdStreamParam *stream);
void x2_xglCdReset(void);
void x2_xglCdPowerOffCB(void);
CdCompletionCallback *x2_xglCdSetCallback(CdCompletionCallback *new_callback);

/* Directory names of the save data folders of the earlier games. xglMcBasePaths points at them. */
extern char x2_xglMcSaveDirBaslus20469[24];
extern char x2_xglMcSaveDirBislps29005[24];
extern char x2_xglMcSaveDirBislps25353[16];

#endif /* INCLUDE_MAIN_XGL_CD_H */
