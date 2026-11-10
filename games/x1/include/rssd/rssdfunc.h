#ifndef RSSD_RSSDFUNC_H
#define RSSD_RSSDFUNC_H

#include "rssd/rssdinit.h"

/* Functions and data used by other translation units. */
extern void x1_RssdInit(RssdRpcPacket *request);
extern void x1_RssdSpuDirectRead(RssdRpcPacket *request);
extern void x1_RssdAddWaveData(RssdRpcPacket *request);
extern void x1_RssdNextWaveData(RssdRpcPacket *request);
extern void x1_RssdPlaySequenceData(RssdRpcPacket *request);
extern void x1_RssdAddSequenceData(RssdRpcPacket *request);
extern void x1_RssdAddSeqEffectData(RssdRpcPacket *request);
extern void x1_RssdAddEffectData(RssdRpcPacket *request);
extern void x1_RssdInitSampling(RssdRpcPacket *request);
extern void x1_RssdTransferSampling(RssdRpcPacket *request);
extern void x1_RssdTransferSamplingNext(RssdRpcPacket *request);

#endif
