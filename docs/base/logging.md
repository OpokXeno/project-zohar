# Logging

`zlog` carries the program's log messages and its assertions. A message is written to a named channel with a level, and when the channel admits that level the formatted text goes to every sink: the console, the log file of the run, the debug panels' Log panel, the problems hub and the run report. Assertions come in three kinds: a broken invariant of the base, a limit of the original game that was exceeded, and a known defect of the original that was triggered. Only the first kind stops the program. The header is `base/include/zohar/zlog.h`, the implementation `base/infra/log/zlog.cpp`.

Every module of the base, the program and the game modules log through `zlog`, so it has to be usable before anything else is set up and from any thread. It depends on nothing but the C++ library. The assertion functions carry the `zdbg_` prefix because they belong to the debugging tools, but they are declared and implemented here, so that the smallest module can assert without pulling in the debug panels.

[← Back to the index](README.md)

## Channels and levels

A channel is a name for a source of messages, such as `pack`, `session` or `x1.boot`. `zlog_channel(name)` returns the channel's id, creating the channel at `ZLOG_INFO` the first time. Modules look their channel up once and keep the id. `zlog_channel_name(id)` gives the name back, `"?"` for an unknown id, and `zlog_channel_count` tells how many channels exist, so that a caller can walk ids from 0 to the count less one.

There are at most 64 channels. When they are used up, `zlog_channel` returns 0, the first channel created, for every new name. The limit lets the levels live in a fixed array of atomics, which is what makes the level check free of locks.

Base modules use short names for their area: `mem` for [game memory](memory.md), `pack` for [files](files.md), `cfg` for [settings](settings.md), `platform` for the [platform layer](platform.md), `watchdog`, `render`, `gpu`, `audio`, `video`, `input`, `save`, `assert` and others. The program uses `session`, `launcher` and `debug.action`. A game module puts its id first: Episode I logs on `x1` and on channels such as `x1.boot` and `x1.script`. Its `game` channel carries the text output of the game code itself (`zgs_printf`). The games print their Japanese messages in EUC-JP, and the log file, the console and the Log panel take UTF-8: `zgs_printf` and `zgs_puts` write each pair of bytes from 0xa1 to 0xfe that the converter's JIS X 0208 table holds (`engine/convert/zgc_jis_table.inc`) as that character in UTF-8, and every other byte above 0x7f by itself as `\xhh`, so that its value stays visible. Lines of ASCII only stay as they were, backslashes included, so a game line that prints `\xhh` itself reads like an escaped byte. Half-width kana (0x8e) and the three-byte codes (0x8f) are not decoded; the games do not print them. Any channel can be found by its name in the Log panel and set with `--log`.

The levels, from lowest to highest, are `ZLOG_TRACE`, `ZLOG_DEBUG`, `ZLOG_INFO`, `ZLOG_WARN`, `ZLOG_ERROR` and `ZLOG_OFF`. A message is delivered when its level is at least the channel's level and below `ZLOG_OFF`. `zlog_set_level` and `zlog_get_level` set and read a channel's level, and an unknown id reads as `ZLOG_OFF`. `zlog_enabled(channel, level)` tells whether a message of that level would be delivered, for a caller that wants to skip expensive work for a message nobody will see.

`zlog_write(channel, level, format, ...)` checks the level first and formats the message only when it will be delivered. A message that is not delivered costs one atomic load and one comparison, so trace messages can stay in hot paths of game code. A delivered message of up to 511 bytes is formatted on the stack, a longer one on the heap. The format is checked against the arguments at compile time (`ZOHAR_PRINTF`, see [common definitions](common.md)).

### Levels from the command line

`--log CHANNEL=LEVEL[,CHANNEL=LEVEL...]` sets levels for one run. The program passes the text to `zlog_apply_levels` while it reads its arguments. A named channel is created if it does not exist yet, so the level is in place before the module that writes to it starts. The channel `*` sets every channel that exists at that moment. The level words are those of `zlog_level_name` and `zlog_level_from_name`: `trace`, `debug`, `info`, `warn`, `error` and `off`. A part that is not of the form `CHANNEL=LEVEL` stops the parsing there, and the program prints a warning. Without `--log` every channel runs at `ZLOG_INFO`.

## Sinks

A sink is a function that receives each delivered message as `(user, channel, level, text)`. `zlog_add_sink(sink, user)` adds one and returns a handle, and `zlog_remove_sink(handle)` removes it. Sinks are called one after another while a mutex is held, so messages from different threads never interleave. A sink therefore must not call `zlog_write` itself (it would wait on the same mutex) and should be short. A sink added later receives nothing that was written before it.

A running session has several sinks, each added by the part of the program that needs it:

| Sink | Added by | What it keeps |
| --- | --- | --- |
| Console | `zlog_add_console_sink`, first thing in `main` | `[level] channel: text` lines, warnings and errors on standard error, the rest on standard output |
| Run file | `zlog_open_run_file`, through `log_file_start` in `app/problem_report.cpp` | Every delivered line with its time and logic frame, in the user's data folder |
| Log panel | `zdbg_log_ring_start` | The last 5000 lines in memory, for the Log panel of the debug panels |
| Problems hub | `zdbg_problems_bridge_log` | Each warning and error as a problem, counted by channel |
| Run report | `zreport_start`, with `--report` | Warnings and errors, counted, for the report written at exit |

`zlog_add_file_sink(path)` is the simpler built-in file sink. It creates the file, truncating an old one, writes the same lines as the console and flushes after each warning or error. It returns `Z_ERROR_IO` when the file cannot be opened.

### The log file of a run

`zlog_open_run_file(folder, name, keep_older, path_out, size)` writes the log of one run to `folder/name.log`, created anew. Before it opens the file, it moves the files of earlier runs one step back (`name.log` becomes `name.1.log`, `name.1.log` becomes `name.2.log`, and so on) and deletes the oldest beyond `keep_older`. The full path goes to `path_out`.

The program writes `logs/zohar.log` for a session and `logs/launcher.log` for the launcher, in the user's data folder ([platform](platform.md)), and keeps three older files of each. A user who reports a problem after a bad run therefore still has that run's log after starting the program again once or twice. A problem report saved from the debug panels copies the log of the run into its folder as `log.txt`, with the user's home folder and name removed ([problems and reports](problems-and-reports.md)).

Each line of the run file starts with the time since the process started and the logic frame: `[   12.345 f1234] [warn] pack: ...`. The frame comes from the function given to `zlog_set_frame_source`, which the program sets to the frame clock's count ([runtime](runtime.md)). With the frame on every line, a message in the log can be matched to a capture, a recording position or a debug action that waited for a frame. Lines of `ZLOG_WARN` and above are flushed to the disk at once. `zlog_flush` writes the rest of what the log files hold in memory, and the hang watchdog calls it before it reports a hang or ends the process, so the last lines before a stuck state are on the disk.

### The Log panel and the problems hub

The Log panel (`base.log`) lives in the debug panels (the code calls them the overlay, `zdbg_overlay`). It shows the lines its ring sink keeps, with filters by level, channel and text ([debug panels](debug.md)). The problems hub turns each warning and error into a problem identified by its channel (`log.pack`, `log.x1`), so that a run that logged warnings shows them among its problems and in a tester's report. Messages of the `problem` and `assert` channels are left out there, because the hub has them already.

## Assertions

An assertion in this code base is a statement that a condition holds, with a kind that says what it means when it does not:

| Kind | Macro | Meaning | Stops the program |
| --- | --- | --- | --- |
| `ZDBG_KIND_INVARIANT` | `ZDBG_ASSERT(condition)` | A rule of the base or the program is broken, and continuing could corrupt data | Yes, unless a handler accepts it |
| `ZDBG_KIND_LIMIT` | `ZDBG_LIMIT(value, limit)` | The game went past a size the original had room for, such as a table or a buffer | Never |
| `ZDBG_KIND_ORIGINAL_BUG` | `ZDBG_ORIGINAL_BUG(id)` | A known defect of the original was triggered | Never |

The three kinds exist because a port meets two sorts of trouble that a normal program does not. When game code exceeds one of the original's limits, the port usually has room and the game can go on, but the event should be visible, because on the console it would have failed or corrupted something. When a known defect of the original triggers, the port keeps the original's behaviour by default (the player should see the game as it was), and the event should be counted, because it explains a strange result later. Neither should stop the game. Only a broken invariant of the port's own code should.

`ZDBG_ASSERT(condition)` reports an invariant with the condition's text when it is false. `ZDBG_LIMIT(value, limit)` evaluates to true when `value <= limit`, and otherwise reports a limit and evaluates to false, so it can guard the code that follows. `ZDBG_ORIGINAL_BUG(id)` reports a defect with an id as its text. A game module may wrap these calls: Episode I reports its limits and defects through macros of its own that put the id of its defect register in front of the text, and a check compares the ids in the code with the register. The defects that Episode I marks are listed in [options and defects](../x1/options-and-defects.md).

All three go through `zdbg_assert_fail(kind, file, line, text)`, which is also called directly, for example by game memory when a scope passes its limit. It:

1. counts the report by kind, for `zdbg_assert_count`.
2. writes `kind: text (file:line)` on the `assert` channel, as an error for an invariant and as a warning otherwise.
3. hands the report to the problems hub (`zdbg_problem_from_assert`), which shows it among the run's problems with the file name only, without folders, so a report holds no path of the machine that built the program.
4. calls the handler installed with `zdbg_set_assert_handler`, if any, outside the mutex, so the handler may log.
5. for an invariant, calls `abort` unless the handler returned true.

A handler that returns true lets a caller observe an invariant without ending the process, which is how a test checks one. The counts of the three kinds appear in the run report.

## Rules

- Every function may be called from any thread.
- Channel ids are small integers that stay valid for the life of the process. Names are compared exactly.
- A sink must not log. The assertion handler may.
- Logging keeps no history: a sink added later does not see earlier messages. The run file and the Log panel's ring are started early in a session for that reason.

## How it is checked

Unit tests check channels and names, delivery against levels, the heap path for long messages, sink removal and the three assertion kinds with a handler ([automated checks](../guide/checks.md)). `test_zgs_compat` checks the lines of the `game` channel: pieces joined into lines, long lines in parts, every two-byte code from a1a1 to fefe against the JIS X 0208 table and the other bytes above 0x7f as `\xhh`.
