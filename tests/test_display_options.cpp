/* The display options of the program: registration with descriptions, the settings file round
 * trip, command line overrides that do not reach the file, and the helpers behind them. */
#include "strings/english.h"
#include "display.h"
#include "zohar/zcfg.h"
#include "zohar/zlog.h"
#include "ztest.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace {

std::string read_file(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool contains(const std::string &text, const char *part) {
    return text.find(part) != std::string::npos;
}

} // namespace

int main(int argc, char **argv) {
    std::string path = std::string(argc > 1 ? argv[1] : ".") + "/test_display_options.toml";
    int log = zlog_channel("test");

    /* ---- Defaults: the game as the console showed it on a 4:3 display ---- */
    ZcfgRegistry *r = zcfg_registry_create();
    DisplayOptions o;
    display_register_options(r, &o);
    ZTEST_CHECK_EQ(zcfg_get_int(o.window_mode), ZP_WINDOWED);
    ZTEST_CHECK_EQ(zcfg_get_int(o.vsync), ZR_VSYNC_ON);
    ZTEST_CHECK(zcfg_get_bool(o.pause_unfocused));
    ZTEST_CHECK_EQ(zcfg_get_int(o.field_rate), DISPLAY_RATE_CONSOLE);
    ZTEST_CHECK_EQ(zcfg_get_int(o.scale), ZR_SCALE_FIT);
    ZTEST_CHECK_EQ(zcfg_get_int(o.integer_aspect), ZR_ASPECT_4_3);
    ZTEST_CHECK_EQ(zcfg_get_int(o.filter), ZR_PRESENT_NEAREST);
    ZTEST_CHECK_EQ(zcfg_get_int(o.line_blend), ZR_LINE_BLEND_OFF);
    ZTEST_CHECK_EQ(zcfg_get_int(o.hdr), ZR_HDR_OFF);
    ZTEST_CHECK(zcfg_get_float(o.hdr_paper_white) == 200.0f);
    ZTEST_CHECK_EQ(zcfg_get_int(o.tone_mapping), ZR_TONE_MAPPING_CLASSIC);
    ZTEST_CHECK_EQ(zcfg_get_int(o.materials), ZR_MATERIALS_CLASSIC);
    ZTEST_CHECK_EQ(zcfg_get_int(o.volumetric_light), ZR_VOLUMETRIC_OFF);
    ZTEST_CHECK_EQ(zcfg_get_int(o.dof), ZR_DOF_OFF);
    ZTEST_CHECK(!zcfg_get_bool(o.lens_flare));
    ZTEST_CHECK_EQ(zcfg_get_int(o.motion_blur), ZR_MOTION_BLUR_OFF);
    ZTEST_CHECK_EQ(zcfg_get_int(o.window_x), DISPLAY_CENTERED);
    float sdr_white = 0.0f, max_nits = 0.0f;
    ZTEST_CHECK(!zp_window_hdr_enabled(nullptr, &sdr_white, &max_nits));
    ZTEST_CHECK(sdr_white == 80.0f && max_nits == 80.0f);
    lang_english_register();
    int described = 0;
    for (int i = 0; i < zcfg_count(r); i++) {
        if (zcfg_description(zcfg_at(r, i)) && zcfg_description_key(zcfg_at(r, i)))
            described++;
    }
    ZTEST_CHECK_EQ(described, zcfg_count(r));
    /* Registering twice gives the same options. */
    DisplayOptions again;
    display_register_options(r, &again);
    ZTEST_CHECK(again.vsync == o.vsync);

    /* ---- The file lists every option with its description, values only where changed ---- */
    ZTEST_CHECK_EQ(zcfg_save(r, path.c_str()), Z_OK);
    std::string text = read_file(path);
    ZTEST_CHECK(contains(text, "# video.vsync = \"on\"\n"));
    ZTEST_CHECK(contains(text, "# video.scale = \"fit\"\n"));
    ZTEST_CHECK(contains(text, "One of: fit, integer, square-pixels, stretch."));
    ZTEST_CHECK(contains(text, "# Waits for the display's refresh"));
    ZTEST_CHECK(!contains(text, "\nvideo."));
    /* Every comment line fits the width. */
    std::istringstream lines(text);
    std::string line;
    size_t longest = 0;
    while (std::getline(lines, line))
        longest = line.size() > longest ? line.size() : longest;
    ZTEST_CHECK(longest <= 100);

    zcfg_set_int(o.vsync, ZR_VSYNC_ADAPTIVE);
    zcfg_set_int(o.scale, ZR_SCALE_INTEGER);
    zcfg_set_int(o.integer_aspect, ZR_ASPECT_WHOLE_PAIR);
    zcfg_set_int(o.filter, ZR_PRESENT_SHARP);
    zcfg_set_int(o.line_blend, ZR_LINE_BLEND_OFF);
    zcfg_set_int(o.hdr, ZR_HDR_AUTO);
    zcfg_set_float(o.hdr_paper_white, 280.0f);
    zcfg_set_int(o.tone_mapping, ZR_TONE_MAPPING_AGX);
    zcfg_set_int(o.materials, ZR_MATERIALS_PBR);
    zcfg_set_int(o.volumetric_light, ZR_VOLUMETRIC_HIGH);
    zcfg_set_int(o.dof, ZR_DOF_CUTSCENES);
    zcfg_set_bool(o.lens_flare, true);
    zcfg_set_int(o.motion_blur, ZR_MOTION_BLUR_LOW);
    zcfg_set_int(o.field_rate, DISPLAY_RATE_WHOLE);
    zcfg_set_bool(o.pause_unfocused, false);
    zcfg_set_int(o.window_x, -1200);
    zcfg_set_int(o.window_y, 40);
    zcfg_set_string(o.exclusive_resolution, "1920x1080@59.94");
    zcfg_set_string(o.display_name, "Some \"display\"");
    ZTEST_CHECK_EQ(zcfg_save(r, path.c_str()), Z_OK);
    text = read_file(path);
    ZTEST_CHECK(contains(text, "\nvideo.vsync = \"adaptive\"\n"));
    ZTEST_CHECK(contains(text, "\nvideo.integer_aspect = \"whole-pair\"\n"));
    ZTEST_CHECK(contains(text, "\nvideo.field_rate = \"60\"\n"));
    ZTEST_CHECK(contains(text, "\nvideo.window_x = -1200\n"));
    ZTEST_CHECK(contains(text, "# video.window_mode = \"windowed\"\n"));

    ZcfgRegistry *loaded = zcfg_registry_create();
    DisplayOptions l;
    display_register_options(loaded, &l);
    ZTEST_CHECK_EQ(zcfg_load(loaded, path.c_str()), Z_OK);
    ZTEST_CHECK_EQ(zcfg_get_int(l.vsync), ZR_VSYNC_ADAPTIVE);
    ZTEST_CHECK_EQ(zcfg_get_int(l.scale), ZR_SCALE_INTEGER);
    ZTEST_CHECK_EQ(zcfg_get_int(l.integer_aspect), ZR_ASPECT_WHOLE_PAIR);
    ZTEST_CHECK_EQ(zcfg_get_int(l.filter), ZR_PRESENT_SHARP);
    ZTEST_CHECK_EQ(zcfg_get_int(l.line_blend), ZR_LINE_BLEND_OFF);
    ZTEST_CHECK_EQ(zcfg_get_int(l.hdr), ZR_HDR_AUTO);
    ZTEST_CHECK(zcfg_get_float(l.hdr_paper_white) == 280.0f);
    ZTEST_CHECK_EQ(zcfg_get_int(l.tone_mapping), ZR_TONE_MAPPING_AGX);
    ZTEST_CHECK_EQ(zcfg_get_int(l.materials), ZR_MATERIALS_PBR);
    ZTEST_CHECK_EQ(zcfg_get_int(l.volumetric_light), ZR_VOLUMETRIC_HIGH);
    ZTEST_CHECK_EQ(zcfg_get_int(l.dof), ZR_DOF_CUTSCENES);
    ZTEST_CHECK(zcfg_get_bool(l.lens_flare));
    ZTEST_CHECK_EQ(zcfg_get_int(l.motion_blur), ZR_MOTION_BLUR_LOW);
    ZTEST_CHECK_EQ(zcfg_get_int(l.field_rate), DISPLAY_RATE_WHOLE);
    ZTEST_CHECK(!zcfg_get_bool(l.pause_unfocused));
    ZTEST_CHECK_EQ(zcfg_get_int(l.window_x), -1200);
    ZTEST_CHECK_EQ(zcfg_get_int(l.window_y), 40);
    ZTEST_CHECK_STR(zcfg_get_string(l.exclusive_resolution), "1920x1080@59.94");
    ZTEST_CHECK_STR(zcfg_get_string(l.display_name), "Some \"display\"");
    ZTEST_CHECK(zcfg_is_default(l.window_mode));

    /* ---- Overrides hold for the run and are taken back before the file is written ---- */
    DisplayOverrides overrides;
    int failed = display_apply_overrides(
        loaded, {"video.scale=stretch", "video.vsync=off", "video.vsync=on", "video.nothing=1", "video.filter=blurry"},
        &overrides, log);
    ZTEST_CHECK_EQ(failed, 2);
    ZTEST_CHECK_EQ(zcfg_get_int(l.scale), ZR_SCALE_STRETCH);
    ZTEST_CHECK_EQ(zcfg_get_int(l.vsync), ZR_VSYNC_ON);
    ZTEST_CHECK_EQ(zcfg_get_int(l.filter), ZR_PRESENT_SHARP);
    display_restore_overrides(&overrides);
    ZTEST_CHECK_EQ(zcfg_get_int(l.scale), ZR_SCALE_INTEGER);
    ZTEST_CHECK_EQ(zcfg_get_int(l.vsync), ZR_VSYNC_ADAPTIVE);

    /* ---- Present options from the settings ---- */
    ZrPresentOptions p = display_present_options(l, 59940, false);
    ZTEST_CHECK_EQ(p.scale_mode, ZR_SCALE_INTEGER);
    ZTEST_CHECK_EQ(p.vsync, ZR_VSYNC_ADAPTIVE);
    /* The pictures are paced at one per field, always outside a deterministic run. */
    ZTEST_CHECK_EQ(p.limit_period_num, 1000000000ull); /* 60 fields per second */
    ZTEST_CHECK_EQ(p.limit_period_den, 60ull);
    p = display_present_options(l, 59940, true); /* a deterministic run waits for nothing */
    ZTEST_CHECK_EQ(p.vsync, ZR_VSYNC_OFF);
    ZTEST_CHECK_EQ(p.limit_period_den, 0);

    /* ---- Field periods ---- */
    uint64_t num = 0, den = 0;
    display_field_period(59940, DISPLAY_RATE_CONSOLE, &num, &den);
    ZTEST_CHECK(num * 3 == den * 50050000ull); /* 1001/60 ms */
    display_field_period(59940, DISPLAY_RATE_WHOLE, &num, &den);
    ZTEST_CHECK(num == 1000000000ull && den == 60);
    display_field_period(50000, DISPLAY_RATE_CONSOLE, &num, &den);
    ZTEST_CHECK(num / den == 20000000ull && num % den == 0);
    display_field_period(50000, DISPLAY_RATE_WHOLE, &num, &den);
    ZTEST_CHECK(num == 1000000000ull && den == 50);

    /* ---- Exclusive resolutions ---- */
    int w = 1, h = 1, hz = 1;
    ZTEST_CHECK(display_parse_resolution("desktop", &w, &h, &hz) && w == 0 && h == 0 && hz == 0);
    ZTEST_CHECK(display_parse_resolution("1920x1080", &w, &h, &hz) && w == 1920 && h == 1080 && hz == 0);
    ZTEST_CHECK(display_parse_resolution("2560X1440@143.98", &w, &h, &hz) && w == 2560 && h == 1440 && hz == 143980);
    ZTEST_CHECK(!display_parse_resolution("1920", &w, &h, &hz) && w == 0);
    ZTEST_CHECK(!display_parse_resolution("1920x1080@", &w, &h, &hz));
    ZTEST_CHECK(!display_parse_resolution("0x1080", &w, &h, &hz));
    ZTEST_CHECK(!display_parse_resolution("1920x1080 ", &w, &h, &hz));

    /* ---- The window from the options ---- */
    ZpWindowDesc desc = {};
    display_window_desc(l, &desc);
    ZTEST_CHECK(desc.positioned && desc.x == -1200 && desc.y == 40);
    zcfg_reset(l.window_x);
    display_window_desc(l, &desc);
    ZTEST_CHECK(!desc.positioned);
    ZTEST_CHECK_EQ(desc.width, 1280);
    ZTEST_CHECK_EQ(desc.height, 960);

    std::remove(path.c_str());
    zcfg_registry_destroy(loaded);
    zcfg_registry_destroy(r);
    ZTEST_END();
}
