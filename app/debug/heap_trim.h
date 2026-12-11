/* The return of the allocator's free memory to the system while the game runs.
 *
 * The C library's allocator keeps the memory a program frees for its next allocations and gives back
 * to the system only what lies at the end of its areas. After a load (a place or a battle entered,
 * whose predecessor's data was freed) much of a process's resident memory can be such free memory.
 * A thread of the program looks every few seconds at how much the allocator holds free and, past a
 * threshold, has it give the free pages back (malloc_trim). The game threads never wait for it but
 * for the moment the allocator's lock of an area is held. Only with the GNU C library; elsewhere it
 * does nothing. */
#ifndef ZOHAR_APP_HEAP_TRIM_H
#define ZOHAR_APP_HEAP_TRIM_H

struct HeapTrim;

/* Starts the thread. log is the log channel of its lines. */
HeapTrim *heap_trim_start(int log);
/* Stops the thread and frees it. Null does nothing. */
void heap_trim_stop(HeapTrim *trim);

#endif
