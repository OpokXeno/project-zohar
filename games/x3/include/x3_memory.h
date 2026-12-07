/* The game memory of Episode III: where the port keeps the memory that the original reached
 * through fixed addresses.
 *
 * The original divided the console's 32 MiB by convention. Two parts of it are used through
 * fixed addresses written in the game's code, and the port gives each one area of the base's
 * game memory range (zohar/zmem.h), taken once for the session:
 *
 *   the fixed window   0x00980000 to 0x00A80000 (1 MiB): the menu pool (memPool.c), the field's
 *                      sound streams, the event viewer's read buffers, the battle's model and
 *                      face buffers, the effect package buffers and the other uses listed below
 *   upper memory       0x00E00000 to 0x02000000 (18 MiB): the pool of poolBlock.c during a
 *                      session, and plain scratch space at fixed addresses before it (the title's
 *                      pictures, the movie work area, the master sound bank)
 *
 * Code that used an address of one of these parts asks the accessor for the place that stands
 * for it: x3_memWindowAt(0x00990000) or x3_memUpperAt(0x00E00000). The original address stays
 * in the code as a named constant, so the layout of the original, which decides which uses may
 * overlap, stays the same. Both areas lie in the game memory range, so a 32-bit reference
 * (zref_from_ptr) of any place in them fits a 32-bit field of a script or a record.
 *
 * The packet buffers of the original (0x00B00000, two halves of 0x180000 bytes) are gone: the
 * frame services take the draws. The overlay slot (0x00A80000) holds code only.
 *
 * The scratchpad, the console's 16 KiB of fast memory at 0x70000000, was work memory shared by
 * convention between users that never run at the same moment. The port keeps one static block of
 * that size (x3_memScratchpad), and each user keeps its original offset in it. */
#ifndef X3_MEMORY_H
#define X3_MEMORY_H

#include <stddef.h>
#include <stdint.h>

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

/* The fixed window. */
#define X3_MEM_WINDOW_ADDRESS 0x00980000u
#define X3_MEM_WINDOW_SIZE 0x00100000u
#define X3_MEM_WINDOW_END (X3_MEM_WINDOW_ADDRESS + X3_MEM_WINDOW_SIZE)

/* Upper memory, the pool's region during a session. */
#define X3_MEM_UPPER_ADDRESS 0x00E00000u
#define X3_MEM_UPPER_SIZE 0x01200000u
#define X3_MEM_UPPER_END (X3_MEM_UPPER_ADDRESS + X3_MEM_UPPER_SIZE)

/* The scratchpad. */
#define X3_MEM_SCRATCHPAD_ADDRESS 0x70000000u
#define X3_MEM_SCRATCHPAD_SIZE 0x4000u

/* The original addresses of the uses of the fixed window (documentation/architecture/memory.md,
 * "The fixed window"), for the code that ports them. */
#define X3_WIN_MENU_POOL 0x00980000u          /* memPool of the menus, 1 MiB (0x10000 for the battle result) */
#define X3_WIN_MOVIE_LIST 0x00980000u         /* the line table and the rows of movieList.c */
#define X3_WIN_ITEM_SCRATCH 0x00980000u       /* the 1 MiB parts of a packed event file */
#define X3_WIN_CAPTION_PNG_WORK 0x00980000u   /* the PNG decoder's work area of the movie captions */
#define X3_WIN_MOVIE_COUNTER_ROWS 0x00980000u /* the files of the movie counters, 0x19800 bytes a row */
#define X3_WIN_EVENT_READ_0 0x00980000u       /* the event viewer's four read buffers */
#define X3_WIN_EVENT_READ_1 0x009C0000u
#define X3_WIN_EVENT_READ_2 0x00A00000u
#define X3_WIN_EVENT_READ_3 0x00A40000u
#define X3_WIN_STREAM_PATH 0x00980800u        /* the path of a field stream */
#define X3_WIN_STREAM_FOOTSTEP_NAME 0x00980C00u
#define X3_WIN_STREAM_FIRST 0x00990000u       /* the first field stream, up to 0x40800 bytes */
#define X3_WIN_STREAM_LOAD 0x009D8000u        /* the sound stream load buffer */
#define X3_WIN_MOVIE_RECORD 0x009FF800u       /* the record of the current movie */
#define X3_WIN_ACTION_MODEL 0x00980000u       /* the battle's action models (battle_model_load.c, robo.c) */
#define X3_WIN_ACTION_TEMPLATE 0x00A19000u
#define X3_WIN_SRS_FIXED_0 0x00A1C000u        /* the two fixed buffers of the effect package loader */
#define X3_WIN_SRS_FIXED_1 0x00A4E000u
#define X3_WIN_MINIGAME_SOUND 0x00A2E392u     /* the minigame's work buffer of sound source 0 */
#define X3_WIN_SYNOPSIS_PIXELS 0x00A40000u    /* the decoded picture of the synopsis overlay */
#define X3_WIN_STREAM_SECOND 0x00A50000u      /* the second field stream, up to 0x1E800 bytes */
#define X3_WIN_FACE_FILE_0 0x00A58000u        /* the face cut-ins of the battle (kaogura.c) */
#define X3_WIN_FACE_FILE_1 0x00A5BC00u
#define X3_WIN_FACE_DECODE_0 0x00A5F800u
#define X3_WIN_FACE_DECODE_1 0x00A6F800u
#define X3_WIN_SRS_RESOURCE 0x00A7C000u       /* an effect resource of the battle */
#define X3_WIN_SYSTEM_CNF 0x00A7F800u         /* system.cnf of the disc check, the face cut-ins' captions */

/* The original addresses of the uses of upper memory outside a pool. */
#define X3_UPPER_POOL 0x00E00000u             /* poolInit(0xE00000, 0x1200000) */
#define X3_UPPER_TITLE_ASSETS 0x00E00000u     /* the title's pictures */
#define X3_UPPER_MOVIE_WORK 0x01400000u       /* the movie work area of the title screen */
#define X3_UPPER_MASTER_BANK 0x01F00000u      /* the master sound bank at boot, the synopsis table */

/* Takes the areas, once for the session (InitializeSystem). The accessors take them as well
 * when they are called first. */
void x3_memInit(void);

/* The start of the fixed window, the place of an original address in it, and the place of an
 * offset from its start. An address outside the window reports once and gives null. */
uint8_t *x3_memWindow(void);
void *x3_memWindowAt(uint32_t originalAddress);
void *x3_memWindowOffset(uint32_t offset);

/* The start of upper memory and the place of an original address in it. An address outside it
 * reports once and gives null. */
uint8_t *x3_memUpper(void);
void *x3_memUpperAt(uint32_t originalAddress);

/* Whether a place lies in the window or in upper memory, and the bytes from it to the end of its
 * area (0 for a place in neither): for code that checks a size against the original's room. */
int x3_memInWindow(const void *place);
int x3_memInUpper(const void *place);
size_t x3_memRoomFrom(const void *place);

/* The original address that a place in the window or upper memory stands for, 0 for a place in
 * neither: for logs and debug panels only. */
uint32_t x3_memOriginalAddress(const void *place);

/* The scratchpad block, and the place of an offset in it. */
uint8_t *x3_memScratchpad(void);
void *x3_memScratchpadAt(uint32_t offset);

ZOHAR_EXTERN_C_END

#endif
