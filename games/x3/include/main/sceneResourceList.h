/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SCENERESOURCELIST_H
#define INCLUDE_MAIN_SCENERESOURCELIST_H

/* Types of the scene resource list parser (main/sceneResourceList.c; the list is cf\NNNN.t, not an effect script),
 * shared with the loaders that read it. */

/* One 16-byte record of the list at +0x2D4 (the event name and the two mapse sound bank list names); byte 0x0F is
 * cleared when a record is appended. */
typedef struct SceneListRecordHead {
    unsigned char assetName[0xF];
    signed char nameTerminator;
} SceneListRecordHead;

/* Capacities of the SceneResourceList arrays. */
#define SCENE_LIST_PAIR_MAX 32
#define SCENE_LIST_TRIPLE_MAX 4
#define SCENE_LIST_KEY_MAX 32

/* The parsed scene resource list (0x304 bytes): each count is followed by its key array. The key tables are submitted
 * to the pool loader by sceneListSubmitKeys, and another loader fills the same block: matchIds holds the matched ids,
 * effectIndexes the effect indexes. */
typedef struct SceneResourceList {
    int listKey;                            /* 0x000 */
    unsigned int sceneKind;                 /* 0x004 */
    int mapKey;                             /* 0x008: key table 1 key of the sceneKind line's record name */
    int pairCount;                          /* 0x00C */
    int pairKeysA[SCENE_LIST_PAIR_MAX];     /* 0x010 */
    int pairKeysB[SCENE_LIST_PAIR_MAX];     /* 0x090 */
    int tripleCount;                        /* 0x110 */
    int tripleKeysA[SCENE_LIST_TRIPLE_MAX]; /* 0x114 */
    int tripleKeysB[SCENE_LIST_TRIPLE_MAX]; /* 0x124 */
    int tripleKeysC[SCENE_LIST_TRIPLE_MAX]; /* 0x134 */
    int listCountA;                         /* 0x144 */
    int listKeysA[SCENE_LIST_KEY_MAX];      /* 0x148 */
    int matchIdCount;                       /* 0x1C8 */
    int matchIds[SCENE_LIST_KEY_MAX];       /* 0x1CC */
    int effectIndexCount;                   /* 0x24C */
    int effectIndexes[SCENE_LIST_KEY_MAX];  /* 0x250 */
    int effectRecordCount;                  /* 0x2D0 */
    SceneListRecordHead effectRecords[3];   /* 0x2D4 */
} SceneResourceList;

#endif
