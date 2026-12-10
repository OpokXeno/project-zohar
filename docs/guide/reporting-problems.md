# Reporting a problem

When something goes wrong in a game, the people who fix it need to know what the program was doing, where the play was, and on what kind of computer. The program collects most of that by itself while it runs: it writes a log of every run, watches for slow frames, sound that runs dry, memory that keeps growing and a game that stops responding, and keeps every problem it meets in one list. At any moment it can write all of this into a problem report, a folder that a tester sends by hand.

This guide explains what the program records, how to save a report, what to send and what never to send. It is written for someone who plays or tests. The mechanisms behind it are in [Problems, detectors, stand-ins and the run report](../base/problems-and-reports.md), [Threads, clock and float mode](../base/runtime.md) and [Logging](../base/logging.md).

[← Back to the index](../README.md)

## The log files

Every run writes a log file in `data/logs/` of the user folder ([From a disc to a running game](getting-started.md#the-user-folder) says where that folder is). A game session writes `zohar.log` and the launcher writes `launcher.log`. Each start writes its file anew, after moving the files of the earlier runs one step back: `zohar.log` becomes `zohar.1.log`, `zohar.1.log` becomes `zohar.2.log`, and so on. The program keeps the log of the current run and of the three runs before it, so a problem from the last game is still there after one more start.

Each line carries the time since the process started and the logic frame of the game, a logic frame being one step of the game's logic. During a game the file reaches the disk every two seconds and whenever a problem report is written, so little is lost when the process ends abruptly. The same lines also go to the terminal the program was started from, warnings and errors on the error stream.

Every line belongs to a channel, such as `session`, `watchdog` or `problem`, and each channel writes from a level up. `--log CHANNEL=LEVEL` changes that for one run, for example `--log '*=debug'` for every channel or `--log session=trace,watchdog=debug` for two. Higher detail makes larger files, so use it to reproduce one problem and leave it off for everyday play.

The log file is the first thing to read when a game does not start or starts without its text: it names the packs it mounted and the ones it could not find, and says when the chosen graphics interface was not available and the default took its place.

## Problems

The program, the game module and the detectors described below report what went wrong to one hub, the problem list. A problem has a stable id (`gpu.error`, `frame.slow`, `hang`), a severity, a sentence for a person, translated into the interface language, and often a piece of advice. The hub counts each report of an id, keeps the first detail of each and the latest ones, and notes the logic frame, the time and where in the game it happened, in a sentence the game module writes such as the place and whether the player is in control.

| Severity | Meaning |
| --- | --- |
| Note | Worth knowing, nothing is wrong for the player. A known defect of the original is a note |
| Warning | Something may be wrong: a part that is missing, a limit of the original passed, a slow stretch |
| Error | Something is wrong: a graphics error, a script that stopped, a save that failed |

A person sees problems in three places:

- The Problems panel of the debug panels (F1, the panels the code calls the overlay, `zdbg_overlay`), which lists every problem, newest first, with its count, its details, where it happened and its advice. Its Copy button puts the whole list on the clipboard as plain text.
- A short notice at the top of the window, always shown for the failures that cost the player their progress or their changes: a save that failed, a script that stopped and a settings file that could not be written.
- A small mark in a corner of the window, shown while the tester tools are on (`debug.tester_tools`).

Every problem also goes to the log, on the channel `problem`: its first details as they come, and about one line a minute while it keeps coming. Reporting a problem never changes the game.

## What the program watches

Detectors are small checks that run once per round of the game's threads and turn what they see into problems. They need no setup.

| Detector | It reports |
| --- | --- |
| `frame.slow` | More than five frames in ten seconds whose own work took longer than the time they had. One report at most every ten seconds |
| `frame.uneven` | More than ten frames in ten seconds that began late although their work fitted, a sign that other programs keep the processor busy |
| `audio.output_dry` | The sound output running dry because the program could not mix in time |
| `memory.growth` | Resident memory that keeps growing over several minutes, by at least 32 MiB. Linux only |
| `gpu.error` | An error reported by the graphics device |
| `gpu.slow_upload` | Sending pictures to the graphics card becoming very slow for several seconds |
| `gpu.upload_waits` | Sending pictures to the graphics card had to wait because other programs keep the card or the processor busy. A warning; the card itself is fine |
| `render.no_room` | Models that the processor had to prepare because the graphics card had no room for them |
| `render.compare_differs` | Differences between the two vertex stages, with `video.vertex_stage=compare` only |
| `save.settings` | A settings file that could not be written. This one shows the notice |
| `hang` | A game that stopped responding, from the hang watchdog below |

The detectors that measure time stay quiet for a few seconds after the start and after every load, since a load is slow on purpose. They do not judge a deterministic run (`--step`) or a replay at all, whose times mean nothing. The Detectors panel lists every detector with what it found, and can switch one off for the session.

## The hang watchdog

A game stuck in its own code never comes back to the part of the program that handles the window, so nothing on screen changes and the window's close button seems dead. The hang watchdog is a thread of its own that notices this from outside. The program's main turn, the moment once per round of the game's threads when the program handles events and the debug panels, tells the watchdog each time it comes. When no turn has come for ten seconds, the watchdog writes what it can learn to the log: which thread holds the game, for how long, the game's last known state, and on Linux the stack of that thread. It then reports the problem `hang`, once per hang, and writes another line if the game comes back.

The watchdog also makes sure a stuck program can be ended. It keeps a terminate or interrupt signal, or a press of the window's close button seen while a game thread does not hand over, as a request to end. When no turn comes within five seconds after such a request, it logs what it knows and ends the process with exit status 3. That works in every kind of run.

The watchdog stays quiet while the program waits on purpose (a pause while the window has lost the focus, for example) and while a debugger is attached. A deterministic run gets no hang reports, but the end on request still works. At the end of every session the log has one line with the longest wait between two turns and the number of hang reports.

## The problem report

A problem report is a folder with everything a developer needs to read a problem. Save one while the problem is fresh, without quitting the game first:

- In the Problems panel, press "Save a problem report" and type an optional note on what you did just before.
- Or type `base.problem_report note="..."` in the console of the debug panels.
- Or start a run with `--debug-action "@ready base.problem_report"` to save one as soon as the game can.

Saving a report needs no tester tools. The program writes a new folder `data/problem_reports/report-YYYY-MM-DD-HHMMSS/` in the user folder and says where it is.

| File | Contents |
| --- | --- |
| `README.txt` | What the folder is, when it was written, at which logic frame, and the tester's note |
| `problems.txt` | The problems of the session, newest first, with when and where they happened, and their details newest first with the logic frame each last came at |
| `game.txt` | The game, where the play was, the game's state and counters, the logic frame, and the debug actions of the session with their results |
| `machine.txt` | The program's version and build, the system, the processor, the memory, the graphics card and its error count, the displays and the interface language |
| `settings.toml` | The settings of the session |
| `log.txt` | The log of this run up to that moment |
| `window.png` | A picture of the window when the report was written |

`game.txt` counts the changes that debug actions made to the game in the session, because a problem may come from them rather than from the game.

### What the report leaves out

Before it writes a file, the program replaces the home folder of the person (from the variables `HOME` and `USERPROFILE`) with `~`, and their user name (from `USER`, `USERNAME` and `LOGNAME`) with `USER` wherever it is a whole folder name of a path. `machine.txt` names no person and no computer. The report holds nothing of the game's data apart from the picture of the window.

The cleaning applies to the report's own files only. The log files in `data/logs/` keep the paths as they were written, so send the report folder rather than the log files when you can.

## What to send

Send the report folder, packed as a zip file for example, with a few words on what you did just before the problem and whether it happens again at the same place. That is usually all that is needed.

When the game does not start, there is no panel to save a report from. Send `data/logs/zohar.log` (and `launcher.log` when you started from the launcher) and `config/settings.toml`, after looking through them for paths and names you would rather not share.

## The statistics line

`--stats-every SECONDS` writes a statistics line to the log every `SECONDS` of wall time, for problems of speed and memory. Each line gives the time between frames, the work time of the frames (average, median, 99th percentile and longest), the processor time, the resident memory and the game memory, the draws per frame, the time the graphics card spent on a picture (`gpu-ms`: the whole, then by kind of pass, among them the passes of `video.occlusion` and of `video.glow` (`occlusion=`, `glow=`), of the anti-aliasing (`aa=`), of `video.reflections` (`reflect=`), of the contact shadows (`contact=`) and of `video.bounce_light` (`bounce=`), the longest pass, the span from the first pass's start to the last one's end with the pauses between passes, and the passes per picture, all measured on the card and averaged over the pictures whose times came back in the period), the scene's second strips per frame and of them those drawn as a second layer of their run's draw (`second-strips=N (layered M)`, see [Rendering](../base/render.md#second-strips-in-the-draw-of-their-first-strip)), the scene's items per frame and of them those whose set-up was made anew (`items=N (prepared M)`, see [the scene renderer](../base/render-scene.md#the-set-up-kept-between-pictures)), the uploads per frame, the pack reads (count, KiB read and expanded, and the time spent expanding and reading), what the game culled and the views drew of the 3D scene, the camera cuts, and the game's own counters.

With the statistics on, the log also gets a few lines that measure loads: how long the packs took to open at the start, when the first game picture came, and each change of the game's state with its time and logic frame, such as entering a field place or a battle. The differences between those lines are the load and transition times. The Performance panel of the debug panels shows the same figures live ([Debug tools](debug-tools.md)).
