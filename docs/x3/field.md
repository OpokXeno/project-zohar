# Field

The field is the part of Episode III where the player explores a place. A place combines a map mesh and collision block with map units (characters, enemies, doors, treasure boxes, pickups, traps, terminals, and triggers), lighting, visual effects, and a place script. A step-stack routine machine drives loading, normal play, party switching, battle transitions, and shutdown frame by frame.

The field logic is main-program game code in `games/x3/src/main`. The top-level session loop is `x3_Game` in `gameLoop.c`, shared state lives in `GAME_LOOP_BLOCK` (`gameLoop.h`, `gameLoopRuntime.c`), and the place step machine lives in `gameScene.c` on top of `gameRoutineStack.c`. The module supplies the host file layer, scene renderer, wide-picture framing, debug gate, free camera, and automated run reports.

[← Back to Episode III](README.md)

## The field loop and routine stack

A play session is one call to `x3_Game` in `src/main/gameLoop.c`. It sets the logic pace to two display fields per frame (`x3_gVsyncsPerFrame = 2`, 30 Hz), displays the synopsis (`x3_synopsisShow`), and returns immediately if `LOOP_FLAG_ABORT` is set. Otherwise it clears the eight-deep routine stack (`gameRoutineStack.c`), installs `x3_gameRuntimeFullReset` at slot 0, and loops once per logic frame on `x3_xglSleep()` followed by `x3_gameRoutineStackRun()`.

At frame rates above 30 Hz, `x3_Game` advances by pieces through `x3_xglSleepFrame` (`src/main/xgl_thread.c`), running the field's logic at its 30 Hz pace on each tick and re-drawing the scene (`gameFieldDrawRun`) with interpolated cameras, actors, player motion, map unit parts, elevators, effects and filters on intermediate display frames ([the logic frame](start-up-and-code-overlays.md#the-logic-frame)).

All field subsystems share one central state object, `GAME_LOOP_BLOCK` (`x3_gGameLoopRuntimeStorage` in `gameLoop.c`, defined in `include/main/gameLoop.h`):

- **Control flags.** `loopFlags` (`LOOP_FLAG_*`) and `subFlags` (`LOOP_SUBFLAG_*`) track frame enable, scene enable, script execution (`LOOP_FLAG_RUN_SCRIPTS`), pause (`LOOP_FLAG_START_MENU_OPEN`), busy transitions (`LOOP_FLAG_BUSY`), pending place changes, scripted battle requests, and abort.
- **Place and placement.** Current, previous, and next place numbers and entry markers (`entryMarker == 0xFFFF` selects the stored 4-float `entryPosition` vector of coordinates and yaw).
- **Camera and scale.** Cached active `XglCamera`, aim `viewDirection`, `viewMatrix`, yaw `rotationMatrix`, `inverseViewMatrix`, player unit pointer (`scaleObject`), place scale (`scale16C`: `1.0` for characters, `5.0` for E.S. maps), and shadow plane bounds (`shadowPlaneTop` / `shadowPlaneBottom`: `±2.0` for characters, `±10.0` for E.S.).
- **Party, battle, and audio.** Cached front roster (`rosterCount`, `rosterIds[3]`, leader `cursorEntryId`, `rosterSlot`), enemy queue, warning effect handle, preloaded battle map and script handles (`activeHandle`, `pendingHandle`), music key, field sound bank and footstep stream state, and per-phase profiler timings (`actorMs`, `actorDispMs`, `aiMs`, `effectMs`, `cameraMs`, `talkMs`, `objMs`, `pxyFlushMs`).

### Starting a session and loading a place

`x3_gameRuntimeFullReset` initializes the upper memory pool, CD read queue, XC load tables, sound work sources, resident file request, save tables, unit table, script VM, pad defaults, effect system, party costumes, battle tables (when overlay 2 is current), menu atlas, and system message table. It then branches on `x3_gGameBootMode`: mode 0 enters place 7000 with the default roster (or the place requested by `scene=`), mode 1 restores a saved placement (`x3_stateRestore`, redirecting saves in place 7600 to place 1440), mode 2 starts a requested replay map, and modes `-1` and `-2` open the developers' debug stage menu (`x3_debugStageMenuStep`).

Loading any place runs through a fixed sequence of steps on the routine stack in `src/main/gameScene.c`:

1. `x3_gameLoadMapStep` clears the unit table, runs any pending intermission picture, and queues the place's ID file (`x3_gameIdFileLoad`).
2. `x3_gameWaitSceneLoad` waits for CD channel 2, fades or clears music according to the old and new `sceneKind`, commits the `GameStateBlock`, and applies any debug map swap (`x3_debug_map_swap`).
3. `x3_gameSetupSceneMemory` reserves memory banks according to `sceneKind` (0 through 6), requests the map model (`x3_sceneSlotLoadRequest`), and loads the place script into resident buffer 0 (`x3_sbPlaceScriptLoad`).
4. `x3_gameInitSceneSubsystems` initializes the studio cameras, culling map, actor pool, SEF effect world, eight elevators, roster cache, resident file, story-progress menu atlas, and (outside event scenes) party resources.
5. `x3_sceneRecordUpdate` decodes the stage slot, builds the stage (`x3_stageSetup`), submits scene resource keys, drains CD channel 0, and installs the place's sound and footstep streams.
6. `x3_gameSetupSceneNatives` registers every script native owner ([the script machine](script-machine.md#engine-calls)), creates the player unit (`x3_playerSlotCreate`), places it at `entryPosition` or `entryMarker`, binds the camera and field AI to its actor, and sets the shadow planes.
7. `x3_gameStartSbImage` (or `x3_gameStartSbImageClearColor` for `sceneKind == 6`) links and starts buffer 0's script image.
8. `x3_gameSendSceneColor` and `x3_gameStartPlaceMusic` fade in the place, start place music, preload the place's battle script into buffer 1 (`pendingHandle`) and battle map (`activeHandle`), and hand control to `x3_gameMainPlayStep`.

### One frame of play

While `LOOP_FLAG_FRAME_ENABLED` and `LOOP_FLAG_SCENE_ENABLED` are set, each frame of `x3_Game` executes:

1. **Routine step (`x3_gameMainPlayStep`).** Checks the soft reset chord, updates the field trap/range plane hook (`x3_njPlaneSetHook`) and enemy warning effect (`x3_warningEffectUpdate`), handles abort and scripted battle requests, runs the debug overlay gate (`x3_debug_gate`), opens the main menu on Triangle, starts leader switching (`x3_gamePartySwitchStart`), preloads the nearest exit (`x3_jumpPointPreload`), checks exit triangles (`x3_playerExitTriangleCheck`), and starts contact battles (`x3_playerEnemyContact`).
2. **Audio cues.** Advances `x3_musicQueueUpdate` and `x3_soundCueUpdate`.
3. **Pause menu (`x3_gameLoopStartMenuUpdate`).** START toggles `LOOP_FLAG_START_MENU_OPEN`, pausing filter slots and audio. While paused, the scene update is skipped unless `LOOP_FLAG_STEP_FRAME` is set, and the soft reset chord aborts the session.
4. **Scene update (`x3_gameLoopSceneUpdate`).** Runs vibration, refreshes the cached camera vectors and matrices in `GAME_LOOP_BLOCK`, sets field packet mode and GIF timings, latches previous-frame unit state (`x3_RgDispModelLatchPrevious`), runs script threads (`x3_sbRunThreads` when `LOOP_FLAG_RUN_SCRIPTS` is set), steps elevators (`x3_elevatorStepAll`), runs AI slot callbacks (`x3_slotRunCallbacks`), updates all map units (`x3_mapUnitUpdateAll`), updates actors (`x3_XenoActorDoit`), updates the field camera (`x3_cameraUpdateFrame`), drives examine targets (`x3_interactTargetFrameDriver`), runs the unit effects and blink pass (`x3_mapUnitEffectsPass`), and updates SEF effects (`x3_sefFrameUpdate`).
5. **Scene display (`x3_gameLoopSceneDisplay`).** Applies optional colour-filter slot setup and translucent-first flags, sets actor shadow planes, configures PXY field mode, sync mode 2, and global colour scale, steps dialogue and balloons (`x3_messageSystemStep`), updates camera-distance actor falloff (`x3_cameraActorFalloffUpdate`), and draws all actors (`x3_XenoActorDisp`).

## What a place is made of

### Map collision and elevators

A place's collision file is a `MapFixupBlock` (`src/main/undulate.c`, `include/main/undulate.h`). The original console code overwrote byte offsets in the file with raw pointers in place. The module preserves the file's offsets and constructs host structures (`MapFixupEntry`, `MapSweepBlock`, and `MapMovingFloor`) during `x3_mapCollisionInit`. Each collision triangle is a 16-byte `MapRecord` containing its surface kind, three neighbour triangle indices (`-1` for an open edge), three vertex indices, and a plane index. Ground probes walk triangles via `x3_UnduCheck`, returning `MAP_HEIGHT_NONE` (`-1000.0f`) when nothing is hit.

Collision blocks are partitioned by group type: camera areas (`0x04xx`), moving floors (`0x05xx`), sound areas (`0x0700`, probed by `x3_mapSoundAreaProbe`), keep-off barriers (`0x0Bxx`), and a spatial grid index (`0x0F00`) that accelerates triangle lookups. The map maintains 32 keep-off flag bytes (`x3_gKeepOffFlags`), a 32-bit camera area bitmask (`x3_gCameraAreaMask`), and eight elevator records (`src/main/elevator.c`, `ElevatorTable`) that move bound map-part actors and push boundaries across frames.

### Map units and actors

Every dynamic object in a place occupies a slot in `x3_gMapUnitTable` (`src/main/rg_dispmodel.c`, `include/main/rg_dispmodel.h`), a 255-entry array of `RgDispModel` records (`0x230` bytes each on the console). Each unit carries a `spawnKind` bit, update and release callbacks, a lookup key, transform and previous-frame vectors, timed move state (`RgDispModelState` for position, rotation, scale, and alpha), parent and partner links, examine marker effects, and a kind-specific union `MapUnitKindBlock` (`include/main/mapUnitKinds.h`).

| `spawnKind` | Kind | Role |
| --- | --- | --- |
| `0x00001` | Player | The controllable party leader or E.S., with movement modes, engine audio, and examine probe |
| `0x00002` | Person | An NPC with model, motion pack, and trap stun state |
| `0x00004` | Cast character | A field enemy or cast actor carrying encounter codes, resource keys, and stun state |
| `0x00010` | Breakable part | A destructible part of the map model with visibility bit, shake class, and debris effect |
| `0x00040` | Breakable object | A standalone destructible object with its own model |
| `0x00100` | Door | One leaf of a sliding or swinging door (paired through `partnerModel`) |
| `0x00200` | Treasure box | An interactive chest tied to the item pickup table |
| `0x00400` | Pickup | A collectible item or money drop with pickup bitmap tracking |
| `0x01000` | Locator trigger | A spatial box or fan trigger with optional button mask |
| `0x02000` | Map part | An elevator platform bound to `elevator.c` |
| `0x04000` | Script effect | A SEF effect placed or attached to another unit by script |
| `0x08000` | Terminal | A save point, U.M.N. scene terminal, or shop terminal |
| `0x10000` | Trap | A player-deployed trap with fuse delay, hit count, and effect handle |
| `0x20000` | Child part | A movable map part driven by its table matrix |

Visual and skeletal state lives in the `XenoActor` pool (`src/main/xenoActor.c`, `0x6D0` bytes per record on the console). Every actor holds pointers to its model pack (`.pxy`), texture set (`.txy`), joint hierarchy (`.xhr`), up to four motion packs (`.xap`), face channels, object animation (`.xst`), a `TiMRPackage` animation blender, `TiMotionSolver` joint dynamics, and a `XenoLight` lighting block. The player unit is always lookup key `0` (`x3_RgDispModelFindByKey(0)`).

### Rendering, the field light program, effects, and filters

Model rendering routes through `src/main/pxy_packet_state.c`, which records each part's matrices, lights, joint palettes, material scroll tracks, and pass registers and submits draw items to the shared scene renderer ([scene rendering](../base/render-scene.md)). Each vertex program mode (`x3_xglPacketMode`) selects a scene-renderer light program in `light_program`:

- **Mode 3 (field scene program).** Uses `ZR_LIGHT_PROGRAM_FIELD`, applying directional lights 0 to 2 and ambient without point lights. Its lit routine preserves the original console's alpha plane fade unless `X3_OPTION_FIX_FIELD_FADE_PLANE` enables `ZR_LIGHT_FIX_FADE_PLANE`.
- **Mode 1 (map program).** Uses vertex colour shading with up to three point lights weighted by distance alone (`ZR_LIGHT_POINTS_BY_DISTANCE`).
- **Mode 4 (E.S. battle program).** Uses six directional lights without point lights, applying plane fade and highlight fade, with material kinds 8 and 11 routed to the field light program.
- **Modes 0 and 2 (plain and break-up programs).** Use `ZR_LIGHT_PROGRAM_SIX_SPLIT` (six directional lights with split upper and lower ambient), with mode 2 breaking strips into drifting triangles through `ZrBreakUp`.

Visual effects run in `src/main/seft.c` across 44 effect tallies (`x3_sefEffectTallies`), keyframe tracks, particles, and 2D/3D draw passes. When `x3_svUploadViewFrame` (`src/main/sv_get_image_item.c`) uploads the active camera view, it passes non-full-frame camera windows to `x3_effect_view_set_scissor` (`port/x3_effect.c`) so event letterbox bands clip smoke, rain, sky and fire effects. Full-frame windows leave scissoring off so wide-picture `effect_cover` draws span the sides, and vertical-only letterbox windows in 2D sprite mode widen the horizontal scissor bounds while still clipping the top and bottom bands.

Full-screen colour fades, wipes, blurs, mosaic, negaposi, colour correction, gradation, monotone and fog filters (`src/main/filter.c`) and glow/screen modes (`src/main/gifState.c`) draw directly into off-screen render pages (`port/x3_page.c`) rather than building PS2 scratchpad GIF packets. Both filter and glow passes cover the full width of a wider picture (`ZR_ANCHOR_FILL` or `ZR_ANCHOR_COVER`):

- **Monotone luminance filter.** Screen filter 9 (`MONOTONE`, `x3_filterMonotoneDraw` in `src/main/filter.c`) uses the base renderer's `luma_weights` (`ZrState.luma_weights` in `base/render`) across three passes. Pass 1 converts the display to luminance using the original weights (`0x26`, `0x4B`, `0x0F` of 128) and tints it by the filter's HSV colour into the spare texture page. Pass 2 blends the original display over that tinted page using `blendMode` and `blendFix`. Pass 3 composites the result back onto the display inside the active camera scissor, using destination alpha when `additiveBlend` is set and opaque drawing otherwise.
- **Glow.** The module enables `ZGAME_PICTURE_GLOW` (`port/x3_module.c`). When `video.glow` is on, `x3_gifStateDrawEchoBlur` (`src/main/gifState.c`) hands the glow work page to `zr_frame_glow` (`port/x3_frame.c`) so the render services produce bloom and glowing surface lighting in place of the console's downscaled echo-blur quads.

### Water

Maps with water (`WAT ` tables, up to 64 registered in `src/main/TiWater.c`) run a `TiWatSim` grid height simulation and submit grid strips through `src/main/waterPacketSend.c`. Two passes are supported: a surface refraction pass (bending sampled screen texels by `0.05` times the local height gradient) and an additive reflection pass (bending the work-page reflection by `0.7` times the gradient with grazing-angle brightness). Both passes sample at full picture resolution across the entire wider picture (`ZR_ANCHOR_PICTURE`).

### Event scenes

Story cut scenes run through the cluster event player (`src/main/XenoActorEvent.c`, `src/main/EventViewer.c`) when a place enters with `sceneKind == 4`. Rather than Episode II's script-keyed timeline (`cfe`), Episode III streams event cluster files through a four-buffer read ring (`x3_xevReadArea`), spawning event actors, loading sub-pack matrix tables, and advancing camera, light, effect, and caption tracks directly from the event stream.

## Cameras

The studio system (`src/main/xgl_studio.c`) maintains four studio records (`x3_gStudioRecords`, `0xD80` bytes each), each containing a `StudioLight` block and two `XglCamera` instances (`cameras[0]` and `cameras[1]`).

The field camera controller (`src/main/game_camera.c`) holds a `CameraBlock` (`0x2D10` bytes) with up to 40 map camera entries (`CameraObject`), a 40×40 blend-pair table governing transitions between any two cameras, and a collision probe (`gCameraProbe`) that reads camera-area triangles under the player to select the active camera index. Each frame, `x3_cameraUpdateFrame` refreshes the studio camera slots, updates the active camera mode or scripted path, and calls `x3_cameraSyncMove`, which runs `x3_xglCameraMove` (`src/main/xgl_camera.c`) to build view and projection matrices and then applies any active free camera override (`x3_freecam_apply`). `x3_xglCameraViewParams` widens the horizontal projection automatically to match the picture width ([rendering](../base/render.md)).

## Wide-picture field HUD anchoring

On displays wider than 4:3, `x3_frame_anchor_set` (`port/x3_frame.c`) keeps field interface elements aligned to the appropriate edges instead of stretching them:

- **Right edge (`ZR_ANCHOR_RIGHT`).** Field trap and range indicators (`njPlane.c`), button key guides (`keyGuide.c`), status banners (`hudBanner.c`), and prompt icons (`messageRuntime.c`).
- **Left edge (`ZR_ANCHOR_LEFT`).** Help-line text (`helpLine.c`) and left-aligned text prompts (`textStep.c`).
- **Spanning and full-width (`ZR_ANCHOR_SPAN`, `ZR_ANCHOR_FILL`).** Full-width menu help and dimmer bars (`helpLine.c`, `fontQueue.c`) and full-screen fades (`windowFrame.c`, `gifFade.c`, `filter.c`, `gifState.c`).
- **Centred (`ZR_ANCHOR_CENTRE`).** Dialogue windows (`windowFrame.c`), choice boxes, and speech balloons (`port/x3_balloon.c`).

## From the field into a battle and back

A battle begins either when the player touches a field enemy (`x3_gameRequestContactBattle`) or when a script calls `runtime.encount` or `runtime.encountBoss` (`x3_gameRequestScriptedBattle`). Both fill `x3_gBattleRequest` with the enemy group, encounter angle mode, and flags, setting bit `0` of `battleFlags` when the player unit has flag `0x100` (indicating an E.S. battle).

1. `x3_gameSuspendPlaceScript` records the enemy's slot, suspends all threads of buffer 0 (`x3_sbThreadsSuspend`), fades field music out, saves a sound cue snapshot, plays the encounter sound, and starts the screen-shatter transition (`x3_shatterTransitionStart`).
2. `x3_gameActorSetupStep` stops the player's E.S. engine sound, releases the warning effect, freezes all field actors (`x3_xenoActorFreezeAll(1)`), buffers owned SEF effects (`x3_sefBufferOwnedEffects`), disables field SEF mode, stops rumble, and clears `LOOP_FLAG_SCENE_ENABLED`.
3. `x3_gameRunBattle` waits for CD channel 3, saves pending camera state, and calls `x3_battleRequestRun` ([battle](battle.md)). When the battle returns (unless `LOOP_FLAG_ABORT` was set), it reloads party resources, reinstalls field sound streams, restores the sound cue snapshot, and restarts place music.
4. `x3_gameResetSlotAndResume` resets the player's motion, resumes buffer 0's script threads (`x3_sbThreadsResume`), clears `LOOP_FLAG_BUSY`, and posts event message kind `3` with the battle outcome to the place script.
5. `x3_gameApplyResumeAction` handles the outcome: on victory (`1`), it marks the defeated contact enemy's save-word bit and releases its map unit. On defeat (`2`), it launches `x3_gameOverScreen` unless `LOOP_FLAG_BATTLE_NO_GAME_OVER` is set. It then restores field SEF mode, replays buffered effects, restores map fog, unfreezes field actors, clears traps, cuts enemy stuns, sets the player's post-battle blink mode, and pops back to `x3_gameMainPlayStep` after a 30-frame wait (`x3_gameStartWaitFrames`).

## What the module adds and why

- **Typed state without fixed addresses.** `GAME_LOOP_BLOCK`, `RgDispModel`, `XenoActor`, and `MapFixupBlock` use real C members and pointers on 64-bit hosts, while `StateSaveImage` (`0xA40` bytes in `gameLoopRuntime.h`) keeps its exact save-file layout ([saves](../base/saves.md)).
- **Starting in a place.** The game argument `scene=ID[,ENTRY]` overrides the starting place and entry marker in `x3_gameStartDefaultMap` (`port/x3_boot.c`).
- **Field gate for debug actions.** `x3_debug_gate` (`port/x3_debug_actions.c`) runs pending tester actions (travel, flags, money, items, healing) at a single safe point inside `x3_gameMainPlayStep` while the player has control ([debug tools](../base/debug.md)).
- **Free camera.** `port/x3_freecam.c` saves the game camera's pose in `x3_cameraSyncMove`, substitutes the free camera pose for drawing, and restores the game's pose at the start of the next `x3_cameraUpdateFrame` ([world debug tools](../base/debug-world-tools.md)). While the free pose is active, `x3_freecam_draw_switches` and `x3_freecam_draws_all` apply the controller's draw switches: `ZDBG_FREECAM_NO_FOG` disables model fog (`src/main/pxy_packet_state.c`), `ZDBG_FREECAM_NO_FILTERS` skips glow work passes (`pxy_packet_state.c`) and echo blur or glow (`src/main/gifState.c`), and `ZDBG_FREECAM_NO_CULLING` bypasses view culling (`src/main/nml_model_set.c`).
- **Reports and detectors.** `port/x3_run_report.c` records place visits, script activity, and end conditions (`end=1`), while `port/x3_detectors.c` monitors for stalls, infinite loads, falls (`x3.fell`), soft locks (`x3.softlock`), and NaN transforms (`x3.nan`, [problems and reports](../base/problems-and-reports.md)).

## Where the code is

| Path | What it holds |
| --- | --- |
| `src/main/gameLoop.c`, `gameLoopRuntime.c` | The main loop, `GAME_LOOP_BLOCK`, save tables, roster resources, and sound streams |
| `src/main/gameScene.c`, `gameRoutineStack.c` | Place loading, main play step, battle transitions, and routine stack |
| `src/main/rg_dispmodel.c`, `xenoActor.c` | The 255-slot map unit table (`gMapUnitTable`) and `XenoActor` pool |
| `src/main/undulate.c`, `elevator.c` | Map collision meshes, grid index, keep-off flags, and elevators |
| `src/main/game_camera.c`, `xgl_camera.c`, `xgl_studio.c` | Studio records, 40-entry field camera system, and projection math |
| `src/main/pxy_packet_state.c`, `seft.c`, `filter.c`, `gifState.c` | Model drawing, field light program, visual effects, and screen filters |
| `src/main/TiWater.c`, `waterPacketSend.c`, `XenoActorEvent.c` | Water simulation and cluster event playback |
| `port/x3_boot.c`, `x3_debug_actions.c`, `x3_freecam.c`, `x3_run_report.c` | Boot arguments, field gate, free camera, and automated run reporting |

## How it is checked

Automated runs enter a place with `scene=ID` and `end=1`, writing a structured report (`--report`) that classifies how the scene ended (place jump, battle, player control, abort, title return, or stall) alongside detector observations for waits, soft locks, falls, and invalid math.
