/* header_harvest: hand-maintained (owner header of the Segment File screen; tools/header_harvest.py leaves it alone).
 */
#ifndef INCLUDE_MAIN_SEGMENTFILE_H
#define INCLUDE_MAIN_SEGMENTFILE_H

/* Functions of the Segment File screen used by other TUs. */

#include "shared.h"

void x3_segmentFileStep(void);
void x3_segmentFileRelease(void);
s32 x3_segmentFileDone(void);
void x3_segmentFileDraw(void);
void x3_segmentFileInit(void);

#endif /* INCLUDE_MAIN_SEGMENTFILE_H */
