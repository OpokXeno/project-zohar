# The script machine

The story of Episode II, its cut scenes and the behaviour of each place are not written in the game's compiled code. They are scripts that the game carries on the disc and runs on a small virtual machine of its own, called SB after the first bytes of its files. A script moves characters, opens message windows, sets story flags, starts battles and movies and jumps to the next place. The battle's enemy behaviour, the think data, is also run by the same machine. A script reaches the game through engine calls, functions of the game that a script image names and the machine binds by name when it links the image.

The machine is game code of Episode II in `games/x2/src/ov01/sb_vm.c`, with the engine calls in `sb_natives.c` and `sb_natives_unit.c` of the same folder and in the files of the main program that register their own groups. The module adds the guards and the reference numbers that a 64-bit PC needs, and a debugger. The script panels of the debug panels are a service of the base that any game's machine can feed ([script bytecode and script inspection](../base/bytecode.md)).

[← Back to the index](README.md)

## Images and libraries

A script is a file called an image. Its header starts with the four bytes `SB  ` (`0x20204253`). A second kind of file, a library, starts with `SBL ` (`0x204C4253`). The header is ten 32-bit words.

| Word | Content |
| --- | --- |
| magic | `SB  ` for an image, `SBL ` for a library |
| flags | `SB_IMAGE_LINKED` once the imports are resolved |
| entry | The code position where the image starts (for a library, the count of its keyed entries) |
| name count, import count | The number of names in the name table and of imports |
| code offset, global offset | Where the code and the global table start (for a library, the index array of its entries and their data) |
| keys | The library linked to this image, as a reference number |
| name offset, import offset | Where the name table and the import words start |

All offsets count from the start of the header. The code is a sequence of 16-bit halfwords, and the program counter counts halfwords from the start of the code. The name table lists entry points by name, which is how a message or the debugger finds a place in the code. The globals are one table of 32-bit words per image.

A library is a table of keyed entries: data blocks that the code of an image reads by key. In a place, the library is the language file of the place (`cf\<code>\scNNNNl`), which holds the strings that scripts show in message windows. In a battle it is the think data read behind the script. A key that names an entry has a tag in its high bits, and `x2_vmKeyedEntryGet` turns it into the address of the entry or into null for an untagged value.

### Linking

The imports of an image are pairs of names, an owner and a method, such as `talk` and a call of the message windows. `x2_sbLinkImage` looks up each pair in the machine's tables and rewrites the import index of every call instruction (`SB_OP_CALL_NATIVE`) into the number of the engine call: the owner's index in the high half and the method's index in the low half. An image that is linked once keeps the flag, and a second link returns at once. A library is linked to an image with `x2_sbLibraryLink`, which keeps the library as the image's keyed table.

The machine can be told to allow missing engine calls (`SB_FLAG_ALLOW_MISSING_NATIVES`). A call that is missing then has its instruction blanked out and the image links. Otherwise the link fails. In either case the detector `x2.missing_native` reports the missing pair ([debug tools](debug-tools.md#detectors)).

An image or a library without the right magic where the game needs one makes the game hang, as the original did.

## Engine calls

The engine calls are grouped by owner. A group is a table of method names and C functions, registered with `x2_sbNativeOwnerAdd(name, methods)` (up to 0x600 owners and 0x800 methods in all). The files of the main program that own a subsystem register their group. The game registers the groups again whenever it loads a place or comes back from a battle (`x2_scriptRegisterModules` in `src/main/uwamono_objx.c`).

| Owner | What its calls do |
| --- | --- |
| `runtime` | General services: music, sound effects and ADX streams, story movies, fog, light and map colour, flags (`getFlag`, `setFlag`), jumps to another place (`jumpCF`), messages, items, vibration, the player's parameters, elevators |
| `cfe` | The cut scene system: loads actors, maps, monitors, lights, effects and sound, sets keys on the timeline (camera, actors, fog, lights, screen effects, monitors, sound) and starts and ends frames |
| `camera` | Perspective, bank, shake, moves, locks and the camera of a cut scene |
| `objx`, `uwamono` | Map objects, the current actor and doors |
| `enepc` | Field enemies: draw flags, enemy data, algorithm and default motion |
| `ladder` | Ladders (`setLadder`, `setEntrance`) |
| `Samplefade` | Colour fades and fades in and out |
| `talk`, `g2path`, `seg` | Message windows and the interface elements of the field that `yg2path.c` and `ysegf.c` draw |
| `menu`, `math` | Entry points of the menus and arithmetic helpers |
| `bat` | The battle: positions, monster tables, think data, attack tables, units, effects, messages, music, fog and light |
| `samp`, `deb` | Small command groups that print text and read the pad |

Every engine call has the same C shape: it takes the running thread and returns a value, and a method that must wait also writes a status through a pointer. The thread's operand stack holds 32-bit words. The word just below the top is the argument count of the current call, and each argument owns an 8-byte slot below it with its value in the low word and a tag in the high word. A call reads an argument with `x2_vmArgGet(thread, n)` (1-based) and finds out whether the script left it out with `x2_vmArgTagIsZero`. A call that gets too few arguments requests a jump with the key `SB_JUMP_ARGUMENTS` and returns. Status 1 keeps the thread on the same instruction, so the call runs again at the next pass, which is how a call waits for a window or a camera move to end.

## Threads

A thread is a record of the table `sbThreadTable` (80 records), 0x40 bytes each: the program counter, the stack pointer and frame, a pending jump, the image it runs (its key), the entry it started at (its value), the operand stack, the jump slots, the message queue, a status word and four words of wait state. Each thread has its own operand stack of 128 words, a table of 8 jump slots and a queue of 16 messages, kept in arrays beside the table.

A thread is identified by its image and its start position. `x2_sbThreadStart` takes the first free record and starts it at an entry. `x2_sbStartImage` starts a thread at the image's own entry. Threads of one image can be suspended and resumed together, which the field does while a battle runs ([battle](battle.md)).

The machine runs once per frame. `x2_sbRunAll` walks the thread table in order and runs each thread that is in use and not suspended, until it yields or waits. The field loop calls it once per frame in the field, and the battle's scene loop calls it in a battle. Nothing runs between frames: a thread that loops without yielding holds the whole game.

`x2_sbStep` fetches the opcode at the program counter and runs its handler. The handler's result decides what follows.

| Result | Meaning |
| --- | --- |
| 0 | The instruction is done. The next one runs |
| 1 | The instruction is not done. The program counter goes back to it and the status marks a wait, so the thread runs it again next frame |
| 2 | The thread ends its run and its program counter returns to its entry |
| 3 | The thread yields. The program counter stays advanced and the thread's run ends for this frame |

A wait for a number of frames (`wait_frames`) stores the count in the first wait word on its first run and counts it down on the following ones.

### The instruction set

There are 46 opcodes, listed in `kOpNames` of `port/x2_script_debug.c`. An opcode past the last one is a fatal error. They fall into groups.

| Group | Opcodes |
| --- | --- |
| Arithmetic | `binary` with an operator word: add, subtract, multiply, divide, remainder, or, and, shifts, negate, the six comparisons and the logical or and and |
| Constants | `push` and its variants, and the `push_0` to `push_6` family that holds a constant in the opcode |
| Variables | `push_global`, `push_local`, the stores with and without keeping the value, the loads by computed index, and the increments and decrements of a global or a local |
| Control | `jump`, `jump_if_zero`, `jump_if_not_zero`, `switch` (a binary search over sorted value and target pairs), `enter_frame`, `call`, `return`, `return_value` |
| The game | `call_native` (the engine call), `spawn`, `kill_thread` |
| Time and messages | `end`, `yield`, `wait_frames`, `send`, `receive` |

Locals live in the operand stack from the frame index on. A call pushes a frame header with the return position and the saved frame. A stack overflow or underflow, a program counter past the code and a jump with no matching slot are fatal: the machine reports the thread and stops for good.

### Messages and jump slots

A thread can send another thread a message with `send`. The message is 16 bytes: a kind, the sender's value and two argument words. It goes into the target's ring queue of 16 messages, and `receive` takes the next one or pushes zero when there is none.

A jump slot is four words: a key, a target and a range of code positions. An engine call or an operation that meets a problem requests a jump with a key (`x2_sbSlotJumpRequest`). Before the next instruction, `x2_sbSlotJump` looks for the slot of the thread with that key. When the position of the request lies inside the slot's range, the program counter moves to the slot's target. Two keys are built in. `SB_JUMP_ZERO_DIVIDE` (key 1) is requested by a division or a remainder by zero, which also pushes 0. `SB_JUMP_ARGUMENTS` (key 2) is requested by an engine call with too few arguments. Without a slot for these two keys the thread goes on after the request. A request with another key and no slot is fatal. Each request is also reported to the debugger's hook, which counts it as a guard ([debug tools](debug-tools.md#detectors)).

## References

The original's scripts passed addresses of records as plain 32-bit integers, and the game's records held addresses. On a 64-bit host an address does not fit a script word. The module gives the machine reference numbers instead (`port/x2_sb_ref.c`): `x2_sb_ref(object)` returns a number for an object and `x2_sb_deref` returns the object for a number. The numbers start at `0x40000000`, so that a small number a script made up is not taken for one, and the table holds 1024 objects. An object that is registered twice gets the same number. The table is cleared with `x2_sb_ref_reset`, and a full table is reported as a reached limit (`ZDBG_LIMIT`).

The header's `keys` word is such a reference: the SBL library of an image is stored as a number, which keeps the header's size at ten 32-bit words, as in the file. An engine call that returns a unit to a script returns its reference. The camera range's anchor works the same way: an index below 4096 is a record of the map objects and a larger value is the reference of an actor.

## Where scripts run

- **The field.** `x2_mapSceneScriptLoad` initialises the machine, registers the engine calls, loads the place's image and library, links them and starts the image. The field loop runs `x2_sbRunAll` every frame in which the control word does not hold the machine ([field](field.md)).
- **A battle.** The battle's image and library are kept in `x2_gameLinks.resBuffer` and `imageEnd`. The first step of the battle's step chain links and starts them, and the battle's scene loop runs the machine ([battle](battle.md)).
- **The developers' test programs** that set up a place by hand start an image the same way (`src/main/ytachi_test.c`, `src/ov01/debug_entry.c`).

The machine and its engine calls live in overlay 1, and the field calls them from the main program. A call from the main program into overlay 1 is an ordinary call, because both are linked into the program.

## What the module adds

### Hooks for the debugger and the detectors

The machine makes single calls to the module at the places where a debugger or a detector needs to look or to hold, declared in `include/x2_script_hooks.h`: the start of a pass, the point before an instruction, around an engine call, at the start and end of a thread, at a jump request, at a fatal error and at a missing import. The machine itself keeps no state for them. [Debug tools of Episode II](debug-tools.md#the-script-debugger) describes the debugger.

### Guards

A guard is a rule of the machine that turns a fault of a script into a jump request: a division by zero requests a jump and pushes 0, and an engine call that gets too few arguments requests a jump. The module reports both when they happen.

### Flags a script touches

`port/x2_script_flags.c` reads the loaded images and works out which flags their code reads and writes, by looking back from each flag call at the constants pushed before it. The result serves the flags panel of the debug panels.

## The texts of the libraries in text tables

A mod changes what a place or a battle says through its text table, `text/scenes/<place>.csv` or `text/battles/<map>.csv` ([text tables](../base/text-forms.md), [text](text.md#text-tables)). The rows are the entries of the message library (`games/x2/convert/x2_text_forms.cpp`). Which entries are names is found from the image beside the library: for each engine call whose arguments the code pushes as constants (a value and its type for each argument, then their count), an entry passed to an argument that takes a name (`runtime.setNumber` 3, `runtime.mpeg2`, `adx`, `adxload`, `bgm` 1, `cfe.ldMt` 3, `ldMpDev` 2, `ldMnt` and `ldSnd` 1, `streamPlay`, `partsHide` and `partsShow` 2, `uwamono.setKowaremonoAll` 3) and to no other is a name and no row. The entry "NULL" that ends a list, empty entries and entries of font commands only are no rows either. The context of a row is the speaker in brackets at its start, the name `cfe.setMes` gives the line in its form of five arguments, or the engine call that shows it.

## Limits

- 80 threads, 128 words of operand stack for each, 8 jump slots and 16 queued messages for each.
- 1024 reference numbers.
- The arithmetic of the machine is on 32-bit integers.

## How it is checked

A test builds a small image in memory and runs it on the game's own machine without a window or game data. It covers breakpoints of every form, stops before the matching instruction, single steps, the record of engine calls, reading the machine's state, guards that fire and a thread that never yields ([debug tools](debug-tools.md#the-script-debugger)). Every automated run of a place also loads and runs a real image ([automated runs](automated-runs.md)).
