/* The effect twins of Episode III: the pictures of the effect files, decoded for the renderer.
 *
 * The effect files of Episode III (.esd, .esp, and the section "esp" of the motion containers .sme)
 * have Episode II's chunk form, and the game's image mapper (sv_get_image_item.c) is Episode II's:
 * list 0, the common package, starts with 0xE0000 bytes and the other lists with 0xF0000, and a
 * reference with the bit 0x100 selects list 0. The twin is therefore the one both games share
 * (engine/zgc_effect_twin.h), built by its builder, and the run time finds it the same way
 * (games/x3/port/x3_effect.c, the entry "twin:effect:<16 hexadecimal digits>" of the render pack).
 *
 * The common package is ef\esp\default.esp, or ef\esp\cfdef.esp in the field (characterResourceTable.c,
 * gXcNameDefaultEsp and gXcNameCfdefEsp): the pairs that the scripts of every effect file name with
 * the bit 0x100 are added to the twins of both. */
#ifndef ZOHAR_X3_EFFECT_TWIN_H
#define ZOHAR_X3_EFFECT_TWIN_H

#include "engine/zgc_effect_twin.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace x3 {

/* True for the two files of the common package. */
bool is_common_effect_package(const std::string &path);

/* The effect files inside a motion container (.sme): the place and size of each section "esp" of the
 * unpacked container in payload. False with error when the container cannot be read. */
bool container_effect_sections(const uint8_t *data, size_t size, std::vector<uint8_t> &payload,
                               std::vector<std::pair<size_t, size_t>> &sections, std::string &error);

/* The twin of one effect file. */
struct EffectTwin {
    uint8_t key[16] = {};       /* the content key of the file's bytes: the twin's name */
    std::string lookup;         /* "effect:<16 digits>", the run time's name of it */
    std::vector<uint8_t> twin;  /* empty for a file without images */
    zgc::EffectTwinReport report;
};

/* Builds the twin of the effect file at data. common_pairs are the pairs of the common package, used
 * when common_package is true. */
bool build_effect_twin(const uint8_t *data, size_t size, bool common_package,
                       const std::vector<zgc::EffectPair> &common_pairs, EffectTwin &out, std::string &error);

} // namespace x3

#endif
