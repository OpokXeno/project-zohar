# Options and the defect register

Project Zohar reproduces how the original behaves, including its defects. The rule for Episode II is the same as for the other games. Where a defect or a limit of the original is visible to a player, the default is the original's behaviour, and a setting may fix or raise it. Where the original's behaviour would crash or corrupt memory on a PC, the module bounds it, because the console's memory layout that made it harmless does not exist here. The register of the original's defects and limits, `games/x2/ORIGINAL_DEFECTS.txt`, lists what the module has met.

The module has one setting, which opens the original's debug text, and one registered entry, the debug trap of the original's assertions.

[← Back to the index](README.md)

## The rules

The heads of the register and of `games/x2/include/x2_options.h` state them:

- Every option defaults to the original's behaviour.
- Each optional fix is an option of its own, with a key under `game.x2.fix.` for a defect or `game.x2.limit.` for a limit. There are no presets.
- Fixes of crashes and memory corruption are not options. They are always on and listed in the register.
- The game's code reads an option at the site of the defect or limit, through `x2_option`, so a change in the settings is seen by the next read.

The setting for the developers' tools is not a fix of a defect. It follows the rule in its own way: the released game had no way into those tools, so off is the original's behaviour.

## The options

The module registers one setting, a boolean, in `games/x2/port/x2_options.c`.

| Key | Default | Applies | Effect when on |
| --- | --- | --- | --- |
| `game.x2.debug.menus` | false | at restart | Opens the original's debug text: the font's debug print, which the retail game masks off and which the developers' test programs and a few debug lines of the field write with. A session starts with it, as with the game argument `debug=1` (`debug=0` turns it off for one run). The setting is read when a session starts |

The setting carries a description in English that says what the original does and what the option changes, under the key `settings.game.x2.debug.menus`. A language file translates it (`app/lang/es.toml` holds it). The description states that the code has no debug menus of its own and that using the tools can break a play session. The tools are described in [debug tools of Episode II](debug-tools.md).

### The interface in code

The enumeration `X2Option` names the options and ends with `X2_OPTION_COUNT`. `x2_options_register(registry)` is the game module's `register_options` hook. It registers each option as a boolean of the settings registry with its description, and called with null it forgets the registry. `x2_option(option)` returns the value, 0 or 1. Without a registry it returns the option's default, and for a number outside the enumeration it returns 0. `x2_option_key(option)` gives the settings key. The registry must outlive every later call of `x2_option`. Settings themselves are described in [settings (zcfg)](../base/settings.md).

### How a value reaches an option

- **The settings file.** The program loads `settings.toml` from the configuration folder after every module has registered its options.
- **`--set KEY=VALUE`.** Sets a value for one run only, without writing it to the file. A key that does not exist, or a value the option cannot take, is logged as a warning. For example, `--set game.x2.debug.menus=true`.
- **The settings page.** Escape opens the in-game settings page. A key under `game.x2.` is listed in the Gameplay category, in a section named after the game, and a key under `game.x2.debug.` in the Advanced category, in a section of the same name.
- **The launcher.** The launcher's settings show the same group.

See [running the program](../guide/running.md) for the program's options and the settings page.

## The register

The register is a text file. Each entry has an id, a title, the line `Reported:`, the site, what the original does, what a player can observe and what the module does. The ids are letters and numbers, and the letter is the class.

| Class | What the module does |
| --- | --- |
| a | Reproduces the defect, with no option: it is harmless, not observable, or the game depends on it |
| b | Always fixes it, because on a PC it would crash or corrupt memory and nothing observable depends on it |
| c | Reproduces it by default, with an option `game.x2.fix.*` that fixes it |
| d | Keeps an original limit by default, with an option `game.x2.limit.*` that raises it |

The register holds three entries:

| Id | Class | Subject |
| --- | --- | --- |
| A1 | a | Console float results at zero divisors and overflows |
| B1 | b | The assertions of the original that fail |
| B2 | b | Script images that the script machine stops on for good |

**A1.** The console's float units have no infinity and no not-a-number: a division by zero gives the largest float with its sign, overflows clamp and conversions saturate. On a PC the plain results would give matrices and blends that are not numbers and never recover, and other collision decisions. The module computes the console's results with the functions of `engine/zgs_console_float.h`, by the rules that [math](../x1/math.md) describes for both games, and [the float checks](../guide/checks.md#the-float-checks) keep the code to them.

**B1.** The original's assertion macros print their text and run a debugger trap. Without a debugger the console's handler returns and the code goes on after the assertion. The module keeps that: `DEBUG_BREAK` in `include/debug_break.h` reports the trap and counts it, and the code goes on as on the console. Nothing is observable by itself. What follows depends on the site.

**B2.** The script machine ends in an empty endless loop where it gets an image without the script magic or a library that is not one. The module does not go on either, but the game thread yields every round, so the window stays alive and the stop is reported ([debug tools](debug-tools.md#endless-loops-of-the-original)).

## Reports at run time

A site that meets a registered defect reports it by the id of the entry. `include/x2_original_defect.h` gives two macros. `X2_ORIGINAL_DEFECT(B1, text)` reports a defect and `X2_ORIGINAL_LIMIT(D1, text)` a limit. The id is a bare word in the call, so that the register check finds it. The text says what was met, in English, for developers. The base counts every report (`zdbg_assert_count`), and each id becomes a problem of its own, `original.B1` or `limit.D1`: a note that a known defect of the original happened and that the module bounds it, which is not a fault of the module ([problems, detectors, stand-ins and the run report](../base/problems-and-reports.md)).

The line `Reported:` of an entry says whether the code has such a site (`at run time`) or not (`no run-time site`). The script `tools/ci/check_defect_register.py` checks both directions: every id the code reports has an entry, and every entry that says it is reported has a site.

## Where the code departs from the original on purpose

Some places in the code state in a comment that they do not do what the original did. They are not entries of the register, because nothing a player sees depends on them. They are listed here so that a reader who compares the code with the original finds the reason.

| Place | What the original did | What the module does |
| --- | --- | --- |
| The file layer's request queue (`src/main/xgl_cd.c`) | Room for 32 requests, with indices wrapped as if there were 128, so that the 33rd request of a burst wrote past the queue | Keeps all 128 |
| Reads past the end of a file (`src/main/xgl_cd.c`) | Read the sectors that followed on the disc | The file ends the data and the rest of the read is cleared |
| The work area (`src/main/control_entry.c`) | 1 MiB, followed by two packet buffers of 2 MiB each. A loader that wrote past its end wrote into them without harm | The work area has 4 MiB of room behind it |
| The object library's heap (`src/main/oLib.c`) | A heap of 0x01200000 bytes placed at the start of the resource area, past the end of the area | A heap that covers the resource area |
| Addresses in records | Records held 32-bit addresses of other records and buffers, saved and read back | Addresses live beside the record (`GameLinks`), the map file keeps its offsets, scripts use reference numbers ([the script machine](script-machine.md#references), [the save block](save-block.md#why-the-image-holds-no-addresses)) |
| Not-a-number and infinite values | The console's float unit has neither | Such a value in a position is a fault of the module and is reported at once by the detector `x2.values` |
| Files of the development host (`include/x2_host.h`) | Debug paths opened files on the computer the console was developed on | Every open fails, as it did on a console without a host, and the code goes on as it did then |
| The slot request of the save screen (`src/main/save_screen.c`) | Its case -3 writes the state of the record four before the slot table. The comment calls it an original bug that clears no real record | The code makes the same call. The table is allocated with the 0x280 bytes beyond its 20 records that the original added |
| Failure paths that spin | A script image or a library without the right header, and a few loader failures, loop for ever | The same: the game stops at that point |

Two rules of the script machine are the original's own and are kept. A division or a remainder by zero requests the jump of key 1 and pushes 0. An engine call with too few arguments requests the jump of key 2. The module reports both through the detector `x2.script.guard` ([the script machine](script-machine.md#messages-and-jump-slots)).

## How it is checked

The register check runs with the other repository checks ([automated checks](../guide/checks.md)). The detectors that report the departures above are tested with synthetic observations ([debug tools](debug-tools.md#detectors)).

## Where the code is

| Path | What it holds |
| --- | --- |
| `games/x2/ORIGINAL_DEFECTS.txt` | The register |
| `games/x2/include/x2_options.h`, `games/x2/port/x2_options.c` | The settings |
| `games/x2/include/x2_original_defect.h` | The report macros |
| `games/x2/include/debug_break.h` | The assertion trap |
| `tools/ci/check_defect_register.py` | The register check |
