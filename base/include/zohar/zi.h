/* Input: logical pads built from gamepads, the keyboard and the mouse, with remapping
 * and a per-frame record and replay.
 *
 * The module is fed with platform events on the main thread. The pad state is latched
 * once per logic frame by zi_frame_advance, so every read within a frame agrees and a
 * replay gives the game exactly what the recording gave it. zi_pad_poll may be called
 * from any thread. */
#ifndef ZOHAR_ZI_H
#define ZOHAR_ZI_H

#include "zohar/zbase.h"
#include "zohar/zp.h"

ZOHAR_EXTERN_C_BEGIN

#define ZI_PORTS 2

/* Button bits of a logical pad, in the original controller's layout. A set bit is a pressed button. */
enum {
    ZI_SELECT = 0x0001,
    ZI_L3 = 0x0002,
    ZI_R3 = 0x0004,
    ZI_START = 0x0008,
    ZI_UP = 0x0010,
    ZI_RIGHT = 0x0020,
    ZI_DOWN = 0x0040,
    ZI_LEFT = 0x0080,
    ZI_L2 = 0x0100,
    ZI_R2 = 0x0200,
    ZI_L1 = 0x0400,
    ZI_R1 = 0x0800,
    ZI_TRIANGLE = 0x1000,
    ZI_CIRCLE = 0x2000,
    ZI_CROSS = 0x4000,
    ZI_SQUARE = 0x8000
};
enum { ZI_KIND_NONE = 0, ZI_KIND_DIGITAL = 1, ZI_KIND_ANALOG = 2 };

typedef struct ZiPadState {
    uint16_t buttons;    /* ZI_ bits */
    uint8_t sticks[4];   /* right x, right y, left x, left y: 0 to 255, 128 at rest */
    uint8_t pressure[8]; /* all 0: pressure is reported as absent */
    uint8_t connected, kind;
} ZiPadState;

/* Logical controls a source can be bound to: the sixteen buttons by bit index 0 to 15, then the stick directions. */
enum {
    ZI_CONTROL_BUTTON_FIRST = 0, /* + bit index */
    ZI_CONTROL_LEFT_STICK_LEFT = 16,
    ZI_CONTROL_LEFT_STICK_RIGHT,
    ZI_CONTROL_LEFT_STICK_UP,
    ZI_CONTROL_LEFT_STICK_DOWN,
    ZI_CONTROL_RIGHT_STICK_LEFT,
    ZI_CONTROL_RIGHT_STICK_RIGHT,
    ZI_CONTROL_RIGHT_STICK_UP,
    ZI_CONTROL_RIGHT_STICK_DOWN,
    ZI_CONTROL_COUNT
};
enum {
    ZI_SOURCE_KEY = 1,           /* code: scancode */
    ZI_SOURCE_MOUSE_BUTTON = 2,  /* code: button number */
    ZI_SOURCE_PAD_BUTTON = 3,    /* code: gamepad button */
    ZI_SOURCE_PAD_AXIS_PLUS = 4, /* code: gamepad axis, positive half */
    ZI_SOURCE_PAD_AXIS_MINUS = 5 /* code: gamepad axis, negative half */
};
typedef struct ZiBinding {
    uint8_t control; /* ZI_CONTROL_ */
    uint8_t source;  /* ZI_SOURCE_ */
    uint16_t code;
} ZiBinding;

void zi_init(void);
void zi_shutdown(void);
/* Feeds a platform event. Gamepads go to the first free port as they appear. */
void zi_handle_event(const ZpEvent *event);
/* While blocked the game sees pads at rest (the overlay has the input). */
void zi_set_blocked(bool blocked);

/* Latches the pad states for the next logic frame. Called once per logic frame.
 * During a replay the states come from the recording instead of the devices. */
void zi_frame_advance(void);
/* Marks an anchor reached in the current logic frame, for recordings. */
void zi_anchor(uint32_t anchor_id);
void zi_pad_poll(int port, ZiPadState *out);
/* Motor strengths 0 to 255, as the game sets them. They last until changed. */
void zi_pad_rumble(int port, uint8_t small_motor, uint8_t large_motor);

/* Bindings of a port. zi_bind_get returns the number of bindings. */
int zi_bind_get(int port, ZiBinding *out, int max);
int zi_bind_set(int port, const ZiBinding *bindings, int count);
void zi_bind_defaults(int port);

/* Record and replay of the latched pad states, one record per logic frame. */
int zi_record_start(const char *path, const char *game_id, uint32_t rate_millihertz, const char *start_state);
int zi_record_stop(void);
int zi_replay_start(const char *path);
int zi_replay_active(void);
/* Frames latched since zi_init, and frames left in the replay. */
uint64_t zi_frame_count(void);
uint64_t zi_replay_frames_left(void);

ZOHAR_EXTERN_C_END

#endif
