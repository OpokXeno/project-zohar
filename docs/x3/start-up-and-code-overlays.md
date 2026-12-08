# Start-up, the frame and code overlays

A session of Episode III begins when the program calls the module's `run` function and ends when that function returns. Between the two, the game logic runs on one cooperative thread, draws one frame of the render services for every frame it sleeps, keeps its memory in scopes of the base's game memory and moves between its three code overlays.

The console ran the game on one main thread with helpers on a second processor. The module keeps the one thread and gives everything else back to the base: the program owns the window, the input, the debug panels and the pace of the frames, and the game logic takes its turn in between.

[← Back to Episode III](README.md)

## The descriptor and the session entry

The program finds the game through `x3_game_module` (`port/x3_module.c`). Besides the id `x3` and the label "Episode III", it lists the two discs of the release whose program the module's code follows, each with its boot file (`SLUS_213.89` and `SLUS_214.17`), its product code (`SLUS-21389` and `SLUS-21417`), a field rate of 59,940 millihertz, its story pack (`disc1.zpk`, `disc2.zpk`) and its render pack (`render1.zpk`, `render2.zpk`). The main pack is `main.zpk`, the default pace is two fields per logic frame, and the module enables `ZGAME_PICTURE_REFLECTIONS | ZGAME_PICTURE_GLOW` so the renderer offers screen-space reflections and glow. The rest of the descriptor is the entry `run`, the registration of the settings (`x3_options_register`), the help text of the game arguments, the table of the 24 controls (the sixteen pad buttons by their bit in the logical pad and the eight directions of the two sticks), the converter (`x3_game_converter`), the modding hooks (`x3_game_modding`), the save transfer descriptor (`x3_save_transfer`), the automatic save hooks and the debug hooks (the statistics line, the debug content, the battle state check and the two one-line descriptions of where the play is).

`run` prepares the module and then hands the game's entry to the base. In order it does the following:

1. Registers the reserved control bytes of the game's text (`$`, `&` and `\`) with `zsettings_page_set_reserved`, so the program's settings page leaves them out of strings drawn by the game's font.
2. Reads the setting `game.x3.debug.menus` (`x3_debug_tools_read_option`), then reads the game arguments (`x3_boot_read_arguments`), so that `debug=` overrides the setting for this run ([automated runs](automated-runs.md)).
3. Resets the script debugger (`x3_script_debug_reset`) and sets a breakpoint when the program was started with `--debug-break` ([debug tools](debug-tools.md)).
4. Starts the run report (`x3_run_report_start`) when the program asked for one.
5. Sets the program name for the save store (`x3_saves_set_program`), wires the program's disc service (`x3_files_set_disc_service`) and gives the file layer the mounted file system (`x3_files_set_system`, [files and resources](files-and-resources.md)).
6. Mounts the game text tables (`x3_text_mount`, [text](text.md)), filling every registered text cell before the overlays snapshot their initial data.
7. Takes the snapshot of the overlays' initialised data (`x3_overlay_init`).
8. Creates the cooperative thread group with one thread (`game_thread`), sets the program's turn (`main_turn`) and runs it (`zrt_coop_run`).

The entry of the game, `x3_gameBootAndScreenLoop` in `src/main/control_entry.c`, never returns. The thread ends when the base asks the game to exit.

## The one thread and the program's turn

The game has no threads of its own. In the original, three jobs ran beside the game loop: the render step that also read the pads, the disc service and the update of the cameras. In the module they are calls that the frame boundary makes. `x3_xglSleep` (`src/main/xgl_thread.c`) is that boundary, and its inner `frameBoundary` runs in order:

1. `x3_xglStepPictureBegin` records the logic frame that owns the picture about to be drawn.
2. `zrt_coop_yield` gives the program its turn ([threads, clock and float mode](../base/runtime.md)).
3. `x3_xglRenderFrame` finishes the frame that the loop drew into, hands it to the render services, applies sound settings (`x3_soundApplySettings`) and reads the pads (`x3_xglPadRead`, followed by `x3_battle_pilot_pad` for unattended battle runs).
4. `x3_StepShownTake` restores any values held for sub-frame display, resets `x3_StepShown` to 1, and restores the logic frame's cameras, actors, elevators and map unit parts (`x3_xglStudioStepRestore`, `x3_XenoActorStepRestore`, `x3_elevatorStepRestore`, `x3_mapUnitPartsStepRestore`).
5. `x3_xglCdControlThread` runs one tick of the file service and `x3_xglStudioUpdate` updates the cameras.

The pads, the file service and the cameras keep the pace of logic frames: at a frame rate above the game's ([the logic frame](#the-logic-frame)), a frame that holds no start of a logic frame (`x3_xglStepRoundTick`) leaves them as they are.

The turn of the program (`main_turn` in `port/x3_module.c`) decides the length of the next round (`x3_xglStepRound`) before the program latches input. When the frame just handed over starts a logic frame (`x3_xglStepHandedSpan().ticks`), it runs `x3_battle_report_frame`, `x3_battle_tools_main_turn` (which starts a `battle=` encounter when the field gives the player control) and `x3_run_report_frame`. It then calls `session->service` to handle window events, input and debug panels, requesting `Z_EXIT_QUIT` on a quit. Finally it runs debug actions that touch no game record (`zdbg_actions_run_pending`), applies changes from the program's settings page (`zsettings_page_main_turn`) and syncs changes between the game's options page and the settings (`x3_system_options_main_turn` and `x3_xglMcOptionsApply`).

## The frame

The render step (`src/main/xgl_render.c`) paces the game. A logic frame lasts `x3_gVsyncsPerFrame` display fields. Its default is 2, so the field, battles, logos and title run at about 30 logic frames a second. It is 1 (about 60 logic frames a second) during movies (`src/main/game_movie.c`), in the main menu, save screen, shop, battle result screen, Data Mode, scene list, model viewer and narration viewer. In the event viewer's slow mode (`src/main/EventViewer.c`) it is 4.

The console drew a 512 x 448 picture and showed it in one of two modes: the scaled mode (`scaledDisplayMode` 1, active from boot through `x3_xglRenderScaledBegin`), which stretched the picture into a 640 x 448 16-bit display buffer, or the page swap mode (`scaledDisplayMode` 0, used by the event viewer), which swapped two 512 x 448 buffers. The port produces the picture at the internal resolution and shape the settings ask for, and the presenter scales it to the window. What stays of the two modes is the page bookkeeping (`display_buffer_base`, `flip_base`, `dispfb_base`, `prev_dispfb_base`, `work_buffer_base`, `aux_page`, `texture_base`, `aux_page2`), the brightness pass (`xglRenderBrightnessDraw`), scan-line blending (`x3_ScanLineInterpolate`, passed to `zr_frame_line_blend` in `xglRenderDispEnvMove`), and the clear skip rules (`x3_xglRenderLocked` while movies keep their picture, and `x3_xglRenderClearSkip` for one frame when leaving the scaled mode).

The wait uses the base's frame clock: `zrt_clock_wait_frame` for a whole logic frame, and `zrt_clock_wait_span` (or `zrt_clock_mark_span` when the rate is unlimited) for a share of one. When a whole logic frame takes longer than its fields, the clock reports the extra fields, which set `frame_delta`, `syncBacklogFull`, `vsync_tick_count` and `skipped_frame_count`. `x3_xglRenderPaceOf` classifies each frame as `pieces` or `whole` and `x3_xglRenderPaces` sums the pictures, logic frames and fields of each kind for the run report (`pacing` in `port/x3_run_report.c`).

The render step (`xglRenderMove`) draws the late passes in the original's order:

1. 3D effect records (`x3_sefDrawEffectRecords3D`) and the model library flush (`x3_pxyFlush`).
2. The glow callback (`x3_gifStateUpdateGlowCallback`).
3. The final packet callbacks (`xglRenderFinalPacket`): slot 2 for the echo blur (`gifState.c`), slots 7 and 18 for the screen filter (`filter.c`), slot 10 for the range indicator and slot 19 for message planes (`njPlane.c`, `databaseNatives.c`), slots 13 and 14 for the model library's entry group and frame copy, plus the battle overlay's slot (`ov02`) and the minigame's placed records (`ov04`).
4. Dirty model state (`x3_pxyStateConsumeDirty`) and the font queue (`x3_xglFontUpdateState`).
5. The global fade (`xglRenderGlobalFadeDraw`), drawn in `ZR_LAYER_POST` as one untextured sprite over the whole picture with depth test always passing and depth writes disabled whenever its alpha and colour are nonzero.
6. The capture of the finished picture (`X3_FRAME_CAPTURE_SHOWN`) and the screen adjust brightness pass (`xglRenderBrightnessDraw`). In the scaled mode the capture runs before brightness, so effects in the next frame read the unbrightened picture as they did before the console's stretch pass. In the page swap mode brightness is drawn into the picture before the capture.
7. The clock wait, counter updates, page swap (`x3_xglRenderSwapBase`), scaled-mode switch (`xglRenderScaledModeSwitch`), display and clear settings, `x3_frame_flip` and `x3_pxyResetAndDisablePending`.

The frame the game draws into is held by `port/x3_frame.c`. `x3_frame_current` opens one when none is open, requests screen-space reflections (`zr_frame_reflections`) for `video.reflections`, and records the clear last requested via `x3_frame_set_clear`. `x3_frame_flip` submits the frame, advances `flips`, `drawn` and (on a logic tick) `drawn_logic` and `logic_flips`, resets the draw anchor to `ZR_ANCHOR_CENTRE` and opens the next frame. `x3_frame_repeat` submits an empty frame so the previous picture stays on show while the open frame waits. A run's frame limit (`--frames`) counts `logic_flips`, so an automated run lasts the same game time at every frame rate.

## The logic frame

The option `video.frame_rate` can ask for more pictures per second than a loop's logic rate (60, 120 or higher, or `unlimited`). The base's step service cuts each rendered frame into one or two pieces of a logic frame, where a piece that starts a logic frame carries a tick ([threads, clock and float mode](../base/runtime.md)). Episode III connects to that service in `src/main/xgl_thread.c` and `src/main/step_loop.c`:

- On the program's turn, `x3_xglStepRound` tells the service how many fields a logic frame of the running loop lasts (`zstep_set_logic_length`, `x3_xglStepLoopFields` over `STEP_FIELDS_PER_LOGIC_FRAME` of 2: 1/2 in 60 Hz menus and movies, 2/2 in the field and battles, 4/2 in the event viewer's slow mode).
- Loops that end their frames with `x3_xglSleep` (movies and short helper waits) draw whole logic frames. At a frame rate above the loop's own, `x3_xglSleep` hands over the logic frame's picture and shows it again (`x3_xglRenderRepeat`, calling `x3_frame_repeat`) on every intermediate frame up to the one that holds the next logic frame's start.
- Loops that advance by pieces take them with `x3_xglStepPieces` / `x3_xglStepFrameBegin` and end each frame with `x3_xglSleepFrame` (carrying late fixed-rate time in `sLateMillionths` up to one logic frame, or measuring elapsed time when `video.frame_rate` is `unlimited`). Each runs its logic frame whole on the piece that starts one, and runs a draw run (`x3_StepDrawRun = 1`) with no logic time elapsed on every intermediate frame at `x3_StepReached` / `x3_StepShown`. At 1.0 the picture is the original's logic frame, and game state, logic frame counts and reports remain identical at every rate.

All primary loops advance by pieces:

- **Field (`src/main/gameLoop.c`).** `x3_Game` steps with `gameFieldFrameBegin` and `gameFieldDrawRun`, keeping model library frame settings (`x3_pxyFrameSettingsKeep` / `Again`) and studio cameras (`x3_xglStudioStepKeep` / `Show` / `Restore`). Intermediate pictures interpolate cameras, actor matrices and joint poses (`x3_XenoActorDrawAgainBegin`), player movement (`x3_playerStepShow`), movable map unit parts (`x3_mapUnitPartsStepShow`) and elevators (`x3_elevatorStepShow`). When a whole-frame loop takes over mid-frame, `x3_xglSleepFinish` and `x3_xglStepFinishRest` complete the logic frame with `x3_GameFieldDrawAgain`.
- **Character and E.S. battles (`src/ov02/battleMapRecord.c`, `src/ov02/robo_battle.c`).** Both `x3_battleSceneLoop` (`battleSceneDrawRun`) and `roboBattleMainLoop` step by pieces, replaying studio cameras, model library frame settings and actors between logic frames.
- **Events (`src/main/EventViewer.c`).** Event playback advances by pieces across camera, actor, lighting and effect tracks, snapping `x3_StepShown` to 1.0 on shot cuts so new camera angles appear immediately.
- **Logos, title, game over and synopsis (`src/ov01/logo.c`, `src/ov01/title.c`, `src/main/game_movie.c`).** Credit slides and title fade buffers step with `x3_StepLoopFrameBegin` through `x3_StepLoopFinish`, the title loop draws its background movie and cameras between logic frames with `x3_xglSleepFrame`, and the game over and synopsis loops step through `step_loop.c`.
- **HaKox (`src/ov04/minigame_main.c`).** The puzzle minigame steps by pieces, replaying studio cameras, actors and placed elements in its draw run without advancing physics, lifetimes or animation phases.
- **60 Hz menus (`src/main/padStatus.c`, `src/main/step_loop.c`).** The main menu (`mainMenu.c`), save screen (`saveScreen.c`), shop (`shopScreen.c`), battle result screen (`battleResultScreen.c`) and scene list (`sceneList.c`) use `x3_menuStepLoopFrameBegin`, `x3_menuStepLoopDrawRun`, `x3_menuStepLoopFrameEnd` and `x3_menuStepLoopLeave`, while Data Mode (`dataMode.c`) and narrations (`NarrEv.c`) use `x3_StepLoop*` directly. Moving values such as fades, list scroll positions and menu pulses register with `x3_StepShownMoved`, are interpolated on intermediate pictures by `x3_StepShownPut`, and restore their logic-frame values via `x3_StepShownTake` (`x3_StepShownLogical` / `x3_StepShownLogicalRead` supply exact logic values to control flow).
- **Battle HUDs and field UI (`src/main/hudScene.c`, `src/main/hudSequence.c`, `src/main/helpLine.c`, `src/main/keyGuide.c`).** The character and E.S. battle HUD render hooks (`x3_sceneDrawLayers`, `x3_sceneDispatchFrame`) run again on draw runs and interpolate gauges, counter boxes, fades and key guides between previous and current logic-frame snapshots. Help lines and key guides interpolate scroll offsets, draw limits and fades the same way.
- **SEF, SDV and screen shatter (`src/main/seft.c`, `src/main/sdv.c`, `src/main/sefLinkedObject.c`).** The render step replays SEF glow, 2D and 3D passes on every picture (`renderHookDrawsAgain` in `xgl_render.c`), interpolating effect positions and sizes by `x3_StepShown` while `sdv.c` skips frame-image advances on draw runs. `x3_sceneShatterTransitionUpdate` snapshots shard state before and after each logic tick so flying hexagonal shards interpolate smoothly between ticks.
- **Screen filters and fades (`src/main/filter.c`, `src/main/gifState.c`, `src/main/gifFade.c`, `src/main/xgl_render.c`).** `filter.c` takes a per-logic-frame snapshot (`FilterFrameSnapshot`, `FilterFixed4Snap`) of active filter slots, RNG state, wave scroll and CutIn dissolve cells so draw runs replay every active filter deterministically without mutating live slots or repeating state-0 captures, interpolating cross fades, wipes, mists, waves and dissolves by `x3_StepShown`. `gifState.c` replays `x3_gifStateDrawEchoBlur` and `x3_gifStateModeDraw` from a snapshot of `x3_gifStatus` and RNG state while interpolating `ratio`. `gifFade.c` (`x3_gifFadeFrameCallback`) snapshots and interpolates `x3_gGtestEffectFrames` while counting down once per logic frame. The render step keeps and replays other final-packet hooks and font draws (`x3_frame_keep_begin`, `x3_frame_keep_end`, `x3_frame_keep_replay`), interpolates the global fade colour (`xglRenderGlobalFadeShown`), holds model tracks, water updates and rotations on non-tick frames (`src/main/nml_model_set.c`, `src/main/pxy_packet_state.c`), and preserves the previous logic frame's picture buffer in `port/x3_page.c` and `port/x3_gs_page.c`.

`port/x3_step_audit.c` holds the developer's step checks:

- `X3_STEP_FREEZE=1` lets no time pass on frames without a tick and clears every frame to magenta (`0x80FF00FF`), exposing any draw run that omits or alters part of its logic frame's picture.
- `X3_STEP_POSE=1` logs pose mismatches across the nine tracked systems (camera, actor, player, map object, effect, event scene, interface, menu and effect object).
- `X3_STEP_DELAY_MS` sleeps for that many milliseconds on piece-paced frames to simulate a display running below the requested frame rate.

## Widescreen, anchors and model rendering

The original picture is 512 units wide (`ZR_GAME_WIDTH`), centred inside a wider picture (`x3_frame_picture_width`, `x3_frame_picture_extend`). When the width changes, `xglRenderPictureWidth` updates `x3_gRenderStateBlock.frame_width`, updates the studio cameras (`x3_xglStudioPictureWidth`) and marks a camera cut (`x3_frame_camera_cut`).

Interface code sets an anchor before drawing through `x3_frame_anchor_set` with one of the `ZR_ANCHOR_` values (`ZR_ANCHOR_LEFT`, `ZR_ANCHOR_RIGHT`, `ZR_ANCHOR_CENTRE`, `ZR_ANCHOR_SPAN`, `ZR_ANCHOR_FILL`, `ZR_ANCHOR_PICTURE`). Queued font draws store the active anchor per queue offset (`fontQueueAnchor` in `src/main/xgl_font.c`) and apply it again at flush time. An anchor has no effect at the original 512 width.

Screens that replaced the entire frame black the left and right sides of a wider picture via `x3_picture_black_sides` (`port/x3_picture.c`): the logos (`src/ov01/logo.c`), the title (`src/ov01/title.c`), movies (`src/main/moviePlayer.c`), the disc change, game over and synopsis screens (`src/main/game_movie.c`), and the Data Mode narrations (`src/main/NarrEv.c`).

The camera's clip volume (`x3_xglCameraViewScreen` in `src/main/xgl_camera.c`) caps the scaling width at 512 so ground triangles near the camera are not clipped on a wider picture. Screen effects that read picture pages (`port/x3_page.c`, `port/x3_gs_page.c`) draw with `ZR_ANCHOR_FILL` and scale as areas (`ZrState.area_scaled`) at raised internal resolution. Full-screen effect flashes and veils whose bounding box covers the original 512 x 448 picture are enlarged uniformly about the picture's centre (`effect_cover` in `port/x3_effect.c`) so they cover the wider sides without distortion.

The model library (`src/main/pxy_packet_state.c`, `src/main/nml_model_set.c`) submits model twins to the scene renderer ([scene renderer](../base/render-scene.md)). Each material receives its routine through `material_program` (`ZrMaterialProgram`), including lit, vertex-colour, highlight, environment-map and embossed routines (`ZR_MATERIAL_PROGRAM_EMBOSS`, though no Episode III model uses embossed materials). It also handles screen-sampled parts of style 6 (`screen_sampled_part`), flattened shadows (`flat_shadow_part`), soft outlines (`x3_pxyDrawSoftOutline`), water-reflection and glow work-page passes (`x3_pxyWorkPassOpen`), circle and projected shadows (replaced by dynamic shadow casters when `video.shadows` is `dynamic`), break-up triangles (`ZrBreakUp`) and direct queued draws (`x3_nmlModelDirectDraw`, `x3_nmlModelDirectPrimitives`).

## Start-up of the game logic

`x3_gameBootAndScreenLoop` (`src/main/control_entry.c`) prepares the system and then loops between the title and the modes it launches:

1. Stores `argc` and `argv`, calls `x3_BootDisplay` (an empty stub at the start of overlay 1) and runs `x3_InitializeSystem`, which allocates the game's fixed memory (`x3_memInit`) and initializes the file layer, sound driver, pads, memory card layer, geometry, render step, font, movie size and system state.
2. Opens the file layer (`x3_xglCdOpenDevice`), enters the scaled display mode and starts the movie player (`x3_xglRenderScaledBegin`), renders the first frame by hand with the studio cameras initialized between its steps (`x3_xglRenderFrame`, `x3_xglCdControlThread`, `x3_xglStudioInit`, `x3_xglStudioUpdate`), loads the master sound bank (`x3_seLoadMasterBank`, `snd\dat\Master.dap`) and confirms `OVERLAY_TITLE` (overlay 1) is loaded.
3. With `sound=`, runs the sound probe (`x3_sound_probe_run`) in place of the logos and title.
4. With `scene=`, skips the logos and title through `x3_boot_run_start_scene` (`port/x3_boot.c`): it sets `x3_gGameBootMode = 0` (the New Game state without the Episode II save prompt), requests the resident files (`x3_logoRequestResidentFiles`) and drains the read queue, loads `OVERLAY_BATTLE` (overlay 2) and calls `x3_boot_run_game`. Otherwise `x3_LogoFirst` (`src/ov01/logo.c`) runs the memory-card check and credit pictures.
5. With `test=`, runs one of the developers' test programs once before the first title screen (`x3_boot_run_test`, choosing from the launcher and 16 scenes in `port/x3_boot.c`).
6. Loops on the title screen: loads `OVERLAY_TITLE`, calls `x3_Title` (`src/ov01/title.c`), and dispatches on its return value (`TITLE_SELECT_`). `TITLE_SELECT_GAME` loads `OVERLAY_SESSION` (`OVERLAY_BATTLE`, overlay 2) and runs `x3_boot_run_game`. `TITLE_SELECT_DATA_MODE` loads `OVERLAY_SESSION` and runs `x3_dataModeRun`.

The play session is `x3_Game` in `src/main/gameLoop.c`. It sets `x3_gVsyncsPerFrame = 2`, runs the synopsis (`x3_synopsisShow`), resets the routine stack (`x3_gameRoutineStackReset`) starting with `x3_gameRuntimeFullReset` (which initializes the 18 MiB pool in upper memory, clears the CD read queue, resets XC name tables, reserves memory banks, starts the sound work sources and requests resident files), and loops frame by frame running the routine stack, music and sound cue updates, scene updates and scene display ([field](field.md)). When the HaKox puzzle minigame starts (`x3_minigameRun`), the game loads overlay 4 (`OVERLAY_MINIGAME`), runs `x3_minigameMainLoop`, reloads overlay 2, clears the render frame, restores sound work sources and field streams, and calls `x3_sceneSetupPair`.

## Game memory

The game's memory comes from the base's game memory module ([game memory](../base/memory.md)). `port/x3_memory.c` (`include/x3_memory.h`) replaces the console's fixed-address memory regions with one session scope (`x3 fixed memory`), allocated once in `x3_memInit`:

| Area | Original range | Size | Accessor | Used for |
| --- | --- | --- | --- | --- |
| Fixed window | `0x00980000` to `0x00A80000` | 1 MiB | `x3_memWindowAt` | Menu pool (`memPool.c`), field sound streams, movie list and caption PNG buffers, event viewer's four read buffers, battle action models and face cut-ins (`kaogura.c`), effect fixed buffers (`srs.c`), minigame sound buffer, synopsis pixels and disc check buffer |
| Upper memory | `0x00E00000` to `0x02000000` | 18 MiB | `x3_memUpperAt` | The `poolBlock.c` resource heap during a session (`x3_poolInit`), and scratch buffers before a session (title pictures at `0x00E00000`, title movie work area at `0x01400000`, master sound bank and synopsis table at `0x01F00000`) |
| Scratchpad | `0x70000000` to `0x70004000` | 16 KiB | `x3_memScratchpadAt` | A 64-byte-aligned static block shared by convention among callers that do not run at the same time |

Keeping the fixed window and upper memory inside the base's game memory range preserves the original's overlap rules and guarantees that every pointer inside them converts to a 32-bit reference (`zref_from_ptr`, `zref_to_ptr`). `PoolBlockTag` (`src/main/poolBlock.c`) stores its previous and next links as `zref` values so the header keeps its original `0x40`-byte size and alignment, and script values that name objects use references ([the script machine](script-machine.md)). The console's packet buffers (`0x00B00000`) are replaced by the render services, and the overlay slot (`0x00A80000`) holds code only.

Each overlay also has a `ZMEM_OVERLAY` scope (`x3_overlay_scope`) opened on demand. Loading another overlay closes the outgoing overlay's scope so all memory it allocated outside its data sections is returned immediately.

## Code overlays in one program

On the console an overlay was a program file (`OVnn.OVL`) loaded over the fixed slot at `0x00A80000`. Loading wrote its initialised data and cleared its zero-initialised data, discarding the previous overlay. The module builds the main program (`zohar_x3_main`) and all three overlays into one executable (`games/CMakeLists.txt`) and keeps the rule that one overlay is current at a time:

| Overlay | Constant | Unit | Role |
| --- | --- | --- | --- |
| 1 | `OVERLAY_TITLE` | `zohar_x3_ov01` | Boot display stub, memory-card check, logos (`logo.c`) and title screen (`title.c`). Embedded in the boot program and current at start |
| 2 | `OVERLAY_BATTLE` (`OVERLAY_SESSION`) | `zohar_x3_ov02` | Character and E.S. battles, kept loaded throughout the play session and Data Mode |
| 4 | `OVERLAY_MINIGAME` | `zohar_x3_ov04` | The HaKox puzzle minigame (`minigame_main.c`), loaded from `x3_minigameRun` and replaced by overlay 2 on exit |

Episode III has no overlay 3.

### Data sections and the snapshot

The build forces `include/x3_overlay_sections.h` into every source file of an overlay with `X3_OVERLAY` set to 1, 2 or 4. That header directs all writable initialised data of the overlay into `x3ov01d`, `x3ov02d` or `x3ov04d` and all zero-initialised data into `x3ov01b`, `x3ov02b` or `x3ov04b` (using `__DATA` segments on macOS and `$a`/`$m`/`$z` markers on Windows). `port/x3_overlay.c` reads the linker bounds of those sections.

`x3_overlay_init` copies each overlay's initialised section into a snapshot once before game code runs and marks overlay 1 current. `x3_overlay_load(n)` returns at once when overlay `n` is already current. Otherwise it closes the outgoing overlay's `ZMEM_OVERLAY` scope, copies the snapshot over the incoming overlay's initialised section, clears its zero-initialised section, increments its load count and sets `n` as current. `x3_xglCdLoadOverlay` (`src/main/xgl_cd.c`) tracks the loaded overlay number and calls `x3_overlay_load`. Cross-overlay calls from main code into overlay 2 or overlay 4 check `x3_gameLoopOverlayIsCurrent` (`src/main/gameLoop.c`) and log a warning on `x3.overlay` if the wrong overlay is loaded.

### Text cells

In `run` (`port/x3_module.c`), `x3_text_mount` fills every registered text cell before `x3_overlay_init` takes the overlay snapshots. Cells in an overlay's initialised data (such as `x3_gResultTimesText` and `x3_gResultScoresText` in `src/ov04/menus.c`) are therefore captured filled in the snapshot and restored filled on every reload. `x3_text_fill_range` (`port/x3_text.c`) can also refill cells in any address range after a reset.

### Functions for tests and panels

`x3_overlay_track_loads` keeps a copy of each overlay's writable data right after a load so `x3_overlay_changed_bytes` can count the bytes modified since then and report the first changed offset. `x3_overlay_load_count`, `x3_overlay_current` and `x3_overlay_sizes` serve tests and the debug panels.

## Game arguments

The game arguments (`scene=`, `debug=`, `test=`, `sound=`, `battle=`, `effect=`, `end=` and the battle keys) are read once at session start in `port/x3_boot.c`. [Automated runs of Episode III](automated-runs.md) describes each argument in full.

## Limits

- The program starts at overlay 1 and the logos. A place can be entered directly with `scene=`, which requests resident files, loads overlay 2 and starts with the New Game state.
- Overlay data is reset on every switch as on the console, while code stays linked in the program.
- Movies and short helper waits run whole logic frames through `x3_xglSleep` and repeat frames when `video.frame_rate` exceeds their logic rate.

## How it is checked

`tests/test_x3_boot.c` checks place number parsing, the 17-slot table of developers' test programs, argument parsing (`debug=1`, `test=`, `scene=`, `end=1`), the boot sequence of `scene=` (resident files, overlay 2, `x3_Game`, session count) and the `end` section of the run report using stand-ins for the game with no game data needed. Program-level checks run the game headless with `--frames` and `--report` and inspect the report ([automated runs](automated-runs.md)).

`tools/suite/step_determinism.py` verifies frame-by-frame picture determinism (`--picture-hashes`) and final game memory hashes (`--state-hash`) under GPU load across Episode III's scene groups: `x3` (`x3-field`, `x3-event`, `x3-battle`, `x3-shadows`, `x3-title`) and `x3-all` (adding `x3-outputs`, a 240 fps battle run with `--capture-outputs`). At high frame rates (`--rate 120` or `240`), `--step-scan` (`ZOHAR_STEP_SCAN=1`) fails if any moving model or camera updates only at the logic rate, `--check-pose` (`X3_STEP_POSE=1`) fails on any end-of-logic-frame pose mismatch across tracked step systems, and `--check-freeze` (`X3_STEP_FREEZE=1`) verifies that every intermediate picture of a logic frame hashes identically when sub-frame time is frozen (`--compare-default` and `--all-checks` also compare final logic frames and memory against the default 30 Hz run).
