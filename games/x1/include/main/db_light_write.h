#ifndef INCLUDE_MAIN_DB_LIGHT_WRITE_H
#define INCLUDE_MAIN_DB_LIGHT_WRITE_H

#include "shared.h"

enum CursorMode { CURSOR_MODE_NONE = -1, CURSOR_MODE_0, CURSOR_MODE_1, CURSOR_MODE_2, CURSOR_MODE_3, CURSOR_MODE_4 };

/* Callback registered on the visualizer cursor by VW_setCursorFunc, invoked
 * with the caller argument stored alongside it. */
typedef void (*CursorCallback)(void *argument);

struct Actor;

/*
 * The visualizer cursor of the event tools (the original's object cursor, 0x60 bytes).
 * VW_setCursorMode writes the mode, VW_setCursor, VW_getCursor and drawCursor use the
 * position, and VW_setCursorFunc stores the callback pair. The word at +0x34 of the
 * original was the attached actor: the plane mode tested the same word as a flag (an actor
 * is attached) and then read the height of the attach offset (+0x44).
 */
typedef struct CursorState {
    enum CursorMode mode;
    int follow;      /* +0x04: how the camera follows the cursor (0 to 2), the stick submode of mode 1 */
    int actor_index; /* +0x08: where the actor search of updateCursorMode2 starts */
    int step;        /* +0x0C: index into the cursor speed table */
    Vector4 position;          /* +0x10 */
    int attach_state;          /* +0x30: 0 while the attached actor follows the cursor */
    struct Actor *attached_actor; /* +0x34 */
    Vector4 attach_offset;     /* +0x40 */
    CursorCallback callback;   /* +0x50 */
    void *callback_argument;   /* +0x54 */
} CursorState;

extern CursorState x1_cursor;

/* Functions and data used by other translation units. */
void x1_EvtTools(void);
void x1_initCursor(void);
void x1_initLight2(void);
void x1_initLight3(void);
void x1_updateLight(int mode);
void x1_drawBox2(Matrix4 *matrix, int color_index);
void x1_drawRect2(Matrix4 *matrix, int color_index);
void x1_VW_setCursorMode(int mode);
void x1_VW_setCursorFunc(CursorCallback callback, void *argument);
void x1_VW_setCursor(const Vector4 *position);
void x1_VW_getCursor(HomogeneousVector *destination);
/* Writes the light setup as script lines (see db_light_write.c). */
void x1_DB_lightWrite(int descriptor);

#endif /* INCLUDE_MAIN_DB_LIGHT_WRITE_H */
