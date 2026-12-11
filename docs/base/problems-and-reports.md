# Problems, detectors, stand-ins and the run report

When something goes wrong in a game, a person testing by hand and an automated run both need to learn about it, in a form each can use. The base gathers every report in one place, the **problems hub**, and shows it in three ways: a panel of the debug panels (which the code calls the overlay), a mark over the picture for testers, and a notice for the failures that end a player's progress. Around the hub sit the **detectors**, checks that watch the program and the game each turn and report what they find, the **stand-ins**, which count the calls of parts the port does not have yet, and two ways to take the record out of the program: the **run report**, one JSON file that an automated run writes at exit, and the **problem report**, a folder a tester saves with one button and sends by hand.

All of it only reads. Reporting a problem, running a detector or counting a stand-in never changes the game, so an automated run gives the same pictures and the same memory whether these parts are on or off. The headers are `zdbg_problems.h`, `zdbg_detectors.h`, `zdbg_stand_in.h` and `zreport.h` in `base/include/zohar/`, with the implementations in `base/infra/dbg/`. The program's wiring is in `app/debug_wiring.cpp`, `app/detector_wiring.cpp` and `app/problem_report.cpp`. How a tester sends a report is described in [Reporting a problem](../guide/reporting-problems.md), and how automated runs use the run report in [Automated runs](../guide/automated-runs.md).

[← Back to the index](README.md)

## The problems hub

A **problem** (`ZdbgProblem`) has a stable id made of words with dots (`gpu.error`, `script.stopped`, `x1.script.fault`), a severity, a title (a string key of one sentence for a person, translated), an optional piece of advice (another key), and flags. Each call of `zdbg_problem(problem, detail_format, ...)` reports one **occurrence**. The descriptor is copied at the first report of its id, and later reports count against it.

| Severity | Meaning |
| --- | --- |
| `ZDBG_NOTE` | Worth knowing, nothing is wrong for the player: a known defect of the original |
| `ZDBG_WARNING` | Something may be wrong: a part that is missing, a limit of the original passed |
| `ZDBG_ERROR` | Something is wrong: a graphics error, a script that stopped, a save that failed |

For each id the hub keeps the number of occurrences, the logic frame, wall time and local clock time of the first and the last, and up to 32 distinct **details**: the English text given with each report (the class and method, the values, the file), each with its own count and the logic frame of its last occurrence. When a new detail comes with 32 kept, the one seen longest ago gives way to it, though never the first, so that a long session keeps how the problem began and what it has been lately. A detail that gave way and comes again is counted anew, and the text of the list ends with the number of occurrences that no kept detail counts, so that the counts still add up to the total. A report without a detail is counted too, but the text and the panel give it no line. The first 32 distinct details of an id are also written to the log channel `problem` as they come, and any other occurrence is written when its id has had no line for a minute, so that a problem that keeps coming still shows in the log about once a minute without filling it. The hub notes, too, where in the game the last occurrence happened. Reports may come from any thread, including the render thread and the graphics library's callbacks, so the hub cannot ask the game then. It marks the entry instead, and at the next main turn, while the game's threads are parked, `zdbg_problems_turn` asks the game module's `where_text` (see [The game module interface](game-module.md)) for one sentence, such as "field place cf2130, the player in control", and stores it with every entry marked since the last turn.

Two failures always get the notice, whatever the settings, because they end the player's progress: `zdbg_report_save_failed` (the problem `save.failed`) and `zdbg_report_script_stopped` (`script.stopped`). Game code calls them where it sees the failure, with details that say which save or which script.

### Bridges from the log and the assertions

Two other sources feed the hub without calling it directly.

The **assertion bridge** is on by default. Each assertion report of `zlog.h` (see [Logging](logging.md)) becomes a problem by its kind: `invariant` (an error, the program's own rule broken), `limit` (a warning, a fixed limit of the original passed) and `original.defect` (a note, a known defect of the original reached). When a limit or defect text starts with an entry of the game's register of defects of the original ("B5: ..."), the problem takes that entry in its id (`original.B5`, `limit.B3`), so each entry is counted apart. The detail holds the file name without its folders, so a report holds no path of the machine that built the program.

The **log bridge** is turned on by the program (`zdbg_problems_bridge_log`). Every warning or error line of the log becomes a developer problem `log.CHANNEL`, a note for a warning and a warning for an error, with the line as its detail. Lines of the `problem` and `assert` channels are left out, since their own bridges report them.

### How a person sees problems

The **Problems panel** (`base.problems`) lists the problems newest first: severity, title, count, when and where, advice, and the details under a fold, newest first. Developer problems (flag `ZDBG_PROBLEM_DEVELOPER`, which the log bridge uses) are listed only when the panel's "program notes" box is ticked. The panel says when debug actions changed the session, offers "Copy as text" (`zdbg_problems_text`, plain English, newest first, and the details of each problem newest first with the frame each last came at) and "Save a problem report", and marks every problem as seen while it is drawn.

The **mark** is a small triangle with a count at the top right of the window. It counts the occurrences of warnings and errors a person has not seen yet (developer problems never count), stays large for a few seconds after a new one, then shrinks to a dot. It is shown only while the tester tools are on, so a player is not distracted by it.

The **notice** is one line at the top centre of the window, for the problems flagged `ZDBG_PROBLEM_NOTICE`, shown for a few seconds with the hint to open the panels. It appears whatever the tester tools say. Both the mark and the notice are drawn by the overlay object also while the panels are hidden. A run that nobody watches turns them off (`zdbg_overlay_set_marks`) so that they do not appear in window captures.

### The Log panel

The **Log panel** (`base.log`) shows the last 5000 lines of the log, with filters by level, channel and text, and lets a person change the level of each channel while the game runs. Its lines come from a log sink that `zdbg_log_ring_start` installs as early as the program wants: the program starts it with the log file, so the panel has the lines from the start of the run. The whole log of the run is also in the log file (see [Logging](logging.md)).

## Detectors

A **detector** is a check that the registry runs once per main turn, while the game's threads are parked (`zdbg_detectors_run`). It reads, compares, and reports through `zdbg_problem`. A game registers its own detectors through the [debug content registry](debug.md) with `zdbg_add_detector`: an id, a label, an audience, flags, how often it runs (every turn, or every N turns), its `check` function, and an optional `reset` that clears what it remembered. `ZDBG_DETECTOR_REAL_TIME_ONLY` keeps a detector out of deterministic runs (the step mode), where wall-clock times mean nothing. Each detector can be switched off for the session, from the Detectors panel (`base.detectors`) or with `base.detector name=ID on=0`, and counts the times it fired, which the panel shows. Switching a detector on again calls its reset. The check is told the logic frame of the turn (`zrt_clock_frame_count`). Above the game's logic rate a main turn comes once per drawn frame, so several turns see the same logic frame (four at 120 frames a second over 30 logic frames): a check that measures game time adds the logic frames that passed since its last turn, and a check that reads a record the game keeps over several turns, such as its pad, counts each read of it once.

The program's own detectors know nothing of a game. `zdbg_base_detectors_register` registers them, and `app/detector_wiring.cpp` gives them the two inputs only the program knows: the game's state in a short line (a change of it counts as a load) and the result of the last write of the settings file. Every other input has a real source, and a test can replace any of them with a synthetic one through `ZdbgDetectorInputs`.

| Id | Real time only | What it reports |
| --- | --- | --- |
| `frame.slow` | yes | More than 5 frames in 10 seconds whose own work took longer than their time |
| `frame.uneven` | yes | More than 10 frames in 10 seconds that began late although their work fitted |
| `audio.output_dry` | yes | The sound mix came late more than twice in 10 seconds |
| `memory.growth` | yes | The process's resident memory grew steadily: the lowest reading of each minute rose six minutes in a row, by 32 MiB or more in all |
| `hang` | yes | The main turn did not come for a long time (from the hang watchdog) |
| `gpu.slow_upload` | no | Uploads to the graphics card ran below 512 MiB/s for 3 seconds in a row, and the speed measured at the start was slow too or is unknown |
| `gpu.upload_waits` | no | Uploads ran below 512 MiB/s for 3 seconds in a row although the upload memory was fast at the start: the writes waited (a warning) |
| `gpu.error` | no | The graphics library reported an error (from the device layer's callback) |
| `render.no_room` | no | Scene items were kept on the processor because the card had no room for them |
| `render.compare_differs` | no | The comparison of the vertex stages found a difference |
| `save.settings` | no | The settings file could not be written |

The timing checks keep quiet when their figures would mislead: for 5 seconds after the start, and for 3 seconds after a change of the game's state, a restart of the frame clock (a pause, a long load), a speed other than normal, a movie that sets the pace, the settings page being open or the window losing the focus, counted from the last moment any of these held. After a report a check waits one window before the next, so a run that stays slow gives one report every ten seconds, not one every few frames. The thresholds are constants of `zdbg_detectors.h`.

Two detectors do their work elsewhere. `gpu.error` is reported from the graphics library's error callback, which reads the detector's switch. `hang` is reported by the hang watchdog's own thread. `zdbg_base_watchdog_start` starts the watchdog (see [Threads, clock and float mode](runtime.md)) as the program uses it: a hang becomes the problem `hang` while the detector is on, the terminate and interrupt signals are kept as requests to end, and with a window the close button is still noticed while a round of the game's threads lasts longer than a second. The action `base.test_hang seconds=N` holds the main turn in a loop, as a game stuck in its own code would, to show the watchdog at work. It counts as a change of the game.

## Stand-ins and missing parts

The port of a game is built part by part, and a part the game calls before it exists must still be there for the program to link and run. A **stand-in** is a function that takes the place of one the port lacks. Its first line is the macro `ZDBG_STAND_IN()`:

```c
void some_missing_function(void)
{
    ZDBG_STAND_IN();
    /* the least that keeps the game going */
}
```

The macro keeps a static record (`ZdbgStandIn`) inside the function and calls `zdbg_stand_in_called` on it. That counts the call, reports the problem `stand_in` (a warning) with the function's name as its detail, counts the call apart while the run report's phase is active, and notes **from where** the stand-in was reached. The context is something the game names: `zdbg_stand_in_set_context` gives a function that returns a key for what the game is running now (for Episode I, the script native being called) and a function that names that key. The record keeps up to four distinct contexts with their counts, building a name only when the context changes. Records link themselves into a list on their first call, so the list holds only the stand-ins a run actually reached. The counting runs in every session, with or without a run report.

A **missing part** is something the game asks for by name that the port cannot give: a script native without a function, for example. The game declares a list for each kind with `zdbg_missing_list("missing_natives")`, under the name the list takes in the run report, and notes each call with `zdbg_missing_note(list, key, name_function, user)`. A part met again under the same key costs no name, and a new key builds its name and counts against an existing entry of that name. Up to 8 lists of 256 names each are kept.

Stand-ins and missing parts are how the state of a game's port can be measured by playing: a run report lists exactly which ones a stretch of play reached, and how often.

## The run report

`--report FILE.json` makes a run write, at exit, one JSON object of what the run met. The program starts the report before the game's run (`zreport_start`) and writes it when the run returns (`zreport_write`), before the renderer finishes, so its draw counters are those of the last executed frame. A game may start it earlier itself, and a second start does nothing. While no report runs, nothing is collected except what the stand-in service always counts.

The program's members, in the order they are written:

| Member | What it holds |
| --- | --- |
| `exit_reason` | What the game's run returned |
| `frames` | Rounds of the game's threads (main turns) |
| `logic_frames` | Logic frames of the game's frame clock |
| `gpu_errors` | Errors the graphics library reported |
| (game sections) | The members each game section writes, see below |
| `asserts` | The counts of `invariant`, `limit` and `original_bug` assertion reports |
| `draw` | The scene renderer's counters of the last frame: views, items, skipped items, triangles drawn, strips without their image, items by family, the culling counters and the 2D draws that wrote depth after the scene (see [The scene renderer](render-scene.md#statistics-and-the-inspector)) |
| `vertex_stage` | The stage in use, the card's self-test result, items by stage, and with the comparison its totals |
| missing lists | One array per declared list, each entry a name and a count of calls |
| `stand_ins` | Each stand-in reached: name, calls, calls in the phase, and its contexts with their counts |
| `problems` | Counts by severity and every problem: id, severity, count, first and last frame, title, whether it is a developer problem, where, and up to 8 of its details with counts: the first and the newest, taken with the problem at one moment |
| `debug_actions` | How many game changes succeeded, whether the session is modified, and the record of every request |
| `messages_dropped`, `messages` | The log's warnings and errors, each distinct text once with its channel, level and count, up to 400 |

Before writing the draw counters, `zr_scene_settle` waits for the card's triangle counts of the last frame, so the report is the same whichever vertex stage ran and with or without the render thread.

A game adds its own members with **section writers**: `zreport_add_section(name, writer, user)` registers a function that writes members into the same object, after the program's first members, with the calls of the JSON writer below. Up to 16 sections are kept, and a second section with a name replaces the first. A game may also name a **phase** of its play (`zreport_set_phase`, for Episode I a battle): while the phase's function returns true, every message also counts in `<name>_count` and every stand-in call in `<name>_calls`, so problems of one part of the play can be told apart. `zreport_keep_info_containing` keeps log lines below the warning level whose text holds a given piece among the messages too (Episode I keeps its "not ported" notes this way). What Episode I adds to the report is described in [Automated runs of Episode I](../x1/automated-runs.md).

The file is written beside its name with the suffix `.part` and renamed into place, so a reader never sees half a report.

### The JSON writer

`zreport.h` also exposes the small JSON writer the report uses, for section writers and tools. Members are written in the order of the calls: objects and arrays are opened and closed, integers, unsigned integers, strings and nulls are written with a key inside an object and with a null key inside an array. A container opened with `lines` set puts each member on its own line. Strings are written byte by byte: quote and backslash are escaped, and control bytes and bytes from 0x80 up become `\u00XX`, so text in a game's own encoding reaches the file unchanged in meaning even when it is not UTF-8.

## The problem report folder

The action `base.problem_report` (the Problems panel's "Save a problem report" button) writes a folder that a tester can send by hand. It runs at the next frame, like any action, and the panel shows its result. Nothing is sent anywhere.

The folder is created in the user's data folder as `problem_reports/report-YYYY-MM-DD-HHMMSS/` (with a number added when two reports fall in the same second) and holds:

| File | Contents |
| --- | --- |
| `README.txt` | What the folder is and what each file holds, when it was written and at which logic frame, and the tester's note when `note=` was given |
| `problems.txt` | The problems of the session, newest first, as the panel's "Copy as text" gives them |
| `game.txt` | The game's id, where the play is, its state and counters, the logic frames, how many changes debug actions made, and every debug action of the session with its result |
| `machine.txt` | The program's version and build, the system, the processor, the memory, the graphics adapter and backend with the graphics error count, the displays, and the interface language |
| `settings.toml` | The settings of the session |
| `log.txt` | The log of this run up to now |
| `window.png` | A picture of the window, debug panels included |

Before each text file is written, `problem_report_scrub` replaces the user's home folder with `~` and the user's name, where it is a whole folder name in a path, with `USER`, so the report carries no name of the person or the computer. The report holds nothing of the game's data beyond the picture of the window.

The log file itself is written by the program to `logs/zohar.log` in the data folder (`logs/launcher.log` for the launcher), and the logs of the three runs before it are kept beside it (see [Logging](logging.md)). The program writes the log to the disk every two seconds, so little is lost when the process ends abruptly.

The developer action `base.problem kind=test|save|script severity=note|warning|error text=...` reports a made-up problem, to see the panel, the mark and the notice at work.

## How it is checked

Tests report problems and check the counts, the details kept, the "where" filled at the turn and the bridges. The detectors run on synthetic inputs (a clock, a sound output, memory readings) and must report when their thresholds are passed and keep quiet in their silences. The run report's tests write reports with sections and phases and check what they hold. Details are in [Automated checks](../guide/checks.md).
