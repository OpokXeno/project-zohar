/* The read ring of the event player (src/main/xglCdReadRing.c). */
#ifndef INCLUDE_MAIN_XGLCDREADRING_H
#define INCLUDE_MAIN_XGLCDREADRING_H

#include "main/XenoActorEvent.h"

void x3_xglCdSetReadBuffers(XevCluster *ringSlotZeroBlock, XevCluster *ringSlotOneBlock, XevCluster *ringSlotTwoBlock,
                            XevCluster *ringSlotThreeBlock);
void x3_xglCdQueueSlotRead(void);
void x3_xglCdIssueSlotRead(void);
void x3_xglCdPollRead(void);
void x3_xglCdServiceSlotRead(void);

/* The completion callback of the ring's reads, which ignores every event (src/main/xenoActorAdxSound.c). It is a
 * CdCompletionCallback of main/xgl_cd.h. */
void x3_xglCdRingReadNoNotify(int event, int eventValue, int tag);

#endif
