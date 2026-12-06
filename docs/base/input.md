# Input

The three games read the console's controller: sixteen buttons, two analog sticks and a connection state, polled once per frame on one of two controller ports. A PC has none of that. It has a keyboard, a mouse and any number of gamepads of different makes, which come and go while the program runs. The input module, `zi`, sits between the two. It turns the host's devices into two logical pads with the controller's layout, lets the user remap every control, assigns gamepads to pads, and can record what the pads did frame by frame and play it back.

Because all three games read the same controller, the logical pad is a base concept and not a game's. A game module only names the controls it uses and reads pad states. The header is `base/include/zohar/zi.h` and the implementation `base/services/input/zi.cpp`. The program's settings for input live in `app/input_options.cpp` and its remapping screen in `app/input_screen.cpp`. How a user sets up input is described in [Running the program](../guide/running.md), and how recordings drive automated runs in [Automated runs](../guide/automated-runs.md).

[← Back to the index](README.md)

## The logical pad

A logical pad is what a game polls. There are two (`ZI_PORTS`), numbered 0 and 1 for the console's two controller ports. Its state is a `ZiPadState`:

| Field | Contents |
| --- | --- |
| `buttons` | One bit per button, set while it is pressed, in the bit order of the console's controller: `ZI_SELECT` is `0x0001`, `ZI_START` `0x0008`, the directions `0x0010` to `0x0080`, the shoulder buttons `0x0100` to `0x0800`, the four face buttons `0x1000` to `0x8000` |
| `sticks[4]` | Right x, right y, left x, left y, each 0 to 255 with 128 at rest. 0 is fully left or up, 255 fully right or down |
| `pressure[8]` | Always 0. Pressure-sensitive buttons are reported as absent |
| `connected`, `kind` | Whether a device drives the pad, and `ZI_KIND_ANALOG` for a connected pad or `ZI_KIND_NONE` |

The layout is the controller's own so that game code can keep reading the bits and bytes it always read. A connected pad always reports itself as analog, because a host gamepad always has sticks and the keyboard can drive them too.

## Sources, controls, bindings and profiles

The module's vocabulary describes a path from a physical thing a user presses to a bit or byte the game reads.

A **control** is one thing on the logical pad that can be driven: the sixteen buttons by their bit index (0 to 15), then the eight stick directions (`ZI_CONTROL_LEFT_STICK_LEFT` is 16, up to `ZI_CONTROL_RIGHT_STICK_DOWN` at 23). A stick is two pairs of directions so that keys, which are on or off, can drive it as easily as an axis.

A **source** is one physical input: a key by its scancode, a mouse button, one direction of the mouse wheel, a gamepad button, or one half of a gamepad axis (`ZI_SOURCE_PAD_AXIS_PLUS` and `ZI_SOURCE_PAD_AXIS_MINUS`). Splitting an axis into halves lets the left half of a stick drive "left" and the right half drive "right", and lets a trigger, which moves only one way, drive a button.

A **binding** (`ZiBinding`) ties one source to one control. It may carry its own press threshold and dead zone in percent, which then override the profile's. It also has a mode and may carry a second source.

The mode (`mode`: `ZI_MODE_HELD`, `ZI_MODE_TOGGLE` or `ZI_MODE_TURBO`) says how a press of the source becomes the control's press. Held presses the control while the source is held. Toggle switches the control on or off with each press of the source. Turbo repeats the control, pressed and released, while the source is held, every `ZiTuning.turbo_frames` logic frames. The modes are worked out at the latch, so a recording holds their result.

A binding may carry a second source (`source2`, `code2`): a modifier key, or a second button or trigger. It then presses only while both are held, a combination. A wheel turn cannot be the held half.

The word profile also has a second sense in the program. A **control profile** is the player's whole layout: a named set of keyboard bindings, gamepad bindings, per-model bindings and stick settings, from which the program loads the module's profiles. The code calls it an `InputScheme`; the module's own profile, one device kind's bindings, is unchanged. See [Profiles and program controls](#profiles-and-program-controls).

A **profile** is the list of bindings of one kind of device, with its tuning (`ZiTuning`: dead zone, press threshold and stick sensitivity, and the stick settings below). There are three kinds of profile id:

| Id | Serves |
| --- | --- |
| `keyboard` (`ZI_PROFILE_KEYBOARD`) | The keyboard and the mouse |
| `gamepad` (`ZI_PROFILE_GAMEPAD`) | Every gamepad whose model has no profile of its own |
| any other text | One gamepad model, by the id the platform layer reports when the gamepad connects, such as `pad-045e-028e` |

`ZiTuning` also has `invert` (bits per stick axis, `ZI_INVERT_LEFT_X` and its kin), `swap_sticks`, `round_sticks` (bits `ZI_ROUND_LEFT` and `ZI_ROUND_RIGHT`) and `turbo_frames` (1 to 60, 0 for 2). All are off by default, so a profile that does not name them behaves as before. Swap makes the sources of the left stick drive the right stick and the other way round. Invert and round apply to the sticks as the game reads them, after the swap. A square dead zone cuts each axis of a stick by itself, as the module always did. A round dead zone cuts the stick as a whole, from its two axes together, so a diagonal needs no harder push.

Per-model profiles exist because gamepads differ. A model with an unusual button layout, or a worn stick that needs a larger dead zone, can be tuned without changing every other gamepad.

An **action** (`ZiAction`) gives a control a name for the settings file and a label for the remapping screen. The module starts with a table of the controller's controls (`kConsoleActions`: `cross`, `circle`, `square`, `triangle`, the four directions, `l1` to `r3`, `start`, `select`, then `left_stick_left` to `right_stick_down`). A game module installs its own table through `zi_set_actions`, usually to list only the controls it reads or to label them. Episode I installs the full controller set. The table is not copied and must outlive the module.

## From device events to a pad state

The module keeps two pictures of the input: a picture of the devices, which changes whenever an event arrives, and the latched pad states, which change only once per logic frame (one step of the game).

```mermaid
flowchart LR
    E[Platform events] -->|zi_handle_event| D[Device picture: held keys and buttons, wheel turns, axis values]
    D -->|zi_frame_advance, once per logic frame| L[Latched pad states]
    R[Recording file] -->|during a replay| L
    L -->|zi_pad_poll| G[Game]
    L -->|while recording| F[Recording file]
```

Platform events arrive through `zi_handle_event` on the main thread (the event types come from the platform layer, see [Window, events, time and pacing](platform.md)). They only update the device picture: which keys and mouse buttons are held, how many wheel turns happened since the last latch, and for each gamepad its held buttons and axis values.

Nothing reaches the game until `zi_frame_advance`, which the program calls once per logic frame. It computes each pad from the device picture and stores the result. `zi_pad_poll` returns that latched state until the next latch. The split makes the input deterministic. Every read within a frame agrees, however often or from whichever thread the game polls, and the state of a frame depends only on events that arrived before its latch. A replay can then substitute recorded states at exactly the same point.

### Computing a pad

For each pad, the module evaluates the keyboard profile when the keyboard drives that pad, and the profile of every gamepad assigned to it. Each binding gives an amount from 0 to full travel:

- On a button, a digital source (key, mouse button, wheel, gamepad button) presses it while held. An axis presses it when pushed to at least the threshold, the binding's own or else the profile's (50 percent by default).
- On a stick direction, a digital source pushes the stick fully. An axis is read as rest up to the dead zone, and the remaining travel is spread over the full range. The result is multiplied by the profile's sensitivity in percent and held at the end of the range. A sensitivity above 100 reaches the full stick range before the physical stick is fully pushed.
- Several bindings may drive one control. Buttons combine by OR. A stick direction takes the largest amount.

The two directions of each stick axis then become one byte: the positive amount minus the negative amount, mapped so that 0 is fully left or up, 128 is rest and 255 is fully right or down. Opposite directions held together cancel out.

Three details matter on a PC:

- A wheel turn counts as a press for the one logic frame in which it happened, and the turn counter is cleared at every latch. A wheel has no "held" state.
- When the window loses the focus, every held key and mouse button is released. A key released while another window has the focus never reports its release, and the game would otherwise see it held forever.
- While `zi_set_blocked(true)` is in effect, every pad reads at rest but stays connected. The program blocks the game's input when it runs with `--no-input` and while the debug panels take the keyboard and mouse. The debug panels are the windows shown with F1, which the code calls the overlay (`zdbg_overlay`, `--overlay`).

The module does no key repeat and no edge detection. A pad state is the held state of each control, which is what the console's controller reported too. Games detect presses themselves by comparing frames. Mouse movement is not a source: the game has no pointer.

## Devices and pads

The keyboard and the mouse drive one pad, chosen with `zi_keyboard_set_port`: pad 0 by default, or -1 for none.

Each pad has a gamepad rule, set with `zi_port_set_gamepad`:

| Rule | Meaning |
| --- | --- |
| `auto` | The first connected gamepad that no other pad has |
| `none` | No gamepad |
| a model id | The first connected gamepad of that model |

A gamepad is placed when it connects. Pads whose rule names its model are tried first, then pads with `auto`. A gamepad keeps its pad while it stays connected, and a pad that loses its gamepad takes the next free one by its rule. Changing a rule assigns every connected gamepad again, in the order they connected. `zi_gamepad_list` gives the connected gamepads with their model, pad and family, which the remapping screen shows. The family (`ZiDeviceInfo.family`: `ZI_FAMILY_GENERIC`, `ZI_FAMILY_XBOX`, `ZI_FAMILY_SHAPES` for the cross and circle layout, `ZI_FAMILY_NINTENDO`) says what the face and shoulder buttons are called, since they sit in the same places on all of them. `zi_model_family` gives the family of a model id by its USB vendor, for a profile whose gamepad is not connected, and the platform layer reports it for a connected one (`zp_gamepad_family`).

A pad is connected when the keyboard or at least one gamepad drives it. With the defaults, pad 0 is connected from the start because the keyboard drives it, and pad 1 becomes connected when a second gamepad arrives.

### Vibration

`zi_pad_rumble(port, small, large)` takes the two motor strengths, 0 to 255, that a game sets for a pad. The module passes them to every gamepad of that pad through the platform layer when they change, with the small motor on the gamepad's high-frequency motor. A nonzero strength is sent with a duration of one second, and the module sends the effect again when the game sets different strengths, or the same ones half a second after it last did, so that a lasting effect does not stop.

## Button symbols

The games name and draw the console controller's buttons. `zi_button_symbols` tells a game which set to show at this moment: `ZI_SYMBOLS_PLAYSTATION`, the console's own, or `ZI_SYMBOLS_XBOX`, the Xbox buttons in the same places by position, as the default gamepad bindings put them. It is one atomic read, so a game may call it from any thread and for every symbol it draws, and it must call it each time it draws, since the answer changes as the player changes device. It is a display matter only. The answer is not part of the pad state and not part of a recording, and game logic must not depend on it.

`zi_set_button_symbols` takes the setting `input.button_symbols`: `ZI_SYMBOLS_AUTO`, or one of the two sets to show always. With auto, the module follows the device that last gave real input to pad 0:

| Device | Symbols |
| --- | --- |
| A gamepad of family `ZI_FAMILY_XBOX` or `ZI_FAMILY_GENERIC` | Xbox |
| A gamepad of family `ZI_FAMILY_SHAPES` or `ZI_FAMILY_NINTENDO` | The console's |
| The keyboard and mouse | The console's |

Real input is a gamepad button press, a gamepad axis pushed at least half way and past the dead zone of the gamepad's profile, or a key, mouse button or wheel turn that the keyboard profile binds while the keyboard drives pad 0. Stick noise and the program's own keys therefore do not switch the set. A gamepad that is plugged in and takes pad 0 counts as the device in use from that moment, without a press. Until such input comes, and after the device that gave it leaves pad 0, the first gamepad that drives pad 0 decides, and with none the answer is the console's set. During a replay the answer is the console's set unless the setting forces one, and so it is while `zi_set_symbols_follow_devices(false)` is in effect, which the program sets for a run with `--no-input` so that its pictures do not depend on what is plugged in. The module works the answer out under its mutex whenever an event, a pad rule, the keyboard's pad, a replay or the setting changes, and stores it for the atomic read.

## Remapping

The remapping screen of the program and the settings file both work through the same calls.

`zi_profile_set(id, bindings, count, tuning)` creates or replaces a profile. It refuses what cannot work: the keyboard profile accepts only key, mouse button and wheel sources, the other profiles only gamepad sources, and every number must lie in its range (threshold 1 to 100, dead zone up to 90, sensitivity 10 to 400). A profile holds at most 256 bindings (`ZI_MAX_BINDINGS`). A new profile applies from the next latch, to devices connected now and later. `zi_profile_get` reads one back, `zi_profile_remove` removes a model's profile (its gamepads fall back to the `gamepad` profile), and `zi_profile_defaults` builds the built-in bindings.

The built-in profiles have a dead zone of 0, a threshold of 50 and a sensitivity of 100:

| Control | Gamepad | Keyboard |
| --- | --- | --- |
| Cross, circle, square, triangle | South, east, west, north buttons (by position) | Z, X, C, V |
| Directions | Directional pad | Arrow keys |
| Start, select | Start, back | Return, Backspace |
| L1, R1 | Left and right shoulder | Q, E |
| L2, R2 | Left and right trigger axes | 1, 3 |
| L3, R3 | Left and right stick press | R, F |
| Left stick | Left stick axes | W, A, S, D |
| Right stick | Right stick axes | I, J, K, L |

The gamepad layout goes by position, so the controller's cross is wherever the host gamepad's bottom face button is, whatever that button is labelled. The mouse has no default binding. It is left to the launcher and the debug panels.

### Capturing a source

A remapping screen needs to ask "press the key you want". `zi_capture_begin(profile, deadline_ns)` starts waiting for the next source of the profile's kind of device: a key press (key repeats are ignored), a mouse button or a wheel turn for the keyboard profile, a gamepad button or an axis that crosses half of its travel for a gamepad profile. The `gamepad` profile takes any gamepad, a model's profile only a gamepad of that model. Escape cancels. `zi_capture_begin_ex(profile, deadline_ns, ZI_CAPTURE_COMBINATION)` also takes combinations: a first press that is still held when a second source is pressed ends with both, the held one in `source2` and the second in `source`, and a first press let go alone is the whole binding. A wheel turn never waits. The profile id `ZI_PROFILE_ANY` takes a source from any device, for the program's own controls.

`zi_capture_poll(now_ns, out)` returns `ZI_CAPTURE_WAITING` while it waits, and then once one of `ZI_CAPTURE_DONE` (with the source in `out`), `ZI_CAPTURE_CANCELLED` or `ZI_CAPTURE_TIMED_OUT`. After that the capture is idle again. The clock is the caller's, so the module itself never reads time.

### Bindings as text

The settings file holds bindings as text, one string per profile. `zi_bindings_format` writes entries of the form `ACTION=SOURCE SOURCE`, joined by `"; "`, in the order of the action table. A control that the table does not name is written under the controller's name for it. `zi_bindings_parse` reads that form back. Action names are looked up in the current table first, then in the controller's table. Unknown actions and sources are skipped and counted, so a settings file written by a newer program still loads.

A source is written as:

| Text | Source |
| --- | --- |
| `key:NAME` | A key: `A` to `Z`, `0` to `9`, `F1` to `F12`, `Keypad0` to `Keypad9`, names such as `Return`, `Space`, `Up`, `LeftShift`, or the scancode number |
| `mouse:left`, `mouse:middle`, `mouse:right`, `mouse:x1`, `mouse:x2` | A mouse button, or `mouse:N` for another number |
| `mouse:wheelup`, `mouse:wheeldown`, `mouse:wheelleft`, `mouse:wheelright` | A wheel direction |
| `pad:BUTTON` | A gamepad button: `south`, `east`, `west`, `north`, `back`, `guide`, `start`, `leftstick`, `rightstick`, `leftshoulder`, `rightshoulder`, `dpup`, `dpdown`, `dpleft`, `dpright`, `misc1`, the paddles, `touchpad`, or a number |
| `axis:AXIS+`, `axis:AXIS-` | Half of `leftx`, `lefty`, `rightx`, `righty`, `lefttrigger` or `righttrigger`, optionally followed by `/threshold=N` and `/dead_zone=N` |

`zi_source_format` and `zi_source_parse` do the same for a single source, for the labels of the remapping screen.

A combination is written `A&B`, the held source first (`key:LeftShift&key:Z`), and the mode follows the source as `/toggle` or `/turbo` (`key:Z/toggle`).

### Settings

The module registers no settings itself. The program does, in `app/input_options.cpp`, and hands the values to the calls above whenever they change:

| Key | Default | Meaning |
| --- | --- | --- |
| `input.keyboard.pad` | `pad1` | The pad the keyboard and mouse drive: `pad1`, `pad2` or `none` |
| `input.pad1.gamepad`, `input.pad2.gamepad` | `auto` | The gamepad rule of each pad |
| `input.active_profile` | `default` | The control profile for all games |
| `input.game.GAME.profile` | empty | One game's control profile. Empty means the one for all games |
| `input.profiles.ID.name` | empty | The name the player gave the profile |
| `input.profiles.ID.turbo_frames` | 2 (1 to 60) | Logic frames of a turbo binding's press, and of its release |
| `input.profiles.ID.keyboard.bindings` | the built-in keyboard text | Bindings of the keyboard profile |
| `input.profiles.ID.gamepad.bindings` | the built-in gamepad text | Bindings of the gamepad profile |
| `input.profiles.ID.gamepad.dead_zone` | 0 (0 to 90) | Tuning of the gamepad profile |
| `input.profiles.ID.gamepad.threshold` | 50 (1 to 100) | Tuning of the gamepad profile |
| `input.profiles.ID.gamepad.sensitivity` | 100 (10 to 400) | Tuning of the gamepad profile |
| `input.profiles.ID.gamepad.invert_left_x`, `invert_left_y`, `invert_right_x`, `invert_right_y` | 0 (0 or 1) | 1 swaps the two directions of that stick axis |
| `input.profiles.ID.gamepad.swap_sticks` | 0 (0 or 1) | 1: the sources of one stick drive the other |
| `input.profiles.ID.gamepad.round_left`, `round_right` | 0 (0 or 1) | 1: a round dead zone for that stick |
| `input.program.NAME` | the control's default | The sources of a program control, shared by all profiles |

ID is the profile's id, `default` for the profile the program makes itself. A gamepad model's profile is under `input.profiles.ID.model.MODEL.` (`name`, `bindings`, `dead_zone`, `threshold`, `sensitivity` and the stick fields above), once the settings file holds them. For a model, empty bindings mean "those of the gamepad profile", `none` means no binding at all, and a tuning value of -1 means "the gamepad profile's value". The keys of an older version, `input.profile.*`, are moved into the default profile once, when the program starts; where the default profile has already been changed they are dropped. How settings are stored and applied is described in [Settings](settings.md).

### Profiles and program controls

The program loads one control profile into the module's profiles (`app/input_options.cpp`). The profile that applies to a game is the game's own choice (`input.game.GAME.profile`) when it has one, else the choice for all games (`input.active_profile`), else `default`. The player makes, copies, renames and deletes profiles in the input screen and switches the running game's profile at once. The default profile cannot be deleted or renamed, and it can be restored to the program's own layout. Only the default profile's options carry description comments in the settings file, so a profile the player makes writes only the options that differ from their defaults.

The program's own controls (`app/program_controls.cpp`) are not part of any profile: the debug panels, the settings page, the window mode, the tester tools' speed keys, the free camera, the next control profile and the fast forward. Each holds a list of sources in `input.program.NAME`, bound with the same capture, combinations and conflict questions as the pad's controls. A program control has no modes. The control's sources are tracked from the platform's events by the program, and a press that a handler uses does not reach the pad. Some controls work while the overlay has the keyboard, and the settings page's guide button yields to a game control that uses it. When a captured source already drives another control of the profile or of the program, the input screen asks whether to swap, keep both or cancel.

The fast forward is a program control, `fast_forward`, bound and shown in the Program controls tab like the others. By default it is Tab, the share button (`pad:misc1`) and the touchpad click (`pad:touchpad`): no control of the pad profile and no game uses those. Whether it holds or toggles, and its factor, are chosen in the Speed settings ([Game speed](runtime.md#game-speed)). It does not act while a debug panel or the settings page has the keyboard, and its sources never reach the logical pad, so it does not change when the player switches control profile. A key, a mouse button, a pad button or one half of a pad axis can be bound to it; a wheel turn cannot, since a wheel is a moment and not a state.

To add a program control: add one line to the table `kProgramControls` in `app/program_controls.cpp` (name, default sources, flags), add its texts `input.program.NAME` and `settings.input.program.NAME` to the language files, and give it a handler with `program_controls_on` in `install_program_controls` in `app/session.cpp`. The instructions are at the top of `app/program_controls.h`.

## Record and replay

The latch is also where recording and replay happen. While a recording runs, every latch appends the two pad states it just computed to a file. During a replay, the latch takes the states from the file instead of from the devices. Live device events still update the device picture, but they never reach the pads. The game cannot tell the difference: it polls the same latched states either way.

Automated runs depend on it. With the program's step mode, in which the clock advances by exactly one logic frame per step, a recording reproduces a play session frame for frame. The checks of the project rely on that.

`zi_record_start(path, game_id, rate_millihertz, start_state)` starts a recording and `zi_record_stop` ends it. `zi_replay_start(path)` loads a recording and starts playing it from the next latch. `zi_replay_active`, `zi_record_active`, `zi_frame_count` (frames latched since `zi_init`) and `zi_replay_frames_left` report the state. Only one recording or replay may run at a time: a second start returns `Z_ERROR_BUSY`.

`zi_anchor(id)` marks a named point reached in the current frame. Anchors are stored with the frame's record. They let a tool line up a recording with events of the game, for example to re-time input recorded elsewhere between known points.

The program plays recordings with its `--replay FILE` option. It does not write them itself: the recordings used by the project's checks are written by its development tools, which build the file directly in the format below.

### The recording file

A recording (`.zrec`) starts with an 84-byte header. All values are little-endian.

| Offset | Size | Contents |
| --- | --- | --- |
| 0 | 4 | Magic `ZRC1` |
| 4 | 4 | Format version, 1 |
| 8 | 8 | Game id, zero padded |
| 16 | 4 | The field rate the recording was made at, in millihertz |
| 20 | 64 | A text that names the start state, zero padded |

Then comes one record per latched frame:

| Offset in the record | Size | Contents |
| --- | --- | --- |
| 0 | 16 | Pad 0: buttons (2 bytes), the four stick bytes, the eight pressure bytes, `connected`, `kind` |
| 16 | 16 | Pad 1, the same layout |
| 32 | 2 | The number of anchors of this frame |
| 34 | 4 each | The anchor ids |

The field rate is in the header because a game's logic advances with the console's display fields. A recording made against a 59.94 Hz game describes 59.94 Hz frames, and played against another rate it would press buttons at the wrong moments.

### Guarding a replay

A replay that silently drifts is worse than one that refuses to start, because every result built on it is wrong. The guard is split between the module and the program.

`zi_replay_start` reads the whole file into memory and checks it before it accepts it:

| Result | When |
| --- | --- |
| `Z_ERROR_NOT_FOUND` | The file cannot be opened |
| `Z_ERROR_FORMAT` | It is shorter than a header or does not start with `ZRC1` |
| `Z_ERROR_UNSUPPORTED` | Its version is not 1 |
| `Z_ERROR_CORRUPT` | The records do not end exactly with the file: the walk over every record and its anchors finds a record cut short, which means the file was truncated or damaged |

When the file is accepted, `zi_replay_info` returns its header as a `ZiReplayInfo`: the game id, the field rate, the start state text and the number of records. The module cannot know which game is running, so it leaves that comparison to the caller.

The program makes it (`app/session.cpp`). After loading a recording it compares the header's game id with the game module it runs and the header's field rate with the rate of the game's disc. A recording of another game or made at another field rate is refused with a message that says which, and the program exits with an error before the game starts. The start state text is carried for the tools and is not compared.

A replay ends when fewer than one record's worth of bytes is left. The module then logs the frame count on the `input` channel and returns to the live devices.

## Things to know before changing it

- Every function takes the module's mutex, so any function may be called from any thread. Events are meant to be fed on the main thread and the latch to happen once per logic frame.
- `zi_init` resets the pads, the devices, the profiles (to the built-in ones), the rules (to `auto`) and the button symbols (to auto, following the devices). It keeps the action table. `zi_shutdown` also closes a recording.
- The recording format is read by tools outside the program. A change of the record layout needs a new version number, and the tools that write recordings must follow.
- Errors are `ZError` codes: `Z_ERROR_INVALID_ARGUMENT` and `Z_ERROR_RANGE` for refused profiles, `Z_ERROR_BUSY` for a second recording or replay, and the replay results above.

## How it is checked

Unit tests drive the module with synthetic platform events: the latch, sticks driven by keys and axes, focus loss, blocking, gamepads arriving and leaving with pad rules and per-model profiles, the text form of bindings, capture, a recorded sequence replayed with live input ignored, and the button symbols with each family, forced sets, the keyboard, stick noise and a replay. A separate test builds the program's input options around the module (the control profiles, the move of the older keys, the program controls and the conflict questions). Recordings are what the end-to-end checks are built on, described in [Automated checks](../guide/checks.md).
