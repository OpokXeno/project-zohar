#ifndef INCLUDE_MAIN_XGL_CD_ARENA_H
#define INCLUDE_MAIN_XGL_CD_ARENA_H

#include "main/xgl_cd.h"

/* Functions of src/main/xgl_cd_arena.c that other files call. */

/* The CD arena: opened over a caller's buffer, or over memory GameResourceWorkAlloc hands out when the buffer is
 * null (size 0 then takes the default size). Buffers are carved from it in whole 2048-byte CD sectors. */
void x2_xglCdArenaOpen(void *buffer, long long size);
void x2_xglCdArenaClose(void);
/* The arena start address; 0 while no arena is open. */
unsigned char *x2_xglCdArenaGetStart(void);
/* Bump allocation of size bytes at the arena cursor. */
void *x2_xglCdSectorAlloc(int size);
/* Reserves size bytes in the arena as the buffer area xglCdBufferReserve hands out from and rewinds to. */
void x2_xglCdBufferAlloc(long long size);
void *x2_xglCdBufferReserve(long long size);
void *x2_xglCdBufferRewind(void);
void x2_xglCdBufferClear(void);
void x2_xglCdPendingReadsClear(void);
void x2_xglCdWaitIdle(void);
/* Reads a file with xglCdReadDoneCallback as completion callback; the kind/sub pair selects what that does. */
int x2_xglCdReadFileAsync(const char *name, void *buffer, unsigned char kind, unsigned char sub);

/* Play-time clock: the CD clock at the last sample, and the time elapsed since then added to the party play time. */
void x2_xglClockSampleDayTime(void);
void x2_xglClockAccumulate(void);
/* Turns a duration clock (xglClockUInt2DayTime: day, hour, minute, second) into hours (clamped at 99:59:59), minutes
 * and seconds for display: the days count as 24 hours each. */
void x2_PartyTimeDispChange(XglClock *playTime);

/* The 16-bit tick counter xglTickAdvance advances (xgl_tick.c reads and clears it). */
extern int x2_xglTickCounter;
/* Per-frame upkeep: advances the tick counter and runs the vibration engine. */
void x2_xglTickAdvance(void);
/* 1 when CIRCLE (CROSS) is newly pressed and no other button is held. */
x2_s64 x2_padCirclePressedAlone(void);
int x2_padCrossPressedAlone(void);
/* Mode 1 doubles the tick scale (saving the old one), mode 0 restores it. */
void x2_pxyTickScaleDoubleOverride(int mode);
/* The width of text as xglFontGetStringWidth measures it. */
int x2_xglFontGetTextWidth(const char *text);

/* Callbacks run in order by xglCallbackQueueRun; a null entry empties the queue. */
void x2_xglCallbackQueueAdd(void (*entry)(void));
void x2_xglCallbackQueueRun(void);
int x2_xglCallbackQueuePending(void);

#endif /* INCLUDE_MAIN_XGL_CD_ARENA_H */
