#include "engine/zgc_font_twin.h"

#include "engine/zgc_gsmem.h"

#include <xxhash.h>

#include <cstring>

namespace zgc {

namespace {

/* Where the game put the font in the console's texture memory, in blocks counted from the
 * start of the font's area (block 0x3800 of the console): the two palettes share one upload
 * of 16 x 2 colors that covers the first two blocks, the texture blocks follow. */
const uint32_t kPaletteBlock[2] = {0, 1};
const uint32_t kTextureBlock[2] = {0x20, 0x400};
const uint32_t kUploadBufferWidth = 5;  /* 320 pixels, as the uploads were declared */
const uint32_t kSampleBufferWidth = 10; /* 640 pixels, as the glyphs were sampled */

/* The packet header of each upload block: a direct transfer of 15,361 quadwords in the last
 * of four transfer codes, then an image tag of 15,360 quadwords that ends the packet. */
const uint32_t kTransferCode = 0x51003C01u;
const uint32_t kImageTagLow = 0x0000BC00u;
const uint32_t kImageTagHigh = 0x08000000u;

/* The 32 colors of the game's palette packet, in upload order: 16 x 2 pixels. Red is the low
 * byte. Alpha 0x80 is opaque. */
const uint32_t kGrey[4] = {0x00000000u, 0x80555555u, 0x80AAAAAAu, 0x80FFFFFFu};
const uint8_t kPaletteUpload[32] = {0, 1, 2, 3, 0, 1, 2, 3, 0, 0, 0, 0, 1, 1, 1, 1,
                                    0, 1, 2, 3, 0, 1, 2, 3, 2, 2, 2, 2, 3, 3, 3, 3};

uint32_t get_u32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}
uint16_t get_u16(const uint8_t *p) {
    return static_cast<uint16_t>(p[0] | p[1] << 8);
}
void put_u32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++)
        p[i] = static_cast<uint8_t>(v >> (8 * i));
}
void put_u16(uint8_t *p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v);
    p[1] = static_cast<uint8_t>(v >> 8);
}

void write_packet_header(uint8_t *p) {
    std::memset(p, 0, kFontPacketHeaderSize);
    put_u32(p + 12, kTransferCode);
    put_u32(p + 16, kImageTagLow);
    put_u32(p + 20, kImageTagHigh);
}

} // namespace

bool FontTwinView::cell_rect(uint32_t cell, uint32_t &sheet_index, uint32_t &x, uint32_t &y) const {
    uint32_t per_sheet = cells_per_row * cell_rows;
    if (per_sheet == 0 || cell >= cell_count())
        return false;
    sheet_index = cell / per_sheet;
    x = cell % cells_per_row * cell_width;
    y = cell / cells_per_row % cell_rows * cell_height;
    return true;
}

void content_key(const void *data, size_t size, uint8_t out[16]) {
    XXH128_canonical_t canonical;
    XXH128_canonicalFromHash(&canonical, XXH3_128bits(data, size));
    std::memcpy(out, canonical.digest, 16);
}

bool is_font_file(const FontFileLayout &layout, const uint8_t *data, size_t size, std::string *why) {
    auto no = [&](const char *text) {
        if (why)
            *why = text;
        return false;
    };
    if (size != layout.file_size())
        return no("the size is not that of a font file");
    for (size_t block : kFontBlockOffset) {
        const uint8_t *header = data + block - kFontPacketHeaderSize;
        if (get_u32(header + 12) != kTransferCode)
            return no("an upload block does not start with the transfer of a font sheet");
        if (get_u32(header + 16) != kImageTagLow || get_u32(header + 20) != kImageTagHigh)
            return no("an upload block has no image tag of the size of a font sheet");
    }
    return true;
}

bool decode_font_sheets(const FontFileLayout &layout, const uint8_t *data, size_t size,
                        std::vector<uint8_t> sheets[kFontSheetCount], std::string &error) {
    if (!is_font_file(layout, data, size, &error))
        return false;
    TextureMemory memory;
    bool inside = true;

    /* The palettes, uploaded as the game's packet did. */
    uint32_t colors[32];
    for (int i = 0; i < 32; i++)
        colors[i] = kGrey[kPaletteUpload[i]];
    inside &=
        memory.write_rect_ct32(kPaletteBlock[0] * TextureMemory::kWordsPerBlock, kUploadBufferWidth, 16, 2, colors);

    /* The two upload blocks. */
    std::vector<uint32_t> pixels(static_cast<size_t>(kFontBlockWidth) * kFontBlockHeight);
    for (int block = 0; block < 2; block++) {
        const uint8_t *source = data + kFontBlockOffset[block];
        for (size_t i = 0; i < pixels.size(); i++)
            pixels[i] = get_u32(source + i * 4);
        inside &= memory.write_rect_ct32(kTextureBlock[block] * TextureMemory::kWordsPerBlock, kUploadBufferWidth,
                                         kFontBlockWidth, kFontBlockHeight, pixels.data());
    }

    /* Each sheet is one block sampled through one palette. The palette's grey becomes the
     * coverage. A palette color is grey with an alpha of opaque or nothing, so the red
     * component carries all of it. */
    size_t count = static_cast<size_t>(kFontSheetWidth) * kFontSheetHeight;
    std::vector<uint8_t> indices(count);
    for (uint32_t s = 0; s < kFontSheetCount; s++) {
        uint32_t palette[256];
        inside &= memory.read_t4(kTextureBlock[s >> 1], kSampleBufferWidth, 0, 0, kFontSheetWidth, kFontSheetHeight,
                                 indices.data());
        inside &= memory.read_palette(kPaletteBlock[s & 1], true, palette);
        sheets[s].resize(count);
        for (size_t i = 0; i < count; i++)
            sheets[s][i] = static_cast<uint8_t>(palette[indices[i]] & 0xFFu);
    }
    if (!inside) {
        error = "the font does not fit the model of the texture memory";
        return false;
    }
    return true;
}

bool build_font_twin(const FontFileLayout &layout, const uint8_t *data, size_t size, std::vector<uint8_t> &twin,
                     std::string &error) {
    std::vector<uint8_t> sheets[kFontSheetCount];
    if (!decode_font_sheets(layout, data, size, sheets, error))
        return false;
    uint8_t key[16];
    content_key(data, size, key);
    assemble_font_twin(layout, key, sheets, data + kFontWidthTableOffset, twin);
    return true;
}

void assemble_font_twin(const FontFileLayout &layout, const uint8_t key[16],
                        const std::vector<uint8_t> sheets[kFontSheetCount], const uint8_t *widths,
                        std::vector<uint8_t> &twin) {
    size_t sheet_bytes = static_cast<size_t>(kFontSheetWidth) * kFontSheetHeight;
    size_t width_offset = kFontTwinHeaderSize;
    size_t sheet_offset = width_offset + layout.width_entries * 2;
    twin.assign(sheet_offset + sheet_bytes * kFontSheetCount, 0);
    uint8_t *h = twin.data();
    put_u32(h + 0, kFontTwinMagic);
    put_u32(h + 4, kFontTwinVersion);
    std::memcpy(h + 8, key, 16);
    put_u32(h + 24, static_cast<uint32_t>(twin.size()));
    put_u16(h + 28, kFontSheetCount);
    put_u16(h + 30, kFontSheetWidth);
    put_u16(h + 32, kFontSheetHeight);
    put_u16(h + 34, kFontCellWidth);
    put_u16(h + 36, kFontCellHeight);
    put_u16(h + 38, kFontCellsPerRow);
    put_u16(h + 40, kFontCellRows);
    put_u16(h + 42, kFontSmallGlyph);
    put_u16(h + 44, layout.first_proportional_cell);
    put_u16(h + 46, layout.first_small_cell);
    put_u32(h + 48, static_cast<uint32_t>(width_offset));
    put_u32(h + 52, layout.width_entries);
    put_u32(h + 56, static_cast<uint32_t>(sheet_offset));
    std::memcpy(h + width_offset, widths, layout.width_entries * 2);
    for (uint32_t s = 0; s < kFontSheetCount; s++)
        std::memcpy(h + sheet_offset + sheet_bytes * s, sheets[s].data(), sheet_bytes);
}

bool parse_font_twin(const uint8_t *twin, size_t size, FontTwinView &view, std::string &error) {
    if (size < kFontTwinHeaderSize || get_u32(twin) != kFontTwinMagic) {
        error = "not a font twin";
        return false;
    }
    view.version = get_u32(twin + 4);
    if (view.version != kFontTwinVersion) {
        error = "a font twin of version " + std::to_string(view.version) + ", this reader knows version " +
                std::to_string(kFontTwinVersion);
        return false;
    }
    std::memcpy(view.content_key, twin + 8, 16);
    view.sheet_count = get_u16(twin + 28);
    view.sheet_width = get_u16(twin + 30);
    view.sheet_height = get_u16(twin + 32);
    view.cell_width = get_u16(twin + 34);
    view.cell_height = get_u16(twin + 36);
    view.cells_per_row = get_u16(twin + 38);
    view.cell_rows = get_u16(twin + 40);
    view.small_glyph = get_u16(twin + 42);
    view.first_proportional_cell = get_u16(twin + 44);
    view.first_small_cell = get_u16(twin + 46);
    uint64_t width_offset = get_u32(twin + 48);
    view.width_entries = get_u32(twin + 52);
    uint64_t sheet_offset = get_u32(twin + 56);
    uint64_t sheet_bytes = static_cast<uint64_t>(view.sheet_width) * view.sheet_height * view.sheet_count;
    if (get_u32(twin + 24) != size || width_offset + static_cast<uint64_t>(view.width_entries) * 2 > size ||
        sheet_offset + sheet_bytes > size || view.sheet_count == 0 ||
        view.cells_per_row * view.cell_width > view.sheet_width ||
        view.cell_rows * view.cell_height > view.sheet_height) {
        error = "a font twin with sizes that do not fit its data";
        return false;
    }
    view.widths = twin + width_offset;
    view.sheets = twin + sheet_offset;
    return true;
}

std::vector<uint8_t> encode_font_file(const FontFileLayout &layout, const std::vector<uint8_t> sheets[kFontSheetCount],
                                      const uint8_t *widths) {
    std::vector<uint8_t> file(layout.file_size(), 0);
    std::vector<uint32_t> pixels(static_cast<size_t>(kFontBlockWidth) * kFontBlockHeight);
    for (uint32_t block = 0; block < 2; block++) {
        /* Put the 4-bit texels where the console looked for them, then read the same memory
         * as the 32-bit pixels of the upload. */
        TextureMemory memory;
        uint32_t *words = memory.words();
        const std::vector<uint8_t> &low = sheets[block * 2], &high = sheets[block * 2 + 1];
        for (uint32_t y = 0; y < kFontSheetHeight; y++) {
            for (uint32_t x = 0; x < kFontSheetWidth; x++) {
                size_t at = static_cast<size_t>(y) * kFontSheetWidth + x;
                uint32_t texel = (low[at] + 42u) / 85u | (high[at] + 42u) / 85u << 2;
                TexelPlace place = place_t4(kSampleBufferWidth, x, y);
                words[place.word] |= texel << place.shift;
            }
        }
        memory.read_ct32(0, kUploadBufferWidth, 0, 0, kFontBlockWidth, kFontBlockHeight, pixels.data());
        uint8_t *out = file.data() + kFontBlockOffset[block];
        write_packet_header(out - kFontPacketHeaderSize);
        for (size_t i = 0; i < pixels.size(); i++)
            put_u32(out + i * 4, pixels[i]);
    }
    std::memcpy(file.data() + kFontWidthTableOffset, widths, layout.width_entries * 2);
    return file;
}

} // namespace zgc
