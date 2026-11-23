# Game memory

`zmem` provides the memory that game code allocates. It reserves one address range when the process starts, hands out memory from it through a general allocator whose allocations belong to named lifetime scopes, offers linear (bump) allocators for memory that is released all at once, and converts between pointers into the range and 32-bit references. The header is `base/include/zohar/zmem.h`, the implementation `base/runtime/zmem.cpp`.

The module exists because game code written for a 32-bit console stores addresses in 32-bit fields: in script machine values, in records on disc that point at each other once loaded, in structures whose layout the code relies on. On a 64-bit PC an ordinary pointer does not fit there. All three games ran on the same console and share that assumption, so the base solves it once. Every address in the range is the range base plus an offset that fits in 32 bits, and such a field holds that offset, a `zref`, instead of a pointer.

The other half of the module is about lifetimes. Game code does not free most of its memory piece by piece. It drops whole groups at known moments: when a scene ends, when a screen closes, when a code overlay is replaced. Scopes give those moments a name and make the drop one call. The program and the base's own services do not use `zmem`. They allocate with the C++ library as usual, outside the range.

[← Back to the index](README.md)

## The range

`zmem_reserve(range_size)` reserves the range. It is called once, as the very first step of a session in `app_run_session` (`app/session.cpp`), before anything else in the process takes address space. The program asks for `ZMEM_DEFAULT_RANGE`, 512 MiB. The size must lie between 1 MiB and 4 GiB minus 64 KiB, so that every offset fits in a `zref`, and it is rounded up to whole MiB. A second call returns `Z_ERROR_BUSY`, and a refusal by the system returns `Z_ERROR_OUT_OF_MEMORY`, which ends the session with a message to the user. `zmem_release` gives the range back and is meant for tests only. `zmem_range_base` and `zmem_range_size` tell where the range is.

Reserving is not allocating. The range is reserved with no access (`mmap` with `PROT_NONE` on Linux and macOS, `VirtualAlloc` with `MEM_RESERVE` on Windows), so it costs address space and nothing else. As allocations reach further into it, the allocator makes the memory up to the furthest allocation usable in steps of 1 MiB (`commit_to`). Memory made usable is never given back while the range lives. The game's working set grows to its high-water mark and stays there, which matches how the games used the console's fixed memory.

### A fixed place in every run

The range is asked for at one fixed address, 32 TiB (`kPreferredBase`, `1 << 45`), which lies inside the user address space of 64-bit Linux and Windows and above the shadow memory of the address sanitizer. On Linux the address is passed as a hint without the fixed flag, so the system takes it when it is free and chooses another place otherwise. On Windows the reservation is tried at that address first and anywhere after.

The reason is determinism. A deterministic run replays recorded input and must leave the same bytes in game memory every time, so that two runs can be compared by a hash ([automated runs](../guide/automated-runs.md)). Game records hold addresses of the range. When a later record reuses the same memory without clearing it, the bytes it does not write still hold parts of those old addresses. If the range lay at a different place in each run, those leftover bytes would differ, and nothing could tell them apart from real differences. With the range at the same place, they are the same.

The program's state hash (`hash_game_memory` in `app/session.cpp`) completes the picture. It reads every committed byte of the range and replaces each aligned 64-bit word that looks like a pointer: a pointer into the range becomes a marker plus its offset, any other user-space pointer becomes a fixed marker. Runtime structures that hold pointers to the C++ heap or to the program's code would otherwise make the hash differ from run to run with the system's address randomisation.

## Scopes

A scope is a named group of allocations that ends all at once. `zmem_scope_open(kind, name)` creates one, `zmem_scope_close(scope)` frees every allocation and every linear allocator in it and then the scope itself. The name appears in the Memory panel of the debug panels (the code calls them the overlay, `zdbg_overlay`) and in sanitizer reports.

The kind is a label of the lifetime the scope is meant for. The allocator treats every kind alike: the code that opens a scope decides when to close it.

| Kind | Meant for |
| --- | --- |
| `ZMEM_PROCESS` | Memory that lives as long as the process, such as a sound driver's working memory |
| `ZMEM_SESSION` | Memory for the whole session, such as a game's work area |
| `ZMEM_SCENE` | Data of the current scene or place, released when it changes |
| `ZMEM_SCREEN` | Pictures and buffers of one screen, such as a title screen or a menu |
| `ZMEM_OVERLAY` | Memory that belongs to one code overlay and goes when the overlay is replaced |
| `ZMEM_FRAME` | Memory for the length of one frame |

For example, Episode I opens one `ZMEM_OVERLAY` scope per code overlay it loads, a `ZMEM_SESSION` scope for its work area and `ZMEM_SCREEN` scopes for the pictures of its title and menu screens. [Start-up, the frame and code overlays](../x1/start-up-and-code-overlays.md) describes how its memory maps onto scopes.

### Limits

`zmem_scope_set_limit(scope, bytes)` gives a scope a logical limit, usually the size the original had for that memory. A limit is never enforced. The first allocation that takes the scope's live bytes above it logs a warning on the `mem` channel and reports a limit (`ZDBG_KIND_LIMIT`, see [logging](logging.md)), and the allocation succeeds. Setting the limit again arms the report again.

The design follows from what a port needs. On the console, exceeding a buffer meant a crash or corrupted data. On a PC it would be wrong to fail where the original would have worked by luck, and equally wrong to hide that the game went past what the original had room for. A report that does not stop the game shows the overrun to a developer and in the run report, and lets the play go on.

## The allocator

`zmem_alloc(scope, size, align, tag)` allocates `size` bytes in a scope. `align` is a power of two up to 4096, or 0 for the default of 16. The tag is a short name kept for inspection and sanitizer reports. The call returns null when the range is full or the alignment is invalid, and a full range also logs an error. `zmem_free(p)` frees one allocation early, and `p` must be exactly what `zmem_alloc` returned.

The allocator is a best-fit allocator over 16-byte granules. It keeps two indexes: free runs by size (`free_by_size`) to find the smallest run that fits, and every block, used or free, by offset (`blocks`) to merge a freed block with free neighbours. Both indexes are ordinary C++ containers outside the range. This is a deliberate choice for code that was written for a machine without memory protection. An allocation has exactly the size asked for, rounded up to the granule, with no header in front of it. A game buffer that runs past its end lands in the next allocation or in free space, never in the allocator's bookkeeping, so it cannot corrupt the heap and make an unrelated allocation fail later.

The first 4096 bytes of the range are never handed out, so offset 0 is free to mean the null reference and a null `zref` never points at real data.

Three properties hold for every allocation:

- Memory is zero when it is handed out. Game code that relied on cleared memory at fixed addresses keeps working.
- Freed memory is filled with the byte `0xDD` in builds without `NDEBUG` and in sanitizer builds, so a use after free reads an obvious pattern instead of plausible old data.
- With the same sequence of calls, the allocator returns the same offsets. Together with the fixed base address, this makes the layout of game memory reproducible.

Two calls answer questions about any pointer into a live allocation: `zmem_block_size(p)` gives the size that was asked for and `zmem_block_base(p)` the start of the allocation. Both give 0 or null for a pointer that lies in no live allocation. Game code that receives an interior pointer and needs its whole buffer uses them. `zmem_set_free_hook` installs a function that sees every freed allocation before its memory is reused. It is part of the interface for tools and tests, and the program installs none.

## Linear allocators

A linear allocator hands out memory by moving a pointer forward and is reset to an earlier mark as a whole. That is how much game code manages its working memory: remember where the free space starts, allocate as needed, and put the pointer back when the work is done. `zmem_linear_create(scope, initial, tag)` creates one in a scope, `zmem_linear_alloc(l, size, align)` allocates, `zmem_linear_mark(l)` returns the current position and `zmem_linear_reset(l, mark)` frees everything allocated after a mark.

A linear allocator grows in chunks. The first chunk has at least `initial` bytes and never less than 4096. When an allocation does not fit, a new chunk at least twice the size of the previous one is taken from the scope as an ordinary allocation aligned to 4096. Earlier chunks never move, so pointers into them stay valid as the allocator grows. A mark counts the bytes used over all chunks. A reset frees the whole chunks that start at or after the mark and clears the cut part of the chunk that holds it, so the next allocation again gets zeroed memory. A reset to the start of an allocator that has more than one chunk frees them all, and the next allocation takes one chunk large enough for everything they held: memory that is filled and reset over and over, such as the records of each frame, then stays in one chunk instead of taking, clearing and freeing another one every round. Closing the scope frees the linear allocator with everything else.

For example, Episode I uses a linear allocator for the heap of its script machine and another for the per-frame records of its model drawing.

## References

`zref` is a `uint32_t` offset from the range base, with 0 meaning null. `zref_from_ptr(p)` converts a pointer into the range to its offset and reports a broken invariant (`ZDBG_KIND_INVARIANT`) and returns 0 for a pointer outside the range. `zref_to_ptr(r)` adds the offset to the base without any check, because it sits on hot paths of game code. A wrong `zref` therefore points somewhere inside the range, which the sanitizer build makes visible, rather than anywhere in the process.

A reference does not remember which scope it came from. Code that keeps a `zref` after its scope closed holds an offset into memory that may now belong to something else, exactly as a stale pointer would.

## Figures for inspection

`zmem_info` fills a `ZmemInfo` with the size of the range, the committed bytes, the live bytes, the high-water mark, the number of live blocks and the number of scopes. `zmem_scope_list` fills `ZmemScopeInfo` entries with each open scope's name, kind, live bytes, high-water mark, limit and block count, and returns the number of open scopes. The Memory panel draws these figures, the performance statistics report game memory from them, and the state hash uses the committed size to know how much to read.

## The sanitizer build

Under the address sanitizer (detected at compile time as `ZMEM_ASAN`) the range would otherwise be one large block of valid memory, and the sanitizer could see no overrun inside it. The allocator therefore tells the sanitizer what it knows:

- each block is followed by a poisoned guard of 32 bytes, and only the bytes that were asked for are addressable, so the rounding slack is poisoned too,
- linear allocations are separated by poisoned gaps of 16 bytes, and the unused part of a chunk stays poisoned until it is handed out,
- freed blocks stay poisoned in a quarantine of up to 64 MiB before they are reused, so a late use finds poisoned memory rather than a new owner's data.

When the sanitizer reports an address in the range, the allocator's report callback (`describe_report`) adds the tag of the block it falls in and whether the address lies inside the block, behind its end, in a freed block waiting in the quarantine or in free memory. That turns a bare address into a name a developer can search for.

## Rules

- Every function takes one global mutex and may be called from any thread. `zref_to_ptr` and `zref_from_ptr` take no lock.
- `zmem_free` of a pointer outside the range, or of a pointer that is not the start of a live allocation, is a broken invariant, which stops the program unless an assertion handler accepts it.
- The range is reserved once per process and stays at the same address for the life of the process. Pointers into it are stable.
- Committed memory is never returned to the system before `zmem_release`.

## How it is checked

Unit tests reserve a small range and exercise scopes, alignment, early frees and merging, references, limits and linear allocators, and in the sanitizer build the guards and the quarantine. A second test starts its own executable many times as child processes to check that the full default range can be reserved at the start of every process. The state hash of deterministic runs checks the reproducible layout in practice ([automated checks](../guide/checks.md)).
