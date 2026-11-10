#ifndef RSSD_RSSDSTRM_H
#define RSSD_RSSDSTRM_H

#include "rssd/rssdinit.h"

/* Functions and data used by other translation units. */
extern void x1_SsdInitEEPcmStream(int chunk_size, int format);
extern void x1_SsdDisposeEEPcmStream(void);
extern int x1_SsdSetEEPcmStreamData(RssdRpcPacket *request);
extern int x1_SsdGetEEPcmStreamStatus(void);
extern void x1_SsdEEClearRingBuffer(int index);
extern void x1_SsdInitEEVagStreamStereo(int chunk_size, int format);
extern void x1_SsdInitEEVagStreamMono(int chunk_size, int channels, int format);
extern void x1_SsdDisposeEEVagStream(void);
extern void x1_SsdPlayEEVagStream(RssdRpcPacket *request);
extern void x1_SsdStopEEVagStream(RssdRpcPacket *request);
extern int x1_SsdSetEEVagStreamDataStereo(const RssdRpcPacket *request);
extern int x1_SsdSetEEVagStreamDataMono(RssdRpcPacket *request);
extern int x1_SsdGetEEVagStreamStatusStereo(RssdRpcPacket *request);
extern int x1_SsdGetEEVagStreamStatusMono(RssdRpcPacket *request);
extern int x1_SsdGetEEVagStreamStatusAll(RssdRpcPacket *request);

#endif
