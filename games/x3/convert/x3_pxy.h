/* The models of Episode III: where they are in the game's files, and what forms their vertices take.
 *
 * The model file has Episode II's form (engine/zgc_pxy.h reads both games, with Episode III's two
 * new vertex forms: fixed point and without normals). What is new is where the models are:
 *   - loose model files (.pxy), the minigame's and those of the folder mdl\map\ev
 *   - the section "pxy" of an Xc container (x3_xc.h): characters (.chr), weapons (.wpn), battle and
 *     field maps (.map, the field maps unpacked first), the menu files mnu\umn.bin and
 *     mnu\skillbg.bin, and the containers inside mdl\pac\items.chp
 *   - the unpacked event packs (.xep) of the disc packs, which hold models and texture sets one after
 *     the other, each starting at a multiple of 16 bytes
 * A model can name a second model at an offset from its own start (header +0xD0): the copy inside a
 * map file that carries the animated parts. It is a model of its own with its own twin.
 *
 * The water field of the header (+0xC0, the offset of the water data) is 0 in most models of
 * Episode III, where Episode II always set it: 0 means the model has no water. The converter does
 * not read it, the game's model library does. */
#ifndef ZOHAR_X3_PXY_H
#define ZOHAR_X3_PXY_H

#include "engine/zgc_pxy.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace x3 {

/* A model inside some bytes. */
struct ModelPlace {
    size_t offset = 0; /* from the start of the bytes */
    size_t length = 0; /* the size its header states */
    uint32_t ordinal = 0; /* 0 the first model of a chain, 1 the second model it names */
};

/* The models of a model image at data: the model there and the second model it names, if any. */
void model_chain(const uint8_t *data, size_t size, std::vector<ModelPlace> &places);

/* The models of bytes that hold models and other things one after the other: every model chain that
 * starts at a multiple of 16 bytes, stepping over each model found. */
void scan_models(const uint8_t *data, size_t size, std::vector<ModelPlace> &places);

/* The vertex-format words the game's programs are known to read (zgc_pxy.h, kPxyVertex bits). A
 * model with a material that has any other bit gets no twin. */
const uint32_t kPxyKnownVertexFormat = zgc::kPxyVertexDepthOffset | 0x2 | zgc::kPxyVertexExtraRegister |
                                       zgc::kPxyVertexFixedPoint;

/* Counts of the forms of models, for the converter's report. */
struct PxyForms {
    uint64_t models = 0, map_models = 0, second_models = 0, no_water = 0;
    uint64_t materials = 0;
    std::map<uint32_t, uint64_t> vertex_format; /* materials by their vertex-format word */
    uint64_t batches = 0, float_batches = 0, fixed_point_batches = 0, no_normal_batches = 0;
    uint64_t no_normal_map_batches = 0, no_normal_lit_batches = 0;
    uint64_t frame_materials = 0; /* materials with a texture animation */
    void add(const zgc::PxyFile &model, const uint8_t *data, uint32_t ordinal);
    void merge(const PxyForms &other);
};

/* The vertex-format bits of a model's materials that kPxyKnownVertexFormat does not name, or 0. */
uint32_t unknown_vertex_format(const zgc::PxyFile &model);

} // namespace x3

#endif
