/* Image replacement inside the render services: the pictures that replace the images made from the
 * twins' pixels, looked up by the game path of the twin's file and the image's index, and the dump of those images.
 * See zr_image_update_twin in zohar/zr.h. */
#ifndef ZOHAR_ZR_REPLACE_H
#define ZOHAR_ZR_REPLACE_H

#include "zohar/zfs.h"
#include "zohar/zr.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

namespace zr_replace {

/* A replacement read from its PNG: the stored picture, the original's size times scale on each side,
 * RGBA with alpha on the original's scale (128 opaque). */
struct Picture {
    int width = 0, height = 0;
    int scale = 1;
    std::vector<uint8_t> rgba;
};

/* The replacements and the dump of one context. */
struct State;
State *create();
void destroy(State *s);
/* Where the replacements are looked up. Asks the file system once whether a mount above the game's
 * packs holds a .png file; without one no picture is ever looked up. */
void set_files(State *s, ZfsSystem *files);
/* Where every picture given to find is written once, in the folder of its twin's path, null to stop. */
void set_dump(State *s, const char *folder);
/* Whether find has anything to do: replacements to look up or a dump to write. */
bool active(const State *s);
/* The replacement of picture twin of width by height pixels (rgba on the original's scale), <path>.edit\NN.png,
 * or null; null too for a twin without a path. Writes the picture to the dump first when there is
 * one. A name looked up before is not looked up again while a picture of it is in use or after it
 * was found missing or refused. Safe from any thread. */
std::shared_ptr<const Picture> find(State *s, int width, int height, const uint8_t *rgba, const ZrTwinImage *twin);
/* The relative folder of a twin's pictures in the layout of a mod folder, textures/<path>
 * (zmod_path_of_key): each '\' and ':' of the path a separator. */
std::filesystem::path twin_folder(const char *path);

} // namespace zr_replace

/* For the scene renderer's levels (video.mipmaps): an image whose last update took a replacement
 * gets levels made from the replacement in place of the given ones. True when it had one. */
bool zr_image_replaced_levels(ZrImage *image, int alpha_reference);

#endif
