/* The texture set file ("XTX"), which the games share: a table of upload rectangles of 32-bit pixels,
 * each stored behind the two quadwords of its transfer packet header. */
#ifndef ZOHAR_ZGC_XTX_H
#define ZOHAR_ZGC_XTX_H

#include "engine/zgc_gsmem.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace zgc {

struct XtxRect {
    uint32_t width = 0, height = 0;
    uint32_t buffer_width = 0;        /* in 64-pixel units, already resolved when the file says 0 */
    uint32_t stored_buffer_width = 0; /* as the file has it */
    uint32_t vram_offset = 0;         /* destination in 32-bit words from the texture area start */
    uint32_t data_quadwords = 0;      /* length of the transfer packet */
    uint32_t data_offset = 0;         /* offset of the transfer packet in the file */
    std::vector<uint32_t> pixels;     /* width * height, row by row */
};

class XtxFile {
  public:
    /* Reads a whole file. Returns false and sets error() when it is not a sound XTX file. */
    bool parse(const uint8_t *data, size_t size);
    const std::vector<XtxRect> &rects() const { return rects_; }
    const std::string &error() const { return error_; }
    /* Performs every upload at its destination. Returns false when a rectangle does not
     * fit in the memory (the others are still written). */
    bool load_into(TextureMemory &memory) const;

  private:
    bool fail(const std::string &text);
    std::vector<XtxRect> rects_;
    std::string error_;
};

} // namespace zgc

#endif
