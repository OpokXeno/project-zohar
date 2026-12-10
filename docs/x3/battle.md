# Battle

Overlay 2 (`games/x3/src/ov02`) holds both of Episode III's combat systems: character battles on foot and E.S. battles in mechs. The field hands control to `x3_battleRequestRun` in `src/main/sb_vm.c` when an encounter starts, runs either the character battle scene or the E.S. battle engine according to `x3_gBattleRequest.battleFlags & 1`, runs the post-battle result screen, and returns to the field.

The battle logic lives in `games/x3/src/ov02`, while the shared battle HUD (`hudScene.c`, `hudSequence.c`, `hudPanels.c`, `esEnGauge.c`) and result screen (`battleResultScreen.c`) live in the main program alongside the SB script machine ([the script machine](script-machine.md)).

[← Back to Episode III](README.md)

## How a battle starts and ends

After the field suspends the place script and freezes field actors ([field](field.md#from-the-field-into-a-battle-and-back)), `x3_gameRunBattle` calls `x3_battleRequestRun` (`src/main/sb_vm.c`). It clears the frame, suspends culling, resets sound slot 1 and the battle map state, clears `x3_gSoftResetPressed`, and dispatches on bit 0 of `x3_gBattleRequest.battleFlags`:

- **Character battle (`battleFlags & 1 == 0`).** Runs `x3_battleSceneInit`, picks a formation (`x3_formationPickEntry`), notifies the port's battle tools (`x3_battle_tools_begin`), enters the scene loop (`x3_sceneStartSubsystem` -> `x3_battleSceneLoop`), notifies `x3_battle_tools_end`, and tears down with `x3_battleSceneTeardown`.
- **E.S. battle (`battleFlags & 1 != 0`).** Runs `x3_roboBattleStateReset`, `x3_roboBattleStartup`, `x3_roboBattleMainLoop`, and `x3_battleShutdown`.

When either battle ends, `x3_battleRequestRun` updates the battle counters, stops sound slot 1, clears `gRoboSceneHookTable[0]`, runs `x3_battleSpoilsSpinWait`, and — unless a soft reset occurred — displays the result screen (`x3_battleResultRunOnce` in `src/main/battleResultScreen.c`) before resuming culling.

Both battle modes share the static battle data file `bat\batdat.bin`, loaded into `x3_battleDataSectionTable` by `x3_battleDataSectionsLoad` (`ov02/battle_model_load.c`) and read through section accessors in `ov02/battle_data_records.c` (moddable as CSV tables, see [data tables](tables.md)). Both modes also execute their battle script from resident script buffer 1 (`x3_gSbBattleScriptArea`, 65,536 bytes). E.S. battles additionally read flight and attack motion tracks from `bat\robo_mvs.bin`, preloaded into `x3_sbBaseBlockStorage` by `x3_battleSendCommandAndWait` (`ov02/battle_state.c`).

## Character battles

### The step chain

Character battle setup, combat execution, and teardown run on a two-slot `SaveStack` callback table (`ov02/battleStepStack.c`, `ov02/battle_slot.c`). Each step sets its successor with `x3_battleStackSetSuccessorStep` or pushes a wait step with `x3_battleStackPush`. The chain in `src/ov02/scene_load.c` runs in order:

1. `x3_battleStepSceneScript` resets sound slots, initializes face cut-ins (`x3_faceCutInsDraw` installed in `gRoboSceneHookTable[0]`), links imports on resident buffer 1, and starts the battle script image.
2. `x3_battleStepBuildFormation` creates and binds the battle map record (`x3_battleMapModelBind`) and builds the party and enemy formation records (`x3_formationBuild`).
3. `x3_battleStepPlaceUnits` spawns up to three party units and up to five enemies, positions and faces each unit, binds its models, posts event `3` to the script's `mainLoop` thread, and recomputes both sides' Boost gauge maxima.
4. `x3_battleStepShowUnits` displays any start-mode banner (head start, party first strike, or enemy ambush), unhides the map and unit actors, and finishes the opening camera shot.
5. `x3_battleStepAwaitSounds` and `x3_battleStepAwaitReadyThreshold` load battle sound slots, play an opening voice line, and wait for the shatter transition and `0x2D` scene frames.
6. `x3_battleStepFirstTurn` awards starting Boost bonuses, shows the start-bonus banner, initializes the turn order (`x3_battleTurnOrderInit`), and resets the virtual pad.
7. `x3_battleStepAwaitContextUpdate` ticks `x3_advanceUpdate` every frame for the duration of the fight until combat concludes.
8. `x3_battleStepAwaitUnitsIdle`, `x3_battleStepCheckUnitsReady` (or `x3_battleStepStartFrameWait` plus a global fade when `battleFlags & 4` is set), and `x3_battleStepRelease` wait for active unit commands and sound to finish, record the final `resumeAction`, clear the battle HUD callback, and set `battleSceneDone = 1`.

### The scene loop

`x3_battleSceneLoop` (`src/ov02/battleMapRecord.c`) runs once per 30 Hz logic frame until soft reset or `x3_battleSceneIsDone()`:

1. Tests soft reset (`x3_battleSoftResetPressed`: START with `PAD_SOFT_RESET_HELD` on pad 0).
2. Enables field packet mode, sets PXY flag 8, and applies the battle map colour scale (`x3_battleMapColorApply`).
3. Runs the battle script threads (`x3_sbRunThreads`).
4. Runs all battle slot, task, and unit updates (`x3_battleRunUpdateAll`) and unpauses filter slots.
5. Steps actors (`x3_XenoActorDoit`), visual effects (`x3_sefFrameUpdate`), and the battle camera (`x3_battleCameraUpdate`).
6. Draws actors (`x3_XenoActorDisp`) and updates the character battle HUD (`x3_sceneFrameUpdate`).
7. Runs the port's battle tools hook (`x3_battle_tools_frame`), checks `x3_battleSceneIsDone()`, increments `gBattleSceneFrameCount`, and sleeps (`x3_xglSleep`).

When the loop finishes, `x3_battleSceneTeardown` releases battle effects and script threads, frees every unit and map record, clears the task and slot tables, unhooks the HUD, copies stats back to persistent records (`x3_calcPara2Org`), and saves the party's Boost gauge (`x3_boostGaugeSave`).

### Units, turn order, Break, and Boost

Active units live in `unitTbl[8]` (`src/ov02/unit_tbl.c`): slots `0` to `2` hold the three party members and slots `3` to `7` hold up to five enemies. Each `BattleUnit` holds its slot flags, update and draw callbacks, `targetingFlags` (`BATTLE_UNIT_COMMAND_ACTIVE`, `BATTLE_UNIT_HIDDEN`, `BATTLE_UNIT_UNTARGETABLE`), a 32-entry FIFO `CommandQueue` of `BattleUnitCommand` entries, its `BattleStats *stats`, its main `motionActor`, up to four weapon/child actors, short-step vectors, and any active fade task.

Turn order (`src/ov02/battle_turn_order.c`) tracks up to 32 entries in `x3_gBattleUnitTable` alongside a 2×2 Boost grid (`x3_gBoostCells`). Each unit's wait count (`x3_calcWct`) is computed from `(100 - speed) * waitWeight + rnd(8) + 1`, modified by haste and slow statuses.

Combat formulas live in `src/ov02/calc_hit.c` and `src/ov02/battle_scene.c`:

- **Break gauge.** `x3_calcBreak` accumulates Break damage up to `maxBreak`. Reaching `maxBreak` inflicts the Broken status (row 0, bit 1), causing the unit to lose its turn (`x3_unitIsBroken`).
- **Evasion, chains, and counters.** `x3_combatSessionTargetEvades`, `x3_combatSessionCanChain`, and `x3_combatSessionCanCounter` resolve reactions using pool bonuses, facing flags, Break status, and command flags.
- **EP cost, status, and kills.** `x3_entryCostGet` applies EP-halving and 1-EP pool bonuses, `x3_calcStatAtk` rolls status infliction against immunity and half-resistance masks, and `x3_unitKillCountAdd` tracks kills (0–999) for special attack levels.
- **Boost gauges (`ov02/boost_gauge.c`).** Two gauges (`x3_gBoostGaugeTable[2]`, party and enemy) start with a base maximum of 3 stocks (expandable up to 9 via pool bonuses), gaining one stock per 100 progress points. The party's stock and progress persist from one battle to the next.

### Menus, targeting, and think

On a party unit's turn, the player navigates Attack, Arts/Tech, Ether, Special Attack, Items, Guard, Change, and Escape through the virtual pad (`data_vpad.c`), command builders (`battle_menu.c`, `battle_action_pick.c`), cursor memory (`cursor_memory.c`), and target selection (`battle_target.c`, `battle_target_pick.c`).

Enemy turns run through `x3_unitThinkEnemy` (`ov02/battle_think.c`) and the battle script. Units with targeting flag `4` send combat events to the script's `think` thread via `x3_unitScriptEventSend` (passing command record pointers as `x3_sb_ref` numbers), while `x3_sbThreadPostValue` posts battle milestones to `mainLoop`. Battle scripts read and alter unit parameters, spawn units, trigger cut-ins, and queue actions through the `bat` native owner (`ov02/formation_records.c`, `ov02/batNatives*.c`).

## E.S. battles

When `x3_gBattleRequest.battleFlags & 1` is set, overlay 2 runs its dedicated E.S. battle engine (`robo.c`, `robo_battle.c`, `robo_menu.c`, `robo_state.c`, `robo_order.c`, `robo_attackseq.c`, `robo_think.c`, `robo_script.c`, `movescript.c`, `robo_map.c`).

### State and startup

All E.S. battle state resides in `x3_gRoboBattleTable` (`RoboBattleTable` in `include/ov02/robo_battle_table.h`, `0x2860` bytes). It holds 13 `BattleActor` slots (`ROBO_BATTLE_UNIT_COUNT = 13`): four player slots (`0`–`3`, with up to three deployed at once) and nine enemy slots (`4`–`12`, with up to five deployed at once), a dead list (`deadList`) used by `x3_roboBattleReserveReplace` to bring in reserve units and swap roster entries, and `RoboBattleState` for the arena map and air-field mode.

`x3_roboBattleStartup` (`ov02/robo_battle.c`) initializes the battle map and `BattleActor` records from `x3_roboEnemyListBuild` and the party roster, attaches a `BattleUnitSide` and `BattleStats` to each active unit, loads models and weapons, marks the roster cursor unit as leader, links and starts the battle script in buffer 1 via `x3_roboScriptStart`, posts event `3` to `mainLoop`, configures ground shadows on non-air arenas, and hooks `x3_roboSceneHookCall` for face cut-ins.

### Main loop, move scripts, and E.S. menus

`x3_roboBattleMainLoop` calls `x3_roboBattleStart` to set up the turn order (`x3_roboOrderStart`) and arena layout (`x3_roboPosLayoutBattle`), then runs each frame until `resumeRequested` is set:

1. Starts opening battle audio and enables soft reset (`softResetAllowed`) once ready.
2. Updates face cut-ins, applies per-unit entry flags, and runs each `BattleActor`'s update callback.
3. Advances the E.S. battle flow (`x3_roboBattleFlowStep`), attack sequences (`x3_roboAttackSeqUpdate`), unit steering (`x3_roboActorSteerTowardTarget`), and arena map transform.
4. Steps actors (`x3_XenoActorDoit`), effects (`x3_sefFrameUpdate`), and battle camera shots (`x3_battleCameraShotUpdate`).
5. Enables E.S. lighting (`x3_pxyEnableFlag80000`, `x3_pxyLoadCurrentLight`), draws actors (`x3_XenoActorDisp`), and sleeps (`x3_xglSleep`).
6. Tests the soft reset combo (`L1 + R1 + SELECT + START` when `softResetAllowed` is set).

During attacks and flight, `src/ov02/movescript.c` interprets move scripts from `bat\robo_mvs.bin` (categories such as `CATE_BLOW_PARALLEL`, `CATE_SHOT_UP`, `CATE_SPECIAL0`, height bands `GROUND`, `AIR`, `HIGHEST`, and directional motions) to move E.S. units through 3D space.

The E.S. command interface (`src/ov02/robo_menu.c`) is driven by `BattleSourceTable` (open, per-frame, and pad callbacks), an `EsGaugeRequest` that feeds the main program's E.S. EN gauge (`src/main/esEnGauge.c`), and a 64-entry `BattleTextRecordTable` for weapons, skills, and Anima abilities. Scripted E.S. events and AI communicate with buffer 1's `mainLoop` and `think` threads through the `robo` native owner (`ov02/robo_think.c`, `ov02/robo_unit_natives.c`). `x3_battleShutdown` (`ov02/battle_state.c`) releases script threads, removes all 13 actors, destroys the arena map, and clears the HUD callback.

## The battle interface and wide-picture anchoring

Both battle HUDs live in the main program and draw through `x3_gRenderStateBlock.finalPacketCallbacks[X3_RENDER_HOOK_GAME_LOOP]`, while overlay 2 keeps a 32-record `battleTaskTable` (`ov02/battle_task.c`) for fades, screen flashes, fills, and message tasks.

- **Character battle HUD (`src/main/hudScene.c`, `src/main/hudPanels.c`).** Installed by `x3_sceneSystemsInit` (`x3_sceneDrawLayers`). Manages three party `SlotRecord` panels, the target panel, turn-order wave strip, Boost gauge, Break glow, command list, hit readout, action banner, damage numbers, unit markers, analysis panel, key guide, and battle messages.
- **E.S. battle HUD (`src/main/hudSequence.c`, `src/main/esEnGauge.c`).** Installed by `x3_sceneEnter` (`x3_sceneDispatchFrame`). Replaces the Boost gauge with the E.S. EN gauge and counter box, and adds the E.S. caption box alongside the shared party panels, target panel, command list, damage numbers, and analysis panel.

On displays wider than 4:3, both HUDs set `x3_frame_anchor_set` per element so edge widgets stay pinned to the outer edges while world-space and central overlays stay aligned:

| Region | Character battle (`hudScene.c`) | E.S. battle (`hudSequence.c`) |
| --- | --- | --- |
| Left edge (`ZR_ANCHOR_LEFT`) | Turn-order wave plane, command list, command sheet frame, hit readout | Turn-order group, E.S. EN gauge, command list, hit readout, caption box |
| Right edge (`ZR_ANCHOR_RIGHT`) | Boost gauge, party slot panels, Boost prompt, Break glow | Counter box, party slot panels |
| Centred (`ZR_ANCHOR_CENTRE`) | Target reticles, target panel, action banner, damage numbers, key guide, unit markers, analysis panel, battle messages, pointer ring | Target reticles, target panel, action banner, key guide, damage numbers, unit markers, analysis panel, battle messages, pointer ring |

The post-battle result screen (`src/main/battleResultScreen.c`) runs in the main program from `BattleResultBlock`, awarding experience, skill points, money, and up to ten dropped items across active and reserve roster entries, anchoring its right-hand summary elements with `ZR_ANCHOR_RIGHT`.

## Effects

Battle visual effects are spawned by `src/ov02/battle_sef.c` through the shared SEF engine (`src/main/seft.c`, `port/x3_effect.c`). `x3_combatSessionSpawnSef` packs a command's effect category and event id into `(category << 12) | eventId` and attaches the `SefSpawnRequest` to the attacker and each target actor, passing element attributes and weapon child actors. Status ailments map to status effect bits in `battle_sef.c` and `robo.c`.

## What the module adds

- **Command-line battles and tester switches (`port/x3_battle_tools.c`).** `battle=N` triggers enemy formation `N` (`1` to `400`) the first time the field grants player control (places without a preloaded battle map are rejected so the game does not hang waiting for a missing battle script). Companion keys — usable inside `battle=N,...` or standalone — include `pilot=1` (`port/x3_battle_pilot.c` plays party turns through pad inputs), `turns=N`, `invincible=party|enemy|both|off`, `ichigeki=1`, `defeat=1`, `stock=1`, and `quit=1`. `effect=LIST` (`port/x3_effect_probe.c`) plays battle effects sequentially with per-effect logging on `x3.effect_probe`.
- **Battle report (`port/x3_battle_report.c`).** When `--report` is active, records every battle's turns, commands, hits, HP changes, effects, level gains, and final outcome into the report ([problems and reports](../base/problems-and-reports.md)).
- **Stall detector.** `x3.battle.stall` (`port/x3_detectors.c`) flags a battle that stops progressing: an enemy turn that has gone on for a minute of game time. The battle tools tell its hooks where a turn begins (`x3_advanceNextUnit`) and ends (`x3_contextFinishAdvance`, after the turn's commands have run), and where the battle ends.

### Battle speed

The module registers `x3_debug_in_battle` (`port/x3_debug_panels.c`) as the `in_battle` hook of `x3_game_module` (`port/x3_module.c`). It returns true throughout combat and its field transition steps so the program's battle speed multiplier applies automatically ([settings](../base/settings.md), [game module](../base/game-module.md)).

## Where the code is

| Path | What it holds |
| --- | --- |
| `src/main/sb_vm.c` | `x3_battleRequestRun` dispatch between character and E.S. battles |
| `src/ov02/scene_load.c`, `battleMapRecord.c`, `battleStepStack.c` | Character battle step chain and scene loop |
| `src/ov02/unit_tbl.c`, `battle_turn_order.c`, `calc_hit.c`, `boost_gauge.c` | Units, turn order, damage, Break gauge, reactions, and Boost gauges |
| `src/ov02/battle_menu.c`, `battle_target.c`, `battle_think.c`, `battle_scene.c` | Menus, targeting, AI/script think, and status application |
| `src/ov02/robo.c`, `robo_battle.c`, `robo_menu.c`, `robo_state.c`, `movescript.c` | E.S. battle actors, main loop, menus, state, and move scripts |
| `src/ov02/battle_sef.c`, `battle_task.c`, `battle_data_records.c` | Battle effects, task slots, and `batdat.bin` record accessors |
| `src/main/hudScene.c`, `hudSequence.c`, `hudPanels.c`, `battleResultScreen.c` | Character and E.S. battle HUDs and the result screen |
| `port/x3_battle_tools.c`, `x3_battle_pilot.c`, `x3_battle_report.c` | Battle CLI arguments, automated pilot, and battle reporting |

## How it is checked

Automated runs launch a battle directly with `battle=N,pilot=1,quit=1` and `--report`, verifying formation setup, turn execution, combat outcomes, and clean return to the field without triggering `x3.battle.stall`. The `x3.battle.stall` detector is also exercised by unit tests in `tests/test_x3_detectors.c`.
