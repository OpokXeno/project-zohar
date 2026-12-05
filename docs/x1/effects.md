# Effects

Effects are the particles of Episode I: the sparks of a hit, the spell of an ether, the glow of a save symbol, the steam of a trap, the flash when a boss dies. Each one is a small particle system whose shapes, pictures, colours and motion come from effect files, and whose timing, sound and camera come from a short script. The same library also draws the full-screen layers that go with effects (screen masks, fades, defocus filters) and plays the timelines that change the sound, the camera, the ambient light and the trails while an effect runs.

The effect library is game code of Episode I in `games/x1/src/main`. It is used by the field, by event scripts and above all by the battle code. The game module adds the pieces a PC needs: effect files that stay as they were read, an effect pool in the base's game memory, pictures that the converter prepared ahead of time, and draw calls to the base's renderer in place of the console's drawing packets. This page explains the effect model, how an effect is scheduled and drawn, and those additions.

[← Back to the index](README.md)

## The effect model

Four kinds of record make up a running effect:

- A **scheduler** is one running effect: an instance placed in the world, attached to a caster or a target or to a point. It has a frame counter and up to 32 effect slots. There are 128 schedulers (`SEF_SCHEDULER_COUNT` in `include/main/sef.h`).
- An **effect slot** of a scheduler starts lines at set frames, from a list of commands in the effect data.
- A **line** is an emitter. It has a volume to emit from, a rate, a life, gravity and bounce, and it may follow the particles of a parent line. There are 128 lines, shared by all schedulers.
- A **particle** is one sprite, strip or small model. There are 1,024 particle records. Free particle handles live in a ring, which holds one handle less than there are records.

What a line emits is described by key tracks: lists of keys, each a frame and a value, that the particle interpolates as it ages. A particle has tracks for its colour, alpha, size, direction, speed, motion and light, and the line has tracks for its own position and volume. A key can jump back to an earlier key, which makes a track loop. The tracks are read from the effect file as 16-bit words and never written (`SefKey3`, `SefKey5` and the track records in `sef.h`).

The random numbers that scatter particles come from the library's own linear congruential generator (`sefRandf` in `sef.c`, the classic multiplier `0x41C64E6D` and increment `0x3039`, seeded with `0x12345678` at start). A run that starts from the same state draws the same particles, which keeps automated runs repeatable (see [math](math.md)).

## Effect files

An effect file (`.esd`) or effect pack (`.esp`) is a list of chunks. Each chunk starts with a 64-byte header (`X1EffectChunk` in `games/x1/include/x1_effect.h`) giving its size, kind, picture size and name, and a chunk of kind 0 ends the list. The kinds that matter are palettes, images, models, texture lists, the effect script table (kind 5) and embedded whole effect files (kind 10). The script table holds the line definitions and their key tracks, and for battle effects also the command scripts described below.

`srs.c` numbers the effects and loads them. A battle effect has an effect number. `x1_srsAnalyzeEftNo` tells which character owns the number and what kind of effect it is, and the loader reads the owner's file or the shared pack into the effect pool. Field effects are loaded by id when a script creates an effect object.

## How an effect starts

There are three ways in, all ending in a scheduler:

1. **Battle effects** start by number. The battle code fills a request (`SefEffectRequest`: caster, target, effect number, flags) and calls `x1_sefCreateEffect`. That starts the effect script for the number in `sc_get.c`. The script is a small command language: registers, branches and subroutines, waits (for a count of frames, for a battle event, for another effect, for a movie, for a projectile), and commands that start schedulers, projectiles and movies. The waits are how an effect lines up with the battle, for example sparks that wait for the moment a hit lands. The interpreter runs at most 2,000 commands per task per frame.
2. **Field effects** start from a script. A scene's script creates an `Effect` object, and `Toolkit.getPeer` loads the effect file by its id and creates a scheduler at the object's position and orientation (`x1_sefCreateEffectCf`). The `Effect` natives of `effect.c` (`call`, `disp`, `setScale`, `setTranslate`, `setRotate`, `setCaster`, `setTarget`, `setForceLoop`, `setClip`, `clearEffect` and others) then move, loop or stop it (see [the script machine](script-machine.md)).
3. **Map objects and traps** create field schedulers directly from C (`init_uwamono_sys.c`, `init_map_trap.c`), and field enemies do so for their reactions (`enemy_3.c`).

The battle also has hand-written effect objects, a pool of 96 in `m_ef_obj.c` whose creators live in the battle unit (`games/x1/src/ov01/m_ef_create_*.c`). They draw pieces of particular attacks in code rather than from data, and they are updated and drawn from the effect library's own draw step. See [battle](battle.md).

## Stepping and drawing

Each logic frame `x1_sefExecEffect` steps the effect scripts, the schedulers, the lines and the particles, and the trail timelines. The field loop calls it in its draw step (unless the game is paused or the terminal simulation runs), the battle loop calls it every battle frame, and the script native `Runtime.progressEffect` calls `x1_sefProgressEffect` to run a given number of frames at once. Effects advance by logic frames, so an effect runs at the speed it had on the console as long as the console held its frame rate.

Drawing happens in three passes, at three places of the frame, so that particles sort correctly against the scene:

| Pass | Entry point | Called from | Draws |
| --- | --- | --- | --- |
| Model particles | `x1_sefDrawEffect3D` | the render step (`src/main/xgl_render.c`) | particles that are small models, through the model library |
| Main pass | `x1_sefDrawEffect` | the model library's flush (`src/main/nml_model_set.c`) | sprites and strips in the world, after the opaque models |
| Screen pass | `x1_sefDrawEffect2D` | a late drawing hook of the render step, set when the effect library starts for a battle or for the field | screen-space layers over the whole picture |

`sv_get_image_item.c` is the image mapper: it knows which picture of which effect file each particle uses and turns particles into drawing primitives.

## Timelines and screen layers

`sdv.c` holds timelines that run alongside an effect: sound events (a sound number at a frame), camera moves, changes of the ambient light, screen filters and trails. A trail is a ribbon that follows a moving point and fades along its length, used for sword swings and fast projectiles.

`fx_screen_mask.c` covers the screen with a coloured mask and runs the delayed fades of `Effect.call`. `game_defocus.c` holds the defocus layers, full-screen filters that scripts and effects turn on and that draw the picture over itself. These layers read the picture itself as a texture, which matters for the next section.

## What the game module adds and why

### Effect files stay as read

On the console, an effect file was patched after loading: offsets became addresses, and the library jumped around inside the file through those addresses. Addresses on a PC are 64 bits and the file's slots are 32. So the file is read into the effect pool and nothing writes into it. Code that needs a place inside a file computes it from the start of the file or of a table each time, with `x1_effect_chunk_first`, `x1_effect_chunk_next`, `x1_effect_chunk_data` and `x1_effect_chunk_script` (`include/x1_effect.h`). The places the data side passes to the engine are pointers, where the console passed integers.

The chunk walk also takes an optional byte limit and stops at an unknown kind or at a size that does not move on, so a damaged file cannot loop forever. For an embedded file the script table is found through the embedded file's own headers, where the console took it at a fixed distance.

### The effect pool

The console reserved a static buffer of 0xD4800 bytes for effect files. Here it is one allocation of a process-wide scope of game memory (`x1_effect_pool_memory` in `games/x1/port/x1_effect.c`), aligned to 64 bytes and reused by every later session. The library's own allocator (`x1_smInitilize`, `x1_smAlloc`) carves it as before. See [game memory](../base/memory.md).

### Pictures come from the render pack

The console uploaded an effect file's image and palette chunks to video memory before drawing, and a particle named its picture by the two places it had there: where the image went and where the palette went. Many particles draw one image through different palettes.

The converter does those uploads once, offline. For every effect file it stores each pair of an image and a palette that the game draws as one decoded picture in a texture set of the render pack, called the file's twin (a converted counterpart of a game file, see [disc conversion](conversion.md)). At run time the image mapper still counts places as the console did, and `x1_svGetImage` asks `x1_effect_images_find` (`games/x1/port/x1_effect_image.c`) for the resident picture of a pair.

The twin is found by the file's bytes, because the mapper receives a file in memory and not its path. `x1_effect_file_key` computes a 64-bit FNV-1a hash over the bytes from the start of the file to the end of the last chunk header, and the render pack entry `twin:effect:<16 hex digits>` leads to the twin. A file without images has no twin, and `x1_effect_images_open` then returns null.

### Draw calls instead of packets

The console projected each sprite particle, trail and effect object on its vector unit and wrote drawing records for the graphics chip. Here the packet functions keep their names but collect vertices and draw states in an `SGsPacket`, and `svPacketDraw` hands them to the render services in the order they were collected. A packet holds two kinds of primitive. Screen primitives, such as the 2D effect lines, are in screen space already and go to the 2D interface (`zr_2d_set_state`, then strips, triangles, fans, sprites or lines). **World primitives** keep their points in the world and go to the render services' world effects (`zohar/zr_effects.h`, see [the base's rendering](../base/render.md#world-effects)), which project them with the console's order of operations and its rules for points outside the view: a sprite particle as a quad of four corners and the placement that takes them to the world, in a plane or facing the camera, and a trail as a strip of points in the world. `SGsSetWorldCamera` names the camera they are seen through, filled from the effect's studio camera with the same function the scene views use (`x1_xglCameraViewParams`) and named by studio and slot (`x1_xglStudioCameraId`). The effects therefore carry no projection of their own, and the base knows where each effect vertex lies and through which camera. The console's blend modes map to the renderer's normal, additive, subtractive and keep modes. Model particles go to the model library through `x1_svDrawModel`. See [rendering](rendering.md) and [the base's rendering](../base/render.md).

The main pass draws in the world effects layer of the frame, which the pick tool and the render views show (see [rendering](rendering.md#layers-of-the-picture)). The effects write no depth, so they leave the per-pixel data that the base keeps beside the picture to the surfaces behind them (see [per-pixel outputs and the frame before](../base/render-outputs.md)).

### Full-screen layers read captures

On the console the defocus layers used one of three frame buffers as a texture: the picture being drawn, the picture on screen (the frame before) and a third buffer that effects copy pictures into. The renderer has one game target and a set of capture slots, copies of the picture taken at a chosen point of the frame. The picture being drawn becomes a capture made just before the draw that reads it, the frame before becomes a capture of the picture as the layers left it, and the third buffer becomes a capture slot of its own (see the comment at the top of `game_defocus.c`). The defocus presets blur the picture by drawing it back over itself one pixel aside at half alpha (type 1). At a raised internal resolution that copy is spread over the last pixel of its step in several pieces (`zr_frame_soft_copies`, see [the render services](../base/render.md)), so that it softens the finer picture as it softened the original's. A single pass of type 3, the same copy read from the third buffer, is spread the same way.

### Natives without a peer

The `Effect` natives take the calling thread, the argument slots and the result slot like every native. The console did nothing for a null object but followed a missing peer. The module does nothing for an object without a peer either.

### The developers' effect viewer

`set_path.c` holds the developers' effect viewer. It loaded files from a development workstation, and `srs.c` keeps those load modes, but in them no file is found, so the viewer shows its menus and the effects already in memory. It is reachable only through the developers' tools (see [debug tools of Episode I](debug-tools.md)).

### Bounded tables

A few tables were read one entry past their end on the console without visible harm: the one-entry function table of `x1_FX_call` and the three-entry particle blend table of the image mapper. The module reads only the real entries and gives the value the console read behind them. The defect register lists them (see [options and defects](options-and-defects.md)).

### Reports, detectors and the effect probe

`x1_sefCreateEffect` reports each battle effect it starts to the battle section of the run report, and `x1_sefGetCounts` gives the counts of schedulers, lines, particles and free handles, which the detectors watch for a pool that runs full.

The game argument `effect=LIST[,KEY=VALUE...]` plays battle effects inside a battle started with `battle=`. The effect probe (`games/x1/port/x1_effect_probe.c`) follows the developers' effect viewer: it sets up the owner's effect data when no unit of the battle owns the effect, loads the file and starts the effect with `x1_sefCreateEffect`, filled from a caster and a target as an action would fill it. It plays the effects one after another and writes one log line per effect (owner, start and end frames, peaks, effect object types). A list that starts with `t` names techniques instead: each acting unit that owns one takes it as its action, and the battle plays it with its motion, camera, effect and hit. Keys set the wait before the first effect, the longest slot per effect, the gap, the caster side, whether hits apply and whether to quit after the last. The full syntax is in [automated runs of Episode I](automated-runs.md).

## Settings that touch effects

No setting changes the effect library itself. `game.x1.fix.card_attack_palette` concerns the effect files of the card game, which its own code reads and draws (see [minigames](minigames.md)). `game.x1.limit.battle_file_areas` fixes the battles where an effect waits forever because the caster's motion timing was overwritten (see [battle](battle.md)).

## Where the code is

| Folder or file | What it holds |
| --- | --- |
| `games/x1/src/main/sef.c` | Schedulers, lines, particles, key tracks, entry points |
| `games/x1/src/main/srs.c` | Effect numbers, loading, the effect pool's allocator |
| `games/x1/src/main/sc_get.c`, `sc_wait_parse_script.c` | The effect command scripts |
| `games/x1/src/main/sv_get_image_item.c` | The image mapper and the drawing of particles |
| `games/x1/src/main/sdv.c`, `fx_screen_mask.c`, `game_defocus.c` | Timelines and full-screen layers |
| `games/x1/src/main/effect.c` | The `Effect` natives |
| `games/x1/port/x1_effect.c`, `x1_effect_image.c`, `x1_effect_probe.c` | Chunk walk and pool, pictures, the effect probe |

## How it is checked

Tests load the user's converted effect files and run the engine headless, comparing every live particle each frame with a direct evaluation of its key tracks, resolve every image of the mapper to its picture, and draw effects on a graphics device to check blending, depth and trails. A tool turns the captures of an effect probe run into one contact sheet per effect. See [automated checks](../guide/checks.md).
