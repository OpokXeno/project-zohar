# Episode I

The folder `games/x1` is the game module of *Xenosaga Episode I: Der Wille zur Macht*, called Episode I in these pages: everything the program needs to run that game and nothing the other games need. It holds the game logic, the code that connects that logic to the base, the disc converter that turns the user's disc into data packs, and the English text tables of the game's units. The repository holds no game data. The user converts their own disc, and the module reads only what the converter wrote.

Episode I is one of the three game modules that share the base (`base/`) and the program (`app/`). Every external name of its code carries the prefix `x1_`, so that the modules of Episode II and III can be linked into the same program without a clash of names. The module reaches the program through one descriptor, `x1_game_module`, and uses the base through its public headers. The base never includes a header of the module.

[← Back to the index](../README.md)

## What the game is made of

On the console the game was not one program but several. A main program stayed in memory the whole time. Five code overlays, parts of the program that the console loaded on demand into one shared address range, held the modes that did not have to be resident together. A sound driver ran on the console's second processor and drove the sound chip. The module keeps that division. Each of these programs is a unit, built as one static library.

| Unit | Folder | What it holds |
| --- | --- | --- |
| Main | `src/main` | The system library (threads, files, pad, render step, font, model library, math), the field and its maps, actors and cameras, the script machine, the effect library, the menus, saves, movies, and the developers' test programs |
| Overlay 1 | `src/ov01` | The battle: the battle loop, units, commands, the battle interface, the stage and the battle's sounds |
| Overlay 2 | `src/ov02` | The logos, the title screen and the terminal screens (mail, database, simulations, plug-ins) |
| Overlay 10 | `src/ov10` | The card game |
| Overlay 11 | `src/ov11` | The casino minigame |
| Overlay 12 | `src/ov12` | The shooting game, a battle of piloted robots with its own file system, heaps and pictures |
| Sound driver | `src/audio/ssd` | The sequencer, voices, sound memory and streams. In the module it runs inside the program on the base's audio module, see [sound](sound.md) |

On the console only one overlay was in memory at a time, and loading one reset its data. The module links all five into the program and keeps the rule that one is current. [Start-up, the frame and code overlays](start-up-and-code-overlays.md) explains how that works.

## The folder

| Path | What it holds |
| --- | --- |
| `src/<unit>` | The game logic of each unit, with the unit's private headers beside its C files |
| `include` | Headers shared by the units: `common.h` and `shared.h` (the game's basic types, both built on `x1_port.h`), `quadword.h` (128-bit moves as plain functions on two 64-bit halves), `debug_break.h` (the game's assertion trap, reported through the base), `umbrella/public.h`, one folder of public headers per unit (`include/main`, `include/ov01` and so on, `include/ssd`), and the headers of the connecting code (`include/x1_*.h`) |
| `port` | The code that connects the game logic to the base: the module descriptor, code overlays, file and resource glue, the vector library, drawing glue, options, reports, debug content. Grouped below |
| `convert` | The disc converter in C++, used by `zconv`, `zmodel` and the program's launcher. See [disc conversion](conversion.md) |
| `text` | The text tables of the units (`main.en.txt`, `ov01.en.txt` to `ov12.en.txt`, `ssd.en.txt`). The build packs them into the project data pack `x1.project.zpk` beside the program. See [text](text.md) |
| `PORT_STATUS.txt` | The list of the game source files the build compiles |
| `ORIGINAL_DEFECTS.txt` | The defect register: every defect and limit of the original that the module meets, with what it does about each. See [options and the defect register](options-and-defects.md) |

`PORT_STATUS.txt` binds the repository rules to every file it lists. A listed file builds for the host and carries no trace of the console's hardware or of its maker's development kit. Being listed says nothing about whether the file behaves as the original; the checks cover that. The build reads only the lines that name a C file under `src/` and configures itself again when the list changes.

The text of the game, its menus, item names and messages, is not in the C files. The C files hold text cells that the table of their unit fills when the program starts and again when an overlay is loaded. That is why `text/` is part of the module and why the overlays take the snapshot of their data only after the text is mounted.

## How the module is built

`games/CMakeLists.txt` defines the module's libraries.

| Library | Content | Compiler |
| --- | --- | --- |
| `zohar_x1_convert` | The converter, `convert/*.cpp` | Any |
| `zohar_x1_saves` | `port/x1_save_card.c`: import and export of the console's memory card saves, used by the program and by `zconv`. See [saves](saves.md) | Any |
| `zohar_x1_port` | The code of `port/` | Clang |
| `zohar_x1_main`, `zohar_x1_ov01`, `zohar_x1_ov02`, `zohar_x1_ov10`, `zohar_x1_ov11`, `zohar_x1_ov12`, `zohar_x1_ssd` | One library per unit, made by the function `zohar_x1_unit` from the C files of `PORT_STATUS.txt` under the unit's folder | Clang |

The game code is built only with Clang. With another compiler the build has the base, the converter, the tools and their tests, but no game libraries and no program. The overlays depend on it: their data is placed in sections of their own with `#pragma clang section`.

### The compile policy for game logic

The interface library `zohar_x1_flags` carries the compile options of every unit library and of the port library. The game logic was written for a different processor, compiler and memory size than the host's. Each option keeps one of its assumptions true, or turns one kind of silent damage into an error.

| Option | Why |
| --- | --- |
| `-std=gnu17` | C17 with the GNU extensions |
| `-fno-strict-aliasing` | The code reads the same bytes through different types: float bits as integers, file records as structures laid over loaded data. The optimiser must not assume that pointers of different types never meet |
| `-fwrapv` | Signed arithmetic wraps on overflow, as it did on the console's processor, instead of being undefined behaviour that the optimiser may assume never happens |
| `-fsigned-char` | `char` is signed on every host, as the code expects. Compilers for ARM64 Linux make it unsigned otherwise |
| `-ftrivial-auto-var-init=zero` | A local variable read before it is written is zero, the same on every run and every platform, instead of whatever the stack held |
| `-Wno-everything` | Warnings are off for game logic. New code under `base/`, `app/` and the converter builds with all warnings as errors (`zohar_warnings`) |
| `-Werror=int-to-pointer-cast`, `pointer-to-int-cast`, `void-pointer-to-int-cast`, `int-conversion`, `incompatible-pointer-types` | Pointers had 32 bits on the console and have 64 on the host. A cast that cuts a pointer to an integer of another size would lose its upper half with no message, so it stops the build |
| `-Werror=implicit-function-declaration`, `implicit-int`, `return-type` | A function called without a declaration is assumed to return `int`, which would cut a returned pointer. A missing return value would hand the caller garbage |
| `-Werror=excess-initializers`, `many-braces-around-scalar-init` | A table whose initialiser does not match its type is an error, not a truncated table |
| `-ffp-contract=off` (through `zohar_fp_strict`) | Every multiply and every add rounds on its own, as on the console's float unit. Compilers fuse a multiply and an add into one instruction by default on ARM64, which would change results and make them differ between platforms. See [math](math.md) |

The policy also adds `games/x1/include` to the include path and forces the header `include/x1_port.h` into every file.

### The forced header

`x1_port.h` is placed in front of every file of game logic with the compiler option `-include`, also in front of the sound driver's files, which include none of the game's common headers. It gives every file the same declarations and replacements:

- the host's C library headers (`math.h`, `stdarg.h`, `stddef.h`, `stdint.h`, `stdio.h`, `stdlib.h`, `string.h`), so that every call of the C library is checked against the host's own declarations
- `x1_s64` and `x1_u64`, the fixed 64-bit types used where the code had `long`. On the console `long` had 64 bits. On a 64-bit Windows host it has 32, so a plain `long` would mean different things on different hosts
- `zgs_shl32` and `zgs_shr32`, 32-bit shifts that use only the low five bits of the count, as the console's processor did. In C a shift by 32 or more is undefined, and some of the game logic depends on a shift by 32 being a shift by 0
- `x1_overlay_expect` and the macro `X1_OVERLAY_CALL`, through which the main unit calls into a code overlay. See [start-up, the frame and code overlays](start-up-and-code-overlays.md#calls-into-an-overlay)
- `printf` and `puts` redirected to `zgs_printf` and `zgs_puts`, which write whole lines to the log channel `game`
- `rand` and `srand` redirected to the module's own generator, so that the sequence does not depend on the host's C library. See [math](math.md#random-numbers)
- `strcasecmp` redirected to `zgs_strcasecmp`, which not every host library has under that name
- the double precision helpers `dpadd`, `dpsub`, `dpmul`, `dpdiv`, `dpcmp`, `dptofp`, `fptodp`, `litodp` and `dptoli`, which the game logic calls for its double arithmetic. See [math](math.md#double-precision)

The replacements are defined in `engine/support/zgs_compat.c`. The files of a code overlay get a second forced header, `include/x1_overlay_sections.h`, which puts their writable data into the overlay's own sections.

### Names

Every external name of the game logic starts with `x1_`, also the names of its global data (`x1_WorkEnd`, `x1_GameResource`) and of its functions (`x1_ControlEntry`). Where the main unit and the sound driver both defined a name, the sound driver's copy carries `x1_ssd_`. Static names inside a file keep their plain form. Code in `port/` follows the same rule, with lowercase names (`x1_overlay_load`, `x1_nml_twin_get`). A second game module would use its own prefix, and nothing of Episode I would collide with it.

### Linking

The libraries depend on each other in both directions. The port library calls into the main unit and the main unit calls the glue in `port/`, so each links the other. The main unit links the sound driver and the overlays it enters: overlay 2 (the boot path runs from the main unit into the logos and the title) and overlays 1, 10 and 12 (the battle is reached from the field, the card game and the shooting game from the minigame call and the menu). The overlay libraries link the main unit and the port library back, and see the headers of `src/main`.

```mermaid
flowchart LR
    program["zohar (app/)"] --> port["zohar_x1_port"]
    program --> conv["zohar_x1_convert"]
    program --> saves["zohar_x1_saves"]
    port <--> main["zohar_x1_main"]
    main --> ssd["zohar_x1_ssd"]
    main <--> ov02["zohar_x1_ov02"]
    main <--> ov01["zohar_x1_ov01"]
    main <--> ov10["zohar_x1_ov10"]
    main <--> ov12["zohar_x1_ov12"]
    program --> ov11["zohar_x1_ov11"]
    port --> base["zohar_base"]
```

The program links every library of the game whole (`app/CMakeLists.txt`, `$<LINK_LIBRARY:WHOLE_ARCHIVE,...>` for the port library, the main unit, the sound driver and the five overlays). Overlay 11 joins the program only through that list. The reason is the weak stand-ins of `port/x1_pending.c`. A weak definition satisfies a reference by itself, so a linker that pulls objects out of a static library only on demand would never take the object that holds the real function, and the stand-in would run. With whole libraries every real function is present and wins over its stand-in. Tests that link only some libraries get the stand-ins instead, which is what they are for.

`x1_pending.c` holds the weak stand-ins, for the entry of the casino overlay and for the battle configuration screen of the developers' tools, each starting with `ZDBG_STAND_IN()`, which counts its calls for the run report. It also holds `x1_overlay99_missing_entry`, which a developers' test program calls in place of a function of a development overlay that the disc does not hold.

## The code in `port/`

The files in `port/` are the module's own code around the game logic. Most have a header of the same name in `include/`. They fall into a few groups.

**The module and its start.** `x1_module.c` defines the descriptor `x1_game_module` and the session entry. `x1_boot.c` reads the game arguments, holds the table of the title screen's destinations and the developers' test programs, and opens texture set twins. `x1_frame.c` keeps the frame of the render services that the game draws into. `x1_overlay.c` keeps the load rule of the code overlays. `x1_compat.c` and `x1_data.c` replace parts of the console's runtime library and give a home to data that no file of the game defines. See [start-up, the frame and code overlays](start-up-and-code-overlays.md).

**Files, memory and text.** `x1_files.c` holds the file system the game reads from, `x1_resource.c` the memory scope of the resource table, `x1_card_files.c` the files of the card game ([files and resources](files-and-resources.md)). `x1_script_mem.c` and `x1_script_peers.c` give the script machine its memory and the engine records behind its classes ([the script machine](script-machine.md)). `x1_text.c` reads the text tables ([text](text.md)). `x1_release.c` keeps the release of the data ([releases](releases.md)). `x1_saves.c` holds the save store, and `x1_save_card.c` imports and exports the console's memory card saves ([saves](saves.md)).

**Math.** `engine/support/zgs_vec.c` with `engine/include/engine/zgs_vec.h` is the vector and matrix library, `x1_random.c` holds the game's random generators, and `engine/include/engine/zgs_console_float.h` writes down the float rules of the console. See [math](math.md).

**Drawing.** `x1_nml.c` gives the model library its frame memory and its table of twins. `x1_picture.c`, `x1_window.c` and `x1_font.c` provide decoded pictures, the window texture and the font's glyph sheets. `x1_xrg_models.c`, `x1_bxx_pictures.c` and `x1_card_models.c` serve the shooting game and the card game. `x1_effect.c`, `x1_effect_image.c` and `x1_field_screens.c` serve the effect library and the field's screen effects, and `x1_battle_ui.c` the battle interface. `x1_buttons.c` shows the Xbox button symbols in the texts and pictures ([button symbols](button-symbols.md)). See [rendering](rendering.md) and [effects](effects.md).

**Sound and movies.** `x1_sound_hw.c` carries the sound driver's requests to the base's voices ([sound](sound.md)). `x1_movie.c` plays the game's movies on the base's movie module ([movies](movies.md)).

**Battle.** `x1_think_map.c` finds the think files of the battle maps, `x1_battle_pilot.c` plays the party's turns in automated runs, `x1_battle_report.c` writes the battle section of the run report ([battle](battle.md)).

**Options and defects.** `x1_options.c` registers the game's settings, read at their sites through `x1_option`. `include/x1_original_defect.h` gives the macros `X1_ORIGINAL_DEFECT` and `X1_ORIGINAL_LIMIT`, with which a site reports an entry of the defect register by its id. See [options and the defect register](options-and-defects.md).

**Debug and tester tools.** The game's content of the debug panels, the windows shown with F1, which the code calls the overlay (`zdbg_overlay`): `x1_debug_content.c` declares it once per session, `x1_debug_panels.c`, `x1_debug_tester.c` and `x1_debug_tester2.c` draw the panels, `x1_debug_actions.c` and `x1_debug_actions2.c` hold the tester actions, `x1_debug_light.c` the lighting panel. `x1_debug_world.c`, `x1_debug_pick.c` and `x1_pick.c` give the world drawing and the pick tool their game side, and `x1_freecam.c`, `x1_freecam_game.c` and `x1_freecam_state.c` the free camera. `x1_debug_tools.c` and `x1_debug_text.c` switch on the original's developer tools and give them English labels. `x1_script_debug.c` is the script debugger. See [debug tools of Episode I](debug-tools.md).

**Automated runs.** `x1_run_report.c` and `x1_scene_report.c` write the game's sections of the run report, `x1_detectors.c` and `x1_detector_hooks.c` watch for problems while the game runs, and `x1_sound_probe.c` and `x1_effect_probe.c` play one sound or a list of battle effects alone. See [automated runs of Episode I](automated-runs.md).

## How the module plugs into the base

The program knows its games through a list in `app/main.cpp` that holds `&x1_game_module`. The descriptor is a `ZGameModule` ([the game module interface](../base/game-module.md)): the module's id `x1`, its label, the disc it expects, the name of its main pack, the session entry `run`, the registration of its settings, the help text of its game arguments, the table of its controls, and four optional hooks for the statistics line, the debug content, and the one-line descriptions of where the play is and what state the game is in.

A session runs in a process of its own. The program prepares everything the game needs before it calls `run`: it reserves the game memory range, mounts the main pack, the render pack and the project data pack, creates the window and the render context, and passes all of it in a `ZGameRunArgs`. From then on the game logic sees the base only through the code in `port/` and through a few base headers the game logic includes directly (logging, memory scopes, the runtime's threads).

Two parts of the module are used outside a session. The launcher and `zconv` call the converter (`zohar_x1_convert`) to write the packs, and both use `zohar_x1_saves` to move saves between the console's memory card images and the program's save slots. These two libraries are plain C and C++ and build with every compiler.

## Pages of this folder

| Page | Subject |
| --- | --- |
| [Start-up, the frame and code overlays](start-up-and-code-overlays.md) | The session entry, the game threads, the logic frame, game memory, how code overlays work in one program, game arguments |
| [Files and resources](files-and-resources.md) | The game's file layer on the packs, the resource table, scene resource scripts and archives, the card game's files |
| [Math](math.md) | The console's float rules and how the module keeps them, the vector library, the matrix stack, double precision, random numbers |
| [Rendering](rendering.md) | The render step, the model library and its twins, shadows, 2D drawing, the font, windows, pictures |
| [Disc conversion](conversion.md) | What the converter reads from the disc, the main pack, the render pack and its twins |
| [Releases](releases.md) | The releases the code plays, and how it takes the Japanese release's behaviour |
| [Field and maps](field.md) | The field loop, maps, actors, cameras and collision |
| [The script machine](script-machine.md) | The machine that runs the game's scripts, its classes and natives |
| [Effects](effects.md) | The effect library and the field's screen effects |
| [Sound](sound.md) | The sound driver, banks, sequences and streams |
| [Movies](movies.md) | The game's movies on the base's movie module |
| [Battle](battle.md) | The battle overlay |
| [Menus](menus.md) | The main menu, shops and the menus' print module |
| [Saves](saves.md) | Save slots, the save screens and the console's memory card saves |
| [The save block](save-block.md) | The layout of a save, field by field |
| [Text](text.md) | The text tables and how they fill the game's text cells |
| [Button symbols](button-symbols.md) | The console's or the Xbox buttons in texts, glyphs and pictures |
| [Translations](translations.md) | Replacing the text and the font for another language |
| [Data tables](data-tables.md) | The records of the game's data files as tables a mod edits: the battle data, shops, menus, field boxes and the terminal, field by field |
| [Minigames](minigames.md) | The card game, the casino and the shooting game |
| [Terminal, mail and database](terminal.md) | The terminal screens of overlay 2 |
| [Debug tools of Episode I](debug-tools.md) | The game's own debug menu and test programs, and the module's panels and tester tools |
| [Options and the defect register](options-and-defects.md) | The game's settings and the register of the original's defects |
| [Automated runs of Episode I](automated-runs.md) | Game arguments, report sections and sweeps |

## How it is checked

The build itself is the first check: the error options above stop any file that would mix pointer and integer sizes. The repository's checks also scan the source for names of the console's development kit, check that game code includes only the base's public headers and its own, and check the defect register against the sites that report its entries. See [automated checks](../guide/checks.md).
