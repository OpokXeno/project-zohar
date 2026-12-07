/* header_harvest: hand-maintained (the battle bench state of ov02/test). */
#ifndef INCLUDE_OV02_BATTLE_BENCH_H
#define INCLUDE_OV02_BATTLE_BENCH_H

#include "shared.h"

/* The state of the development battle bench: the sound work block, the loop counters and the rows chosen in its menus.
 * The robo startup code reads stage[0] and the camera shot code reads armed[0], so both files name the members here. */
typedef struct BattleBench {
    void *soundWorkMemory;
    s16 sampleAverage; /* the average of the last voice samples, written by the timer sample callback */
    s16 sampleAverageHigh;
    s32 hold[3]; /* the three counts of the loop line: passes, resumed with 1 and resumed with 2 */
    /* The ids of the selected menu rows: 0 main loop, 1 link rate, 2 hit, 3 encounter, 4 anima awakening, 5 enemy add,
     * 6 move script select. Stage 7 is the scene hold flag. */
    s32 stage[8];
    /* 0 is the camera hold flag (the debug camera request), 1 full HP at the start, 2 PC plus one. */
    s32 armed[5];
} BattleBench;

#define BATTLE_BENCH_STAGE_MAIN_LOOP 0
#define BATTLE_BENCH_STAGE_HIT 2
#define BATTLE_BENCH_STAGE_ENCOUNTER 3
#define BATTLE_BENCH_STAGE_ANIMA 4
#define BATTLE_BENCH_STAGE_SCENE_HOLD 7
#define BATTLE_BENCH_ARMED_CAMERA_HOLD 0
#define BATTLE_BENCH_ARMED_FULL_HP 1
#define BATTLE_BENCH_ARMED_PC_PLUS_ONE 2

extern BattleBench x3_gBattleBench;

#endif /* INCLUDE_OV02_BATTLE_BENCH_H */
