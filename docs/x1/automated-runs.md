# Automated runs of Episode I

An automated run is a session of the game that nobody plays: the program runs hidden, in its deterministic step mode, from a chosen start, driven by an input recording or by pads at rest, for a number of frames, and writes a report of what it met. The mechanisms are the same for every game and are described in [Automated runs](../guide/automated-runs.md): step mode, the frame limit, input recording and replay, captures, the state hash, the run report and its common members.

What is specific to Episode I is three things. The game arguments choose where a run starts, in a scene, a battle, the terminal, a minigame or a developer test program, and what it does there. The game adds its own members to the run report, among them a battle section and the way a scene's event ended. And a set of tools under `tools/sweep` and `tools/suite` run the program many times over the game's scenes, battles and capture points, and sum up what they found.

[← Back to the index](README.md)

## Game arguments

Game arguments are given to the program as `--game-arg KEY=VALUE`, as many times as needed. `x1_boot_read_arguments` in `games/x1/port/x1_boot.c` reads them when a session starts. An argument that is not understood, or a value that does not parse, is logged as a warning and ignored. `zohar --game x1 --help` prints the list (`argument_help` in `games/x1/port/x1_module.c`).

| Argument | What it does |
| --- | --- |
| `scene=ID[,ENTRANCE]` | Starts the play session in a scene instead of the logos and the title |
| `battle=THINK.SET[,KEY=VALUE...]` | Starts in a field place, then starts a battle definition |
| `effect=LIST[,KEY=VALUE...]` | With `battle=`: plays battle effects or techniques inside that battle |
| `terminal=1` | Starts in a field place, then opens the U.M.N. terminal |
| `terminal=database` | As `terminal=1`, with the database offered in the terminal's top menu and its cursor there, and every entry of the database shown as read |
| `minigame=12`, `13` or `14` | Starts a minigame in place of the logos and the title |
| `test=NAME` or `test=INDEX` | Runs a developer test program in place of the first title screen |
| `sound=SPEC` | Plays one sound alone in place of the logos and the title |
| `end=1[,stall=N,settle=N]` | With `--report`: ends the program when the scene's event ends |
| `debug=1` or `debug=0` | Opens or closes the game's developer tools for this run |

A start in a scene comes first. When `scene=`, `battle=` or `terminal=1` is given, `minigame=` has no effect.

### Starting in a scene

`ID` is the name of a scene resource script, `cfNNNN` for a field place or `evNNNN` for an event scene, with an optional `.txt`, or the event id as a number. The name turns into the event id: the number for `cf`, 0x10000000 plus the number for `ev` (`x1_boot_scene_event_id`). `ENTRANCE` is the entrance of a field place, the second argument of the script native `Runtime.jumpCF`: 0 by default, at most 0x7FFF, or -1, which keeps the entrance stored in the game state, as the game's debug menu does with its "run a field place" row.

`x1_ControlEntry` (`games/x1/src/main/control_entry.c`) takes the start scene before the logos. It prepares the state the title prepares for a new game, with the story flags cleared, sets the party the game's battle tests use while keeping the new game's leader, puts the event id and entrance into the game loop state and runs the play session. The scene is entered the way a story jump reaches it. When the session returns, the end is counted and the game goes on to the title.

Which entrances a field place accepts is decided by its script. The tool `zscript jumps` lists the ones the story's own jumps use (see [Data packs and tools](../guide/data-packs-and-tools.md)).

### Starting a battle

`battle=THINK.SET` names the monster set SET of the think file `data\yamamoto\think\thinkTHINK.bin`, both 0 to 99. A monster set defines the enemies, their places and AI scripts, and the stage. Without a scene, the session starts in the field place `cf2130`, a town where the player has control from the first frame. The first time the field gives the player control, the battle starts as the game's battle test starts one, and the field comes back when it ends. The [Battle](battle.md) page describes the battle itself.

| Key | Meaning |
| --- | --- |
| `map=N` | The stage of a set that names none, 1 by default, 0 to 99 |
| `encount=N`, `event=N` | The encounter bytes `cfEncount` and `cfEvent`, 0 to 255 |
| `party=A.B.C` | The party ids of the attack slots, one to three of them, each 0 to 31 |
| `turns=N` | Ends the program when the turn after N turns starts |
| `quit=1` | Ends the program when the battle is over |
| `switches=P.E.I` | The battle configuration screen's invincible party, invincible enemies and one-hit kills, 0 or 1 each |
| `kit=1` | The items, ethers, skills and equipment the configuration screen gives |
| `level=N` | Raises the party to level N, 1 to 99, by the settlement screen's level-up, then restores HP and EP |
| `pilot=1` | The battle pilot plays the party through the buttons: it heals, revives, guards and attacks |

A text that does not parse makes the whole argument ignored. With `--report`, the report then has a battle section (see below).

The battle pilot (`games/x1/port/x1_battle_pilot.c`) is a player for unattended runs that play battles to their end. When the battle asks a party member for its command, it reads the battle's records and writes the buttons it chooses into the first pad, as a player would. Each plan it makes is noted in the battle log of the report.

### Playing battle effects

`effect=LIST` works with `battle=`. Inside that battle it plays battle effects through the game's own effect calls, as the game's effect viewer does, one after another, and writes one log line per effect on the channel `x1.effect_probe`: the owner, the start and end frames, the peaks and the battle object types it created. `LIST` is effect numbers joined by `+`, with `A-B` for a range. A list that starts with `t` names techniques instead: each acting unit that owns one takes it as its action, with its motion, camera, effect and hit.

| Key | Meaning |
| --- | --- |
| `wait=N` | Battle frames before the first effect, 600 by default |
| `slot=N` | The most frames one effect may take, 360 by default |
| `gap=N` | Frames between two effects, 20 by default |
| `from=party`, `enemy` or `auto` | The caster of an effect |
| `caster=N` | The character that takes every technique |
| `hit=0` or `1` | Whether a technique hits |
| `quit=1` | Ends the program after the last effect |

An effect list queues no battle action of its own. The tool `tools/sweep/x1_effect_sheets.py` turns the captures of such a run into one contact sheet per effect.

### Playing one sound

`sound=SPEC` plays one sound alone through the game's own sound calls, in place of the logos and the title, so that a step run with `--audio-out` records it in isolation (`games/x1/port/x1_sound_probe.c`).

| Spec | What it plays |
| --- | --- |
| `effect,BANK,INDEX[,REPEAT]` | A sound effect of a bank in `data\sound\sed` |
| `battle,FILE,PAIR,INDEX[,REPEAT]` | A battle sound effect of `data\yamamoto\snd\sed` |
| `music,PATH[,swd=PATH][,env=BANK][,volume=N]` | A music sequence |
| `stream,ID` | A stream, as `Sound.streamPlay` |
| `movie,NAME` | The sound of a movie of `data\movie\mpeg2`, with its pictures; the log says after how many logic frames it ended |
| `sweep,effect` or `battle,NAME+NAME...[,FRAMES]` | Every effect of the banks or containers in turn, each for FRAMES frames, with one log line per effect |

### Ending when the event ends

`end=1` works with `--report`. It ends the program when the event of the scene ends, and says how in the report's `end` section. An event ends in one of these ways:

| Reason | Meaning |
| --- | --- |
| `jump` | A move to another scene was asked for, with the target and its entrance |
| `battle` | A battle was asked for, by a script or by a field enemy. It is not played |
| `minigame` | A minigame was started |
| `control` | The field gave the player control, not before the first `settle` frames (60 by default) |
| `game_over`, `title` | The game over screen or the title came |
| `stall` | For `stall` frames (1800 by default) no script native was called and no full-screen movie played |
| `frames` | None of the above before the frame limit |

The deep mode of the scene sweep uses it to play each scene to its end.

### The other arguments

`terminal=1` is described in [Terminal, mail and database](terminal.md), `minigame=` in [Minigames](minigames.md), and `test=` and `debug=` in [Debug tools of Episode I](debug-tools.md).

## The report's Episode I members

With `--report FILE.json`, the program writes the report at exit with its own members first (frames, graphics errors, assertion counts, what the last frame drew, stand-ins and missing parts, problems, debug actions, log messages). The game adds its section to the same object through `zreport_add_section("x1", ...)` in `games/x1/port/x1_run_report.c`, so its members sit beside the program's.

| Member | What it holds |
| --- | --- |
| `flips` | Pictures the game submitted |
| `scene_entered`, `scene_entry_frame`, `frames_in_game` | Whether the play session started, when, and for how many frames |
| `session_ends` | How often a session returned to the title |
| `frames_by_mode`, `final_mode`, `final_event_id` | Frames spent in each game mode, the last mode and event |
| `final_script`, `final_script_kind`, `scripts` | The scene scripts that were active, up to 16 |
| `scenes` | The events visited, with their first frame and frame count, up to 16 |
| `threads` | Script threads: the last count, runnable and faulted, maxima, frames with a runnable thread |
| `natives` | Script native calls, calls of natives without a function, calls in the last 100 frames |
| `script_faults` | Script fault reports |
| `battle` | The battle section, or null when `battle=` started none |
| `end` | How the scene's event ended (see `end=` above), with the stall and settle frames used |
| `scene` | Scene counters: windows created, text prints, menus created, effects started and the most at once, sound voices keyed, the last native and its frame, and the movies |

Natives that scripts call but that have no function go to the program's list `missing_natives`, with their call counts.

The `scene` object's `movies` lists each movie opened, with its open count, failures, first and last frame, frames open and whether it was still open at the end. `games/x1/port/x1_scene_report.c` keeps those notes and the end of the event. It depends only on the base library, so the field loop and the movie module can call it from tests that link only part of the game.

### The battle section

A battle started by `battle=` gets a section of its own (`games/x1/port/x1_battle_report.c`). It holds the battle's id, think file, set and stage, its outcome and result code, the frames of its start, first turn and end, whether the settlement screen was reached, the turns of each side, the units created, the commands handed to the units by kind and side, the effects and battle objects started, the battle's message texts, and a log of the rules the battle applied, one row per note with its frame (the kinds are `X1_BATTLE_NOTE_*` in `games/x1/include/x1_run_report.h`).

While such a battle runs, the report is in its phase "battle": each log message and each stand-in call also counts in `battle_count` and `battle_calls`, so that what happened inside the battle can be told from what happened around it.

## The sweep tools

The tools under `tools/sweep` run the program once per scene or battle, hidden, in the step mode, in parallel processes. They have common habits:

- One record per run goes into `results.jsonl`, the restart point. Tables, summary and contact sheets are rebuilt from it, and `--report-only` does only that. Records that exist are kept unless `--redo` is given.
- `--zohar` and `--pack` name the program and the converted main pack, `--out` the output folder, `--jobs` the number of processes.
- A run that outlives its time limit is a hang: it is stopped, with a backtrace taken through gdb first. A run that dies is a crash and is run again under gdb for a backtrace. `--no-gdb` turns gdb off.
- The battle sweep and the deep scene sweep start a run again when its uploads start in the machine's slow mode, in which the program would crawl, and the battle sweep also when its graphics device cannot be created.

They need the user's converted data and a graphics device, are run by hand, and are not part of the automated checks.

### Scene sweep: `x1_sweep.py`

The scene sweep lists the scene resource scripts of the pack with `zscript list` and runs each scene with `scene=ID`, the pads at rest, for a number of frames after entry (300 by default, `--frames`), with a time limit of 90 seconds (`--timeout`). A run's outcome is ok, fault, crash, hang or not enterable. A run is a fault when its report shows script faults, threads stopped by a guard, invariant or defect reports, graphics errors, a scene that was not entered, a return to the title, or an exit status other than 0. The outputs are `results.csv`, `summary.txt` (the causes, sorted by how many scenes each blocks), the last frame of each scene, contact sheets and the log tail of each scene that did not end ok. `--ids` or `--ids-file` choose scenes.

With `--deep`, each scene is played until its event ends instead of watched at rest. All scenes share one deterministic input recording that answers text windows and choices with Circle (and Down once in eight presses), answers the first save prompt with Cross once, and never presses buttons that would cancel, skip a movie or pause. The game argument `end=1,stall=N` ends each run and says how the event ended: `--stall` sets the stall frames (1800 by default), `--capture-every` the capture interval, `--hang-seconds` how long without a new capture counts as a hang. Fields start at the entrance the story uses, or at entrance 0 with `--entrance-zero`.

### Battle sweep: `x1_battle_sweep.py`

The battle sweep reads the 100 think files of the pack and writes the table of every battle definition (`battles.csv`: stage, enemies and their positions, the set's scripts). It writes one input recording for all battles after an input policy (`--policy`): `v1` and `v2` press a fixed cycle of buttons, `v2` by default. `v3` lets the battle pilot play the party, with `kit=1` and a party level (`--level`, a number or `story`), and plays a battle that is lost or reaches the turn limit again with the party 15 levels higher, up to `--escalate` times. Each battle runs with `battle=ID,quit=1,turns=N` for at most 3000 frames and 16 turns by default, a capture every 50 frames and a time limit of 60 seconds.

With `--story`, the sweep runs only the battles the story can reach, found in the game's data and scripts: each scene's map gives its think file, its field enemies name their monster sets and battle event flags, and the party is the one the story's scripts set last before the first scene that starts the battle. `--set KEY=VALUE` passes a setting to every run, for example to compare a battle with and without a raised limit.

A run's outcome is ok, fault, crash, hang, not_started or no_device. The end of the battle, read from the report's battle section, is won, lost, escaped, turn_limit, running or none. The outputs are `results.csv`, `summary.txt`, a middle and a last frame of each battle, contact sheets and log tails.

### Other tools

| Tool | What it does |
| --- | --- |
| `x1_stage_sweep.py` | Runs one battle per battle stage without input and captures the entry camera and the standing view, with a contact sheet per stage and a summary of the stage each battle loaded |
| `x1_effect_sheets.py` | Turns an `effect=` run's captures into one contact sheet per effect, from the probe's log lines |
| `x1_battle_sound_check.py` | Runs the battle sweep and keeps the sound loading lines of each battle, then counts each kind of line over all battles |

## The capture suite

The suite under `tools/suite` compares the program's pictures with pictures of the original (references) and with pictures the program drew before (the regression baseline). Everything that holds game imagery stays outside the repository, in a suite folder (by default `out/x1/suite/`).

A capture set is a folder with a `set.toml` that says how the program starts (a recording, game arguments, program options, a data folder to copy in) and lists capture points, each a frame or an anchor plus an offset. `x1_suite.py` runs the program once per distinct start, hidden and in the step mode, captures the listed frames and compares each point with `zimgcmp`. A point compared with a reference passes when at most 0.5 % of the pixels differ by more than 8 in a channel, the largest connected group of differing pixels has at most 64 pixels, and the mean channel difference is at most 1.0. A point compared with the baseline must match exactly. A point without a reference is reported as "no reference", never as a pass. The README in `tools/suite` describes the folder layout, alignment and search windows.

`x1_suite_points.py` writes the capture point list of the whole game as sets, one per category: the story along a route recording, the start of each chapter, the menu screens, the title with a save, the minigames, battle effects and screen effects. The sets hold no pictures. `x1_suite_locate.py` places pictures taken in real time, without frame numbers, on the frames of a run. Each suite run also writes the run report into its work folder, though the suite decides nothing from it.
