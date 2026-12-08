/* The balloon work page of Episode III on the render services (x3_balloon.c).
 *
 * The original drew the parts of a balloon (the nine-piece frame, the tail wedge and the text) opaque into a work page of
 * picture memory and pasted the whole with a fixed alpha, so that parts that overlap do not blend twice. Here the work page
 * is the auxiliary target of the render services (zr_target_aux_begin), 512 by 448 drawing units like the original's page,
 * so it follows the internal resolution. There is no page address and no packet word. Between x3_balloonWorkBegin and
 * x3_balloonWorkEnd every 2D draw of the frame (x3_draw_*, the font) lands in the work page, in the work page's own units:
 * the balloon's top left corner is at (0, 0). The target starts empty at each begin, which is the clear the original made. */
#ifndef X3_BALLOON_H
#define X3_BALLOON_H

#include <stdint.h>

/* Opens the work page, empty. A call while it is open does nothing. Without a frame (draws muted) nothing opens. While it
 * is open the 2D anchor is the centre one, whatever the interface set, because the page is not the picture. */
void x3_balloonWorkBegin(void);
/* Closes the work page, so that the draws that follow go to the picture again. Nothing when it is not open. */
void x3_balloonWorkEnd(void);
/* 1 while the work page is open. */
int x3_balloonWorkIsOpen(void);
/* Locks the open work page's alpha channel so later draws only write RGB. */
void x3_balloonWorkLockAlpha(void);
/* 1 while the work page is open and its alpha channel is locked. */
int x3_balloonWorkRgbOnly(void);

/* One textured sprite into the work page, for the frame pieces. The corners are values of the original's vertex registers
 * (sixteenths of a unit with the drawing origin added, as the code of the window frame computes them), u and v are texels
 * in sixteenths. tex0 is the original's packed texture word of the font sheet the pieces come from (x3_draw_texture_word).
 * rgba has red in the low byte and alpha on the original's scale. */
void x3_balloonWorkSprite(uint64_t tex0, int u0, int v0, int u1, int v1, int x0, int y0, int x1, int y1, uint32_t rgba);

/* The balloon pasted on the picture: the work page's part uv (u0, v0, u1, v1 in texels) placed at rect (x0, y0, x1, y1 in
 * the original's vertex units, drawing origin added) with a fixed alpha (0 to 128), which blends the page over what lies
 * under it. Call x3_balloonWorkEnd first. */
void x3_balloonPasteSprite(const float *uv, const float *rect, int alpha);
/* The flash that goes over a pasted balloon: the same part, enlarged by grow (in the original's vertex units) on every side,
 * filled with the colour (red, green, blue 0 to 255) at the alpha (the original's scale) of the page's own alpha. */
void x3_balloonPasteFlash(const float *uv, const float *rect, float grow, unsigned alpha, unsigned red, unsigned green,
                          unsigned blue);

/* Around the print of the text of a balloon: the text is drawn into the work page, which has no wide picture, so the
 * anchor of what is queued is the centre one. Begin returns the anchor to give back to End. */
int x3_balloonTextBegin(void);
void x3_balloonTextEnd(int anchor);

#endif
