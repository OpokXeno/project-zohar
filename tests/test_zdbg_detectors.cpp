/* The program's detectors fed with synthetic figures, each in a case where it must report and in
 * one where it must stay quiet: frames slower than their time, frames shown at uneven times, slow
 * uploads to the graphics card, models kept on the processor, the comparison of the vertex
 * stages, the sound output running dry, memory that keeps growing, the settings file that cannot
 * be written. Also the silences (the start, a change of the game's state, a changed game speed,
 * a deterministic run) and the switch of each detector with its count. */
#include "strings/english.h"
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_detectors.h"
#include "zohar/zdbg_problems.h"
#include "ztest.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace {

const uint64_t kSecond = 1000000000ull;
const uint64_t kMiB = 1024ull * 1024ull;

/* ---- The synthetic sources ---- */

ZrtClockCounters g_clock;
ZrGpuUploadTiming g_uploads;
ZaDevOutputCounters g_sound;
uint64_t g_resident = 0;
uint32_t g_kept = 0;
uint64_t g_differ = 0;
char g_state[64] = "field cf0210";
int g_settings_result = Z_ERROR_NOT_FOUND, g_settings_writes = 0;
bool g_sound_paced = false;
uint32_t g_probe = 100; /* the upload probe at the device's creation, MiB/s */

void fake_clock(ZrtClockCounters *out) {
    *out = g_clock;
}
bool fake_sound_paced() {
    return g_sound_paced;
}
void fake_uploads(ZrGpuUploadTiming *out) {
    *out = g_uploads;
}
uint32_t fake_probe() {
    return g_probe;
}
void fake_sound(ZaDevOutputCounters *out) {
    *out = g_sound;
}
uint64_t fake_resident() {
    return g_resident;
}
uint32_t fake_kept() {
    return g_kept;
}
uint64_t fake_differ() {
    return g_differ;
}
void fake_state(void *, char *out, size_t size) {
    std::snprintf(out, size, "%s", g_state);
}
int fake_settings(void *, int *writes) {
    *writes = g_settings_writes;
    return g_settings_result;
}

/* The time and the frame of the synthetic run. */
uint64_t g_now = 0;
uint64_t g_frame = 0;
bool g_deterministic = false;

/* Starts a case: no problems, the detectors registered anew, the figures at rest. */
void fresh() {
    zdbg_content_clear();
    zdbg_problems_clear();
    g_clock = {};
    g_clock.speed_percent = ZRT_SPEED_NORMAL;
    g_clock.last_budget_us = 33366;
    g_uploads = {};
    g_probe = 100;
    g_sound = {};
    g_resident = 0;
    g_kept = 0;
    g_differ = 0;
    std::snprintf(g_state, sizeof(g_state), "field cf0210");
    g_settings_result = Z_ERROR_NOT_FOUND;
    g_settings_writes = 0;
    g_sound_paced = false;
    g_now = 1000 * kSecond;
    g_frame = 0;
    g_deterministic = false;
    ZdbgDetectorInputs in = {};
    in.clock = fake_clock;
    in.sound_paced = fake_sound_paced;
    in.uploads = fake_uploads;
    in.upload_probe = fake_probe;
    in.sound = fake_sound;
    in.resident_bytes = fake_resident;
    in.kept_no_room = fake_kept;
    in.compare_differ = fake_differ;
    in.state_text = fake_state;
    in.settings_write = fake_settings;
    zdbg_base_detectors_register(&in);
}

/* One main turn after the given time: one logic frame of 33 ms of work. */
void turn(uint32_t work_us = 5000) {
    g_now += 33366667ull;
    g_frame++;
    g_clock.frames++;
    g_clock.last_work_us = work_us;
    ZdbgDetectorContext c = {};
    c.frame = g_frame;
    c.now_ns = g_now;
    c.deterministic = g_deterministic;
    zdbg_detectors_run(&c);
}

/* Turns for the given seconds. */
void turns_for(double seconds) {
    int n = static_cast<int>(seconds * 30);
    for (int i = 0; i < n; i++)
        turn();
}

int count_of(const char *id) {
    for (int i = 0; i < zdbg_problem_id_count(); i++) {
        ZdbgProblemInfo info;
        if (zdbg_problem_info(i, &info) && !std::strcmp(info.id, id))
            return info.count;
    }
    return 0;
}

/* The first detail of a problem id, empty when it was not reported. */
std::string detail_of(const char *id) {
    char text[512] = "";
    for (int i = 0; i < zdbg_problem_id_count(); i++) {
        ZdbgProblemInfo info;
        if (zdbg_problem_info(i, &info) && !std::strcmp(info.id, id) && zdbg_problem_detail(i, 0, text, sizeof(text), nullptr))
            return text;
    }
    return "";
}

ZdbgSeverity severity_of(const char *id) {
    for (int i = 0; i < zdbg_problem_id_count(); i++) {
        ZdbgProblemInfo info;
        if (zdbg_problem_info(i, &info) && !std::strcmp(info.id, id))
            return info.severity;
    }
    return ZDBG_NOTE;
}

uint64_t fired_of(const char *id) {
    for (int i = 0; i < zdbg_detector_count(); i++) {
        ZdbgDetectorInfo info;
        if (zdbg_detector_info(i, &info) && !std::strcmp(info.id, id))
            return info.fired;
    }
    return 0;
}

/* n slow frames, one per turn: their work took longer than their time. */
void slow_frames(int n) {
    for (int i = 0; i < n; i++) {
        g_clock.slow_frames++;
        g_clock.late_frames++;
        turn(52000);
    }
}

/* n frames that began late although their work fitted. */
void late_frames(int n) {
    for (int i = 0; i < n; i++) {
        g_clock.late_frames++;
        turn();
    }
}

/* One second of uploads at a rate. */
void upload_second(uint64_t bytes, double mib_s) {
    g_uploads.writes += 4;
    g_uploads.bytes += bytes;
    g_uploads.ns += static_cast<uint64_t>(static_cast<double>(bytes) / kMiB / mib_s * 1e9);
    turns_for(1.0);
}

} // namespace

int main() {
    lang_english_register();

    /* ---- Every detector is listed, on, with nothing found ---- */
    fresh();
    ZTEST_CHECK_EQ(zdbg_detector_count(), 10);
    for (int i = 0; i < zdbg_detector_count(); i++) {
        ZdbgDetectorInfo info;
        ZTEST_CHECK(zdbg_detector_info(i, &info));
        ZTEST_CHECK(info.enabled);
        ZTEST_CHECK_EQ(info.fired, 0);
    }

    /* ---- frame.slow ---- */
    fresh();
    turns_for(6); /* past the silence of the start */
    slow_frames(5);
    turns_for(12);
    slow_frames(5); /* five in ten seconds, twice: not more than five */
    turns_for(12);
    ZTEST_CHECK_EQ(count_of("frame.slow"), 0);
    slow_frames(6);
    ZTEST_CHECK_EQ(count_of("frame.slow"), 1);
    ZTEST_CHECK_EQ(fired_of("frame.slow"), 1);
    ZTEST_CHECK_EQ(count_of("frame.uneven"), 0); /* slow frames are not pacing faults */
    /* A run that stays slow: one report per ten seconds, not one every few frames. */
    for (int i = 0; i < 30; i++)
        slow_frames(1);
    ZTEST_CHECK_EQ(count_of("frame.slow"), 1);
    turns_for(10);
    slow_frames(6);
    ZTEST_CHECK_EQ(count_of("frame.slow"), 2);
    /* Spread over more than ten seconds: quiet. */
    fresh();
    turns_for(6);
    for (int i = 0; i < 8; i++) {
        slow_frames(1);
        turns_for(2.5);
    }
    ZTEST_CHECK_EQ(count_of("frame.slow"), 0);
    /* During the first seconds, the seconds after a change of the game's state, a changed game
     * speed and a movie: quiet. */
    fresh();
    slow_frames(8);
    ZTEST_CHECK_EQ(count_of("frame.slow"), 0);
    turns_for(6);
    std::snprintf(g_state, sizeof(g_state), "battle 1.1");
    turns_for(0.4); /* the state is read a few times a second */
    slow_frames(8);
    ZTEST_CHECK_EQ(count_of("frame.slow"), 0);
    turns_for(4);
    g_clock.speed_percent = 200;
    slow_frames(8);
    ZTEST_CHECK_EQ(count_of("frame.slow"), 0);
    g_clock.speed_percent = ZRT_SPEED_NORMAL;
    turns_for(4);
    g_sound_paced = true;
    slow_frames(8);
    ZTEST_CHECK_EQ(count_of("frame.slow"), 0);
    g_sound_paced = false;
    turns_for(4);
    slow_frames(8); /* and afterwards it judges again */
    ZTEST_CHECK_EQ(count_of("frame.slow"), 1);
    /* A deterministic run: never. */
    fresh();
    g_deterministic = true;
    turns_for(6);
    slow_frames(20);
    late_frames(20);
    ZTEST_CHECK_EQ(count_of("frame.slow"), 0);
    ZTEST_CHECK_EQ(count_of("frame.uneven"), 0);
    /* Switched off: never, and on again it reports. */
    fresh();
    turns_for(6);
    ZTEST_CHECK_EQ(zdbg_detector_set_enabled("frame.slow", false), Z_OK);
    slow_frames(10);
    ZTEST_CHECK_EQ(count_of("frame.slow"), 0);
    ZTEST_CHECK_EQ(zdbg_detector_set_enabled("frame.slow", true), Z_OK);
    turns_for(1);
    slow_frames(10);
    ZTEST_CHECK_EQ(count_of("frame.slow"), 1);
    ZTEST_CHECK_EQ(zdbg_detector_set_enabled("no.such", true), Z_ERROR_NOT_FOUND);

    /* ---- frame.uneven ---- */
    fresh();
    turns_for(6);
    late_frames(10);
    ZTEST_CHECK_EQ(count_of("frame.uneven"), 0);
    turns_for(12);
    late_frames(11);
    ZTEST_CHECK_EQ(count_of("frame.uneven"), 1);
    ZTEST_CHECK_EQ(fired_of("frame.uneven"), 1);

    /* ---- gpu.slow_upload ---- */
    fresh();
    turns_for(1);
    upload_second(8 * kMiB, 6000);
    upload_second(8 * kMiB, 100);
    upload_second(8 * kMiB, 100);
    upload_second(8 * kMiB, 6000); /* the run of slow seconds is broken */
    upload_second(8 * kMiB, 100);
    upload_second(8 * kMiB, 100);
    upload_second(128 * 1024, 5); /* too little sent to tell: neither breaks nor counts */
    ZTEST_CHECK_EQ(count_of("gpu.slow_upload"), 0);
    upload_second(8 * kMiB, 12); /* the third slow second in a row */
    ZTEST_CHECK_EQ(count_of("gpu.slow_upload"), 1);
    upload_second(8 * kMiB, 12);
    upload_second(8 * kMiB, 12);
    ZTEST_CHECK_EQ(count_of("gpu.slow_upload"), 1); /* once until it is fast again */
    ZTEST_CHECK_EQ(severity_of("gpu.slow_upload"), ZDBG_ERROR);
    /* The probe at the start was slow too: the cause is the upload memory, and it is said. */
    ZTEST_CHECK(detail_of("gpu.slow_upload").find("slow mappable window") != std::string::npos);
    ZTEST_CHECK(detail_of("gpu.slow_upload").find("100 MiB/s at the start") != std::string::npos);
    /* The same slow writes on a device whose upload memory was fast at its creation (the user's
     * session: 13 MiB/s while three other game processes drew on the card, after a probe of
     * 10,593 MiB/s): the writes waited. A warning that does not blame the upload memory. */
    fresh();
    g_probe = 10593;
    turns_for(1);
    for (int i = 0; i < 3; i++)
        upload_second(8 * kMiB, 13);
    ZTEST_CHECK_EQ(count_of("gpu.slow_upload"), 0);
    ZTEST_CHECK_EQ(count_of("gpu.upload_waits"), 1);
    ZTEST_CHECK_EQ(fired_of("gpu.slow_upload"), 1); /* one detector, either report */
    ZTEST_CHECK_EQ(severity_of("gpu.upload_waits"), ZDBG_WARNING);
    ZTEST_CHECK(detail_of("gpu.upload_waits").find("mappable") == std::string::npos);
    ZTEST_CHECK(detail_of("gpu.upload_waits").find("10593 MiB/s at the start") != std::string::npos);
    ZTEST_CHECK(detail_of("gpu.upload_waits").find("the writes waited") != std::string::npos);
    /* No device measured yet: no cause is named. */
    fresh();
    g_probe = 0;
    turns_for(1);
    for (int i = 0; i < 3; i++)
        upload_second(8 * kMiB, 13);
    ZTEST_CHECK_EQ(count_of("gpu.slow_upload"), 1);
    ZTEST_CHECK(detail_of("gpu.slow_upload").find("mappable") == std::string::npos);
    ZTEST_CHECK(detail_of("gpu.slow_upload").find("not known") != std::string::npos);
    /* It also works in a deterministic run: a run that crawls is worth knowing. */
    fresh();
    g_deterministic = true;
    turns_for(1);
    for (int i = 0; i < 3; i++)
        upload_second(8 * kMiB, 12);
    ZTEST_CHECK_EQ(count_of("gpu.slow_upload"), 1);

    /* ---- render.no_room ---- */
    fresh();
    turns_for(2);
    ZTEST_CHECK_EQ(count_of("render.no_room"), 0);
    g_kept = 3;
    turn();
    turn();
    ZTEST_CHECK_EQ(count_of("render.no_room"), 1); /* at most once per 300 frames */
    for (int i = 0; i < ZDBG_RENDER_REPORT_FRAMES; i++)
        turn();
    ZTEST_CHECK_EQ(count_of("render.no_room"), 2);
    ZTEST_CHECK_EQ(fired_of("render.no_room"), 2);

    /* ---- render.compare_differs ---- */
    fresh();
    turns_for(3);
    ZTEST_CHECK_EQ(count_of("render.compare_differs"), 0);
    g_differ = 12;
    turns_for(2);
    ZTEST_CHECK_EQ(count_of("render.compare_differs"), 1);

    /* ---- audio.output_dry ---- */
    fresh();
    turns_for(6);
    g_sound.requests += 500;
    g_sound.late_requests += 2;
    g_sound.late_us += 4000;
    turns_for(12);
    ZTEST_CHECK_EQ(count_of("audio.output_dry"), 0);
    g_sound.late_requests += 3;
    g_sound.late_us += 9000;
    turn();
    ZTEST_CHECK_EQ(count_of("audio.output_dry"), 1);
    /* While the window has lost the focus (the outputs are paused): quiet. */
    fresh();
    turns_for(6);
    {
        ZdbgDetectorContext c = {};
        g_sound.late_requests += 10;
        c.frame = ++g_frame;
        c.now_ns = g_now += kSecond / 30;
        c.unfocused = true;
        zdbg_detectors_run(&c);
    }
    turn();
    ZTEST_CHECK_EQ(count_of("audio.output_dry"), 0);

    /* ---- memory.growth ---- */
    /* Growing steadily, 2 MiB every ten seconds: the lowest reading of each minute grows. */
    fresh();
    g_resident = 400 * kMiB;
    for (int i = 0; i < 9 * 6 && count_of("memory.growth") == 0; i++) {
        g_resident += 2 * kMiB;
        turns_for(10);
    }
    ZTEST_CHECK_EQ(count_of("memory.growth"), 1);
    /* Up and down by a scene's worth with a higher top each time, but back to the same low: quiet. */
    fresh();
    g_resident = 400 * kMiB;
    for (int i = 0; i < 12 * 6; i++) {
        g_resident = (i % 6 == 0) ? 400 * kMiB : 400 * kMiB + static_cast<uint64_t>(i) * 3 * kMiB;
        turns_for(10);
    }
    ZTEST_CHECK_EQ(count_of("memory.growth"), 0);
    /* Growing a little, less than the limit in six minutes: quiet. */
    fresh();
    g_resident = 400 * kMiB;
    for (int i = 0; i < 12 * 6; i++) {
        g_resident += kMiB / 4;
        turns_for(10);
    }
    ZTEST_CHECK_EQ(count_of("memory.growth"), 0);

    /* ---- save.settings ---- */
    fresh();
    turns_for(2);
    g_settings_result = Z_OK;
    g_settings_writes = 1;
    turns_for(2);
    ZTEST_CHECK_EQ(count_of("save.settings"), 0);
    g_settings_result = Z_ERROR_IO;
    g_settings_writes = 2;
    turns_for(2);
    g_settings_writes = 3;
    turns_for(2);
    ZTEST_CHECK_EQ(count_of("save.settings"), 1); /* the same failure once */
    ZTEST_CHECK_EQ(fired_of("save.settings"), 1);

    /* ---- The switches from the any-thread side ---- */
    fresh();
    ZTEST_CHECK(zdbg_detector_enabled("gpu.error"));
    zdbg_detector_set_enabled("gpu.error", false);
    ZTEST_CHECK(!zdbg_detector_enabled("gpu.error"));
    ZTEST_CHECK(zdbg_detector_enabled("not.registered"));
    zdbg_detector_fired("hang");
    ZTEST_CHECK_EQ(fired_of("hang"), 1);

    ZTEST_END();
}
