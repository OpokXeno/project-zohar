/* Writes a small main pack for the program's smoke test. */
#include "zohar/zfs.h"

#include <vector>

int main(int argc, char **argv) {
    if (argc < 2)
        return 2;
    ZpkWriter *w = zpk_writer_create(argv[1], ZPK_KIND_MAIN, nullptr, 3);
    if (!w)
        return 1;
    std::vector<unsigned char> data(4096, 0x5A);
    zpk_writer_add(w, "data\\font1.tex", data.data(), data.size(), 0, 0);
    zpk_writer_add(w, ".manifest", "entry_count = 1\n", 16, 0, 0);
    return zpk_writer_finish(w) == Z_OK ? 0 : 1;
}
