#include "zohar/zi.h"
#include "ztest.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static void event(int type, int a = 0, int b = 0, int c = 0) {
    ZpEvent e = {};
    e.type = type;
    e.a = a;
    e.b = b;
    e.c = c;
    zi_handle_event(&e);
}

static void pad_added(int device, const char *model) {
    ZpEvent e = {};
    e.type = ZP_EVENT_GAMEPAD_ADDED;
    e.a = device;
    std::snprintf(e.text, sizeof(e.text), "%s", model);
    zi_handle_event(&e);
}

/* Which button symbols the games show: the setting, and auto following the device that last gave
 * input to pad 1. */
static void check_button_symbols(const std::string &path) {
    enum { KEY_Z = 29, KEY_F1 = 58, PAD_SOUTH = 0, AXIS_LEFT_X = 0 };
    const char kXbox[] = "pad-045e-028e", kShapes[] = "pad-054c-0ce6", kNintendo[] = "pad-057e-2009",
               kGeneric[] = "pad-1234-5678";

    /* Before any device: the console's set. */
    zi_init();
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);
    event(ZP_EVENT_KEY_DOWN, KEY_Z);
    event(ZP_EVENT_KEY_UP, KEY_Z);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);

    /* A gamepad plugged in after the keyboard was used takes over at once, and leaves the same way. */
    zi_init();
    event(ZP_EVENT_KEY_DOWN, KEY_Z);
    event(ZP_EVENT_KEY_UP, KEY_Z);
    pad_added(10, kXbox);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);
    event(ZP_EVENT_GAMEPAD_REMOVED, 10);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);

    /* An Xbox gamepad on pad 1 shows its set at once, before any press. */
    zi_init();
    pad_added(10, kXbox);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);
    /* A bound key switches to the console's set, a key bound to nothing (F1) does not. */
    event(ZP_EVENT_KEY_DOWN, KEY_Z);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);
    event(ZP_EVENT_KEY_UP, KEY_Z);
    event(ZP_EVENT_GAMEPAD_BUTTON, 10, PAD_SOUTH, 1);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);
    event(ZP_EVENT_GAMEPAD_BUTTON, 10, PAD_SOUTH, 0); /* a release is no input */
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);
    event(ZP_EVENT_KEY_DOWN, KEY_F1);
    event(ZP_EVENT_KEY_UP, KEY_F1);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);
    event(ZP_EVENT_KEY_DOWN, KEY_Z);
    event(ZP_EVENT_KEY_UP, KEY_Z);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);
    /* Stick noise does not count, a stick pushed past half way does. */
    event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, 9000);
    event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, -12000);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);
    event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, -30000);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);
    event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, 0);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);
    /* A large dead zone in the gamepad's profile raises the push that counts. */
    {
        ZiBinding b[ZI_MAX_BINDINGS];
        ZiTuning tuning;
        int count = zi_profile_defaults(false, b, ZI_MAX_BINDINGS, &tuning);
        tuning.dead_zone = 80;
        ZTEST_CHECK_EQ(zi_profile_set(ZI_PROFILE_GAMEPAD, b, count, &tuning), Z_OK);
        event(ZP_EVENT_KEY_DOWN, KEY_Z);
        event(ZP_EVENT_KEY_UP, KEY_Z);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, 24000);
        ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, 32000);
        ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);
    }
    /* A gamepad of pad 2 does not change the symbols of pad 1. */
    pad_added(11, kShapes);
    event(ZP_EVENT_GAMEPAD_BUTTON, 11, PAD_SOUTH, 1);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);
    /* The gamepad leaves: the shapes gamepad takes pad 1 and decides. */
    event(ZP_EVENT_GAMEPAD_REMOVED, 10);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);
    event(ZP_EVENT_GAMEPAD_REMOVED, 11);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);

    /* Each family. */
    const struct {
        const char *model;
        int symbols;
    } kFamilies[] = {{kXbox, ZI_SYMBOLS_XBOX},
                     {kGeneric, ZI_SYMBOLS_XBOX},
                     {kShapes, ZI_SYMBOLS_PLAYSTATION},
                     {kNintendo, ZI_SYMBOLS_PLAYSTATION}};
    for (const auto &f : kFamilies) {
        zi_init();
        pad_added(20, f.model);
        ZTEST_CHECK_EQ(zi_button_symbols(), f.symbols);
        event(ZP_EVENT_KEY_DOWN, KEY_Z);
        ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);
        event(ZP_EVENT_GAMEPAD_BUTTON, 20, PAD_SOUTH, 1);
        ZTEST_CHECK_EQ(zi_button_symbols(), f.symbols);
    }

    /* A gamepad that drives no pad, or pad 2, does not count. */
    zi_init();
    zi_port_set_gamepad(1, "none");
    pad_added(30, kShapes);
    pad_added(31, kXbox);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION); /* the first one placed */
    event(ZP_EVENT_GAMEPAD_BUTTON, 31, PAD_SOUTH, 1);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION); /* 31 has no pad: pad 2 takes none */
    zi_port_set_gamepad(1, "auto");
    event(ZP_EVENT_GAMEPAD_BUTTON, 31, PAD_SOUTH, 1);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION); /* now on pad 2 */

    /* The keyboard counts only while it drives pad 1. */
    zi_init();
    pad_added(40, kXbox);
    zi_keyboard_set_port(1);
    event(ZP_EVENT_KEY_DOWN, KEY_Z);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);
    zi_keyboard_set_port(0);
    event(ZP_EVENT_KEY_UP, KEY_Z);
    event(ZP_EVENT_KEY_DOWN, KEY_Z);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);
    event(ZP_EVENT_KEY_UP, KEY_Z);
    zi_keyboard_set_port(-1); /* the keyboard that was used last no longer drives pad 1 */
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);
    zi_keyboard_set_port(0);

    /* A forced set wins over every device, and auto follows them again. */
    zi_set_button_symbols(ZI_SYMBOLS_XBOX);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);
    zi_set_button_symbols(ZI_SYMBOLS_PLAYSTATION);
    event(ZP_EVENT_GAMEPAD_BUTTON, 40, PAD_SOUTH, 1);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);
    zi_set_button_symbols(ZI_SYMBOLS_AUTO);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);
    /* A run whose pads stay at rest does not follow the devices, unless a set is forced. */
    zi_set_symbols_follow_devices(false);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);
    zi_set_button_symbols(ZI_SYMBOLS_XBOX);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);
    zi_set_button_symbols(ZI_SYMBOLS_AUTO);
    zi_set_symbols_follow_devices(true);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);

    /* A replay shows the console's set whatever the devices do, unless a set is forced, and the
     * symbols never enter the recording. */
    ZTEST_CHECK_EQ(zi_record_start(path.c_str(), "x1", 29970, "symbols"), Z_OK);
    ZiPadState s;
    std::vector<ZiPadState> recorded;
    for (int frame = 0; frame < 4; frame++) {
        zi_set_button_symbols(frame % 2 ? ZI_SYMBOLS_XBOX : ZI_SYMBOLS_PLAYSTATION);
        zi_frame_advance();
        zi_pad_poll(0, &s);
        recorded.push_back(s);
    }
    zi_set_button_symbols(ZI_SYMBOLS_AUTO);
    ZTEST_CHECK_EQ(zi_record_stop(), Z_OK);
    ZTEST_CHECK(std::memcmp(&recorded[0], &recorded[1], sizeof(ZiPadState)) == 0);
    ZTEST_CHECK_EQ(zi_replay_start(path.c_str()), Z_OK);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);
    event(ZP_EVENT_GAMEPAD_BUTTON, 40, PAD_SOUTH, 1);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);
    zi_set_button_symbols(ZI_SYMBOLS_XBOX);
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX);
    zi_set_button_symbols(ZI_SYMBOLS_AUTO);
    for (int frame = 0; frame < 4; frame++)
        zi_frame_advance();
    ZTEST_CHECK(!zi_replay_active());
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_XBOX); /* live again: the gamepad pressed last */
    std::remove(path.c_str());
    zi_shutdown();
    ZTEST_CHECK_EQ(zi_button_symbols(), ZI_SYMBOLS_PLAYSTATION);
}

int main(int argc, char **argv) {
    std::string path = std::string(argc > 1 ? argv[1] : ".") + "/test_zi.zrec";
    zi_init();
    ZiPadState s;

    /* At rest: port 1 is there (the keyboard), port 2 is not. */
    zi_frame_advance();
    zi_pad_poll(0, &s);
    ZTEST_CHECK(s.connected && s.buttons == 0 && s.sticks[0] == 128 && s.sticks[3] == 128);
    zi_pad_poll(1, &s);
    ZTEST_CHECK(!s.connected && s.kind == ZI_KIND_NONE);

    /* Keys: a state changes at the frame latch, not when the event arrives. */
    event(ZP_EVENT_KEY_DOWN, 29); /* Z: cross */
    event(ZP_EVENT_KEY_DOWN, 82); /* up arrow */
    zi_pad_poll(0, &s);
    ZTEST_CHECK_EQ(s.buttons, 0);
    zi_frame_advance();
    zi_pad_poll(0, &s);
    ZTEST_CHECK_EQ(s.buttons, ZI_CROSS | ZI_UP);
    event(ZP_EVENT_KEY_UP, 29);
    event(ZP_EVENT_KEY_DOWN, 4); /* A: left stick left */
    zi_frame_advance();
    zi_pad_poll(0, &s);
    ZTEST_CHECK_EQ(s.buttons, ZI_UP);
    ZTEST_CHECK_EQ(s.sticks[2], 0); /* the console's full range */
    event(ZP_EVENT_KEY_DOWN, 7); /* D as well: both directions cancel */
    zi_frame_advance();
    zi_pad_poll(0, &s);
    ZTEST_CHECK_EQ(s.sticks[2], 128);

    /* Losing the focus releases everything. */
    event(ZP_EVENT_FOCUS_LOST);
    zi_frame_advance();
    zi_pad_poll(0, &s);
    ZTEST_CHECK(s.buttons == 0 && s.sticks[2] == 128);

    /* Gamepads take the free ports in order. */
    event(ZP_EVENT_GAMEPAD_ADDED, 77);
    event(ZP_EVENT_GAMEPAD_ADDED, 78);
    event(ZP_EVENT_GAMEPAD_BUTTON, 77, 0, 1);    /* south: cross */
    event(ZP_EVENT_GAMEPAD_AXIS, 77, 0, 32767);  /* left stick right */
    event(ZP_EVENT_GAMEPAD_AXIS, 77, 3, -32768); /* right stick up */
    event(ZP_EVENT_GAMEPAD_AXIS, 77, 4, 30000);  /* left trigger: L2 */
    event(ZP_EVENT_GAMEPAD_AXIS, 77, 5, 5000);   /* right trigger barely touched */
    event(ZP_EVENT_GAMEPAD_BUTTON, 78, 6, 1);    /* start on the second pad */
    zi_frame_advance();
    zi_pad_poll(0, &s);
    ZTEST_CHECK_EQ(s.buttons, ZI_CROSS | ZI_L2);
    ZTEST_CHECK_EQ(s.sticks[2], 255);
    ZTEST_CHECK_EQ(s.sticks[1], 0);
    zi_pad_poll(1, &s);
    ZTEST_CHECK(s.connected && s.buttons == ZI_START);
    event(ZP_EVENT_GAMEPAD_REMOVED, 78);
    zi_frame_advance();
    zi_pad_poll(1, &s);
    ZTEST_CHECK(!s.connected && s.buttons == 0);

    /* Blocked: the game sees pads at rest. */
    zi_set_blocked(true);
    zi_frame_advance();
    zi_pad_poll(0, &s);
    ZTEST_CHECK(s.buttons == 0 && s.sticks[2] == 128 && s.connected);
    zi_set_blocked(false);

    /* Remapping: cross moves to another key. */
    ZiBinding bindings[128];
    ZiTuning tuning;
    int count = zi_profile_get(ZI_PROFILE_KEYBOARD, bindings, 128, &tuning);
    ZTEST_CHECK(count >= 24 && count <= 128);
    for (int i = 0; i < count; i++) {
        if (bindings[i].source == ZI_SOURCE_KEY && bindings[i].code == 29)
            bindings[i].code = 44; /* space */
    }
    ZTEST_CHECK_EQ(zi_profile_set(ZI_PROFILE_KEYBOARD, bindings, count, &tuning), Z_OK);
    event(ZP_EVENT_GAMEPAD_BUTTON, 77, 0, 0);
    event(ZP_EVENT_GAMEPAD_AXIS, 77, 4, 0);
    event(ZP_EVENT_KEY_DOWN, 29);
    zi_frame_advance();
    zi_pad_poll(0, &s);
    ZTEST_CHECK_EQ(s.buttons & ZI_CROSS, 0);
    event(ZP_EVENT_KEY_DOWN, 44);
    zi_frame_advance();
    zi_pad_poll(0, &s);
    ZTEST_CHECK(s.buttons & ZI_CROSS);
    ZiBinding bad = {200, ZI_SOURCE_KEY, 1, 0, 0, 0, 0, 0};
    ZTEST_CHECK_EQ(zi_profile_set(ZI_PROFILE_KEYBOARD, &bad, 1, nullptr), Z_ERROR_INVALID_ARGUMENT);

    /* Record a scripted sequence, then replay it without any device input. */
    zi_init();
    event(ZP_EVENT_GAMEPAD_ADDED, 5);
    ZTEST_CHECK_EQ(zi_record_start(path.c_str(), "x1", 29970, "new game"), Z_OK);
    std::vector<ZiPadState> recorded;
    for (int frame = 0; frame < 300; frame++) {
        if (frame % 7 == 0)
            event(ZP_EVENT_GAMEPAD_BUTTON, 5, frame % 15, (frame / 7) % 2);
        if (frame % 3 == 0)
            event(ZP_EVENT_GAMEPAD_AXIS, 5, frame % 4, (frame * 977) % 65536 - 32768);
        if (frame % 50 == 10) {
            zi_anchor(static_cast<uint32_t>(1000 + frame));
            zi_anchor(static_cast<uint32_t>(2000 + frame));
        }
        zi_frame_advance();
        zi_pad_poll(0, &s);
        recorded.push_back(s);
    }
    ZTEST_CHECK_EQ(zi_record_stop(), Z_OK);
    zi_init();
    ZTEST_CHECK_EQ(zi_replay_start(path.c_str()), Z_OK);
    ZTEST_CHECK(zi_replay_active());
    ZTEST_CHECK_EQ(zi_replay_frames_left(), 300);
    ZiReplayInfo info;
    ZTEST_CHECK_EQ(zi_replay_info(&info), Z_OK);
    ZTEST_CHECK_STR(info.game_id, "x1");
    ZTEST_CHECK_EQ(info.rate_millihertz, 29970);
    ZTEST_CHECK_STR(info.start_state, "new game");
    ZTEST_CHECK_EQ(info.frames, 300);
    int mismatches = 0;
    for (int frame = 0; frame < 300; frame++) {
        event(ZP_EVENT_KEY_DOWN, 29); /* live input is ignored during a replay */
        zi_frame_advance();
        zi_pad_poll(0, &s);
        mismatches += s.buttons != recorded[static_cast<size_t>(frame)].buttons ||
                      std::memcmp(s.sticks, recorded[static_cast<size_t>(frame)].sticks, 4) != 0 ||
                      s.connected != recorded[static_cast<size_t>(frame)].connected;
    }
    ZTEST_CHECK_EQ(mismatches, 0);
    ZTEST_CHECK(!zi_replay_active());
    /* After the replay the devices are live again. */
    zi_frame_advance();
    zi_pad_poll(0, &s);
    ZTEST_CHECK(s.buttons & ZI_CROSS);

    /* A recording cut inside its last frame record is refused. */
    {
        std::FILE *f = std::fopen(path.c_str(), "rb");
        std::vector<char> whole(1 << 20);
        whole.resize(std::fread(whole.data(), 1, whole.size(), f));
        std::fclose(f);
        f = std::fopen(path.c_str(), "wb");
        std::fwrite(whole.data(), 1, whole.size() - 5, f);
        std::fclose(f);
        ZTEST_CHECK_EQ(zi_replay_start(path.c_str()), Z_ERROR_CORRUPT);
        ZTEST_CHECK(!zi_replay_active());
    }
    ZTEST_CHECK_EQ(zi_replay_start("/nonexistent/file.zrec"), Z_ERROR_NOT_FOUND);
    {
        std::FILE *f = std::fopen(path.c_str(), "wb");
        std::fputs("not a recording", f);
        std::fclose(f);
        ZTEST_CHECK_EQ(zi_replay_start(path.c_str()), Z_ERROR_FORMAT);
    }
    std::remove(path.c_str());
    check_button_symbols(path);
    zi_shutdown();
    ZTEST_END();
}
