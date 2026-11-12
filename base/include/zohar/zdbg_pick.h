/* The pick tool: click a pixel of the game picture and learn what is there.
 *
 * A pick tells, for one pixel of the game picture:
 * - the draw of the frame that put the pixel there (zr_views_pick): 3D scene, 2D or effect, its
 *   model and block, texture, vertex stage family, blend and depth state and its number in the
 *   frame, with what the game says of the item's owner (an actor, the map, an effect) and of a 2D
 *   draw's tag;
 * - the world point of the 3D scene under the pixel, from the scene's depth;
 * - the shapes of the world layers that are on under the pixel (zdbg_world_pick).
 * The picked draw is marked in the window (zr_views_set_highlight), never in the game picture.
 *
 * How a click reaches the tool, while the debug overlay is shown (F1): a click with Ctrl held on
 * the picture, where no panel is, picks; with the tool armed (the panel's switch or pick.arm) a
 * plain click does. The overlay takes that click, so the game does not see it: the game's mouse
 * bindings get every other click, and with the overlay hidden every click.
 *
 * The tool only looks. While it is in use (the panel open, armed, a pick shown or one waiting) the
 * renderer keeps each frame's draws and the game tags its draws (zdbg_pick_tags_on). Otherwise
 * nothing is kept and the game's tagging is one test per model entry. The game picture, its hash
 * and the game's memory are the same either way.
 *
 * Panel base.pick, actions:
 *   pick.at x=X y=Y [window=1]   picks pixel (X, Y) of the game picture (window=1: of the window,
 *                                 in its drawable pixels) and writes the result to the log
 *   pick.clear                    forgets the pick and its mark
 *   pick.arm on=0|1               a plain click picks
 * For everyone, without the tester tools. Calls are for the main thread. */
#ifndef ZOHAR_ZDBG_PICK_H
#define ZOHAR_ZDBG_PICK_H

#include "zohar/zbase.h"
#include "zohar/zdbg_world.h"
#include "zohar/zr.h"
#include "zohar/zr_views.h"

ZOHAR_EXTERN_C_BEGIN

/* What the game says about the draws of a pick. Each writes a few lines of plain text ('\n'
 * between lines), or nothing. Main thread, the game's threads parked. */
typedef struct ZdbgPickGame {
    /* A scene item: its owner (ZrSceneItemRecord.owner, 0 when the game set none), its model,
     * block and texture set. */
    void (*describe_item)(void *user, const ZrSceneItemRecord *item, char *out, size_t size);
    /* A 2D draw's tag (zr_frame_set_tag). */
    void (*describe_tag)(void *user, uint32_t tag, char *out, size_t size);
    void *user;
} ZdbgPickGame;
void zdbg_pick_set_game(const ZdbgPickGame *game);

/* Registers the panel and the actions for the picture of this context. */
void zdbg_pick_register(ZrContext *render);
/* Once per turn of the program, also while the game is paused: keeps frames while the tool is in
 * use and runs the picks that wait for a frame. */
void zdbg_pick_turn(void);

/* Whether the game should tag its draws now (owners of model entries, tags of 2D draws). */
bool zdbg_pick_tags_on(void);

/* The world point of the last pick, for the free camera's "orbit here". False when the last pick
 * found no 3D scene under its pixel (or there is none). */
bool zdbg_pick_world_point(float out[3]);

/* The last pick. */
typedef struct ZdbgPickResult {
    bool valid;
    float x, y; /* the pixel of the game picture */
    /* zr_views_pick: Z_OK, else why there is no draw (no frame kept: the tool was off when the
     * frame on screen was drawn). */
    int status;
    bool has_draw;
    int draw;  /* its number in the frame, from 0 */
    int draws; /* the frame's draws */
    uint64_t frame;
    ZrViewDrawInfo info;
    /* An effect drawn over the draw (a copy of the picture, as a screen filter draws): its
     * number, -1 for none, and what the game says of it. */
    int over;
    char over_game[160];
    bool has_point;
    float point[3];
    float distance;
    char game[768]; /* what the game says of the draw's item or tag */
    int hits;       /* world shapes under the pixel, of which hit[] holds the first */
    ZdbgWorldHit hit[6];
} ZdbgPickResult;
bool zdbg_pick_result(ZdbgPickResult *out);

/* Picks pixel (x, y) of the game picture: now when the frame on screen was kept with the tool in
 * use, else after the next frames (or at once while the game is paused). */
void zdbg_pick_request(float x, float y);
/* Forgets the pick and its mark. */
void zdbg_pick_clear(void);
void zdbg_pick_set_armed(bool armed);
bool zdbg_pick_armed(void);

/* ---- For the overlay ---- */

/* Whether a plain click picks (armed), and whether the pointer's moves are wanted (armed with the
 * preview on). */
bool zdbg_pick_hover_wanted(void);
/* The pointer is over pixel (x, y) of the game picture, or off it (x < 0): the preview follows it,
 * at most once per turn. */
void zdbg_pick_hover(float x, float y);
/* One line of what is under the pointer, or "" (for a tooltip). */
const char *zdbg_pick_hover_text(void);

ZOHAR_EXTERN_C_END

#endif
