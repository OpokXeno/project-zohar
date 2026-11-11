/* The input module's binding layer with synthetic device events: buttons, axes with thresholds
 * and dead zones, several sources on one control, digital and analog conversions, the wheel,
 * profiles per gamepad model, the pads' gamepads on hot plug, the capture of a new source, the
 * text form and the defaults. */
#include "zohar/zi.h"
#include "ztest.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#define CHECK_TEXT(a, b) ZTEST_CHECK_STR(std::string(a).c_str(), std::string(b).c_str())

namespace {

enum { KEY_Z = 29, KEY_X = 27, KEY_A = 4, KEY_SPACE = 44, KEY_ESCAPE = 41, KEY_UP = 82 };
enum { PAD_SOUTH = 0, PAD_EAST = 1, PAD_START = 6 };
enum { AXIS_LEFT_X = 0, AXIS_LEFT_Y = 1, AXIS_LEFT_TRIGGER = 4 };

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

void wheel(float x, float y) {
    ZpEvent e = {};
    e.type = ZP_EVENT_MOUSE_WHEEL;
    e.x = x;
    e.y = y;
    zi_handle_event(&e);
}

ZiPadState latch(int port) {
    zi_frame_advance();
    ZiPadState s;
    zi_pad_poll(port, &s);
    return s;
}

ZiBinding bind(int control, int source, int code, int threshold = 0, int dead_zone = 0) {
    return {static_cast<uint8_t>(control), static_cast<uint8_t>(source), static_cast<uint16_t>(code),
            static_cast<uint8_t>(threshold), static_cast<uint8_t>(dead_zone)};
}

const int kCross = 14, kCircle = 13, kL2 = 8, kUp = 4;

int port_of(int device) {
    ZiDeviceInfo pads[8];
    int count = zi_gamepad_list(pads, 8);
    for (int i = 0; i < count && i < 8; i++) {
        if (pads[i].device == device)
            return pads[i].port;
    }
    return -2;
}

} // namespace

int main() {
    zi_init();

    /* ---- Defaults: the console's face buttons by position, the keyboard's own layout ---- */
    {
        ZiBinding b[ZI_MAX_BINDINGS];
        ZiTuning t;
        int count = zi_profile_defaults(false, b, ZI_MAX_BINDINGS, &t);
        ZTEST_CHECK_EQ(count, 24);
        ZTEST_CHECK(t.dead_zone == 0 && t.threshold == 50 && t.stick_sensitivity == 100);
        char text[2048];
        zi_bindings_format(b, count, text, sizeof(text));
        std::string s = text;
        ZTEST_CHECK(s.find("cross=pad:south; circle=pad:east; square=pad:west; triangle=pad:north") == 0);
        ZTEST_CHECK(s.find("l2=axis:lefttrigger+; r2=axis:righttrigger+") != std::string::npos);
        ZTEST_CHECK(s.find("left_stick_up=axis:lefty-") != std::string::npos);
        count = zi_profile_defaults(true, b, ZI_MAX_BINDINGS, nullptr);
        zi_bindings_format(b, count, text, sizeof(text));
        s = text;
        ZTEST_CHECK(s.find("cross=key:Z; circle=key:X; square=key:C; triangle=key:V; up=key:Up") == 0);
        ZTEST_CHECK(s.find("start=key:Return; select=key:Backspace") != std::string::npos);
        ZTEST_CHECK(s.find("mouse:") == std::string::npos); /* the mouse is left to the launcher and overlay */
        /* Every action has a source on both. */
        int actions = 0;
        zi_actions(&actions);
        ZTEST_CHECK_EQ(actions, 24);
    }

    /* ---- Text form: round trip, names, per-binding fields, unknown entries ---- */
    {
        std::vector<ZiBinding> in = {bind(kCross, ZI_SOURCE_KEY, KEY_SPACE),
                                     bind(kCross, ZI_SOURCE_MOUSE_BUTTON, 1),
                                     bind(kCircle, ZI_SOURCE_MOUSE_WHEEL, ZI_WHEEL_DOWN),
                                     bind(kL2, ZI_SOURCE_PAD_AXIS_PLUS, AXIS_LEFT_TRIGGER, 30),
                                     bind(ZI_CONTROL_LEFT_STICK_LEFT, ZI_SOURCE_PAD_AXIS_MINUS, AXIS_LEFT_X, 0, 12),
                                     bind(kUp, ZI_SOURCE_KEY, 62), /* F5 */
                                     bind(kUp, ZI_SOURCE_KEY, 92), /* keypad 4 */
                                     bind(kUp, ZI_SOURCE_KEY, 300)};
        char text[1024];
        size_t needed = zi_bindings_format(in.data(), static_cast<int>(in.size()), text, sizeof(text));
        ZTEST_CHECK_EQ(needed, std::strlen(text));
        CHECK_TEXT(std::string(text),
                   std::string("cross=key:Space mouse:left; circle=mouse:wheeldown; up=key:F5 key:Keypad4 key:300; "
                               "l2=axis:lefttrigger+/threshold=30; left_stick_left=axis:leftx-/dead_zone=12"));
        ZiBinding out[16];
        int skipped = -1;
        int count = zi_bindings_parse(text, out, 16, &skipped);
        ZTEST_CHECK_EQ(count, 8);
        ZTEST_CHECK_EQ(skipped, 0);
        char again[1024];
        zi_bindings_format(out, count, again, sizeof(again));
        CHECK_TEXT(std::string(again), std::string(text));
        count = zi_bindings_parse(" cross = key:Z  key:Nothing ; jump=key:A; circle=pad:east axis:leftx*; ", out, 16,
                                  &skipped);
        ZTEST_CHECK_EQ(count, 2);
        ZTEST_CHECK_EQ(skipped, 3);
        ZTEST_CHECK(out[0].control == kCross && out[0].code == KEY_Z && out[1].source == ZI_SOURCE_PAD_BUTTON);
        ZiBinding one = bind(kCross, 0, 0);
        ZTEST_CHECK_EQ(zi_source_parse("axis:righttrigger+/dead_zone=5/threshold=80", &one), Z_OK);
        ZTEST_CHECK(one.control == kCross && one.code == 5 && one.threshold == 80 && one.dead_zone == 5);
        ZTEST_CHECK_EQ(zi_source_parse("axis:righttrigger+/threshold=0", &one), Z_ERROR_FORMAT);
    }

    /* ---- Several sources on one control, the keyboard's profile ---- */
    {
        std::vector<ZiBinding> kb = {bind(kCross, ZI_SOURCE_KEY, KEY_Z), bind(kCross, ZI_SOURCE_KEY, KEY_SPACE),
                                     bind(kCross, ZI_SOURCE_MOUSE_BUTTON, 3),
                                     bind(kCircle, ZI_SOURCE_MOUSE_WHEEL, ZI_WHEEL_UP),
                                     bind(ZI_CONTROL_LEFT_STICK_LEFT, ZI_SOURCE_KEY, KEY_A)};
        ZTEST_CHECK_EQ(zi_profile_set(ZI_PROFILE_KEYBOARD, kb.data(), static_cast<int>(kb.size()), nullptr), Z_OK);
        event(ZP_EVENT_KEY_DOWN, KEY_SPACE);
        ZTEST_CHECK_EQ(latch(0).buttons, ZI_CROSS);
        event(ZP_EVENT_KEY_DOWN, KEY_Z);
        event(ZP_EVENT_KEY_UP, KEY_SPACE);
        ZTEST_CHECK_EQ(latch(0).buttons, ZI_CROSS); /* still held by the other key */
        event(ZP_EVENT_KEY_UP, KEY_Z);
        event(ZP_EVENT_MOUSE_BUTTON, 3, 1);
        ZTEST_CHECK_EQ(latch(0).buttons, ZI_CROSS);
        event(ZP_EVENT_MOUSE_BUTTON, 3, 0);
        ZTEST_CHECK_EQ(latch(0).buttons, 0);
        /* A wheel turn presses for the one frame in which it turned. */
        wheel(0.0f, 1.0f);
        ZTEST_CHECK_EQ(latch(0).buttons, ZI_CIRCLE);
        ZTEST_CHECK_EQ(latch(0).buttons, 0);
        wheel(0.0f, -1.0f); /* down is not bound */
        ZTEST_CHECK_EQ(latch(0).buttons, 0);
        /* A key on a stick direction pushes it fully, to the console's end of the range. */
        event(ZP_EVENT_KEY_DOWN, KEY_A);
        ZTEST_CHECK_EQ(latch(0).sticks[2], 0);
        event(ZP_EVENT_KEY_UP, KEY_A);
        ZTEST_CHECK_EQ(latch(0).sticks[2], 128);
        /* Gamepad sources are refused in the keyboard's profile and the reverse. */
        ZiBinding wrong = bind(kCross, ZI_SOURCE_PAD_BUTTON, 0);
        ZTEST_CHECK_EQ(zi_profile_set(ZI_PROFILE_KEYBOARD, &wrong, 1, nullptr), Z_ERROR_INVALID_ARGUMENT);
        wrong = bind(kCross, ZI_SOURCE_KEY, KEY_Z);
        ZTEST_CHECK_EQ(zi_profile_set(ZI_PROFILE_GAMEPAD, &wrong, 1, nullptr), Z_ERROR_INVALID_ARGUMENT);
        ZiTuning bad = {95, 50, 100};
        ZTEST_CHECK_EQ(zi_profile_set(ZI_PROFILE_GAMEPAD, nullptr, 0, &bad), Z_ERROR_RANGE);
    }

    /* ---- Axes: threshold, dead zone, sensitivity, the range, a digital source on a stick ---- */
    zi_init();
    pad_added(10, "pad-1111-2222");
    {
        /* The trigger presses L2 from half way by default. */
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_TRIGGER, 16000);
        ZTEST_CHECK_EQ(latch(0).buttons, 0);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_TRIGGER, 16384);
        ZTEST_CHECK_EQ(latch(0).buttons, ZI_L2);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_TRIGGER, 0);
        /* The stick on the console's range: 0, 128, 255. */
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, -32768);
        ZTEST_CHECK_EQ(latch(0).sticks[2], 0);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, 32767);
        ZTEST_CHECK_EQ(latch(0).sticks[2], 255);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, 16384);
        ZTEST_CHECK_EQ(latch(0).sticks[2], 191);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, 300);
        ZTEST_CHECK_EQ(latch(0).sticks[2], 129);

        /* A profile with a dead zone of 10%, a threshold of 25% and a sensitivity of 200%. */
        ZiBinding b[ZI_MAX_BINDINGS];
        int count = zi_profile_defaults(false, b, ZI_MAX_BINDINGS, nullptr);
        b[count++] = bind(kUp, ZI_SOURCE_PAD_AXIS_MINUS, AXIS_LEFT_Y, 75);              /* its own threshold */
        b[count++] = bind(kCircle, ZI_SOURCE_PAD_AXIS_PLUS, AXIS_LEFT_TRIGGER);         /* the profile's */
        b[count++] = bind(ZI_CONTROL_LEFT_STICK_DOWN, ZI_SOURCE_PAD_BUTTON, PAD_START); /* digital on a stick */
        ZiTuning t = {10, 25, 200};
        ZTEST_CHECK_EQ(zi_profile_set(ZI_PROFILE_GAMEPAD, b, count, &t), Z_OK);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, 3000); /* inside the dead zone */
        ZTEST_CHECK_EQ(latch(0).sticks[2], 128);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, 3277 + 7372); /* a quarter of what lies past it, doubled */
        ZiPadState s = latch(0);
        ZTEST_CHECK(s.sticks[2] >= 190 && s.sticks[2] <= 192);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, 20000); /* past the full range: held at the end */
        ZTEST_CHECK_EQ(latch(0).sticks[2], 255);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, 0);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_TRIGGER, 9000);
        ZTEST_CHECK_EQ(latch(0).buttons, ZI_L2 | ZI_CIRCLE); /* 27%, past the profile's 25% */
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_TRIGGER, 0);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_Y, -20000); /* 61%: under up's own 75% */
        s = latch(0);
        ZTEST_CHECK_EQ(s.buttons & ZI_UP, 0);
        ZTEST_CHECK_EQ(s.sticks[3], 0); /* while the stick itself is pushed fully up by the sensitivity */
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_Y, -25000);
        ZTEST_CHECK(latch(0).buttons & ZI_UP);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_Y, 0);
        event(ZP_EVENT_GAMEPAD_BUTTON, 10, PAD_START, 1);
        s = latch(0);
        ZTEST_CHECK_EQ(s.sticks[3], 255);
        ZTEST_CHECK(s.buttons & ZI_START);
        event(ZP_EVENT_GAMEPAD_BUTTON, 10, PAD_START, 0);
        /* A binding's own dead zone. */
        ZiBinding own[2] = {bind(ZI_CONTROL_LEFT_STICK_RIGHT, ZI_SOURCE_PAD_AXIS_PLUS, AXIS_LEFT_X, 0, 50),
                            bind(ZI_CONTROL_LEFT_STICK_RIGHT, ZI_SOURCE_PAD_AXIS_PLUS, AXIS_LEFT_Y)};
        ZiTuning plain = {0, 50, 100};
        ZTEST_CHECK_EQ(zi_profile_set(ZI_PROFILE_GAMEPAD, own, 2, &plain), Z_OK);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, 16000);
        ZTEST_CHECK_EQ(latch(0).sticks[2], 128);
        /* Two axes on one direction: the one pushed further counts. */
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, 32767);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_Y, 8192);
        ZTEST_CHECK_EQ(latch(0).sticks[2], 255);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_X, 0);
        ZTEST_CHECK_EQ(latch(0).sticks[2], 159);
        event(ZP_EVENT_GAMEPAD_AXIS, 10, AXIS_LEFT_Y, 0);
    }

    /* ---- Profiles per model, chosen as pads connect, applied at once ---- */
    zi_init();
    {
        ZiBinding swapped[2] = {bind(kCross, ZI_SOURCE_PAD_BUTTON, PAD_EAST),
                                bind(kCircle, ZI_SOURCE_PAD_BUTTON, PAD_SOUTH)};
        ZTEST_CHECK_EQ(zi_profile_set("pad-aaaa-0001", swapped, 2, nullptr), Z_OK);
        pad_added(1, "pad-aaaa-0001"); /* a model with its own profile, pad 1 */
        pad_added(2, "pad-bbbb-0002"); /* any other model: the gamepad profile, pad 2 */
        ZTEST_CHECK_EQ(port_of(1), 0);
        ZTEST_CHECK_EQ(port_of(2), 1);
        event(ZP_EVENT_GAMEPAD_BUTTON, 1, PAD_SOUTH, 1);
        event(ZP_EVENT_GAMEPAD_BUTTON, 2, PAD_SOUTH, 1);
        ZTEST_CHECK_EQ(latch(0).buttons, ZI_CIRCLE);
        ZiPadState s;
        zi_pad_poll(1, &s);
        ZTEST_CHECK(s.connected && s.buttons == ZI_CROSS);
        /* The model's profile removed: that pad follows the gamepad profile from the next frame. */
        ZTEST_CHECK_EQ(zi_profile_remove("pad-aaaa-0001"), Z_OK);
        ZTEST_CHECK_EQ(latch(0).buttons, ZI_CROSS);
        ZTEST_CHECK_EQ(zi_profile_remove(ZI_PROFILE_GAMEPAD), Z_ERROR_INVALID_ARGUMENT);
        /* A profile set for the second model applies while it stays connected. */
        ZTEST_CHECK_EQ(zi_profile_set("pad-bbbb-0002", swapped, 2, nullptr), Z_OK);
        latch(0);
        zi_pad_poll(1, &s);
        ZTEST_CHECK_EQ(s.buttons, ZI_CIRCLE);
        event(ZP_EVENT_GAMEPAD_BUTTON, 1, PAD_SOUTH, 0);
        event(ZP_EVENT_GAMEPAD_BUTTON, 2, PAD_SOUTH, 0);

        /* Hot plug: pad 1's gamepad goes; the second stays on pad 2, a third takes pad 1. */
        event(ZP_EVENT_GAMEPAD_REMOVED, 1);
        latch(0);
        zi_pad_poll(0, &s);
        ZTEST_CHECK(s.connected); /* the keyboard is still there */
        ZTEST_CHECK_EQ(port_of(2), 1);
        pad_added(3, "pad-cccc-0003");
        ZTEST_CHECK_EQ(port_of(3), 0);
        pad_added(4, "pad-dddd-0004");
        ZTEST_CHECK_EQ(port_of(4), -1); /* a third gamepad drives nothing */
        event(ZP_EVENT_GAMEPAD_REMOVED, 3);
        ZTEST_CHECK_EQ(port_of(4), 0); /* until a pad is free */

        /* The keyboard on pad 2 and pad 1 without a gamepad: pad 1 is then not connected. */
        zi_keyboard_set_port(1);
        ZTEST_CHECK_EQ(zi_port_set_gamepad(0, "none"), Z_OK);
        ZTEST_CHECK_EQ(port_of(4), -1);
        ZTEST_CHECK_EQ(port_of(2), 1);
        event(ZP_EVENT_KEY_DOWN, KEY_Z);
        s = latch(0);
        ZTEST_CHECK(!s.connected && s.buttons == 0);
        zi_pad_poll(1, &s);
        ZTEST_CHECK(s.connected && (s.buttons & ZI_CROSS));
        event(ZP_EVENT_KEY_UP, KEY_Z);
        /* Pad 2 asks for a model: that gamepad moves there, the other takes what is left. */
        ZTEST_CHECK_EQ(zi_port_set_gamepad(0, "auto"), Z_OK);
        ZTEST_CHECK_EQ(zi_port_set_gamepad(1, "pad-dddd-0004"), Z_OK);
        ZTEST_CHECK_EQ(port_of(4), 1);
        ZTEST_CHECK_EQ(port_of(2), 0);
        zi_keyboard_set_port(-1);
        ZTEST_CHECK_EQ(zi_keyboard_port(), -1);
        ZTEST_CHECK_EQ(zi_port_set_gamepad(2, "auto"), Z_ERROR_INVALID_ARGUMENT);
    }

    /* ---- Capture: a key, Escape, the time limit, the profile's kind of device ---- */
    zi_init();
    pad_added(7, "pad-1234-5678");
    pad_added(8, "pad-9999-0000");
    {
        ZiBinding found = bind(kCross, 0, 0);
        ZTEST_CHECK_EQ(zi_capture_poll(0, &found), ZI_CAPTURE_IDLE);
        ZTEST_CHECK_EQ(zi_capture_begin(ZI_PROFILE_KEYBOARD, 1000), Z_OK);
        event(ZP_EVENT_GAMEPAD_BUTTON, 7, PAD_SOUTH, 1); /* not the keyboard's */
        event(ZP_EVENT_KEY_DOWN, KEY_X, 1);              /* a key repeat is no press */
        ZTEST_CHECK_EQ(zi_capture_poll(10, &found), ZI_CAPTURE_WAITING);
        event(ZP_EVENT_KEY_DOWN, KEY_SPACE);
        ZTEST_CHECK_EQ(zi_capture_poll(20, &found), ZI_CAPTURE_DONE);
        ZTEST_CHECK(found.control == kCross && found.source == ZI_SOURCE_KEY && found.code == KEY_SPACE);
        ZTEST_CHECK_EQ(zi_capture_poll(30, &found), ZI_CAPTURE_IDLE);
        event(ZP_EVENT_GAMEPAD_BUTTON, 7, PAD_SOUTH, 0);

        zi_capture_begin(ZI_PROFILE_KEYBOARD, 1000);
        wheel(-2.0f, 0.5f);
        ZTEST_CHECK_EQ(zi_capture_poll(20, &found), ZI_CAPTURE_DONE);
        ZTEST_CHECK(found.source == ZI_SOURCE_MOUSE_WHEEL && found.code == ZI_WHEEL_LEFT);

        zi_capture_begin(ZI_PROFILE_KEYBOARD, 1000);
        event(ZP_EVENT_KEY_DOWN, KEY_ESCAPE);
        ZTEST_CHECK_EQ(zi_capture_poll(20, &found), ZI_CAPTURE_CANCELLED);

        zi_capture_begin(ZI_PROFILE_GAMEPAD, 1000);
        ZTEST_CHECK_EQ(zi_capture_poll(999, &found), ZI_CAPTURE_WAITING);
        ZTEST_CHECK_EQ(zi_capture_poll(1000, &found), ZI_CAPTURE_TIMED_OUT);
        ZTEST_CHECK_EQ(zi_capture_poll(1001, &found), ZI_CAPTURE_IDLE);

        zi_capture_begin(ZI_PROFILE_GAMEPAD, 1000);
        zi_capture_cancel();
        ZTEST_CHECK_EQ(zi_capture_poll(10, &found), ZI_CAPTURE_CANCELLED);

        /* A model's capture takes that model's gamepad only; an axis counts from half way. */
        zi_capture_begin("pad-9999-0000", 1000);
        event(ZP_EVENT_GAMEPAD_AXIS, 7, AXIS_LEFT_X, 30000); /* the other model */
        event(ZP_EVENT_GAMEPAD_AXIS, 8, AXIS_LEFT_X, 10000); /* too little */
        ZTEST_CHECK_EQ(zi_capture_poll(10, &found), ZI_CAPTURE_WAITING);
        event(ZP_EVENT_GAMEPAD_AXIS, 8, AXIS_LEFT_X, -20000);
        ZTEST_CHECK_EQ(zi_capture_poll(20, &found), ZI_CAPTURE_DONE);
        ZTEST_CHECK(found.source == ZI_SOURCE_PAD_AXIS_MINUS && found.code == AXIS_LEFT_X);
        /* A trigger, and any gamepad for the gamepad profile. */
        zi_capture_begin(ZI_PROFILE_GAMEPAD, 1000);
        event(ZP_EVENT_GAMEPAD_AXIS, 7, AXIS_LEFT_TRIGGER, 32767);
        ZTEST_CHECK_EQ(zi_capture_poll(20, &found), ZI_CAPTURE_DONE);
        ZTEST_CHECK(found.source == ZI_SOURCE_PAD_AXIS_PLUS && found.code == AXIS_LEFT_TRIGGER);
        /* Escape cancels a gamepad's capture too. */
        zi_capture_begin(ZI_PROFILE_GAMEPAD, 1000);
        event(ZP_EVENT_KEY_DOWN, KEY_ESCAPE);
        ZTEST_CHECK_EQ(zi_capture_poll(20, &found), ZI_CAPTURE_CANCELLED);
    }

    /* ---- The action table of a game, and its names in the text ---- */
    {
        static const ZiAction mine[] = {{"jump", "Jump", 14}, {"walk_left", "Walk left", ZI_CONTROL_LEFT_STICK_LEFT}};
        zi_set_actions(mine, 2);
        int count = 0;
        ZTEST_CHECK(zi_actions(&count) == mine && count == 2);
        ZTEST_CHECK(zi_action_of_control(14) == &mine[0]);
        ZTEST_CHECK(zi_action_of_control(13) == nullptr);
        ZiBinding b[3] = {bind(ZI_CONTROL_LEFT_STICK_LEFT, ZI_SOURCE_KEY, KEY_A), bind(14, ZI_SOURCE_KEY, KEY_Z),
                          bind(13, ZI_SOURCE_KEY, KEY_X)};
        char text[256];
        zi_bindings_format(b, 3, text, sizeof(text));
        /* The game's order and names first, then a control it does not name by the console's name. */
        CHECK_TEXT(std::string(text), std::string("jump=key:Z; walk_left=key:A; circle=key:X"));
        ZiBinding out[4];
        ZTEST_CHECK_EQ(zi_bindings_parse("jump=key:Space; cross=key:Z", out, 4, nullptr), 2);
        ZTEST_CHECK(out[0].control == 14 && out[1].control == 14);
        zi_set_actions(nullptr, 0);
        zi_actions(&count);
        ZTEST_CHECK_EQ(count, 24);
    }

    zi_shutdown();
    ZTEST_END();
}
