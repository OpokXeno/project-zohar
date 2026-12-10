# Window, events, time and pacing

`zp` wraps the operating system for the rest of the program. It owns the window and its modes, the list of displays, the event queue with the keyboard, mouse and gamepads, monotonic time and sleeping, the wall clock, the user's folders, the system's preferred languages, starting the program again as a child process, the file chooser and message boxes. A second part, the pacer, schedules events at an exact period without drift. The headers are `base/include/zohar/zp.h` and `base/include/zohar/zp_pace.h`, the implementations `base/infra/platform/zp.cpp` and `base/infra/platform/zp_pace.cpp`.

`zp` is implemented on SDL3. Apart from the audio output and the debug panels' drawing, which hand data to SDL3 directly, the base reaches the operating system through `zp`. That keeps the question "how does this work on Windows or macOS" in one file for most of the program. Game modules use `zp` for very little: the wall clock, the user data folder for their saves, and through the base's other modules everything else. The program in `app/` uses it the most.

The few parts that work on Linux only are marked where they appear.

[← Back to the index](README.md)

## Starting

`zp_init(app_name)` starts SDL3 with video, gamepads and events. When video cannot start, it logs a warning on the `platform` channel and starts events only, so that tools and tests can use time and folders on a machine without a display. A second call does nothing. `zp_shutdown` stops SDL3.

## The user's folders

The program keeps everything it writes in one root folder per user, with three subfolders. `zp_path(which, out, size)` writes the path of one of them, with a trailing separator, and creates it when it does not exist. It returns `Z_ERROR_RANGE` when the path does not fit the buffer.

| `which` | Folder | What the program keeps there |
| --- | --- | --- |
| `ZP_PATH_EXECUTABLE` | The executable's folder | Read only: the project packs and the shipped language files beside the program |
| `ZP_PATH_USER_DATA` | `data/` below the root | The converted packs in a folder per game id (`data/x1/main.zpk`, `data/x1/render.zpk`), the saves (`data/x1/saves`), the run logs (`data/logs/`) and saved problem reports (`data/problem_reports/`) |
| `ZP_PATH_CONFIG` | `config/` below the root | `settings.toml`, the debug panels' layout `debug_layout.ini`, and the user's language files in `lang/` |
| `ZP_PATH_CACHE` | `cache/` below the root | Data that can be rebuilt: `shaders/`, the graphics driver's compiled shaders (`display_own_shader_cache` in `app/display.cpp`). On Linux the program points NVIDIA's driver there (`__GL_SHADER_DISK_CACHE_PATH`) unless the player has set the variable or the run has its own folders (`--data-dir`). The driver keeps the shaders of every program in one folder of limited size, and once that is full it stores no more: every run then compiles its shaders again on their first use, and the picture stops for up to 0.4 s each time |
| `ZP_PATH_MODS` | `mods/` below the root | The player's mods, a folder per game id: `mods/x1/`, `mods/x2/` ([mods](mods.md)) |

The root is chosen once, in this order:

1. the folder given to `zp_set_data_root`, which the program calls for `--data-dir DIR`. Tests and automated runs use it to keep each run's files apart.
2. the executable's folder, in portable mode.
3. otherwise the system's per-user folder for applications, as SDL3 gives it for the name `zohar` (`SDL_GetPrefPath`). On Linux that is `~/.local/share/zohar/` unless `XDG_DATA_HOME` says otherwise.

### Portable mode

Portable mode is on when a file named `portable.txt` sits next to the executable. `zp_init` looks for it once, and `zp_is_portable` reports the result. In portable mode `data/`, `config/` and `cache/` are subfolders of the executable's folder. A user who keeps the program on a removable drive, or wants several independent installations side by side, creates that file and every setting, save and converted pack stays with the program. The file's content is not read.

### Preferred languages

`zp_preferred_languages(out, size)` writes the languages the user prefers in the system's settings, best first, as ISO 639 codes with an optional region after an underscore (`es`, `pt_BR`), separated by commas. It writes an empty text when the system names none. The program uses the list when `ui.language` is `auto` ([interface strings](strings.md)).

## The window

`zp_window_create(desc)` creates a resizable window with high pixel density enabled, and `zp_window_destroy` closes it. `ZpWindowDesc` gives the title, the windowed size in window units, the mode, the display (an index into the display list, -1 for the primary one), whether the window starts hidden for tests and tools, and optionally a place on the desktop. A place is used only for a windowed window and only when its top left corner lies on a display, so a display that was unplugged since the last run cannot leave the window out of sight. Systems that do not let applications place windows (Wayland) ignore it.

`zp_window_set_mode(w, mode, display, width, height, refresh_millihertz)` switches between three modes and returns the mode that was actually set:

| Mode | Behaviour |
| --- | --- |
| `ZP_WINDOWED` | A normal window. Leaving a full-screen mode restores the remembered windowed size and place |
| `ZP_BORDERLESS` | Full screen at the desktop's resolution, without changing the display mode |
| `ZP_EXCLUSIVE` | Full screen in a display mode of its own. It picks the closest mode to the request, or to the desktop's size and rate when none is given, and falls back to borderless with a warning when the system refuses |

`zp_window_get_mode` and `zp_window_display` report the present mode and display. `zp_window_get_drawable` gives the size in pixels and the display scale, which on a high-density display differ from the window units. `zp_window_windowed_rect` gives the place and size the window has, or last had, in the windowed mode, so the program can store them in the settings (`video.window_x` and the others) and open the window there next time.

Two handles let other modules reach the window without going through SDL3 themselves. `zp_window_native_handle(w, out)` fills a `ZpNativeHandle` for the graphics device's surface: a window handle on Windows, an X11 display and window or a Wayland display and surface on Linux, a Metal layer on macOS. It returns `Z_ERROR_UNSUPPORTED` when there is none, for example with SDL3's dummy video driver, and the session then runs without a surface ([rendering](render.md)). `zp_window_library_handle(w)` returns the SDL3 window itself, for the debug panels (the code calls them the overlay, `zdbg_overlay`), whose drawing library takes SDL3 events and windows directly.

`zp_window_set_title`, `zp_window_show`, `zp_window_hide` and `zp_window_text_input` set the title, show a hidden window, hide it and turn the delivery of text events on or off.

### Relative mouse mode

`zp_window_set_relative_mouse(w, enabled)` turns relative mouse mode on or off, and `zp_window_relative_mouse` tells whether it is on. In relative mode the pointer is hidden and held inside the window, and every motion arrives as `dx`, `dy` of a mouse move event with no limit at the window's edges. Turning it off gives the pointer back where it was. The free camera of the debug tools uses it for mouse look: the user can turn the camera round any number of times without the pointer stopping at the edge of the screen ([world drawing, free camera, picking and render views](debug-world-tools.md)).

## Displays

`zp_display_list(out, max)` fills `ZpDisplayInfo` entries and returns the number of displays. Each entry has the display's name, its bounds on the desktop, its content scale, the refresh rate of its desktop mode in millihertz (0 when unknown) and the number of exclusive full-screen modes it offers. `zp_display_modes(display, out, max)` lists those modes with size and rate. `zp_display_find(name)` returns the index of the display with a given name, or -1.

Finding a display by name matters because indexes change when displays are plugged in or out. The program stores the chosen display's name in `video.display_name` beside its index and looks the name up first at the next start. The settings page lists the displays from this module, and a problem report records them, so that a report about a picture on a second monitor says which monitor it was.

## Events

`zp_poll_event(out)` returns 1 and fills a `ZpEvent` when an event was waiting, and 0 otherwise. The main turn of a session drains the queue once per turn. Events the base does not report are skipped.

| Event | Fields |
| --- | --- |
| `ZP_EVENT_QUIT` | A quit request: the window's close button, or a terminate signal that SDL3 turns into one |
| `ZP_EVENT_FOCUS_GAINED`, `ZP_EVENT_FOCUS_LOST` | |
| `ZP_EVENT_RESIZED` | `a`, `b`: the new drawable size in pixels |
| `ZP_EVENT_DISPLAY_CHANGED` | The window moved to another display, or displays were added or removed |
| `ZP_EVENT_KEY_DOWN`, `ZP_EVENT_KEY_UP` | `a`: scancode, `b`: repeat flag (down only) |
| `ZP_EVENT_TEXT` | `text`: UTF-8, at most 31 bytes |
| `ZP_EVENT_MOUSE_MOVE` | `x`, `y`: position in drawable pixels. `dx`, `dy`: the motion since the last event, also in relative mode |
| `ZP_EVENT_MOUSE_BUTTON` | `a`: button (1 left, 2 middle, 3 right), `b`: down flag |
| `ZP_EVENT_MOUSE_WHEEL` | `x`, `y`: amounts |
| `ZP_EVENT_GAMEPAD_ADDED` | `a`: device id, `text`: the model. The gamepad is opened here |
| `ZP_EVENT_GAMEPAD_REMOVED` | `a`: device id. The gamepad is closed |
| `ZP_EVENT_GAMEPAD_BUTTON` | `a`: device, `b`: button, `c`: down flag |
| `ZP_EVENT_GAMEPAD_AXIS` | `a`: device, `b`: axis, `c`: value from -32768 to 32767 |

`ZpEvent.native` points at SDL3's own event, for the debug panels, which must forward it to their drawing library. It is overwritten by the next call to `zp_poll_event`.

Two calls look at the queue without taking from it. `zp_wait_event(timeout_ns)` sleeps until an event is waiting or the time has passed, and returns 1 when one is waiting. The launcher uses it to stay idle between redraws instead of drawing at full rate. `zp_quit_waiting` takes the platform's new events into its queue and says whether a quit request is among them, without taking any event. It exists for one situation: a game thread that does not hand over keeps the main turn from coming, so nobody drains the queue. The program's idle function, which runs on the main thread while it waits for the game thread, calls `zp_quit_waiting` once a second and turns a quit into a request to the hang watchdog to end the process ([runtime](runtime.md)).

### Gamepads

Gamepads are opened as they appear and closed as they go. `zp_gamepad_model(device, out, size)` names a gamepad's model in the same way on every connection: `pad-VVVV-PPPP` from its USB vendor and product ids in hexadecimal, or `pad-g` followed by a 64-bit FNV-1a hash of SDL3's device GUID when it has no such ids. The name has at most 31 characters, which fits the event's text. The input module keys its per-model profiles by this name, so the bindings of a given pad come back whenever that model is connected ([input](input.md)). `zp_gamepad_name` gives the gamepad's readable name for the log and the settings page, and `zp_gamepad_rumble(device, low, high, duration_ms)` drives its motors with strengths from 0 to 65535.

## Time

`zp_time_ns` returns monotonic nanoseconds and may be called from any thread. It is the time base of the frame clock, the pacer, the statistics and the watchdog.

`zp_sleep_until_ns(t)` sleeps until the monotonic time `t`. It sleeps in the kernel until half a millisecond before `t`, then uses SDL3's precise delay for the rest. Kernel sleeps can wake late by a fraction of a millisecond, which at 59.94 fields per second would be visible as uneven frames. Spinning for the whole wait would burn a processor core, which a machine with two cores cannot spare while the game, the render thread and the audio thread run. The frame clock and the pacer both sleep this way.

`zp_wall_clock(out)` gives the local date and time, with the weekday (0 for Sunday). Games read it for their play time and for anything they seed from the date. `zp_wall_clock_fix(at)` makes `zp_wall_clock` return a given date from then on, and null gives the system's clock back. A deterministic run fixes the date at its start and moves it on by the time the frames have lasted, so the game sees the same dates in every run (`step_date` in `app/session.cpp`, see [automated runs](../guide/automated-runs.md)). `zp_time_ns` is never fixed, so deterministic code must use the frame clock's step time instead ([runtime](runtime.md)).

`zp_thread_set_name(name)` names the calling thread for process monitors, profilers and debuggers, keeping at most 15 characters. The base names its threads `game-0` and up, `render`, `files-0`, `files-1`, `movie` and `watchdog`. The naming takes effect on Linux only. Elsewhere the call does nothing. The hang watchdog relies on these names on Linux to find a stuck game thread.

## Processes and dialogs

`zp_spawn_self(argv, exit_code)` starts the program's own executable again with the given arguments (null-terminated, without `argv[0]`) and waits for it to end, returning its exit code. On Linux the executable is found through `/proc/self/exe`. The launcher starts every game session this way, so that a session runs in a process of its own ([game module interface](game-module.md)).

`zp_open_file_dialog(w, title, chosen, user)` opens the system's chooser for one existing file. The callback runs later with the chosen path, or null when the user cancelled. The launcher uses it to pick a disc image and a save file to import. `zp_open_file_dialog_filtered(w, title, filter_name, extensions, chosen, user)` is the same chooser showing only the files with one of the extensions (`"zpk"`, or `"png;jpg"`) under the description `filter_name`, and `zp_open_folder_dialog(w, title, chosen, user)` chooses one existing folder; the launcher's Mods screen uses them to add a mod. The callbacks of all three may run on another thread than the caller's, so the launcher only stores the path and takes it on its next frame. `zp_open_folder(path)` opens a folder in the system's file manager through a `file:` URL (`SDL_OpenURL`) and returns false when the system cannot; the launcher's Mods screen uses it. `zp_message_box(title, text, is_error)` shows a blocking message box, for errors before a window exists, such as a session that cannot find its data.

## Pacing

A pacer releases events at an exact period. The render thread's frame limiter uses one to present at most one picture per display field ([rendering](render.md)). A loop that sleeps for one period after each event drifts: it falls behind slowly, because every wake-up is a little late and every period rounded. Over ten minutes at 59.94 per second those errors add up to frames.

`ZpPacer` takes its period as a fraction of nanoseconds, `period_num / period_den`, so that a rate such as 60000/1001 per second is kept exactly. Event k is due at `anchor + k * period`, computed from the anchor and the count, never by adding periods one after another. Rounding errors and late wake-ups therefore never accumulate: each due time is exact, however long the program runs.

| Call | What it does |
| --- | --- |
| `zp_pacer_init(p, num, den)` | Sets up a pacer. The fraction is reduced, a zero denominator is taken as 1. The first event is released at once |
| `zp_pacer_set_period(p, num, den)` | Changes the period. The last event released becomes event 0 of a schedule at the new period |
| `zp_pacer_restart(p)` | Forgets the schedule. The next event is released at once and starts a new one |
| `zp_pacer_due_ns(p, index)` | The due time of an event of the present schedule |
| `zp_pacer_next(p, now_ns, late_periods)` | Books the next event for a caller ready at `now_ns` and returns when it may happen |
| `zp_pacer_wait(p)` | Books the next event on the monotonic clock and sleeps until its due time |

Lateness is handled so that the output stays even. An event whose caller is early is released at its due time. One that is late by less than a period is released at once and keeps the schedule. One that is late by whole periods takes the slot it fell into, so the next event waits for the slot after it and no burst of catch-up events follows. After a lateness of `ZP_PACER_STALL_PERIODS` (30) periods or more, half a second at 60 per second, the schedule starts again from the late event. `late_periods` reports the whole periods an event was late by.

`zp_pacer_next` is pure arithmetic on the time it is given, which lets tests drive a pacer with a simulated clock through minutes of events in a fraction of that time.

## Rules

- Window, display, event, dialog and gamepad functions are for the main thread. `zp_quit_waiting` is for the thread of the window. Time functions and `zp_thread_set_name` may be called from any thread.
- A pacer belongs to one thread.
- No wait spins for long: every wait ends in a kernel sleep or a precise delay of under half a millisecond.
- `zp` does not create threads or load libraries, and it does not map keys or buttons to a game's controls. Threads are the C++ library's ([runtime](runtime.md)), controls are the input module's ([input](input.md)).

## How it is checked

Unit tests check the user folders under a given root, sleeping, the wall clock, starting a child process and draining the event queue with SDL3's dummy video driver. The pacer's tests run long schedules on a simulated clock, with late events, stalls, period changes and restarts, and a few real waits ([automated checks](../guide/checks.md)).
