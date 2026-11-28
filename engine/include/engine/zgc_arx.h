/* The packed file format of the games ("ARX"): a table of 30 frequent 32-bit words and a
 * stream that codes each word as a table index of 3 to 9 bits or as a literal. */
#ifndef ZOHAR_ZGC_ARX_H
#define ZOHAR_ZGC_ARX_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace zgc {

/* True when the data starts with the header of a packed file. */
bool arx_is_packed(const uint8_t *data, size_t size);
/* The size the data expands to, from its header. */
uint32_t arx_expanded_size(const uint8_t *data);
/* Expands a packed file. Returns false when the stream is damaged or ends early.
 *
 * With past_end given, a stream that ends early by at most one sector (512 words) reads zero
 * words past the end of the data, and *past_end gets how many it read (0 for a whole stream).
 * The console's decoder read on past the end of the file into whatever its buffer held; a disc
 * rebuilt by other tools can hold a packed file cut short by a few bytes, which then decodes
 * the same way with the zeros that pad its last sector. */
bool arx_expand(const uint8_t *data, size_t size, std::vector<uint8_t> &out, size_t *past_end = nullptr);
/* Packs data by the same rules as the original files, for tests and tools. */
std::vector<uint8_t> arx_pack(const uint8_t *input, size_t size);

} // namespace zgc

#endif
