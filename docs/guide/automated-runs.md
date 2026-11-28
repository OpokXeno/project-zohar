# Automated runs

An *automated run* is a session of a game that nobody plays. The program starts hidden, often in a deterministic step mode, drives the game with a recording of input or with pads at rest, stops after a fixed number of pictures and leaves behind what it met: pictures, a sound file, a line of hashes, a JSON report and a log. Such runs are how the project checks itself. They replay a played stretch of a game to see whether a change altered it, start every scene of a game one after the other to find the ones that fail, and capture pictures to compare with pictures of the original.

All of this is program behaviour shared by every game module. The options live in `app/main.cpp`, the session that applies them in `app/session.cpp`, the input recordings in the input module (`base/include/zohar/zi.h`) and the report in `base/include/zohar/zreport.h`. What differs from game to game is where a run starts, which a game controls through its own arguments, and what the game adds to the report. The arguments, report section and sweep tools of Episode I are in [Automated runs of Episode I](../x1/automated-runs.md).

[← Back to the index](../README.md)

## The shape of a run

A typical automated run names the game, a folder of its own for settings and saves, and the options that make it repeatable:

```
zohar --game x1 --pack <main.zpk> --data-dir <empty folder> --hidden --step --frames 9000 \
      --replay <recording.zrec> --capture <folder>/f%05d.png --capture-every 300 \
      --report <folder>/report.json --state-hash
```

The program reads the options, reserves the game's memory, mounts the packs, opens a window that is never shown, and calls the game module's run function. While the game runs, the program's turn comes once per round of the game's threads. In that turn it feeds the input of the next logic frame, mixes the sound the frames have lasted, writes the captures that are due and collects for the report. When the game returns, because it reached the frame limit, asked to quit or failed, the program writes the report, the last captures and the hash line, and exits with a status that says how the run went.

The flow below shows which option acts at which stage.

```mermaid
flowchart LR
    A["Command line"] --> B["Session start: --data-dir, --pack, --set, --mod, --hidden"]
    B --> C["Input: --replay or --no-input"]
    B --> D["Clock: --step"]
    C --> E["Game runs: --game-arg, --debug-action"]
    D --> E
    E -->|"each turn"| F["Captures: --capture and its frames"]
    E -->|"each turn"| G["Report collects: --report"]
    E -->|"N pictures"| H["Exit: --frames"]
    H --> I["report.json, state-hash line, exit status"]
```

The options for automated runs:

| Option | Effect |
| --- | --- |
| `--hidden` | The window is never shown and nothing is presented |
| `--step` | Deterministic run: the clock steps, nothing waits for the wall clock |
| `--frames N` | Stops after N pictures and checks the run |
| `--no-input` | The game sees the pads at rest for the whole run |
| `--replay FILE` | Plays an input recording (`.zrec`) instead of the devices |
| `--capture FILE` | Writes the game picture to FILE, PNG or PPM by the extension |
| `--capture-frame N`, `--capture-every N`, `--capture-frames A,B,...` | When captures are written |
| `--capture-window` | Captures hold the whole window, debug panels and world drawing included |
| `--capture-outputs` | In a hidden run, each capture also writes pictures of the game target's per-pixel outputs |
| `--audio-out FILE.wav` | With `--step`, writes the mixed sound to a WAV file |
| `--state-hash` | Prints one line at exit with the frame counts and hashes of the last picture and of the game memory |
| `--report FILE.json` | Writes at exit what the run met, as one JSON object |
| `--game-arg KEY=VALUE` | An argument for the game itself, may be repeated |
| `--debug-action LINE` | Queues a debug action, may be repeated |
| `--stats-every SECONDS` | Writes a line of performance figures to the log at that period |
| `--no-present` | Draws every frame but presents none, as for a covered window: with `video.frame_rate=unlimited`, the pictures a second that the program and the card can draw, without the window system's waits |
| `--log CHANNEL=LEVEL` | The level a log channel writes from |
| `--data-dir DIR` | The root of the user folders: settings, saves, logs |
| `--pack FILE` | The main pack, instead of the one in the data folder |
| `--set KEY=VALUE` | A setting for this run only, never written to the settings file |
| `--mod PATH` | A mod (a folder or a pack with a `mod.toml`) mounted above the active mods for this run ([mods](../base/mods.md)) |
| `--dump-textures DIR` | Writes every picture the game draws from its textures below `DIR`, once each, at the path a mod replaces it by, with an index per folder ([image replacement](running.md#image-replacement)) |

The full list of options is in [Running the program](running.md).

## A folder of its own

A run that must give the same result twice cannot depend on the settings, saves and logs of whoever runs it. `--data-dir DIR` makes DIR the root of the user folders: the settings file, the saves and the `logs` folder are taken from there, and an empty folder gives a run the default settings and no saves. The main pack is then looked for under that root as well (`<data>/<game id>/main.zpk`), so an automated run usually names its pack with `--pack`. The render pack is found beside the main pack and the project data pack beside the program, as for any session (see [Data packs and tools](data-packs-and-tools.md)).

`--set KEY=VALUE` changes one setting for the run without touching the file, so a run can switch an optional fix of the game or the vertex stage while the settings file stays as it is.

## Hidden runs

`--hidden` creates the window without showing it. The game draws as usual into its own target, so captures and the picture hash work, but the run changes a few things for an audience that is not there.

- A failure before the session starts (no data, no graphics device) is printed on the error stream and opens no dialog, since nobody would close it.
- Without `--step` the sound is mixed at the real rate and played nowhere, whatever `audio.device` and `audio.latency` say.
- The layout file of the debug panels (which the code calls the overlay, `--overlay`) is neither read nor written unless `--debug-layout` names one, so every run starts from the same arrangement.
- The problems' notice and mark are not drawn, unless the captures are of the window (`--capture-window`).
- The game does not pause when the window loses the focus.
- Nothing is presented, as with `--no-present`. Presenting the window's picture while another program kept the graphics card busy changed single pixels of the game's pictures by one step, so hidden runs leave the window system out.

A hidden run without `--step` still runs at the real pace of the game.

## Checking that step runs repeat

[The step determinism check](checks.md#the-step-determinism-check) runs each scene alone and then two copies at once beside a busy real-time copy of the program, and compares every picture hash. It exits with 1 on any difference.

## The step mode

`--step` makes a run independent of the wall clock, which is the condition for two runs of the same input to end in the same state. It changes four things.

- The frame clock advances by one field period per frame, the period being taken from the field rate of the game's disc description (`ZGameDiscSpec.field_rate_millihertz`), and nothing waits for the display. A hidden run in the step mode goes as fast as the machine can draw.
- The sound is mixed one frame's worth per frame and not played. With `--audio-out FILE.wav` that mix is written to the file, which gives a sound recording that is the same on every machine. Without `--step`, `--audio-out` is ignored with a warning. The file never depends on the output device, the buffer size or the mute in the background, and the group levels given with `--set audio.volume.GROUP=N` apply to it.
- File reads finish at their first poll, so a load takes the same number of frames every time, and a read the game cancels is read whole, so the memory it leaves does not depend on the disk.
- The date is fixed. The run starts at 2001-01-01 12:00:00 and the date moves on with the time the frames have lasted. Games count play time and seed things from the date, so a real date would make two runs differ.

Some tools behave differently in a step run. The game speed controls have nothing to change and say so, and the player's fast forward and battle speed are not started in a step run or a replay: `--set speed.battle=2` and `--set` of the fast-forward settings are ignored there, and so is the `speed.fast_forward` action. They are for hidden real-time runs. The automatic save is also off in a deterministic run, so its pictures are those of a run without it. Detectors that measure real time do not run, and the hang watchdog does not report hangs (it still ends a stuck process on a terminate signal). A replay of a recording without `--step` is treated the same way by the detectors, since its times mean nothing either.

## Frame limit and exit status

`--frames N` reaches the game module as `ZGameRunArgs.frame_limit`, and the game ends its run after N pictures. At exit the program logs the pictures drawn and the graphics errors counted, and the run fails when fewer than N pictures were drawn or any graphics error was counted. A graphics error is a defect of the program whatever the picture looks like, so a limited run treats it as a failure.

| Exit status | Meaning |
| --- | --- |
| 0 | The game ended normally (`Z_EXIT_QUIT`), and a limited run passed its check |
| 1 | The game asked to go back to the launcher (`Z_EXIT_TO_LAUNCHER`) |
| 2 | An error (`Z_EXIT_ERROR`): the session could not start, a recording or a debug action line was refused, the game failed, or a limited run failed its check |
| 3 | The hang watchdog ended a process that did not come back to its turn after a request to end |

The *hang watchdog* (`base/include/zohar/zrt_watchdog.h`) is a thread that notices when the program's turn has not come round for a long time. In a run that is not deterministic it reports such a hang with what it can tell from outside, and in every run it ends a stuck process that has been asked to end, because a game stuck in its own code would otherwise never see the request.

## Input: pads at rest, or a recording

Without input options an automated run reads the devices of the machine like any session, which is rarely what a check wants. Two options replace them.

`--no-input` gives the game the pads at rest for the whole run. A scene that plays by itself (an opening, a cutscene) can be checked this way.

`--replay FILE` gives the game the pad states of an *input recording*: one record per logic frame of what the two controller ports held, written earlier. Because the game sees exactly the same pads at exactly the same logic frames, a recording reproduces a played stretch of the game, as long as nothing else differs (see the step mode above). When the recording ends the replay stops and the devices take over. The program checks a recording before the run starts and refuses it, with the reason in the log and exit status 2, when the file cannot be opened, is not a recording, has a format version the program does not read, is cut (its last record is not whole), was made with another game, or was made at another field rate.

An automated run can also feed input without a recording. The debug actions `input.event`, `input.control` and `input.profile.next` act as a device would: `input.event source=KEY down=0|1` presses or releases a source (`key:Z`, `mouse:left`, `pad:south`, `axis:lefty-`), `input.control name=NAME` presses and lets go a program control such as `next_profile`, and `input.profile.next` switches the game to the next control profile. `settings.set option=input.active_profile value=ID` switches the profile in a run. For example, to hold Down for eight frames from frame 360:

```
zohar --game x2 ... --step --frames 480 \
  --debug-action "@360 input.event source=key:Down" \
  --debug-action "@368 input.event source=key:Down down=0"
```

The program itself has no option that records. Recordings are written by the tools that need them, which write the format directly (the sweeps of Episode I make theirs this way), and by the input module's `zi_record_start` for code that links it. While a recording is made or replayed, the free camera refuses to turn on, since it would change the pictures that such a run is usually checked by (see [Debug tools](debug-tools.md)).

### The recording format

A recording is a header followed by the records. All numbers are little-endian.

| Offset | Size | Content |
| --- | --- | --- |
| 0 | 4 | Magic `ZRC1` |
| 4 | 4 | Format version, 1 |
| 8 | 8 | Game id, for example `x1`, padded with zeros |
| 16 | 4 | Field rate in millihertz, for example 59940 |
| 20 | 64 | The start state, free text padded with zeros ("new game", a scene name) |
| 84 | | The records, one per logic frame |

A record is 34 bytes followed by its anchors. The first 32 bytes are the pad states of port 1 and port 2, 16 bytes each (the buttons, four stick bytes with 128 at rest, pressure bytes, whether a pad is connected and its kind). The next two bytes are a count of anchors and are followed by that many 32-bit anchor ids. An *anchor* marks that the game reached a named point in that frame, so that tools can align a recording with another run of the same stretch. The input module and its controller model are described in [Input](../base/input.md).

## Captures

`--capture FILE` writes pictures of the run. A `%d` in FILE, or a width such as `%05d`, becomes the frame number, and the extension chooses PNG (`.png`) or PPM (anything else). Three options say which frames are written, and they combine:

| Option | Frames written |
| --- | --- |
| `--capture-frame N` | Frame N (0 for the first) |
| `--capture-every N` | Frames N, 2N, 3N and so on |
| `--capture-frames A,B,C` | The listed frames |
| none of them | Frame 0 only |

A frame number counts the pictures the game has submitted. When two turns of the program come between two due frames, the capture gets the picture submitted last, and a run that ends right after a due frame still writes it. A capture waits for the render thread to draw the picture, so the picture of frame N is the same whether frames are drawn on a thread of their own or not. A picture that cannot be read or written is a warning in the log, not a failure.

A capture holds the game picture at the internal resolution in use (512 x 448 at the original resolution, the chosen size at the other choices of `video.resolution`). While a render view of the debug tools is on, a capture holds the view instead. `--capture-window` captures the whole window as shown, with the debug panels and the world drawing, at the window's size.

`--capture-outputs` writes, beside each capture of a hidden run, a picture of each of the game target's extra outputs: per-pixel data the renderer keeps beside the picture about the surface each pixel shows (see [Per-pixel outputs and the frame before](../base/render-outputs.md)). The pictures take the capture's name with the kind before the extension, so `f00300.png` gets `f00300.motion.png` and its siblings (the reflect output, `f00300.reflect.png`, shows the share of the reflection strip in red; it exists only in a frame that asks for the reflections while `video.reflections` is on). A run with a visible window ignores the option, since the pictures are for tests and not for a person watching. A device without an output writes no picture of it.

| Picture | What it shows |
| --- | --- |
| `NAME.motion.png` | The motion since the frame before: red and green are 128 plus 8 per target pixel of motion in x and y, clamped, and blue is 128. A still picture is a flat grey |
| `NAME.normal.png` | The surface's normal in the world: x, y and z from -1 to 1 as 0 to 254 in red, green and blue. Black where no surface wrote one |
| `NAME.base.png` | The surface's colour before light, as written |
| `NAME.id.png` | A colour of its own for each object, mixed from the bits of its key so that neighbours differ. Black where no surface wrote one |

## The state hash

`--state-hash` prints one line at exit:

```
state-hash frames=<drawn> logic-frames=<logic> picture=<hash> memory=<hash> memory-bytes=<size>
```

`frames` counts the pictures the renderer drew and `logic-frames` the logic frames of the frame clock. `picture` is the XXH3 hash of the RGBA bytes of the last game picture. It reads the game's own target, never a render view, the world drawing or the debug panels, so the debug tools do not change it. It does depend on the internal resolution, so two runs compared by it must use the same `video.resolution`. `memory` is a hash of every committed byte of the game's memory range, and `memory-bytes` is how many bytes that is.

The game's memory holds, beside the game's own data, records of the program that contain host pointers, and their values change from run to run because the system places the program's memory at random addresses. Before hashing, every aligned 8-byte word that points into the game's range is replaced by a tag and its offset in the range, and every word that looks like a pointer elsewhere by a constant. The range itself and the game's text tables are also placed at the same addresses in every run, because records that reuse memory without clearing it keep fragments of such addresses in bytes they do not overwrite, and no tag can find a fragment. The result is that two runs of one recording in the step mode on one build print the same line.

## The run report

`--report FILE.json` makes the program collect what the run met and write it at exit as one JSON object. The report starts before the game runs and is written when the game's run returns, before the renderer finishes, so its draw figures are those of the last frame the game drew. The file is written beside its name with `.part` added and renamed into place, so a tool that reads it never sees half a report.

The report has members that every game has, written by the base (`base/infra/dbg/zreport.cpp`):

| Member | What it holds |
| --- | --- |
| `exit_reason` | What the game's run returned |
| `frames` | Rounds of the game's threads |
| `logic_frames` | Logic frames of the frame clock |
| `gpu_errors` | Errors reported by the graphics driver |
| `asserts` | Counts of the three kinds of assertion report: `invariant` (a condition the code relies on found false), `limit` (a limit of the original passed) and `original_bug` (a known defect of the original reached) |
| `draw` | What the 3D scene of the last frame drew: views, items, items skipped, triangles, runs without texture, items per vertex program family, what the game's view rule culled, the blocks given to the views and those not drawn, the disagreements between the game's rule and the renderer's own test, and the 2D draws that wrote depth after the scene |
| `vertex_stage` | Where the models' vertices were computed and how many, with comparison figures when that check is on |
| missing parts | One list per kind the game declares (for Episode I `missing_natives`): each name the game asked for and the port could not give, with its count |
| `stand_ins` | Each *stand-in* reached (a function that takes the place of one the port lacks), with its call count and the game contexts it was called from |
| `problems` | Counts of errors, warnings and notes, then each problem with its id, severity, count, first and last frame, title, place and up to 32 distinct details |
| `debug_actions` | How many actions changed the game, whether the session counts as modified, and each request with its frame, text, status and result |
| `messages_dropped`, `messages` | The warnings and errors of the log, merged by text with a count, up to 400 distinct texts |

A game adds members of its own through *section writers* (`zreport_add_section`), which the base calls after its first members and before its lists. A game may also name a *phase*, a part of its play that the report counts apart: while the phase is active, each message also counts in `<phase>_count` and each stand-in call in `<phase>_calls`. Episode I adds its section and a `battle` phase, and keeps log lines that contain "not ported" among the messages although they are below the warning level. The members of its section are described in [Automated runs of Episode I](../x1/automated-runs.md).

The report judges nothing by itself. A sweep reads the report of each run and calls a run a fault when, for example, it shows assertion reports, script faults or graphics errors.

## Debug actions and logs in a run

`--debug-action LINE` queues a debug action before the game starts, in the same text the debug Console takes. `@N` first waits for logic frame N and `@ready` until the action can run. An automated run uses them to reach a state without playing to it, to open panels for a capture of the window, or to switch a tool on at a known frame. A line that is not valid ends the run with exit status 2 before the game starts. The results go to the log channel `debug.action` and to the report's `debug_actions`. Actions that change the game do not need the tester tools from the command line. The actions are described in [Debug tools](debug-tools.md). `saves.autosave` asks for an automatic save at the first moment the game allows, whatever the settings (a field with the party in control; a run that asks in a battle waits until it ends). `--set saves.autosave_test_seconds=N` makes a run save every N seconds of play. Without the action or that setting a deterministic run never saves by itself. In a real-time hidden run, `--set speed.battle=2` and `--debug-action "speed.fast_forward state=on"` speed the game up.

Every run writes its log to `logs/zohar.log` in the data folder, and keeps the three logs before it as `zohar.1.log` and on. The file reaches the disk every two seconds, so little is lost when a run is killed. `--log CHANNEL=LEVEL` changes what a channel writes, several channels separated by commas, `*` for every channel. `--stats-every SECONDS` adds a `stats:` line of performance figures at that period of wall time, with the time of the first picture and each change of the game's state (see [Debug tools](debug-tools.md#performance)).

## Game arguments

Where a run starts is the game's business: the program does not know what a scene, a battle or a test screen is. `--game-arg KEY=VALUE` passes an argument to the game module and may be given several times. The game receives them in `ZGameRunArgs.argc` and `argv`, with its own id in the place of a program name and the arguments in the order given, and reads them at the start of its run. The game module describes them in its `argument_help`, which `zohar --help` prints after the program's options under "Arguments of the game ID".

For Episode I the arguments start the session in a scene instead of the title, start a battle definition, open the terminal or a minigame, run a test program of the original or play one sound alone, and the argument `end=1` ends a run when the scene's event ends and says how in the report. They are described in [Automated runs of Episode I](../x1/automated-runs.md).

## Checking a change by replaying a recording

The step mode, a recording and the state hash together give a check of a change that needs no picture of the original: replay a recording of a played stretch of the game on the build before the change and on the build after it, and compare the hash lines. When the change was meant to leave the game's behaviour alone (a rewrite of a renderer path, a cleanup of the base), the lines must be equal. When it was meant to change behaviour, the first picture that differs shows where it did. Recordings hold input for one game's data and are kept outside the repository. [Automated checks](checks.md) describes how such checks fit with the other checks of the project.
