# The script machine

The story of Episode I, its cutscenes and the behaviour of each place are not written in the game's compiled code. They are scripts: class files in the format of the Java virtual machine, which the game carries in script volumes on the disc and runs on a small virtual machine of its own. A script moves characters, opens message windows, sets story flags, starts battles and movies and jumps to the next scene. It reaches the engine through native methods, functions of the game that a script class declares and the machine binds by name.

The machine, its loader and the natives are game code of Episode I in `games/x1/src/main`. The game module adds the guards and the memory that a 64-bit PC needs (scripts hold 32-bit references), the engine records that scripts reference, and a debugger. The script panels of the debug panels are a service of the base that any game's machine can feed (see [script bytecode and script inspection](../base/bytecode.md)).

[← Back to the index](README.md)

## What the machine is

The machine implements the part of the Java virtual machine that the game's scripts use: classes, objects, arrays, strings, 32-bit integers and floats, static and virtual calls. It has no 64-bit `long` or `double` arithmetic, no exceptions, no monitors and no garbage collector. Memory comes from a bump heap with marks: a scene's classes and objects are allocated above a mark and dropped together when the scene ends and the mark is popped.

Some terms used below, for a reader new to such machines. A class file holds a constant pool (a table of the names, numbers and strings the class refers to), its fields and its methods. A method's code is bytecode, a sequence of small instructions that push and pop values on an operand stack. A descriptor is the compact text that gives a method's parameter and result types. A dispatch table lists a class's virtual methods, so that a call on an object finds the right method of its class.

The machine's parts and their files under `games/x1/src/main`:

| Part | Files | Role |
| --- | --- | --- |
| Class database and loader | `init_class_db.c`, `get_method_signature_class.c`, `string_utf_get_hash.c` | Finds a class in the loaded script volumes, reads its class file, resolves pool references, interns constant strings |
| Linker and natives | `find_native_method.c` | Links classes, builds dispatch tables, creates objects and arrays, binds native methods |
| Interpreter | `init_vm.c` | Runs bytecode on a thread (`x1_virtualMachine`) |
| Heap | `xheap.c` | The script heap with marks |
| Threads | `jthread.c` | The per-frame walk over script threads and their waits |
| Interface for the engine | `jni.c` | Threads, calls, class volumes and strings for the rest of the game, named after the usual native interface (`x1_JNI_*`) |
| Scenes and loading | `script.c`, `scene_1.c`, `stage_1.c` | Loading the script of a map or event, building `Scene` and `Stage` objects, calling script methods from C |
| Natives | `runtime.c` and the files of each subsystem | The native table and the functions behind it |
| Story flags | `xgl_flags.c` | The packed flags in the save block |

## Script volumes and the class database

A script volume (`.evt`) is an archive of class files. The class database `x1_classDB` has slots that each hold one loaded volume, and a class is looked up in slot order. The game uses four of them. Slot 0 holds `data\system.evt` and slot 1 `data\base.evt`, the two library volumes that `x1_SCRIPT_init` loads once and keeps for the session. Slots 2 and 3 hold the script of the current scene and of the next one.

A field map's script is named after the map and loaded when the map is entered (`disp_on.c` calls `x1_SCRIPT_load` and `x1_SCRIPT_exec`). An event scene's script is named by the `script` command of the scene resource script (`res_get_path.c` calls `x1_SCRIPT_load2` and `x1_SCRIPT_exec2`). Either way the new volume goes into the slot that is not current, and then the slots switch, so the old scene's classes stay valid until the new ones are ready. Beside each volume the loader reads its motion pack (`.fpk`) and file archive (`.arc`), which hold the motions and small files that the scene's scripts name.

The files are read through the file layer's service thread: `readFileImage` in `script.c` sizes a buffer from the file, queues the read and lets the calling thread sleep frame by frame until it is done (see [files and resources](files-and-resources.md)).

## Threads and the frame

A script thread (`JThread` in `include/main/jni.h`) is a record in the script heap with its call frames and operand stack behind it. Its kind says what object it runs for (`SYSTEM`, `CHR`, `STAGE`, `SCENE`, `DEFAULT`, `UNIT`), and every character, unit or stage that a script gives a peer gets a thread of its own. The machine keeps a default thread, a stage thread and two event threads (`x1_defaultVM`, `x1_stageVM`, `x1_evtVM`), and scripts create more through the `Thread` class.

Threads are cooperative. `x1_SCRIPT_update` runs once per logic frame, from the field loop's free control and event modes (see [field and maps](field.md)). It calls `x1_JTHREAD_cntl`, which walks the thread list and runs every runnable thread until it returns or a native suspends it. A thread suspends to wait for something:

| Wait | Ends when |
| --- | --- |
| frames | a number of frames has passed |
| thread | another thread is done |
| component | a window component (a message, a choice) reached its end state, usually the player's answer |
| actor idle, signal | an actor finished its motion or reached a signal its script sets |
| game | the game state clears a flag |

`x1_JTHREAD_waitFor` checks these each frame. Nothing runs between frames: a thread that loops without waiting holds the whole game.

```mermaid
sequenceDiagram
    participant L as Field loop
    participant M as Thread walk
    participant T as Script thread
    participant N as Native
    L->>M: x1_SCRIPT_update, once per frame
    M->>T: run until it returns or waits
    T->>N: Chr.moveTo, Window.open, Runtime.jumpCF ...
    N-->>T: result, or suspend the thread
    M->>M: after the walk, run a pending reset (scene jump)
    M-->>L: back to the loop
```

### Scene jumps

A native that changes the scene (`Runtime.jumpCF`, `Runtime.jumpEvent`, the event exit) cannot reset the machine while its own thread is running on it. It stores a function in `x1_jthreadResetFunc` and blocks its thread for good. When `x1_JTHREAD_cntl` finishes its walk, with no script call left on the C stack, it calls that function. The function stops streams and movies, fades the music out, stores the new scene id and entrance in `GameLoopState`, resets the machine and loads the new scene's resources (`x1_Java_xeno_util_Runtime_jump_sub` in `runtime.c`).

`Runtime.jumpEvent` is declared with one integer parameter but reads the entrance from the operand stack slot above it, as the game always did. A negative value there keeps the current entrance.

## How scripts drive the game

### Scenes, stages and their objects

Scripts build their world from objects of two library classes, `Scene` and `Stage`. `x1_SCENE_instance` (`scene_1.c`) creates the object of each field a `Scene` declares, runs its constructor and `init()`, and links it back to its parent. `x1_STAGE_instance` (`stage_1.c`) does the same for a `Stage`, whose event camera member is `cam0`. A scene runs under an observer task (`x1_sceneObserver`) that builds the stage object and its thread on the first run, and fades out and resets once the event is over.

A script object that stands for something in the world (a character, an enemy, a map unit, a map object, an effect, the stage) gets an engine record through `Toolkit.getPeer` (`toolkit.c`). The record is the object's peer: an actor of the actor table, a map unit record, an effect scheduler. The object's `peer` field refers to it, and the natives of the class follow that field to the record.

### Natives

Natives are grouped by class. The table `x1_default_native` in `runtime.c` maps binding names to C functions, and the functions live in the file of the subsystem they drive: `chr.c` for characters, `unit.c` for map units, `camera.c` for cameras, `effect.c` for effects, `window.c` and `menu_2.c` for windows and menus, `sound.c`, `movie.c`, `light.c`, `playcontrol.c` for time charts, `runtime.c` for the general services (flags, party, items, money, mail, jumps, battles, movies), and a few more for math, input, threads and strings.

Every native has the same C type, `VMNativeFunction` in `include/main/find_native_method.h`:

```c
typedef void (*VMNativeFunction)(struct JThread *thread, union VMSlot *arguments, union VMSlot *result);
```

The arguments arrive as 4-byte slots, the receiver first for an instance method. A native reads each slot as its descriptor says (`arguments[1].i`, `.f`, or `x1_slotRef` for an object), takes objects through helpers such as `x1_JNI_objectFromRef` and strings through `x1_JNI_getStringUTF`, and writes its result into `result`. The binding name is built from the class, the method and the parameter part of the descriptor, for example `Java_xeno_util_Runtime_jumpEvent__I`, and the C function carries the same name with the prefix `x1_`.

### Calls from the engine into scripts

The engine calls script methods when something happens in the world, always through observer tasks of the field's task scheduler, so that a script call never runs in the middle of an engine update:

- `x1_CallMethod`, `x1_CallMethod_I` and `x1_CallMethod_II` call a named method of the stage, for example `EOB` after a won battle (see [battle](battle.md)).
- `x1_SCRIPT_execEntered` calls the stage's `entered` method when the player stands on a floor script triangle.
- `x1_SCRIPT_execTalkto` and `x1_SCRIPT_execTouchto` call a character's talk methods.
- The event triggers of a map call `KickEvent` with the trigger's number (`call_java_method.c`).

### Story flags

Story progress is a field of bits in the save block. `src/main/xgl_flags.c` stores and reads a field of 0 to 32 bits at any bit offset inside an area of 0x10000 bytes, across byte boundaries, with fixed-width shortcuts for the common sizes. Scripts reach it through `Runtime.getFlags` and `Runtime.setFlags`. A width of 32 gives a mask of 0, as the console's shift instruction did. The block's layout is in [the save block](save-block.md).

## What the game module adds and why

### References are 32-bit offsets

Bytecode sees the console's 32-bit layout. An object is the reference of its class's dispatch table followed by 4-byte field cells, an array has a 12-byte header, a string is an object whose first field refers to a value laid out like an array, and every operand and local is a 4-byte slot (`VMSlot`). On a PC a pointer is 8 bytes and would not fit in a slot. So every reference that bytecode can hold is a `zref`: an offset from the base of the game's memory range, 0 for null (see [game memory](../base/memory.md)). Slots are read and written only through `x1_slotRef`, `x1_slotSetRef` and `x1_slotSetPtr` (`include/main/init_vm.h`), and static assertions hold the sizes of the records that bytecode reads.

Records that only the machine and the natives read (classes, methods, dispatch tables, constant pools, interned names) keep real pointers. They are allocated in the script heap, so each also has a reference when one is needed.

### Memory of the machine

`games/x1/port/x1_script_mem.c` opens one session scope of game memory for the machine. The script heap of `xheap.c` is a growable linear allocator in it. The game asks for a heap of 256 KiB as on the console. Because the machine's own records hold 8-byte pointers on a PC and are larger, the module reports the console's limit only when the heap passes twice that size (`XHEAP_HOST_SCALE`), and the heap goes on growing. The images of script volumes are allocations of the same scope. Popping a mark cuts the thread list at the restored end and unlinks the strings and classes above the mark, so nothing reads released memory afterwards.

### Guards on references

The console trusted its scripts and its class files. The module checks a reference before it follows it. `x1_script_ref_check` says whether a reference is null, outside the game range, or not inside one live allocation (`include/x1_script_mem.h`). A failed check is a fault: it is counted, logged and reported as a problem of the module's guards (see [problems, detectors, stand-ins and the run report](../base/problems-and-reports.md)), and the interpreter stops the thread that used the bad reference. That thread is marked faulted and stays stopped, while the other threads and the game go on. The class reader stops at a class whose data runs past the end of its file, and member references are checked against the pool.

### Engine records that scripts reference

There are two kinds, described in `include/x1_script_mem.h`.

A native-backed object is an engine record whose first word is the class word of a script class: a window, a menu, an event camera, the time chart controller, the layout manager. Bytecode reads its fields directly, so it has to lie in the game range. `x1_script_record_alloc` gives such memory and `x1_JNI_bindRecord` writes the class word. Some of these were static records on the console. The time chart controller and the stage's peer block, for example, are allocated in the range when a script first asks for them.

A peer is a record that only natives follow: an actor, a map unit, a light. Those arrays live outside the game range on a PC, so a peer outside the range gets a handle: a small cell in the range that stands for the host record (`x1_script_peer_register`, 1024 cells). `games/x1/port/x1_script_peers.c` applies this to the three classes whose records stay in engine arrays: characters, map units and cameras. A handle of the wrong kind or a forgotten handle is reported and gives null, so the native does nothing. A `Camera` object is a small record in the range with the camera's number, and a number outside the eight studio cameras gives null after a report.

### Binding natives

On the console a native's address was written into the method record on its first call, and only the one built-in table was searched. The module keeps a list of registered tables (`x1_registerNativeTable`, up to eight) and stores an index into a table of bound functions in the method record. A method that no table names is marked missing, reported once by name on the log channel `x1.script`, and returns zero, where the console jumped to a null address.

`x1_setNativeHook` installs a hook that sees every native call before it runs, and each hook passes the call on to the one installed before it. Three users share the chain: the trace of native calls, the run report (which counts scripts, natives and calls to missing natives) and the detectors (which report each missing native as a problem). `x1_currentNativeMethod` names the native that is running, for reports.

### Console arithmetic

The interpreter computes what the console computed. Float division, addition, subtraction, multiplication and comparison follow the console's float rules (a division by zero gives the largest float with the sign of the quotient), float to integer conversion saturates, and integer division gives the console's results for a division by zero and for the smallest integer divided by -1, where a PC processor would trap. See [math](math.md).

### Limits that are checked

The call depth and the operand stack of a thread are checked in `x1_virtualMachine`. One frame past the thread's count still fits as on the console and is reported as a limit, a deeper call or a full stack stops the thread. Thread sizes above 0x7FFF and arrays above 0x100000 elements are refused. Story flag fields outside the flag area are refused and reported, where the console wrote outside the save block.

### Debugger and trace

`games/x1/port/x1_script_debug.c` reads the thread list and each thread's frames without side effects, and holds a breakpoint by method name (`Class.name` or `name`). `x1_SCRIPT_update` asks `x1_script_debug_hold` before it runs. A breakpoint is hit when a thread about to run has that method as its innermost frame, and the whole machine is then held between frames while the rest of the game goes on drawing. The debugger can stop, resume and step the machine by one update.

The trace of native calls keeps a ring of 256 entries, each with the binding name and the arguments decoded by their descriptor types, and prints a line such as `xeno/util/Runtime.jumpEvent(1010)`.

The module hands all of this to the base through `zscript_inspect_register` (`base/include/zohar/zscript_inspect.h`): a table of functions that list threads and frames, disassemble a method, show slots, set the breakpoint and read the trace. The base's script panels ("Script threads", "Script debugger" with a bytecode listing, "Script native calls") are drawn from that table, so another game's machine can register its own table and get the same panels. They are part of the debug panels, which are opened with F1 (the code calls them the overlay, `zdbg_overlay`). The module's own panel "Event and flags" (`x1_debug_panels.c`) shows the scene id, the mode, the current script class and the story flags that changed. See [script bytecode and script inspection](../base/bytecode.md) and [debug tools of Episode I](debug-tools.md).

The developers' own script debug menu (`x1_SCRIPT_debugMenu` in `script.c`, with script execution, background change, a cursor tool, light and wind editors and an event monitor) is part of the game. It opens with R3 on the field when the developers' tools are on, through the setting `game.x1.debug.menus` or the game argument `debug=1`, and the setting `game.x1.debug.english` shows its labels in English. The offline tool `tools/zscript` lists the classes of a converted script volume and the bytecode of their methods.

## Game arguments that reach the scripts

| Argument | Effect |
| --- | --- |
| `scene=ID[,ENTRANCE]` | The session starts as New Game in the scene ID, and that scene's script runs as it would after a jump. `cfNNNN` names a field place, `evNNNN` an event, a plain number the event id. `-1` as entrance keeps the stored one |
| `battle=...`, `terminal=1` | Without `scene=` they start in a fixed field scene, whose script runs first |
| `debug=1`, `debug=0` | The developers' tools, among them the script debug menu, on or off for one run |
| `end=1` | With a run report, ends the program when the scene's event ends. A stall is a span in which no native was called and no movie played |

The full list is in [automated runs of Episode I](automated-runs.md).

## The texts of the scripts in text tables

A mod changes what a scene says through its text table, `text/scenes/<volume>.csv` ([text tables](../base/text-forms.md), [translations](translations.md)). The rows are the string constants of the volume's classes that the game shows. Which those are is found from how the scripts use them (`games/x1/convert/x1_text_forms.cpp`): a graph of where references flow through the code of every method of the library volumes and of the scene's volume, from string constants through locals, parameters, results, fields, arrays and their elements and the StringBuffer that joins texts, to the arguments of the natives that draw text: `Window.print(String)`, `Window.print(String[], int)`, `Menu.addItem(String)` and `Menu.addQuery` with one text or an array. A call of a method reaches the method its owner or a super class declares and those of the classes below the owner. A constant that reaches one of those arguments is shown; names of files, motions and methods, and the debug output of `System.println`, are not. A constant the code never reads (an array of speeches stored in a field that no method loads) is not shown either. The methods of the developers' capture tool of the event scenes (`Capture_...`) are left out.

The id of a row is `<class>:<constant>`. Its context is the speaker of the last `/[label(Name)]` the method printed before it, until a `/[close()]`, or the class and method. A constant that holds only window tags (`/[waitkey(64)]/[close()]`) and spaces is no row; a label is one, with the context "speaker's name". An edited text becomes a new text constant at the end of its class's pool and its string constant points to it (`replace_literals` in `x1_script_volume.h`); the volume is written again in the layout of the game's volumes.

`tools/zscript` stays a reader for developers: its listings print positions and constant numbers for reading beside the debugger, and its `replace` command changes one string constant.

## Where the code is

| Folder or file | What it holds |
| --- | --- |
| `games/x1/src/main/init_vm.c`, `find_native_method.c`, `init_class_db.c`, `jthread.c`, `jni.c`, `xheap.c` | The machine |
| `games/x1/src/main/script.c`, `scene_1.c`, `stage_1.c`, `toolkit.c` | Loading scenes, script objects and peers |
| `games/x1/src/main/runtime.c` | The native table and the general natives |
| `games/x1/port/x1_script_mem.c`, `x1_script_peers.c` | Memory, guards, handles |
| `games/x1/port/x1_script_debug.c` | Debugger and the registration with the base's script panels |
| `games/x1/convert/x1_text_forms.cpp`, `x1_script_volume.cpp` | The texts the scripts show, as text tables for mods |

## How it is checked

Tests run the machine on the user's converted script volumes: classes, methods and strings compared with the offline reader, the native calls of the opening script in order, scene jumps, waits between threads, faulted threads that stay stopped, peer handles of every kind and the story flags at every width. See [automated checks](../guide/checks.md).
