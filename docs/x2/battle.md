# Battle

A battle in Episode II is a program of its own inside the play session: overlay 1 holds its loop, its units, its commands, its interface and its effects. The field starts it when an encounter begins and takes control back when it ends. This page follows a battle from its start to its end, explains how a unit's turn runs, and says what the module adds around it.

The battle code is game code of Episode II in `games/x2/src/ov01`. Its interface to the rest of the game is a few functions of the main program and the script machine, which also lives in overlay 1 ([the script machine](script-machine.md)).

[← Back to the index](README.md)

## How a battle starts

The field decides that a battle starts by setting `encounterReaction` of the game work, with `encounterRecord`, `encounterTarget` and `encounterFlags` that name the enemy group and how it was met. The field loop saves its state and calls `x2_ov01SceneEnter` ([field](field.md#from-the-field-into-a-battle-and-back)). That function turns culling off, initialises the scene and starts the step chain. The scene loop, `x2_ov01SceneLoop`, then runs until the scene is done.

### The step chain

The battle loads its data and creates its units through a chain of steps. Each step sets its successor with `x2_ov01StepSetNext`, so one step can run for several frames, and a wait step pushes a step that waits for the loads. The context that holds the successor is a save stack (`SaveStack`) that the chain creates when it starts. The chain is, in order:

1. `x2_ov01StepSceneScript` initialises the runtime, links the battle's script image with its library and starts it.
2. `x2_ov01StepLoadBattleFiles` turns the effect drawing on, loads the face motion file, the stat texture and the battle's sound effects bank, and opens the disc arena.
3. The next steps start a block load, wait for it, open the handles and bind and show the objects.
4. The party steps load the id of each party member, spawn the member, load its files and wait for the load.
5. The enemy steps do the same for each enemy of the group.
6. `x2_ov01StepBattle` runs the battle. At its end the finish steps fade out, wait for the objects to be idle and release the scene (`scene_finish.c`).

The battle's file names are strings of `data_file_load.c`: `yamamoto\batdat.us` (the battle data table), `yamamoto\stat\stat.xtx` (the battle interface's texture), `motion\face_all.fap`, the sound bank `bts_se` and the think files `yamamoto\think\think`. They are read through the file layer like every other file ([files and resources](files-and-resources.md)).

At the start of a battle, `x2_battleStartBonusApply` reads the bonus bits of the `cfEvent` value. A boost bonus adds one to three stocks to the boost gauge of the party's side. A party bonus raises the party's units: units with a key from 11 to 15 gain 100 or 200 of their current value and the others gain one to three levels. A bonus effect starts and every unit's wait counter is cleared.

## The scene loop

One frame of `x2_ov01SceneLoop` runs, in order:

1. The soft reset test: START pressed while L1, L2, R1, R2 and SELECT are held on pad 0 sets the soft reset bit of the control word and leaves the loop.
2. The script machine (`x2_sbRunAll`).
3. The update of every object of the battle (`x2_ov01UpdateAll`), the camera's view, the advance of the wind animations, the actors and the effects.
4. The text and the message windows.
5. The done test. The scene ends when the last step has set `ov01SceneDone`.
6. The snapshot check and the sleep of the frame.

At a frame rate above the game's, the scene loop advances by the pieces of the step service, as the field's loop does: the steps above run once per logic frame, on the piece that starts one, and a frame that holds no start of a logic frame draws the battle again (the draw run): the camera and the actors at the part of the logic frame that the picture shows, on their way from the logic frame before, the effect lines and particles and the screen filters on their way from the logic frame before, and the effect objects of `x2_MSeObjProc` in the logic frame's state, drawn with the picture's camera. Their step and their advance run once per logic frame. The interface's objects (its panels, gauges, stock icons, arrow and popping numbers) update once per logic frame and are drawn by every picture on their way from the logic frame before, the message windows open, close, scroll and slide in the same way, and the numbers, the pips, the blinks and the text that appears letter by letter change with the logic frame, as the original changes them by whole steps ([the logic frame](start-up-and-code-overlays.md#the-logic-frame)). While the encounter's break effect plays, the frames are whole logic frames ([the logic frame](start-up-and-code-overlays.md#the-logic-frame)). The opening of a battle draws over the field's last picture: when a cut scene's end leads into the battle, that picture shows the cut scene's whole last logic frame at every frame rate (`x2_xglSleepFinish`).

When the scene ends, `x2_ov01SceneEnd` releases it: the culling returns, the key buffer is cleared, the script threads of the battle's image are released, the actors are released, the party's snapshot is built and every table is cleared.

## Units and turns

A unit is a `BattleUnit` in the table `x2_unitTbl` (`unit_cmd.c`). It has eight slots: the party takes the first three and the enemies the following ones. A unit's stats are kept in a `StatBlock`, and the party's persistent values are the battle slot table, which the save image stores (a table of 16 blocks, [the save block](save-block.md)). A battle slot key below 16 names a party slot, and larger keys take entries of two pools.

The calculation code (`calc.c`) works on units: the totals that equipment and level give (`x2_calcTotalParaMenu`), the checks that a unit is in the battle and the entries of the two pools. The scripts read and write unit parameters through the `bat` calls, for example `unitParaGet`, `unitParaSet`, `atkTbl` and `tecParaGet`.

### Commands

A unit's action is a command in the command list (`cmd_exec.c`), a fifo ring of 32 entries, each with the unit and the command body. The battle also keeps a stock of actions and draws an icon for the current step (`act_step_icon.c`).

### Choosing and targeting

For a party unit the player chooses through the menus of the battle interface (`choice_menu.c`, `menu.c`): the item menu and the technique menu. Targets are chosen with `tgt_select.c`, whose candidates are units with a flag word: one bit marks a unit taken as a candidate, another the highlight, and a third the confirmed choice. An enemy acts through think data.

### The think machine

An enemy's behaviour is think data. The battle's script image and the library behind it are loaded from the think files, and the script machine runs them (`think_dispatch.c`, `data_file_load.c`). The calls `thinkSet`, `thinkSet2` and `thinkSetEnd` start and end a think for a unit. `monsTblSet` picks an enemy group out of a list of candidates by a choice number, `posDataSet` places units, and `unitCreate`, `unitLoad` and `unitBind` create units from script data.

## The battle interface

The interface is made of objects with an update and a draw function:

- **Tasks.** Overlay 1 keeps a table of 32 task records (`ov01_task.c`) for the fades, the screen flash and fill, and the message object. Each task has an update and a draw function and flags that skip either.
- **Object slots.** A table of 64 slots (`obj_slot.c`) holds the interface's moving objects. A mover advances toward a target on all three axes until all have arrived. Each object names the values its draw reads that move, so that a picture between two logic frames shows them on their way.
- **Panels.** The unit panels, the combination panels and the weapon and special panels (`menu_panel.c`, `menu_unit_panel.c`, `menu_wep_sp_panel.c`, `menu_combo_panel.c`) slide in and out. A panel row is a slot at a fixed step of 20 units from a base of 100.
- **On a wider picture.** The party panels, the command icons, the panels that slide in from the left and the attack's name keep to the left edge. The target's panel, the boost gauges, the stock and the step icon keep to the right edge as one group with the event slot. The tutorial arrow goes with the side it points at. Windows and choice menus stay in the middle; a box placed by a script goes by the half of the picture it lies in. The FRONT marks and the numbers follow their units.
- **Pictures by palette.** The interface's pictures come from the stat texture, read as windows with a palette. The converter lists those windows ([disc conversion](conversion.md#texture-windows)).

The result screen is part of the main program (`battle_result.c`). It runs in the 60 Hz mode, each of its frames one field of the clock at every frame rate ([the frame](start-up-and-code-overlays.md#the-frame)): a count-up of 180 frames, the tally, the summary and the list of entries. The clear time is shown in minutes, seconds and frames of 30 a second, up to 99:59:59.

## Effects

Effect objects (`m_ef*.c`) draw the battle's visual effects: sprays, spirals, waves, thunder, trails, paths and sways. An effect is an object with its own update and draw. The original wrote the records of its drawing into a work area and sent it as one transfer. In the module, each effect file draws its primitives into the frame being built as it puts them (`m_gs.c`, `gr_gp_init.c`), so the packet only carries the frame, the state and a count. The effect library of the main program (`sef.c`) loads effect files and starts effects, and the `createEffect` and `loadEffect` calls of scripts reach it.

## What the module adds

- **Drawing calls instead of packets.** As above: the battle draws through the 2D interface of the render services.
- **The start from the command line.** The game argument `battle=SET` starts a battle with an enemy group the first time the field gives control, as an encounter without a map enemy starts: it sets `encounterRecord` to -1, a bit of the scene flags, `encounterTarget` to the group and `encounterReaction` to 0. It is decided on the state that a logic frame left and begins between two logic frames, so that it starts on the same logic frame at every frame rate ([the logic frame](start-up-and-code-overlays.md#the-logic-frame)). `quit=1` ends the program when the battle is over. A place without a battle script is refused with a warning, because the original waits for ever on one ([automated runs](automated-runs.md)).
- **The developers' battle menu.** The test program of overlay 1 (`YamamotoTest`) runs a battle config menu with the think, the monster set, the party rows, the invincible and one-hit rows, learn all, the cut scene flag, fusion and member ([debug tools](debug-tools.md#the-developers-test-programs)).
- **A detector for a battle that stops.** An enemy's turn began and a minute of game time passed without a turn beginning or ending: the detector `x2.battle.stall` reports it ([debug tools](debug-tools.md#detectors)).

### Battle speed

The program's battle speed (`speed.battle`, see [Running the program](../guide/running.md#fast-forward-and-battle-speed)) applies by itself from the start of a battle to its end, the result screens included. The module tells the program through the descriptor's `in_battle` hook (`x2_debug_in_battle`), which is true while the battle scene runs. The player's fast forward works in a battle too, and the faster of the two counts.

## Where the code is

| Path | What it holds |
| --- | --- |
| `src/ov01/scene.c`, `scene_load.c`, `scene_finish.c` | The scene loop and the step chain |
| `src/ov01/unit_cmd.c`, `unit_tbl.c`, `calc.c`, `cmd_exec.c` | Units, formulas and commands |
| `src/ov01/think_dispatch.c`, `sb_natives_unit.c` | Think data and the battle's engine calls |
| `src/ov01/menu*.c`, `choice_menu.c`, `tgt_select.c` | The battle interface |
| `src/ov01/m_ef*.c`, `m_gs.c`, `gr_gp_init.c` | Effects and their drawing |
| `src/main/battle_result.c` | The result screen |
| `port/x2_boot.c` | The battle argument |

## How it is checked

The detector for a battle that does not go on is tested with synthetic observations. An automated run can start a battle with `battle=` and end the program when it is over ([automated runs](automated-runs.md)).
