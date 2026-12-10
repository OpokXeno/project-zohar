# Debug tools of Episode III

Two sets of debug tools belong to Episode III. The first is what the original game itself carried: a font feature that prints debug text, an in-game debug menu opened by pad chords in the field, and the developers' test programs. The second is what the module adds to the base's debug panels, the windows shown with F1, which the code calls the overlay (`zdbg_overlay`, `--overlay`): panels for testers and developers, typed actions that change the game, layers that draw into the world, a free camera, a pick tool, a debugger for the script machine, and detectors that watch for faults. The base's tools are explained in [debug panels](../base/debug.md) and [world drawing, free camera, picking and render views](../base/debug-world-tools.md).

The module's side is in `games/x3/port`: `x3_debug_content.c` declares it, and the files named in each section hold the parts. The module's panels only read the game's records, except the tester actions, which change the game at a safe point.

[← Back to Episode III](README.md)

## Part 1: the game's own developer tools

### The debug text and the field debug menu

The retail game masks off the font's debug print and skips its field debug pad checks. The module can switch both on together. The setting `game.x3.debug.menus` turns the debug option on for every session, and the game argument `debug=1` turns it on for one run (`debug=0` turns it off for one run). `port/x3_debug_tools.c` keeps the switch, calls `x3_xglFontDebugPrintEnable`, and drives `x3_gameLoopDebugPadUpdate` (`src/main/gameLoop.c`) from the field gate while the player is in control. The game argument overrides the setting, and the tester action `x3.debug_text` switches it between two frames while the game runs ([options and defects](options-and-defects.md)).

While the debug option is on in the field, four pad chords on port 0 are active:

| Chord | What it does |
| --- | --- |
| Hold L2, press L3 | Opens the original nine-page debug menu (`x3_debugMenuLoop` in `src/main/debugMenus.c`): `CF Debug Flags`, `Scenario`, `1bit`, `8bit`, `Enemy`, `Tresure`, `Item`, `SE`, and `FootSE`. L1 and R1 switch pages, and L2 + L3 closes the menu. `CF Debug Flags` toggles 13 loop flags in bits 16 to 28 (`DISPUID`, `DISPFLAG`, `NOPRELOAD`, `DISPPERF`, `FASTMOVE`, `60FPS`, `DEBUGPAUSE`, `NOEFPACK`, `NOLCHANGE`, `NOENCOUNT`, `MIZUGI`, `HAKASE`, `PKTOVER`) |
| Hold L2, press R3 | Calls `x3_battleAlwaysEnabled` when overlay 2 is current |
| Hold L1, press R3 | Toggles `subFlags` bit 1 (runs `x3_cycleStepIdle` every frame while set) |
| Hold Select, press L2 | Walks the pool block report (`x3_poolBlockWalkReport`) |

### The developers' test programs

The original main executable carries a developers' test launcher (`x3_debugTestMenuMain` in `src/main/debugTestMenu.c`) with sixteen test scenes. `port/x3_boot.c` exposes the launcher as slot 0 and its sixteen rows as slots 1 to 16, and the game argument `test=` runs any entry once after the logos ([automated runs](automated-runs.md#test-programs)).

| Slot | Name | What it does |
| --- | --- | --- |
| 0 | `launcher` | Lists the sixteen scenes below. The d-pad moves the cursor, Circle starts the selected scene, and Select + Start leaves the menu |
| 1 | `EVENT VIEWER` | File menu and player for cut-scene event files (`x3_eventViewerFileMenu`) |
| 2 | `MOVIE VIEWER` | List of `mov/sfd.lst` and movie player (`x3_movieListScreen`) |
| 3 | `MOTION VIEWER` | Character motion viewer menu (`x3_motionViewerMenuRun`) |
| 4 | `GLOW` | Glow post-processing test scene (`x3_glowRunScene`) |
| 5 | `WATER` | Water simulation test scene (`x3_tiWaterSceneLoop`) |
| 6 | `BLEND` | Blending test scene (`x3_blendTestMain`) |
| 7 | `CULLING` | Culling test scene (`x3_cullingTestMain`) |
| 8, 15 | `BRAVE STORY`, `MODEL VIEWER` | Empty functions (`x3_blendNoopStop`, `x3_motionViewerNoOp`) left for scenes absent from the build |
| 9 | `XST ANIM` | XST animation test scene (`x3_XstAnimTestMain`) |
| 10 | `SCIS` | Scissor and 2D primitive test (`x3_scisTestRun`) |
| 11 | `NARR` | Narrated picture test (`x3_narrEvCatPictureTest`) |
| 12, 13, 14 | `AMURO`, `AMURO 2`, `GUNDAM` | Three actor, map and collision test scenes (`x3_gtestAmuroScene`, `x3_gtestAmuroTwoScene`, `x3_gtestGundamScene`) |
| 16 | `CF LIGHT` | Field lighting test loop (`x3_cflLightTestMainLoop`) |

All seventeen function pointers are weak references. In a partial build such as a unit test, an unlinked slot logs a warning and returns.

## Part 2: what the module adds to the debug panels

### Registration

`x3_debug_register` (`port/x3_debug_content.c`) is the module's `register_debug` hook. It declares, in order, the read panels and watch values, the script debugger and flag scanner, the detectors and limits panel (attaching `x3_debug_detector_game_view()`), the core actions, the tester actions and panels, the travel panel, the battle tools panel and actions, the world layers and world actions, the free camera, and the pick tool.

It declares two panel layouts:

- `tester`: `x3.where`, `x3.travel`, `x3.tester`, `x3.party`, `x3.battle_start`, `x3.battle_units`, `x3.members`, `x3.items`, `x3.time_save`
- `scripts`: `x3.script_threads`, `x3.script_debugger`, `x3.script_calls`, `x3.script_memory`

Four hooks on the module descriptor (`port/x3_debug_panels.c`) report live state to the base: `x3_debug_where_text` for problem reports, `x3_debug_state_text` for the performance panel (short English form at detail 0 and translated detailed form at detail 1), `x3_debug_stats_text` for the statistics line (`place=N | prev=N entry=N flags=0xH`), and `x3_debug_in_battle`.

The where sentence names the place number and label, the entry marker, the previous place, whether the player is in control or what holds the player (including battle), the active party with leader marked `*`, the loop flags, the play time, and the money. Outside a play session it says so.

### Tester panels and actions

Panels for testers (group Test):

| Panel | What it shows |
| --- | --- |
| `x3.where` | Mode (field, battle, or minigame), place number and label, entry marker, previous place, loop flags, control state, player position, party, scenario number, play time, money, and under Details the mounted discs, frame count, pending actions, and debug option state |
| `x3.travel` | Every place with a `cf\NNNN.t` resource list (labeled by kind letter `TDBERMG` and map, event, or first enemy name), entry marker, Travel button, Return button to the place left by the last travel, below a map selector from the field map key table (`0x01000000` + index, stopping before out-of-range index 284) with entry marker and `x3.map` button, and a direct Play HaKox button (`x3.minigame`) |
| `x3.tester` | Gate status line, flag editor across all five flag kinds, scenario number editor, Keep and Restore flag snapshot buttons, Recover button, and Debug text checkbox |
| `x3.party` | Both rosters (characters and guests in roster 0, E.S. units in roster 1, active roster marked `*`) with member id, name, level, HP, EP, and leader (`*`) |
| `x3.members` | Member picker (ids 1 to 10 and 13 to 16), live stats table (in party, level, experience, experience to next level, HP, EP, skill points), Add, Remove, and Make leader buttons, and level, experience, skill point, HP, and EP controls |
| `x3.items` | Money display and setter, selector for the nine inventory categories, item picker populated from `batdat.bin`, quantity setter, and a selectable table of held items in the chosen category |
| `x3.time_save` | Current play time, hour/minute/second inputs, and buttons to open the game's Save and Load screens |
| `x3.battle_start` | Three enemy pickers (keys 18 to 186 with names from `batdat.bin`, enemy 2 and 3 optional), Game Over checkbox, and Start button (`x3.battle`) |
| `x3.battle_units` | Outside a battle: formation input, Pilot checkbox, and Start button (`x3.battle_start`). During a character battle: formation number, round count, table of battle units (slot, key and name, HP, EP, alive or down), confirmed Win and Lose buttons (`x3.battle_win`, `x3.battle_lose`), and a slot/HP editor (`x3.battle_set_hp`) |
| `x3.collision` | Live ground probe under the player (`x3_UnduCheck`, `port/x3_debug_places.c`) showing player position, probed ground height, triangle kind, floor group (keep id and triangle index), actor walk state, actor ground height and moving floor id, plus toggles for eight map collision world layers (`x3.walk_mesh`, `x3.actor_ground`, `x3.exits`, `x3.keep_off`, `x3.triggers`, `x3.camera_areas`, `x3.sound_areas`, `x3.light_areas`) |
| `x3.look` | Live map colour, clear colour, stage fog override, stage ambient and directional lights 1 to 3, directional and point wind slots 0 to 3, buttons for the look actions below, and toggles for `x3.units`, `x3.camera`, `x3.lights` and `x3.skeletons` |
| `x3.sound_test` | Plays sound effect numbers 1 to 279 with optional layout mode (`x3.sound_number`), music tracks (`x3.sound_music`) or ADX streams (`x3.sound_stream`), or stops all sound (`x3.sound_stop`) |
| `x3.story_flags` | Scans loaded script images (`x3_script_flags_scan`) for constant flag references, shows the scenario number and reference counts, edits bit or save-byte (`0x1000` area, 0 to 31) flags with the scripts that name them, keeps and restores flag snapshots, and lists flags used by loaded scripts |
| `x3.text_check` | Filterable table of every entry in the Episode III text tables (`X3_TEXT_COUNT`) with control bytes written out as `{N}` or `{xHH}` |

The name lookups in `port/x3_debug_data.c` read party members (1 to 17), enemies (18 to 186), the nine inventory categories (ids 1 to 191), ethers, tech attacks, special attacks, and passive skills directly from the loaded battle data (`batdat.bin`, `x3_battleDataSectionTable`) through the same getters the menus use, stripping control codes and font markup so no game text is embedded in the program. Before `batdat.bin` loads, the name calls return empty strings.

The tester actions that change field state run at the field gate (`x3_debug_gate`, called from `x3_gameMainPlayStep` in `src/main/gameScene.c`). The gate shares the automatic save's conditions (`x3_autosave_wait_reason`), so a queued action waits until the player has control and the panels explain why it waits: not in the field, leaving for another place, a battle or minigame is running, a place is loading or fading or switching party, a menu is open, there is no player unit, or a script holds the player. An action that alters the field's course (`x3_debug_action_take_frame`) leaves remaining gate actions for the next frame.

Actions declared by `port/x3_debug_actions.c`:

| Action | Parameters | What it does |
| --- | --- | --- |
| `x3.travel` | `place` 0 to 9999 (1010), `entry` -1 to 32767 (-1) | Checks that `cf\NNNN.t` exists, stores the current place, entry marker, and player position/facing as the return origin, clears any pending map swap, and requests the place change (`x3_placeChangeRequest`, with -1 mapped to stored marker `0xFFFF`) |
| `x3.travel_back` | none | Returns to the origin saved by the last `x3.travel`, `x3.map`, or `x3.travel_back`, using `x3_placeChangeToPosition` when the player position was saved or `x3_placeChangeRequest` otherwise. Calling it again toggles back |
| `x3.map` | `map` (field map table choice), `entry` -1 to 32767 (-1) | Reloads the current place and arms `x3_debug_map_swap` so the chosen map model key replaces the place's own map model on load |
| `x3.minigame` | none | Checks that place 5010 exists, saves the current place and player position, jumps to HaKox (place 5010), and hooks `x3_vmMinigame` (`x3_debug_minigame_return`) to return to the saved spot when HaKox exits (or preserve a soft-reset abort). The game argument `minigame=1` or `minigame=hakox` aliases `scene=5010` |
| `x3.flag` | `kind` (`bit`, `byte`, `enemy`, `enemy2`, `treasure`), `index` 0 to 2047, `value` 0 to 255 | Reads and writes one flag through the game's own flag calls: `bit` (0 to 1023, 0 or 1), `byte` (0 to 31, 0 to 255), `enemy` (0 to 2047, 0 or 1), `enemy2` (0 to 2047, 0 or 1), and `treasure` (0 to 1023, 0 or 1) |
| `x3.story` | `value` 0 to `0x7fffffff` | Sets the scenario progress number (`x3_storyProgressSet`) |
| `x3.flags_copy` | `keep` bool (1) | With `keep=1`, snapshots all five flag areas and the scenario number. With `keep=0`, restores the snapshot |
| `x3.money` | `amount` 0 to 99,999,999 (100,000) | Sets the party's money (`INVENTORY_KIND_MONEY`) |
| `x3.item` | `category` (`consumable`, `weapon`, `armor`, `accessory`, `frame`, `generator`, `cpu`, `disk`, `key`), `id` 1 to 191, `count` 0 to 99 | Sets an inventory quantity via `x3_itemCountSet`, refusing ids past the category's table length once `batdat.bin` is loaded |
| `x3.recover` | none | Sets every party unit's HP and EP to its maximum (`x3_battleEntriesResetToMax`) |
| `x3.debug_text` | `on` bool (1) | Switches the font's debug print and field debug pad chords. Runs between two frames and needs no gate |

Actions declared by `port/x3_debug_tester.c` (all run at the field gate):

| Action | Parameters | What it does |
| --- | --- | --- |
| `x3.party_add`, `x3.party_remove` | `id` 1 to 10 (characters and guests) or 13 to 16 (E.S. units) | Adds or removes a member (`x3_battleRosterEntryIdAdd` or `Remove`) and refreshes party models (`x3_partyResourcesUpdate`). Refuses removing the last member of the active roster |
| `x3.leader` | `id` 1 to 10 or 13 to 16 | Sets an existing member as leader of its roster (swapping indices 3 and up to slot 0 first) and refreshes models. Refuses guests (character ids 8 to 10) |
| `x3.level` | `id`, `level` 1 to 99 | Steps a member up one level at a time through `x3_expAdd` and `x3_groupEntryApply`. Refuses lowering the level or running before `batdat.bin` is loaded |
| `x3.experience` | `id`, `amount` 1 to 99,999 | Adds experience through `x3_expAdd` and applies level-up learning for every level gained |
| `x3.skill_points` | `id`, `points` 0 to 99,999 | Sets a member's skill points through `x3_skillPointsAdd` |
| `x3.hp` | `id`, `hp` -1 to 99,999, `ep` -1 to 9,999 (-1 keeps) | Writes HP and EP clamped to the totals returned by `x3_unitGetValueById` |
| `x3.play_time` | `h` 0 to 99, `m` 0 to 59, `s` 0 to 59 | Adjusts `x3_gSaveGameHeader.startTime` against the current clock so menus show that play time |
| `x3.save`, `x3.load` | none (`x3.load` asks for confirmation) | Saves camera slots and lowers field sound like a save terminal, then runs `x3_saveScreenRun(0)` or `x3_saveScreenRun(1)`. On a successful load, unpacks the save image and relocates the party just as Continue does (including the place 7600 to 1440 placement rule) |
| `x3.battle` | `enemy1` 18 to 186, `enemy2` 0 or 18 to 186, `enemy3` 0 or 18 to 186, `game_over` bool (1) | Requests a battle with those enemies (`x3_battleRequestSet`) after checking that the place has a battle map and a matching formation |

`port/x3_debug_tester.c` also declares nine plain-record look and sound actions that run between two frames (`ZDBG_AT_ANY_FRAME`):

| Action | Parameters | What it does |
| --- | --- | --- |
| `x3.map_color` | `r`, `g`, `b` 0 to 255 | Sets the stage colour scale (`state->vector850`) |
| `x3.clear_color` | `r`, `g`, `b` 0 to 255 | Sets the frame clear colour (`x3_gEnvFlags.color`) |
| `x3.fog` | `on` bool, `near`, `far` 0 to 100,000, `min`, `max` 0 to 100, `r`, `g`, `b` 0 to 255 | Applies or clears the stage and actor fog override (distances and min/max in hundredths) |
| `x3.light` | `kind` 0 to 3 (`ambient`, `light1` to `light3`), `r`, `g`, `b` 0 to 255, `dx`, `dy`, `dz` -1000 to 1000 | Sets ambient or directional light 1 to 3 of the stage and player actor |
| `x3.wind` | `kind` 0 to 1 (`dir`, `point`), `index` 0 to 3, `on` bool, `speed` 0 to 10,000, `dx`, `dy`, `dz` -10,000 to 10,000, `global` bool | Configures directional or point wind in slots 0 to 3 |
| `x3.sound_number` | `number` 1 to 279, `mode` -1 to 4 (-1 keeps) | Starts sound number N through `x3_seVoiceStartDefault` with an optional layout mode |
| `x3.sound_music` | `name` | Starts `snd\adx\NAME.adx` on sound slot 0 |
| `x3.sound_stream` | `path` | Starts an ADX file by game path on sound slot 1 |
| `x3.sound_stop` | none | Stops sound effect channels and stream slots 0 and 1 |

Actions declared by `port/x3_battle_tools.c`:

| Action | Parameters | What it does |
| --- | --- | --- |
| `x3.battle_start` | `formation` 1 to 400 (1), `pilot` bool (0) | Runs at the field gate. Sets the battle pilot switch and requests the formation through `x3_battle_tools_request` |
| `x3.battle_win`, `x3.battle_lose` | none (ask for confirmation) | Run between two frames while a character battle is active. Drop every living enemy or party unit to 0 HP through `x3_calcHp` (bypassing invincibility). The game's defeat step ends the battle after the next command |
| `x3.battle_set_hp` | `slot` 0 to 7, `hp` 0 to 99,999 | Runs between two frames while a character battle is active. Sets a battle unit's HP (slots 0 to 2 party, 3 to 7 enemies) clamped to its maximum through `x3_calcHp` |
| `x3.battle_switches` | `pilot` bool, `invincible` (`off`, `party`, `enemy`, `both`), `ichigeki` bool, `defeat` bool, `stock` bool | Runs between two frames. Updates the battle pilot and any switches named in the request (unnamed switches keep their current values) |

### Developer panels and watch values

Six developer panels cover state, graphics and sound:

- `x3.flags` (`port/x3_debug_panels.c`, group State): Shows the scenario number (`getSceneFlag`), a selector for the five flag kinds (`bit`, `byte`, `enemy`, `enemy2`, `treasure`), a number lookup with a "show its page" button, either non-zero byte values or 256-bit pages, and a 64-entry ring log of flag and scenario changes recorded by the developer detector `x3.flags.changes`.
- `x3.units` (`port/x3_debug_panels.c`, group State): Lists all live map units in `x3_gMapUnitTable` (up to 255 slots), showing slot (with `*` on key 0, the player), lookup key, spawn kind, model flags, position, facing turn, and owner slot index.
- `x3.actors` (`port/x3_debug_panels.c`, group State): Lists active actors in `x3_XenoActorActiveTable` with pool slot, owning map unit, position, facing, draw flags, parent link status and model name.
- `x3.camera` (`port/x3_debug_panels.c`, group Graphics): Shows studio cameras 0 and 1 (state, active flag, position, rotation and FOV) and whether the free camera is replacing the picture.
- `x3.audio` (`port/x3_debug_tester.c`, group Sound): Shows left and right output peak meters with a 120-sample history plot, active PCM stream queues, active voice count and layout mode, and a table of sound driver voices (slot, note, sequence or tone, ADSR envelope bar, channel/MIDI, pitch and L/R volume).
- `x3.limits` (`port/x3_detectors.c`, group State, "Limits of the original"): Shows usage bars for the upper memory pool, active heaps, deepest script operand stack (of 128 words), script threads in use (of 32), actor pool slots, effect records and sound voices.

The watch values (group State) are `x3.place`, `x3.previous_place`, `x3.entry_marker`, `x3.loop_flags`, `x3.money`, `x3.units_in_use` (of 255), `x3.pool` (upper memory pool bytes of `X3_MEM_UPPER_SIZE`), `x3.heap5` (actor matrix heap 5 bytes), `x3.actors_in_use` (of 128), `x3.effect_records` (`SEF_EFFECT_RECORD_POOL_COUNT`), `x3.voices` (`X3_SND_VOICES`), `x3.script_threads_in_use` (of 32), and `x3.script_stack` (of 128 words).

### World layers

`port/x3_debug_world.c` declares twenty read-only layers for the base's world drawing. The view comes from the first active studio camera (0 or 1): its view matrix, screen scale, and screen offset relative to the 4096-unit drawing space centred on 2048. While the free camera draws, that camera holds the free pose so the shapes match the picture. Most layers carry pick tags so picking in the world describes the underlying unit, actor, collision record, jump point, marker, locator, field AI slot, battle unit or battle formation slot.

| Layer | What it draws |
| --- | --- |
| `x3.units` | Live map units (`x3_gMapUnitTable`): collision circle, facing line, height line, and key/kind label, coloured by spawn kind (player green, cast red, person blue, door/box/pickup/save point yellow, locator magenta, others grey) |
| `x3.camera` | Studio camera 0's travel position, look direction line, and FOV label |
| `x3.walk_mesh` | Floor collision triangles (group `0x0100`), coloured by kind code (plain floor green, walls red, no floor grey, exits magenta, elevators orange, special grounds yellow, code 4 blue) |
| `x3.actor_ground` | Floor collision groups currently bound to live non-player actors |
| `x3.exits` | Exit floor triangles (kind codes `0x0100` to `0x01FF`) labeled with their jump number |
| `x3.jump_points` | Active jump points (`state->jumpPoints`) as magenta spheres labeled with id, destination place, and destination entry |
| `x3.markers` | Map marker table (`state->markerEntries`) as yellow pins and circles labeled with marker id |
| `x3.keep_off` | Keep-off collision groups (`0x0Bxx`) as orange bounding boxes and sweep triangles |
| `x3.camera_areas` | Camera area boxes (`0x04xx`) labeled with group type and keep id |
| `x3.camera_mesh` | Camera mesh triangles (group `0x0600`) |
| `x3.camera_guides` | Camera guide triangles (group `0x0200`) |
| `x3.sound_areas` | Sound area triangles (group `0x0700`) |
| `x3.light_areas` | Floor light area triangles (group `0x0A00`) |
| `x3.triggers` | Locator map units (spawn kind bit `0x1000`) as vertical wall quads between their two endpoints with facing line and trigger kind label (magenta while armed, grey once cleared) |
| `x3.enemies` | Field AI slots with behaviour section 7: territory radius circle, home facing line, slot number, and a link line to the live actor |
| `x3.lights` | Directional light vectors (lights 1 to 3) and ambient colour currently applied to the player actor |
| `x3.skeletons` | Joint hierarchies and bone links of every live visible root actor, distinguishing locators/joints, dynamics nodes (white) and static nodes (gold) |
| `x3.joint_numbers` | Numeric joint indices drawn at each bone transform of live visible root actors |
| `x3.battle_units` | Active battle units (slots 0 to 2 party green, 3 to 7 enemies red, untargetable grey) with radius circle and key/HP label. Available only during a battle |
| `x3.battle_positions` | Party and enemy battle formation spots (`x3_partyRecordTableGet`, `x3_enemyRecordTableGet`) with cross, circle, facing arrow, unit id label and link line to the matching active battle unit. Available only during a battle |

Three actions in `port/x3_debug_world.c` run between two frames: `x3.world_label_range` (`metres` 0 to 1000, default 30, also exposed in the World drawing panel) limits 3D world labels to that distance from the player or camera (0 shows all labels), `x3.world_measure` writes the submitted, drawn, and label counts of every `x3.*` world layer (including disabled layers) to channel `x3.world`, and `x3.unit_pixel` (`slot` 0 to 254) projects a live map unit's feet and top point into game picture pixels and logs them.

### The free camera

`port/x3_freecam.c` replaces studio camera 0 during drawing without altering the game's own camera logic. `x3_freecam_apply`, called right after `x3_xglCameraMove` in `x3_cameraSyncMove` (`src/main/game_camera.c`), saves the game's travel pose (position, XYZ angles in radians, and FOV). While the free camera is active and not attached, it writes the controller's pose into the travel record and calls `x3_xglCameraMove` again while saving and restoring `x3_xglMatrixStack`, so the entire draw pass uses the free pose. `x3_freecam_restore`, called at the start of `x3_cameraUpdateFrame` (`src/main/game_camera.c`), `src/main/battleMode.c`, and `src/ov04/minigame_main.c`, puts the game's pose back before the next frame reads it.

"Go to the player" targets the player unit's feet in the field (map unit key 0) or the first living party unit's feet in a character battle. While the free pose is active, `x3_freecam_draw_switches` and `x3_freecam_draws_all` apply the controller's draw switches: `ZDBG_FREECAM_NO_FOG` disables model fog, `ZDBG_FREECAM_NO_FILTERS` skips glow work passes and echo blur or glow, and `ZDBG_FREECAM_NO_CULLING` bypasses view culling ([field](field.md)).

### Picking

Scene items encode the model file address in bits 16 to 59 of the item key, the part index in bits 0 to 15, and the draw pass tag in bits 60 to 63 (0 for the model, 3 for the flat shadow, 4 for the shadow receiver, and 5 for the shadow caster). When a pixel is picked, `port/x3_pick.c` matches the key against live map units (`x3_gMapUnitTable`), the stage map model (`stageModel`), and all active actors in the pool (`x3_XenoActorPoolGet`, such as battle units and model effects). It reports the owner, model name, part index, and draw pass, or reports that no owner holds that model file.

### The script debugger

`port/x3_script_debug.c` debugs the Episode III SB script machine ([the script machine](script-machine.md)). It connects through `x3_script_hooks.h` and feeds the base's script panels (`x3.script_threads`, `x3.script_debugger`, `x3.script_calls`), alongside Episode III's own `x3.script_memory` panel (an image's global table and a thread's operand stack).

Episode III's machine uses byte-addressed bytecode with big-endian operands (99 opcodes) and tagged stack words (null, number, string index, operand, entry position, message), with 32 thread slots (`X3_SB_THREAD_COUNT`) and 128-word operand stacks (`X3_SB_STACK_WORDS`) shared by the resident place and battle images.

The machine runs once per frame from `x3_sbRunThreads`. The debugger can hold it between frames (before the next pass starts, while the rest of the game continues) or before an instruction inside a pass (at a breakpoint or instruction step). When resumed, the pass continues from the stopped thread's position in the pass ring so no thread runs twice in a frame, and the thread does not re-trigger the same breakpoint until its program counter moves.

A breakpoint is a comma-separated list of up to 8 places:

| Form | Stops |
| --- | --- |
| `NAME` | Before a native call of that method name (any owner), or before an entry of that name in an image's name table |
| `OWNER.NAME` | Before a native call of a specific owner |
| `@POS` | At byte offset `POS` (decimal or `0x`) from the start of the code stream in any image |
| `imgN@POS` | At byte offset `POS` in image number N (numbered in the order images first started a thread) |

The program option `--debug-break` sets a breakpoint at start. The developer actions (all running between two frames) are:

- `x3.script_break` (`places`): sets the breakpoint list, or clears it when empty
- `x3.script_stop`: holds the machine at its next pass
- `x3.script_resume`: resumes a stopped machine
- `x3.script_step` (`count` 0 to 100,000): while stopped, 0 runs one frame pass and N runs N instructions
- `x3.script_trace` (`on` bool): switches the 1024-entry ring buffer of native calls (arguments, results, and waits, counting each waiting call once)
- `x3.script_dump` (`calls` 0 to 1024): writes every active thread and the last N recorded native calls to channel `x3.script`
- `x3.script_flags` (`bit` -1 to 8191, in `port/x3_script_flags.c`): scans loaded script images for constant `runtime.getFlag` and `runtime.setFlag` calls (indices 4096 and up denote save flag bytes `N - 4096`), listing matching calls or every constant call in the log along with the count of calls that used computed indices

### Detectors

Detectors are read-only checks that report problems through the base's problems hub for manual testing and automated runs ([problems, detectors, stand-ins and the run report](../base/problems-and-reports.md)). None changes the game, and each can be toggled by id or all at once through the developer action `x3.detectors name=ID|all on=0|1`. Thresholds are in logic frames, 30 to a second.

Fourteen tester detectors are registered by `x3_detectors_register` (`port/x3_detectors.c`), in addition to the developer detector `x3.flags.changes` (`port/x3_debug_panels.c`) that feeds the Flags panel:

| Detector | What it reports |
| --- | --- |
| `x3.script.guard` | A guard of the script machine fired (a division by zero, too few arguments for a native, or another jump request) |
| `x3.script.no_yield` | A script thread ran two million instructions without yielding |
| `x3.script.fatal` | The script machine stopped for good (for example a stack overflow or bad opcode) |
| `x3.missing_native` | An image imported a native call that no registered owner table has (also recorded in the `missing_natives` stand-in list) |
| `x3.file.missing` | A file the game asked for is not in the file system |
| `x3.heap.assert` | The original's heap library tripped an assertion |
| `x3.save.read` | A saved game could not be read back from the save store |
| `x3.script.wait` | A thread waited for a minute of game time in a non-`talk` native call (the time a script has the main menu, a shop or a movie open does not count) |
| `x3.scene.stall` | No script native was called for a minute of game time while a script held the place, no `talk` native waited for the player and no script had the main menu, a shop or a movie open (`mm.OpenMenu`, `mm.OpenShop`, `runtime.mpeg2`) |
| `x3.scene.load` | The file layer read continuously for 20 seconds |
| `x3.battle.stall` | An enemy turn lasted a minute without a turn beginning or ending |
| `x3.limits` | A heap, pool, script stack, script thread table, actor pool, effect record table or voice bank reached 90 percent or full capacity |
| `x3.values` | An actor or camera position or matrix row became non-finite (`x3.nan`) or moved past 1,000,000 units (`x3.runaway`) |
| `x3.sound.voices` | Every voice of the sound bank sounded continuously for a second |

The first seven are fed by hooks called directly from the game where the fault happens (`port/x3_detector_hooks.c`). Their per-turn checks arm each hook for the next four frames while the detector is enabled (all seven start armed before the first turn). The remaining seven run once per turn using `X3DetectGameView` from `port/x3_debug_panels.c`, which excludes overlay 4 (HaKox) from field game time and script-hold checks so `x3.scene.stall` and `x3.script.wait` do not false-fire during the minigame. `port/x3_detectors.c` also holds `x3_detect_fall_step` and `x3_detect_softlock_step` ready to be wired for 3-second falls past 2000 units (`x3.fell`) and 30-second soft locks (`x3.softlock`).

### Endless loops of the original

The original script machine (`src/main/sb_vm.c`) enters an empty endless loop in four places where it cannot continue: an image without the `SB  ` magic (`x3_sbStartImage` and `x3_sbImageLinkImports`), a library image without the `SBL ` magic (`x3_sbLibraryLink`), and a machine fault (`x3_sbFatal`). In the port, `x3_sbFatal` reports the fault through `x3_script_hook_fatal` (`x3.script.fatal`), and all four call `sbStopForGood()`, which calls `x3_xglSleep()` each round. The game stops without freezing the window, the overlay stays responsive, and automated runs can still exit cleanly. Both `x3.travel` and the `scene=` argument refuse a place that has no `cf\NNNN.t` resource list.

## Where the code is

| Path | What it holds |
| --- | --- |
| `port/x3_debug_content.c` | Registration of all debug content and the `tester` and `scripts` layouts |
| `port/x3_debug_panels.c`, `x3_debug_actions.c`, `x3_debug_tester.c`, `x3_debug_data.c`, `x3_debug_places.c` | Read panels, watch values, where/state/stats text, field gate, flag/place/item/party/growth/save/battle actions, `batdat.bin` name lookups, and the travel panel |
| `port/x3_battle_tools.c`, `x3_battle_pilot.c`, `x3_battle_report.c`, `x3_effect_probe.c`, `x3_sound_probe.c` | Battle panel and actions, battle switches, battle pilot, battle report, effect probe, and sound probe |
| `port/x3_debug_world.c`, `x3_freecam.c`, `x3_pick.c` | World layers, world measurement and unit pixel actions, free camera, and picking |
| `port/x3_script_debug.c`, `x3_script_flags.c` | Script debugger, memory panel, script actions, and flag call scanner |
| `port/x3_detectors.c`, `x3_detector_hooks.c` | Detectors, limits panel, detector hooks, and step functions |
| `port/x3_debug_tools.c` | Debug option switch for the font's debug print and field debug pad chords |

## How it is checked

`tests/test_x3_script_debug.c` builds a small SB image in memory and runs the script debugger on the game's machine without a window or game data, covering breakpoint forms, stops, resuming across two threads without double-running, pass and instruction stepping, native call tracing, machine readers, the 32-thread and 128-word limits, guard and no-yield hooks, flag scans, wait and stall detector steps, and a menu, shop or movie that a native runs inside its call, which the registered stall detector does not count, nor the wait detector for a thread that waits beside it. `tests/test_x3_debug_actions.c` links the game code with stand-ins for the field and verifies action registration, range and choice validation, gate waiting, plain-record actions (flags, scenario number, flag copy, money, items, roster, play time, battle request, debug text), travel and travel-back, place listing, empty name lookups before `batdat.bin` loads, and English and Spanish interface strings. `tests/test_x3_probes.c` verifies the battle and effect probe parsers, battle switches, battle report writer, and pick key matching.
