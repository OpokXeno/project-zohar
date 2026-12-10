/* The releases of a game and the identity of the data converted from them.
 *
 * A release is one disc of one product code. The console boots the program its SYSTEM.CNF names,
 * and that name is the product code of the release spelt as a file name ("SLUS_204.69" for the
 * release SLUS-20469). Every release of a game in every region names its own program, so the
 * name of the boot program tells which game and which release a disc is, whatever data are on
 * it. A game of several discs carries the same program on each disc under the code of that
 * disc; the label of the program is then the code of the first disc.
 *
 * A converter keeps one table of the game's releases (the family of the game) and says, for each
 * disc, the release, the program, and whether the game module's code follows that program. */
#ifndef ZOHAR_ZGC_RELEASE_H
#define ZOHAR_ZGC_RELEASE_H

#include <cstddef>
#include <cstdint>
#include <string>

namespace zgc {

struct Release {
    const char *boot_file; /* the name of the boot program, "SLUS_204.69" */
    const char *code;      /* the product code, "SLUS-20469" */
    const char *program;   /* the label of the program it runs: the code of the release's first disc */
    const char *region;    /* "North America", "Japan", "Europe" */
    int disc;              /* 0 for the first disc of the release */
};

/* The release of the list whose boot program has this name (case is ignored, and a ";1" suffix),
 * or null. */
const Release *find_release(const Release *list, size_t count, const char *boot_file);

/* The product code that a boot program's name spells: "SLUS_204.69" gives "SLUS-20469". A name
 * that is not of that form is given back as it is. */
std::string product_code(const char *boot_file);

/* The text of the manifest of a pack (its ".manifest" entry), empty when the pack does not open
 * or has none. */
std::string pack_manifest(const std::string &pack_path);

/* The size of a pack file, 0 when it is not there. */
uint64_t pack_file_bytes(const std::string &path);

/* The value of a line 'key = "value"' or 'key = number' of a manifest, empty when there is none. */
std::string manifest_value(const std::string &manifest, const char *key);

} // namespace zgc

#endif
