# Debug panels (zdbg)

The debug panels are the windows that F1 shows over the game picture: inspectors of memory, the scene, the log, problems and the game's own records, a console that runs debug actions, and tools that change the game for testing. The code calls them the overlay (`zdbg_overlay`, `--overlay`). They are drawn with the immediate-mode interface library Dear ImGui into a list of triangles that the device layer draws over the presented picture, never into the game picture, so captures of the game picture and the run's picture hash do not see them.

The panels are only the visible part. Behind them is the **debug content registry**: one registry per process where the program and the game declare panels, actions, watch values and detectors. The same action can be run from a panel's button, typed in the console, or given on the command line, and the same detectors run whether a window exists or not. A game declares its content through its module descriptor, and the base never needs to know what the game's panels are. This page explains the mechanism for someone who writes a panel or an action. The tour of the tools for someone who uses them is [Debug tools](../guide/debug-tools.md), and Episode I's own content is in [Debug tools of Episode I](../x1/debug-tools.md).

[← Back to the index](README.md)

## Where things are

The debug infrastructure lives in `base/infra/dbg/`, with its public headers in `base/include/zohar/`. The program's own content and the wiring into a session are in `app/`.

| Header | What it declares | Implementation |
| --- | --- | --- |
| `zdbg.h` | The overlay object, the units and states of values, the drawing calls for panels written in C | `zdbg_overlay.cpp`, `zdbg_ui.cpp` |
| `zdbg_content.h` | The registry: panels, layouts, actions, watch values, detectors, the tester tools switch | `zdbg_registry.cpp`, `zdbg_console.cpp` |
| `zdbg_problems.h`, `zdbg_detectors.h`, `zdbg_stand_in.h`, `zreport.h` | Problems, detectors, stand-ins and the run report, see [Problems, detectors, stand-ins and the run report](problems-and-reports.md) | `zdbg_problems.cpp`, `zdbg_log_panel.cpp`, `zdbg_detectors.cpp`, `zdbg_stand_in.cpp`, `zreport.cpp` |
| `zdbg_world.h`, `zdbg_freecam.h`, `zdbg_pick.h`, `zdbg_render_views.h` | Tools that work on the game's world and picture, see [World drawing, free camera, picking and render views](debug-world-tools.md) | `zdbg_world.cpp`, `zdbg_freecam.cpp`, `zdbg_pick.cpp`, `zdbg_render_views.cpp` |
| `zscript_inspect.h` | Script panels drawn from a game's table, see [Script bytecode and script inspection](bytecode.md) | `zdbg_script_panels.cpp` |

`app/debug_wiring.cpp` creates the overlay object for a session, registers the program's content (the Scene, Performance and Speed panels, the speed actions, `base.note`, and the free camera, pick tool and render views), reads the tester tools setting, calls the game's `register_debug`, and sets up the layout file. The assertion calls (`ZDBG_ASSERT` and its kin) are declared in `zlog.h` and described in [Logging](logging.md).

## The overlay object

`zdbg_overlay_create(window, gpu)` makes the overlay object (`ZdbgOverlay`) for a window and a device of the [device layer](render-device.md). It owns one context of the interface library, whose platform side reads the window's native events, and it creates, updates and destroys the textures of the interface (the font atlas) on the device as the library asks. It registers the strings of its own words and the built-in panels.

Each round of the game's threads, the program's main turn hands the overlay object its events and builds it:

```mermaid
flowchart LR
    E[Platform event] --> F1[Free camera, before]
    F1 --> O[zdbg_overlay_event]
    O -->|not used| F2[Free camera, after]
    F2 -->|not used| I[Game input zi]
    B[zdbg_overlay_build] --> L[ZrGpuUiList]
    L --> C[zr_context_set_overlay]
```

`zdbg_overlay_event` gives the native event to the interface library and returns true when the overlay object used it, in which case the game must not see it. `zdbg_overlay_build` draws a frame of the interface and converts the library's draw data into a `ZrGpuUiList` (vertices in drawable pixels, 32-bit indices, commands with a texture, an index range and a clip rectangle). The list stays valid until the next build. The program hands it to the render context, which copies it and draws it over every picture presented after it. Because building creates and writes textures on the device and some panels read the device's counters, the program waits for the render thread to be idle before it builds a frame that draws something (`zdbg_overlay_drawn`). The game's threads wait for the main turn anyway, so no frame is submitted meanwhile.

### Who gets the keyboard

The debug panels are worked with the mouse. Their keyboard and gamepad navigation is off, so a person can keep playing with the panels open. The overlay object takes the keyboard and the gamepad (`zdbg_overlay_takes_input`) only while its page is open, while a single panel fills the window, or while a text field of a panel is being typed into. The mouse goes to a panel when it is over one. Key releases always reach the game's input too, so no key the game saw pressed stays pressed.

### Other uses of the overlay object

The overlay object hosts more than the debug panels:

- A **page** (`zdbg_overlay_set_page`), one window at the centre opened and closed apart from the panels: the note of a bug report. The settings page is not part of the overlay object: the program draws it with RmlUi (`app/game_menu.h`), and gives the menu bar of the panels an entry that opens it (`zdbg_overlay_set_settings`).
- A **single panel** (`zdbg_overlay_set_single_panel`) that fills the window without a menu bar.
- A **status line** (`zdbg_overlay_set_status`) at the top right, shown even while the panels are hidden, for a sign that the program runs in an unusual way, such as "Paused".
- The **notice and mark** of the problems hub, drawn over the picture also while the panels are hidden (`zdbg_overlay_set_marks`, see [Problems, detectors, stand-ins and the run report](problems-and-reports.md)).
- The **world layers**, drawn under the panels and over the picture, fitted to the picture's rectangle (`zdbg_overlay_set_picture_rect`).

`zdbg_overlay_set_font` selects a TrueType or OpenType file and a size for the interface. The built-in font has the Latin letters of ISO 8859-1 only, so a language in another script needs a font file. The settings `ui.font` and `ui.font_size` reach it.

## The registry

Every entry has an **id**: a stable word with dots. The program's entries start with `base.` or with the name of a tool (`speed.`, `freecam.`, `pick.`, `world.`, `render.`), and a game's entries start with its module id (`x1.party`, `x1.teleport`). The id is what the command line, the console, the layout file and `--overlay-panels` use. Adding an entry whose id exists replaces it in its place. Every text and table given to the registry is copied, so descriptors may live on the stack.

Every entry also has an **audience**. A tester entry (`ZDBG_FOR_TESTER`) gives its texts as keys of the [interface strings](strings.md), which are translated. A developer entry (`ZDBG_FOR_DEVELOPER`) gives plain English, and the menu marks it with a "dev" tag. Internally both pass through `zstr_get`, which returns a text unchanged when it is not a key, so a panel can be moved from one audience to the other by changing its texts.

Two rules hold for all content:

- **Reading never changes the game.** A panel that only reads, a watch value and a detector must leave a run identical whether they are shown or not. Automated runs depend on this: the picture hash and the memory hash of a run must not change because a person opened a panel.
- **Changing the game is an action.** Everything that changes the game's state is an action flagged `ZDBG_CHANGES_GAME`, run through the game's own functions at a safe point. A panel that offers such changes carries the same flag. Both are reachable from the overlay object only while the tester tools are on.

### Panels

A `ZdbgPanelDesc` gives the id, the title (a string key or plain English), a menu group, the audience, an optional help text shown by a (?) mark at the top, the draw function and its user pointer, an optional `unavailable` function, and the flags. `zdbg_add_panel` adds it and `zdbg_remove_panel` removes it. `zdbg_register_panel` is a shorthand for a developer panel of the group "other" whose id is its name.

The `unavailable` function returns null when the panel can be used now, or one sentence that says why not ("only in a field place"), which the panel then shows in place of its contents. The draw function builds the contents with the calls of `zdbg.h`, every frame the panel is open.

The menu bar lists the panels by group, in this order: test, problems, game state, sound, graphics, scripts, program, then any other group word. Panels that change the game are left out of the menus while the tester tools are off. The Performance panel is open until a layout file says otherwise.

The panels the base and the program register:

| Id | Group | Registered by | What it shows |
| --- | --- | --- | --- |
| `base.memory` | program | the overlay object | The game's memory by scope, and the limits of the original that the game watches |
| `base.console` | program | the overlay object | Debug actions typed as text, their results, the history |
| `base.watch` | problems | the overlay object | Watch values by group, with bars against their limits |
| `base.problems` | problems | the overlay object | The problems hub |
| `base.log` | problems | the overlay object | The last 5000 lines of the log, with filters by level, channel and text, and the level of each channel |
| `base.world` | graphics | the overlay object | The world layers and their switches |
| `base.detectors` | problems | the program's detectors | Each detector, its switch and how often it fired |
| `base.scene` | graphics | the program | The scene renderer's inspector |
| `base.performance` | graphics | the program | Frame times, pacing and the work of the frame |
| `base.speed` | test | the program | The game's speed, pause and step |
| `base.freecam` | graphics | the program | The free camera |
| `base.render_views` | graphics | the program | The debug views of the picture |
| `base.pick` | graphics | the program | The pick tool's result |

A **layout** is a named set of panels that the Layout menu (or the action `base.layout`) opens together, closing the others. `zdbg_add_layout(id, title_key, panel_ids)` adds one, and adding to an existing layout id appends the panel ids, so a game adds its panels to the program's layouts "tester" and "performance" or makes its own. Panels not registered are skipped when the layout opens.

`zdbg_overlay_open_panels` opens the panels whose id or English title contains one of a comma-separated list of words and closes the others, tiled side by side so that a picture of the window shows all of them. Panels registered later are matched too. `--overlay-panels` uses it.

### Actions

An action is a request with typed parameters, run by the game at a safe point. A `ZdbgActionDesc` gives:

| Field | Meaning |
| --- | --- |
| `id` | `x1.teleport`, `speed.pause`, `base.note` |
| `label_key`, `help_key` | One line for lists and menus, one or two sentences for the console's help. Keys for a tester action, plain English for a developer action |
| `audience` | Tester or developer |
| `params`, `param_count` | The parameters, in order |
| `safe_point` | `ZDBG_AT_ANY_FRAME` or `ZDBG_AT_GAME_GATE` |
| `unavailable` | Null for always, else a function that returns why the action cannot run now. Checked at the safe point, before `run` |
| `run` | Does the work and writes one sentence into `result`: what was done, or why not. Returns `Z_OK` or an error |
| `flags` | `ZDBG_CHANGES_GAME`, and `ZDBG_ACTION_CONFIRM` for a button that asks first |

A parameter (`ZdbgParam`) has a name and a kind: a whole number (decimal or `0x` hexadecimal, checked against a range when one is given), a switch (`1`, `0`, `true`, `false`, `on`, `off`, `yes`, `no`), a choice from a list, or free text. A choice parameter has a function that writes its list of `ZdbgChoice` entries: the value given to the code, the name typed on the command line (`cf0210`, `medical_kit`), and the label a panel shows. The list may depend on the game's state, and it is asked for when a panel or the console shows it and again when the request runs. Every parameter has a default used when the request leaves it out.

A request is a line of text:

```text
[@N | @ready] ACTION-ID [name=value | value]...
```

Parameters go by name or by position in their order, and text with spaces goes in double quotes. `@N` holds the request until logic frame N, and `@ready` waits until the action is available instead of failing. `zdbg_action_submit` checks the id, the parameter names and the numbers at once and returns one sentence for an error. Choice names are looked up only when the request runs, because the list may change meanwhile. A valid request is queued.

The queue is run at **safe points** by `zdbg_actions_run_pending`, on the thread that runs the game. A request runs at the first safe point of its action's kind whose frame has come and where the action is available, in the order the requests were given. `ZDBG_AT_ANY_FRAME` actions touch no game record and run once per frame, from the game module's frame and from the program while the game is paused. `ZDBG_AT_GAME_GATE` actions change the game's records, and run only where the game allows that (for Episode I, a field place with the player in control): the game calls `zdbg_actions_run_pending(ZDBG_AT_GAME_GATE)` there, and such a request waits until the game reaches it. A game module must call both points for its actions to run.

Each request that ran or failed leaves a **record** (`ZdbgActionRecord`: the line, the result sentence, the status, the logic frame, the flags). The last 256 are kept for the console, the problem report and the run report, and each result is written to the log channel `debug.action`. `zdbg_session_changes` counts the actions that change the game and succeeded: a session with any is "modified by debug actions", which the Problems panel, the problem report and the run report say, so that a problem found after such a change is read with that in mind.

The command line queues requests with `--debug-action LINE`, which may be given several times. A line that is not valid ends the run with an error. Requests from the command line (`ZDBG_FROM_COMMAND_LINE`) pass whatever the tester tools setting says, so an automated run can travel or set flags. Requests from the overlay object's panels and console (`ZDBG_FROM_OVERLAY`) of an action that changes the game are refused while the tester tools are off. `zdbg_action_request` is the call a panel's button uses: it submits from the overlay object and writes a refusal to the log.

The overlay object registers `base.panel` (open or close a panel by id), `base.overlay` (show or hide the panels) and `base.layout` (open a layout). The program registers `base.note`, which writes a text to the log at the current logic frame to mark a moment of a run, and the actions of its tools, described in their pages.

### The console

The Console panel (`base.console`, in `zdbg_console.cpp`) takes the same lines as `--debug-action`. Tab completes command names, action ids, parameter names and the names of a choice, and the arrow keys recall earlier lines. Besides action requests it has its own commands: `help [ACTION]` (the syntax, or an action's parameters, choices and safe point), `list [WORD]` (the actions, marking those that need the tester tools or are not available now), `pending` and `cancel` (the queue), `watch [ID]` (watch values), `log LEVEL CHANNEL` (the level of a log channel) and `clear`. The results of requests that ran, from anywhere, appear as they come.

### Watch values

A watch value is a figure the program or the game keeps an eye on: a `ZdbgWatchDesc` with an id, a label, a group, a unit, warning and error thresholds, an optional limit (shown as "12 of 64" with a bar), a `get` function that reads the value cheaply on the main thread, and an optional `text` function that gives a sentence in place of the number. `zdbg_watch_read` reads one now and keeps the highest value seen. A game uses watch values for the fixed-size tables and areas of the original: a red bar means the console would have run out of room there. The Memory panel shows the watch values that have a limit, and the Watch panel shows all of them.

## Writing a panel

A panel's draw function is called inside a frame of the interface library and uses the calls of `zdbg.h`, which are thin C wrappers of the library so that panels can be written in C. A label may end in `##id` to tell equal labels apart: the part after the marks is not shown. The calls come in groups:

- **Basic items**: text and coloured text, separators, buttons, checkboxes, number and text fields, selectable lines, a progress bar, a line plot, id scopes, folding headers, tables with headers and striped rows, scrolling boxes, and a call that keeps a box at its end while new lines come (for a log).
- **Calls for panels that other people read**: wrapped text, a tooltip for the last item, a (?) help mark, text in the colour of a state, a plot with a budget line (the time a frame may take), a small coloured badge for a verdict, a two-column value row, a meter ("12 of 64" with a bar), a choice list with a filter field when it is long, a disabled block with the reason as its tooltip, and a button that asks Yes or No before it acts. Their text arguments are looked up as string keys first (`zstr_get`), so a tester panel passes keys and gets the reader's language.
- **Value editors**: a slider, a colour swatch with a picker (values above 1 are kept, a light may be brighter than white), and a call that puts text on the clipboard.

Values share a vocabulary with watch values and the console. A `ZdbgUnit` says what a number is (milliseconds, bytes, percent, logic frames, seconds, a rate, a count), and `zdbg_format_value` writes it as panels show it ("4.20 ms", "27.9 MiB", "12 frames"). A `ZdbgState` says what a value means for the reader: plain, good (green), warning (yellow), error (red) or inactive (grey). The colour is never the only signal: the text says it too.

### Translation

The overlay object's own words (menus, group names, the titles of tester layouts, the Watch panel) are interface strings, and so are the titles, help texts and contents of every tester panel and the labels of tester actions and detectors. They follow the interface language like the rest of the program (see [Interface strings](strings.md)). A panel window is known to the interface library by its id, not by its title, so its place stays when the language changes. Developer panels, developer actions and the details of problems stay in English. Episode I can show its own debug texts in English through a game option, described in [Debug tools of Episode I](../x1/debug-tools.md).

## The layout file

The overlay object can keep the places and sizes of the panels, and which of them are open, in a text file. `zdbg_overlay_set_layout_file` reads it, and the overlay object writes it again a few seconds after the layout changes (a panel moved, resized, opened or closed) and once more when the session ends (`zdbg_overlay_save_layout`). The file is the interface library's own settings format with one more section, `[ZoharPanels][Open]`, that lists `open=ID` per open panel. It is written beside its name and renamed into place, so a crash leaves one whole file, and a write that fails is reported once and not tried again until the layout changes. A file that cannot be read gives the default layout.

The program keeps the file as `debug_layout.ini` in the settings folder for a session with a visible window. A hidden run, and a run that names its panels with `--overlay-panels`, start from the same layout every time and do not write one. `--debug-layout FILE` names a file explicitly, also for a hidden run. The Layout menu's last entries close every panel and put the open panels back in their first places.

## The tester tools

The setting `debug.tester_tools` (off by default, applied at once) decides whether the overlay object shows and accepts what changes the game: travel to another place, start a battle, change the party, the items, the money or the story flags, and the game's speed. These tools exist for testers and can break a play session, so a player who opens the panels sees only the panels that read. The program reads the setting every turn and passes it to `zdbg_set_game_changes_allowed`. With it off, panels flagged `ZDBG_CHANGES_GAME` disappear from the menus and the overlay object's requests for such actions are refused with the reason. The command line is not affected.

The free camera, the pick tool, the world layers and the render views change only what is drawn, never the game's records, so they are there without the tester tools.

## Speed control

The Speed panel (`base.speed`) and its actions pause the game, run it one logic frame at a time, slow it down or speed it up. The panel shows the clock's real speed, whichever layer set it ([Threads, clock and float mode](runtime.md#game-speed)), with a line that says who. They work through the program's frame clock alone (`zrt_clock_set_paused`, `zrt_clock_step`, `zrt_clock_set_speed`, see [Threads, clock and float mode](runtime.md)): the game does not know its speed changed. They change the game's timing, so they need the tester tools.

| Action | Parameters | Effect |
| --- | --- | --- |
| `speed.pause` | `seconds` (0 for no end) | Pauses at the current logic frame, optionally for a time |
| `speed.resume` | | Goes on at the chosen speed |
| `speed.step` | `frames` (1 to 3600) | Runs that many logic frames, then waits |
| `speed.set` | `speed`: `quarter`, `half`, `normal`, `double`, `quadruple` | Sets the speed |
| `speed.normal` | | Normal speed, not paused |
| `speed.fast_forward` | `state`: `on`, `off`, `toggle` | Acts as the player's fast-forward control. It is off in a deterministic run |

With the tester tools on, F5 pauses or resumes, F6 steps one frame, F7 and F8 choose the next slower or faster speed. These keys, like the one that opens the overlay object, the settings page and the free camera, come from the program's controls table (`app/program_controls.cpp`), not from fixed keys, so the player can rebind them ([Input](input.md#profiles-and-program-controls)). In the step mode of automated runs nothing waits, so the speed actions are not available there.

While the game is paused, the program holds the game's threads at its own turn, about sixty times a second takes events, runs the requests that touch no game record (so a resume or a step can come), and shows the last picture again with the overlay object (`zr_context_present_last`), which stays usable. The sound outputs are paused with the game, so nothing plays and the sound's time does not advance. At the other speeds the sound keeps its own pace, as the console's sound processor kept its own clock: the music keeps its tempo and pitch, and the effects come when the game asks for them. Faster than normal, the game makes more pictures than the display shows, so pictures that come within three quarters of a field of the last one shown are drawn but not shown, and the game does not wait for the display. A status line at the top right says "Paused" or the speed. When the tester tools are switched off, the game goes back to its normal speed.

## Threads

All overlay calls and all registry calls that do not say otherwise are for the main thread. Submitting requests, counting pending requests and reading records may be done from any thread. Running requests happens on the thread that runs the game. Each overlay object has its own interface context and makes it current in its own calls.

## How it is checked

Tests drive the registry without a window: they register panels, actions, layouts and watch values, submit valid and invalid requests from both sources, run safe points and check the records, the refusals and the tester tools switch. The C drawing calls are exercised in a context of the interface library without a window. Details are in [Automated checks](../guide/checks.md).
