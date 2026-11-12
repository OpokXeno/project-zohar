#include "common.h"
#include "shared.h"
#include "main/control_entry.h"
#include "main/party.h"
#include "main/ssd_1.h"
#include "main/xgl_1.h"
#include "main/xgl_cd.h"
#include "main/xgl_dma.h"
#include "main/xgl_font.h"
#include "main/xgl_mc.h"
#include "main/xgl_menu.h"
#include "main/xgl_render.h"
#include "main/xgl_task.h"
#include "main/xgl_thread.h"
#include "ov02/title_game_init.h"
#include "main/game.h"
#include "x1_battle_pilot.h"
#include "x1_boot.h"
#include "x1_run_report.h"
#include "zohar/zgame.h"
#include "x1_original_defect.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zrt.h"

/* Overlay index of the boot logo / title screen (ov02). */
#define OVERLAY_TITLE 2

extern const char x1_soundRegist2Path[16];

extern void x1_BootDisplay(void);

extern void x1_xglCdLoadOverlay(int overlayId);

extern void x1_xglSoundLoadEffect(const char *bankName, void *buffer, int mode);
extern int x1_xglSoundLoadSwd(const char *swdName, void *buffer);
extern void x1_xglRenderDispOn(void);
extern void x1_LogoFirst(void);
extern int x1_Title(void);

extern void x1_xglSoundInitial(void);
extern void x1_xglPadInitial(void);
extern void x1_xglGeometryInit(void);

/* Sound bank names ControlEntry loads before the boot logo: REGIST for effects, REGIST2 for the SWD. */
char x1_soundEffectBankName[8] = "REGIST";

u8 *x1_WorkEnd = 0;

int x1_main_param_argc = 0;

char **x1_main_param_argv = 0;

/* The scope that owns the work area for the whole session. */
static ZmemScope *sWorkScope;
/* The end of the console's work area (0x00C00000), where its packet buffers began. */
static u8 *sWorkLimit;

size_t x1_work_area_used(void) {
    if (sWorkLimit == 0 || x1_WorkEnd == 0 || x1_WorkEnd < sWorkLimit - WORK_AREA_SIZE)
        return 0;
    return (size_t)(x1_WorkEnd - (sWorkLimit - WORK_AREA_SIZE));
}

/* Reports once when a program left WorkEnd past the end of the console's work area (see
 * WORK_AREA_OVERRUN_SIZE). */
static void workAreaCheck(void) {
    static int reported;

    if (!reported && sWorkLimit != 0 && x1_WorkEnd > sWorkLimit) {
        reported = 1;
        X1_ORIGINAL_LIMIT(B2, "WorkEnd passed the end of the work area of the console");
    }
}

/* The minigame entries (runtime.c declares them the same way). */
extern void x1_ACT_init(void);
extern void x1_RobotGameMain(void);
extern void x1_CardGameRoot(void);
extern void x1_TanakaTest(void);

/*
 * Loads the boot sound banks, waits for the transfer of their waves to sound memory to
 * finish, shows the boot logo, then repeatedly runs the ov02 title screen. While the title
 * returns a selection without a destination (nothing was started), it reloads ov02 and
 * calls the title again. Otherwise it loads the overlay of the selection and calls its
 * entry, and shows the title again when that returns. Never returns.
 *
 * The original title returned the entry address in the low 24 bits and the overlay index in
 * the top byte of one word. The selection is now a value of X1TitleSelection, and
 * x1_title_destination gives the overlay and the entry.
 *
 * When the program asked for a start scene (x1_boot.h), the logos and the first title screen
 * are passed over: the session is prepared the way the title's entries prepare it, with the
 * scene's event id, and Game starts in it.
 */
void x1_ControlEntry(void *argument) {
    int selection;
    const X1TitleDestination *destination;
    int startEvent, startEntrance;
    u16 newGameLeader;
    int minigame;

    (void)argument;
    x1_xglSleep();
    x1_xglSoundLoadEffect(x1_soundEffectBankName, x1_WorkEnd, 0);
    x1_xglSoundLoadSwd(x1_soundRegist2Path, x1_WorkEnd);
    x1_SsdAddWaveData(x1_WorkEnd, 0, 0);
    while (x1_SsdSpuDmaCompleted(0) != 0) {
    }
    x1_xglRenderDispOn();
    x1_xglCdLoadOverlay(OVERLAY_TITLE);
    if (x1_boot_take_start_scene(&startEvent, &startEntrance)) {
        /* What the title screen does for New Game, with the chosen scene, and the party of the
         * original's battle test paths (PartyDataInit2: Shion, chaos and KOS-MOS in the attack
         * slots), so that a scene that starts a battle has someone to fight with. The battle
         * test clears the leader, which the field needs (the footstep table is indexed by it):
         * the leader of New Game stays. Game passes the entrance to the jump through
         * GameLoopState.entrance. */
        x1_TitleGameInit();
        newGameLeader = x1_PartyDataGet()->leader_battle_id;
        x1_PartyDataInit2();
        x1_PartyDataGet()->leader_battle_id = newGameLeader;
        x1_GameLoopState.current_event_id = startEvent;
        x1_GameLoopState.entrance = (short)startEntrance;
        x1_GameLoopState.kindDetail = 0;
        destination = x1_title_destination(X1_TITLE_SELECT_GAME);
        x1_xglCdLoadOverlay(destination->overlay);
        destination->entry();
        x1_boot_note_session_end();
    } else if ((minigame = x1_boot_take_minigame()) != 0) {
        /* What Runtime.minigameExec does, on the state of New Game. There is no field yet, so
         * there is no field state to push (Game_Data_Push) and none to restore after. */
        x1_TitleGameInit();
        x1_ACT_init();
        switch (minigame) {
        case 12:
            x1_xglCdLoadOverlay(12);
            X1_OVERLAY_CALL(12, x1_RobotGameMain)();
            break;
        case 13:
            x1_xglCdLoadOverlay(10);
            X1_OVERLAY_CALL(10, x1_CardGameRoot)();
            break;
        case 14:
            x1_xglCdLoadOverlay(11);
            X1_OVERLAY_CALL(11, x1_TanakaTest)();
            break;
        }
        x1_boot_note_session_end();
    } else if (x1_boot_take_sound_probe()) {
        /* The port's sound probe (x1_boot.h): one sound alone, for the comparison of the mixer. */
        x1_sound_probe_run();
    } else {
        x1_LogoFirst();
    }

    for (;;) {
        x1_xglCdLoadOverlay(OVERLAY_TITLE);
        /* A test program asked for with the game argument test= takes the place of what the
         * title returns, once (x1_boot.h). */
        if (!x1_boot_take_test_selection(&selection))
            selection = x1_Title();
        destination = x1_title_destination(selection);
        if (destination == 0 || destination->entry == 0) {
            continue;
        }
        x1_xglCdLoadOverlay(destination->overlay);
        destination->entry();
        workAreaCheck();
        x1_boot_note_session_end();
    }
}

/*
 * Gives the work area its memory and initializes the sound, file, pad, memory-card, task,
 * DMA, geometry, packet, render, font, movie and menu subsystems, in this order.
 *
 * The original first restarted the second processor, loaded its device and sound driver
 * modules and installed the power-off callback. None of that exists here: the devices
 * belong to the base library, and the sound driver is part of the program. It then set
 * WorkEnd to the fixed address where the work area began. The area is now a block of the
 * game memory with the original's size, owned by a scope that lasts for the session.
 * Between the geometry and the renderer the original set up its two display list buffers
 * (xglPacketInit). The port draws into the frame of the render services instead
 * (x1_frame.h), which needs no set-up here.
 */
void x1_InitializeSystem(void) {
    if (sWorkScope == 0) {
        sWorkScope = zmem_scope_open(ZMEM_SESSION, "x1 work area");
        x1_WorkEnd = zmem_alloc(sWorkScope, WORK_AREA_SIZE + WORK_AREA_OVERRUN_SIZE, 64, "work area");
        if (x1_WorkEnd == 0) {
            zlog_write(zlog_channel("x1"), ZLOG_ERROR, "no memory for the work area of %d bytes",
                       WORK_AREA_SIZE + WORK_AREA_OVERRUN_SIZE);
        }
        sWorkLimit = x1_WorkEnd != 0 ? x1_WorkEnd + WORK_AREA_SIZE : 0;
    }
    x1_xglSoundInitial();
    x1_xglCdInitial();
    x1_xglPadInitial();
    x1_xglMcInitial();
    x1_xglTaskInitial(0, 0, 0);
    x1_xglDmaInitial();
    x1_xglGeometryInit();
    x1_xglRenderInit();
    x1_xglFontInitial();
    x1_xglMovieInit();
    x1_xglMenuInitial();
}

/*
 * Entry point: stores argc and argv, shows the boot display, initializes the
 * system and starts the thread library. Returns when the threads have stopped, which is
 * when the game was asked to exit: the original never returned from the thread rotation.
 */
int x1_main(int argc, char **argv) {
    x1_main_param_argc = argc;
    x1_main_param_argv = argv;
    x1_BootDisplay();
    x1_InitializeSystem();
    x1_xglThreadInitial();
    x1_xglThreadRotate();
    return 0;
}

const char x1_soundRegist2Path[16] = "sed\\REGIST2";

/* ---- The battle entry of the port (x1_boot.h) ---- */

extern void x1_battleProc(void);
extern int x1_battleRetCodeGet(void);
extern void x1_thinkNoSet(int no);
extern void x1_monsSetNoSet(int monsSetNo);
extern void x1_mapNoSet(int mapNo);
extern void x1_cfEncountSet(u8 cfEncount);
extern void x1_cfEventSet(u8 cfEvent);
extern void x1_plUnitTblSet(int index, int partyId, int attackPosition);
extern void x1_dataThinkLoad(int thinkNo);
extern void x1_thinkFileSet(const void *file, int size);
extern void x1_debugBattleSwitchSet(int plMuteki, int enMuteki, int plIchigeki);
extern void x1_debugItemSet(void);
extern void x1_debugEtherSet(void);
extern void x1_debugSkillSet(void);
extern int x1_debugEquSet(void);
extern int x1_calcLvSet(int cid, int level);
extern int x1_unitAgwsPilotGet(int agwsId);
extern void x1_CharactorAllRecovery(void);
extern void x1_AgwsAllRecovery(void);

/* The character of attack slot slot raised to level (level=N): a character id (1 to 11) is the
 * character itself, an A.G.W.S. is raised through its pilot. */
static void battleLevelSet(PartyDataPrefix *party, int slot, int level) {
    int chara = party->attack_slots[slot].party_id;

    if (chara >= 0x11)
        chara = X1_OVERLAY_CALL(1, x1_unitAgwsPilotGet)(chara);
    if (chara >= 1 && chara < 0xC)
        X1_OVERLAY_CALL(1, x1_calcLvSet)(chara, level);
}

/*
 * Starts the battle the program asked for (battle=THINK.SET), from the field, the way the
 * original's battle test starts one.
 *
 * The settings are what the battle configuration screen (debugBattleConfig) leaves when it
 * starts a battle: its rows set the think number, the monster set, the stage, cfEncount, cfEvent
 * and the attack slots of the party (configThink, configMonsSet, configMap, configCFEncount,
 * configCFEvent, configPlayer), and on its way out it loads the think file of the chosen number
 * (dataThinkLoad). The battle itself is the Run battle row of the field's debug menu
 * (GameDebugMenu): the light game state is saved, the mode is the battle mode while battleProc
 * runs, then the state is restored. The battle reads the whole think buffer, as the original
 * does after dataThinkLoad: the size of the field's own file, which MapReset noted, no longer
 * applies.
 */
int x1_ControlBattleRun(void) {
    X1BootBattle battle;
    PartyDataPrefix *party;
    int slot;

    if (!x1_boot_take_battle(&battle))
        return 0;
    X1_OVERLAY_CALL(1, x1_thinkNoSet)(battle.think);
    X1_OVERLAY_CALL(1, x1_monsSetNoSet)(battle.set);
    X1_OVERLAY_CALL(1, x1_mapNoSet)(battle.map);
    X1_OVERLAY_CALL(1, x1_cfEncountSet)((u8)battle.encount);
    X1_OVERLAY_CALL(1, x1_cfEventSet)((u8)battle.event);
    party = x1_PartyDataGet();
    for (slot = 0; slot < 3; slot++) {
        if (battle.party[slot] >= 0)
            X1_OVERLAY_CALL(1, x1_plUnitTblSet)(slot, battle.party[slot], party->attack_slots[slot].attack_position);
    }
    X1_OVERLAY_CALL(1, x1_debugBattleSwitchSet)(battle.switches[0], battle.switches[1], battle.switches[2]);
    if (battle.kit) {
        /* What the configuration screen gives on its way in. */
        X1_OVERLAY_CALL(1, x1_debugItemSet)();
        X1_OVERLAY_CALL(1, x1_debugEtherSet)();
        X1_OVERLAY_CALL(1, x1_debugSkillSet)();
        X1_OVERLAY_CALL(1, x1_debugEquSet)();
    }
    if (battle.level > 0) {
        /* The port's party level (level=N): the characters of the attack slots gain the levels
         * by the settlement screen's level-up, then recover as at a save point. */
        for (slot = 0; slot < 3; slot++)
            battleLevelSet(party, slot, battle.level);
        x1_CharactorAllRecovery();
        x1_AgwsAllRecovery();
    }
    x1_battle_pilot_enable(battle.pilot);
    X1_OVERLAY_CALL(1, x1_dataThinkLoad)(battle.think);
    X1_OVERLAY_CALL(1, x1_thinkFileSet)(0, 0);
    x1_run_report_battle_begin(battle.think, battle.set, battle.turns);
    x1_GameStateSave();
    x1_GameLoopState.kind = GAME_MODE_BATTLE;
    X1_OVERLAY_CALL(1, x1_battleProc)();
    x1_GameStateRestore();
    x1_battle_pilot_enable(0);
    x1_run_report_battle_end(X1_OVERLAY_CALL(1, x1_battleRetCodeGet)());
    if (battle.quit)
        zrt_coop_request_exit(Z_EXIT_QUIT);
    return 1;
}
