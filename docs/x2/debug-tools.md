# Debug tools of Episode II

Two sets of debug tools belong to Episode II. The first is what the original game itself carried: a font feature that prints debug text, and the developers' test programs. The second is what the module adds to the base's debug panels, the windows shown with F1, which the code calls the overlay (`zdbg_overlay`, `--overlay`): panels for testers and developers, actions that change the game, layers that draw into the world, a free camera, a pick tool, a debugger for the script machine and detectors that watch for faults. The base's tools are explained in [debug panels](../base/debug.md) and [world drawing, free camera, picking and render views](../base/debug-world-tools.md).

The module's side is in `games/x2/port`: `x2_debug_content.c` declares it, and the files named in each section hold the parts. The module's panels only read the game's records, except the tester actions, which change the game at a safe point.

[← Back to the index](README.md)

## Part 1: the game's own developer tools

### The debug text

The retail game masks off the font's debug print, which the developers' test programs and a few debug lines of the field write with. The module can switch it on. The setting `game.x2.debug.menus` turns it on for every session, and the game argument `debug=1` turns it on for one run (`debug=0` turns it off for one run). `port/x2_debug_tools.c` keeps the switch and calls `x2_xglFontDebugPrintEnable`. The game argument overrides the setting. The tester action `x2.debug_text` switches it between two frames while the game runs. Episode II's code has no debug menus of its own, and the setting's description says so ([options and defects](options-and-defects.md)).

### The developers' test programs

The original's launcher had a table of developers' test programs, each an overlay number and an entry. `port/x2_boot.c` holds that table, and the game argument `test=` runs one ([automated runs](automated-runs.md#test-programs)). The programs that exist in this game:

| Slot name | What it does |
| --- | --- |
| `YajimaTest` | A debug menu with the title SELECT and a clock line. The selected row runs its own action |
| `YamamotoTest` | Runs the battle scene driver with the battle config menu. The menu has rows for the think, the monster set, the three party members, invincibility, one-hit kills, learning everything, the cut scene flag, fusion and the members, with an equip page for the selected unit and a script page |
| `YosikawaTest` | A test of the interface: text entries, choice menus and the stat analysis display |
| `ItaiTest` | Clears the frame and sleeps for ever |
| `resetWaitForPad` | Shows RESET until Select and Start are held together |
| `YtachiTest`, `ov01Dummy` | Do nothing |

The table also has slots without a program. Some are empty, some name code that was in a development overlay that the disc does not hold, and `testMenuRun` loads such an overlay first. A slot without a program logs a warning with its reason and the launcher word and the game goes on. The original waited for ever on the overlay that the disc does not hold.

## Part 2: what the module adds to the debug panels

### Registration

`x2_debug_register` is the module's `register_debug` hook. It declares, in order, the panels, the script debugger, the detectors, the tester actions, the world layers, the free camera and the pick tool. It also declares two layouts, groups of panels that open together: `tester` (`x2.where`, `x2.travel`, `x2.tester`, `x2.party`, `x2.battle`, `x2.members`, `x2.items`, `x2.time_save`) and `scripts` (`x2.script_threads`, `x2.script_debugger`, `x2.script_calls`, `x2.script_memory`). Two more hooks of the descriptor describe where the play is in one sentence, `x2_debug_where_text` for problem reports and `x2_debug_state_text` for the performance panel.

The where sentence names the place, the entry key, the next place, whether the player is in control or what holds the player, the party's ids, the control word, the play time and the balance. Outside a play session it says so.

### Tester panels and actions

Panels for testers (group Test):

| Panel | What it shows |
| --- | --- |
| `x2.where` | The mode of the game, the place, the next place, the entry key, the control word, whether the player is in control, the party with the members' names, the battle state, the play time, the money and, under Details, the disc, the frame, the waiting file requests and the threads |
| `x2.travel` | The places of the game (every place that has a place script in the data) as a list, the entry key, Travel, and the way back to the place the last travel left. Below, a map of the game's map table, an entry key and Load the map (`x2.map`) |
| `x2.tester` | The tester actions as buttons: flags, event flags, the money, recovery and the debug text |
| `x2.party` | The members of the party with their level, HP and EP as the battle slot table keeps them |

The tester actions change the game. Each runs at the field gate, one point in the camera update of the field's frame (`x2_debug_gate`, called from `game_camera.c`) that is reached while the player is in control. A request waits until the field reaches the gate, and the panel says why it waits: not in a play session, a battle is running, the field is leaving for another place, the game is paused, the place has just loaded, a cut scene or a script holds the player, or the field has no player yet. An action that took the frame, such as a travel, leaves the next ones for the next frame. Each action does what the game's code does for the same change.

| Action | Parameters | What it does |
| --- | --- | --- |
| `x2.travel` | map 1 to 9999 (1010), entry -2 to 32767 (-1) | Writes the next place and the entry key, as a script's jump does, and the field loop leaves for the place. A map number that has no place script in the data (`cf\scNNNN.sb`) is refused with a result that says so, since the script machine would have no image to start for it. The Travel panel lists the places that exist |
| `x2.map` | map: a name of the game's map table whose model is on the discs, entry -1 to 32767 (-1) | The original debug menu's map change: the place that runs loads again, and the first map its script asks for (the native `mapChange`, `games/x2/src/main/runtime.c`) is the chosen one. The player starts at the entry key on that map, or at its first entry for -1 or a key the map does not have (`x2_debug_map_entry_fallback`, called by `game_data.c`). It is the only way to see the maps no place uses (E2_KML10, E2_MOM16, E2_EVE27). E2_EVS02 and E2_EVS03 do not draw yet: the game asks for a model key the render pack does not hold |
| `x2.flag` | offset 0 to 2047, count 1 to 31, value | Writes count bits of the script flag area from a bit offset, as the script call `setFlag` does. A range outside the area is refused |
| `x2.event_flag` | index 0 to 511, value -128 to 127 | Writes one of the 512 event flags of the game work |
| `x2.money` | amount 0 to 10000000 | Sets the party's money |
| `x2.recover` | none | Sets the HP and EP of each party member to the maxima that equipment and level give |
| `x2.debug_text` | on | Switches the font's debug print. It runs between two frames and needs no gate |
| `x2.flags_copy` | keep | With keep on, copies the flag area of the save image; with keep off, puts the copy back |
| `x2.travel_back` | none | Goes back to the place the last `x2.travel` left, by the entry key that place had been entered by |

The party, item, play time, save and battle actions are declared by `port/x2_debug_tester.c`. They run at the gate as well, except where the table says otherwise.

| Action | Parameters | What it does |
| --- | --- | --- |
| `x2.party_add`, `x2.party_remove` | id 1 to 15 | A member joins or leaves the party (`ptAddMember`, `ptRemoveMember`). The ids 11 to 15 are the E.S. units |
| `x2.leader` | id 1 to 15 | The member joins if needed and becomes the one the field shows (`ptPlaceMember`) |
| `x2.level` | id, level 1 to 99 | Raises a member through the experience calls of the battle result |
| `x2.experience` | id 1 to 15, amount | Adds experience as the battle result does: the total the menus show grows (capped at 99999999) and `calcLvUp` steps the level up with its growth |
| `x2.hp` | id 1 to 15, hp, ep (-1 keeps) | Writes HP and EP into the battle slot table, capped at the maxima `calcTotalParaMenu` gives |
| `x2.points` | id, exp, skill, class (-1 keeps) | Writes the experience and the two point pools the menus show |
| `x2.learn` | id 1 to 10, kind, value | Kind `skill`: effect code 1 to 59 (`dataSkillLearnSet`). Kind `ether`: flag 1 to 104 (`dataEtherLearnSet`). Kind `pair`: pair attack 1 to 16 for both members of the link (`slotPairSet`). Kind `tree`: a record of the skill tree (group * 32 + slot * 4 + sub, 0 to 111), taken with `selectionApplyEntry`: the group and the slot are opened and the costs in class points and skill points are added first, so that the pools stay as they are |
| `x2.set_ability` | id 1 to 10, slot 1 to 4, entry -1 to 118 | Places a skill the member has taken in a slot of the equip list as the list's Circle press does (`menuPlaceKey`), and takes it out again with -1. The slots fill without gaps, and the fourth opens with the tree entry 1-7-1 |
| `x2.equip_accessory` | id 11 to 15, slot 1 to 3, item 0 to 254 | Equips an accessory of the item box (category 2) on an E.S. unit of the party: it leaves the box, a replaced one goes back, and `calcAccEquipOrg` makes the unit use it. Item 0 takes the slot's accessory off |
| `x2.item` | category 1 to 4, id, count | Sets the quantity of an item through the data box's own calls |
| `x2.play_time` | h, m, s | Sets the play time the menus show |
| `x2.save`, `x2.load` | none | Opens the game's save screen or its load screen. The save screen opens as the menu's Save card opens it: the save loads where the party stood |
| `x2.battle` | set, party, level, learn | Starts a battle with an enemy group. The party ids, the party's level and learning everything are options of the start |
| `x2.battle_switches` | pilot, invincible, ichigeki, stock | The switches of the battle tools. Runs between two frames. The key `defeat` of the start arguments is not among them |
| `x2.movie` | name | Plays a movie of the movie folder by its name (for example `s010100`) with its captions, through `GameMpeg2Play`, the call of the scripts' `mpeg2`. The movie plays to its end or until it is skipped |
| `x2.sound_effect`, `x2.sound_music`, `x2.sound_stop` | bank, slot, note; name | The sound probe's calls. They run between two frames |
| `x2.sound_voice` | name, volume -1 to 127 | Plays the ADX stream of the sound folder with that name on the first stream slot, as the scripts' `adxLoad` and `adxPlay` do. Runs between two frames |

Episode II has no counterpart of three tools of Episode I. The characters have no weapons to change: what they equip are skills from their tree, and the E.S. units equip accessories, so `x2.set_ability` and `x2.equip_accessory` take the place of the weapon, ability and part actions. There is no front line of the battle party to set slot by slot: the battle takes the first three members of the front slots, and `x2.party_add`, `x2.party_remove` and `x2.leader` order them. The original's drawers of the field objects draw nothing in the shipped game, so the world layers stand in for its display switches.

### The look of the scene

The look actions write what the scripts' light, map colour and fog calls write, and the wind table of the dynamics. They are plain records that the draws read, so they run between two frames and wait only until the place has loaded.

| Action | Parameters | What it does |
| --- | --- | --- |
| `x2.light` | set 0 to 15, kind, r g b 0 to 255, dx dy dz -100 to 100 | Writes one part of a light set of `gameWork.lights` as `setLight` writes it: kind `ambient`, `light1` to `light3` or `fourth`, colour out of 256, direction out of 100. The map objects blend to the new values: the records that use the set are made to start their area blend again. A set is used where the light area of that number is, so the set 1 to 15 take the place of Episode I's floor lights, and the set 0 is the light outside every area |
| `x2.map_color` | r g b 0 to 2550 | Writes `gameWork.mapColor`, the colour the map is drawn with, out of 255 |
| `x2.clear_color` | r g b 0 to 255 | The clear colour of the render services (`xglRenderClearColor`), with the alpha it has |
| `x2.fog` | near far min max, r g b | Writes the map's fog and the fog of every model of a map record as `setFog` with the key -1 does, in the units of the script call. A near or far of 0 turns the fog off |
| `x2.wind` | kind, index 0 to 3, on, speed, dx dy dz, global | Writes an entry of the directional or point wind table (`tiWindDirSet...`, `tiWindPointSet...`). The wind animation of a collision set writes the table every frame, so the field's gate writes the wind of the action again each frame until `x2.light_restore` |
| `x2.light_hold` | on | While on, the gate writes the changed lights, map colour, clear colour and fog again every frame of the field, after the game's own code wrote them |
| `x2.light_restore` | none | Writes back the values kept before the first change of each kind, turns off the winds of the actions and ends the hold |
| `x2.light_text` | form `actions` or `script` | Writes what was changed to the log as the action lines that make it again, or as the script calls (`setLight`, `setMapColor`, `setFog`) |
| `x2.display` | actors objects entries camera | Switches the world layers of the field objects |
| `x2.world_label_range` | metres 0 to 1000 (30) | Draws the labels of the world layers only within that distance of the player; 0 draws them all |
| `x2.world_measure` | none | Writes to the log what each world layer submits now, also for layers that are off. For checks from the command line |
| `x2.actor_pixel` | slot (-1 for the party's first unit or the player) | Writes to the log the pixel of the picture where the actor's chest is, or that the slot is empty or the actor not in view. For checks from the command line |

The values of a kind are kept the first time an action changes it. The gate's per-frame call comes before its early return, so the hold and the winds work in the field only: a cut scene or a battle does not reach the gate.

### Skills, equipment, look and media panels

The lists of members, items (in the four boxes), skills, ethers, pair attacks, skill tree entries and equip list entries show names. They come from the same `bat.dat` calls the menus use, so no game text is in the program. The combos of movies, streams, sound banks and songs read the packs' file index at run time. They look for the packs in the data folder beside the user data (`<user data>/x2/main.zpk`, `disc1.zpk`, `disc2.zpk`); with `--pack` pointing elsewhere the combos stay empty and a hint says that names are typed. The Members panel has Make leader and Remove buttons and a table of the party, the Items panel a money row, the four boxes with names and a held-items table, and the skills panel learn tables, the equip slot table and Put in the slot. `x2.story_flags` has a search that shows the page of a flag and a reader for a bit field; it scans the running place only.

Beside the panels above the tester group has `x2.battle`, `x2.members` (with the level, experience, HP, EP and points of the member chosen), `x2.items` and `x2.time_save` for the party, item, play time, save and battle actions, `x2.story_flags` (one flag field of the save image with its value, the scripts of the running place that name it, Set and Clear, the copy of all flags that can be kept and put back, and the table of the flags the running scripts use), `x2.sound_test` (a sound effect of a bank at a note and music by name, through the sound probe), `x2.text_check` (every entry of the game's text tables with its control codes written out) and `x2.collision` (the floor under the player as the game's own ground probe reads it, and the switches of the layers that draw the map's collision). Three more panels cover the actions of this part: `x2.abilities` (HP and EP, experience, learning, skill slots and the accessories of the E.S. units), `x2.look` (the map and clear colours, the fog, the light sets, the wind, the hold, the restore, the text, and the world layers) and `x2.media` (a movie, a voice stream and a stop). The developer group has `x2.audio`, with the level of the mix, the stream players and the 48 voices, and `x2.limits` ("Limits of the original"), with bars for how full the original's fixed heaps 0 to 5, the model library's queues, the actor pool, the map object records, the effect records, the script threads, the deepest script stack and the sound voices are. The look panel shows the live current values of the map colour, the fog and the light sets.

### Developer panels

Panels for developers: `x2.flags` (the script flags as the save image's bit area, the event flags and a record of their changes, made by the detector `x2.flags.changes`), `x2.actors` (the actors of the pool with their records), `x2.objects` (the map object records) and `x2.camera` (the game camera's records and the studio camera the picture is drawn with). The watch values are the place, the next place, the entry key, the control word, the balance, the slots of the actor pool in use, the map object records in use (of 256) and the script threads in use (of 80).

### World layers

The module declares layers for the base's world drawing, made from the game's own records. They only read. The collision of the map is read through `UnduDataGetHeader`, the call the game's own probes make, one group type at a time.

| Layer | What it draws |
| --- | --- |
| `x2.actors` | Each actor of the pool: a circle for its collision, a line for its facing and a label with its slot and record. The player is white, a hidden actor is grey, an actor with a record is blue and one without is orange |
| `x2.objects` | The map object records without an actor, as a sphere with a label (the record, the id, the type and, for the extra objects, the kind: trap, box, save point, dummy or item): models green, movers yellow, flags violet, the others grey. A record that moves between a closed and an open position (a door, a lid, a lift) also shows the line between them |
| `x2.entries` | The entry points of the place with their entry keys. The entry key in use is white |
| `x2.camera` | The game camera's position and look-at point, which the free camera does not move |
| `x2.walk_mesh` | The floor triangles of the collision block (group 0x100, one entry per ground id): plain floor green, walls red, elevator floors orange, slopes yellow, exits to another place magenta, enemy territories blue, floor the probes skip grey. Edges that have no neighbour are red. The ground the player stands on is stronger |
| `x2.exits` | The floor triangles that jump to another place (kinds 0x100 to 0x11f), with the number of the jump record |
| `x2.territories` | The floor triangles of the enemy territories (the kinds of `eneTerritoryID`) with the territory number. The places of the data give none of those kinds to their floor, so the layer is empty there |
| `x2.keep_off` | The keep-off groups (0xb00) that elevators and movers switch, one colour per keep id |
| `x2.camera_zones` | The camera track group (0x600): the camera record each triangle's kind picks, with the record's number, the one in use stronger, and the eye and look-at point of the fixed cameras |
| `x2.camera_surfaces` | The ground the camera's eye and look-at probes read (group 0x200) |
| `x2.footsteps` | The footstep sound groups (0x700), one colour per id |
| `x2.light_areas` | The light blend areas (0xa00), one colour per area |
| `x2.triggers` | The locator records (map object records of kind 7 with a search shape): the segment the player crosses, or the circle or square around the record whose size is the distance to the partner record, with the shape and the partner |
| `x2.enemies` | For each record that has an enemy state: the circle of its area, the circle of its notice range, the two lines of its sight fan, its route nodes with their links, its path points and a line to the point it moves to |
| `x2.ladders` | The ladder table: the foot, the height, each rung and the id |
| `x2.lights` | The three parallel lights of the player's actor as lines from where the light comes from, in their colours, and the ambient colour |
| `x2.skeletons`, `x2.joint_numbers` | The joints of every actor with the bones between them, by the real node table of the hierarchy as the motion solver numbers it, and the joint numbers |
| `x2.actor_ground` | The floor group each actor other than the player stands on, in the actor's colour |
| `x2.battle_units` | The battle's units (slots 0 to 2 the party, 3 to 7 the enemies) with a circle of their size and their hit points. Only while a battle runs |
| `x2.battle_positions` | The table of the effects' positions, which positions are taken and by which side, a line from each unit to its place, and the camera in use with both ends of a camera move. Only while a battle runs |
| `x2.light_packs` | The studio's light packs (point, spot and box lights). No place of the data registers one, so the layer draws nothing there |

The view comes from the first active studio camera: its view matrix, screen scale and offset. While the free camera draws, that camera holds the free pose, so the shapes match the picture. Each shape carries a pick tag, so that picking in the world finds the actor, the record, the triangle or the entry point and describes it in words. The labels are drawn within a range of the player (30 by default, `x2.world_label_range`). Episode I's layers for the ground of the placement points of scripts and for the scripts held by characters have no counterpart: the scripts of Episode II address map object records, not actors, and the threads and what they wait for are in the script panels.

### The free camera

The game's camera records go on unchanged. The camera update writes the studio camera's travel (position, rotation, field of view) every frame and moves the camera, which builds the matrices that the drawing reads. While the free camera is on and not attached, `x2_freecam_apply`, called right after that move, replaces the travel with the controller's pose and moves the camera again, so that the whole drawing (models, map, effects, shadows) takes the free pose. `x2_freecam_restore`, called where the next update begins, puts the game's travel back first, so that the game's code reads its camera as without the free camera. The stick directions of the player turn with the game's camera, not the free one. The game's pose is kept for the controller, and the point that "go to the player" goes to is the player's chest. A cut scene's evaluator moves the studio camera itself, without the camera update. There the camera is replaced for each picture in `x2_xglStudioStepShow`, and `x2_xglStudioStepRestore` gives the game its own camera back after it ([field](field.md#cameras)).

### Picking

The draw path names the owner of each draw by a key made of the address of the model file and the part index. When a pixel is picked, `x2_pick.c` says what the model is: an actor of the pool and the map object record that holds it, the map's model or a map object's model. A model that none of the game's records names is reported as having no owner.

### The script debugger

`port/x2_script_debug.c` is a debugger for the script machine ([the script machine](script-machine.md)). It uses the machine's hooks and feeds the base's script panels (`zohar/zscript_inspect.h`), which show the threads, a thread's frames and instructions, the record of engine calls and the machine's memory.

The machine runs once per frame and every thread runs, in the order of the thread table, until it yields or waits. The debugger can hold it in two places: between frames, so that the pass does not start while the rest of the game goes on, and before an instruction, so that a breakpoint or a step stops the pass inside the thread that is about to run it. The pass goes on from that thread when the machine is resumed, so no thread runs twice in a frame because of a stop. A thread that is still at the instruction it was stopped at does not hit the same breakpoint again after the resume.

A breakpoint is a list of places separated by commas.

| Form | Stops |
| --- | --- |
| `NAME` | Before an engine call of that name, any owner, or before a thread starting at the entry of that name in an image's name table |
| `OWNER.NAME` | Before an engine call of an owner |
| `@POS` | At the code position POS, in halfwords from the start of the code, in any image |
| `imgN@POS` | The same in the image numbered N, in the order the images first started a thread |

The program option `--debug-break` sets a breakpoint at start. The developer actions are `x2.script_break`, `x2.script_stop`, `x2.script_resume`, `x2.script_step` (count 0 runs one pass, count N runs N instructions), `x2.script_trace` (a record of engine calls with their arguments and results, in a ring buffer) and `x2.script_dump` (writes the threads and the last calls to the log). The debugger keeps a count of the engine calls (a call that waits is counted once, not for each frame) and a list of fault reports. `port/x2_script_flags.c` scans the loaded images and records which flags their code reads and writes, for the flags panel.

### Detectors

Detectors are checks that only read the game's records and report what looks wrong through the base's problems hub, for a person testing by hand and for automated runs ([problems, detectors, stand-ins and the run report](../base/problems-and-reports.md)). Each can be switched off by its id, and none changes the game, so a run stays the same with them on or off. The developer action `x2.detectors` with `name=ID on=0` or `name=all` switches them from the command line or the console. Most run once per turn of the program. Their thresholds are in logic frames, 30 to a second.

| Detector | What it reports |
| --- | --- |
| `x2.script.wait` | A thread has waited for a minute in an engine call for something the scene must bring about (a camera move, an actor's motion, a fade). Waits for frames and for the message windows are not watched, and the time a script movie plays does not count |
| `x2.scene.stall` | No engine call was made for a minute while nothing asks the player for anything (no window waits for an answer and no script movie plays) |
| `x2.scene.load` | The file layer has been reading for 20 seconds |
| `x2.battle.stall` | An enemy's turn began and a minute went by without a turn beginning or ending |
| `x2.limits` | A heap or table of the original is close to full (90 per cent) or full: the heaps 0 to 5, the actor pool, the map object records, the effect records, the script threads, a script stack, the sound voices and, when the model library gives them, its queues |
| `x2.values` | A position or matrix row of an actor or camera is not a number, or lies a million units away |
| `x2.fell` | The player falls for three seconds in the field |
| `x2.softlock` | In the field, with a script holding the player, nothing asking for an answer and no movie playing, the player pressed buttons at least ten times and for 30 seconds nothing changed |
| `x2.sound.voices` | Every voice of the sound bank sounded for a second |
| `x2.script.guard` | A guard of the script machine fired (a division by zero, too few arguments) |
| `x2.script.no_yield` | A thread ran two million instructions without yielding |
| `x2.script.fatal` | The script machine stopped for good |
| `x2.missing_native` | An image imports an engine call that no table has |
| `x2.file.missing` | A file the game asked for is not in the file system |
| `x2.heap.assert` | The original's heap library found a damaged heap or an impossible request |
| `x2.save.read` | The memory card could not give a saved game back (`xglMcEasyLoad`: the card refused the open, the read or the close; a save that is not there is not an error) |

The last seven are fed by the game's code where the thing happens (`port/x2_detector_hooks.c`). They report only while their detector is on, which the program's turn tells them by arming them for the next four frames. The original's float unit has no infinity and no not-a-number value, so such a value in a position is reported as a fault at once. The problems have English and Spanish titles and advice, and the watch values include the heaps 4 and 5, the effect records (of 64), the sound voices and the deepest script stack ([problems, detectors, stand-ins and the run report](../base/problems-and-reports.md)).

### Endless loops of the original

The original's script machine stops for good in an empty endless loop where it meets data it cannot run on: an image without the script magic (`sbStartImage`, `sbLinkImage`), a library image that is not a library (`sbLibraryLink`) and a machine fault (`sbFatal`). Run as it is, the loop never lets the program's turn run, so the window and the overlay freeze. In the port the stop is reported (the bad images as the problem `original.B2`, a machine fault by the detector `x2.script.fatal`) and the game thread yields every round from then on, so the program stays alive, the overlay shows the problem and the run ends when it is asked to. The game does not go on. The debug overlay's travel and the `scene=` argument refuse a place that has no place script, so that the stop is not reached by a typed number.

## Where the code is

| Path | What it holds |
| --- | --- |
| `port/x2_debug_content.c` | The registration, the where and state sentences |
| `port/x2_debug_panels.c`, `x2_debug_actions.c`, `x2_debug_tester.c` | The panels, the place, flag and look actions, and the party, item, skill, equipment, movie, voice and battle actions with their panels |
| `port/x2_debug_world.c`, `x2_debug_world_map.c`, `x2_freecam.c`, `x2_pick.c` | World layers (the first file the actors, objects, entries, camera, the labels and the range; the second the map, camera, trigger, enemy, ladder, light, joint and battle layers), the free camera and picking |
| `port/x2_debug_places.c`, `x2_debug_tester2.c` | The travel and collision panels, and the story flags, sound test and text check panels |
| `port/x2_script_debug.c`, `x2_script_flags.c` | The script debugger and the flag scan |
| `port/x2_detectors.c`, `x2_detector_hooks.c` | The detectors and their hooks |
| `port/x2_debug_tools.c` | The switch of the font's debug print |

## How it is checked

A test drives the detectors without a window and without game data: each is fed the case that must report and the case that must not, through its step function or its hook, and the problems hub is read back. A second test builds a small script image in memory and runs the debugger on the game's machine, covering the breakpoint forms, stops, steps, the record of engine calls and the reading of the machine, and a script movie that keeps its engine call while a cut scene holds the place: the registered stall, soft lock and wait detectors do not count it, and another engine call that keeps its call as long is reported by all three. Every problem title and advice and every detector label has its English and its Spanish text. A third test (`tests/test_x2_debug_actions.c`) stands in for the play session and runs the actions that touch plain records at the gate and between two frames (the flag copy, the way back of a travel, a travel to a place that has no script and to one that has, the list of places over a folder of script files, the look with its hold and restore, the world layers and their texts), reads the records back, checks that a value out of range or a word that is not a choice is refused, and checks that every sentence the two action files name has its English and its Spanish text. The actions that need the party and item records are run by the program on a place with `--debug-action` and read from the log.
