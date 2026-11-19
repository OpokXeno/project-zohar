/* The program's input options: registration with descriptions, defaults, the settings file round
 * trip with model profiles, changes that reach the input module at once, the remapping
 * operations, capture with cancel and time-out, conflicts, pad assignment and command line
 * overrides. Devices are synthetic events. */
#include "strings/english.h"
#include "display.h"
#include "input_options.h"
#include "zohar/zcfg.h"
#include "zohar/zi.h"
#include "zohar/zlog.h"
#include "ztest.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#define CHECK_TEXT(a, b) ZTEST_CHECK_STR(std::string(a).c_str(), std::string(b).c_str())

namespace {

enum { KEY_Z = 29, KEY_X = 27, KEY_SPACE = 44, KEY_ESCAPE = 41, KEY_Q = 20 };
const int kCross = 14, kCircle = 13, kSquare = 15;
const char kModel[] = "pad-054c-0ce6";

std::string read_file(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool contains(const std::string &text, const std::string &part) {
    return text.find(part) != std::string::npos;
}

void event(int type, int a = 0, int b = 0, int c = 0) {
    ZpEvent e = {};
    e.type = type;
    e.a = a;
    e.b = b;
    e.c = c;
    zi_handle_event(&e);
}

void pad_added(int device, const char *model) {
    ZpEvent e = {};
    e.type = ZP_EVENT_GAMEPAD_ADDED;
    e.a = device;
    std::snprintf(e.text, sizeof(e.text), "%s", model);
    zi_handle_event(&e);
}

ZiPadState latch(int port) {
    zi_frame_advance();
    ZiPadState s;
    zi_pad_poll(port, &s);
    return s;
}

ZiBinding source(int kind, int code) {
    ZiBinding b = {};
    b.source = static_cast<uint8_t>(kind);
    b.code = static_cast<uint16_t>(code);
    return b;
}

int count_of(InputRuntime *rt, const std::string &id, int control) {
    int n = 0;
    for (const ZiBinding &b : input_bindings(rt, id))
        n += b.control == control;
    return n;
}

} // namespace

int main(int argc, char **argv) {
    std::string path = std::string(argc > 1 ? argv[1] : ".") + "/test_input_options.toml";
    std::remove(path.c_str());
    int log = zlog_channel("test");

    /* ---- Registration and defaults ---- */
    zi_init();
    ZcfgRegistry *r = zcfg_registry_create();
    InputOptions o;
    input_register_options(r, path.c_str(), &o);
    ZTEST_CHECK_EQ(o.profiles.size(), 2u);
    ZTEST_CHECK(zcfg_find(r, "input.keyboard.pad") && zcfg_find(r, "input.pad1.gamepad") &&
                zcfg_find(r, "input.pad2.gamepad"));
    lang_english_register();
    for (const char *key : {"input.profile.keyboard.bindings", "input.profile.gamepad.bindings",
                            "input.profile.gamepad.dead_zone", "input.profile.gamepad.threshold",
                            "input.profile.gamepad.sensitivity", "input.keyboard.pad", "input.pad1.gamepad"}) {
        ZcfgOption *option = zcfg_find(r, key);
        ZTEST_CHECK(option && zcfg_description(option) && zcfg_description_key(option));
    }
    ZTEST_CHECK(contains(zcfg_get_string(o.profiles[1]->bindings), "cross=pad:south"));
    ZTEST_CHECK_EQ(zcfg_get_int(o.profiles[1]->threshold), 50);
    InputRuntime *rt = input_start(&o, log);
    input_set_save_path(rt, path);
    ZTEST_CHECK_EQ(input_profile_ids(rt).size(), 2u);
    ZTEST_CHECK(input_conflicts(rt, ZI_PROFILE_KEYBOARD).empty());
    ZTEST_CHECK(input_conflicts(rt, ZI_PROFILE_GAMEPAD).empty());
    event(ZP_EVENT_KEY_DOWN, KEY_Z);
    ZTEST_CHECK_EQ(latch(0).buttons, ZI_CROSS);
    event(ZP_EVENT_KEY_UP, KEY_Z);

    /* ---- Operations take effect at the next latch and are saved ---- */
    ZTEST_CHECK_EQ(input_bind(rt, ZI_PROFILE_KEYBOARD, kCross, source(ZI_SOURCE_KEY, KEY_SPACE), false), Z_OK);
    ZTEST_CHECK_EQ(input_last_save(rt), Z_OK);
    ZTEST_CHECK_EQ(count_of(rt, ZI_PROFILE_KEYBOARD, kCross), 2);
    event(ZP_EVENT_KEY_DOWN, KEY_SPACE);
    ZTEST_CHECK_EQ(latch(0).buttons, ZI_CROSS);
    event(ZP_EVENT_KEY_UP, KEY_SPACE);
    ZTEST_CHECK(contains(read_file(path), "cross=key:Z key:Space"));
    /* The same source twice is one binding. */
    input_bind(rt, ZI_PROFILE_KEYBOARD, kCross, source(ZI_SOURCE_KEY, KEY_SPACE), false);
    ZTEST_CHECK_EQ(count_of(rt, ZI_PROFILE_KEYBOARD, kCross), 2);
    /* A wrong kind of source is refused. */
    ZTEST_CHECK_EQ(input_bind(rt, ZI_PROFILE_KEYBOARD, kCross, source(ZI_SOURCE_PAD_BUTTON, 0), false),
                   Z_ERROR_INVALID_ARGUMENT);
    /* Replace, unbind one, clear. */
    ZTEST_CHECK_EQ(input_bind(rt, ZI_PROFILE_KEYBOARD, kCircle, source(ZI_SOURCE_MOUSE_BUTTON, 3), true), Z_OK);
    ZTEST_CHECK_EQ(count_of(rt, ZI_PROFILE_KEYBOARD, kCircle), 1);
    event(ZP_EVENT_KEY_DOWN, KEY_X);
    ZTEST_CHECK_EQ(latch(0).buttons, 0); /* X no longer presses circle */
    event(ZP_EVENT_KEY_UP, KEY_X);
    ZTEST_CHECK_EQ(input_unbind(rt, ZI_PROFILE_KEYBOARD, kCross, 0), Z_OK); /* key:Z */
    ZTEST_CHECK_EQ(input_bindings(rt, ZI_PROFILE_KEYBOARD)[0].code, KEY_SPACE);
    ZTEST_CHECK_EQ(input_unbind(rt, ZI_PROFILE_KEYBOARD, kCross, 5), Z_ERROR_NOT_FOUND);
    ZTEST_CHECK_EQ(input_clear(rt, ZI_PROFILE_KEYBOARD, kSquare), Z_OK);
    ZTEST_CHECK_EQ(count_of(rt, ZI_PROFILE_KEYBOARD, kSquare), 0);
    ZTEST_CHECK(!contains(zcfg_get_string(o.profiles[0]->bindings), "square="));

    /* ---- Conflicts are shown, not forbidden ---- */
    ZTEST_CHECK_EQ(input_bind(rt, ZI_PROFILE_KEYBOARD, kSquare, source(ZI_SOURCE_KEY, KEY_SPACE), false), Z_OK);
    std::vector<InputConflict> conflicts = input_conflicts(rt, ZI_PROFILE_KEYBOARD);
    ZTEST_CHECK_EQ(conflicts.size(), 1u);
    ZTEST_CHECK(conflicts[0].source.code == KEY_SPACE && conflicts[0].controls.size() == 2);
    ZiBinding space = source(ZI_SOURCE_KEY, KEY_SPACE);
    space.control = kSquare;
    std::vector<int> others = input_conflicts_of(rt, ZI_PROFILE_KEYBOARD, space);
    ZTEST_CHECK(others.size() == 1 && others[0] == kCross);
    event(ZP_EVENT_KEY_DOWN, KEY_SPACE);
    ZTEST_CHECK_EQ(latch(0).buttons, ZI_CROSS | ZI_SQUARE);
    event(ZP_EVENT_KEY_UP, KEY_SPACE);

    /* ---- Capture: bound on the press, cancelled by Escape, or ended by the time limit ---- */
    ZTEST_CHECK_EQ(input_capture_begin(rt, ZI_PROFILE_KEYBOARD, kCircle, true, 1000), Z_OK);
    std::string id;
    int control = -1;
    uint64_t left = 0;
    ZTEST_CHECK(input_capturing(rt, &id, &control, 2000, &left));
    ZTEST_CHECK(id == ZI_PROFILE_KEYBOARD && control == kCircle && left == kInputCaptureNs - 1000);
    ZTEST_CHECK_EQ(input_capture_update(rt, 3000), ZI_CAPTURE_WAITING);
    event(ZP_EVENT_KEY_DOWN, KEY_Q);
    ZTEST_CHECK_EQ(input_capture_update(rt, 4000), ZI_CAPTURE_DONE);
    ZTEST_CHECK(!input_capturing(rt, nullptr, nullptr, 0, nullptr));
    ZTEST_CHECK_EQ(input_capture_update(rt, 5000), ZI_CAPTURE_IDLE);
    ZTEST_CHECK(latch(0).buttons & ZI_CIRCLE); /* held Q now presses circle at once */
    event(ZP_EVENT_KEY_UP, KEY_Q);
    ZTEST_CHECK(contains(read_file(path), "circle=key:Q"));
    std::string before = zcfg_get_string(o.profiles[0]->bindings);
    input_capture_begin(rt, ZI_PROFILE_KEYBOARD, kCircle, true, 0);
    event(ZP_EVENT_KEY_DOWN, KEY_ESCAPE);
    ZTEST_CHECK_EQ(input_capture_update(rt, 10), ZI_CAPTURE_CANCELLED);
    event(ZP_EVENT_KEY_UP, KEY_ESCAPE);
    input_capture_begin(rt, ZI_PROFILE_KEYBOARD, kCircle, true, 0);
    input_capture_cancel(rt);
    ZTEST_CHECK_EQ(input_capture_update(rt, 10), ZI_CAPTURE_CANCELLED);
    input_capture_begin(rt, ZI_PROFILE_KEYBOARD, kCircle, true, 0);
    ZTEST_CHECK_EQ(input_capture_update(rt, kInputCaptureNs - 1), ZI_CAPTURE_WAITING);
    ZTEST_CHECK_EQ(input_capture_update(rt, kInputCaptureNs), ZI_CAPTURE_TIMED_OUT);
    CHECK_TEXT(std::string(zcfg_get_string(o.profiles[0]->bindings)), before);

    /* ---- Gamepads: tuning, a model's own profile, hot plug ---- */
    pad_added(5, kModel);
    pad_added(6, "pad-045e-028e");
    ZTEST_CHECK_EQ(input_profile_ids(rt).size(), 4u); /* the connected models are listed */
    ZTEST_CHECK(!input_profile_is_own(rt, kModel));
    ZTEST_CHECK_EQ(input_set_threshold(rt, ZI_PROFILE_GAMEPAD, 20), Z_OK);
    event(ZP_EVENT_GAMEPAD_AXIS, 5, 4, 8000); /* the left trigger at 24% */
    ZTEST_CHECK(latch(0).buttons & ZI_L2);
    event(ZP_EVENT_GAMEPAD_AXIS, 5, 4, 0);
    ZTEST_CHECK_EQ(input_set_dead_zone(rt, ZI_PROFILE_KEYBOARD, 10), Z_ERROR_INVALID_ARGUMENT);
    ZTEST_CHECK_EQ(input_set_sensitivity(rt, ZI_PROFILE_GAMEPAD, 5), Z_ERROR_RANGE);
    /* A capture on the model's profile: the press of the other model's pad does not count. */
    ZTEST_CHECK_EQ(input_capture_begin(rt, kModel, kCross, true, 0), Z_OK);
    event(ZP_EVENT_GAMEPAD_BUTTON, 6, 3, 1);
    ZTEST_CHECK_EQ(input_capture_update(rt, 10), ZI_CAPTURE_WAITING);
    event(ZP_EVENT_GAMEPAD_BUTTON, 5, 3, 1); /* north */
    ZTEST_CHECK_EQ(input_capture_update(rt, 20), ZI_CAPTURE_DONE);
    ZTEST_CHECK(input_profile_is_own(rt, kModel));
    ZTEST_CHECK_EQ(input_profile_ids(rt).size(), 4u);
    ZTEST_CHECK_EQ(o.profiles.size(), 3u);
    /* The model now has north on cross, and still on triangle, from the gamepad profile it started
     * from: a conflict, shown. The other pad keeps the gamepad profile (north is triangle). */
    ZiPadState s = latch(0);
    ZTEST_CHECK_EQ(s.buttons, ZI_CROSS | ZI_TRIANGLE);
    ZTEST_CHECK_EQ(input_conflicts(rt, kModel).size(), 1u);
    ZTEST_CHECK(input_conflicts(rt, ZI_PROFILE_GAMEPAD).empty());
    zi_pad_poll(1, &s);
    ZTEST_CHECK_EQ(s.buttons, ZI_TRIANGLE);
    event(ZP_EVENT_GAMEPAD_BUTTON, 5, 3, 0);
    event(ZP_EVENT_GAMEPAD_BUTTON, 6, 3, 0);
    /* The model takes what it does not set from the gamepad profile, at once. */
    ZTEST_CHECK_EQ(input_tuning(rt, kModel).threshold, 20);
    input_set_threshold(rt, ZI_PROFILE_GAMEPAD, 60);
    ZiTuning t;
    zi_profile_get(kModel, nullptr, 0, &t);
    ZTEST_CHECK_EQ(t.threshold, 60);
    input_set_sensitivity(rt, kModel, 150);
    zi_profile_get(kModel, nullptr, 0, &t);
    ZTEST_CHECK(t.threshold == 60 && t.stick_sensitivity == 150);
    /* Pad assignment: the second pad's model on pad 1. */
    ZTEST_CHECK_EQ(input_set_pad_gamepad(rt, 0, "pad-045e-028e"), Z_OK);
    ZiDeviceInfo pads[4];
    zi_gamepad_list(pads, 4);
    ZTEST_CHECK(pads[0].port == 1 && pads[1].port == 0);
    ZTEST_CHECK_EQ(input_set_pad_gamepad(rt, 0, "bad id!"), Z_ERROR_INVALID_ARGUMENT);
    ZTEST_CHECK_EQ(input_set_keyboard_pad(rt, 1), Z_OK);
    ZTEST_CHECK_EQ(zi_keyboard_port(), 1);
    ZTEST_CHECK_EQ(input_keyboard_pad(rt), 1);
    input_set_pad_gamepad(rt, 0, "auto");
    input_set_keyboard_pad(rt, 0);
    /* Hot plug: the model's pad goes and comes back, with its profile. */
    event(ZP_EVENT_GAMEPAD_REMOVED, 5);
    pad_added(9, kModel);
    event(ZP_EVENT_GAMEPAD_BUTTON, 9, 3, 1);
    ZTEST_CHECK(latch(0).buttons & ZI_CROSS);
    event(ZP_EVENT_GAMEPAD_BUTTON, 9, 3, 0);
    /* A model with no binding at all. */
    for (int c = 0; c < ZI_CONTROL_COUNT; c++)
        input_clear(rt, kModel, c);
    CHECK_TEXT(std::string(zcfg_get_string(o.profiles[2]->bindings)), std::string(INPUT_NO_BINDINGS));
    ZTEST_CHECK(input_bindings(rt, kModel).empty());
    ZTEST_CHECK_EQ(zi_profile_get(kModel, nullptr, 0, nullptr), 0);
    input_bind(rt, kModel, kCross, source(ZI_SOURCE_PAD_BUTTON, 3), false);
    std::string saved = read_file(path);
    input_stop(rt);
    zcfg_registry_destroy(r);

    /* ---- The file: descriptions, only what differs, model profiles read back ---- */
    ZTEST_CHECK(contains(saved, "# The keys and mouse buttons of each control"));
    ZTEST_CHECK(contains(saved, "input.profile.gamepad.threshold = 60"));
    ZTEST_CHECK(contains(saved, std::string("input.profile.") + kModel + ".bindings = \"cross=pad:north\""));
    ZTEST_CHECK(contains(saved, std::string("input.profile.") + kModel + ".sensitivity = 150"));
    ZTEST_CHECK(contains(saved, "# input.pad1.gamepad = \"auto\""));
    zi_init();
    r = zcfg_registry_create();
    InputOptions o2;
    input_register_options(r, path.c_str(), &o2);
    ZTEST_CHECK_EQ(o2.profiles.size(), 3u); /* the model's profile from the file */
    ZTEST_CHECK_EQ(zcfg_load(r, path.c_str()), Z_OK);
    rt = input_start(&o2, log);
    ZTEST_CHECK(input_profile_is_own(rt, kModel));
    zi_profile_get(kModel, nullptr, 0, &t);
    ZTEST_CHECK(t.threshold == 60 && t.stick_sensitivity == 150);
    ZTEST_CHECK_EQ(input_conflicts(rt, ZI_PROFILE_KEYBOARD).size(), 2u); /* Space twice, and Q on circle and L1 */
    pad_added(1, kModel); /* loaded at start, applied when the pad connects */
    event(ZP_EVENT_GAMEPAD_BUTTON, 1, 3, 1);
    ZTEST_CHECK_EQ(latch(0).buttons, ZI_CROSS);
    event(ZP_EVENT_GAMEPAD_BUTTON, 1, 3, 0);

    /* ---- Command line overrides reach the module and are taken back before the file ---- */
    DisplayOverrides overridden;
    ZTEST_CHECK_EQ(display_apply_overrides(
                       r, {"input.profile.keyboard.bindings=cross=key:X", "input.keyboard.pad=none"}, &overridden, log),
                   0);
    ZTEST_CHECK_EQ(zi_keyboard_port(), -1);
    input_set_keyboard_pad(rt, 0); /* nothing is saved: no path for this runtime */
    event(ZP_EVENT_KEY_DOWN, KEY_X);
    ZTEST_CHECK_EQ(latch(0).buttons, ZI_CROSS);
    event(ZP_EVENT_KEY_UP, KEY_X);
    display_restore_overrides(&overridden);
    ZTEST_CHECK_EQ(zi_keyboard_port(), 0);
    ZTEST_CHECK(contains(zcfg_get_string(o2.profiles[0]->bindings), "circle=key:Q"));

    /* ---- Reset: the built-in profiles, a model back to the gamepad profile ---- */
    ZTEST_CHECK_EQ(input_reset_profile(rt, ZI_PROFILE_KEYBOARD), Z_OK);
    ZTEST_CHECK(zcfg_is_default(o2.profiles[0]->bindings));
    ZTEST_CHECK(input_conflicts(rt, ZI_PROFILE_KEYBOARD).empty());
    ZTEST_CHECK_EQ(input_reset_profile(rt, kModel), Z_OK);
    ZTEST_CHECK(!input_profile_is_own(rt, kModel));
    ZTEST_CHECK_EQ(zi_profile_get(kModel, nullptr, 0, nullptr), Z_ERROR_NOT_FOUND);
    event(ZP_EVENT_GAMEPAD_BUTTON, 1, 3, 1);
    ZTEST_CHECK_EQ(latch(0).buttons, ZI_TRIANGLE);
    input_reset_profile(rt, ZI_PROFILE_GAMEPAD);
    ZTEST_CHECK_EQ(input_tuning(rt, ZI_PROFILE_GAMEPAD).threshold, 50);
    CHECK_TEXT(input_source_label(source(ZI_SOURCE_KEY, KEY_SPACE)), std::string("Key Space"));
    CHECK_TEXT(input_source_label(source(ZI_SOURCE_PAD_AXIS_MINUS, 1)), std::string("Pad left stick up"));
    CHECK_TEXT(input_source_label(source(ZI_SOURCE_MOUSE_WHEEL, ZI_WHEEL_DOWN)), std::string("Mouse wheel down"));
    ZTEST_CHECK(input_profile_options(&o2, "not a key") == nullptr);

    /* ---- A replay replaces the devices whatever the bindings ---- */
    std::string recording = std::string(argc > 1 ? argv[1] : ".") + "/test_input_options.zrec";
    zi_init();
    ZTEST_CHECK_EQ(zi_record_start(recording.c_str(), "x1", 29970, ""), Z_OK);
    event(ZP_EVENT_KEY_DOWN, KEY_Z);
    zi_frame_advance();
    event(ZP_EVENT_KEY_UP, KEY_Z);
    zi_frame_advance();
    zi_record_stop();
    ZiBinding odd = {kCircle, ZI_SOURCE_KEY, KEY_Z, 0, 0};
    zi_profile_set(ZI_PROFILE_KEYBOARD, &odd, 1, nullptr);
    zi_keyboard_set_port(1);
    ZTEST_CHECK_EQ(zi_replay_start(recording.c_str()), Z_OK);
    event(ZP_EVENT_KEY_DOWN, KEY_Z);
    s = latch(0);
    ZTEST_CHECK(s.connected && s.buttons == ZI_CROSS);
    s = latch(0);
    ZTEST_CHECK(s.connected && s.buttons == 0);
    std::remove(recording.c_str());

    input_stop(rt);
    zcfg_registry_destroy(r);
    std::remove(path.c_str());
    zi_shutdown();
    ZTEST_END();
}
