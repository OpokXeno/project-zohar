# The base

The base is the code under `base/` that every game module stands on. The three Xenosaga games, Episode I, II and III, were released for the same console, the PlayStation 2, so they expect the same things from the machine under them: a fixed block of memory addressed with 32-bit pointers, a handful of threads that take turns, a frame clock tied to the display's fields, the console's float rules, a disc to read files from, a pad, a memory card, a sound chip with a fixed voice model and a graphics chip that draws 512 x 448 pictures. A PC offers none of these in that shape. The base provides each of them once, as a service with a C interface, so that the code of each game can be ported without carrying its own copy of a platform layer.

The base is game-agnostic. It knows nothing about any game's files, scenes or rules. It is one static library, `zohar_base`, whose public headers are plain C in `base/include/zohar/` and whose sources are C++. The program `zohar` is built from `app/` on top of it: the launcher, the session that runs one game, and the wiring that connects the base's services to each other. A game module under `games/<id>/` calls the base through the public headers and gives the program one descriptor that says how to run the game.

[← Back to the index](../README.md)

## Why there is a base

Each of the three games was written for one fixed machine. Its code assumes that memory starts at known addresses and that a structure may store an address in a 32-bit field. It assumes that its threads never run at the same time, so it shares data between them without locks. It counts time in display fields at 59.94 per second. It reads its files from a disc through the console's drive, and it hands finished pictures to a graphics chip with its own idea of blending, depth and texture formats.

So the base gives a game module, among other things:

- a reserved address range with lifetime scopes and 32-bit references into it ([memory](memory.md)),
- cooperative threads that run one at a time, a frame clock in display fields and the console's float mode ([runtime](runtime.md)),
- a file system over data packs that the converter makes from the user's own disc ([files](files.md)),
- input, audio with the console's voice model, movies, saves in the memory card's layout, disc images, and a renderer that takes the console's drawing states ([input](input.md), [audio](audio.md), [movies](video.md), [saves](saves.md), [disc images](disc.md), [rendering](render.md)), whose twins' pictures mods can replace ([image replacement](texture-replacement.md)) and whose models mods edit as glTF ([models as glTF](model-forms.md)),
- settings, logging, interface strings and the platform layer that the program itself also uses ([settings](settings.md), [logging](logging.md), [interface strings](strings.md), [platform](platform.md)),
- debug panels, detectors and run reports ([debug panels](debug.md), [problems and reports](problems-and-reports.md)).

## Folders and modules

The base's folders group its modules by role. Each module has a short prefix that starts every public name: `zmem_`, `zrt_`, `zfs_` and so on. The prefix is also the name of its header.

| Folder | Modules | Role |
| --- | --- | --- |
| `base/include/zohar/` | every public header | The interface of the base, plain C inside `extern "C"`, included as `"zohar/NAME.h"` |
| `base/infra/` | `zp` (platform), `zlog` (logging), `zcfg` (settings), `zstr` (interface strings), `zdbg` and `zreport` (debug panels, problems, run report) | Infrastructure that every other part uses, the program included |
| `base/runtime/` | `zmem` (game memory), `zrt` (threads, clock, float mode), `zrt_watchdog` (hang watchdog) | The execution model of game code |
| `base/services/` | `zfs` (packs and files), `zi` (input), `zsv` (saves), `zv` (movies), `zd` (disc images) | The machine's devices, as services that a game or its converter calls |
| `base/render/` | `zr_gpu` (device layer), `zr` (frames, presentation, 2D, world effects), `zr_scene` (scene renderer and its vertex stages), `zr_views` (render views) | Drawing the console's way on a modern graphics device |
| `base/audio/` | `za` (voice bank, reverb, device output) | The console sound chip's voice model |
| `base/script/` | `zbc` (script bytecode) | Decoding of the scripts the games' script machines run |

The folders are not strict layers. A module calls whatever it needs below its own role and a few calls cross sideways (an assertion in `zlog` is also counted by the problems hub in `zdbg`). The direction that matters is the one in the next diagram: game modules and the program call the base, and the base calls the third-party libraries. Nothing depends upward: where the base must reach a game, it calls a function pointer the game handed it.

```mermaid
flowchart TD
    game["Game module<br/>games/x1 (Episode I)"]
    app["The program<br/>app/: launcher, session, wiring"]
    hdr["Public headers<br/>base/include/zohar/*.h (C)"]
    subgraph base["zohar_base"]
        rt["runtime<br/>zmem, zrt, zrt_watchdog"]
        svc["services<br/>zfs, zi, zsv, zv, zd"]
        rnd["render<br/>zr, zr_scene, zr_gpu"]
        aud["audio<br/>za"]
        scr["script<br/>zbc"]
        infra["infra<br/>zp, zlog, zcfg, zstr, zdbg"]
    end
    tp["Third-party libraries<br/>SDL3, wgpu, zstd, xxHash, tomlc17, Dear ImGui, FFmpeg ..."]
    game --> hdr
    app --> hdr
    app --> game
    hdr --> rt & svc & rnd & aud & scr & infra
    rt & svc & rnd & aud & scr --> infra
    infra --> tp
    rnd & svc & aud --> tp
```

## The threads of a session

A running session has one main thread, the game's cooperative threads, and a few service threads that never touch game state.

| Thread | Name in system tools | Created by | What it does |
| --- | --- | --- | --- |
| Main thread | the process name | the operating system | Sets the session up and calls the game's `run`. Inside it the game calls `zrt_coop_run`, which hands the baton to the game threads and takes the main turn after each round. Window events, input, debug panels, settings and captures are handled here |
| Game threads | `game-0`, `game-1`, ... | `zrt_coop_create`, called by the game | The game's own threads. Exactly one of them runs at a time, in a fixed order, and each runs until it yields. Game code needs no locks |
| Render thread | `render` | `zr_context_create` in a threaded context | Executes each submitted frame on the graphics device and presents it, with the frame limiter's pacing |
| Audio thread | the platform library's | SDL3, for the audio stream that `za_dev` opens | Asks for more sound when the device needs it. The base mixes the voice bank on that thread |
| File workers | `files-0`, `files-1` | `zfs_create` | Run asynchronous reads of the game's files |
| Movie decoder | `movie` | `zv` while a movie plays | Decodes the movie's pictures ahead of their display |
| Watchdog | `watchdog` | `zrt_watchdog_start` | Looks a few times a second for a main turn that does not come, and ends a stuck process on request |

The model rests on the cooperative threads. On the console, the game's threads were scheduled so that only one ran at a time and control passed only when the running one gave it up. The game code relies on that everywhere. The base keeps the rule with ordinary operating system threads that pass a baton under one mutex: the thread that holds the baton runs, every other one sleeps in the kernel. The main thread joins the rotation as one more turn at the end of each round, which is the only place where the program touches anything a game thread might also touch. The service threads never touch game state. They exchange data with the main thread and the game threads through queues and hand-over points that their own pages describe ([rendering](render.md), [audio](audio.md), [files](files.md), [movies](video.md)).

The thread names are set with `zp_thread_set_name`. On Linux they show in process monitors and debuggers, and the watchdog finds a stuck game thread by its name.

## What a game module gets

A game module is a set of libraries, one per unit of the game (the main program, each code overlay, the sound driver), plus a small port layer that implements the descriptor `ZGameModule` from `zohar/zgame.h`. The descriptor names the game, its discs and its main pack, registers its settings and controls, and supplies the `run` function and a few optional hooks. When the program calls `run`, it passes a `ZGameRunArgs` with the mounted file system, the settings registry, the render context, the debug panels, the turn function and the run's arguments. Everything else the game needs it reaches through the base's headers: memory, threads and the clock, input, audio, movies, saves and the disc.

[The game module interface](game-module.md) describes the contract in detail and says which parts of it are shaped by Episode I alone.

## The pages of the base

| Page | What it covers |
| --- | --- |
| [Common definitions](common.md) | `zbase.h`: the shared types, the C and C++ header macros and the error codes |
| [Game memory](memory.md) | `zmem`: the reserved range, lifetime scopes, the allocator, linear allocators and 32-bit references |
| [Threads, clock and float mode](runtime.md) | `zrt`: cooperative threads, the frame clock, game speed, the float mode, and the hang watchdog |
| [Packs and the file system](files.md) | `zfs`: the data pack format, the mount stack, overrides, asynchronous reads and twins |
| [Mods](mods.md) | `zmod`: mods and their manifests, the active list, the mount stack of a session, member replacement, editable forms, the generated layer and its cache, conflicts |
| [Sound as WAV files](sound-forms.md) | The editable forms of the games' sound: WAV files with their loop, the ADPCM and ADX codecs, unedited forms, rates and refusals |
| [Settings](settings.md) | `zcfg`: the registry of typed options, the settings file and values held for one run |
| [Logging](logging.md) | `zlog`: channels and levels, sinks, the run log with rotation, `--log`, and the three kinds of assertion |
| [Interface strings](strings.md) | `zstr`: the program's words by key, language files and their checks |
| [Window, events, time and pacing](platform.md) | `zp`: the window and displays, events, relative mouse, time, exact pacing, user folders and portable mode |
| [The game module interface](game-module.md) | `zgame`: the descriptor, the run arguments and a session from the game's side |
| [Script bytecode and script inspection](bytecode.md) | `zbc`, `zscript_inspect`: decoding the games' script bytecode and looking into running scripts |
| [Text tables](text-forms.md) | The text of the games as CSV tables that a mod edits: the columns, the tags of the fonts' control codes, the checks of an import, glyph patches and the generated layer |
| [Data tables](table-forms.md) | The records of the games' data files as CSV tables that a mod edits: the values of the cells, what an import checks, the merge cell by cell and the conflicts |
| [Input](input.md) | `zi`: devices, bindings, the console pad, recording and replay |
| [Audio](audio.md) | `za`: the voice model of the console's sound chip, mixing, reverb and output |
| [Movies](video.md) | `zv`: movie streams, decoding and timing |
| [Saves](saves.md) | `zsv`: save slots in the memory card's layout, import and export |
| [Disc images](disc.md) | `zd`: reading the user's disc image for the converter |
| [Rendering](render.md) | `zr`: the context, the frame, the render thread, internal resolution, presentation and 2D services |
| [The device layer](render-device.md) | `zr_gpu`: the graphics device under the renderer |
| [The scene renderer](render-scene.md) | `zr_scene` and its vertex stages |
| [Per-pixel outputs and the frame before](render-outputs.md) | The data the renderer writes beside the picture, the previous-frame store and camera cuts |
| [Debug panels](debug.md) | `zdbg`: panels, the registry, actions, layout, content and tester tools |
| [World drawing, free camera, picking and render views](debug-world-tools.md) | The debug tools that work on the game's world and pictures |
| [Problems, detectors, stand-ins and the run report](problems-and-reports.md) | `zdbg_problems`, `zdbg_detectors`, `zdbg_stand_in`, `zreport` |
