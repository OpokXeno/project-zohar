/* Pictures of the battle interface and of the print module (ov01/menu.c, main/end_print.c).
 *
 * The original uploaded a texture set into texture memory and drew sprites that read a
 * window of that memory through a palette. The battle interface reads one upload through
 * several palettes (the status sheet data\yamamoto\stat\stat.xtx is read through seven), so
 * the lookup of x1_texture_set_image, which does not take the palette, cannot tell those
 * pictures apart. This glue reads the twin of the set itself and finds a picture by all of
 * its window values, the palette included. */
#ifndef X1_BATTLE_UI_H
#define X1_BATTLE_UI_H

#include "zohar/zr.h"

/* The palette block of a window read without a palette. */
#define X1_BATTLE_UI_NO_PALETTE 0xFFFFFFFFu

/* The blocks of texture memory where the original placed the sets these files draw from:
 * the texture area that xglPacketTextureTrans uploads to (word 0xE0000) and the window
 * texture area that endPrintWinTexLoad uploads to (word 0xF0000). A texture base or a
 * palette base of the original less the area's block is the block counted from the set's
 * load address, as the twin counts it. */
#define X1_BATTLE_UI_SET_AREA 0x3800u
#define X1_BATTLE_UI_WINDOW_AREA 0x3C00u

/* The image of a window of the twin of the set that was read to buffer (x1_picture_set_load):
 * base and palette blocks counted from the set's load address, the buffer width in units of
 * 64 texels, the pixel format (X1_TEXTURE_FORMAT_ in x1_boot.h). width and height receive
 * the image's size. Null when the buffer has no set, when the twin has no such window or
 * when there is no session. A missing window is logged once. */
ZrImage *x1_battle_ui_texture(const void *buffer, unsigned int base_block, unsigned int buffer_width,
                              unsigned int pixel_format, unsigned int palette_block, int *width, int *height);

/* The same, with the place of the image's top left texel in the window: a texel (u, v) of the
 * original is pixel (u - left, v - top) of the image. */
ZrImage *x1_battle_ui_texture_at(const void *buffer, unsigned int base_block, unsigned int buffer_width,
                                 unsigned int pixel_format, unsigned int palette_block, int *left, int *top,
                                 int *width, int *height);

/* The same for the set of the file at game_path, without a buffer: for drawing code that
 * knows the file its texture set was read from (a monitor's sheet, main/unit6003.c). */
ZrImage *x1_battle_ui_texture_of_path(const char *game_path, unsigned int base_block, unsigned int buffer_width,
                                      unsigned int pixel_format, unsigned int palette_block, int *left, int *top,
                                      int *width, int *height);

/* The image to draw a sprite from, for a sprite that reads the window texels u0, v0 to u1, v1
 * (either corner first, the end beyond the last texel) of drawn, an image this file gave. With
 * the Xbox set and a sprite inside a button of the picture (x1_buttons_picture_part), a copy
 * of the picture with the Xbox buttons painted in (x1_buttons_paint), made at its first use and
 * kept with the picture. The copy is a twin of its own, the picture's path with "#xbox" after it,
 * with the picture's index and window, which a mod can replace apart from the picture. Otherwise
 * drawn itself. Ask it for every sprite: the set can change from one frame to the next. */
ZrImage *x1_battle_ui_buttons(ZrImage *drawn, int u0, int v0, int u1, int v1);

/* The same for a picture of a texture set of the engine (x1_texture_set_image_palette in
 * x1_boot.h), drawn whole or in part, as the casino draws its pages: drawn is the image the set
 * gave for these window values, and the sprite reads its texels u0, v0 to u1, v1. The painted
 * copy is the twin "<path>#xbox" with the picture's index, kept until x1_battle_ui_release or
 * until the set gives another image. */
struct ZgsTextureSet;
ZrImage *x1_texture_set_buttons(struct ZgsTextureSet *set, ZrImage *drawn, unsigned int base_block,
                                unsigned int buffer_width, unsigned int pixel_format, unsigned int palette_block,
                                int u0, int v0, int u1, int v1);
/* Forgets any painted button copies cached for set, when set is closed. */
void x1_texture_set_buttons_release(const struct ZgsTextureSet *set);

/* Forgets every image and twin, for a render context that goes away. */
void x1_battle_ui_release(void);

#endif
