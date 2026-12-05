# Field

The field is the part of Episode II where the player walks through a place. A place is a map with its objects, characters and enemies, driven by the place's script. The field loop runs the place frame by frame, hands control to cut scenes when the script asks for them, opens the menus, starts battles and moves to the next place.

The field logic is game code of the main program in `games/x2/src/main`. The loop is `x2_Game` in `game_data.c`. The module adds the code that gives the loop its files, its frame and its debug tools.

[← Back to the index](README.md)

## The field loop

A play session is one call of `x2_Game`, which the title starts after loading overlay 1. It runs in two levels. Before the loops it prepares the session. The outer loop then runs one place after another, and the inner loop runs the frames of one place.

**The session starts** with the synopsis screen, the reset of the actor pool and of the map object records, the setup of the resource area, the loading of the field's sound effects bank, the start of the effect systems and the initialisation of the battle's tables (overlay 1). When the player loaded a save, the save image is read back into the game's state here ([saves](saves.md)). Then the map object resources are loaded (four data files and the model and texture pair of every extra object type) and the party's models.

**One place** begins by setting up the studio: four studios, each with a main camera and seven more. The loop then loads the place with `x2_mapSceneScriptLoad` (the resource script, the place's script image and its library, [files and resources](files-and-resources.md#the-resource-script-of-a-place)), resets the records, finds the player's record, resets the cameras and starts a fade in of 30 frames. The game's work record names the place: `nextMap` is the place to go to, `mapId` the place that is shown, and `entryKey` says where the player starts. A key of -1 means no placement, -2 means the stored position of the party, and any other value is the key of one of the place's entry points, which carry a position and an angle.

**One frame** of the inner loop runs in this order:

1. Test the soft reset, a combination of pad buttons. It sets a bit of the control word and leaves the loop.
2. Set the drawing modes the control word asks for (shadows, texture drops, clearing).
3. In the frame after a place has loaded (`CONTROL_MAP_LOADED`), place the player at the entry key.
4. Run the script machine, unless the control word holds it ([the script machine](script-machine.md)).
5. Update the map objects, the player, the camera and the objects' draw (`x2_DispMapObject`, `x2_uwamonoPlayerUpdate`, `x2_cameraUpdateFrame`, `x2_mapObjectsDraw`).
6. Run the effects, the vibration, the menu check and the message windows.
7. Run the pause check: the pause button toggles bit 0 of the control word, which stops the script machine, the effects and the actors while the pause screen is drawn.
8. Run and draw the actors (`x2_XenoActorDoit`, `x2_XenoActorDisp`).
9. Sleep until the next frame (`x2_xglSleepFrame`). The loop advances by the pieces of the step service: at a frame rate above the game's, a frame that holds no start of a logic frame runs none of the steps above and runs the field's draw code again (the draw run): the cameras and the actors are shown at the part of the logic frame that the picture reaches, on their way from the logic frame before, the actors' poses produced again for that part, the player at that part of its step made again with the stick as it is then, the map models on their way from the form that the logic frame before drew them in, the effects' points, particles and trails on their way from the logic frame before, a cut scene's lights, fog, maps, monitors, camera path and screen-effect slots at the picture's moment, the screen filters of the effects on their way from the logic frame before, the message windows opening, closing, scrolling and sliding on their way, and the other systems as the logic frame left them ([the logic frame](start-up-and-code-overlays.md#the-logic-frame)). The menu and the save screen of a save point, opened in step 6, and the end of a cut scene, run by the script machine in step 4, take over in the middle of a logic frame with loops of whole frames that start from the field's picture: they end the field's frame with `x2_xglSleepFinish`, which first shows the rest of the logic frame with draw runs of what the logic frame had drawn by then (`x2_GameFieldDrawAgain` for the menu and the save screen), so that the picture they start from shows the whole logic frame.

The control word of the game work (`x2_gameWork.control`) holds bits for the states that other code asks about. The field's own bits are, among others, the pause (bit 0), a map that has just loaded (`CONTROL_MAP_LOADED`), a cut scene (`CONTROL_CFE_SCENE`, bit 9), a script that holds the player (`CONTROL_SCRIPTED`), the soft reset and the game over. The debug panels and the run report read these bits to say what the player can do ([debug tools](debug-tools.md)).

The loop leaves the inner level when `nextMap` is set, when the game over or soft reset bits are set, or when a battle starts.

## What a place is made of

### The map

A place's map is a block file that the module keeps as read. Every table reference in it is a byte offset from the start of the block, and the original replaced them by addresses in place. The module keeps the offsets and builds a `MapFixupEntry` for each group of the file when it initialises the map (`UnduInit` in `undulate.c`). A group has a count of records, a keep id and the offsets of its vertex, plane and kind tables. A record is a collision triangle: three vertex indices, a plane index, a kind and the indices of its three neighbours, with -1 for an open edge. The probe functions of the collision walk these records to find the height of the ground under a point, with `MAP_HEIGHT_NONE` (-1000) as the value of a probe that hit nothing.

For speed the map is also cut into scan trees (`map_scan_node.c`): up to depth 8, with room for 3073 records, in four slots, carved from one pool of 1600 node cells. The map also has 32 keep-off flags, kept in `x2_elvKeepOffFlags`, each of which refers to a keep-off group of the map. A battle push saves them as a bit mask.

### Map objects and actors

The place's things are records of the table `x2_uwamonoRecords` (256 records, called map object records here, with the name the game code uses in its identifiers). A record has a kind.

| Kind | What it is |
| --- | --- |
| Actor | A character or enemy that the player can talk to |
| Model | A searchable object |
| Flag | A flag record |
| Static actor | The player's own record |
| Part | A hand-held part of the player, such as a weapon |
| Effect | An effect that belongs to the place |
| Mover | An object that moves along a path |

An actor is a record of the pool in `xenoActor.c` (0x7F0 bytes each). It serves map objects, battle units and the models of cut scenes. A pose, a motion and a hierarchy of joints drive its model. The motion solver (`TiMotionSolver.c`) works on hierarchies that start with two locators followed by the joints, with limits and parent scale undoing as flags, and `TiMRPackage.c` holds the state of a motion package. The player's record is found through `x2_uwamonoCurrentIndex`, and `CURRENT_ACTOR` is its actor.

The party is kept by `pt_member.c`: slots of members, the roster, the leader and the progress record that the save image stores. The party's models are loaded into player model slots of the resource area, one block each.

Field enemies are driven by the `enepc` calls of the script (`runtime_enepc.c`). A map object can also be a door, a ladder or an elevator. Ladders have their own state machine (`get_ladder.c`) that moves the player rung by rung. Elevators (`elevator.c`) move from a start to a target over a number of frames.

### Water

A place with water runs a height simulation (`TiWatSim.c`): a table of items, each with a grid of cells, a spacing, a drop amount and two height buffers, and the normals computed from them. `TiWater.c` owns the water scene, its object registry and its drawing.

A water item is drawn in up to two passes, chosen by its flags, as strips of its grid points (`tiWaterEmitStrip` in `src/main/xgl_packet_unpack.c`). The points never move: the waves bend where each point takes its texel. The surface pass (flag 0x4) blends a copy of the picture behind the water over it, each point's texel moved by 0.05 × 512 pixels times the gradient of the water's height there. The second pass (flag 0x2) adds the model library's reflection picture, moved by 0.7 × 512 pixels times the gradient the other way, at a fixed factor of 0x40 and a brightness that grows where the view grazes the water: x + y × (1 - |d|)^4 of the item's pair, d the product of the gradient with the direction from the camera, to each point or to the sheet. The reflection picture is the parts of the models with header flag 0x40 that carry part flag 0x4, which the model library draws into the work page before the scene when a water table asks for it (draw mode 1, `x2_nmlModelFlushSub` in `src/main/nml_model_set.c`). The original copied that picture at half its size into a corner of the work page. The port keeps it at its full size, and both passes sample their pictures at the picture's own resolution and over the whole width of a wider picture.

The game's own data uses only the surface pass. Five maps have water items (`E2_MID02`, `E2_KUK11`, `E2_OLM14`, and `E2_MOM04` and `E2_MOM10`, whose grids have no area), every item has flag 0x4 alone, and no model has header flag 0x40, so the reflection picture and the second pass are drawn only for data that asks for them.

### Cut scenes

A cut scene is a timeline that the cut scene system evaluates, and the script drives it with the `cfe` calls ([the script machine](script-machine.md#engine-calls)). The system (`cfePlugIn.c`, `cfeEvaluate.c`, `cfe_init.c`) keeps tables of what a scene can use: 64 actor entries, 4 lights, 4 maps, 16 monitors, one fog, 3 screen effects and a sound record. Lists of keys, set by the script, give the value of each at each frame, with plain or linear interpolation. The system sets `CONTROL_CFE_SCENE` when a cut scene starts and clears it when it ends. A monitor shows an event movie ([movies](movies.md)). While a cut scene runs, the loop does not run the map objects, the player update or the menu check. At a frame rate above the logic rate the scene evaluates its keys once per logic frame, and a picture between two logic frames shows the lights, the fog, the maps' colour and parts, the monitors, the bend of the camera's path and the requests of the screen effects as the keys give them at that picture's moment, while the shot changes and the pauses show at once ([the logic frame](start-up-and-code-overlays.md#the-logic-frame)).

## Cameras

The game's camera is the record `gameWork.camera` with four slots (look-at, position and angles, perspective, roll). A slot makes a timed transition: a blend mode, an ease mode, a progress and a duration, with the eased fraction computed from them. A camera range block holds the anchor (a record of the map objects or an actor), the range mode, the axis locks, the angle limits and the staged vectors. The camera update (`game_camera.c`) writes the pose into the studio camera's travel record every frame, and the camera move builds the view and projection matrices that the drawing reads. Flags of the camera ask it to follow the player, to snap, to run its view only or to stay disabled. The camera takes the width of a wider picture ([start-up](start-up-and-code-overlays.md#the-frame)).

At a frame rate above the logic rate the pictures between two logic frames show each studio's active camera on its way from its pose of the logic frame before to its pose of this one ([the logic frame](start-up-and-code-overlays.md#the-logic-frame)). The camera update and the game's code keep the logic frame's cameras. The map objects are drawn, also in those pictures, with the cameras that the logic frame's draw of them saw: the camera update runs after that draw, so the original tests them against the view of the logic frame before.

## From the field into a battle and back

A battle starts when `encounterReaction` of the game work leaves -1. The field loop then does not go on to a next frame of the place. An encounter that the program's turn begins (the game argument `battle=`) begins between two logic frames: a draw run of the field that ends on that turn goes on to it, as the frame after the logic frame does at the original rate. It clears the depth, sleeps once, stops the place's sounds and saves the field's state with `x2_Game_Data_Push`. The push saves the camera state, the hidden parts of the map, the lights, the elevators and the keep-off flags, and, for every record with an actor, the actor's probe, light, fog, shadow and draw state, its motion and its frame. It suspends the threads of the place's script and pushes the effects. Then the battle runs ([battle](battle.md)).

When the battle ends, the loop calls `x2_Game_Data_Pop`. It reloads the map object resources and the resources of the records, restores the hidden parts of the map, the lights, the elevators and the keep-off flags, and creates the actors of the records again from the saved state. The player's gravity and bounce parameters go back to their saved values. When the game over bit of the control word is set, `x2_Game` ends by calling `x2_GameOver`.

## What the module adds and why

- **Files and records without addresses.** The game work record is saved whole, so the addresses it held live in `GameLinks` and are set again after a load ([start-up](start-up-and-code-overlays.md#game-memory)). The map file keeps its offsets. Script values that named records are reference numbers.
- **The start in a place.** The game argument `scene=` replaces the first place and its entry key after the session's set-up ([automated runs](automated-runs.md)).
- **A gate for tester actions.** The debug actions that change the field (travel, flags, money, healing) run at one point of the field's frame while the player is in control, so they never change a record in the middle of an update ([debug tools](debug-tools.md#tester-panels-and-actions)).
- **The free camera.** The module replaces the camera's pose right after the camera update and restores it before the next one ([debug tools](debug-tools.md#the-free-camera)).
- **Reports.** The run report reads the control word and the place to say how an event ended, and the detectors watch for a fall out of the place and for a soft lock.

## Where the code is

| Path | What it holds |
| --- | --- |
| `src/main/game_data.c` | The field loop and the push and pop of the field's state |
| `src/main/ytachi_test.c`, `res_get_path.c` | Loading a place and its resources |
| `src/main/undulate.c`, `map_scan_node.c` | Map collision |
| `src/main/xenoActor.c`, `uwamono_record.c`, `init_uwamono_sys.c` | Actors and map object records |
| `src/main/game_camera.c` | The game camera |
| `src/main/cfePlugIn.c`, `cfeEvaluate.c` | The cut scene system |
| `port/x2_boot.c`, `x2_run_report.c` | The start in a place and the run report |

## How it is checked

The run report and the detectors check the field in automated runs: a run that enters a place, plays frames and ends when its event ends, reports how it ended, and the detectors report waits that never end, soft locks and falls ([automated runs](automated-runs.md)).
