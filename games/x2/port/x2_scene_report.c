/* The end of the scene's event (end=1) of the run report, see x2_run_report.h.
 *
 * The file depends on the base library only, so that a test can drive it without the game. */
#include "x2_run_report.h"

#include "zohar/zgame.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"

static const char *const endNames[] = {
    [X2_SCENE_END_NONE] = "frames",     [X2_SCENE_END_JUMP] = "jump",   [X2_SCENE_END_BATTLE] = "battle",
    [X2_SCENE_END_CONTROL] = "control", [X2_SCENE_END_GAME_OVER] = "game_over",
    [X2_SCENE_END_TITLE] = "title",     [X2_SCENE_END_STALL] = "stall",
};

static int enabled;
static unsigned long frames;

static int endAsked;
static unsigned long endStall = 1800, endSettle = 60;
static int endReason;
static unsigned long endFrame;
static int endA, endB;

void x2_scene_report_enable(void) {
    enabled = 1;
}

void x2_scene_report_frame(int in_game) {
    (void)in_game;
    frames++;
}

void x2_run_report_end_setup(int stall_frames, int settle_frames) {
    endAsked = 1;
    if (stall_frames > 0)
        endStall = (unsigned long)stall_frames;
    if (settle_frames >= 0)
        endSettle = (unsigned long)settle_frames;
}

int x2_run_report_end_asked(void) {
    return endAsked && enabled && endReason == X2_SCENE_END_NONE;
}

unsigned long x2_scene_report_stall_frames(void) {
    return endStall;
}

unsigned long x2_scene_report_settle_frames(void) {
    return endSettle;
}

void x2_scene_report_end(int reason, int a, int b) {
    if (!endAsked || !enabled || endReason != X2_SCENE_END_NONE)
        return;
    endReason = reason;
    endFrame = frames;
    endA = a;
    endB = b;
    zlog_write(zlog_channel("x2"), ZLOG_INFO, "end=1: the event ended at frame %lu (%s)", frames, endNames[reason]);
    zrt_coop_request_exit(Z_EXIT_QUIT);
}

void x2_scene_report_write_end(ZreportWriter *w, unsigned long frames_now) {
    zreport_begin_object(w, "end", 0);
    zreport_int(w, "asked", endAsked);
    zreport_string(w, "reason", endNames[endReason]);
    zreport_uint(w, "frame", endReason != X2_SCENE_END_NONE ? endFrame : frames_now);
    switch (endReason) {
    case X2_SCENE_END_JUMP:
        zreport_int(w, "target", endA);
        zreport_stringf(w, "target_name", "cf%04d", endA % 10000);
        zreport_int(w, "entry_key", endB);
        break;
    case X2_SCENE_END_BATTLE:
        zreport_int(w, "encounter_record", endA);
        zreport_int(w, "encounter_target", endB);
        break;
    }
    zreport_uint(w, "stall_frames", endStall);
    zreport_uint(w, "settle_frames", endSettle);
    zreport_end_object(w);
}
