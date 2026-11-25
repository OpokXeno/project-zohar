# Field and maps

The field is the part of Episode I where the player walks through places, talks to people, opens item boxes, climbs ladders, rides elevators and runs into enemies. A place is a map: a model of the scenery, a collision and layout file that says where one can walk and where things happen, and a script that brings the place to life. Everything that happens while a map is on screen runs inside one loop, `x1_Game` in `games/x1/src/main/game.c`. Free walking, scripted events, the pause screen, the developers' debug menus and the battles that enemies start are all modes of that loop.

The field code of Episode I lives in `games/x1/src/main` and is compiled for the PC like the rest of the game module. It still thinks in the console's terms: a picture of 512 x 448 pixels, a drawing space with fixed-point coordinates, files that it reads as they are on the disc. The code under `games/x1/port` supplies what that code expected from the console (a screen to draw into, memory, a way to reach the battle code) and adds the tools that let a person look inside a running map.

[← Back to the index](README.md)

## The field loop

`x1_Game` is entered when a play session starts, from New Game, from a loaded save or from a scene the program was told to start in (see [start-up, the frame and code overlays](start-up-and-code-overlays.md)). It sets up every system the field needs: the field enemies, the map objects, the studio cameras and lights, the sound banks of the field, the resource table, the message windows, the map, the map units, the script machine, the 64 actors and the radar. It creates the player in actor slot 0 and then enters the current scene through the common part of the script jumps (`x1_Java_xeno_util_Runtime_jump_sub` in `runtime.c`), the same path a script takes to change scenes. A loaded game first restores the saved position and camera.

The state of the session is one record, `GameLoopState` (`games/x1/include/main/game_loop_state.h`, the variable `x1_GameLoopState`). It holds the current mode, the game flags (`GAME_FLAG_*` in `include/main/game.h`), the current scene id, the map and its entrance, the camera mode, the fades, the encounter record that carries a battle request, and a set of draw callbacks that a scene can install in place of the default passes. Every file of the field reads it through that one definition.

Each pass of the loop is one logic frame (one step of the game, about 30 per second as on the console, see [start-up, the frame and code overlays](start-up-and-code-overlays.md)). The frame runs in this order:

1. Bookkeeping: the frame hook, the pause signal to the model library, the scene change timer and a countdown that locks input for a few frames after a mode change.
2. The handler of the current mode.
3. The task scheduler of the session (`x1_xglTaskExecute`), which runs small cooperative tasks: fades, item windows, door openings, script observers.
4. `x1_GameDrawSync`, which moves the studio cameras and draws the picture in passes, then waits for the next frame.

The modes are values of `GameLoopState.kind`:

| Mode | Handler | What it does |
| --- | --- | --- |
| `GAME_MODE_CF_MAIN` | `x1_GameModeCfMain` | Free control: the player walks, talks and touches things |
| `GAME_MODE_CF_EVENT` | `GameModeCfEvent` | A script holds control: windows, scripts, time charts, cameras, actors and units run, the pad does not move the player |
| `GAME_MODE_PAUSE` | `GameModePause` | The pause screen |
| `GAME_MODE_DEBUG_MENU`, `GAME_MODE_EVT_DEBUG`, `GAME_MODE_EVT_TOOLS` | various | The developers' debug menu and event tools, reachable only when the debug tools are switched on |
| `GAME_MODE_BATTLE` | none | Set while the battle code runs, see below |

The free control handler is where most of the game's rules meet. It first gives START (pause) and TRIANGLE (main menu, see [menus](menus.md)) their chance, but only when no talk, window, script or scene change blocks them. Then it starts a battle if one is pending, moves the player from the stick, checks talk points, floor scripts and the actors the player touches, checks the save, shop, event and return symbols under the player, and finally updates the windows, the script threads, the time charts, the cameras, the actors and the map units, and draws the radar. A scene is entirely driven by what its script does in reaction to these checks (see [the script machine](script-machine.md)).

`x1_GameDrawSync` draws the frame as a fixed sequence of passes. Each of the clear, map, actor, shadow and unit passes can be replaced by a callback of `GameLoopState`:

```mermaid
flowchart LR
    A[clear] --> B[windows] --> C[map] --> D[actors] --> E[shadows] --> F[map units] --> G[effects] --> H[scene movie] --> I[voice stream] --> J[debug name tags]
```

The loop ends when the quit or exit flag is set, for example by a lost battle or by a pad combination of the developers. A lost battle also sets the game over flag, and `x1_GameOver` runs after the session is torn down.

## What a map is made of

A scene is named by an id: field places are `cfNNNN`, cutscenes `evNNNN` (their ids carry the event base `0x10000000`). When a scene starts, its scene resource script is read: a short text file named after the scene, with one command per line. The commands load the map (`loadmap`), actors and their motions (`loadact`, `loadmot`, `loadene`), textures, sound banks (`loadse`, `loadsmd`), effect files (`loadeffect`), small movies (`loadmovie`), faces, and the scene's script (`script`). They are interpreted by `src/main/res_get_path.c`, and the resource system they load into is described in [files and resources](files-and-resources.md).

A map id is a group number times 100 plus an index. The name table in `src/main/maptbl.c` gives each id its file name. Loading a map brings four files into one block of game memory, described by `SubMapLoadState`:

| File | What it holds |
| --- | --- |
| Model (`.lex`) | The scenery, drawn by the model library, with breakable and movable parts |
| Texture set (`.xtx`) | The pictures of the model |
| Collision and layout file (`.id`) | Walkable floors, walls, camera zones and points of interest, described below |
| Think file | The behaviour programs of the battles fought on this map (see [battle](battle.md)) |

`x1_MapReset` in `src/main/map_1.c` installs a loaded map: it hands the `.id` file to the collision code (`x1_UnduInit`), the model to the culling code, and the think file to the battle code. `x1_MapChangeResource` then places the player on the locator of the entrance it was given. A map change fades from the last picture of the old map to the new one.

### The collision and layout file

The `.id` file is the map's logic. It holds groups of triangle meshes and groups of locators (a locator is a point with a facing angle). All of it is read where it lies, as on the disc: references inside the file are byte offsets from its start, and `src/main/Undulate.c` adds the file's address each time it follows one. `include/main/Undulate.h` and the local header `src/main/Undulate.h` describe the layout.

The same file serves several purposes, distinguished by which mesh or locator group a query asks for (`x1_UnduDataGetHeader`):

- **Walk floors.** Triangle meshes with a neighbour per edge and an attribute word per triangle. A floor query (`x1_UnduCheck`) starts from the triangle of the last result and walks to neighbours, so a moving character is tracked cheaply from frame to frame. A move stops at an open edge or at an edge whose neighbour carries a wall attribute, and it can block, slide along the wall or clip the move, as the query asks. The same queries give the floor height for characters, enemies and the camera.
- **Floor scripts.** Some floor triangles carry a script number in their attribute. While the player stands on one, the loop calls the stage script's `entered` method with that number (`checkAttr` and `x1_SCRIPT_execEntered`). This is how stepping into a doorway or onto a lift starts something.
- **Camera zones.** A separate mesh lies under the walk floors. The triangle under the player selects one of 33 field camera definitions (`x1_CfCameraDefine` in `maptbl.c`). The map's script fills those definitions with the `Camera.setCF*` natives: a following camera with its distance, pitch and interpolation, or a fixed pedestal camera.
- **Entrances.** One locator group gives the position and facing for each entrance number. A script that moves the player to another map names the entrance.
- **Event triggers.** Pairs of locators mark lines, circles and squares. The angle of the first locator selects the shape and whether the trigger needs a button press or fires on touch. `x1_Check_Locater` in `src/main/call_java_method.c` tests the player against every pair and calls the script method `KickEvent` with the pair number as the event id. A line is tested against the way from `previous_position` to the player. With the player stepping on every piece of a frame that way starts where the last test found the player, so a line crossed between two logic frames counts, and it starts anew where something else has put the player (`PlayerStepFrom` in `src/main/look_at_player.c`).

The `.id` file therefore carries no code: it only says where things are, and the scene's script, which receives the event id or floor number, decides what happens there.

## Things on a map

### Actors

The 64 actors (`x1_actor`, `ACTOR_COUNT` in `include/main/act_1.h`) are everything that has a skeleton and moves: the player, party members, people, enemies, faces and props. An entry is free while its `inUseId` is 0. `act_2.c` loads an actor's model, textures, skeleton and motion pack and draws it through the model library. Each actor has an update hook chosen by what it is: the player's hook reads the stick, a person (NPC, a non-player character) follows its own idle motion, a scripted actor plays a sequence of motions, turns and moves that its script queued through the `Chr` natives of `chr.c`. `near_dir.c` steps those sequences.

Animation is layered. `anm.c` keeps the motion clock, `fcv2.c` evaluates the curves of a motion, `jnt.c` builds the joint matrices of the skeleton. `exm_1.c` simulates hair, cloth and skirts as chains of points against collision shapes, and `exm_2.c` holds wind and shaking. Event scenes play time charts (`tch.c`, `play.c`, `playcontrol.c`), which are timelines of camera and actor keys that a script starts and waits on.

The shadow pass (`act_3.c`) draws one of four shadow kinds per actor. Kinds 3 and 4 are shadow volumes, which darken whatever part of the scene lies inside them.

### Map units and map objects

A map unit is a part of the scene that is not an actor: a door, a box, a lift, a monitor screen, a movable part of the map model. There are 64 unit records (`MAP_UNIT_COUNT` in `include/shared.h`). A script creates one by asking for the peer of a `Unit` object (`Toolkit.getPeer`, in `src/main/toolkit.c`) and then drives it with the `Unit` natives of `unit.c`, which fill sequences of motion, rotation, scale and spline moves that `map_create_unit_peer.c` steps each frame.

Map objects are units with game rules, which the code calls uwamono: item boxes, save and shop symbols, traps, breakable parts of the scenery, things the player can shoot at. Their state lives in a work area that the script fills with `Unit.setArgs`. `init_uwamono_sys.c` loads their resident models and answers the collision questions between them and actors, points and line segments. Doors (`init_map_door.c`) open on distance, on a switch or on an event. Traps and containers are in `init_map_trap.c`, item boxes and the item window in `create_evt_item_get_task.c`, ladders in `get_ladder.c`, elevators in `tya_elevator_task.c`. The monitor screen unit of `unit6003.c` shows a sheet of pictures or a small movie on a quad in the map (see [movies](movies.md)).

### The player and the party

`look_at_player.c` sets the player up, moves it from the stick with walk and run speeds and sixteen directions, applies gravity and the floor height, and loads the leader's model. Each free control frame, `x1_checkTalkPoint` looks at what a press of CIRCLE would reach: the symbol under the player (save, shop, event, return) if there is one, else the person in front (the script's `talkto` method), else an item box. The party's data (members, levels, items) lives in the save block and is described in [saves](saves.md).

### Field enemies

Enemies on the field are actors with an enemy work record each (`x1_enepc`, 16 records, record n belongs to actor n). They do not fight on the field: they patrol, notice the player and chase, and touching one starts a battle. `enemy_1.c` holds the behaviour states (pause, threat, route along a list of marks, sight and hearing, chase, escape) and the reactions to the player's attacks on the field (stun, burn, electric shock, seal). `enemy_2.c` holds the commands that scripts give them, `enemy_3.c` their action queue, and `set_motion.c` their motions, sounds and discovery checks.

When an enemy touches the player, `x1_Check_Encount` in `set_motion.c` fills the encounter record of `GameLoopState`. It computes from the two facing angles how the two met (face to face, or one coming from behind the other), picks one of the enemy's monster sets at random and raises the battle request.

## From the field into a battle and back

The next free control frame sees the request and hands the frame over to the battle code, which lives in a separate unit, the code overlay `ov01` (a part of the program the console loaded on demand, see [start-up, the frame and code overlays](start-up-and-code-overlays.md)). The field pushes its state with `x1_Game_Data_Push`, sets the mode to `GAME_MODE_BATTLE`, stops the voice stream and the pad's vibration and calls `x1_battleProc` through `X1_OVERLAY_CALL`. The battle runs its own frame loop until it ends.

On return, a lost battle sets game over unless the encounter's event flags allow defeat. Otherwise the field state is popped, the font and window pictures are reloaded, and the scene's script is told the result: the method named by the enemy's event type for a win (`EOB`) or an escape. `x1_Enemy_After_Battle` removes a defeated enemy and the actors linked to it, or holds an escaped-from enemy still for a moment, and gives the other enemies that were chasing the player a new path. [Battle](battle.md) describes the other side of this exchange.

## Cameras

Two kinds of camera look at a map. The field camera (`game_camera.c`) follows the player during free control. Each frame it probes the camera zone mesh under the player, picks the camera definition the zone names, and moves its position and look-at point toward the definition's targets with the definition's interpolation steps. A following camera keeps its distance and pitch and slides along the camera floor mesh so that it does not go through walls. A pedestal camera stays at a fixed place and either looks at a fixed point or turns to follow the player. A change of zone restarts the interpolation, so the view glides from one framing to the next.

Event scenes use the eight studio cameras (`STUDIO_CAMERA_COUNT` in `include/main/game_camera.h`). Scripts set them through the `Camera` natives of `camera.c`, and time charts move them through `tcamera.c`. The studio module (`xgl_studio.c`) owns the active camera and the light that every pass draws with.

## The field's own screens

A few screens are drawn by the field loop itself rather than by the menus: the pause shade and prompt, the defocus and blur layers that scripts turn on, the background draw types, the radar, the game over screen, the disc change prompt and a snapshot tool of the developers. They live in `game_pause_disp.c`, `game_defocus.c`, `game_bg_draw_type.c`, `game_radar.c`, `game_over.c`, `game_disk_change.c` and `game_snap_shot.c`.

## What the game module adds and why

The field code expected a console with one graphics chip, fixed addresses, 32-bit pointers and a developer's workstation on the other end of a cable. A PC has none of these. The module keeps the field code's logic and supplies the rest.

### A screen instead of drawing packets

On the console, the field screens wrote primitives into packets in the graphics chip's drawing space, where the 512 x 448 picture starts at (1792, 1824) and coordinates have four fraction bits. The screens still compute those numbers. `games/x1/port/x1_field_screens.c` takes the origin out when it hands a vertex to the 2D interface of the base's renderer (`x1_screen_vertex`), and clamps depths to the 24 bits that the console's depth buffer had (`x1_screen_depth`). In a run without a picture (a headless test) `x1_screen_frame` returns null and the screens draw nothing. See [rendering](rendering.md) and [the base's rendering](../base/render.md).

The map change fade, the shadows and the defocus layers read the picture itself as a texture. The console let a draw read its own frame buffer. The renderer instead offers capture slots: a copy of the picture taken at a given point of the frame. `taskMapChange` in `map_1.c` draws the slot that stands for the console's flip buffer (a third frame buffer that the game copied pictures into) with the same blend. The shadow pass tests the top bit of the picture's alpha through the renderer's mask and reads the rest from a capture. The comment above `SHADOW_ORIGIN_X` in `act_3.c` names the two corner cases where the result can differ from the console: after a darkening stronger than 128 a pixel can be darkened again, and with two very weak shadows the console darkens twice where the module does not.

### Files that stay as read

The field code on the console patched its files after loading: it replaced offsets in a motion pack or a collision file by addresses and marked the file as patched. Addresses on a PC are 64 bits wide and would not fit. The module leaves every file exactly as read. One accessor in `anm.c` turns a motion entry's offset into an address on each read, the collision code adds the file's address on each step and only masks the "patched" bit that the console set, and the queries keep the triangle of their last result as an offset rather than an address.

### Records with names

The console's field code read its records through many overlapping views at fixed offsets. The module names the members of `GameLoopState`, `Actor` and `MapUnitRecord` instead, so that each field has one type. A few views that the floor code reads as raw tables are pinned with static assertions. Records that scripts can reference keep 32-bit references into game memory (see [the script machine](script-machine.md) and [game memory](../base/memory.md)). The resident models of map objects are read into a block of the session scope of game memory.

### The think map in the main unit

Each map has a battle think file, named by a table of map numbers. On the console this table lived in the battle's code overlay, which was loaded only during battles. The field needs it while it reads a map. `games/x1/port/x1_think_map.c` therefore holds the table and the three functions that read it, so that the main unit has them without the rest of the battle unit. It also copies only the bytes of the think file that were really read, where the console copied a fixed 16 KiB whatever the file's size.

### Snapshots

The developers' snapshot tool wrote JPEG files to a workstation. It now writes them to the user's data folder, prefixed `x1-snap-`.

### Guards

Where the field code read a null pointer or ran past a table on the console without visible harm (a map change to an id with no name, a stale triangle, loops past the 64 actors or the 16 enemy records), the module checks and reports the access instead of crashing. Where the game's behaviour depends on such an access, as with the route marks that enemies read past their rows, the module keeps reading the same member the console would have read and reports it. These cases are listed in the defect register, see [options and defects](options-and-defects.md).

### Debug tools

The field is where most debugging happens, so most of the module's tools look at it:

- The free camera (`x1_freecam.c`, `x1_freecam_game.c`, `x1_freecam_state.c`) replaces the studio camera in the render step only. The map, actor, shadow and unit passes of `x1_GameDrawSync` enter their models with the game camera, and the model library's flush draws them from a copy of the camera moved by the user. Logic, scripts, the entries and the game's own camera keep running on the real camera, so the run stays the same with the free camera on or off.
- The world drawing (`x1_debug_world.c`) draws over the picture the walk mesh, the camera zones, the event triggers, the entrances and exits, the actors and their grounds, read from the `.id` file and the actor table.
- Picking reads who entered each model from the key of its draw items, whose owner the passes name before their entries (`X1_KEY_OWNER` around the map draw in `map_1.c`, the actors' and the units' owners in `act_2.c` and `map_2.c`), so a click on the picture names the map, an actor or a unit.
- The tester panels can move the party to any scene and entrance, change the leader, set story flags and test sounds.

They are described in [debug tools of Episode I](debug-tools.md), and the shared machinery in [world drawing, free camera, picking and render views](../base/debug-world-tools.md). The base's debug panels are opened with F1 (the code calls them the overlay, `zdbg_overlay`).

## Settings and game arguments that reach the field

| Name | Kind | Effect on the field |
| --- | --- | --- |
| `game.x1.debug.menus` | setting, default off | Every session starts with the developers' tools on: in free control SELECT opens the debug menu (L1 and R1 change its page) and R3 opens the script debug menu with the event tools and the light and wind editors |
| `game.x1.debug.english` | setting, default off | Those tools print their labels in English |
| `debug=1`, `debug=0` | game argument | Turns the developers' tools on or off for one run, overriding the setting |
| `scene=ID[,ENTRANCE]` | game argument | Starts the session in a scene with the state of New Game. `-1` as entrance keeps the stored one |
| `end=1` | game argument | With a run report, ends the program when the scene's event ends: a move to another scene, a battle, the field giving control back, game over, or a stall |

The developers' tools are `x1_GameDebugEntry` in `game_debug_menu.c`, which `x1_GameModeCfMain` calls first. They can break a play session, which is why they are off by default. The full list of arguments and the reports they produce are in [automated runs of Episode I](automated-runs.md), and the settings in [options and defects](options-and-defects.md).

## Where the code is

| Folder or file | What it holds |
| --- | --- |
| `games/x1/src/main/game.c` | The field loop, its modes and the draw passes |
| `games/x1/include/main/game_loop_state.h` | The session record |
| `games/x1/src/main/map_1.c`, `map_2.c`, `maptbl.c` | Maps, map units, the map name table and field camera definitions |
| `games/x1/src/main/Undulate.c`, `call_java_method.c`, `layout.c` | Collision and layout queries, event triggers, placement from locators |
| `games/x1/src/main/act_*.c`, `anm.c`, `jnt.c`, `exm_*.c` | Actors, animation, hair and cloth |
| `games/x1/src/main/enemy_*.c`, `set_motion.c` | Field enemies and encounters |
| `games/x1/src/main/game_camera.c`, `camera.c`, `tcamera.c`, `xgl_studio.c` | Field camera, script cameras, time chart camera, studio |
| `games/x1/port/x1_field_screens.c`, `x1_think_map.c` | The module's screen helpers and the think map |
| `games/x1/port/x1_freecam*.c`, `x1_debug_world.c`, `x1_pick.c` | Debug tools for the field |

## How it is checked

Tests drive the real field code over the user's converted data: the loop entered as New Game, maps loaded and drawn, map objects opened from a script, the camera following a walked player, collision queries compared with an independent reading of the `.id` files, and the field screens drawn and read back. Scene sweeps start the program in every scene and record what each run met. See [automated checks](../guide/checks.md).
