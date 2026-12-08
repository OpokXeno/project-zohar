#ifndef INCLUDE_MAIN_RES_GET_PATH_H
#define INCLUDE_MAIN_RES_GET_PATH_H

/* Functions of src/main/res_get_path.c that other files call. */

/* A completion callback stored in GameResBlock.tag (as a void * word): block index, buffer, size (gameResReadEvent
 * passes the state word it stored on event 1) and the GameResBlock.value word. */
typedef void (*GameResCallback)(int index, void *buffer, unsigned int size, void *value);

/* One entry of the block table gameResBlockTable (0x14 bytes in the original), indexed by slot. The table
 * describes memory blocks in address order; CD reads and other allocations (e.g. the pool
 * cfeNodePoolInit takes through GameResBufferAlloc) share it:
 *   buffer: block start; 0 ends the table (every search stops there).
 *   size:   block bytes (GameResBlockAssign splits, GameResBlockFree merges by adding sizes).
 *   owner:  0 when free; a resource id, or GAME_RES_OWNER plus bits 8-23 of the buffer's
 *           offset in the managed range for a block allocated without an owner (GameResBlockAlloc with owner 0,
 *           named loads and anonymous allocations alike). Entry 0's owner is the first
 *           index the best-fit search GameResBlockFindBestFit starts at.
 *   tag:    completion callback of a read into the block, 0 when idle.
 *   value:  word handed back to that callback (copied from xglCdSlotValue). */
typedef struct GameResBlock {
    void *buffer;
    unsigned int size;
    int owner;
    void *tag;
    void *value;
} GameResBlock;

/* Entries of gameResBlockTable; every search walks indexes 1 .. GAME_RES_BLOCK_COUNT - 1. */
#define GAME_RES_BLOCK_COUNT 0x80

extern GameResBlock x2_gameResBlockTable[];

/* The resource area: the memory the original had from 0x01000000 to the end of its RAM, 16 MiB that Game() hands to
 * GameResourceInit. GameResourceArea returns its start; the buffer is obtained on the first call and kept. Code that
 * used fixed addresses inside it (the image buffers of the disc-change and synopsis screens) takes offsets from it. */
#define GAME_RES_AREA_SIZE 0x1000000
void *x2_GameResourceArea(void);

/* Header of a file-set block (xglCdLoadFileSet), at the start of the block GameResLoadID returns: the data address
 * of each file of the set, 0 for a file that is missing. It lies within the GAME_RES_NAME_HEADER_SIZE (0x40) bytes
 * before the data. For a model set: pxy the model pack, txy the texture, xhr the hierarchy, epf the look links and
 * xap the slot table (the .xap file). A map set (xglCdLoadBinFileSet) uses epf for its .id file, xap for the .bin
 * script image and xapBytes for that image's size. */
typedef struct CdFileSetHeader {
    char *pxy;
    char *txy;
    char *xhr;
    char *epf;
    char *xap;
    int xapBytes;
} CdFileSetHeader;

/* Starts the resource manager over the memory range [base, base + size): entry 0 of gameResBlockTable records the
 * range, then the slot selection, the descriptor tables and the sound record table are reset. */
void x2_GameResourceInit(void *base, unsigned int size);
void x2_GameResourceReset(void);
void x2_GameResourceWorkReload(void);
void *x2_GameResBufferAlloc(int size);
/* Frees the block that starts at buffer / the block owned by owner. */
int x2_GameResBlockFreeByBuffer(void *buffer);
int x2_GameResBlockFreeByOwner(int owner);
/* The start of the largest free block, and its size in *size when that is not null. */
void *x2_GameResourceGetFreeAddr(unsigned int *size);
/* The block of resource id: its start (0 when not loaded) and its size in *outSize when that is not null. */
void *x2_GameResFindID(int resourceId, int *outSize);
int x2_GameResLoadID(int id, void **buffer, unsigned int *size, GameResCallback callback);
int x2_GameResLoadName(const char *name, void **data, unsigned int *size, GameResCallback callback);
/* Reserves the largest free run of blocks for at least bytes_wanted bytes and returns its start; the first call
 * records it as the arena (gameResArenaStart .. gameResArenaEnd), later ones as the work area. */
void *x2_GameResourceWorkAlloc(unsigned int bytes_wanted);
/* Ends the arena (or work area) GameResourceWorkAlloc recorded and clears the recorded ranges. */
void x2_GameResArenaRelease(void);

/* The jump point resJumpRecordSet stores: x, y, z and the radius within which resJumpPointsUpdate loads its CF file. */
typedef struct ResJumpPoint {
    float value[4];
} ResJumpPoint;

/* The CF file (script) state: resLoadCfFile reads the file of resource id, resApplyCfFile applies it,
 * resResetScriptState clears what it set up. */
void x2_resLoadCfFile(int id);
void x2_resApplyCfFile(int id);
void x2_resResetScriptState(void);
void x2_resSelectSlot(int search);
void x2_resResetDescriptorTables(void);
void x2_resJumpPointsUpdate(void);
/* Stores point as the jump point of record index (a new record at the end when index is negative) for CF file cfId. */
void x2_resJumpRecordSet(int index, int cfId, ResJumpPoint *point);
void x2_resGetEntryTables(unsigned int **first, unsigned int **second);
void x2_cdSlotTestOnStart(void);

/* The player's resource slots. */
void x2_resPlayerSlotsInit(void);
void x2_resPlayerSlotsReset(void);
void x2_resPlayerSlotUpdate(int slot);
int x2_resPlayerSlotFindByOwner(int owner);
void x2_resPlayerSlotLoadID(int slot, int value, void **out);

/* Sound state: the field/default restore pair, the footstep banks and the BGM name. */
void x2_seStateClear(void);
void x2_seStateRestoreDefault(void);
void x2_seStateRestoreField(void);
void x2_seFootBanksLoad(void);
int x2_seFootBankFromKind(int kind, int code);
void x2_seBgmNameSet(char *name);
/* Index into the BGM name list the CF script keeps; resetting the resource state clears it. */
extern unsigned char x2_bgmNameListIndex;
void x2_soundReset(void);
void x2_soundRestart(void);
void x2_soundRestartKeepSkipSe(void);

/* xglCdBuildFileName writes the group prefix and the name of file_id to buffer and returns the end of the written
 * name; xglCdFindFileName returns the name of file_id within its group (0 when no group holds it). */
char *x2_xglCdBuildFileName(char *buffer, unsigned int file_id);
char *x2_xglCdFindFileName(unsigned int file_id);

/* The sound records of resRecordTable: seVoiceRecordSet stores a voice with its volume and pan,
 * seVoiceRecordAddAt one that follows the emitter position (three floats) and seVoicePanVolumeFromPosition turns a
 * position into the packed (volume << 8) + pan the record update applies. */
void x2_seVoiceRecordSet(unsigned int voice, unsigned int volume, unsigned int pan);
void x2_seVoiceRecordAddAt(int voice, float *position);
unsigned int x2_seVoicePanVolumeFromPosition(float *position);

#endif /* INCLUDE_MAIN_RES_GET_PATH_H */
