# The script machine

The story of Episode III, the behaviour of each place, and the scripted events of battles are not written in the game's compiled code. They are scripts that the game carries on the disc and runs on a small virtual machine of its own, called SB after the first bytes of its files. A script places characters and objects, opens dialogue windows and balloons, sets story flags, starts events, movies, and battles, and moves between places. Battle scripts drive enemy behaviour and scripted combat events on the same machine. A script reaches the game through engine calls, C functions that a script image names and the machine binds by name when it links the image.

The machine lives in the main program in `games/x3/src/main/sb_vm.c`, with stack and screen-filter helpers in `sb_natives.c`, the resident buffers and base owner registration in `sbNativeOwners.c`, and subsystem native groups in the main program and overlay 2. The module adds 64-bit object reference numbers (`port/x3_sb_ref.c`), guards, detectors, a flag scanner, and a script debugger that feeds the shared script panels of the base ([script bytecode and script inspection](../base/bytecode.md)).

[← Back to Episode III](README.md)

## Images, libraries, and resident buffers

A script file is called an image. Its header starts with the four bytes `SB  ` (`0x20204253`). A library file starts with `SBL ` (`0x204C4253`). The header (`struct SbImageHeader`) is `0x2C` bytes, eleven 32-bit words.

| Offset | Field | Content |
| --- | --- | --- |
| `+0x00` | `magic` | `SB  ` for an image, `SBL ` for a library |
| `+0x04` | `flags` | `SB_IMAGE_LINKED` (`0x80000000`) once imports are resolved |
| `+0x08` | `codeTableOffset` | Byte offset of the 3-word code table (code stream offset, entry position, maximum code position), or entry count in a library |
| `+0x0C` | `globalSection` | Byte offset of the global section (first word gives the offset of the 32-bit global values) |
| `+0x10` | `stringTable` | Byte offset of the string table (index offset, string count, index words, then null-terminated strings) |
| `+0x14` | `name_table` | Byte offset of the name table (entries of name offset and entry position) |
| `+0x18` | `importSection` | Byte offset of the import section (import word offset, import count, import words, then owner and method strings) |
| `+0x1C` | `keyed_table` | Byte offset of the keyed data table (`key`, `size`, and payload bytes per entry, ended by a zero key) |
| `+0x20` | `library` | Reference number (`x3_sb_ref`) of the `SBL ` library linked to this image |
| `+0x24` | tail | Eight reserved bytes |

Every table offset in the header counts in bytes from the start of the header. Unlike Episode II's halfword stream, Episode III's code is a byte-addressed stream with big-endian multi-byte operands (`x3_sbCodeReadUnsigned`). The program counter (`pc`) is a byte offset from the start of the code stream. Strings live directly inside each image's own string table and are fetched by index with `x3_vmStringGet`.

The game keeps two static, 16-byte-aligned resident script buffers in `src/main/sbNativeOwners.c`, returned by `x3_sbNativeBufferGet`:

- **Buffer 0 (`x3_gSbPlaceScriptBuffer`, 81,920 bytes / `0x14000`).** Holds the current place script (`cf\us\NNNN.sb`), loaded by `x3_sbPlaceScriptLoad`. The place script also owns seven event-handler slots (`x3_gSbEventHandlers[7]`) set through `x3_sbEventHandlerSet` and triggered by `x3_sbEventMessagePost`.
- **Buffer 1 (`x3_gSbBattleScriptArea`, 65,536 bytes / `0x10000`).** Holds the current battle script (`bat\us\...`), loaded by `x3_sbBattleScriptLoad` and shared by both character battles and E.S. battles.

A separate static buffer in `sb_vm.c` (`x3_sbBaseBlockStorage`, returned by `x3_moveScriptBufferGet`) holds the E.S. battle move script data (`bat\robo_mvs.bin`), which is not an SB bytecode image.

### Linking

Each entry in an image's import table starts as a packed 32-bit word with the owner name offset in the high 16 bits and the method name offset in the low 16 bits. `x3_sbImageLinkImports` looks up each `(owner, method)` pair with `x3_sbFindNative` and overwrites the import word in place with the resolved native id: the owner index in the high 16 bits and the method index in the low 16 bits. Once `SB_IMAGE_LINKED` is set in `flags`, a second link call returns immediately. `x3_sbLibraryLink` links the image's imports and stores an attached `SBL ` library's reference number in `image->library`, which `x3_sbLibraryEntryGet` dereferences to look up keyed library entries.

When an import names no registered function, `x3_script_hook_native_missing` reports the pair to the `x3.missing_native` detector. If bit 0 of `sbVmStateWord` (`x3_sbVmStateBitsSet`) is set, the unresolved import is stored as `-1` and linking succeeds. When a script later calls that unresolved slot, `x3_sbOpCallNative` drops the arguments, stores 0 in `thread->result`, and advances past the instruction instead of indexing outside the owner table. Without bit 0 set, `x3_sbImageLinkImports` returns 0. Passing a buffer without `SB  ` magic to `x3_sbImageLinkImports` or `x3_sbStartImage`, or without `SBL ` magic to `x3_sbLibraryLink`, stops the machine for good (`sbStopForGood`), spinning on `x3_xglSleep` so the window remains responsive.

## Engine calls

Engine calls are grouped by owner and registered with `x3_sbNativeOwnerAdd(name, methods)` into `x3_sbNativeOwners` (up to 128 owners) and `x3_sbNativeMethodTable` (up to 1024 methods total). Each `SbNativeMethod` carries its name, C function pointer, and `minimumArguments` count. Whenever a place enters, `x3_gameSetupSceneNatives` in `src/main/gameScene.c` resets the tables and registers every group again, adding the battle groups whenever overlay 2 is current.

| Owner | Registered in | What its calls do |
| --- | --- | --- |
| `runtime` | `sbNativeOwners.c` | General services: spawning units (`setNumber`, `setPos`, `setLocator`), flags (`getFlag`, `setFlag`, `getSceneFlag`, `setSceneFlag`), system parameters, items, doors, traps, fog and colours, movies, events, minigame, place jumps, and battle encounters |
| `objx` | `sbNativeOwners.c` | Map unit control: size, pivot, attributes, collision, transforms (`getParam`, `setParam`), timed moves, rotations, scales, transparency, signals, and deletion |
| `cfmap` | `sbNativeOwners.c` | Map environment: directional and point lights, floor light ratios, map part visibility and transparency, map animations, foot effects, and shoot parameters |
| `sound` | `sbNativeOwners.c` | Music, sound effects, voice cues, and stream playback |
| `math`, `deb` | `sbNativeOwners.c` | Trigonometry (`sin`, `cos`, `atan`), `random`, and debug output (`deb.put`) |
| `inv`, `cam`, `effcam`, `bcam` | `cameraModule.c`, `cameraScriptNatives.c`, `cameraView.c`, `bcam.c` | Field camera offsets, scripted camera paths, effect camera channels, and battle camera shots |
| `talk`, `extalk` | `messageRuntime.c` | Dialogue, thought, system, choice, and event windows (`talk`), plus field speech balloons and keyword waits (`extalk`) |
| `id` | `idModule.c` | Elevators, keep-off flags, camera area masks, and collision sound areas |
| `enepc` | `enepcNatives.c` | Field enemy behaviour, patrols, sight, and encounter triggers |
| `mm` | `partyNatives.c` | Party roster management, leader switching, guest members, main menu, and shops |
| `seg`, `database`, `modelviewer` | `segmentFile.c` | Segment File doors, Database unlocks, and Model Viewer entries |
| `fade`, `filter` | `sb_natives.c` | Full-screen fades (`Wipe`, `Cross`, `In`, `Out`, `Clear`) and screen filters (`Monochrome`, `Negaposi`, `Correct`, `Gradation`, `GradFrame`, `Fog`, `Clear`) |
| `bat` | `ov02/formation_records.c` | Character battle control: formations, map look, actors, units, parameters, think hooks, rain, virtual pad, sound, and battle messages |
| `robo` | `ov02/robo_think.c` | E.S. battle control: unit queries, commands, targeting, Anima points, face cut-ins, skill names, cursors, tutorials, and battle events |

Every engine call has the signature `int func(SbThread *thread, int *status)`. Arguments sit on the thread's operand stack below the argument count at `stack[sp - 1]` (`x3_VM_PLUGIN_CNT_GET`), and each stack word has a matching byte in the thread's parallel tag array (`thread->tags`). A call reads 1-based arguments with `x3_vmArgGet`, scaled floats (`value * 0.01f`) with `x3_vmArgFloatGet`, defaults with `x3_vmArgGetOrDefault` and `x3_vmArgFloatGetOrDefault`, and tag bytes with `x3_vmArgTagGet` and `x3_vmArgTagIsZero` (an index past the argument count reports tag 0).

`x3_sbOpCallNative` checks `minimumArguments` before invoking the function and requests jump key 2 if too few arguments were passed. If the function sets `*status = 1`, the call returns 1 and leaves the arguments on the stack so the instruction repeats on the next frame. Otherwise `x3_sbOpCallNative` drops the arguments and count, stores the return value in `thread->result` (read later by `push_result`), and advances `pc`.

## Threads

`x3_gSbThreadTable` holds 32 thread records (`SB_THREAD_COUNT = 32`, `0x48` bytes each on the console). Each thread owns a dedicated 128-word operand stack (`x3_sbStacks[32][128]`), 128 parallel tag bytes (`x3_sbThreadTagBytes`, with one extra trailing byte so `x3_sbOpReturnValue` never reads out of bounds at a full stack), 8 jump slots (`x3_sbThreadSlotTables[32][8]`), and a 16-message ring queue (`x3_sbChains[32]`).

A thread is identified by its `(image, entryPc)` pair. `x3_sbThreadStart` claims the first record with `image == 0`, initializes its stack, tags, slots, and queue, sets `frame = 3`, `pc = entryPc`, and `sp = 0`, and inserts it into `x3_sbThreadRing`. `x3_sbStartImage` starts a thread at the entry offset stored in word 1 of the image's code table. `x3_sbThreadsSuspend` and `x3_sbThreadsResume` set or clear bit `0x80000000` (`SB_THREAD_SUSPENDED`) on every thread belonging to an image, which the field uses to pause buffer 0 across a battle ([field](field.md#from-the-field-into-a-battle-and-back)).

`x3_sbRunThreads` runs once per frame. It rebuilds `x3_sbThreadRing` from live entries in table order and runs each non-suspended thread via `x3_sbRunThread` until an instruction returns nonzero or the debugger halts the pass. Nothing preempts a thread between frames, so a loop that never yields stalls the game.

`x3_sbRunOpcode` fetches the opcode byte at `pc` and invokes `x3_sbOpHandlers[opcode]`. The handler's return value determines what happens next.

| Result | Meaning |
| --- | --- |
| `0` | The instruction completed and execution continues with the next instruction |
| `1` | The instruction is waiting: `pc` rewinds to the start of the instruction and `status` becomes `1`, so it runs again next frame |
| `2` | The thread ends its run for this frame and `pc` resets to `entryPc` |
| `3` | The thread yields: `pc` stays advanced and the thread stops for this frame |

`wait_frames` pops the frame count into `thread->wait[0]` on its first step (`status == 0`), returns `1`, and decrements `wait[0]` on subsequent frames until it reaches zero.

### The instruction set

There are 99 opcodes (`0` through `98`), named in `kOpNames` of `port/x3_script_debug.c`. Instruction byte lengths come from `x3_sbOpLengthTable`, except opcode `98` (`switch`), whose byte length is `caseCount * 8 + 6`. An opcode of `99` or above is fatal.

| Group | Opcodes |
| --- | --- |
| Control and arithmetic (`0`–`18`) | `nop`, `negate`, `add`, `sub`, `mul`, `div`, `mod`, `or`, `and`, `shr`, `shl`, `eq`, `gt`, `lt`, `ge`, `le`, `ne`, `lor`, `land` |
| Constants and typed literals (`19`–`40`) | Signed/unsigned 8-, 16-, and 32-bit immediates, `push_m1`, `push_0` through `push_8` (tag 1), `push_entry16`/`push_entry8` (tag 4), `push_null` (tag 0), `push_str16`/`push_str8` (tag 2), and `push_t3_16`/`push_t3_8` (tag 3) |
| Global and local loads (`41`–`60`) | 2-byte and 1-byte global loads (`41`–`50`) and local loads (`51`–`60`), five variants each carrying tags 1 through 5 |
| Stores (`61`–`64`) | `assign_global`, `assign_local`, `store_global_keep`, `store_local_keep` |
| Branches and calls (`65`–`72`) | `jump`, `jump_if_zero`, `jump_if_not_zero` (signed 16-bit big-endian byte offsets), `enter_frame`, `call16`, `call8`, `return`, `return_value` |
| Engine calls and threads (`73`–`78`) | `call_native16`, `call_native8`, `push_result`, `spawn`, `kill_thread`, `drop` |
| Computed-index loads (`79`–`88`) | Indexed global loads with tags 1 through 5 (`79`–`83`) and indexed local loads (`84`–`88`) |
| Time, messages, counters, switch (`89`–`98`) | `rewind`, `yield`, `wait_frames`, `send`, `receive`, `inc_global`, `inc_local`, `dec_global`, `dec_local`, `switch` |

Locals live on the operand stack starting at `thread->frame`. `enter_frame` pushes three header words and records the new frame base at local `-1`, which `call16` and `call8` activate while storing the return byte offset at local `-3`. `switch` reads a 1-byte case count, a 4-byte default relative offset, and sorted `(key, offset)` 8-byte big-endian pairs, resolving the branch by binary search. A stack overflow or underflow, a `pc` past the code limit, or an unhandled jump request calls `x3_sbFatal`, which notifies the debugger hook and halts in `sbStopForGood`.

### Messages and jump slots

`send` and `receive` pass 16-byte `SbMessage` records (`kind`, `sender`, `args[2]`) between threads of the same image. `send` copies four words from the image's global section (`x3_sbGlobalEntryGet`), stamps `sender` with the sending thread's `entryPc`, and appends the copy to the target thread's 16-entry ring queue. `receive` pops the next message into the given global offset and pushes `1`, or pushes `0` if the queue is empty. Engine code also delivers events to named threads via `x3_sbThreadEnqueueByName` (such as `mainLoop` and `think` in battles) and to place event handlers via `x3_sbEventMessagePost` (`sender = -1`).

Each thread has 8 jump slots (`SbSlot`: `key`, `target`, `low`, `high`). `x3_sbSlotJumpRequest` records `jumpKey` and `jumpPosition = thread->pc` and calls `x3_script_hook_jump_request`. Before the next instruction runs, `x3_sbSlotJump` searches the thread's slots for `jumpKey`. If found and `jumpPosition` lies within `[low, high]`, `pc` jumps to `target`. Two built-in keys are requested by the VM: key `1` (`SB_SLOT_KEY_ZERO_DIVIDE`) on division or remainder by zero (which also pushes `0`), and key `2` (`SB_SLOT_KEY_SKIP_OPERATION`) when an engine call receives fewer arguments than required or invalid native parameters. If no matching slot is installed for a requested key, `x3_sbSlotJump` calls `x3_sbFatal`.

## References

Original Episode III scripts and engine tables passed pointers to native objects inside 32-bit integer slots. On a 64-bit host, `port/x3_sb_ref.c` replaces those raw addresses with opaque 32-bit reference numbers starting at `0x40000000`, holding up to 1024 registered objects (`x3_sb_ref`, `x3_sb_deref`, `x3_sb_ref_reset`). Registering the same pointer twice returns the same reference number, and reaching the 1024-entry table limit triggers `ZDBG_LIMIT`.

`x3_sb_ref` is used in `SbImageHeader.library` to keep the file header at `0x2C` bytes, in `src/main/fieldAiSlots.c` and spawner modules (`actorChild.c`, `breakablePart.c`, `doorSpawner.c`, `treasureBoxSpawn.c`) to store actor references in 32-bit binding slots, in `src/ov02/battle_think.c` to pass command record pointers inside `SbMessage` words, and in `src/main/effectTestPages.c` for effect channel data.

## Where scripts run

- **The field.** `x3_gameSetupSceneMemory` loads the place script into buffer 0, `x3_gameSetupSceneNatives` registers all native owners, and `x3_gameStartSbImage` (or `x3_gameStartSbImageClearColor` for scene kind 6) links and starts buffer 0. `x3_gameLoopSceneUpdate` runs `x3_sbRunThreads` each frame while `LOOP_FLAG_RUN_SCRIPTS` is set ([field](field.md)).
- **Character battles.** `x3_gameStartPlaceMusic` loads the battle script into buffer 1. `x3_battleStepSceneScript` in `src/ov02/scene_load.c` links and starts it, and `x3_battleSceneLoop` in `src/ov02/battleMapRecord.c` calls `x3_sbRunThreads` every frame ([battle](battle.md#character-battles)).
- **E.S. battles.** `x3_roboScriptStart` in `src/ov02/robo_script.c` links and starts buffer 1 during `x3_roboBattleStartup`, and `x3_roboScriptRunThreads` drives `x3_sbRunThreads` during E.S. battle flow ([battle](battle.md#es-battles)).

Because `sb_vm.c` is compiled into the main program rather than an overlay, both the field and overlay 2 call the VM directly.

## What the module adds

### Hooks for the debugger and detectors

`include/x3_script_hooks.h` declares single-call hooks placed in `sb_vm.c` so the VM itself holds no debugger state: pass start (`x3_script_hook_pass`), pre-instruction (`x3_script_hook_step`), native begin and end (`x3_script_hook_native_begin`, `x3_script_hook_native_end`), thread start and end (`x3_script_hook_thread_start`, `x3_script_hook_thread_end`), jump request (`x3_script_hook_jump_request`), fatal error (`x3_script_hook_fatal`), and missing native (`x3_script_hook_native_missing`). These drive the script debugger (`port/x3_script_debug.c`), which connects to the base inspector ([script bytecode and script inspection](../base/bytecode.md)), and the problem detectors (`port/x3_detector_hooks.c`, `port/x3_detectors.c`: `x3.script.guard`, `x3.script.no_yield`, `x3.script.fatal`, `x3.script.wait`, and `x3.missing_native`, see [problems and reports](../base/problems-and-reports.md)).

### Guards

The VM turns division or remainder by zero into a jump request (key 1, pushing 0), checks argument counts on native calls (key 2), and safely skips unresolved native calls when bit 0 of `sbVmStateWord` allows missing imports. Every jump request is logged and counted through `x3.script.guard`.

### Flags a script touches

`port/x3_script_flags.c` scans every active script image's bytecode for calls to `runtime.getFlag` and `runtime.setFlag`, looking back up to 8 push instructions to recover constant flag numbers (bits 0–4095 and save flag bytes 4096–8191). The developer action `x3.script_flags` exposes these references to the debug tools ([debug tools](../base/debug.md)).

## Script strings in text tables

A mod edits the dialogue and battle text of Episode III scripts through CSV text tables (`text/scenes/<place>.csv` and `text/battles/<script>.csv`, see [text tables](../base/text-forms.md) and [text](text.md#text-tables)). Because Episode III stores strings directly inside each `.sb` image's string table rather than in a separate `SBL ` language file, `games/x3/convert/x3_text_forms.cpp` walks each script's bytecode to collect string indices passed to player-visible display calls (`talk.Msg`, `talk.Think`, `talk.Sys`, `talk.Sel`, `talk.EvtMsg`, `extalk.Msg`, `extalk.KeyWait`, `bat.msgOn`, `bat.msgOpen`, `robo.msgOpen`, and `robo.dispSkillName`) and rebuilds only the string table while keeping code, globals, names, and imports intact. Edited scripts must still fit within the resident buffers (81,920 bytes for a place script and 65,536 bytes for a battle script).

## Limits

- 32 threads, 128 operand words and 128 tag bytes per thread, 8 jump slots, and 16 queued messages per thread.
- 128 native owners and 1024 native methods.
- 1024 object reference numbers (`x3_sb_ref`).
- Resident script buffers of 81,920 bytes (place) and 65,536 bytes (battle).
- All VM arithmetic operates on 32-bit integers.

## How it is checked

`tests/test_x3_script_debug.c` builds byte-addressed big-endian SB images in memory and runs them directly on `sb_vm.c` without a window or disc data. It verifies breakpoint matching (by native, entry name, and byte position), mid-pass pausing and resumption across multiple threads, single-stepping, native call tracing, call stack and stack-word inspection, guard and no-yield reporting, flag scanning, and detector stepping.
