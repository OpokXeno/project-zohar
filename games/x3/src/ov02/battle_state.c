/*
 * The E.S. battle state (robo table): the load of the battle data file, the reset of every battle subsystem for an E.S.
 * battle and its shutdown.
 */
#include "common.h"
#include "ov02/robo_battle_table.h"
#include "main/xgl_render.h"
#include "ov02/battle_advance.h"
#include "ov02/calc.h"
#include "ov02/unit_side_table.h"
#include "ov02/battle_turn_order.h"
#include "ov02/boost_gauge.h"
#include "ov02/actionSession.h"
#include "ov02/battleMapRecord.h"
#include "ov02/target_queue.h"
#include "ov02/battle_model_load.h"
#include "ov02/battle_drops.h"
#include "ov02/battle_sound_slots.h"
#include "ov02/cursor_memory.h"
#include "ov02/unit_tbl.h"
#include "ov02/kaogura.h"
#include "ov02/robo.h"
#include "ov02/robo_state.h"
#include "ov02/robo_attackseq.h"
#include "main/runtime.h"

typedef int s32;
s32 x3_xglCdReadQueuedCount();
void x3_xcBlockClear(void *block);
void x3_xcLoadFile();
s32 x3_moveScriptBufferGet();
void x3_xglSleep();
/* Command word of the file load (the command field of FileLoadCommandRecord). */
#define FILE_LOAD_COMMAND_WORD 0x06020001

/* Four-word command record filled in place and handed to xcBlockClear/xcLoadFile. */
typedef struct FileLoadCommandRecord {
    s32 commandHandle;  /* 0x00: written by xcBlockClear, cleared before the send */
    s32 command;        /* 0x04: command word, FILE_LOAD_COMMAND_WORD */
    s32 soundTableBase; /* 0x08: result of moveScriptBufferGet */
    s32 reserved;       /* 0x0C: always zero */
} FileLoadCommandRecord;

/* Clears a file load command record, fills it with the file load command and waits until the CD queue is empty. */
void x3_battleSendCommandAndWait(void) {
    FileLoadCommandRecord commandRecord;
    /* The volatile pad keeps the frame layout of the original; it is not data. */
    volatile unsigned int stackPad;

    x3_xcBlockClear(&commandRecord.commandHandle);
    commandRecord.commandHandle = 0;
    commandRecord.command = FILE_LOAD_COMMAND_WORD;
    commandRecord.reserved = 0;
    commandRecord.soundTableBase = x3_moveScriptBufferGet();
    x3_xcLoadFile(&commandRecord.commandHandle);
    while (x3_xglCdReadQueuedCount(0) != 0) {
        x3_xglSleep();
    }
}

void x3_roboEffectRefsReset();
void x3_gifStateResetTimings();
void x3_roboUnitTableSerialBump();
void x3_roboOrderReset();
void x3_battleCameraShotReset();
void x3_unitCommandSlotsReset();
void x3_battleSourceTableInit();
void x3_seInitFlagClearThunk();

/* Resets the battle state: the robo table, the sound, the callbacks, the entry pools and the scene tables. */
void x3_roboBattleStateReset(void) {
    memset(&x3_gRoboBattleTable, 0, sizeof(RoboBattleTable));
    x3_faceCutInsInit();
    x3_battleResetCallbacksAndTables();
    x3_battleSceneFrameCountReset();
    x3_battleVPadReset();
    x3_soundSlotSystemReset();
    x3_soundToggleReset();
    x3_targetQueueNoOp();
    x3_boostGaugeTableInit();
    x3_battleEntryClearPools();
    x3_battleMapReset();
    x3_unitInit();
    x3_battleTablesReset();
    x3_sbScriptImageInit();
    x3_advanceInit();
    x3_actionCommandQueuesInit();
    x3_targetQueueClear();
    x3_cursorMemoryReset();
    x3_battleSpoilsReset();
    x3_seInitFlagClearThunk();
    x3_roboBattleFlowInit();
    x3_roboEffectRefsReset();
    x3_roboAttackSeqClear();
    x3_battleCameraShotReset();
    x3_roboOrderReset();
    x3_unitCommandSlotsReset();
    x3_battleSourceTableInit();
    x3_gifStateResetTimings();
    x3_roboUnitTableSerialBump();
}

extern XglRenderStateBlock x3_gRenderStateBlock; /* main render state block */
void x3_roboScriptReleaseThreads(void);
void x3_faceCutInsShutdown(void);
void x3_roboMapDestroy(RoboBattleState *state);
void x3_battleSourceTableInitWithCallback(void);

/* Stops the robo scripts, removes every battle unit and releases the sound and the battle records. */
void x3_battleShutdown(void) {
    s32 i;

    x3_roboScriptReleaseThreads();
    x3_gRenderStateBlock.finalPacketCallbacks[RENDER_FINAL_CALLBACK_BATTLE] = 0;
    x3_calcPara2Org();
    for (i = 0; i < ROBO_BATTLE_UNIT_COUNT; i++) {
        x3_battleActorRemove(&x3_gRoboBattleTable.units[i], 0);
    }
    x3_roboMapDestroy(&x3_gRoboBattleTable.state);
    x3_battleSourceTableInitWithCallback();
    x3_faceCutInsShutdown();
}
