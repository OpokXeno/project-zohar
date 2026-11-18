/* The step service, see zohar/zstep.h. */
#include "zohar/zstep.h"

#include <cmath>

namespace {

struct Step {
    uint32_t logic = 0;   /* millihertz */
    uint32_t picture = 0; /* millihertz, 0 for the logic rate */
    /* The phase in units of 1/den of a logic frame, 0 on a boundary. A rendered frame adds num. */
    uint32_t num = 1, den = 1;
    uint32_t phase = 0;
    bool unfixed = false;  /* zstep_set_measured */
    bool measured = false; /* the phase is in millionths (zstep_frame_begin_measured) */
    ZstepSpan span = {1, 1, 1};
    uint64_t frames = 0, ticks = 0;
};

Step g_step;

} // namespace

void zstep_set_rates(uint32_t logic_millihertz, uint32_t picture_millihertz) {
    Step &s = g_step;
    s.logic = logic_millihertz;
    s.picture = picture_millihertz;
    if (logic_millihertz == 0 || picture_millihertz <= logic_millihertz) {
        s.num = s.den = 1;
    } else {
        s.num = logic_millihertz;
        s.den = picture_millihertz;
    }
    s.phase = 0;
    s.measured = false;
    s.span = {1, 1, 1};
    s.frames = s.ticks = 0;
}

uint32_t zstep_logic_millihertz(void) {
    return g_step.logic;
}

uint32_t zstep_picture_millihertz(void) {
    return g_step.picture;
}

int zstep_active(void) {
    return g_step.num != g_step.den || g_step.unfixed;
}

void zstep_set_measured(int measured) {
    g_step.unfixed = measured != 0;
}

int zstep_measured(void) {
    return g_step.unfixed;
}

int zstep_next_ticks(void) {
    const Step &s = g_step;
    if (s.unfixed || s.measured)
        return 1;
    return s.phase == 0 || s.phase + s.num > s.den;
}

namespace {

/* A frame of num units, with the phase and the boundaries in units of 1/den of a logic frame. */
int begin(Step &s, uint32_t num, uint32_t den_units, ZstepPiece pieces[2]) {
    s.frames++;
    const float den = static_cast<float>(den_units);
    if (s.phase == 0) {
        /* The frame starts on a boundary. num <= den, so it does not reach the next one early. */
        pieces[0].dt = num == den_units ? 1.0f : static_cast<float>(num) / den;
        pieces[0].tick = 1;
        s.phase = num == den_units ? 0 : num;
        s.span = {num, den_units, 1};
        s.ticks++;
        return 1;
    }
    const uint32_t end = s.phase + num;
    if (end <= den_units) {
        pieces[0].dt = static_cast<float>(num) / den;
        pieces[0].tick = 0;
        s.phase = end == den_units ? 0 : end;
        s.span = {num, den_units, 0};
        return 1;
    }
    /* A boundary lies inside the frame. */
    pieces[0].dt = static_cast<float>(den_units - s.phase) / den;
    pieces[0].tick = 0;
    pieces[1].dt = static_cast<float>(end - den_units) / den;
    pieces[1].tick = 1;
    s.phase = end - den_units;
    s.span = {num, den_units, 1};
    s.ticks++;
    return 2;
}

const uint32_t kMeasuredUnits = 1000000;

} // namespace

int zstep_frame_begin(ZstepPiece pieces[2]) {
    Step &s = g_step;
    if (s.measured) {
        /* The phase was kept in millionths: bring it back to this rate's units. */
        s.phase = static_cast<uint32_t>(static_cast<uint64_t>(s.phase) * s.den / kMeasuredUnits);
        s.measured = false;
    }
    return begin(s, s.num, s.den, pieces);
}

int zstep_frame_begin_measured(uint32_t millionths, ZstepPiece pieces[2]) {
    Step &s = g_step;
    if (!s.measured) {
        s.phase = static_cast<uint32_t>(static_cast<uint64_t>(s.phase) * kMeasuredUnits / s.den);
        s.measured = true;
    }
    if (millionths < 1)
        millionths = 1;
    if (millionths > kMeasuredUnits)
        millionths = kMeasuredUnits;
    return begin(s, millionths, kMeasuredUnits, pieces);
}

void zstep_frame_whole(void) {
    Step &s = g_step;
    s.frames++;
    s.ticks++;
    s.phase = 0;
    s.measured = false;
    s.span = {1, 1, 1};
}

ZstepSpan zstep_frame_span(void) {
    return g_step.span;
}

uint64_t zstep_frames(void) {
    return g_step.frames;
}

uint64_t zstep_ticks(void) {
    return g_step.ticks;
}

float zstep_blend(float k, float dt) {
    if (dt == 1.0f)
        return k;
    /* A factor of 1 or more reaches or passes the target in one logic frame, and one of 0 or
     * less does not approach it: neither has a root to take. They act by their share. */
    if (!(k > 0.0f && k < 1.0f))
        return k * dt;
    return 1.0f - std::pow(1.0f - k, dt);
}

float zstep_decay(float k, float dt) {
    if (dt == 1.0f)
        return k;
    /* A factor of 0 or less has no root: the value goes its share of the way to it. */
    if (!(k > 0.0f))
        return 1.0f + (k - 1.0f) * dt;
    return std::pow(k, dt);
}

float zstep_fall(float v, float a, float dt) {
    if (dt == 1.0f)
        return v + a;
    return v * dt + a * dt * (dt + 1.0f) * 0.5f;
}
