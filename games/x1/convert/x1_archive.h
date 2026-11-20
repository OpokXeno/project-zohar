/* Episode I disc archives: three groups whose directories store every name whole, under a
 * root folder that has no record of its own. */
#ifndef ZOHAR_X1_ARCHIVE_H
#define ZOHAR_X1_ARCHIVE_H

#include "engine/zgc_archive.h"

namespace x1 {

using zgc::ArchiveFile;

class ArchiveGroup : public zgc::ArchiveGroup {
  public:
    /* Opens group 0, 1 or 2 of a disc. Returns a ZError. */
    int open(ZdDisc *disc, int group) {
        return zgc::ArchiveGroup::open(disc, group, zgc::ArchiveNames::Whole, "data\\");
    }
};

} // namespace x1

#endif
