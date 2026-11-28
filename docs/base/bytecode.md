# Script bytecode and script inspection

The games of the series keep their event logic out of their compiled program. Story scenes, the behaviour of each map and much of the game's flow are small programs in class files, the compiled form of Java classes, and each game carries a script machine that loads those classes and interprets their bytecode a little every frame. In Project Zohar that machine is part of each game module, because its threads, its object layout and its hundreds of native calls into the engine belong to one game. Two things around it are the same for every game, though: reading the bytecode as instructions, and showing a running machine to a developer. The base provides both.

`zbc` (header `base/include/zohar/zbc.h`, source `base/script/zbc.cpp`) decodes one instruction at a time and writes its operands as text. `zscript_inspect` (header `base/include/zohar/zscript_inspect.h`, source `base/infra/dbg/zdbg_script_panels.cpp`) is a table of functions that a game module fills with its machine's readers and controls. From that table the base builds three developer panels: the threads, a script debugger and a record of native calls. The script machine of Episode I and the way it uses both is described in [The script machine](../x1/script-machine.md).

[← Back to the index](README.md)

## Why the base decodes bytecode

A script machine needs no text form of its code, but people do. A developer who wants to know why a scene stalls needs the instruction the thread is at, and the instructions around it. An offline reader of the converted data needs listings of whole methods. Tools that scan scripts for a pattern need to step from one instruction to the next without running anything. Each of these readers would otherwise carry its own copy of the instruction table, and the copies would drift.

`zbc` is that shared table. Its users are:

| User | What it does with the decoder |
| --- | --- |
| `tools/zscript` | The offline script reader. It lists the classes and methods of the script volumes in a data pack and prints whole methods as instruction listings |
| The script debugger panel | Shows the instructions around a stopped thread's position, through the game's `disassemble` function |
| The script listings of mods | Write a class's code as a listing and find each mnemonic's opcode and operand kind for the assembler (`engine/convert/zgc_class_text.cpp`, [script listings](script-forms.md)) |
| Episode I's debug tools | Scan every method for calls that read or write story flags (`games/x1/port/x1_debug_flag_scripts.c`) and for calls that move to another scene (`games/x1/port/x1_debug_world.c`) |

Because the tool and the running program decode through the same function, a listing printed by `zscript` and the lines shown in the debugger look the same, down to the operand text.

The decoder does not run code, verify it or follow branches. Walking a method from start to end, or around a position, is the caller's work. It does not read class files either: the caller finds the code of a method and supplies the text of the class's constants.

## The instruction set

The scripts are compiled to a subset of the Java virtual machine instruction set. Every instruction starts with a one-byte opcode, and the opcode decides how many operand bytes follow and what they mean. All multi-byte operands are big-endian, as in any class file.

`zbc_decode(code, code_length, pc, out)` decodes the instruction at byte position `pc` into a `ZbcInstruction`. The structure holds the position, the opcode, the length in bytes, the mnemonic (`invokestatic`, `iload_1`), the operand kind and up to two operand values. It also carries two flags:

- `known` is false for an opcode the table does not have. Such a byte decodes with a length of 1 and no name, which matches what a machine does when it meets one: it steps over it.
- `implemented` says whether the interpreter has a case for the instruction. The values in the table are those of Episode I's interpreter, which has no 64-bit integers, no doubles, no exceptions and no monitors. The long and double instructions, the conversions to and from them, `athrow`, `monitorenter`, `monitorexit`, `multianewarray` and `i2b` are marked as not implemented. A game whose interpreter covers a different subset would need its own set of flags.

The operand kind (`ZbcOperand`) groups the instructions by the shape of what follows the opcode:

| Kind | Bytes after the opcode | The decoded value |
| --- | --- | --- |
| `ZBC_NONE` | none | 0 |
| `ZBC_LOCAL` | one unsigned byte, a local variable index | the index |
| `ZBC_BYTE`, `ZBC_SHORT` | a signed byte or a signed 16-bit value | the value |
| `ZBC_CONST1`, `ZBC_CONST2` | an index into the class's constant pool, one or two bytes | the index |
| `ZBC_BRANCH`, `ZBC_BRANCH4` | a signed 16-bit or 32-bit offset | the target position, not the offset |
| `ZBC_IINC` | a local index and a signed step | the index, with the step in `second` |
| `ZBC_ATYPE` | the element type of `newarray` | the type code |
| `ZBC_TABLE`, `ZBC_LOOKUP` | padding to a multiple of 4, then the switch's table | 0 |
| `ZBC_INTERFACE` | a constant index, a count and a zero byte | the index |
| `ZBC_MULTIARRAY` | a constant index and a dimension count | the index, with the dimensions in `second` |
| `ZBC_WIDE` | the widened instruction | 0 |

Branch targets are resolved during decoding because every reader wants them that way: a listing shows where a branch goes, and a scan that follows control flow needs the position.

### Switches and damaged data

The two switch instructions are the only ones whose length depends on their content. A `tableswitch` is padded to the next multiple of 4, then holds a default target, a low and a high key, and one 4-byte target per key. A `lookupswitch` holds a default target, a pair count and that many key and target pairs. `zbc_read_u32` reads one of those big-endian words for a caller that walks the table itself.

A method's code is shorter than 65536 bytes, so a switch that claims 65536 entries or more, or a table whose high key is below its low key, can only be damaged data. The decoder then gives the switch the length of its fixed part only and reads none of its entries. A listing of a damaged method stays readable and finite instead of jumping far past the code.

The same care applies at the end of the code. An instruction whose operands would pass `code_length` keeps the full length of its kind, but its operand values stay 0. The caller sees a short instruction at the end and can stop. The only byte the decoder reads without a check is the opcode at `pc` itself, which the caller guarantees to lie inside the code.

### The wide prefix

`wide` widens the next instruction's local index to 16 bits. The decoder gives it a length of 6 when it widens `iinc` and 4 otherwise, which is what the instruction set defines. Its operand text notes that the machine does not widen: Episode I's interpreter treats `wide` in its own way, which [The script machine](../x1/script-machine.md) describes. A reader of a listing should not take the decoded length as the interpreter's behaviour for this one instruction.

## Operand text

`zbc_operand_text(instruction, code, code_length, expand_tables, constant, user, text, size)` writes the operands of a decoded instruction as text. It follows the convention of `snprintf`: it writes at most `size` bytes with the terminator and returns the length the full text needs, so a call with a size of 0 measures it.

What it writes depends on the operand kind:

- a plain number for locals, immediates and branch targets, and `"2, -1"` for the local and step of `iinc`.
- `#N` followed by the constant's text for an index into the constant pool. The text comes from the caller through a `ZbcConstantText` function, which knows the class and writes a class name, a method reference such as `xeno/util/Runtime.jumpEvent(I)V`, a field or a number. Without such a function only `#N` is written.
- the element type name for `newarray` (`boolean`, `char`, `float`, `int` and so on), or the number for an unknown code.
- `"LOW to HIGH, default TARGET"` for a `tableswitch` and `"N pairs, default TARGET"` for a `lookupswitch`. With `expand_tables` every case follows on its own indented line as `KEY: TARGET`. The offline reader expands tables. The debugger panel does not, because it shows one line per instruction.

Each piece of text is formatted in a buffer of 1024 bytes before it is copied, so a single constant text longer than that is cut.

## Script inspection

The debug panels are the windows the program shows with F1. The code calls them the overlay (`zdbg_overlay`, `--overlay`), and their mechanism is described in [Debug panels](debug.md). A game that has a script machine wants the same three panels for it: which threads exist and what they wait for, a way to stop the machine and look inside a thread, and a record of what the scripts ask the engine to do. None of that depends on how a game lays out its threads, so the panels live in the base and read the machine through a table of functions.

### The table

A game module fills one `ZscriptInspect` and passes it to `zscript_inspect_register(prefix, table)` from the function that adds its debug content (`register_debug` of the game module interface, see [The game module interface](game-module.md)). The table is copied. Registering again replaces it, and the panels lose what they had seen.

The table's functions fall into groups:

| Group | Functions | What the game supplies |
| --- | --- | --- |
| Threads | `first_thread`, `next_thread`, `thread_valid`, `thread_info`, `frame_info` | A walk over the machine's threads, and for each one its kind, class, method, state and call stack |
| Code and data | `disassemble`, `frame_slots`, `slot_text` | Lines of the innermost frame's code around its position, and the frame's locals and operand stack as text |
| Errors | `error_count`, `last_error` | The reports of the machine's own guards since the start |
| Breakpoint and stop | `set_break`, `break_name`, `break_hits`, `stopped`, `stop`, `resume`, `step`, `stopped_thread` | A breakpoint by method name, and a hold on the machine |
| Native call record | `trace_enable`, `trace_total`, `trace_line`, `trace_clear`, `trace_kept`, `idle_calls` | A ring of the calls the scripts make into the engine, each as one line of text |

Two plain values complete it: `frames_per_second`, the game's logic rate, which turns ages counted in frames into seconds, and `user`, the pointer handed back to every function.

A thread is an opaque handle (`ZscriptThread`). The base only compares handles and hands them back. It never sees the layout of a thread, a frame or an object. Because of this, one set of panels can serve machines that differ in every detail: the game decides what a "kind" of thread is, how a class name matches a breakpoint and how a value on the operand stack is shown.

A thread's state is one of five (`ZscriptThreadState`): running, waiting (for frames, a window, an actor, a signal or another thread), idle (waiting to be started), done, or faulted, which means a guard of the machine stopped it. The game also gives the state as words, such as `sleeping 3/30 frames`, for the panel to show.

### The three panels

`zscript_inspect_register` adds three panels to the debug content registry, with ids built from the prefix (`x1.script_threads`, `x1.script_debugger` and `x1.script_calls` for Episode I). All three are developer panels in the scripts group. A game adds them to a layout of its own if it wants them opened together. Episode I adds a "scripts" layout with the three.

| Panel | Shows |
| --- | --- |
| Script threads | Every thread with its kind, class, method, state and how long it has been in that state. A details switch adds the call depth, the position in the code and the machine's flag word. The first lines count the threads by state and give the last error report |
| Script debugger | A breakpoint field, the stop, resume and one-frame step buttons, then the stopped or selected thread: its call stack, the instruction listing around its position, its locals and its operand stack |
| Script native calls | The native calls the scripts made, each with the game frame it was seen at. Calls the game module does not implement are highlighted. A filter, a pause of the view and a switch that hides idle calls help to read it |

The threads panel measures how long a thread has been in its state by remembering, for each thread it has seen, the state text and the frame it last changed. A thread that has not changed since the panel was opened shows "at least" before its age, because the panel cannot know how long the state lasted before it looked.

A stop holds only the script machine. No thread advances, but the rest of the game goes on drawing, animating and playing sound. The one-frame step lets every thread run one game frame and stops again. To hold the whole game the developer uses the speed controls of the debug panels instead. A stop takes effect between frames, so a thread that waits is shown inside the native call it waits in.

### Reading without changing the game

The panels must never change what the game does, otherwise a bug could vanish when someone looks at it. Every function of the table except the stop, the breakpoint and the record is a pure read. All calls happen on the main thread while the game's threads are parked, because the debug panels are drawn there.

The record of native calls is the one thing the panels switch on by themselves, because recording costs a little time on every call. The calls panel turns the record on when it is drawn and the "record" box is ticked. A check registered beside the panels (the detector `PREFIX.script_calls.record`, see [Problems, detectors, stand-ins and the run report](problems-and-reports.md)) runs on every turn of the program and turns the record off on the first turn the panel was not drawn. Closing the panel therefore stops the cost without the panel needing to know it was closed.

The panel copies new calls from the game's ring into its own list of 256 lines each time it is drawn. Scripts that wait make the same call every frame (in Episode I, `System.sleep`, `System.wait` and `Window.getSignal`), and those calls would push everything else out of the list. The game names them in `idle_calls`, and the panel leaves them out unless asked.

## Things to know before changing it

- The instruction table is built once, on the first call from any thread, as a function-local static object, which the language initialises under its own lock. After that every function of `zbc` is pure and may be called from any thread. `zbc` neither allocates nor logs.
- The `implemented` flags describe Episode I's interpreter. Changing that interpreter's coverage means changing the table, and a second game with another subset would need the flags moved out of the shared table.
- The operand text format is shared by the offline reader and the debugger. Tests and readers compare listings, so a change of format shows up in both places.
- The inspection table may grow, but every function must stay a read without side effects except the controls listed above. A panel that needs more from the machine should ask the game through a new function in the table, never through a cast of the thread handle.

## How it is checked

Unit tests decode hand-built code sequences (simple instructions, a constant through a caller's text function, branches, `iinc`, an unknown opcode, an instruction cut by the end of the code, a `tableswitch` in both text forms, a text buffer that is too small). The inspection panels are checked against a fake machine that the test builds, so they are exercised without game data.
