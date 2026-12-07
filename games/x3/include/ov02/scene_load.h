/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_SCENE_LOAD_H
#define INCLUDE_OV02_SCENE_LOAD_H

/* The battle setup and teardown, the lookup block (command queue) types and the scene script block. */

#include "shared.h"

#define DATA_LOOKUP_CAPACITY 12 /* items in a DataLookup block */

/* One 0x18-byte item of a lookup block. dataLookupAppend clears the word at +4 with an int store, which is why it is
 * a union there. */
struct DataLookupItem {
    int command; /* +0x00 */
    union {
        void (*nextStep)(int context);
        int word;
    } next; /* +0x04 */
    int unmodeled_08[4];
};

/* Lookup block (reached through DataTarget.lookup in battle_init.c, and as the command queue at +0x10 of an BattleUnit
 * in unit_cmd.c): up to DATA_LOOKUP_CAPACITY 0x18-byte items, the read cursor and the index of the last item (-1 when
 * empty). */
struct DataLookup {
    struct DataLookupItem items[DATA_LOOKUP_CAPACITY]; /* +0x00 */
    int cursor;                                        /* +0x120 */
    int lastIndex;                                     /* +0x124 */
    int flag;                                          /* +0x128 */
};

void x3_battleInit(void);
void x3_battleStepChainStart(void);
s32 x3_battleSceneIsDone(void);
void x3_battleSceneInit(void);
void x3_sceneStartSubsystem(void);
void x3_battleSceneTeardown(void);
void x3_battleSpoilsSpinWait(void);

/* The script block at gSceneScriptHandlerBlock: battleStepSceneScript stores the script handler, battleTestLoop (the
 * test loop) the clear colour. */
typedef struct SceneScriptBlock {
    unsigned char unmodeled_00[0x40];
    unsigned char color_b; /* +0x40 */
    unsigned char color_g; /* +0x41 */
    unsigned char color_r; /* +0x42 */
    unsigned char color_a; /* +0x43 */
    unsigned char unmodeled_44[0x190 - 0x44];
    void (*scriptHandler)(void); /* +0x190 */
} SceneScriptBlock;

extern SceneScriptBlock gSceneScriptHandlerBlock[];

#endif
