/* A small BC7 encoder for opaque pictures (the launcher's main-screen pictures): every block in mode 6,
 * one pair of 8-bit endpoints and sixteen 4-bit weights, which keeps a picture of the game within a
 * step or two of brightness of its RGBA at a quarter of the memory. */
#ifndef ZOHAR_APP_BC7_H
#define ZOHAR_APP_BC7_H

#include <cstdint>
#include <vector>

/* Encodes the top-left (width / 4 * 4) x (height / 4 * 4) pixels of an RGBA picture, row by row
 * without padding; the alpha is taken as opaque. out gets the blocks row by row, 16 bytes each. */
void bc7_encode_opaque(const uint8_t *rgba, int width, int height, std::vector<uint8_t> &out);

#endif
