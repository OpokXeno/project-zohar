# Episode II

The folder `games/x2` is the game module of *Xenosaga Episode II: Jenseits von Gut und Böse* for the PlayStation 2, called Episode II in these pages. It holds everything the program needs to run that game and nothing the other games need: the game logic, the code that connects that logic to the base, the disc converter that turns the user's two discs into data packs, and the English text tables of the game's units. The repository holds no game data. The user converts their own discs, and the module reads only what the converter wrote.

Episode II is one of the game modules that share the base (`base/`) and the program (`app/`). Every external name of its code carries the prefix `x2_`, so that it can be linked into the same program as the module of Episode I without a clash of names. The module reaches the program through one descriptor, `x2_game_module`, and uses the base through its public headers. The base never includes a header of the module.

[← Back to the index](../README.md)

## What the game is made of

The game came on two discs. Both discs hold the same programs and a common archive group. Disc 1 adds the first half of the story and disc 2 the second half. The programs are a main program that stays in memory and two code overlays, parts of the program that the console loaded on demand into one shared address range. Each program is a unit, built as one static library.

| Unit | Folder | What it holds |
| --- | --- | --- |
| Main | `src/main` | The system library (file layer, pad, render step, font, model library, math), the field with its places, actors and cameras, the cut scene system, the message windows, the menus and the save screen, the movie player, the effect library and the developers' test programs |
| Overlay 1 | `src/ov01` | The battle (units, commands, think data, the battle interface, effects) and the script machine |
| Overlay 2 | `src/ov02` | The logos, the title screen and the boot display |

Overlay 2 is current when the program starts. The title loads overlay 1 when a play session begins and overlay 2 again when the session returns to the title. [Start-up, the frame and code overlays](start-up-and-code-overlays.md) describes how one program keeps that rule.

The console's sound driver ran on a second processor and played the sound chip. In this module it has no unit of its own. The game code calls the same driver functions, and `port/x2_sound.c` and its neighbours answer them on the base's audio module ([sound](sound.md)).

## How it differs from Episode I

Episode I is the first game module and the model for the layout of this one.

| Subject | Episode I | Episode II |
| --- | --- | --- |
| Threads | Four game threads | One cooperative thread. The program takes its turn at every frame boundary |
| Discs | One disc, one main pack | Two discs: a common pack, and one pack for each disc |
| Scripts | Java class files in script volumes | SB images with SBL libraries, run by a small machine of its own |
| Code overlays | Five | Two |
| Sound driver | A unit of the game | The port's sound system on the base's voices |
| Saves | Slots in Episode I's own folder | Slots of Episode II's own folder, and a read-only view of Episode I's saves. The launcher imports and exports both games' console saves |

Each of these subjects has a page. The frame itself is the same in both games: a frame lasts two display fields, about 30 a second, and one field while a story movie plays.

## The folder

| Path | What it holds |
| --- | --- |
| `src/<unit>` | The game logic of each unit |
| `include` | Headers shared by the units: `common.h` and `shared.h` (the game's basic types, built on `x2_port.h`), `quadword.h` (128-bit moves as plain functions), `unaligned.h`, `debug_break.h` (the assertion trap, reported through the base), one folder of public headers for each unit (`include/main`, `include/ov01`, `include/ov02`) and the headers of the connecting code (`include/x2_*.h`) |
| `port` | The code that connects the game logic to the base: the module descriptor, the code overlays, files, text, saves, sound, movies, drawing glue, options, reports, debug content |
| `convert` | The converter's Episode II part: disc identification, the packs and the twins |
| `text` | The English text tables of the units |
| `ORIGINAL_DEFECTS.txt` | The register of the original's defects and limits |
| `PORT_STATUS.txt` | The list of the game files that the build compiles |

### How it is built

Game code is compiled with Clang only (`games/CMakeLists.txt`). The options give the game code the arithmetic the console's processor gave it: wrapping signed integers, `char` signed, no strict aliasing, local variables set to zero. Pointer and integer conversions of different sizes are errors, because the game works on a 64-bit host. The header `include/x2_port.h` is forced into every file. It includes `engine/zgs_compat.h`, which replaces what the console's runtime library gave: the shifts of the console's processor, `printf` and `puts` that write to the log, the random generator and the double precision helpers. `x2_s64` stands for the type that was `long` on the console.

The build makes one library for each unit (`zohar_x2_main`, `zohar_x2_ov01`, `zohar_x2_ov02`) and one for the port code (`zohar_x2_port`). The files of an overlay put their writable data into two sections of their own, so that a load can reset it. The program links the libraries whole (`app/CMakeLists.txt`). The converter is a separate library, `zohar_x2_convert`, which `zconv` and the launcher use. The program knows the module through a list in `app/main.cpp` that holds `&x2_game_module`.

## Where each subject is

| Page | Subject |
| --- | --- |
| [Start-up, the frame and code overlays](start-up-and-code-overlays.md) | The descriptor, the session entry, the one thread, the frame, game memory, overlays in one program |
| [Files and resources](files-and-resources.md) | Two discs and their packs, the file layer, the resource script and the file set of a place |
| [Disc conversion](conversion.md) | Identifying the discs, the three packs, the render pack and its twins, the texture windows |
| [Releases](releases.md) | The North American and Japanese releases the game plays |
| [Text](text.md) | The text tables, the cells and the language folders |
| [Data tables](tables.md) | The battle data file, the treasure boxes, the map object keys and the field enemies' behaviour as CSV tables of mods, field by field |
| [The script machine](script-machine.md) | SB images, SBL libraries, threads, engine calls and references |
| [Field](field.md) | The field loop, places, actors, map objects, cut scenes and cameras |
| [Battle](battle.md) | Overlay 1: the step chain, units, commands, think data and the battle interface |
| [Menus](menus.md) | The pause menu, the choice menus, the message windows and the screens of the main program |
| [Movies](movies.md) | Story movies with their sound and the event movies of cut scenes |
| [Sound](sound.md) | Sample banks, MIDI songs, ADX streams and the voice bank |
| [Saves](saves.md) | The memory card module on save stores, and the check for Episode I's saves |
| [The save block](save-block.md) | The layout and the checksum of the saved image |
| [Button symbols](button-symbols.md) | The console's or the Xbox buttons in the font, the pictures and the words of the texts |
| [Options and the defect register](options-and-defects.md) | The setting, the register, and where the module departs from the original's arithmetic |
| [Automated runs of Episode II](automated-runs.md) | Game arguments, the report's section, ending a run |
| [Debug tools of Episode II](debug-tools.md) | The module's panels, actions, world layers, free camera, picking, script debugger and detectors |

## How the module plugs into the base

The descriptor `x2_game_module` is a `ZGameModule` ([the game module interface](../base/game-module.md)): the id `x2`, the label, the two discs it expects, the name of its main pack, the session entry `run`, the registration of its settings, the help text of its game arguments, the table of its controls (the pad's sixteen buttons and two sticks), and hooks for the statistics line, the debug content and the one-line descriptions of where the play is. A session runs in a process of its own. The program reserves the game memory, mounts the packs, creates the window and the render context and passes all of it in a `ZGameRunArgs`. From then on the game logic sees the base only through the code in `port/` and through a few base headers that the game logic includes directly (logging, memory scopes, the runtime's threads).

## How it is checked

The build is the first check: the error options stop any file that would mix pointer and integer sizes. The repository's checks also scan the source for names of the console's development kit, check that game code includes only the base's public headers and its own, and check the defect register against the sites that report its entries. See [automated checks](../guide/checks.md).
