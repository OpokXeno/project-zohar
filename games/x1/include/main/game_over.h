#ifndef INCLUDE_MAIN_GAME_OVER_H
#define INCLUDE_MAIN_GAME_OVER_H

#include "shared.h"

/*
 * A view of sRender that main/tya_display_setting.c reads: the buffer identities at +0x10
 * to +0x14 and the one at +0x20 (display_buffer_base of XglRenderState).
 */
typedef struct {
    u8 unmodeled_00[0x10];
    u16 width;
    u16 height;
    u16 framebuffer_page;
    u8 unmodeled_16[0x0a];
    u16 buffer_select;
} DrawImageRenderState;

/* Functions and data used by other translation units. */
/* The game-over screen: show the game-over image with its stream, then
 * fade picture and stream volume out together. */
void x1_GameOver(void);
/* The picture of a chapter's end with the save prompt. */
void x1_Intermission(int chapter);

#endif /* INCLUDE_MAIN_GAME_OVER_H */
