/* The packs of a game's discs while a session runs: mounted when the session starts, and looked
 * for again while the game waits for a disc that was not converted. A disc converted meanwhile (in
 * the launcher in a second window, or by zconv) is mounted when its pack is whole, and the game
 * goes on by itself, as it did when the disc was put in the console's drive.
 *
 * A disc whose files have twins of their own (ZGameDiscSpec.render_pack) counts as there when its
 * render pack is mounted too, which the converter writes after the disc's pack.
 *
 * It knows no game: the discs are those of the game module's list (ZGameDiscSpec.pack). */
#ifndef ZOHAR_APP_DISC_PACKS_H
#define ZOHAR_APP_DISC_PACKS_H

#include "zohar/zfs.h"
#include "zohar/zgame.h"

#include <cstdint>
#include <string>

struct DiscPacks;

/* folder is the data folder with its closing separator. The packs are mounted into files. log is
 * the log channel. */
DiscPacks *disc_packs_create(ZfsSystem *files, const std::string &folder, const ZGameDiscSpec *discs, int disc_count,
                             int log);
void disc_packs_destroy(DiscPacks *packs);
/* Mounts the packs of the discs that are whole and not mounted yet, with no wait since the last
 * look. Returns the discs mounted now: bit n for disc n of the list, set for a disc without a
 * pack of its own too (its data are in the main pack). */
unsigned disc_packs_mount_present(DiscPacks *packs);
/* The same, at most once in interval_ns of the time given by now_ns (the first call looks at
 * once); between looks it returns the answer of the last one. The clock is the caller's: the
 * session gives its own, which in a deterministic run is the frames' time. */
unsigned disc_packs_look(DiscPacks *packs, uint64_t now_ns, uint64_t interval_ns);

#endif
