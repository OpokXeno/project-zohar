/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_BATTLE_TABLE_H
#define INCLUDE_OV02_ROBO_BATTLE_TABLE_H

/* The robo battle table of ov02/robo_battle, also read and written by ov02/robo_order. */

#include "ov02/robo.h"
#include "ov02/robo_map.h"

#define ROBO_BATTLE_UNIT_COUNT 0xD
/* The player slots come first; the enemy slots are the rest. */
#define ROBO_BATTLE_PLAYER_COUNT 4

/* gRoboBattleTable, 0x2860 bytes (cleared whole by roboBattleStateReset). */
typedef struct RoboBattleTable {
    BattleActor units[ROBO_BATTLE_UNIT_COUNT];     /* +0x0000 */
    BattleActor *deadList[ROBO_BATTLE_UNIT_COUNT]; /* +0x2630: the dead list (apDeadList), filled by roboDeadListAdd */
    int deadListCount;                             /* +0x2664: the dead list count (nDeadListNum), cleared each turn */
    unsigned char unk_2668[0x2670 - 0x2668];
    RoboBattleState state; /* +0x2670: roboBattleStateBlockGet */
    int playerResult;      /* +0x2830: returned by roboPlayerAliveScan */
    int enemyResult;       /* +0x2834: returned by roboEnemyAliveScan */
    int specialFlags;    /* +0x2838: the special frameCounter word of the battle, written by the native specialFlag (no
                            unit) */
    int resumeRequested; /* +0x283C: set to 1 by roboResumeRequest with the resume action; read by roboBattleMainLoop */
    int unk_2840;        /* +0x2840 */
    int remainingEnemies;    /* +0x2844 */
    int startMode;           /* +0x2848: the start mode, the argument of roboOrderStart */
    int frameCounter;        /* +0x284C: a frame counter, returned by roboBattleFrameCountGet */
    int serial;              /* +0x2850: bumped by roboUnitTableSerialBump, returned by roboSerialGet */
    int openingSoundStarted; /* +0x2854 */
    int exitRequested;       /* +0x2858: leave the ended battle (roboBattleMainLoop, roboBattleExitRequest) */
    int softResetAllowed;    /* +0x285C: allows the soft reset; cleared while the reserves load */
} RoboBattleTable;

extern RoboBattleTable x3_gRoboBattleTable;

#endif /* INCLUDE_OV02_ROBO_BATTLE_TABLE_H */
