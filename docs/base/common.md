# Common definitions

`zbase.h` is the smallest module of the base and the one every other module stands on. It is a single header, `base/include/zohar/zbase.h`, with no source file. Every public header of the base includes it first. It gives all the base's interfaces the same three foundations: the standard integer and boolean types, the macros that let one header be compiled as both C and C++, and the error codes that functions return.

Those three things look small, but they fix the shape of the whole interface. The game code under `games/` is C. The base and the program under `app/` are C++. A header that both sides read must be valid C, must give C linkage to its functions when a C++ compiler reads it, and must agree on how a failure is reported. `zbase.h` settles each of these once.

[← Back to the index](README.md)

## Why the interface is C

The base is written in C++ because its implementation needs what C++ gives: containers, threads, atomics, RAII around file handles and locks. Its users are not all C++, though. A game module's code is C, compiled as C17 with GNU extensions. The program is C++ again.

The public headers are therefore plain C, and every function in them has C linkage. A C++ caller and a C caller see the same declarations and link against the same symbols in `zohar_base`. No C++ type crosses the interface: there are no classes, no references, no `std::string` and no exceptions. What a C++ implementation needs to keep behind the interface it keeps behind an opaque handle.

## What the header provides

The header includes `<stdbool.h>`, `<stddef.h>` and `<stdint.h>`. Any module header that includes `zbase.h` can therefore use `bool`, `size_t` and the fixed-width integer types without further includes, and so can every file that includes such a header.

| Name | Kind | Meaning |
| --- | --- | --- |
| `ZOHAR_EXTERN_C_BEGIN`, `ZOHAR_EXTERN_C_END` | macros | Open and close an `extern "C"` block when a C++ compiler reads the header. They expand to nothing in C |
| `ZOHAR_PRINTF(format_index, first_arg)` | macro | Marks a function that takes a `printf` format, so that GCC and Clang check the arguments against the format. It expands to nothing on other compilers |
| `ZError` | enum | The error codes of the base |

`ZOHAR_PRINTF` is used where a mistake would otherwise go unnoticed until a log line prints garbage, such as `zlog_write` in [logging](logging.md). The numbers are the positions of the format and of the first variable argument, counted from 1.

## Error codes

A function that returns `int` returns `Z_OK` or a negative `ZError`. That single rule means a caller can always test `result != Z_OK` or `result < 0` without looking up what a particular function does. A function that returns a count or a state instead says so in its own header. `zfs_job_poll`, for example, returns 0 while a read runs, 1 when it is done and a negative error when it failed ([files](files.md)).

The codes are few on purpose. They say what kind of failure happened, so that a caller can choose a reaction (try another file, refuse the data, report to the user). The detail of what went wrong goes to the log, written by the module that saw it.

| Code | Value | What it means across the base |
| --- | --- | --- |
| `Z_OK` | 0 | Success |
| `Z_ERROR_GENERIC` | -1 | A failure with no better code, such as a platform library that does not start at all |
| `Z_ERROR_INVALID_ARGUMENT` | -2 | A wrong argument: a setter called on an option of another type, a pack with two entries of the same key and tag |
| `Z_ERROR_NOT_FOUND` | -3 | A file, key, entry or path that does not exist |
| `Z_ERROR_IO` | -4 | A read or write of the operating system failed |
| `Z_ERROR_FORMAT` | -5 | Data in the wrong format: a file that is not TOML, a pack with a wrong magic, a value text an option does not take |
| `Z_ERROR_OUT_OF_MEMORY` | -6 | The system refused memory, such as the address range for game memory |
| `Z_ERROR_UNSUPPORTED` | -7 | Something the build or the system does not have: an unknown container version, no native window handle |
| `Z_ERROR_RANGE` | -8 | A value or a read outside the allowed range |
| `Z_ERROR_CORRUPT` | -9 | Data of the right format that fails a check, such as a damaged pack index or a chunk that does not expand to its size |
| `Z_ERROR_BUSY` | -10 | A resource in use or an operation stopped early: a second reservation of game memory, a cancelled read |

Two codes are easy to confuse when adding a check. `FORMAT` says "this is not the kind of file I expected" and usually means the user pointed at the wrong file. `CORRUPT` says "this is the right kind of file, and it is damaged" and usually means a broken download, a disk fault or an interrupted write. The program's messages treat the two differently: a mod that fails with `Z_ERROR_FORMAT` is logged as "not a folder or a pack", one that fails with `Z_ERROR_CORRUPT` as "damaged" (`zmod_mount`, `base/services/mod/zmod.cpp`).

## Conventions every header follows

`zbase.h` states only the error rule in code. The other conventions of the base live in its headers and are kept by every module. Someone adding a module or a function should follow them.

**Names.** Every public name starts with its module's prefix: `zmem_alloc`, `ZmemScope`, `ZMEM_DEFAULT_RANGE`. Functions and variables are lower case with underscores, types are in mixed case, constants and enum values are upper case. The prefix doubles as the header name, so `zfs_open` is declared in `zohar/zfs.h`.

**Handles.** An object that the base owns is an opaque structure declared as `typedef struct X X` in the header and defined only in the source. The caller holds a pointer and passes it back. It cannot see or depend on the fields, so the implementation can change them freely. `ZcfgOption`, `ZfsFile` and `ZrtCoop` are examples.

**Plain structures.** Data that the caller fills or reads is a plain C structure with documented fields: `ZpWindowDesc`, `ZmemInfo`, `ZGameModule`. A structure that may grow is filled by the caller starting from all zeros (`= {}` in C++, `= {0}` in C), so that a field added later takes its zero default.

**Errors, not exceptions.** Errors cross the interface as return values only. No C++ exception leaves the base. A function that must also return a pointer returns null on failure and, where the reason matters, writes the error code through an out parameter (`zpk_open(path, &error)`).

**Threads.** Which threads may call a function is part of its contract and is written in its header, either for the whole module at the top or at the function. The usual pattern is that setup and anything touching the window is for the main thread, while queries and time functions may be called from anywhere. Each module's page repeats its rules.

**Ownership and lifetime.** The header says who owns what a function returns and how long it stays valid. Texts that a module returns either live for the process (`zstr_get`) or until a named event (`zcfg_get_string` until the next set of that option). Tables a caller hands in either must outlive the module (`zcfg_register_enum`'s names) or are copied (`zstr_add`). When a header says nothing, the caller keeps ownership of what it passes in.

**Assertions.** A broken rule of the interface that the base cannot recover from is an invariant assertion, which stops the program unless a handler accepts it. Exceeding a limit of the original game is a limit report and never stops it. Both are described in [logging](logging.md).

## How it is checked

`zbase.h` has no test of its own. Every test of the base includes it through the module headers, and the game module's C sources and tests compile the same headers as C, which checks that they stay valid C.
