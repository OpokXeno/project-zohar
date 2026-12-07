/* The end of the scene's event (end=1) of the run report, see x3_run_report.h.
 *
 * The file depends on the base library only, so that a test can drive it without the game. */
#include "x3_scene_report.h"

#include "zohar/zgame.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"

static const char *const endNames[] = {
    [X3_SCENE_END_NONE] = "frames",   [X3_SCENE_END_JUMP] = "jump",   [X3_SCENE_END_BATTLE] = "battle",
    [X3_SCENE_END_CONTROL] = "control", [X3_SCENE_END_ABORT] = "abort", [X3_SCENE_END_TITLE] = "title",
    [X3_SCENE_END_STALL] = "stall",
};

static int enabled;
static unsigned long frames;

static int endAsked;
static unsigned long endStall = 1800, endSettle = 60;
static int endReason;
static unsigned long endFrame;
static int endA, endB;

void x3_scene_report_enable(void) {
    enabled = 1;
}

void x3_scene_report_frame(int in_game) {
    (void)in_game;
    frames++;
}

void x3_run_report_end_setup(int stall_frames, int settle_frames) {
    endAsked = 1;
    if (stall_frames > 0)
        endStall = (unsigned long)stall_frames;
    if (settle_frames >= 0)
        endSettle = (unsigned long)settle_frames;
}

int x3_run_report_end_asked(void) {
    return endAsked && enabled && endReason == X3_SCENE_END_NONE;
}

unsigned long x3_scene_report_stall_frames(void) {
    return endStall;
}

unsigned long x3_scene_report_settle_frames(void) {
    return endSettle;
}

void x3_scene_report_end(int reason, int a, int b) {
    if (!endAsked || !enabled || endReason != X3_SCENE_END_NONE)
        return;
    endReason = reason;
    endFrame = frames;
    endA = a;
    endB = b;
    zlog_write(zlog_channel("x3"), ZLOG_INFO, "end=1: the event ended at frame %lu (%s)", frames, endNames[reason]);
    zrt_coop_request_exit(Z_EXIT_QUIT);
}

void x3_scene_report_write_end(ZreportWriter *w, unsigned long frames_now) {
    zreport_begin_object(w, "end", 0);
    zreport_int(w, "asked", endAsked);
    zreport_string(w, "reason", endNames[endReason]);
    zreport_uint(w, "frame", endReason != X3_SCENE_END_NONE ? endFrame : frames_now);
    if (endReason == X3_SCENE_END_JUMP) {
        zreport_int(w, "target", endA);
        zreport_stringf(w, "target_name", "%04d", endA % 10000);
        zreport_int(w, "entry_marker", endB);
    } else if (endReason == X3_SCENE_END_BATTLE && (endA != 0 || endB != 0)) {
        zreport_int(w, "encounter_param", endA);
        zreport_int(w, "encounter_mode", endB);
    }
    zreport_uint(w, "stall_frames", endStall);
    zreport_uint(w, "settle_frames", endSettle);
    zreport_end_object(w);
}
