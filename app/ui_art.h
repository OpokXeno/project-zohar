/* The RCSS decorator zohar-art: an episode's picture (launcher_art.h) behind the main screen, as the
 * design demo shows it. The picture's middle 16:9 part fills the window's height with its left edge
 * at a part of the window's width; its wider sides fill a wider window, and in one wider still it
 * grows, cut at the top and bottom. It is dimmed to 80 % and fades out toward the episode list
 * (hidden at 16 % of the width, whole from 50 %) and toward the bar at the bottom (hidden in the
 * lowest 4rem, whole from 30 % of the height). The fades are the colours of a mesh, so no extra pass
 * is drawn. Only the part that shows is read, at about the window's size. */
#ifndef ZOHAR_APP_UI_ART_H
#define ZOHAR_APP_UI_ART_H

#include <string>

/* Registers the decorator. Called after RmlUi starts and before a document uses it. */
void ui_art_register();
/* The picture the decorator made next uses: its file and its left edge in parts of the width.
 * keep: in a window narrower than 16:9 the picture moves left so that this much of it, in parts of
 * the window's height, still shows right of its left edge. Returns a number for the decorator's
 * property, new for each picture: zohar-art(N). */
/* Starts reading the picture on a thread of its own, so that it shows with the launcher's first
 * frame. Its first use takes it; it can be called before RmlUi starts. */
void ui_art_preload(const std::string &path);
/* While the window's size changes (hold), the picture is drawn from the texture there, scaled and cut,
 * instead of being read again at each size. Once the size settles the caller reads it again with
 * ui_art_preload and, once ui_art_ready, makes the decorator anew. The pixels of the texture last made
 * are kept until ui_art_drop, so that a texture RmlUi let go of is made again without reading the file. */
void ui_art_hold(bool hold);
bool ui_art_ready();
void ui_art_drop();
int ui_art_set(const std::string &path, float shift, float keep);
/* Releases GPU textures held by any art slot other than keep_a and keep_b (-1 for none). */
void ui_art_keep(int keep_a, int keep_b);
/* Writes the picture's compressed copy beside it (launcher-art.bc7 for launcher-art.png), which the
 * decorator uses at the picture's own size when the graphics card takes BC7: a quarter of the memory,
 * and read without decoding. Takes about a second: for a thread of its own. True when it is there. */
bool ui_art_compress(const std::string &path);
/* The compressed copy is there and made from the picture as it is. */
bool ui_art_compressed(const std::string &path);

#endif
