#ifndef INCLUDE_MAIN_XGL_MC_REQUEST_H
#define INCLUDE_MAIN_XGL_MC_REQUEST_H

#include "shared.h"

/* Functions of src/main/xgl_mc_request.c that other files call. The card the module sees is the one of
 * engine/zgs_card.h, a folder of save stores. */

/* One request of the xglMc queue: the save number (the folder suffix 00..99, -1 for the list and EXIST
 * requests), its buffer and size, and
 * a callback the list and old-data scans call per entry (with the result,
 * and the entry bytes for the old-data check).  The callback is unprototyped
 * because the callers differ: DebugCallbackLog takes the result
 * only, McOldDataCheckCallback the result and the entry. */
typedef struct McFileRequest {
    int saveNumber;
    void *bufferAddress;
    int contentsSize;
    int (*callback)();
} McFileRequest;

/* The icon.sys contents of a save folder (0x3C4 bytes, byte aligned). */
#define MC_ICON_TITLE_CHARS 34
typedef struct McIconSys {
    unsigned char header[0xC0];                      /* +0x000: the fields before the title */
    unsigned char titleName[MC_ICON_TITLE_CHARS][2]; /* +0x0C0: the SJIS title */
    unsigned char iconFileNames[3][0x40];            /* +0x104: the list, copy and delete icon file names */
    unsigned char reserved[0x200]; /* +0x1C4: the reserved tail, cleared before a save writes icon.sys */
} McIconSys;

/* The create request's buffer (carddata of the save screen): a table of file offsets (file k spans
 * offset[k]..offset[k + 1], each start rounded up to 64 bytes, relative to the end of the rounded header
 * size offset[0]), then at +0x40 the icon.sys contents. */
typedef struct McCreateFileTable {
    int fileOffsets[16];
    McIconSys icon;
} McCreateFileTable;
_Static_assert(sizeof(McIconSys) == 0x3C4, "icon.sys is 0x3C4 bytes");

/* Starts the card the module sees (engine/zgs_card.h): every file closed, no result waiting. */
void x3_xglMcCardInit(void);
void x3_xglMcReset(void);
/* Returns the status word of the card state. */
int x3_xglMcGetState(void);
int x3_xglMcMain(void);
int x3_xglMcRequest(int port, int command, McFileRequest *fileRequest, int *callerResult);
/* Writes the number of a save (when positive) and a name text (when not null) into the title of the icon.sys of
 * the create request's buffer. */
void x3_xglMcSetIconTitle(McCreateFileTable *table, int number, const char *text);
/* The blocking helpers of the debug screens: read or write one file of the card at path. */
int x3_xglMcEasyLoad(const char *path, void *loadedContents, int loadedSize);
int x3_xglMcEasySave(const char *path, const void *contentsToSave, int saveSize);

#endif /* INCLUDE_MAIN_XGL_MC_REQUEST_H */
