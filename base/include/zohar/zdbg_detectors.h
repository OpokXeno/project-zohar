/* The program's own detectors: checks that know nothing of a game and watch the frame clock, the
 * graphics card, the sound output, the memory of the process, the settings file and the main turn
 * (the hang watchdog, zrt_watchdog.h). Each reports through zdbg_problem (zdbg_problems.h), can be
 * switched off (zdbg_detector_set_enabled, the Detectors panel, the action base.detector) and
 * counts the times it fired. They only read: a run is the same with them on or off.
 *
 * The checks that measure real time (frame pacing, the sound output, the growth of the memory,
 * the hang reports) do not run in a deterministic run, whose times mean nothing.
 *
 * Main thread unless said otherwise. */
#ifndef ZOHAR_ZDBG_DETECTORS_H
#define ZOHAR_ZDBG_DETECTORS_H

#include "zohar/za_dev.h"
#include "zohar/zbase.h"
#include "zohar/zr_gpu.h"
#include "zohar/zrt.h"

ZOHAR_EXTERN_C_BEGIN

/* Where the detectors read. A null member takes the real source; the program gives the members
 * only it knows, and a test gives synthetic ones. */
typedef struct ZdbgDetectorInputs {
    void (*clock)(ZrtClockCounters *out);    /* zrt_clock_counters */
    bool (*sound_paced)(void);               /* the sound sets the frames' pace (a movie plays) */
    void (*uploads)(ZrGpuUploadTiming *out); /* zr_gpu_upload_timing */
    void (*sound)(ZaDevOutputCounters *out); /* za_dev_output_counters */
    uint64_t (*resident_bytes)(void);        /* the process's resident memory, 0 where unknown */
    /* The scene renderer: the items of the last frame kept on the processor because the card had
     * no room for them. */
    uint32_t (*kept_no_room)(void);
    /* The vertices and triangle decisions of the bit-exact comparison of the two vertex stages
     * that differed so far (0 unless the comparison runs). */
    uint64_t (*compare_differ)(void);
    /* The game's state in a short line ("field cf0210"); a change of it is a load. Null: none. */
    void (*state_text)(void *user, char *out, size_t size);
    /* The settings file: the result of its last write (Z_OK, an error, or Z_ERROR_NOT_FOUND
     * before the first) and the number of writes. Null: none. */
    int (*settings_write)(void *user, int *writes);
    void *user;
} ZdbgDetectorInputs;

/* Registers the detectors, the Detectors panel and the actions base.detector and
 * base.test_hang. Again: replaces the inputs and forgets what the detectors saw. */
void zdbg_base_detectors_register(const ZdbgDetectorInputs *inputs);

/* The figures behind the detectors' thresholds, for the tests and the panel's tooltips. */
enum {
    ZDBG_FRAME_WINDOW_S = 10,      /* frame.slow and frame.uneven count over this many seconds */
    ZDBG_FRAME_SLOW_COUNT = 5,     /* more than this many slow frames in the window */
    ZDBG_FRAME_LATE_COUNT = 10,    /* more than this many late frames whose work fitted */
    ZDBG_QUIET_AFTER_LOAD_S = 3,   /* silence after a change of the game's state or a clock restart */
    ZDBG_QUIET_AT_START_S = 5,     /* silence after the first turn */
    ZDBG_UPLOAD_MIN_BYTES = 1 << 18, /* a second with less timed upload than this says nothing */
    ZDBG_UPLOAD_SLOW_SECONDS = 3,  /* seconds in a row below ZR_GPU_SLOW_UPLOAD_MIB_S */
    ZDBG_SOUND_LATE_COUNT = 2,     /* more than this many dry gaps of the sound in the window */
    ZDBG_MEMORY_SAMPLE_S = 10,     /* the resident memory is read this often */
    ZDBG_MEMORY_WINDOW_S = 60,     /* the lowest reading of each such window is kept */
    ZDBG_MEMORY_WINDOWS = 6,       /* that many lowest readings, each higher than the one before */
    ZDBG_MEMORY_GROWTH_MIB = 32,   /* and at least this much higher from the first to the last */
    ZDBG_RENDER_REPORT_FRAMES = 300 /* render.no_room and render.compare_differs at most this often */
};

/* Starts the hang watchdog (zrt_watchdog.h) as the program uses it: a hang becomes the problem
 * "hang" while the detector of that name is on, the terminate and interrupt signals are kept as
 * requests to end, and, with watch_window, the window's close button too, looked for while a
 * round of the game's threads lasts longer than a second. report_hangs is false for a
 * deterministic run. Stop it with zrt_watchdog_stop. */
void zdbg_base_watchdog_start(bool report_hangs, bool watch_window);

/* Adds the detectors' interface strings (zdbg_register_strings calls it). */
void zdbg_detectors_register_strings(void);

ZOHAR_EXTERN_C_END

#endif
