/* The step service: how far a rendered frame advances the game.
 *
 * A game written for a fixed number of logic frames per second is shown at any higher rate by
 * letting each rendered frame advance it by a fraction dt of a logic frame, with 0 < dt <= 1.
 * Time is counted in logic frames. The position inside the current logic frame, the phase, is an
 * integer, so it never drifts.
 *
 * A rendered frame is advanced in one or two pieces. When the phase passes the start of a logic
 * frame inside the rendered frame, the frame is split there: one piece up to the boundary, one
 * piece from it. A piece that starts on a boundary carries tick.
 *
 * Game code is of two kinds. Continuous code advances by a piece's dt on every piece. Tick code
 * runs only on a piece with tick: once per logic frame, exactly on the boundary. A game moves its
 * systems from tick code to continuous code one at a time, and a loop of the game that knows
 * nothing of this service runs whole logic frames (zstep_frame_whole).
 *
 * At equal rates every frame is one piece with dt 1.0f and tick, so `x * dt` is x and the
 * helpers return the original constants: the arithmetic of the original rate is untouched.
 *
 * The service holds no lock: the cooperative threads of a game use it one at a time. */
#ifndef ZOHAR_ZSTEP_H
#define ZOHAR_ZSTEP_H

#include "zohar/zbase.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ZstepPiece {
    float dt; /* length in logic frames */
    int tick; /* 1: the piece starts on a logic frame boundary */
} ZstepPiece;

/* The length of the current rendered frame as a fraction of a logic frame. */
typedef struct ZstepSpan {
    uint32_t num, den; /* num / den logic frames, num <= den */
    int ticks;         /* logic frame boundaries inside the frame: 0 or 1 */
} ZstepSpan;

/* The logic rate of the game and the rate of rendered frames, in millihertz. A picture rate of 0
 * or below the logic rate means one rendered frame per logic frame. Starts the phase over. */
void zstep_set_rates(uint32_t logic_millihertz, uint32_t picture_millihertz);
uint32_t zstep_logic_millihertz(void);
/* The length of the game's logic frames from now on, num / den of the period of the logic rate
 * (1 / 1 at first), for a loop of the game whose logic frames last longer or shorter than the
 * others: a frame of three fields where the logic rate counts two is 3 / 2. The rendered frames
 * keep the picture rate, and a logic frame holds that many more or fewer of them. A change starts
 * the phase over; the counts of zstep_frames and zstep_ticks go on. */
void zstep_set_logic_length(uint32_t num, uint32_t den);
uint32_t zstep_picture_millihertz(void);
/* The length of a rendered frame of the picture rate, in millionths of a logic frame: 1000000
 * when rendered frames are logic frames. */
uint32_t zstep_frame_millionths(void);
/* 1 when rendered frames are shorter than logic frames. */
int zstep_active(void);
/* A picture rate that nothing fixes: the game measures each frame and begins it with
 * zstep_frame_begin_measured. */
void zstep_set_measured(int measured);
int zstep_measured(void);
/* 1 when the next frame of the picture rate holds a logic frame boundary. */
int zstep_next_ticks(void);

/* Begins a rendered frame of the picture rate and writes its pieces. Returns their count, 1 or 2. */
int zstep_frame_begin(ZstepPiece pieces[2]);
/* The same for a frame whose length was measured: millionths of a logic frame, taken as 1 to
 * 1000000. For a picture rate that nothing fixes. */
int zstep_frame_begin_measured(uint32_t millionths, ZstepPiece pieces[2]);
/* Begins a rendered frame that is one whole logic frame, for a loop that advances once per
 * logic frame. The phase returns to a boundary. */
void zstep_frame_whole(void);
/* The frame begun last. */
ZstepSpan zstep_frame_span(void);
/* Rendered frames and logic frames begun since the rates were set. */
uint64_t zstep_frames(void);
uint64_t zstep_ticks(void);

/* ---- Conversions of per-frame arithmetic to a piece of dt logic frames ----
 * Each returns the original constant unchanged at dt == 1. */

/* The factor of `x += (target - x) * k`: 1 - (1 - k)^dt. */
float zstep_blend(float k, float dt);
/* The factor of `x += f; x += (target - x) * k`, a spring that a force f acts on each logic frame:
 * the piece adds f * dt and pulls by k * dt / (1 - k + k * dt). The joint then rests where the
 * original's does, and lags as far behind a target that moves, at any dt. A k of 1 stays rigid. */
float zstep_spring(float k, float dt);
/* The factor of `v *= k`: k^dt. */
float zstep_decay(float k, float dt);
/* The distance that `v += a; p += v` covers in dt, so that the positions on logic frame
 * boundaries are the original's: v * dt + a * dt * (dt + 1) / 2. Add a * dt to v afterwards. */
float zstep_fall(float v, float a, float dt);

#ifdef __cplusplus
}
#endif

#endif
