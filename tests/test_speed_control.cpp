/* The speed of the game that the player asks for: how the layers combine, the fast-forward
 * control's sources fed with synthetic events, and the session's layer driving the frame clock. */
#include "speed_control.h"

#include "program_controls.h"

#include "zohar/za_dev.h"
#include "zohar/zcfg.h"
#include "zohar/zp.h"
#include "zohar/zrt.h"
#include "zohar/zstr.h"
#include "ztest.h"

#include <cstdio>
#include <cstring>

namespace {

bool g_battle = false;
bool in_battle() {
    return g_battle;
}
bool g_cutscene = false;
bool in_cutscene() {
    return g_cutscene;
}

ZpEvent key(int type, int scancode, int repeat = 0) {
    ZpEvent e = {};
    e.type = type;
    e.a = scancode;
    e.b = repeat;
    return e;
}
ZpEvent pad_button(int button, int down) {
    ZpEvent e = {};
    e.type = ZP_EVENT_GAMEPAD_BUTTON;
    e.a = 0;
    e.b = button;
    e.c = down;
    return e;
}
const int kTab = 43;       /* the scancode of Tab */
const int kTouchpad = 20;  /* the platform library's number of the touchpad button */

void test_resolve() {
    SpeedLayers l;
    SpeedSource by = SPEED_SOURCE_DEBUG;
    ZTEST_CHECK_EQ(speed_resolve(l, &by), 100);
    ZTEST_CHECK_EQ(by, SPEED_SOURCE_NONE);
    l.fast_forward = true;
    l.fast_forward_percent = 200;
    ZTEST_CHECK_EQ(speed_resolve(l, &by), 200);
    ZTEST_CHECK_EQ(by, SPEED_SOURCE_FAST_FORWARD);
    /* The battle speed applies only in a battle, and the faster of the two counts. */
    l = SpeedLayers();
    l.battle_percent = 300;
    ZTEST_CHECK_EQ(speed_resolve(l, &by), 100);
    l.in_battle = true;
    ZTEST_CHECK_EQ(speed_resolve(l, &by), 300);
    ZTEST_CHECK_EQ(by, SPEED_SOURCE_BATTLE);
    l.fast_forward = true;
    l.fast_forward_percent = 200;
    ZTEST_CHECK_EQ(speed_resolve(l, &by), 300);
    ZTEST_CHECK_EQ(by, SPEED_SOURCE_BATTLE);
    l.fast_forward_percent = 400;
    ZTEST_CHECK_EQ(speed_resolve(l, &by), 400);
    ZTEST_CHECK_EQ(by, SPEED_SOURCE_FAST_FORWARD);
    l.fast_forward_percent = 300;
    speed_resolve(l, &by);
    ZTEST_CHECK_EQ(by, SPEED_SOURCE_FAST_FORWARD); /* the same speed: the key the player uses */
    /* The panel's speed wins while it is set, whatever the player asks, even a slower one. */
    l.debug_percent = 50;
    ZTEST_CHECK_EQ(speed_resolve(l, &by), 50);
    ZTEST_CHECK_EQ(by, SPEED_SOURCE_DEBUG);
    l.debug_percent = 100;
    ZTEST_CHECK_EQ(speed_resolve(l, nullptr), 300);
    ZTEST_CHECK_EQ(speed_factor_percent(0), 150);
    ZTEST_CHECK_EQ(speed_factor_percent(3), 400);
    ZTEST_CHECK_EQ(speed_battle_percent(0), 0);
    ZTEST_CHECK_EQ(speed_battle_percent(2), 200);
}

/* The fast forward is a program control: its handler is the speed module's. */
ProgramControls *g_controls = nullptr;
bool fast_forward_handler(void *, bool down) {
    speed_fast_forward_control(down);
    return down;
}
/* A press or release of a source, as the platform sends it. Returns whether a press was used. */
bool send(const ZpEvent &e, bool overlay_used = false) {
    return program_controls_event(g_controls, &e, overlay_used);
}
void press_tab() { send(key(ZP_EVENT_KEY_DOWN, kTab)); }
void release_tab() { send(key(ZP_EVENT_KEY_UP, kTab)); }

void test_options_and_layer() {
    zstr_add("speed.indicator.fast", "Fast forward x{1}");
    zstr_add("speed.indicator.battle", "Battle speed x{1}");
    ZcfgRegistry *r = zcfg_registry_create();
    SpeedOptions o;
    speed_register_options(r, &o);
    /* The control's own sources: the table gives them their defaults. */
    std::vector<ZcfgOption *> program;
    int count = 0;
    const ProgramControlDef *defs = program_control_defs(&count);
    for (int i = 0; i < count; i++)
        program.push_back(zcfg_register_string(r, (std::string("input.program.") + defs[i].name).c_str(), defs[i].defaults, nullptr));
    ZcfgOption *sources = program[static_cast<size_t>(program_control_index("fast_forward"))];
    ZTEST_CHECK_STR(zcfg_get_string(sources), "key:Tab pad:misc1 pad:touchpad");
    g_controls = program_controls_create(program);
    program_controls_on(g_controls, "fast_forward", fast_forward_handler, nullptr);
    /* What the player gets before choosing anything. */
    ZTEST_CHECK_EQ(speed_factor_percent(zcfg_get_int(o.factor)), 200);
    ZTEST_CHECK_EQ(zcfg_get_int(o.mode), SPEED_MODE_HOLD);
    ZTEST_CHECK(zcfg_get_bool(o.indicator));
    ZTEST_CHECK_EQ(speed_battle_percent(zcfg_get_int(o.battle)), 0);
    ZTEST_CHECK_EQ(zcfg_set_from_text(o.factor, "3"), Z_OK);
    ZTEST_CHECK_EQ(speed_factor_percent(zcfg_get_int(o.factor)), 300);
    zcfg_reset(o.factor);

    zrt_clock_set_mode(ZRT_CLOCK_TIMER);
    zrt_clock_set_speed(ZRT_SPEED_NORMAL);
    ZGameModule game = {};
    game.in_battle = in_battle;
    game.in_cutscene = in_cutscene;
    SpeedStart start;
    start.options = o;
    start.game = &game;
    start.player_layers = true;
    speed_start(start);
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 100); /* nothing used: the normal speed */
    ZTEST_CHECK(speed_indicator_text().empty());

    /* Hold the key: double speed, and the normal speed again when it is let go. */
    press_tab();
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 200);
    ZTEST_CHECK_EQ(speed_source(), SPEED_SOURCE_FAST_FORWARD);
    ZTEST_CHECK_STR(speed_indicator_text().c_str(), "Fast forward x2");
    zcfg_set_bool(o.indicator, false);
    ZTEST_CHECK(speed_indicator_text().empty());
    zcfg_set_bool(o.indicator, true);
    release_tab();
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 100);

    /* The gamepad's touchpad button and a press that the overlay took (no fast forward) and a lost focus. */
    send(pad_button(kTouchpad, 1));
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 200);
    send(pad_button(kTouchpad, 0));
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 100);
    send(key(ZP_EVENT_KEY_DOWN, kTab), true);
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 100);
    send(key(ZP_EVENT_KEY_UP, kTab));
    press_tab();
    ZpEvent lost = {};
    lost.type = ZP_EVENT_FOCUS_LOST;
    send(lost);
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 100);

    /* A movie keeps its pace: the clock's audio mode has no speed, and no mark is shown. */
    press_tab();
    zrt_clock_set_mode(ZRT_CLOCK_AUDIO);
    speed_control_turn();
    ZTEST_CHECK(speed_indicator_text().empty());
    zrt_clock_set_mode(ZRT_CLOCK_TIMER);
    release_tab();
    speed_control_turn();

    /* Toggle mode: a press turns it on, the next one off, the release does nothing. */
    zcfg_set_from_text(o.mode, "toggle");
    speed_control_turn();
    press_tab();
    release_tab();
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 200);
    press_tab();
    release_tab();
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 100);
    zcfg_reset(o.mode);

    /* The battle speed applies while the game says a battle runs, and only then. */
    zcfg_set_from_text(o.battle, "3");
    g_battle = false;
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 100);
    g_battle = true;
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 300);
    ZTEST_CHECK_EQ(speed_source(), SPEED_SOURCE_BATTLE);
    ZTEST_CHECK_STR(speed_indicator_text().c_str(), "Battle speed x3");
    /* The key in the battle: the faster of the two. */
    speed_fast_forward_command(1);
    ZTEST_CHECK_EQ(zrt_clock_speed(), 300);
    zcfg_set_from_text(o.battle, "1.5");
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 200);
    speed_fast_forward_command(0);
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 150);
    g_battle = false;
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 100);

    /* The panel's layer wins and gives the speed back to the others. */
    speed_fast_forward_command(1);
    speed_set_debug(400);
    ZTEST_CHECK_EQ(zrt_clock_speed(), 400);
    ZTEST_CHECK_EQ(speed_source(), SPEED_SOURCE_DEBUG);
    ZTEST_CHECK(speed_debug_set());
    speed_set_debug(ZRT_SPEED_NORMAL);
    ZTEST_CHECK(!speed_debug_set());
    ZTEST_CHECK_EQ(zrt_clock_speed(), 200); /* the fast forward is still on */
    speed_fast_forward_command(-1);
    ZTEST_CHECK_EQ(zrt_clock_speed(), 100);

    /* Audio speed matches fast-forward only during in-game cutscenes (never field, battle, or movies). */
    g_cutscene = false;
    g_battle = false;
    press_tab();
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 200);
    ZTEST_CHECK(za_dev_speed_scale() == 1.0);
    g_cutscene = true;
    speed_control_turn();
    ZTEST_CHECK(za_dev_speed_scale() == 2.0);
    zcfg_set_from_text(o.factor, "4");
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 400);
    ZTEST_CHECK(za_dev_speed_scale() == 4.0);
    /* Pre-rendered movie (audio clock mode) keeps normal audio speed even inside an event scene. */
    zrt_clock_set_mode(ZRT_CLOCK_AUDIO);
    speed_control_turn();
    ZTEST_CHECK(za_dev_speed_scale() == 1.0);
    zrt_clock_set_mode(ZRT_CLOCK_TIMER);
    speed_control_turn();
    ZTEST_CHECK(za_dev_speed_scale() == 4.0);
    /* Leaving the cutscene or releasing fast-forward immediately restores normal audio speed. */
    g_cutscene = false;
    speed_control_turn();
    ZTEST_CHECK(za_dev_speed_scale() == 1.0);
    g_cutscene = true;
    speed_control_turn();
    ZTEST_CHECK(za_dev_speed_scale() == 4.0);
    release_tab();
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 100);
    ZTEST_CHECK(za_dev_speed_scale() == 1.0);
    /* speed_stop resets audio speed even if stopped mid-cutscene fast-forward. */
    press_tab();
    speed_control_turn();
    ZTEST_CHECK(za_dev_speed_scale() == 4.0);
    speed_stop();
    ZTEST_CHECK(za_dev_speed_scale() == 1.0);
    g_cutscene = false;
    release_tab();
    zcfg_reset(o.factor);

    /* Without the player's layers (a deterministic run, a recording) nothing of it acts. */
    start.player_layers = false;
    speed_start(start);
    g_battle = true;
    press_tab();
    speed_fast_forward_command(1);
    speed_control_turn();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 100);
    speed_set_debug(50);
    ZTEST_CHECK_EQ(zrt_clock_speed(), 50); /* the panel is not the player's */
    speed_stop();
    ZTEST_CHECK_EQ(zrt_clock_speed(), 100);
    zcfg_registry_destroy(r);
}

} // namespace

int main() {
    zp_init("zohar-test");
    test_resolve();
    test_options_and_layer();
    ZTEST_END();
}
