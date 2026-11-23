# Automated runs of Episode II

An automated run is a session of the game that nobody plays: the program runs hidden, in its deterministic step mode, from a chosen start, driven by an input recording or by pads at rest, for a number of frames, and writes a report of what it met. The mechanisms are the same for every game and are described in [Automated runs](../guide/automated-runs.md): step mode, the frame limit, input recording and replay, captures, the state hash, the run report and its common members.

What is specific to Episode II is three things. The game arguments choose where a run starts, in a place, in a battle or in a developers' test program, and when it ends. The game adds its own section to the run report, with the places visited and the way the event of a place ended. And the module's detectors watch every run for waits that never end and other faults ([debug tools](debug-tools.md#detectors)).

[← Back to the index](README.md)

## Game arguments

Game arguments are given to the program as `--game-arg KEY=VALUE`, as many times as needed. `x2_boot_read_arguments` in `games/x2/port/x2_boot.c` reads them when a session starts. An argument that is not understood, or a value that does not parse, is logged as a warning on the channel `x2.boot` and ignored. `zohar --game x2 --help` prints the list (`argument_help` in `games/x2/port/x2_module.c`).

| Argument | What it does |
| --- | --- |
| `scene=ID[,ENTRY]` | Starts the play session in a place instead of the logos and the title |
| `battle=SET[,KEY=VALUE...]` | Starts a battle with the enemy group SET the first time the field gives the player control. The keys are `pilot=1` (a pilot plays the party through the pad), `turns=N`, `party=A+B+C`, `level=N`, `invincible=party\|enemy\|both\|off`, `ichigeki=1` (the party's hits take all the hit points), `defeat=1` (a hit by an enemy on a party member takes all its hit points, so the party loses and the game over screen follows), `stock=1`, `learn=1` and `quit=1`. Each is also an argument of its own |
| `test=NAME` or `test=INDEX` | Runs a developers' test program once, after the logos in place of the first title screen |
| `end=1[,stall=N,settle=N]` | With `--report`: ends the program when the place's event ends |
| `debug=1` or `debug=0` | Switches the original's debug text on or off for this run |

### Starting in a place

`ID` is the number of a place, which the game calls `nextMap`, as a number from 0 to 9999 (7001 is the first place of a new game), as the name of the place's resource script (`cf7001`, with an optional `.txt`) or as the name of its script (`sc7001`, with an optional `.sb`). `ENTRY` is the entry key of the place, from -2 to 32767: -1 for none (the default), -2 for the party's stored position, or a key of the map's entry points ([field](field.md#the-field-loop)).

The start runs what the title's New Game leaves, without the configuration screen: `x2_TitleGameInit` clears the game state, the first place is set as the next one, which keeps the synopsis screen away, and no save is loaded. The overlay of the play session is loaded and `x2_Game` runs. After the session's set-up, `x2_boot_apply_start_scene` replaces the next place and the entry key by those of the argument. The game state is the one of a new game, with the flags cleared and the story at its start.

### Starting a battle

`battle=SET` asks for the enemy group SET (a number from 0 to 32767, the one that the original's MONSTER SET debug row takes). The first time the field gives the player control, the module starts the battle as the game's encounter without a map enemy starts: it sets the game work's encounter fields and the field loop enters the battle ([battle](battle.md#what-the-module-adds)). A place that came without a battle script is refused with a warning, because the battle links the script image of the place and the original waits for ever without one. A battle whose enemy group does not belong to the place ends the run with an error message in the log, since the place's battle script gives no position table for it. `quit=1` ends the program when the field loop has left the battle.

### Test programs

`test=` names an entry of the original's launcher table or its slot, 0 to 13. The program runs once after the logos, in place of the first title screen, and the title comes back when it returns. The argument also switches the font's debug print on. The table has the developers' test programs `YajimaTest`, `YamamotoTest`, `YtachiTest`, `YosikawaTest`, `ItaiTest`, `resetWaitForPad` and `ov01Dummy`, and slots without a program: empty slots, slots whose code was in a development overlay that the disc does not hold, and `testMenuRun`, which loads such an overlay. A slot without a program logs a warning that names the reason and the launcher word, and the game goes on. A program that links only part of the game (a test) has the entries it does not link as null, and they report the same way ([debug tools](debug-tools.md#the-developers-test-programs)).

### Ending when the event ends

With `end=1` and `--report`, the program ends when the event of the place that the session started in is over, and the report says how it ended.

| Reason | The run ended because |
| --- | --- |
| `jump` | The game asked for a move to another place, or the place changed. The report names the target and the entry key |
| `battle` | An encounter started. The battle is not played. The report gives the encounter record and its target |
| `control` | The field gave the player control. The conditions are those under which the field loop accepts the pause button: no fade, no encounter, no cut scene, no place change, no ladder step, after the first settle frames of the place |
| `game_over` | The game over bit of the control word was set |
| `title` | The play session returned to the title |
| `stall` | For stall frames the place was in none of these states and showed no sign of work (no cut scene, no fade, no place change) |
| `frames` | None of these happened before the frame limit |

`stall=N` is in frames, 1800 by default. `settle=N` is in frames, 60 by default. The reasons are checked once per frame by the run report. The first reason counts.

## The report's Episode II section

With `--report FILE.json` the program writes the report at exit with its own members first (frames, graphics errors, assertion counts, what the last frame drew, stand-ins, problems, debug actions, log messages). The game adds its section to the same object through `zreport_add_section("x2", ...)` in `games/x2/port/x2_run_report.c`, so its members sit beside the program's.

| Member | What it holds |
| --- | --- |
| `flips` | Pictures the game submitted |
| `scene_entered`, `scene_entry_frame`, `frames_in_game` | Whether the play session started its first place, when, and for how many frames |
| `session_ends` | How often a session returned to the title |
| `final_map`, `final_next_map`, `final_entry_key`, `final_control` | The place, the next place, the entry key and the control word at the end |
| `battle_script` | Whether the place came with a battle script |
| `scenes` | The places visited, with their first frame and frame count, up to 16 |
| `threads` | Script threads in use: the count at the last frame, the most at once and the runnable ones |
| `frames_by_mode` | The frames of the run by the mode of the game that drew them |
| `natives` | The number of engine calls that scripts made |
| `script_faults` | The script fault reports of the machine |
| `end` | How the place's event ended, with the stall and settle frames used |

The `end` object has the member `asked`, the `reason`, the `frame` and, for `jump`, the `target`, its name in the form `cfNNNN` and the `entry_key`, and for `battle` the `encounter_record` and `encounter_target`. `games/x2/port/x2_scene_report.c` keeps the end of the event. It depends only on the base library, so a test can drive it without the game.

## A run of one place

The help text of the module gives an example of a run of one place:

```text
zohar --game x2 --data-dir /tmp/run --hidden --step --no-input --frames 302
      --game-arg scene=7001 --report /tmp/run/report.json --capture /tmp/run/last.png
      --capture-frame 302
```

The run starts in place 7001, plays 302 frames in the step mode with no input, writes the report and captures the last frame. To end a run when the place's event ends, add `--game-arg end=1`. A sweep over places is one such run for each place number. The tools under `tools/sweep` and `tools/suite` are written for Episode I's arguments and scenes.

## How it is checked

A test checks the forms of the place number, the table of test programs, the order in which a session that starts in a place sets the place and the entry key, and the report's `end` member. It drives the module's functions with stand-ins for the game and needs no game data.
