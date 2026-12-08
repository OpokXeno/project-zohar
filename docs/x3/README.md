# Episode III

The folder `games/x3` is the game module of *Xenosaga Episode III: Also sprach Zarathustra* for the PlayStation 2, called Episode III in these pages. It holds everything the program needs to run that game and nothing the other games need: the game logic, the code that connects that logic to the base, the disc converter that turns the user's two discs into data packs, and the English text tables of the game's units. The repository holds no game data. The user converts their own discs, and the module reads only what the converter wrote.

Episode III is one of the game modules that share the base (`base/`) and the program (`app/`). Every external name of its code carries the prefix `x3_`, so that it can be linked into the same program as the modules of Episode I and Episode II without a clash of names. The module reaches the program through one descriptor, `x3_game_module`, and uses the base through its public headers. The base never includes a header of the module.

[← Back to the index](../README.md)

## What the game is made of

The game came on two discs (`SLUS_213.89` / `SLUS_214.17` in North America, `SLPS_256.40` / `SLPS_256.41` in Japan). Both discs hold the same programs and a common archive group. Disc 1 adds the first half of the story and disc 2 the second half. The programs are a main program that stays in memory and three code overlays, parts of the program that the console loaded on demand into one shared address range. Each program is a unit, built as one static library.

| Unit | Folder | What it holds |
| --- | --- | --- |
| Main | `src/main` | The system library (file layer, pad, render step, font, model library, math), the field with its places, map units, actors and cameras, the script machine, the cut-scene system, the message windows, the menus, shops, Database and save screen, the movie player, the effect library, the field debug menu and the developers' test programs |
| Overlay 1 | `src/ov01` | The boot display, the logos and the title screen |
| Overlay 2 | `src/ov02` | Character battles and E.S. battles (units, commands, think data, battle interface, battle scripts, growth and spoils) |
| Overlay 4 | `src/ov04` | The puzzle minigame (Hakox: board play, scripts, actors, menus, HUD, passwords and records) |

Overlay 1 is current when the program starts. The title loads overlay 2 when a play session or Data mode begins, overlay 4 runs for the puzzle minigame, and overlay 1 returns when the session goes back to the title. [Start-up, the frame and code overlays](start-up-and-code-overlays.md) describes how one program keeps that rule.

The console's sound driver ran on a second processor and played the sound chip. In this module it has no unit of its own. The game code calls the same driver functions, and `port/x3_sound.c` and its neighbours answer them on the base's audio module ([sound](sound.md)).

## How it differs from Episode I and Episode II

| Subject | Episode I | Episode II | Episode III |
| --- | --- | --- | --- |
| Threads | Four game threads | One cooperative thread. The program takes its turn at every frame boundary | One cooperative thread. The program takes its turn at every frame boundary |
| Discs | One disc, one main pack | Two discs: a common pack and one pack per disc | Two discs: a common pack and one pack per disc, plus a render pack per disc |
| Scripts | Java class files in script volumes | Halfword-addressed SB images with SBL libraries | Byte-addressed SB images with big-endian operands, 99 opcodes and SBL libraries, in the main unit |
| Code overlays | Five | Two (battle and script machine, logos and title) | Three (overlay 1 logos and title, overlay 2 character and E.S. battles, overlay 4 the puzzle minigame) |
| Sound driver | A unit of the game | The port's sound system on the base's voices | The port's sound system on the base's 48 voices |
| Saves | Slots in Episode I's own folder | Episode II's folder and a read-only view of Episode I's saves | Episode III's folder and a read-only view of Episode II's saves for the clear-data bonus. The launcher imports and exports console saves |

Each of these subjects has a page. The frame itself is the same across the trilogy: a logic frame lasts two display fields, about 30 a second, and one field while a story movie plays.

## The folder

| Path | What it holds |
| --- | --- |
| `src/<unit>` | The game logic of each unit (`main`, `ov01`, `ov02`, `ov04`) |
| `include` | Headers shared by the units (`common.h`, `shared.h`, `quadword.h`, `vu0_macro.h`, `gs.h`, `debug_break.h`, `game_assert.h`), one folder of public headers for each unit (`include/main`, `include/ov01`, `include/ov02`, `include/ov04`), and the headers of the connecting code (`include/x3_*.h`) |
| `port` | The code that connects the game logic to the base: the module descriptor, the code overlays, files, text, saves, automatic saves, sound, movies, drawing glue, options, reports, battle and probe tools, and debug content |
| `convert` | The converter's Episode III part: disc identification, packs, model, font and effect twins, texture windows, text and data tables, glyph patches, and modding |
| `text` | The English text tables of the units |
| `ORIGINAL_DEFECTS.txt` | The register of the original's defects and limits |
| `PORT_STATUS.txt` | The list of the game files that the build compiles |

### How it is built

Game code is compiled with Clang only (`games/CMakeLists.txt`). The options give the game code the arithmetic the console's processor gave it: wrapping signed integers, `char` signed, no strict aliasing, local variables set to zero, and strict per-operation floating point. Pointer and integer conversions of different sizes are errors, because the game works on a 64-bit host. The header `include/x3_port.h` is forced into every file. It includes `engine/zgs_compat.h`, which replaces what the console's runtime library gave: the shifts of the console's processor, `printf` and `puts` that write to the log, the random generator, and the double-precision helpers. `x3_s64` and `x3_u64` stand for the 64-bit `long` types of the console.

The build makes one library for each unit (`zohar_x3_main`, `zohar_x3_ov01`, `zohar_x3_ov02`, `zohar_x3_ov04`) and one for the port code (`zohar_x3_port`). The files of an overlay put their writable data into two sections of their own, so that a load can reset it. The program links the unit libraries whole (`app/CMakeLists.txt`). The converter is a separate library, `zohar_x3_convert`, which `zconv` and the launcher use. The program knows the module through the list in `app/main.cpp` that holds `&x3_game_module`.

## Where each subject is

| Page | Subject |
| --- | --- |
| [Start-up, the frame and code overlays](start-up-and-code-overlays.md) | The descriptor, the session entry, the one thread, the frame, game memory, overlays in one program |
| [Files and resources](files-and-resources.md) | Two discs and their packs, the file layer, the resource list and the file set of a place |
| [Disc conversion](conversion.md) | Identifying the discs, the packs, the render packs and their twins, the texture windows |
| [Releases](releases.md) | The North American and Japanese releases the game plays |
| [Text](text.md) | The text tables of mods: the scripts, the menus, the Database, the narrations, the captions and the puzzle game, the characters and the limits |
| [Data tables](tables.md) | The battle data file and the shops as CSV tables of mods, field by field, and the glyph patches of the font |
| [The script machine](script-machine.md) | SB images, SBL libraries, bytecode, threads, engine calls and references |
| [Field](field.md) | The field loop, places, map units, actors, cut scenes and cameras |
| [Battle](battle.md) | Overlay 2: character battles and E.S. battles, units, commands, think data and the battle interface |
| [Menus](menus.md) | The main menu, shops, Database, message windows, Data mode and the puzzle minigame |
| [Movies](movies.md) | Story movies with their sound and the event movies of cut scenes |
| [Sound](sound.md) | Sample banks, sequences, ADX streams and the 48-voice bank |
| [Saves](saves.md) | The memory card module on save stores, automatic saves, and the check for Episode II's saves |
| [The save block](save-block.md) | The layout and the checksum of the saved image |
| [Button symbols](button-symbols.md) | The console's or the Xbox buttons in the menu atlas, the font and the words of the texts |
| [Options and the defect register](options-and-defects.md) | The settings, the register, and where the module departs from the original's arithmetic |
| [Automated runs of Episode III](automated-runs.md) | Game arguments, probes, the report's section, the battle report, ending a run |
| [Debug tools of Episode III](debug-tools.md) | The original debug menu and test programs, panels, actions, world layers, free camera, picking, script debugger and detectors |

## How the module plugs into the base

The descriptor `x3_game_module` is a `ZGameModule` ([the game module interface](../base/game-module.md)): the id `x3`, the label `Episode III`, the two discs it expects, the name of its main pack (`main.zpk`), the session entry `run`, the registration of its settings (`x3_options_register`), the help text of its game arguments, the table of its controls (the pad's sixteen buttons and two sticks), and hooks for the statistics line, the debug content, the one-line descriptions of where the play is, battle detection, automatic saves, modding (`x3_game_modding`), save transfer (`x3_save_transfer`), and picture reflections (`ZGAME_PICTURE_REFLECTIONS`). A session runs in a process of its own. The program reserves the game memory, mounts the packs, creates the window and the render context, and passes all of it in a `ZGameRunArgs`. From then on the game logic sees the base only through the code in `port/` and through a few base headers that the game logic includes directly.

## How it is checked

The build is the first check: the error options stop any file that would mix pointer and integer sizes. The repository's checks also scan the source for names of the console's development kit, check that game code includes only the base's public headers and its own, check the defect register against the sites that report its entries, and run the Episode III unit tests (`tests/test_x3_*.c` and `tests/test_x3_*.cpp`). See [automated checks](../guide/checks.md).
