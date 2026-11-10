#ifndef INCLUDE_MAIN_RES_GET_PATH_H
#define INCLUDE_MAIN_RES_GET_PATH_H

#include "shared.h"

/*
 * The resource record RES_loadFile hands back for an actor (its `resource`
 * pointer, see struct Actor in src/main/res_get_path.c). Two views share the
 * first bytes of the record:
 *   - ACT_loadResource (src/main/act_2.c) reads the model, matrix and move
 *     pointers of a model block's header
 *   - command_loadmot (src/main/res_get_path.c) writes and RES_GetFootStepNo
 *     reads the footstep number byte at +6 of a motion pack, which is the
 *     pack file itself and has no header in front of it.
 * The original overlaid the two because both were 32-bit words. They are
 * records of different resource types and never describe the same block.
 */
typedef struct ActorResource {
    union {
        struct {
            void *model;
            void *matrices;
            void *move;
        };
        struct {
            unsigned char unmodeled_000[6];
            u8 foot_step_no; /* +0x6 of the motion pack file */
        };
    };
} ActorResource;

/*
 * The header of a model block (RES_TYPE_MODEL, RES_TYPE_MODEL_NO_JOINTS): the
 * files of the model, each null when the model has none. The files follow the
 * header in the same allocation, each aligned to 16 bytes. The joint file of a
 * model that was first loaded without joints lies in a slot of its own.
 *
 * The original header had three 4-byte pointers and a spare word, 16 bytes,
 * and the table counts it with that size.
 */
typedef struct ResourceFileSet {
    void *first_file;  /* the model (.lex) */
    void *second_file; /* the texture set (.xtx) */
    void *third_file;  /* the joints (.jnt) */
    u8 unmodeled_0c[4];
} ResourceFileSet;
#define RES_FILE_SET_ORIGINAL_BYTES 16

/*
 * The header of a map block (RES_TYPE_MAP): the placement matrix and the files
 * of the map, each null when the map has none. The files follow the header in
 * the same allocation, each aligned to 16 bytes.
 *
 * The original header had five 4-byte pointers, 12 spare bytes and the matrix,
 * 96 bytes, and the table counts it with that size.
 */
typedef struct SubMapLoadState {
    float (*matrix)[4];
    void *lex_file;
    void *texture_file;
    void *id_file;
    void *think_file;
    u8 unmodeled_14[12];
    float matrix_storage[4][4] __attribute__((aligned(16)));
} SubMapLoadState;
#define RES_MAP_HEADER_ORIGINAL_BYTES 0x60

/*
 * One entry of the resource table (GameResource, 128 entries).
 *
 * address is the entry's own allocation: the resource of a loaded entry, and a
 * small block that holds no data for the first free entry, which the original
 * pointed at the first free byte of its area. Entries behind the first free
 * one have a null address. Nothing may be stored at the address of a free
 * entry: memory for temporary use comes from GameResourceGetFreeAddr and
 * GameResourceWorkAlloc.
 *
 * size is counted in the original's bytes: for a loaded entry the size of the
 * resource rounded up to 64, for the first free entry the rest of the area.
 * handle is the resource id, or the random token GameResourceAlloc assigns
 * with xglSRand(). state is -1 for a free entry and the resource type of a
 * loaded one.
 */
typedef struct GameResourceEntry {
    unsigned char *address;
    int size;
    int handle;
    int state; /* -1 = free */
} GameResourceEntry;

/* Number of GameResource[] entries. */
#define GAME_RESOURCE_COUNT 0x80

/* GameResourceInit arguments used by the test screens (also in wind_test and
 * hair_test). The first argument named the place of the area and is not used
 * any more: the macro stays 0 until those files stop passing it. */
#define GAME_RESOURCE_BASE_ADDRESS 0
#define GAME_RESOURCE_BUFFER_SIZE 0x06000000
/* The size of the area of the play session. */
#define GAME_RESOURCE_SESSION_SIZE 0x01000000
/* GameResourceEntry.state of a free block. */
#define GAME_RESOURCE_FREE (-1)

/* Resource kinds: the second argument of RES_loadFile, stored in
 * GameResourceEntry.state once the block is loaded (see RES_loadFileSub). */
enum ResourceType {
    RES_TYPE_MODEL = 0,           /* actor model: .lex, .xtx and .jnt */
    RES_TYPE_MAP = 1,             /* map: .lex, .xtx, .id and think file */
    RES_TYPE_MOTION = 2,          /* motion pack by id: data\motion\<base>.fpk */
    RES_TYPE_MOTION_NAMED = 3,    /* motion pack by file name */
    RES_TYPE_MODEL_NO_JOINTS = 4, /* actor model without the .jnt file */
    RES_TYPE_FILE = 5,            /* plain file under data\ */
    RES_TYPE_EFFECT = 6,          /* effect, read by the effect library */
    RES_TYPE_JOINTS = 7,          /* .jnt file only */
    RES_TYPE_ENEMY_PRESET = 8,    /* enemy preset, read into the preset buffer */
    RES_TYPE_ALLOC = 9,           /* raw block taken by GameResourceAlloc */
    RES_TYPE_MOVIE = 10,          /* small movie (mvsNNNN.ipu) */
    RES_TYPE_TEXTURE = 11         /* texture (fmNNNN.xtx) */
};

/* RES_loadFile command: pick the existing block or the first free one. */
#define RES_LOAD_ANY_BLOCK (-1)

/*
 * The functions and data of the resource system that other files use. The
 * full interface, with the functions whose prototypes differ from the
 * original's, is in src/main/res_get_path.h.
 */
/* The first file that the loaded slot was read from, empty when it has none (for debug panels). */
const char *x1_GameResourceName(int slot);
unsigned char *x1_GameResourceWorkAlloc(int size);
void x1_GameResourceWorkReload(void);
extern unsigned char x1_ModelPath;
int x1_RES_GetEnemySeBank(int sound_id);
void x1_GameResourceReset(int slot);
void x1_RES_GetMdlFileName(char *destination, int selector);
int x1_RES_GetEnemySeType(int sound_id);
void x1_GameResourceLoad(int scene_id);
extern void *x1_GameResourceAlloc(int size);

#endif /* INCLUDE_MAIN_RES_GET_PATH_H */
