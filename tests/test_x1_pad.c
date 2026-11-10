/* The game's pad module on the logical pads: button words, edges, repeats and sticks in the
 * game's record follow a scripted input sequence. */
#include "shared.h"
#include "main/xgl_pad.h"
#include "zohar/zi.h"

#undef printf

void x1_xglPadInitial(void);
extern XglPadRecord x1_PadData[2];

static int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                             \
        }                                                                                                              \
    } while (0)

static void event(int type, int a, int b, int c) {
    ZpEvent e;
    memset(&e, 0, sizeof(e));
    e.type = type;
    e.a = a;
    e.b = b;
    e.c = c;
    zi_handle_event(&e);
}

static void frame(void) {
    zi_frame_advance();
    x1_xglPadRead();
}

/* Button bits of the game's record. */
enum { GAME_CROSS = 0x0040, GAME_UP = 0x1000, GAME_START = 0x0800, GAME_L2 = 0x0001 };

int main(void) {
    zi_init();
    x1_xglPadInitial();
    XglPadRecord *pad = &x1_PadData[0];

    /* A few reads take the controller through its setup to the ready state. */
    for (int i = 0; i < 8; i++)
        frame();
    CHECK(pad->setup_state == 0xff);
    CHECK(pad->buttons == 0 && pad->pressed == 0);
    CHECK(pad->actuator_count == 2);

    /* Press cross: down and pressed in the first frame, only down afterwards. */
    event(ZP_EVENT_KEY_DOWN, 29, 0, 0);
    frame();
    CHECK(pad->buttons == GAME_CROSS);
    CHECK(pad->pressed == GAME_CROSS);
    CHECK(pad->released == 0);
    frame();
    CHECK(pad->buttons == GAME_CROSS && pad->pressed == 0);
    /* Release: one frame of the released bit. */
    event(ZP_EVENT_KEY_UP, 29, 0, 0);
    frame();
    CHECK(pad->buttons == 0 && pad->released == GAME_CROSS);
    frame();
    CHECK(pad->released == 0);

    /* Hold up: the repeat bit comes back at intervals after a delay. */
    event(ZP_EVENT_KEY_DOWN, 82, 0, 0);
    int repeats = 0, first_repeat = -1;
    for (int i = 0; i < 60; i++) {
        frame();
        CHECK(pad->buttons == GAME_UP);
        if (pad->repeated & GAME_UP) {
            repeats++;
            if (repeats == 2 && first_repeat < 0)
                first_repeat = i;
        }
    }
    CHECK(repeats >= 3);     /* the press itself and at least two repeats within two seconds */
    CHECK(first_repeat > 3); /* the first repeat waits for the delay */
    event(ZP_EVENT_KEY_UP, 82, 0, 0);
    frame();

    /* The left stick pushed right on a gamepad. */
    event(ZP_EVENT_GAMEPAD_ADDED, 9, 0, 0);
    event(ZP_EVENT_GAMEPAD_AXIS, 9, 0, 32767);
    event(ZP_EVENT_GAMEPAD_BUTTON, 9, 6, 1);     /* start */
    event(ZP_EVENT_GAMEPAD_AXIS, 9, 4, 32767);   /* left trigger: L2 */
    frame();
    CHECK(pad->buttons == (GAME_START | GAME_L2));
    CHECK(pad->position[2] == 127);  /* left stick x, centred on zero */
    CHECK(pad->axis[2] == 127);
    CHECK(pad->position[0] == 0 && pad->position[1] == 0);

    /* Port 2 without a device stays in the probe state with no buttons. */
    CHECK(x1_PadData[1].setup_state == 0 && x1_PadData[1].buttons == 0);

    /* The game's motor bytes reach the device layer without trouble. */
    pad->actuator[0] = 1;
    pad->actuator[1] = 200;
    frame();
    CHECK(pad->actuator[0] == 0 && pad->actuator[1] == 0);

    printf("pad module: %d failures\n", failures);
    return failures ? 1 : 0;
}
