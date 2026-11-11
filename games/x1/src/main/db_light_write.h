/*
 * TU-local declarations of main/tu149 (src/main/db_light_write.c).
 */

#ifndef SRC_MAIN_DB_LIGHT_WRITE_H
#define SRC_MAIN_DB_LIGHT_WRITE_H

#include "shared.h"
#include "main/act_1.h"
#include "main/db_light_write.h"
#include "main/exm_2.h"
#include "main/get.h"
#include "main/jthread.h"
#include "main/map_2.h"
#include "main/play.h"
#include "main/tcamera.h"
#include "main/xgl_pad.h"

/*
 * What PAD_getKey (main/game_init_camera.c, PADKeyResult there) fills: the button words of
 * one pad masked, and eight bytes it clears. The cursor and light editors read the stick
 * values from those bytes, so in the original they always read 0 and the stick moves
 * nothing (kept).
 */
struct CursorPadKeyResult {
    u16 held;
    u16 pressed;
    u16 repeat;
    u16 other_buttons;
    signed char flags[8];
};

extern Actor x1_actor[ACTOR_COUNT];
extern XglPadRecord x1_PadData[2];

void x1_PAD_getKey(struct CursorPadKeyResult *result, int port, unsigned int mask);
extern void x1_xglStudioGetCamera(StudioCamera **camera_out, int camera_index);

/*
 * updateCursorMode2 supplies the cursor and an actor position here.  A
 * candidate is eligible only when its xyz distance is below radius; the
 * distance is returned for nearest-candidate selection, otherwise -1.0f.
 */
float x1_ball2point(const Vector4 *cursor_position, const Vector4 *actor_position, float radius);

void x1_MAP_serach(void);
void x1_changeCameraMode(void);
void x1_drawAxis(Matrix4 matrix, float scale);
void x1_updateCursor(int mode);
void x1_updateWind(EXM_WindState *wind);

#endif /* SRC_MAIN_DB_LIGHT_WRITE_H */
