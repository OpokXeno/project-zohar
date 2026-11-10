/*
 * The interface of the resource system (src/main/res_get_path.c).
 *
 * include/main/res_get_path.h has the types and the declarations that other
 * files already share. This header adds the rest. A file that calls the
 * resource system includes this one and declares nothing of it by itself.
 */

#ifndef SRC_MAIN_RES_GET_PATH_H
#define SRC_MAIN_RES_GET_PATH_H

#include "shared.h"
#include "main/res_get_path.h"

/*
 * Loads the resource of a type and numeric id into slot command, or with
 * RES_LOAD_ANY_BLOCK returns the loaded resource with that type and id and
 * loads it into the first free slot when there is none. The low 16 bits of
 * callback are the type. Returns the resource, or null.
 *
 * The original took the id or the address of a name in resource_id and the
 * address of a loader in flags. A name is given to RES_loadFileName here, and
 * the two loaders that existed (effects and enemy presets) are chosen by the
 * scene script commands of this file, so flags has to be 0.
 */
void *x1_RES_loadFile(int command, int callback, int resource_id, int flags);
/* The same for the types that take a name: RES_TYPE_MOTION_NAMED and
 * RES_TYPE_FILE. For RES_TYPE_FILE the high 16 bits of callback are the number
 * of bytes left free in front of the file. */
void *x1_RES_loadFileName(int command, int callback, const char *name, int flags);

/*
 * Sets up the table for an area of size bytes and frees what it held. The
 * original took the address of the area first. The argument is still there
 * for the callers that pass it and is not used.
 */
void x1_GameResourceInit(int unused_area, int size);
/* Frees slot and every slot behind it and gives their space back to slot. */
void x1_GameResourceReset(int slot);
/* Reads the resource script of a scene and its archive ahead of time. */
void x1_GameResourcePreLoad(int scene_number);
/* Loads the resources of a scene: runs its resource script. */
void x1_GameResourceLoad(int scene_id);
/* Index of the first slot with this type and id, -1 for any. -1 when none. */
int x1_GameResourceSearch(int type, int key);
/* Index of the slot whose address this is, or -1. */
int x1_GameResourceGetIndex(void *address);

/*
 * Takes size bytes, rounded up to 64, as a slot of its own. Returns the block,
 * zero-filled, or null when the table is full. The block has exactly this size:
 * the original's callers could write behind it into the free area and claim
 * the bytes afterwards with GameResourceRealloc, which is not possible here.
 */
extern void *x1_GameResourceAlloc(int size);
/*
 * Changes the size of the last used slot's block. Returns the block, or null
 * when address is not the last used slot. A block that grows MOVES: the
 * caller has to go on with the returned pointer. The original returned the
 * address it was given.
 */
void *x1_GameResourceRealloc(void *address, int size);

/*
 * Memory for temporary use: a block at least as large as the free part of the
 * area, which the original handed out as the address of its first free byte.
 * It is one block of the size of the whole area, which no resource shares. It
 * stays where it is until the table is initialised again, and its contents
 * last until the next user of this function or of GameResourceWorkAlloc.
 */
void *x1_GameResourceGetFreeAddr(void);
/* Bytes of the block that GameResourceGetFreeAddr returned last. */
int x1_GameResourceGetFreeSize(void);
/*
 * Memory for a screen that borrows the free part of the area: the same block,
 * with at least size bytes. Notes whether the
 * original's area had this much free, for GameResourceWorkReload.
 */
unsigned char *x1_GameResourceWorkAlloc(int size);
/* After a borrow that did not fit, loads the current scene again. Otherwise
 * sets the map change fade. */
void x1_GameResourceWorkReload(void);

/*
 * The reader of scene archives by itself, for tools and tests. A scene load opens and
 * closes the archive of its scene without these.
 *
 * arcOpen reads the archive at path in one piece and returns the number of its entries,
 * 0 when the file is missing. While an archive is open, RES_loadFile takes each file from
 * its next entry and uses no file names. arcNext takes the next entry by itself: it
 * copies the entry to address, expanding packed data, and returns its size, or only
 * returns the size for a null address. The archive closes behind its last entry.
 */
int x1_RES_arcOpen(const char *path);
int x1_RES_arcLeft(void);
int x1_RES_arcNext(void *address, int room);
void x1_RES_arcClose(void);

/* Prints a page of the table with the debug font when dump is not 0. */
void x1_GameResourceDump(int dump);

/* The scene directory in use and the path of a model. */
const char *x1_RES_getPath(void);
void x1_RES_GetMdlFileName(char *destination, int selector);
const char *x1_RES_GetMotBaseName(int id);

/* Names and numbers that the scene script's sound commands recorded. */
int x1_RES_GetEnemySeBank(int sound_id);
int x1_RES_GetEnemySeType(int sound_id);
int x1_RES_GetEnemySeFoot(int sound_id);
const char *x1_RES_GetEnemySeName(int index);
void x1_RES_GetLeaderSeName(char *dst);
void x1_RES_GetMapEnvSeName(char *name);

/* Data used by other translation units. */
extern u8 x1_ScenePath;
extern GameResourceEntry x1_GameResource[GAME_RESOURCE_COUNT];

extern void (*x1_GameResourceReadFileCallback)(void);

#endif /* SRC_MAIN_RES_GET_PATH_H */
