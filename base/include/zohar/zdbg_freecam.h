/* The free camera: a debug view of the game's world from any place, flown with the mouse and the
 * keyboard (or a gamepad), while the game goes on with its own camera underneath.
 *
 * The program keeps the controller here: the pose, its movement on the wall clock, the input it
 * takes, the panel base.freecam and the actions freecam.*. The game draws its world with the pose
 * (zdbg_freecam_view) in place of its own camera, and only in its drawing: everything the game
 * computes with its camera keeps the game's camera. The free camera never changes the game's
 * records, so it needs no tester tools, but it changes the picture: it is refused while an input
 * recording is made or played (a request with force=1 passes, for automated checks).
 *
 * The pose is given in one convention for every game. Up is +y. At yaw 0 and pitch 0 the view
 * looks along -z with +x to its right. Yaw turns to the left as it grows and pitch looks up as it
 * grows, both in radians:
 *     forward = (-sin yaw cos pitch, sin pitch, -cos yaw cos pitch)
 *     right   = (cos yaw, 0, -sin yaw)
 * Roll turns the view about forward and is kept as the game gave it. fov is the game's own field
 * of view angle in radians. A game whose world or angles differ converts in its callbacks.
 *
 * Calls are for the main thread unless they say otherwise. */
#ifndef ZOHAR_ZDBG_FREECAM_H
#define ZOHAR_ZDBG_FREECAM_H

#include "zohar/zbase.h"
#include "zohar/zp.h"

ZOHAR_EXTERN_C_BEGIN

typedef struct ZdbgFreecamPose {
    float position[3];
    float yaw, pitch, roll;
    float fov;
} ZdbgFreecamPose;

/* What the game tells the controller. Called on the main thread while the game's threads wait,
 * or from an action at a safe point of the game. */
typedef struct ZdbgFreecamGame {
    /* The game camera's pose now. False when the game shows no world (a menu, a movie). */
    bool (*game_pose)(void *user, ZdbgFreecamPose *out);
    /* A point to look at for "go to the player": the controlled character's chest, or in a battle
     * the battle camera's target. False when there is none. */
    bool (*player_point)(void *user, float out[3]);
    void *user;
} ZdbgFreecamGame;
void zdbg_freecam_set_game(const ZdbgFreecamGame *game);

/* ---- What the game draws with (any thread) ---- */

/* Whether the free camera is on. One atomic read: the game asks it at each drawing scope. */
bool zdbg_freecam_active(void);

typedef struct ZdbgFreecamView {
    /* Following the game camera: nothing moved it yet, or it was sent home. The game then draws
     * with its own camera's pose through the same path, which must give the same picture. */
    bool attached;
    ZdbgFreecamPose pose; /* valid when not attached */
    uint32_t serial;      /* changes with every change of the pose or of attached */
} ZdbgFreecamView;
/* False when the free camera is off. */
bool zdbg_freecam_view(ZdbgFreecamView *out);

/* Switches of the drawing while the free camera is on. They change only what is drawn. */
enum {
    ZDBG_FREECAM_NO_CULLING = 1u << 0, /* draw what the game left out for its own view */
    ZDBG_FREECAM_NO_FILTERS = 1u << 1, /* no screen filters (motion trails, blurs, captures) */
    ZDBG_FREECAM_NO_FOG = 1u << 2,     /* no fog */
    ZDBG_FREECAM_NO_BARS = 1u << 3     /* no cut scene bars: the whole picture where a game narrows its window */
};
/* The switches in effect: 0 while the free camera is off. Any thread. */
unsigned zdbg_freecam_switches(void);
void zdbg_freecam_set_switch(unsigned bit, bool on);

/* ---- Control ---- */

/* Turns the free camera on, attached to the game camera, or off. Refused while an input
 * recording is made or played unless force is set: then why gets one sentence (may be null) and
 * the result is Z_ERROR_BUSY. Turning it off gives the input back. */
int zdbg_freecam_enable(bool on, bool force, char *why, size_t size);
/* Why the free camera cannot be turned on now (an English sentence), or null. */
const char *zdbg_freecam_refusal(void);
/* Back to the game camera: attached until the next movement. */
void zdbg_freecam_home(void);
/* Puts the camera behind and above the game's player point, looking at it. Z_ERROR_NOT_FOUND
 * when the game has none. */
int zdbg_freecam_to_player(void);
/* Sets the pose and detaches from the game camera. */
void zdbg_freecam_set_pose(const ZdbgFreecamPose *pose);
/* The pose drawn now: the game's while attached. False when off or without a game pose. */
bool zdbg_freecam_current_pose(ZdbgFreecamPose *out);
/* The point that orbiting turns around (Alt and the left mouse button), from a pick of the world
 * for example. Null forgets it: orbiting then turns around a point ahead of the camera. */
void zdbg_freecam_set_orbit_point(const float point[3]);
/* The base speed in world units per second (the wheel changes it), and the field of view. */
float zdbg_freecam_speed(void);
/* The base speed as a sentence for the picture, for a moment after the wheel changed it. False when
 * there is nothing to show. now_ns is the time zdbg_freecam_turn gets. */
bool zdbg_freecam_notice(uint64_t now_ns, char *out, size_t size);
void zdbg_freecam_set_speed(float units_per_second);
void zdbg_freecam_set_fov(float radians);
/* Whether the gamepad flies the camera: left stick moves, right stick looks, the triggers go down
 * and up. Its sticks and triggers do not reach the game then. Off by default. */
void zdbg_freecam_set_pad(bool on);
bool zdbg_freecam_pad(void);
/* Whether the keyboard is left to the game while the camera is on, so that the player can be
 * walked under a view that stays where it is. The mouse still looks, orbits and changes the speed.
 * F10 switches it while the camera is on. Off by default. */
void zdbg_freecam_set_game_keys(bool on);
bool zdbg_freecam_game_keys(void);

/* ---- Input ----
 *
 * The program gives every platform event to zdbg_freecam_event twice: before the debug overlay
 * sees it (ZDBG_FREECAM_BEFORE_OVERLAY: taken only while the mouse looks or orbits, so that the
 * overlay does not take a drag that began on the picture) and after, when the overlay did not use
 * it (ZDBG_FREECAM_AFTER_OVERLAY). True means the event was taken and goes no further: neither to
 * the overlay nor to the game's input. Releases (a key up, a mouse button up) always go on to the
 * game's input too, so that nothing it saw pressed stays pressed. While the camera is on it
 * takes W, A, S, D, Q, E, Shift, Ctrl, Alt, Home, P, K, [ and ], the right mouse button, the left
 * one with Alt, the wheel, and with the gamepad mode the sticks and triggers. */
enum { ZDBG_FREECAM_BEFORE_OVERLAY = 0, ZDBG_FREECAM_AFTER_OVERLAY = 1 };
bool zdbg_freecam_event(const ZpEvent *event, int phase);
/* The toggle key: F9. The program checks it itself, among its own function keys. */
enum { ZDBG_FREECAM_TOGGLE_SCANCODE = 66 };
/* Once per main turn and while the game is held: moves the pose by the keys and sticks held, for
 * the wall time since the last turn. input_blocked: the program's settings page has the input;
 * everything held is let go. */
void zdbg_freecam_turn(uint64_t now_ns, bool input_blocked);
/* Lets go of every key, button and stick the camera holds and gives the mouse pointer back. */
void zdbg_freecam_release_input(void);
/* The window for the relative mouse, and where events go that the game's input must see when
 * the camera takes or gives back the gamepad's sticks (the program gives zi_handle_event). */
void zdbg_freecam_set_platform(ZpWindow *window, void (*game_input)(const ZpEvent *event));
/* What keeps a shot: the action freecam.save, its button and the key K give it the pose drawn now, null
 * when the game shows no world (a movie). result gets one sentence. Null for none: the panel then has no button. */
typedef int (*ZdbgFreecamSave)(void *user, const ZdbgFreecamPose *pose, char *result, size_t size);
void zdbg_freecam_set_save(ZdbgFreecamSave save, void *user);
/* Whether the mouse is held for looking or orbiting. */
bool zdbg_freecam_mouse_held(void);

/* Registers the actions freecam.*, and with with_panel the panel base.freecam. */
void zdbg_freecam_register(bool with_panel);
/* Off, the default speed, switches and field of view, no game, no platform: for tests. */
void zdbg_freecam_reset(void);

ZOHAR_EXTERN_C_END

#endif
