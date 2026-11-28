# Glossary

The glossary gathers the terms of the whole documentation in one place, each with a short definition and a link to the page that explains it. Terms of the base, the code shared by every game, and terms of every game are listed together. An entry says when a term belongs to a specific episode only, and words with more than one meaning say each one.

[← Back to the index](README.md)

[#](#symbols-and-numbers) · [A](#a) · [B](#b) · [C](#c) · [D](#d) · [E](#e) · [F](#f) · [G](#g) · [H](#h) · [I](#i) · [K](#k) · [L](#l) · [M](#m) · [N](#n) · [O](#o) · [P](#p) · [R](#r) · [S](#s) · [T](#t) · [U](#u) · [V](#v) · [W](#w) · [Z](#z)

## Symbols and numbers

**`.max` file**: A single save folder of the console packed into one file compressed with LZARI. The program reads it and never writes it. See [Saves](base/saves.md#single-save-files).

**`.psu` file**: A single save folder of the console packed into one uncompressed file, keeping the console's file modes and times. See [Saves](base/saves.md#single-save-files).

## A

**Action (debug)**: See **Debug action**.

**Action (input)**: The name and label that a game gives a control of the logical pad, used by the settings file and the remapping screen. Not to be confused with a **Debug action**. See [Input](base/input.md#sources-controls-bindings-and-profiles).

**Action stock**: In Episode I, the short queue of battle units that act next, at most four and at most half the fighters, refilled from the wait counts. See [Battle](x1/battle.md#who-acts-next).

**Actor**: In Episode I, one of the 64 skeleton-animated entities of the field: the player, party members, people, enemies, faces and props. See [Field and maps](x1/field.md#actors).

**ADPCM block**: The 16-byte unit of sample data of the voice bank: 28 samples of 4 bits each, coded as differences from a prediction, with flags that steer looping. See [Audio](base/audio.md#sample-data).

**Anchor**: A 32-bit id stored in a record of an input recording to mark that the game reached a named point in that frame, used to line a recording up with events of the game. See [Input](base/input.md#record-and-replay) and [Automated runs](guide/automated-runs.md#the-recording-format).

**Archive group**: In Episode I, one of the three runs of sectors on the disc that hold the game's data files, split into a directory piece and data pieces. See [Disc conversion](x1/conversion.md#the-archives).

**Arming (pick tool)**: Switching the pick tool so that a plain click on the picture picks, without Ctrl. See [Debug tools](guide/debug-tools.md#picking-with-the-mouse).

**ARX**: In Episode I, the game's packed file format: a table of 30 frequent words and a bit stream that codes each word as a table index or a literal. The converter expands these files when it writes the main pack. See [Disc conversion](x1/conversion.md#the-packed-format).

**Assertion kinds**: The three kinds of failed assertion: invariant (a broken rule of the program, which stops it), limit (a size of the original exceeded) and original defect (a known defect of the original triggered). Only an invariant stops the program. See [Logging](base/logging.md#assertions).

**Audio device**: The part of the audio module (`za`) that hands the voice bank's output to the system's sound output and counts the sound played. See [Audio](base/audio.md#the-audio-device).

**Audio metric**: The comparison of `zaudcmp`: two recordings, aligned by their level envelopes, compared by level envelope, third-octave spectrum and timing of note onsets. See [Data packs and tools](guide/data-packs-and-tools.md#zaudcmp).

**Auxiliary target**: An off-screen render target of a size the game chooses, with its own depth and mask, that a stretch of a frame's draws goes to and that later draws can sample as a texture. See [Rendering (zr)](base/render.md#what-a-game-draws-in-one-logic-frame).

## B

**Base**: The game-agnostic code under `base/` that every game module stands on: memory, threads, files, settings, input, sound, rendering, movies, saves, disc reading and the debug panels. It is built as the static library `zohar_base` with plain C headers in `base/include/zohar/`. See [The base](base/README.md#why-there-is-a-base) and [Project Zohar documentation](README.md#how-the-port-is-put-together).

**Base colour output**: One of the extra outputs: per pixel, the colour of the surface before lighting, through the draw's texture function, with alpha 1 where a surface wrote it. See [Per-pixel outputs and the frame before](base/render-outputs.md#the-four-outputs).

**Baton**: The token the cooperative threads pass to each other. Only the thread that holds it runs. See [Threads, clock and float mode](base/runtime.md#cooperative-threads).

**Battle file areas**: In Episode I, the fixed-size areas into which a battle reads models and motions, laid one behind the other as on the console, so that an oversized file runs into the next area as it did there. The setting `game.x1.limit.battle_file_areas` gives every area room for the largest file of its kind. See [Battle](x1/battle.md#file-areas-in-game-memory).

**Battle pilot**: In Episode I, a player for unattended runs that reads a battle's records and presses the buttons for the party (heals, revives, guards, attacks). It is turned on with the battle key `pilot=1`. See [Battle](x1/battle.md#the-battle-pilot) and [Automated runs of Episode I](x1/automated-runs.md#starting-a-battle).

**Battle sweep**: In Episode I, the tool `tools/sweep/x1_battle_sweep.py`, which runs every battle definition of the game, or the battles the story reaches, with a fixed input policy and sums up how each ended. See [Automated runs of Episode I](x1/automated-runs.md#battle-sweep-x1_battle_sweeppy).

**Binding**: A link from one input source (a key, a button, half of an axis) to one control of the logical pad, with an optional threshold and dead zone of its own. See [Input](base/input.md#sources-controls-bindings-and-profiles).

**Bytecode**: The instructions inside the methods of a class file, a subset of the Java virtual machine instruction set. The base module `zbc` decodes them for listings and scans. See [Script bytecode and script inspection](base/bytecode.md#the-instruction-set).

## C

**Camera cut**: A frame in which what a camera shows does not follow on from the frame before: a jump, a switch of cameras, a new place or battle, a hidden picture. The game counts the cuts it knows, and the scene renderer also treats a turn over 60 degrees, a move of the camera's jump distance or a zoom by a quarter as one. After a cut there is no motion. See [Per-pixel outputs and the frame before](base/render-outputs.md#camera-cuts).

**Camera record**: The `ZrViewCamera` of a scene view: the camera's view matrix and position, field of view, aspect, guard band, near and far planes, a stable camera id and the game's cut count, with the view and the projection apart. See [The scene renderer (zr_scene)](base/render-scene.md#views-and-draw-items).

**Camera zone**: In Episode I, a triangle of a separate mesh under the walk floors of a map that selects one of 33 field camera definitions while the player stands over it. See [Field and maps](x1/field.md#the-collision-and-layout-file).

**Capture slot**: One of five textures into which a frame copies the game picture at some point, so that effects can draw it back over the picture. See [Rendering (zr)](base/render.md#what-a-game-draws-in-one-logic-frame).

**Capture suite**: See **Reference capture suite**.

**Card image**: A copy of a whole memory card of the console, page by page, with or without the spare areas that hold its error correction codes. Saves of Episode I can be imported from one and exported to one. See [Saves](base/saves.md#card-images) and [Saves of Episode I](x1/saves.md#importing-and-exporting-console-saves).

**Class file**: The compiled form of a Java class. The games carry their event logic as class files that the script machine of each game module runs. See [Script bytecode and script inspection](base/bytecode.md#why-the-base-decodes-bytecode).

**Code overlay**: A part of a game's program that the console loaded on demand into one shared address range (`ov01` and so on). Episode I has five, all linked into the program, with the rule kept that only one is current. Not to be confused with the **Debug panels**, which the code calls the overlay. See [Episode I](x1/README.md#what-the-game-is-made-of) and [Start-up, the frame and code overlays](x1/start-up-and-code-overlays.md#code-overlays-in-one-program).

**Combination**: A binding of two sources held together, such as a modifier key and a key, two gamepad buttons, or a button and a trigger. It presses its control only while both are held. It is written `A&B` with the held source first. See [Input](base/input.md#sources-controls-bindings-and-profiles) and [Running the program](guide/running.md#the-remapping-screen).
**Collision and layout file**: In Episode I, the `.id` file of a map: walk floors with wall and script attributes, camera zones, entrances and event triggers, read as it lies on the disc. See [Field and maps](x1/field.md#the-collision-and-layout-file).

**Compile policy for game logic**: In Episode I, the compiler options that every library of the game logic is built with (`zohar_x1_flags`), each keeping one assumption of the console true or turning a pointer size mistake into an error. See [Episode I](x1/README.md#the-compile-policy-for-game-logic).

**Console**: The PlayStation 2, the machine the three games were released for. The pages say "the console" and speak of its graphics chip, sound chip, vector unit and memory card. See [Project Zohar documentation](README.md).

**Console float rules**: In Episode I, the ways in which the console's float units differed from IEEE arithmetic (rounding toward zero, no infinity or NaN, saturation, an adder without guard bits), written down in `games/x1/include/zgs_console_float.h`. See [Math](x1/math.md#the-consoles-float-units).

**Content hash**: The XXH3-128 hash of an entry's uncompressed data, kept in the pack index and used to verify the entry. See [Packs and the file system](base/files.md#writing-a-pack).

**Content key**: The 16-byte (128-bit) hash of a source asset under which its twin is stored, written as 32 hexadecimal digits. Files with the same key share one twin. See [Packs and the file system](base/files.md#twins) and [Disc conversion](x1/conversion.md#the-render-pack).

**Context (render)**: The `ZrContext` that owns the graphics device, the game targets, the capture slots, the auxiliary targets and the render thread. See [Rendering (zr)](base/render.md#the-context-and-its-frames).

**Control**: One thing on a logical pad that can be driven: one of the sixteen buttons or one direction of a stick. See [Input](base/input.md#sources-controls-bindings-and-profiles).

**Control profile**: The player's whole layout of controls: a named set of keyboard bindings, gamepad bindings, per-model bindings and stick settings, chosen for all games or for one game. The program makes the profile `default`. The code calls it an input scheme. Not to be confused with an **Input profile**. See [Input](base/input.md#profiles-and-program-controls) and [Running the program](guide/running.md#profiles).
**Converter**: The tool `zconv` (also run from the launcher) that reads the user's disc once, checks that the game module knows it and writes the main pack and the render pack. See [Project Zohar documentation](README.md#how-the-port-is-put-together) and [Disc conversion](x1/conversion.md).

**Cooperative thread**: One of a game's threads, run by the base so that exactly one runs at a time and control passes only when it yields. The threads of Episode I's script machine are a separate thing, see **Script thread**. See [Threads, clock and float mode](base/runtime.md#cooperative-threads).

**Core**: A group of 24 voices of the voice bank with its own switches, master volume and reverb. Core 0 feeds core 1. See [Audio](base/audio.md#the-signal-path).

**CSO, ZSO, CHD**: Compressed disc image formats used by emulators. CSO blocks use deflate, ZSO blocks use LZ4, and CHD is read with libchdr. See [Disc images](base/disc.md#compressed-images).

**Current overlay**: In Episode I, the one code overlay whose data is valid at a given moment. Loading another restores that overlay's initialised data from its snapshot and clears its zero-initialised data. See [Start-up, the frame and code overlays](x1/start-up-and-code-overlays.md#code-overlays-in-one-program).

## D

**Damage script**: In Episode I, the think program an enemy runs when an action hits it. It receives the kind of action, the technique and the slot used. See [Battle](x1/battle.md#playing-an-action).

**Data pack**: A `.zpk` file, the project's own container: entries addressed by a game path or a content key, stored in independently compressed chunks with a content hash each. Its kind is main, render, project or override. See [Packs and the file system](base/files.md#why-packs) and [Data packs and tools](guide/data-packs-and-tools.md#the-packs-a-session-reads).

**Data set**: The data of a disc release of a game. The converter recognises a disc by its structure (the release its boot program names, archives that open and parse, the files the code needs) and names its data after a catalog of known variants, such as SLUS-20469 or Undub v1.0b; data the catalog does not name are untested and converted all the same. Every save slot records the program its save block belongs to, the label of the release's program, so that variants of one program share their saves. A slot of another program is kept but not read. See [Disc conversion](x1/conversion.md#identification) and [Saves](base/saves.md#slots-and-stores).

**Debug action**: A named request with typed parameters (`speed.step frames=10`), given as one line of text from a panel's button, the Console panel or `--debug-action`, queued and run by the game at a safe point. Anything a panel does can be scripted this way. See [Debug panels (zdbg)](base/debug.md#actions) and [Debug tools](guide/debug-tools.md#debug-actions).

**Debug content registry**: The one registry per process where the program and the game declare panels, layouts, actions, watch values and detectors. See [Debug panels (zdbg)](base/debug.md#the-registry).

**Debug geometry**: Lines and triangles in picture pixels that the renderer draws over the shown picture with a depth test against the frame's depth, so that the scene in front hides them. See [World drawing, free camera, picking and render views](base/debug-world-tools.md#on-top-or-hidden-by-walls).

**Debug panels**: The windows of figures and controls that F1 shows over the game picture, drawn over the presented picture and never into the game picture. The code calls them the overlay (`zdbg_overlay`, `--overlay`), and the object that holds them the overlay object. See [Debug panels (zdbg)](base/debug.md) and [Debug tools](guide/debug-tools.md#showing-the-debug-panels).

**Defect register**: The list a game module keeps of the defects and limits of the original that it has met (`games/x1/ORIGINAL_DEFECTS.txt` for Episode I). Each entry has an id, says where the behaviour is, what the original does, what a player sees and what the game module does, and falls into one of four classes. `check_defect_register.py` checks it against the code. See [About the project](about.md#fidelity), [Options and the defect register](x1/options-and-defects.md#the-register) and [Automated checks](guide/checks.md#the-defect-register-check).

**Detector**: A check that runs once per main turn, while the game's threads are parked, reads the program or the game and reports what it finds as a problem without changing the game: slow frames, sound running dry, memory that keeps growing, and for Episode I a stalled scene or a fall out of the map. See [Problems, detectors, stand-ins and the run report](base/problems-and-reports.md#detectors), [Reporting a problem](guide/reporting-problems.md#what-the-program-watches) and [Debug tools of Episode I](x1/debug-tools.md#detectors-and-watch-values).

**Deterministic run**: See **Step mode**.

**Developer tools (of Episode I)**: In Episode I, the field debug menu, the script debug menu, the debug pages and the test programs that the game contains and the released game never opens. The setting `game.x1.debug.menus` or the game argument `debug=1` opens them. See [Debug tools of Episode I](x1/debug-tools.md#part-1-the-games-own-developer-tools).

**Device layer**: The lowest layer of the rendering module (`zr_gpu`), the only code that includes the graphics library. It rasterises screen-space vertices with states described in the console's terms. See [The device layer (zr_gpu)](base/render-device.md).

**Disc image**: A file that holds the sectors of a disc, plain or compressed (CSO, ZSO, CHD). Only the converter reads disc images. See [Disc images](base/disc.md#what-the-module-reads).

**Disc tag**: A number on each pack entry that says which disc of a multi-disc game it belongs to, 0 for entries common to every disc. See [Packs and the file system](base/files.md#disc-tags).

**Draw item**: One block of an entered model in one pass, handed by a game's model library to the scene renderer, with its item key, role, world matrix and light set beside what the vertex stage needs. See [The scene renderer (zr_scene)](base/render-scene.md#views-and-draw-items).

**Drawing scope**: A stretch of a game's drawing code where it sets up its camera for drawing the world, and where it draws with the free camera's pose instead while that is on. The entries of models stay outside it, so they keep the game camera. Episode I marks it with `x1_freecam_scope_begin` and `x1_freecam_scope_end`. See [World drawing, free camera, picking and render views](base/debug-world-tools.md#what-a-game-must-provide) and [Debug tools of Episode I](x1/debug-tools.md#the-free-camera-in-the-games-drawing).

**Drawing space**: The coordinate space of the draws into a target, 512 x 448 for the game target, which the device maps onto the target's pixels whatever their number. See [The device layer (zr_gpu)](base/render-device.md#textures).

**Driver tick**: In Episode I, the sound driver's periodic pass, run every 96 output frames at 48 kHz inside the mix where the console's timer called it every 2 ms. See [Sound](x1/sound.md#the-tick-is-sample-time).

## E

**Effect pool**: In Episode I, the memory that the effect files are read into, one allocation of a process-wide scope of game memory. See [Effects](x1/effects.md#the-effect-pool).

**Effect probe**: In Episode I, the game argument `effect=`, which plays battle effects or techniques one after another inside a `battle=` battle for captures and logs. See [Effects](x1/effects.md#reports-detectors-and-the-effect-probe).

**Effect scheduler**: In Episode I, one running effect, placed in the world, with a frame counter and up to 32 effect slots that start lines. See [Effects](x1/effects.md#the-effect-model).

**Effect script**: In Episode I, the command scripts of battle effects: registers, branches, waits and commands that start schedulers, projectiles and movies in step with the battle. See [Effects](x1/effects.md#how-an-effect-starts).

**Encounter record**: In Episode I, the part of `GameLoopState` that a field enemy fills when it touches the player: how the two met, the monster set and the event flags of the battle to start. See [Field and maps](x1/field.md#field-enemies).

**End flag**: A per-voice bit of the voice bank, set when the voice finishes a block that carries the end flag. Sound drivers read it to tell when a voice is free. See [Audio](base/audio.md#playing-a-voice).

**English debug labels**: In Episode I, a compiled-in table that pairs each Japanese label of the developer tools with an English one, used when the setting `game.x1.debug.english` is on. See [Text](x1/text.md#english-labels-of-the-developer-tools).

**Envelope**: The curve that shapes a voice's loudness over time (attack, decay, sustain, release), given per voice by two 16-bit words in the sound chip's layout. See [Audio](base/audio.md#envelopes-and-volumes) and [Sound](x1/sound.md#the-path-of-a-sound).

**Episode I, II, III**: The three Xenosaga games that Project Zohar ports: *Der Wille zur Macht*, *Jenseits von Gut und Böse* and *Also sprach Zarathustra*, with the module ids `x1`, `x2` and `x3`. See [Project Zohar documentation](README.md) and [Episode I](x1/README.md).

**Error code (ZError)**: The negative value a base function returns on failure, such as `Z_ERROR_NOT_FOUND` or `Z_ERROR_CORRUPT`. Success is `Z_OK` (0). See [Common definitions](base/common.md#error-codes).

**Event trigger**: In Episode I, a pair of locators marking a line, circle or square on a map. When the player meets it, the scene's script receives `KickEvent` with the pair's number. See [Field and maps](x1/field.md#the-collision-and-layout-file).

**Exit reason**: The value a game's `run` returns, which becomes the session's exit status: quit, back to the launcher (defined but unused) or error. See [The game module interface](base/game-module.md#exit-reasons).

**Extra outputs**: Per-pixel images that the draws of the game target write beside the picture, describing the surface each pixel shows: motion, normal, base colour and id. Only draws that write depth write them. See [Per-pixel outputs and the frame before](base/render-outputs.md).

## F

**Family (vertex program)**: A group of vertex programs of a model library that share a purpose, such as skinned blocks, point lights or the drop shadow. See [The scene renderer (zr_scene)](base/render-scene.md#families-and-variants).

**Field**: A word with two meanings. In the base it is a **Display field**, a half-picture of the display and the unit of game time. In Episode I it is also the part of the game where the player walks through places, run by the **Field loop**. See [Threads, clock and float mode](base/runtime.md#the-frame-clock) and [Field and maps](x1/field.md).

**Field gate**: In Episode I, the point in the field's frame where the field itself would let the pause screen or the main menu open. Debug actions that change the game wait for it, so no script, window or load is cut short. See [Debug tools of Episode I](x1/debug-tools.md#tester-panels-and-actions).

**Field loop**: In Episode I, the loop `x1_Game` that runs a play session while a map is on screen. Free control, scripted events, the pause screen, the debug menus and the hand-over to battles are its modes. See [Field and maps](x1/field.md#the-field-loop).

**Field rate**: The rate of display fields at which the game, its sound and its pictures run: the console's 59.94 fields per second, or exactly 60, chosen with `video.field_rate`. See [Running the program](guide/running.md#timing).

**File layer**: In Episode I, the game's file reading code (`src/main/xgl_cd.c`), with synchronous and queued reads, completion events and streams, reading the mounted packs. Not to be confused with a **Layer** of the file system. See [Files and resources](x1/files-and-resources.md#the-file-layer).

**Float mode**: The processor mode in which game code runs: rounding toward zero and tiny values flushed to zero, as on the console's processor. Every cooperative thread enters it with `zrt_float_mode_enter`. See [Threads, clock and float mode](base/runtime.md#float-mode) and [Math](x1/math.md#the-float-mode-of-the-game-threads).

**Floor script**: In Episode I, a walk floor triangle whose attribute carries a script number. While the player stands on it, the stage script's `entered` method runs. See [Field and maps](x1/field.md#the-collision-and-layout-file).

**Folder card**: An emulator's virtual memory card kept as a folder on the host, one subfolder per save. See [Saves](base/saves.md#folder-cards).

**Forced header**: In Episode I, `games/x1/include/x1_port.h`, placed in front of every file of the game logic with `-include`: the host's C library, fixed 64-bit types, 32-bit shifts with the console's rule, the overlay call macro and replacements of runtime library functions. See [Episode I](x1/README.md#the-forced-header).

**Frame clock**: The runtime clock that makes each logic frame last the display fields it asks for, on a grid of field boundaries. See [Threads, clock and float mode](base/runtime.md#the-frame-clock).

**Free camera**: A debug view of the game's world from any place, flown with mouse, keyboard or gamepad (F9). It changes only the drawing while the game keeps its own camera, and it is refused while an input recording is made or replayed. See [World drawing, free camera, picking and render views](base/debug-world-tools.md#the-free-camera) and [Debug tools](guide/debug-tools.md#the-free-camera).

## G

**Game argument**: A `KEY=VALUE` given to the program with `--game-arg` and read by the game module itself, which chooses where a session starts or what it does. Episode I takes `scene=`, `battle=`, `test=`, `sound=` and others. See [Automated runs](guide/automated-runs.md#game-arguments) and [Automated runs of Episode I](x1/automated-runs.md#game-arguments).

**Game memory range**: The single address range, 512 MiB by default, that a session reserves first and from which all game code allocates, asked for at the same fixed address in every run. See [Game memory](base/memory.md#the-range).

**Game module**: The code of one game under `games/<id>/`, linked into the program and known to it through one game module descriptor. See [The game module interface](base/game-module.md).

**Game module descriptor**: The constant `ZGameModule` structure through which the program knows a game: id, label, discs, main pack name, run function, options, controls and optional hooks. See [The game module interface](base/game-module.md#the-descriptor).

**Game speed**: The program's control that runs the game slower or faster, pauses it between logic frames or lets it run a given number of frames, without the game knowing. See [Threads, clock and float mode](base/runtime.md#game-speed).

**Game target**: The texture a frame draws into, the picture the game sees as its frame buffer. See [Rendering (zr)](base/render.md#the-context-and-its-frames).

**GameLoopState**: In Episode I, the record of a play session: mode, game flags, current scene, map and entrance, camera mode, fades, the encounter record and the draw callbacks. See [Field and maps](x1/field.md#the-field-loop).

**Gamepad model**: The stable name of a gamepad model, `pad-VVVV-PPPP` from its vendor and product ids, under which a model's input profile is kept. See [Window, events, time and pacing](base/platform.md#gamepads).

**Gamepad rule**: The rule by which a logical pad takes a gamepad: `auto`, `none` or a gamepad model id. See [Input](base/input.md#devices-and-pads).

## H

**Generated layer**: The pack the program builds from a set of active mods and mounts above them: the containers recomposed from the mods' members, the files imported from their editable forms and the twins of the files they change. Kept in `data/<game id>/modcache/` under a name made from the mods and the game's packs. See [Mods](base/mods.md#the-generated-layer).

**Hang watchdog**: A thread that notices when the main turn has not come for a while (ten seconds by default), logs and reports what the stuck thread was doing, and ends a stuck process that was asked to end, with exit status 3. Hang reports are off in deterministic runs. See [Threads, clock and float mode](base/runtime.md#the-hang-watchdog) and [Reporting a problem](guide/reporting-problems.md#the-hang-watchdog).

**Held for the run**: The state of an option set from the command line: its value applies to this run, and the settings file keeps the value from before. See [Settings](base/settings.md#values-for-this-run-only).

## I

**Id output**: One of the extra outputs: per pixel, the item key of the surface's draw item as two 32-bit words, low word first, 0 where no surface wrote it. See [Per-pixel outputs and the frame before](base/render-outputs.md#reading-the-outputs).

**Include rules**: The rules `tools/ci/check_includes.py` enforces on include lines to keep the base, each game module and the graphics library apart. The two boundary rules are that the base never includes a game module's header and that a game module never includes a third-party header. See [The base](guide/checks.md#the-include-rules) and [Automated checks](guide/checks.md#the-include-rules).

**Input profile**: The bindings and tuning of one kind of device: the keyboard profile (keys, mouse buttons, the wheel), the gamepad profile, or the profile of one gamepad model. See [Input](base/input.md#sources-controls-bindings-and-profiles) and [Running the program](guide/running.md#profiles).

**Input recording**: A `.zrec` file with the latched pad states of both controller ports, one record per logic frame, which `--replay` plays back in place of the devices. See [Input](base/input.md#the-recording-file) and [Automated runs](guide/automated-runs.md#input-pads-at-rest-or-a-recording).

**Interface string**: A word or sentence of the program's interface, looked up by a stable key, with an English text built in and translations from language files. See [Interface strings](base/strings.md#keys-and-english-texts).

**Internal resolution**: The size in pixels of the game target, set with `video.resolution`: the console's 512 x 448 by default, or another 4:3 size or the size of the picture's place in the window. Every draw is rasterised at that size while the game keeps drawing in the 512 x 448 drawing space. See [Rendering (zr)](base/render.md#internal-resolution) and [Running the program](guide/running.md#internal-resolution).

**IPU**: The console's picture stream format: intra-coded MPEG-2 pictures without sound, starting with the text `ipum`. See [Movies](base/video.md#formats) and **Picture stream**.

**ISO 9660**: The standard file system of data discs, which the games' DVDs use. See [Disc images](base/disc.md#what-the-module-reads).

**Item key**: The 64-bit value a game gives each draw item that names the block's geometry across frames: the same block of the same object has the same key in every frame, whatever else enters, leaves or is culled. The base pairs the items of two frames by it, and the pick tool asks the game what it names. Episode I builds it from the owner's kind and number, a generation, the parent link, a copy number and the block. See [The scene renderer (zr_scene)](base/render-scene.md#views-and-draw-items) and [Rendering](x1/rendering.md#keys-of-model-entries).

**Item role**: What a draw item's draws are to the scene: the main draw of a surface, its depth pre-pass, a redraw of a surface over itself, a shadow made of geometry, or a draw into an auxiliary target. Readers of the scene take each surface once, from its main item. See [The scene renderer (zr_scene)](base/render-scene.md#views-and-draw-items).

## K

**Key light**: The directional light of a light set whose direction a game's own shadows follow. In Episode I it is light 0. See [The scene renderer (zr_scene)](base/render-scene.md#the-light-table).

**Key on, key off**: Starting a voice from its sample start, and moving a playing voice into the release phase of its envelope. See [Audio](base/audio.md#playing-a-voice) and [Sound](x1/sound.md#the-path-of-a-sound).

**Key track**: In Episode I, a list of keys (a frame and a value) that an effect particle or line interpolates as it ages, for colour, alpha, size, direction, speed and more. See [Effects](x1/effects.md#the-effect-model).

**Known data set**: See **Data set**.

## L

**Language file**: A TOML file `lang/CODE.toml` that translates interface strings by key. See [Interface strings](base/strings.md#the-language-file-format).

**Latch**: The step, once per logic frame, in which the input module (`zi`) computes the pad states that the game reads until the next latch. Recording and replay happen there. See [Input](base/input.md#from-device-events-to-a-pad-state).

**Late frame**: A logic frame whose wait began after its deadline, which then ends at the next field boundary. Distinct from a slow frame, whose own work exceeded its budget. See [Threads, clock and float mode](base/runtime.md#what-the-clock-reports).

**Launcher**: The window the program opens without `--game`: it lists the linked games, converts a disc, imports saves, holds the settings and starts each game as a session in a new process. See [Running the program](guide/running.md#the-launcher) and [The base](base/game-module.md#one-session-one-process).

**Layer**: A word with several meanings. In the file system, one version of a file in the mount stack, opened by depth with `zfs_open_layer` so that a reader can merge a mod's file with the file below it. For the others see **Layer (frame)**, **World layer**, **File layer** and **Device layer**. See [Packs and the file system](base/files.md#layers).

**Layer break**: The first sector of the second layer of a dual-layer disc image, where the second volume starts. See [Disc images](base/disc.md#two-layer-discs).

**Layer (frame)**: One of four kinds of drawing that every draw of a frame belongs to: the scene, world effects, the interface, or a pass over the whole picture. The game marks them with nested begin and end calls, and the marks change no pixel. See [Rendering (zr)](base/render.md#layers).

**Layout (debug panels)**: A named set of debug panels that the Layout menu or the action `base.layout` opens together, such as "tester" and "performance", and "scripts" for Episode I. See [Debug panels (zdbg)](base/debug.md#panels) and [Debug tools](guide/debug-tools.md#layouts).

**Layout file**: The file (`debug_layout.ini` by default, or `--debug-layout`) that keeps the places, sizes and open state of the debug panels from one session to the next. See [Debug tools](guide/debug-tools.md#the-layout-file).

**Light table**: The light sets of a frame as the game holds them in the world, each entered once and numbered, which draw items name and readers of the scene can take from the last frame. The vertex stage does not read it. Per-pixel lighting does. See [The scene renderer (zr_scene)](base/render-scene.md#the-light-table).

**Lighting record**: What the fragment program of per-pixel lighting needs for the draws of one item and material: light directions, point light positions, colours, material and specular colours and the camera position (`ZrGpuLighting`). See [The scene renderer (zr_scene)](base/render-scene.md#where-the-light-is-evaluated).

**Line (effect)**: In Episode I, an emitter of the effect library: a volume, a rate, a life and key tracks that its particles follow. See [Effects](x1/effects.md#the-effect-model).

**Line blend**: The console's mix of the picture with a copy of itself moved by one line, reproduced at presentation only. See [Rendering (zr)](base/render.md#presentation).

**Linear allocator**: A bump allocator in a scope of game memory that hands out memory by moving a pointer and is reset to an earlier mark as a whole. See [Game memory](base/memory.md#linear-allocators).

**Locator**: In Episode I, a point with a facing angle in a map's collision and layout file, used for entrances, event triggers and placements. See [Field and maps](x1/field.md#the-collision-and-layout-file).

**Log channel**: A named source of log messages with its own level, such as `pack`, `session` or `x1.boot`. See [Logging](base/logging.md#channels-and-levels).

**Logic frame**: One step of the game: input read, game state advanced, one frame of drawing built. The frame clock makes it last the display fields the game asks for. See [The base](base/README.md#the-threads-of-a-session).

**Logical pad**: One of the two controllers the games poll, with the layout of the console's controller (sixteen buttons and two sticks), built by the input module from the host's devices. See [Input](base/input.md#the-logical-pad).

## M

**Main pack**: The data pack `data/<id>/main.zpk` that the converter writes from the user's disc, holding every data file of the game's archives under its game path. Packed files are expanded, and every other file keeps the bytes the disc holds. See [Data packs and tools](guide/data-packs-and-tools.md#the-main-pack) and [Disc conversion](x1/conversion.md#the-main-pack).

**Main turn**: The turn the program's main thread takes at the end of each round while every game thread waits. The program handles window events, input, the debug panels, waiting debug actions and captures there. See [Threads, clock and float mode](base/runtime.md#rounds-and-the-main-turn) and [Start-up, the frame and code overlays](x1/start-up-and-code-overlays.md#the-four-threads).

**Map object (uwamono)**: In Episode I, a map unit with game rules: an item box, a save or shop symbol, a trap, a breakable part. The code calls them uwamono. See [Field and maps](x1/field.md#map-units-and-map-objects).

**Map unit**: In Episode I, one of the 64 records for the parts of a scene that are not actors (doors, boxes, lifts, monitor screens, movable parts of the map model), driven by the `Unit` natives. Not to be confused with a **Unit** of a game's program. See [Field and maps](x1/field.md#map-units-and-map-objects).

**Mask bit**: The top bit of each pixel's alpha in the console's frame buffer, which draws can set, clear and test. The renderer keeps it in the stencil buffer. See [Rendering (zr)](base/render.md#depth-the-mask-and-alpha).

**Matrix stack**: In Episode I, the ring of 32 matrices with a current matrix through which the game builds its transforms (`x1_xglMatrixStack`). See [Math](x1/math.md#the-matrix-stack).

**Missing part**: Something a game asks for by name that the game module cannot give yet, such as a script native without a function, counted by name for the run report. See [Problems, detectors, stand-ins and the run report](base/problems-and-reports.md#stand-ins-and-missing-parts).

**Mod**: A folder or pack with a manifest `mod.toml` that changes a game's files: pictures of twins (`textures/<path>/NN.png`), other editable forms (`models/`, `sounds/`, `movies/`), text (`text/`), whole files and members of containers (`files/<path>`, `files/<container>#<n>`). The active mods of a game are named in `files.mods.<game id>`, `--mod` adds one for a run, and the program builds a generated layer of recomposed containers and twins above them. See [Mods](base/mods.md), [Running the program](guide/running.md#mods) and [Translations](x1/translations.md#the-mod-mount).

**Model arena**: The storage buffer on the graphics card that holds the vertex arrays of the model blocks whose vertex stage runs on the card. See [The scene renderer (zr_scene)](base/render-scene.md#what-computed-on-the-card-means).

**Model library**: In Episode I, the code that takes the models entered during a frame (`x1_nmlModelEntry`) and draws them in its pass order at the flush (`x1_nmlModelFlush`), as draw items of the scene renderer. See [Rendering](x1/rendering.md#the-model-library).

**Module prefix**: The short name (`zmem`, `zrt`, `zfs` and so on) that starts every public name of a base module and names its header. Episode I's external names start with `x1_` for the same reason, so that several games can be linked into one program. See [Common definitions](base/common.md#conventions-every-header-follows) and [Episode I](x1/README.md#names).

**Monster set**: In Episode I, an entry of a think file that names a battle's stage, the enemies that spawn and the scripts of its start and turns. See [Battle](x1/battle.md#the-think-machine).

**Motion output**: One of the extra outputs: per pixel, where the surface was in the frame before less where it is now, in pixels of the game target, x right and y down, 0 where nothing told where it was. See [Per-pixel outputs and the frame before](base/render-outputs.md#reading-the-outputs).

**Mount stack**: The ordered list of packs and folders that a session's file system searches, highest first: the generated layer of the mods, the mods, the render pack, the main pack, the project data pack. See [Packs and the file system](base/files.md#the-mount-stack).

**Movie decoding library**: FFmpeg, built by the project as LGPL shared libraries with a small fixed set of components, which the movie module (`zv`) uses to decode video. See [Movies](base/video.md#the-movie-decoding-library).

**Movie module (Episode I)**: In Episode I, `x1_movie.c`, which keeps the decoder, the picture image and the sound reader of each playing movie beside the game's work records. See [Movies of Episode I](x1/movies.md#the-movie-module).

## N

**Native call**: A call from a script into the engine, made through a native method implemented in the game module rather than in bytecode. The script native calls panel records them. See [Script bytecode and script inspection](base/bytecode.md#the-three-panels) and **Native method**.

**Native method**: A function of the game that a script class declares and the script machine binds by its binding name, the way scripts reach the engine. See [The script machine](x1/script-machine.md#natives).

**Native-backed object**: In Episode I, an engine record whose first word is a script class word, so that bytecode can read its fields. It lives in the game memory range. See [The script machine](x1/script-machine.md#engine-records-that-scripts-reference).

**Normal output**: One of the extra outputs: per pixel, a unit vector in the world facing out of the surface, with a marker in lane w: 1 the block's own normals, 0.5 a normal table, 0.25 the plane of the triangle, 0 no surface. See [Per-pixel outputs and the frame before](base/render-outputs.md#the-four-outputs).

## O

**One frame in flight**: The rule of the render thread: a frame is handed over only once the frame before it has been executed and presented. See [Rendering (zr)](base/render.md#the-render-thread).

**Operand kind**: The shape of the bytes that follow an instruction's opcode (`ZbcOperand`), such as a local index, a constant index or a branch offset. See [Script bytecode and script inspection](base/bytecode.md#the-instruction-set).

**Option**: One setting in the settings registry, with a dotted key, a type, a default, a range and a note on when a change takes effect. See [Settings](base/settings.md#registering-options).

**Original**: A game as it was released for the console, the reference for every question of behaviour. Every setting of the program starts at the original's behaviour. See [About the project](about.md#fidelity).

**Overlay**: A word with three meanings, always qualified in this documentation. The overlay of the debug code is the **Debug panels** (`zdbg_overlay`, `--overlay`). A **Code overlay** is a part of a game's program that the console loaded on demand. In the rendering module, the overlay is the list of interface triangles that the debug panels, the settings page or the launcher draw over each presented picture, never into the game target. See [Debug panels (zdbg)](base/debug.md#the-overlay-object), [Start-up, the frame and code overlays](x1/start-up-and-code-overlays.md#code-overlays-in-one-program) and [Rendering (zr)](base/render.md#three-layers).

**Overlay call**: In Episode I, a call from the main unit to a function of a code overlay, made through the macro `X1_OVERLAY_CALL`, which reports an invariant failure when another overlay is current. See [Start-up, the frame and code overlays](x1/start-up-and-code-overlays.md#calls-into-an-overlay).

**Overlay snapshot**: In Episode I, the copy of each code overlay's initialised data taken once before the game starts, which every load of that overlay copies back. See [Start-up, the frame and code overlays](x1/start-up-and-code-overlays.md#data-sections-and-the-snapshot).

**Override**: A folder or pack mounted above a game's data packs, whose files replace the game files of the same path without touching the converted data. Mods are mounted this way. See [Packs and the file system](base/files.md#overrides) and **Mod**.

## P

**Pacer**: A scheduler that releases events at an exact fractional period computed from an anchor time, so that it never drifts. The render thread's frame limiter uses one. See [Window, events, time and pacing](base/platform.md#pacing).

**Pack kind**: The kind a data pack records in its header: main (from the disc), render (twins), project (data of the project, beside the program) or override. See [Packs and the file system](base/files.md#pack-kinds-and-where-they-live).

**Pairing**: In Episode I, the rules by which the converter decides which texture set a model is drawn with (`pair_model_with_set`). See [Disc conversion](x1/conversion.md#pairing-models-with-texture-sets).

**PCM stream**: One of the voice bank's two inputs for 48 kHz stereo sound that is already mixed, fed by pushing frames or by a pull callback. See [Audio](base/audio.md#inputs-for-mixed-sound).

**Peer**: In Episode I, the engine record behind a script object (an actor, a map unit, an effect scheduler, the stage), made by `Toolkit.getPeer` and used by the class's natives. See [The script machine](x1/script-machine.md#scenes-stages-and-their-objects).

**Peer handle**: In Episode I, a small cell in the game memory range that stands for an engine record outside it, so that a 32-bit script reference can name that record. See [The script machine](x1/script-machine.md#engine-records-that-scripts-reference).

**Phase (run report)**: A part of a game's play, such as a battle, during which the run report also counts log messages and stand-in calls apart. See [Automated runs](guide/automated-runs.md#the-run-report).

**Pick owner**: See **Item key**: the pick tool reads who entered a model from its draw items' keys.

**Pick tool**: The debug tool that tells, for one pixel of the game picture (Ctrl+click), which draw put it there and in which layer, what the game says of who entered it, the world point under it and the world shapes covering it. See [World drawing, free camera, picking and render views](base/debug-world-tools.md#picking) and [Debug tools](guide/debug-tools.md#picking-with-the-mouse).

**Picture**: One image presented in the window. Distinct from a **Logic frame**, which is one step of the game. See [The base](base/README.md#the-threads-of-a-session).

**Picture metric**: The comparison of `zimgcmp`: a pixel differs when a channel differs by more than a threshold, and a picture passes when the share of differing pixels, the largest connected group of them and the mean error are within limits. See [Data packs and tools](guide/data-packs-and-tools.md#zimgcmp).

**Picture stream**: In Episode I, a silent movie of intra-coded pictures (signature `ipum`, mostly `.ipu`), used for logos, scene movies, battle movies and monitor screens. See [Movies of Episode I](x1/movies.md) and **IPU**.

**Placeholder**: A `{1}` to `{9}` in an interface string, filled at run time. A translation must use the same set as the English text. See [Interface strings](base/strings.md#lookup-and-placeholders).

**Portable mode**: The mode in which the user folder lives beside the program, switched on by an empty file `portable.txt` there. See [Window, events, time and pacing](base/platform.md#portable-mode) and [From a disc to a running game](guide/getting-started.md#the-user-folder).

**Preset**: A named build configuration of `CMakePresets.json` (`dev`, `debug`, `release`, `asan`, `gcc`), which sets the compiler, the build type and the build folder. See [Building](guide/building.md#presets).

**Previous position**: Where a vertex was drawn in the frame before, which the vertex stage computes from the item's inputs of that frame and which the motion output takes the difference with. A vertex has none after a camera cut, when its item did not move, or when it lay outside the view. See [Per-pixel outputs and the frame before](base/render-outputs.md#computing-the-position).

**Previous-frame store**: The notes the scene renderer keeps of each item's clip product, screen, joints, shape weight and mirror for one frame, found again by item key, camera id, pass and occurrence. See [Per-pixel outputs and the frame before](base/render-outputs.md#the-previous-frame-store).

**Problem**: A report that something went wrong, with a stable id (`gpu.error`, `frame.slow`, `hang`), a severity, a translated sentence for a person and often advice. The problems hub counts each report with its frame and place, and the Problems panel, the log, the run report and the problem report show it. See [Problems, detectors, stand-ins and the run report](base/problems-and-reports.md#the-problems-hub) and [Reporting a problem](guide/reporting-problems.md#problems).

**Problem report**: A folder the program writes on request in `data/problem_reports/` with the problems, the place in the game, facts about the machine, the settings, the log and a picture of the window, for a tester to send by hand. Nothing is sent anywhere. See [Problems, detectors, stand-ins and the run report](base/problems-and-reports.md#the-problem-report-folder) and [Reporting a problem](guide/reporting-problems.md#the-problem-report).

**Problems hub**: The one place where the program, the game and the detectors report problems, shown in the Problems panel, the mark over the picture and the notice. See [Problems, detectors, stand-ins and the run report](base/problems-and-reports.md#the-problems-hub).

**Profile**: See **Input profile**, and for the player's whole layout **Control profile**.

**Program**: The executable `zohar`, which holds the base, the application code and the game modules and runs one game at a time. See [Project Zohar documentation](README.md).

**Program control**: A key or button that belongs to the program and not to a game, such as the debug panels, the settings page, the window mode, the free camera, the next control profile and the fast forward. Its sources are kept in `input.program.NAME`, shared by every control profile, and never reach the logical pad. See [Input](base/input.md#profiles-and-program-controls) and [Running the program](guide/running.md#program-controls).
**Program stream**: In Episode I, a cutscene movie (`.pss`): MPEG-2 video with stereo sound, played full screen. See [Movies of Episode I](x1/movies.md) and **PSS**.

**Project data pack**: The data pack `<id>.project.zpk` that the build writes beside the program from data the repository provides. For Episode I it is `x1.project.zpk` with the game's text tables. See [Data packs and tools](guide/data-packs-and-tools.md#the-project-data-pack) and [Text](x1/text.md#the-project-data-pack).

**PSS**: The games' full-screen movie format: an MPEG-2 program stream in 16 KiB packs, with MPEG-2 video and ADPCM sound in a private stream. See [Movies](base/video.md#formats) and **Program stream**.

## R

**Recipe (translation)**: See **Translation recipe**.

**Reference capture suite**: The scripts under `tools/suite/` that run Episode I over fixed capture points and compare its pictures with pictures of the original taken by the user and with a regression baseline, both kept outside the repository. See [Data packs and tools](guide/data-packs-and-tools.md#the-capture-suite) and [Automated runs of Episode I](x1/automated-runs.md#the-capture-suite).

**Relative mouse mode**: A window mode in which the pointer is hidden and held, and motion arrives without limit at the window's edges. The free camera's mouse look uses it. See [Window, events, time and pacing](base/platform.md#relative-mouse-mode).

**Release archive**: The archive a player downloads, made by the target `zohar_archive`: the program, the converter and what they need to run, with no game data. See [Building](guide/building.md#the-release-archive).

**Render pack**: The data pack `data/<id>/render.zpk` that holds the twins (pictures, fonts and models decoded ahead of time) and the entries that lead to them. It is built from the main pack, never from the disc. See [Data packs and tools](guide/data-packs-and-tools.md#the-render-pack) and [Disc conversion](x1/conversion.md#the-render-pack).

**Render step**: In Episode I, the step of the renderer thread (`xglRenderMove`) that finishes the frame in the console's layer order, waits on the frame clock and hands the frame over. See [Rendering](x1/rendering.md#the-render-step).

**Render thread**: The thread that executes and presents the frames a game builds. See [Rendering (zr)](base/render.md#the-render-thread).

**Render view**: A debug picture drawn again from the last frame's recorded draws (wireframe, depth, overdraw, blend and tests, textures alone or none, the first N draws) and shown in the window in place of the game picture, for finding which draw makes a wrong pixel. See [World drawing, free camera, picking and render views](base/debug-world-tools.md#render-views) and [Debug tools](guide/debug-tools.md#render-views).

**Replacement movie**: A movie file in a mod at the same path as a game's movie, decoded by the general decoder in its own container. See [Movies](base/video.md#replacement-movies).

**Resource table**: In Episode I, the 128 slots (`x1_GameResource`) into which the game loads what a scene needs. Each slot owns its own allocation while the table keeps counting the console's sizes. See [Files and resources](x1/files-and-resources.md#the-resource-system).

**Resumable writer**: A pack writer that keeps a journal beside a `.part` file, so that an interrupted conversion continues after the last complete entry. See [Packs and the file system](base/files.md#resumable-writing).

**Reverb room**: One of the ten reverb types of a core of the voice bank, a fixed set of buffer positions and gains for the reverb network. See [Audio](base/audio.md#reverb).

**Round**: Every cooperative thread once, in order, followed by the main turn. In Episode I one round is one logic frame. See [Threads, clock and float mode](base/runtime.md#rounds-and-the-main-turn).

**Run (model)**: A triangle strip of a model block that uses one material. See [The scene renderer (zr_scene)](base/render-scene.md#models-and-texture-sets).

**Run arguments (ZGameRunArgs)**: What the program passes to a game's `run`: the file system, the settings, the render context, the debug panels, the service function and the run's options. See [The game module interface](base/game-module.md#the-run-arguments).

**Run log**: The log file of one run, `logs/zohar.log` in the user's data folder, with the time and logic frame on each line and three older runs kept. See [Logging](base/logging.md#the-log-file-of-a-run).

**Run report**: The JSON object that `--report` writes at exit with what the run met: exit reason, frames, assertion counts, draw counters, stand-ins, missing parts, problems, debug actions, log messages and the game's own sections. See [Problems, detectors, stand-ins and the run report](base/problems-and-reports.md#the-run-report) and [Automated runs](guide/automated-runs.md#the-run-report).

## S

**Safe point**: A place in the game's frame where it runs queued debug actions: the next frame for actions that touch no game record, or the place where the game allows its records to change. See [Debug panels (zdbg)](base/debug.md#actions) and [Debug tools](guide/debug-tools.md#debug-actions).

**Scene**: In Episode I, a field place (`cfNNNN`) or a cutscene (`evNNNN`), named by an id and set up by its scene resource script. See [Field and maps](x1/field.md#what-a-map-is-made-of).

**Scene archive**: In Episode I, a file `data\scene\*.a` that holds the files a scene's resource script loads, in load order, so that they come in one read. See [Files and resources](x1/files-and-resources.md#scene-archives).

**Scene resource script**: In Episode I, a short text per scene, named after it, starting with `#scn` and ending with `#end`, whose lines load the map, actors, motions, sounds, effects, movies and the scene's script into slots of the resource table. See [Files and resources](x1/files-and-resources.md#scene-resource-scripts) and [Field and maps](x1/field.md#what-a-map-is-made-of).

**Scene sweep**: In Episode I, the tool `tools/sweep/x1_sweep.py`, which starts the game in every scene resource script and records what each run met. In deep mode it plays each scene until its event ends. See [Automated runs of Episode I](x1/automated-runs.md#scene-sweep-x1_sweeppy).

**Scope**: A named group of game memory allocations, labelled with a lifetime such as scene, screen or code overlay, that is freed all at once. See [Game memory](base/memory.md#scopes).

**Scope limit**: A logical size for a scope, usually the original's, whose overrun is reported as a limit and never refused. See [Game memory](base/memory.md#limits).

**Script inspection table**: The `ZscriptInspect` table of functions through which a game module lets the base's script panels read and control its script machine. See [Script bytecode and script inspection](base/bytecode.md#the-table).

**Script machine**: The interpreter in a game module that loads the game's scripts, class files in the format of the Java virtual machine, and runs their bytecode a little every logic frame on script threads of its own. See [Script bytecode and script inspection](base/bytecode.md#why-the-base-decodes-bytecode) and [The script machine](x1/script-machine.md).

**Script thread**: In Episode I, a thread of the script machine with its own call frames and operand stack. The threads run in turn once per logic frame until they return or wait. They live inside the game logic and are not the base's cooperative threads. See [The script machine](x1/script-machine.md#threads-and-the-frame).

**Script volume**: In Episode I, an `.evt` archive of script class files. Two library volumes stay loaded and two more hold the current and the next scene's script. See [The script machine](x1/script-machine.md#script-volumes-and-the-class-database).

**Second strip**: A run of a model drawn again with other colours, texture coordinates and state, for a highlight or a reflection. See [The scene renderer (zr_scene)](base/render-scene.md#families-and-variants).

**Section writer**: A function that a game adds to the run report with `zreport_add_section` to write members of its own. See [Problems, detectors, stand-ins and the run report](base/problems-and-reports.md#the-run-report) and [Automated runs](guide/automated-runs.md#the-run-report).

**Service function**: The program's function for the main turn (`service` in `app/session.cpp`), which a game calls once per round through its run arguments. See [The base](base/README.md#the-threads-of-a-session).

**Session**: One run of one game in a process of its own, started with `--game ID` or by the launcher's Play button, which runs the program again with that option. See [The game module interface](base/game-module.md#one-session-one-process) and [Running the program](guide/running.md).

**Settings file**: `settings.toml` in the user's config folder, written at once after every change. Every described option is listed with its description, and an option at its default is written as a comment. See [Settings](base/settings.md#the-settings-file).

**Settings page**: The settings shown over a running game, opened and closed with F2 or a gamepad's guide button. The game keeps running behind it with its pads at rest. See [Running the program](guide/running.md#the-settings-page).

**Settlement screen**: In Episode I, the screen at the end of a won battle that shows the results, raises levels and lists new skills, ethers and items. See [Menus](x1/menus.md#the-other-screens).

**Silent output**: A mode of the audio device in which sound is consumed at the real rate by the platform library's null output, for hidden runs. See [Audio](base/audio.md#silent-and-stepped-output).

**Sink**: A function that receives every delivered log message, such as the console, the run log file or the Log panel. See [Logging](base/logging.md#sinks).

**Slot store**: The program's own save storage: numbered slot files of one game in a folder of the user's data, each wrapping the game's save block. See [Saves](base/saves.md#the-slot-store).

**Sound driver**: In Episode I, the sequencer that turns music, effect and stream data into voice settings 500 times per second. It runs on the PC's processor and writes to the base's voice bank. See [Sound](x1/sound.md).

**Sound hardware layer**: In Episode I, `x1_sound_hw.c`, which passes the register values the sound driver computes to the base's voice bank. See [Sound](x1/sound.md#the-hardware-layer).

**Sound memory**: The byte array of the voice bank that holds sample data, 2 MiB in the program, written by a game's sound driver. See [Audio](base/audio.md#the-voice-bank).

**Sound probe**: In Episode I, the game argument `sound=`, which plays one effect, battle sound, music sequence, stream or movie sound alone for a recorded step run. See [Sound](x1/sound.md#listening-to-one-sound-alone).

**Source (input)**: One physical input on the host: a key, a mouse button, a wheel direction, a gamepad button or one half of a gamepad axis. See [Input](base/input.md#sources-controls-bindings-and-profiles).

**Stand-in**: A function that takes the place of one the game module lacks, marked with `ZDBG_STAND_IN()`, which counts its calls and where they came from and lists them in the run report. In Episode I the stand-ins are weak definitions in `games/x1/port/x1_pending.c`, which is why the program links every game library whole. See [Problems, detectors, stand-ins and the run report](base/problems-and-reports.md#stand-ins-and-missing-parts) and [Episode I](x1/README.md#linking).

**State hash**: The line `--state-hash` prints at exit with the frame counts, a hash of the last game picture and a hash of the game memory with host pointers replaced by tags. See [Automated runs](guide/automated-runs.md#the-state-hash).

**Statistics line**: A line written to the log every few seconds with `--stats-every`, with frame times, memory, draws and pack reads. See [Reporting a problem](guide/reporting-problems.md#the-statistics-line).

**Step mode**: The deterministic mode of a run (`--step`): the frame clock advances one field period per frame and nothing waits, sound is mixed per frame and not played, file reads finish at once and the date is fixed, so two runs of one recording end in the same state. See [Automated runs](guide/automated-runs.md#the-step-mode) and [Threads, clock and float mode](base/runtime.md#modes).

**Stepped output**: A mode of the audio device in which sound is mixed only as the program's own time advances, for deterministic runs, optionally written to a WAV file. See [Audio](base/audio.md#silent-and-stepped-output).

**Story flags**: In Episode I, the packed bit fields in the save block that record story progress, read and written by scripts. See [The script machine](x1/script-machine.md#story-flags).

**Studio camera**: In Episode I, one of the eight cameras that scripts and time charts set during events. The field camera works through studio camera 0. See [Field and maps](x1/field.md#cameras).

**Surface outputs**: The normal, base colour and id outputs, which describe a surface and which only the draws of a surface's main item and its depth pass write. Other scene draws that write depth write the motion alone. See [Per-pixel outputs and the frame before](base/render-outputs.md#which-draws-write-them).

**Surface record**: The `ZrGpuSurface` of a vertex, 44 bytes beside its screen-space vertex: its position in the frame before, its world position and normal, its colour before light and its item's key, from which the draw shader writes the extra outputs. See [Per-pixel outputs and the frame before](base/render-outputs.md#the-surface-record-of-a-vertex).

**System threads**: In Episode I, the four cooperative threads (renderer, file service, studio, control) that run one after another in a fixed rotation on the base's runtime. See [Start-up, the frame and code overlays](x1/start-up-and-code-overlays.md#the-four-threads).

**`SYSTEM.CNF`**: The console's boot description file at the root of a disc, from which the disc module reads the name of the boot program. See [Disc images](base/disc.md#opening-a-disc).

## T

**Tag (2D draw)**: A number a game gives the 2D draws of a pass with `zr_frame_set_tag`, kept while the render views keep the frame, which the pick tool asks the game to describe for draws of the scene layer. See [World drawing, free camera, picking and render views](base/debug-world-tools.md#keys-layers-and-tags).

**Test program**: In Episode I, an entry of the game's table of developer test programs, run with the game argument `test=NAME` or `test=INDEX` in place of the first title screen. See [Debug tools of Episode I](x1/debug-tools.md#test-programs).

**Tester panel**: A debug panel meant for someone who tests by hand, which shows the game's records in the game's terms and queues debug actions that change the game. See [Debug tools of Episode I](x1/debug-tools.md#tester-panels-and-actions).

**Tester tools**: The setting `debug.tester_tools`, off by default and applied at once, that lets the debug panels show and run what changes the game (travel, battles, party, items, story flags, speed) and shows the speed keys and the problem mark. See [Debug panels (zdbg)](base/debug.md#the-tester-tools) and [Debug tools](guide/debug-tools.md#the-tester-tools-setting).

**Text cell**: In Episode I, a pointer or character array in a static table of the game code that the text tables fill when they are mounted, because a static initialiser cannot call a function. See [Text](x1/text.md#identifiers-and-cells).

**Text table**: In Episode I, a text file under `games/x1/text`, one per unit, that holds the visible strings of the game's programs, read by identifier through `x1_text`. See [Text](x1/text.md#the-tables).

**Texture memory model**: In Episode I, the converter's model of the console's 512 KiB texture area (`TextureMemory`), into which uploads are written and from which pictures are read back in the format the drawing code asks for. See [Disc conversion](x1/conversion.md#the-texture-memory-model).

**Texture window**: A region of texture memory as a model's material names it: base block, buffer width, pixel format, rectangle and palette, with its wrap modes, filter and texture function. The converter finds a picture of a texture set twin by these values. See [The scene renderer (zr_scene)](base/render-scene.md#models-and-texture-sets) and [Disc conversion](x1/conversion.md#texture-set-twin).

**Think file**: In Episode I, a map's battle behaviour data, `thinkNNN.bin`: monster sets with their stage, enemies and scripts, run by the think machine. See [Battle](x1/battle.md#the-think-machine).

**Think machine**: In Episode I, the interpreter of the enemies' behaviour programs and the battle camera scripts, in `cmd.c`. See [Battle](x1/battle.md#the-think-machine).

**Time chart**: In Episode I, a timeline of camera and actor keys that an event script starts and waits on. See [Field and maps](x1/field.md#actors).

**Title destination**: In Episode I, the overlay and entry that a value returned by the title screen leads to (`x1_title_destination`), including the developers' test programs. See [Start-up, the frame and code overlays](x1/start-up-and-code-overlays.md#the-control-thread-and-where-the-title-leads).

**Translation recipe**: A text file of `copy`, `script` and `glyphs` lines from which `zmod recipe` builds a mod on the user's machine from the user's own data. See [Modding](guide/modding.md#translations-recipes) and [Translations](x1/translations.md#the-recipe-tool).

**Twin**: A file the converter makes from a game file of the user's disc (a decoded texture set, a font, a model) in a form a modern graphics card and the scene renderer can use directly. Twins are kept in the render pack under content keys, while the game keeps reading the original file. See [Packs and the file system](base/files.md#twins), [Data packs and tools](guide/data-packs-and-tools.md#the-render-pack) and [Rendering](x1/rendering.md#twins-of-models-and-texture-sets).

**Twin table**: In Episode I, the table in `games/x1/port/x1_nml.c` that maps the address of loaded game data to its twin, filled by whoever loads a model or texture set. See [Rendering](x1/rendering.md#twins-of-models-and-texture-sets).

## U

**Unit**: One program of a game as the console ran it (the main program, each code overlay, the sound driver), built in the game module as one static library such as `zohar_x1_main` or `zohar_x1_ov01`. See [Episode I](x1/README.md#what-the-game-is-made-of) and [The game module interface](base/game-module.md).

**User folder**: The per-user folder where the program keeps the converted data, saves, settings, logs and problem reports, with the subfolders `data/`, `config/` and `cache/`. Its place depends on the system, on portable mode and on `--data-dir`. See [Window, events, time and pacing](base/platform.md#the-users-folders) and [From a disc to a running game](guide/getting-started.md#the-user-folder).

## V

**Variant (draw)**: One of the one to four card draws that a console drawing state expands to, each a pipeline description and draw parameters. See [Rendering (zr)](base/render.md#from-a-state-to-card-draws).

**Variant (lighting)**: The lighting a model block's vertex program computes: vertex colour, lights, highlights or a reflection. See [The scene renderer (zr_scene)](base/render-scene.md#families-and-variants).

**Vector library**: In Episode I, the vector and matrix arithmetic in plain C (`zgs_vec.h`, `zgs_vec.c`), giving the same single precision results as the console's vector unit, operation for operation. See [Math](x1/math.md#the-vector-library).

**Vertex offset**: A shift of a frame's scene vertices by a fraction of a target pixel, added after the cut to sixteenths together with their previous positions, so that the motion output leaves it out. It is 0 unless the scene renderer's test sets another. See [Per-pixel outputs and the frame before](base/render-outputs.md#the-offset-of-the-scenes-vertices).

**Vertex stage**: The per-vertex work of the games' vertex programs (transform, clip test, snap, texture coordinates, fog, lighting, face test), run on the processor or on the graphics card as the setting `video.vertex_stage` chooses. See [The scene renderer (zr_scene)](base/render-scene.md#the-vertex-stage) and [Running the program](guide/running.md#internal-resolution).

**View depth record**: What a reader of the game target's depth needs of a scene view to turn a stored depth into a distance: the camera, the view's region of the picture, the depths of the near and far planes and the constants k and c of distance = k / (D - c). See [Per-pixel outputs and the frame before](base/render-outputs.md#the-depth-of-a-view).

**View rule**: A game's own decision of which models and blocks to leave out for its camera. The game hands every block to the scene renderer with the rule's reasons, the renderer keeps the rule's result for the game's camera and tests the blocks itself for any other camera. See [The scene renderer (zr_scene)](base/render-scene.md#which-blocks-a-view-draws).

**View source**: The function a game gives the world drawing to tell the camera of the picture shown now. See [World drawing, free camera, picking and render views](base/debug-world-tools.md#the-camera-and-the-projection).

**Voice**: One player of the voice bank that reads one sample from sound memory with its own pitch, volumes and envelope. See [Audio](base/audio.md#playing-a-voice).

**Voice bank**: The software sample player of the audio module (`za`), with the shape of the console's sound chip: sound memory, 48 voices in two cores, reverb and two inputs for mixed sound. See [Audio](base/audio.md#the-voice-bank).

## W

**Wait count**: In Episode I, a battle unit's countdown to its next turn, computed from agility and status. Units whose count runs out enter the action stock. See [Battle](x1/battle.md#who-acts-next).

**Watch value**: A figure the program or the game keeps an eye on, with a unit, thresholds and an optional limit of the original, shown in the Watch values panel. See [Debug panels (zdbg)](base/debug.md#watch-values).

**Weak stand-in**: See **Stand-in**.

**Wide normals**: Normals in some of Episode I's model data whose values the console's vector unit read as numbers near 2^128. The scene renderer computes them with the console's saturating arithmetic, on the processor only. See [The scene renderer (zr_scene)](base/render-scene.md#the-self-test-and-the-cases-kept-on-the-processor).

**Window texture**: In Episode I, the texture set of the window toolkit, sampled as one window of 1,024 by 512 texels of 8-bit indices and drawn from its twin (`x1_window_texture`). See [Rendering](x1/rendering.md#windows).

**Work area**: In Episode I, the block of game memory handed out by the bump pointer `x1_WorkEnd`, with the console's size plus an overrun span for the developers' test programs. See [Start-up, the frame and code overlays](x1/start-up-and-code-overlays.md#game-memory).

**World drawing**: Lines, wire shapes and labels drawn over the picture at places of the game's world, from the game's records, in world layers the game declares. It is never part of the game picture or its hash. See [World drawing, free camera, picking and render views](base/debug-world-tools.md#world-drawing) and [Debug tools](guide/debug-tools.md#drawing-in-the-world).

**World effect**: A sprite, ribbon or line that a game places in the world and the render services project onto the picture with the console's order of operations and rules for points outside the view (`zr_effects.h`). See [Rendering (zr)](base/render.md#world-effects).

**World layer**: A named set of lines, shapes and labels in the game's world coordinates that a game declares and a person switches on to see over the picture. Episode I's layers show the walk mesh, camera zones, triggers, entrances, characters, battle units and more. See [World drawing, free camera, picking and render views](base/debug-world-tools.md#layers) and [Debug tools of Episode I](x1/debug-tools.md#world-layers).

**World matrix (draw item)**: The matrix from a block's space to the world, given by a draw item when its part matrix also changes the geometry, as the drop shadow's flattening does. See [The scene renderer (zr_scene)](base/render-scene.md#views-and-draw-items).

## Z

**zmod**: The modding tool of both games: it extracts the game's files with their members and editable forms, makes a mod from an edited copy (`zmod diff`), checks and packs mods and builds translations from recipes. See [Modding](guide/modding.md).

**zref**: A 32-bit offset into the game memory range, 0 meaning null, stored where game code written for a 32-bit console keeps an address. See [Game memory](base/memory.md#references).
