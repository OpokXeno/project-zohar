/* The frame clock that follows the sound of a movie (engine/zgs_sound_clock.h). */
#include "engine/zgs_sound_clock.h"

#include "zohar/zp.h"
#include "zohar/zrt.h"

static struct {
    const void *owner; /* the movie the clock follows, or null */
    ZgsSoundClockBank bank;
    ZrtClockMode previous;
    uint64_t rendered;   /* the voice bank's frame count seen last */
    uint64_t changed_at; /* host time when that count changed */
    uint64_t asked_at;   /* host time of the last reading, 0 before the first */
    uint64_t first;      /* the frame count when the clock was taken */
    uint64_t last;       /* the value returned last */
} state;

/* Readings further apart than this, with no sound mixed between them, span a pause of the
 * program: the frames wait for the clock at least once a frame while a movie plays. */
#define PAUSE_GAP_NS 100000000ull

/* The time source of the frame clock: nanoseconds of sound mixed since the clock was taken,
 * carried on with the host's timer since the mixer's last block. It never runs backward:
 * when the sound device falls behind, the value waits for it. The time of a pause of the program
 * (the window lost the focus or is held by the system), while the sound outputs mix nothing, is
 * not carried on: else the frames would wait that long once the sound plays again, and the
 * picture would end behind the sound by the length of every pause. */
static uint64_t sound_clock_ns(void *user) {
    ZaBank *bank = state.bank != 0 ? state.bank() : 0;
    uint64_t now = zp_time_ns();
    uint64_t rendered = bank != 0 ? za_bank_frames_rendered(bank) : state.rendered;
    uint64_t value;

    (void)user;
    if (rendered == state.rendered && state.asked_at != 0 && now - state.asked_at > PAUSE_GAP_NS)
        state.changed_at += now - state.asked_at;
    state.asked_at = now;
    if (rendered != state.rendered) {
        state.rendered = rendered;
        state.changed_at = now;
    }
    value = (rendered - state.first) * 1000000000ull / ZA_OUTPUT_RATE + (now - state.changed_at);
    if (value < state.last)
        value = state.last;
    state.last = value;
    return value;
}

void zgs_sound_clock_follow(const void *owner, int follow, ZgsSoundClockBank bank) {
    ZaBank *voices = bank != 0 ? bank() : 0;

    if (follow) {
        if (state.owner != 0 || owner == 0 || voices == 0 || zrt_clock_mode() == ZRT_CLOCK_STEP)
            return;
        state.owner = owner;
        state.bank = bank;
        state.previous = zrt_clock_mode();
        state.first = state.rendered = za_bank_frames_rendered(voices);
        state.changed_at = zp_time_ns();
        state.asked_at = 0;
        state.last = 0;
        zrt_clock_set_audio_source(sound_clock_ns, 0);
        zrt_clock_set_mode(ZRT_CLOCK_AUDIO);
        return;
    }
    if (state.owner == 0 || (owner != 0 && owner != state.owner))
        return;
    state.owner = 0;
    /* The mode is given back unless somebody else changed it in the meantime. */
    if (zrt_clock_mode() == ZRT_CLOCK_AUDIO)
        zrt_clock_set_mode(state.previous);
    zrt_clock_set_audio_source(0, 0);
}

int zgs_sound_clock_following(void) {
    return state.owner != 0;
}
