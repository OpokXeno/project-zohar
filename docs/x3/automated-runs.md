# Automated runs of Episode III

An automated run is a session of the game that nobody plays. The program runs hidden, in its deterministic step mode, from a chosen start, driven by an input recording or by pads at rest, for a number of frames, and writes a report of what it met. The mechanisms are the same for every game and are described in [Automated runs](../guide/automated-runs.md): step mode, the frame limit, input recording and replay, captures, the state hash, the run report and its common members.

Three things are specific to Episode III. The game arguments choose where a run starts, in a place, in a battle, in a sound or effect probe, or in a developers' test program, and when it ends. The game adds its own section to the run report, with the places visited, the frame pacing, the way the event of a place ended, and a full battle section when a battle runs. And the module's detectors watch every run for waits that never end and other faults ([debug tools](debug-tools.md#detectors)).

[← Back to Episode III](README.md)

## Game arguments

Game arguments are given to the program as `--game-arg KEY=VALUE`, as many times as needed. `x3_boot_read_arguments` in `games/x3/port/x3_boot.c` reads them when a session starts. An argument that is not understood, or a value that does not parse, is logged as a warning on the channel `x3.boot` (or on `x3.battle`, `x3.effect_probe`, or `x3.sound_probe` for their own options) and ignored. `zohar --game x3 --help` prints the list (`argument_help` in `games/x3/port/x3_module.c`).

| Argument | What it does |
| --- | --- |
| `scene=ID[,ENTRY]` | Starts the play session in a place instead of the logos and the title |
| `debug=1` or `debug=0` | Switches the original's debug text and field debug pad chords on or off for this run |
| `test=NAME` or `test=INDEX` | Runs a developers' test program once, after the logos in place of the first title screen |
| `sound=SPEC` | Plays one sound or bank in isolation for a step run with `--audio-out`, in place of the logos and the title |
| `battle=N[,KEY=VALUE...]` | Starts a battle with enemy formation N (1 to 400) the first time the field gives the player control. The keys are `pilot=1` (a pilot plays the party through the pad), `turns=N`, `party=A+B+C` (character ids 1 to 10 or E.S. unit ids 13 to 16, 0 for an empty slot), `level=N` (1 to 99), `invincible=party\|enemy\|both\|off`, `ichigeki=1` (the party's hits take all hit points), `defeat=1` (an enemy hit on a party member takes all its hit points, so the party loses), `stock=1` (Boost stock stays full), `learn=1` (unlocks skill board nodes, level-up skills and consumable items), and `quit=1`. Each key is also an argument of its own |
| `effect=LIST[,wait=N,slot=N,gap=N,from=party\|enemy,quit=1]` | In a character battle, plays effects one after another through the game's own effect calls, with one log line each on channel `x3.effect_probe` |
| `end=1[,stall=N,settle=N]` | With `--report`: ends the program when the place's event ends |

### Starting in a place

`ID` is the number of a place from 0 to 9999, written in decimal or hexadecimal with `0x` (7000 is the first place of a new game). `ENTRY` is the entry marker of the place, from -2 to 32767: -1 for none (the default), or a marker of the map ([field](field.md)). Before starting, `x3_boot_place_exists` checks that the place's resource list `cf\NNNN.t` exists in the mounted game files and refuses a missing place with an error log.

The start leaves the state that the title's New Game sets, without the logos, the title screen, or the screen that checks for a save of Episode II. `x3_boot_run_start_scene` sets `x3_gGameBootMode` to 0, requests the resident files normally loaded behind the logos (`x3_logoRequestResidentFiles`) and drains CD queue 3 (`x3_xglCdWaitQueueDrain`), loads overlay 2 (`OVERLAY_BATTLE`), and calls `x3_boot_run_game` (`x3_Game`). Inside `x3_gameStartDefaultMap`, `x3_boot_apply_start_scene` replaces the default place (7000) and entry marker with those of the argument. The game state is that of a new game, with the flags cleared and the story at its start.

### Starting a battle

`battle=N` asks for enemy formation N (1 to 400, an entry of the battle data file's `BlockEntry` table). The first time the field gives the player control (`x3_battle_tools_field_in_control`, which shares the automatic save and field gate conditions), `x3_battle_tools_main_turn` in `games/x3/port/x3_battle_tools.c` requests the battle through `x3_battleRequestSet`, passing up to three distinct enemy ids from the formation with the lead enemy first, just as a place script's `encount` native does. The battle picks its own formation (`formationPickEntry`) among those whose lead enemy and enemy list match and whose map rank is either 0 or the place's battle map, so the report records both the formation asked for and the formation chosen.

A place whose script never set a battle map (`GAME_LOOP_BLOCK->pendingHandle == 0`) is refused with a warning because the battle would have no battle script image to load. A formation with more than three distinct enemy ids or one that does not fit the place's battle map is also refused with a warning.

The battle keys control how the battle plays and ends:

- `pilot=1` enables the battle pilot (`games/x3/port/x3_battle_pilot.c`), which drives port 0's pad during character battles and their result screen. On a living, non-broken party unit's turn, it waits 20 frames, chooses Items if any living party member is below 35 percent HP (up to 3 item uses per battle), and otherwise chooses Attack. If a menu step stalls past 120 frames it backs out and falls back to Attack or Defend, and if a single unit's input lasts past 900 frames it backs out to Defend. Outside a party unit's command input and on the result screen, it taps Circle every 12 frames.
- `turns=N` ends the program when turn N + 1 starts (counting party and enemy turns together).
- `party=A+B+C` sets up to three battle party members before the encounter begins, using character ids 1 to 10 or E.S. unit ids 13 to 16 (`0` leaves a slot empty, and mixing character and E.S. ids is refused). Choosing E.S. units activates roster 1, sets the player's E.S. model flag (`0x100`) and sets bit 0 of `x3_gBattleRequest.battleFlags` so the game starts an E.S. battle.
- `level=N` raises every member of the active roster to level N (1 to 99) through `x3_battle_tools_raise_member`, applying level-up learning (`x3_groupEntryApply`) and refilling HP and EP.
- `invincible=party|enemy|both|off` (also accepting `none` or `0`) keeps hit points from falling on the chosen side.
- `ichigeki=1` makes any damaging hit from a party unit drop the target enemy to 0 HP.
- `defeat=1` makes any damaging hit from an enemy drop the target party unit to 0 HP.
- `stock=1` refills the party Boost gauge (`x3_boostGaugeAt(0)`) to its maximum every battle frame.
- `learn=1` unlocks all skill board rows (`SKILL_BOARD_UNLOCK_ALL`), applies level-up learning through level 99 for every character, learns every visible skill board node, sets every consumable item count to 99, and refills HP and EP across all party units.
- `quit=1` ends the program when the battle finishes and the field regains control, or when a defeat returns the session to the title screen.

The battle pilot, switches and battle report hook character battles only. E.S. battles (`roboBattleMainLoop`) can be started with `party=` E.S. ids (13 to 16), but run their own loop, receive no battle section in the report, and are not driven by the pilot.

### Playing battle effects

`effect=LIST[,wait=N,slot=N,gap=N,from=party|enemy,quit=1]` (`games/x3/port/x3_effect_probe.c`) plays effects sequentially inside a character battle through the game's own effect calls so that a run with captures shows each effect from start to finish.

An Episode III effect key encodes `category << 12 | event`. `LIST` joins items with `+` (up to 4096 keys in total):

- `CATEGORY.EVENT` for an explicit category and event number (decimal or `0x` hex)
- `CATEGORY` for that category with event 1
- `A-B` for categories A through B inclusive, each with event 1

The options are `wait=N` (battle frames before starting the first effect, 300 by default), `slot=N` (frames each effect plays, 150 by default), `gap=N` (frames between effects, 20 by default), `from=party|enemy` (casts on the first living unit of that side, `party` by default), and `quit=1` (ends the program once the list completes).

The probe waits until `wait` battle frames have elapsed and a party unit has command input, so it needs no battle pilot. For each effect it resolves the file path with `x3_srsEffectPrepare`, loads it asynchronously via `x3_xglCdReadRecordAllocate` (up to 300 frames) and registers it with `x3_srsStartResourceLoad` (or starts resident effects directly when no file path is returned), spawns the effect with `x3_unitSpawnSef`, plays for `slot` frames, releases it with `x3_unitReleaseSef` and `x3_srsReleaseEffectRecordsByResource`, frees the pool block, and writes one summary line to channel `x3.effect_probe` naming the key, unit key, load frames, start frame, and played frames.

### Sound probe

`sound=SPEC` (`games/x3/port/x3_sound_probe.c`) plays sound in isolation in place of the logos and the title screen so that a step run with `--audio-out` records it alone. It initialises the two ADX sound work sources, starts the requested sound through the game's own sound driver calls, logs on channel `x3.sound_probe`, and sleeps frame by frame until the run's frame limit expires.

| Form | What it plays |
| --- | --- |
| `sound=number,N[,MODE[,REPEAT]][,repeat=N][,reverb=N]` | Starts sound number N (1 to 279) from the master bank (`snd\dat\Master.dap`) through `x3_seVoiceStartDefault`, optionally selecting layout mode `MODE` (0 to 4), setting the reverb effect return with `reverb=N` (`x3_soundEffectReturnSet`), and re-triggering the sound every `N` frames with `repeat=N` (or the fourth positional field `REPEAT`) |
| `sound=bank,PATH[,SLOT[,FRAMES]]` | Reads bank file `PATH` and installs it at slot `SLOT` (0 to 47, 16 by default) through `x3_seBankInstall`, then plays every assigned sound number belonging to the filled slots in turn for `FRAMES` frames each (45 by default, followed by a reset and 8 settle frames), logging active voices and peak amplitude for each |
| `sound=music,NAME` | Starts `snd\adx\NAME.adx` on sound slot 0 through `x3_soundSlotStartNumbered` |
| `sound=stream,PATH` | Starts the ADX file at game path `PATH` on sound slot 1 through `x3_soundSlotStartFile` |
| `sound=movie,NAME` | Plays movie `NAME` (appending `.sfd` when no extension is given) through `MoviePlayerRecord` (`x3_moviePlayerStartFile`, `x3_moviePlayerUpdate`) at 60 Hz (`x3_gVsyncsPerFrame = 1`) and logs total frames when it ends |

### Test programs

`test=` names an entry of the developers' test table in `games/x3/port/x3_boot.c` or its slot number, 0 to 16. The program runs once after the logos in place of the first title screen, switches the font's debug print on, and returns to the title screen when it finishes.

Slot 0 is `launcher` (`x3_debugTestMenuMain`), the original developers' test menu. Slots 1 to 16 are its sixteen rows in order: `EVENT VIEWER`, `MOVIE VIEWER`, `MOTION VIEWER`, `GLOW`, `WATER`, `BLEND`, `CULLING`, `BRAVE STORY`, `XST ANIM`, `SCIS`, `NARR`, `AMURO`, `AMURO 2`, `GUNDAM`, `MODEL VIEWER`, and `CF LIGHT`. Two rows (`BRAVE STORY` and `MODEL VIEWER`) run empty functions. Every entry is a weak reference so a partial build such as a unit test logs a warning if an entry is not linked and continues ([debug tools](debug-tools.md#the-developers-test-programs)).

### Ending when the event ends

With `end=1` and `--report`, the program ends when the event of the place that the session started in is over, and the report says how it ended.

| Reason | The run ended because |
| --- | --- |
| `jump` | `LOOP_FLAG_SLOT_CHANGE_PENDING` was set or the visited place changed. The report names `target`, `target_name` (four digits), and `entry_marker` |
| `battle` | A battle started (`LOOP_FLAG_BATTLE_REQUEST` or a battle routine on the step stack). The battle is not played. When nonzero, the report gives `encounter_param` and `encounter_mode` |
| `control` | After at least `settle` frames in the place, the field gave the player control under the same conditions as the automatic save (`x3_autosave_wait_reason() == 0`): field play step active, place loaded and faded in, no menu, party switch or script holding the player, and the player unit taking the pad |
| `abort` | `LOOP_FLAG_ABORT` was set in the loop flags |
| `title` | The play session returned to the title |
| `stall` | For `stall` frames the place showed no sign of work (no fade, place ready, and either the player unit was in control and idle or, without a player unit, no script thread was runnable) |
| `frames` | None of these happened before the frame limit |

`stall=N` is in logic frames, 1800 by default (1 to 10,000,000). `settle=N` is in logic frames, 60 by default (0 to 100,000). The reasons are checked once per logic frame by the run report. The first reason counts.

## The report's Episode III section

With `--report FILE.json` the program writes the report at exit with its own members first (frames, graphics errors, assertion counts, what the last frame drew, stand-ins, problems, debug actions, log messages). The game adds its section through `zreport_add_section("x3", ...)` in `games/x3/port/x3_run_report.c`, so its members sit beside the program's.

| Member | What it holds |
| --- | --- |
| `flips` | Pictures the game submitted |
| `scene_entered`, `scene_entry_frame`, `frames_in_game` | Whether the play session finished loading its first place, on which logic frame, and how many logic frames ran in game |
| `session_ends` | How often a play session returned to the title |
| `final_place`, `final_previous_place`, `final_entry_marker`, `final_loop_flags`, `final_sub_flags` | The place number, previous place number, entry marker, loop flags, and sub-flags at the end |
| `battle_script` | Whether the place loaded a battle script (`GAME_LOOP_BLOCK->pendingHandle != 0`) |
| `scenes` | The places visited, up to 16, each with `place`, `first_frame`, and `frames` |
| `frames_by_mode` | The frames in game split between `field` and `battle` (present when `x3_gameRoutineCurrent` is linked) |
| `threads` | Script threads in use: `last`, `last_runnable`, `max`, `max_runnable`, and `frames_runnable` |
| `natives` | `calls`: total engine calls that scripts made (present when the script debugger is linked) |
| `script_faults` | Count of script fault reports (present when the script debugger is linked) |
| `pacing` | Frame pacing split into `pieces` and `whole`, each with `pictures`, `logic_frames`, and `fields` |
| `end` | How the place's event ended (`asked`, `reason`, `frame`, `stall_frames`, `settle_frames`, plus `target`, `target_name`, `entry_marker` for `jump`, or `encounter_param`, `encounter_mode` for `battle`) |
| `battle` | Null when no character battle ran, or the battle report object written by `games/x3/port/x3_battle_report.c` |

`games/x3/port/x3_scene_report.c` keeps the `end` state and depends only on the base library so a test can drive it without the game.

### The battle report object

When a character battle runs (whether started by `battle=` or by the game itself), `battle` holds:

| Member | What it holds |
| --- | --- |
| `formation_asked`, `formation`, `request_flags` | The formation asked for by `battle=` (0 for a game-started battle), the formation picked by the game, and the request flags |
| `outcome`, `status_code`, `ended`, `rounds`, `turn_limit` | Outcome name (`running`, `won`, `lost`, `escaped`, `enemies_fled`, `reset`, or `turn_limit`), raw advance status code, ended flag, rounds counted, and configured turn limit |
| `begin_frame`, `first_turn_frame`, `end_frame` | Logic frames when the battle began, when the first turn began, and when it ended (or reached the turn or frame limit) |
| `turns` | `party` and `enemies` turn counts |
| `units`, `units_dropped` | Up to 24 participating units (each with `unit`, `key`, `side`, `max_hp`, `level`, `turns`, `damage_dealt`, `damage_taken`, and `healed`), plus count of units dropped past the limit |
| `commands_party`, `commands_enemies`, `commands_other` | Command counts per side by kind (`none`, `attack`, `arts`, `ether`, `item`, `special`, `change`, `escape`, `end`, `defend`, or `kind_N`), plus uncategorised commands |
| `effects_started`, `effects_dropped`, `effects` | Total effects started, distinct keys dropped past 128, and array of `{key, count}` pairs |
| `result` | Spoils and growth: `given`, `exp`, `skill_points`, `money`, `items`, and `levels_gained` |
| `log_dropped`, `log` | Ordered event log of up to 6000 tuples `[frame, kind, key, a, b, c]` (`turn`, `cmd`, `hit`, `hp`, `unit`, `effect`, `result`, `level`, `pilot`, `tool`) and count of dropped entries |

## A run of one place

A single-place automated run starts directly in a place, steps without input, writes the report, and captures a frame:

```text
zohar --game x3 --data-dir /tmp/run --hidden --step --no-input --frames 302
      --game-arg scene=7000 --report /tmp/run/report.json --capture /tmp/run/last.png
      --capture-frame 302
```

The run starts in place 7000, plays 302 frames in step mode with no input, writes the report, and captures the last frame. To end the run as soon as the place's event ends, add `--game-arg end=1`.

## How it is checked

`tests/test_x3_boot.c` checks the forms of the place number, the 17-entry test program table, `debug=1`, the order in which a session that starts in a place loads resident files, loads overlay 2, and applies the place and entry marker, and the report's `end` member. `tests/test_x3_probes.c` checks the parsers for `battle=`, `effect=`, and the standalone battle keys, the battle tool switches, and the battle report writer. Both drive the port functions with stand-ins for the game and need no game data.
