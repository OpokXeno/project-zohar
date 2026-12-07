/*
 * OV02 original TU 38: 0x00a8ddb8..0x00a8dee8 (4 functions)
 */
#include "common.h"
#include "main/sb_natives.h"
#include "main/sefEffectRuntime.h"
#include "shared.h"
#include "main/srs.h"
#include "x3_memory.h"
#include "main/gameLoopRuntime.h"

#include "main/xglCdReadQueue.h"

/* The effect group id of the rain effect, and the address its resource is loaded to and released from. */
#define SRS_EFFECT_GROUP_ID 0x1003200A
#define SRS_RESOURCE_ADDRESS x3_memWindowAt(X3_WIN_SRS_RESOURCE)

/* Script native rainLoad: prepares the read of the rain resource for the save state indices 0xDA to 0xE5; other states
 * return at once. */
int x3_batRainLoad(SbThread *call, int *status) {
    struct CdFileRequest cdResourceRead;

    if ((unsigned int)(x3_storyProgressGet() - 0xDA) >= 12) {
        return 1;
    }
    cdResourceRead.path = (const char *)x3_srsEffectPrepare(SRS_EFFECT_GROUP_ID);
    cdResourceRead.fileBuffer = SRS_RESOURCE_ADDRESS;
    cdResourceRead.channel = 0;
    cdResourceRead.callback = 0;
    cdResourceRead.requestFlags = 0;
    x3_xglCdReadRecordPrepare(&cdResourceRead);
    return 1;
}

s32 x3_xglCdReadQueuedCount(s32 channel);

/* Script native rainLoadWait: sets the busy flag while CD channel 3 still has queued reads (the flag means busy, not
 * done). */
int x3_batRainLoadWait(SbThread *unused, int *channelBusyFlag) {
    if (x3_xglCdReadQueuedCount(3) != 0) {
        *channelBusyFlag = 1;
    }
    return 1;
}


/* Script native rain: loads the rain resource and spawns its effect group, for the save state indices 0xDA to 0xE5. */
int x3_batRain(SbThread *call, int *status) {
    SefSpawnRequest spawnRequest;
    int effectGroupId;

    if ((unsigned int)(x3_storyProgressGet() - 0xDA) >= 12) {
        return 1;
    }
    effectGroupId = SRS_EFFECT_GROUP_ID;
    x3_srsStartResourceLoad(SRS_RESOURCE_ADDRESS, 0);
    x3_sefRequestInitAttached(&spawnRequest);
    spawnRequest.effectKey = effectGroupId;
    x3_sefSpawnEffectFromRequest(&spawnRequest);
    return 1;
}


/* Script native rainOff: releases the effect records of the rain resource. It enables nothing. */
int x3_batRainOff(SbThread *call, int *status) {
    x3_srsReleaseEffectRecordsByResource(SRS_RESOURCE_ADDRESS, 1);
    return 1;
}
