#include "common.h"
#include "shared.h"
#include "main/sef.h"
#include "main/m_se_obj.h"
#include "ov01/m_gs.h"
#include "main/xgl_packet.h"
#include "main/m_math.h"
/* Default packet capacity used when no custom buffer is supplied. */
#define MGS_PACKET_DEFAULT_CAPACITY 0x400

/* ov01 .bss of this file: the tick counter and the reset flag word (ov01SceneResetFlag is written and never read). */
static int ov01TickCount;
static int ov01SceneResetFlag;

/* Scene state reset, called by ov01SceneInit:
 * zeroes ov01LastValue and ov01TickCount, then runs the two init calls. */
void x2_ov01SceneStateReset(void) {
    extern s16 x2_ov01LastValue;
    extern int ov01TickCount;
    extern int ov01SceneResetFlag;

    x2_sefInitEffect();
    x2_sefInitEffectBattle();
    x2_ov01LastValue = 0;
    ov01TickCount = 0;
    ov01SceneResetFlag = 0;
    x2_MMathRandomSeed(0);
    x2_MSeObjInit();
}

void x2_ov01SceneSystemsShutdown(void) {
    x2_MSeObjShutdown();
    x2_sefDestroyEffect();
}

/* Records value as the pause switch of all effect families and counts one tick. */
void x2_ov01EffectPauseSet(s16 value) {
    extern s16 x2_ov01LastValue;
    extern int ov01TickCount;

    x2_ov01LastValue = value;
    ov01TickCount += 1;
}

/* Pause switch recorded by ov01EffectPauseSet. */
s16 x2_ov01EffectPauseGet(void) {
    extern s16 x2_ov01LastValue;

    return x2_ov01LastValue;
}

/* Ticks since the last reset. */
int x2_ov01TickCountGet(void) {
    extern int ov01TickCount;

    return ov01TickCount;
}

void x2_MGsGPInit(MGsPacket *packet, void *address, int size) {
    void *base = (address != 0) ? address : (void *)SCRATCHPAD_BASE;

    packet->data = base;
    packet->capacity = (address != 0) ? size : MGS_PACKET_DEFAULT_CAPACITY;
    packet->current = base;
    packet->count = 0;
    packet->regCount = 0;
}

/* Flushes the packet that MGsGPInit prepares: sends the queued direct data to VIF1 and resets the packet. */
void x2_MGsGPTerm(MGsPacket *packet) {
    void *vifPacket;

    if (packet->count == 0) {
        packet->current = packet->data;
        packet->regCount = 0;
        return;
    }
    vifPacket = x2_xglPacketGetCurrent();
    sceVif1PkCnt(vifPacket, 0);
    sceVif1PkAddCode(vifPacket, 0x11000000);
    sceVif1PkOpenDirectHLCode(vifPacket, 0);
    sceVif1PkAddDirectDataN(vifPacket, packet->data, packet->count);
    sceVif1PkCloseDirectHLCode(vifPacket);
    packet->current = packet->data;
    packet->count = 0;
    packet->regCount = 0;
}


void x2_MSeFireEntryClear(MSeFireEntry *entry) {
    memset(entry, 0, 0x40);
}

extern int x2_MSeFireSpawnCount[];
extern MSeFireCallback x2_MSeFireCallbacks[];
extern const char x2_MSeFireBufferFullText[];
extern const char x2_MSeFireCreateFailText[];

void x2_MSeFire(MSeFireEntry *entry) {
    MSeObj *object;
    MSeFireEntry *objectEntry;
    int remaining;

    remaining = x2_MSeFireSpawnCount[entry->type];
    while (--remaining != -1) {
        object = x2_MSeObjAlloc();
        if (object == 0) {
            x2_MOutputDebugStringWarn(x2_MSeFireBufferFullText);
            break;
        }
        object->imageMapper = entry->param;
        objectEntry = &object->entry;
        *objectEntry = *entry;
        if (x2_MSeFireCallbacks[entry->type](object) == 0) {
            x2_MSeObjRequestFree(object);
            x2_MOutputDebugStringWarn(x2_MSeFireCreateFailText, entry->type);
        }
    }
}

/* The pause switch of all effect families (ov01EffectPauseSet stores it). */
s16 x2_ov01LastValue = 0;

MSeFireCallback x2_MSeFireCallbacks[14] = {
    x2_MEfCreateWait,    x2_MEfCreateHermitePath,  x2_MEfCreateSpiral,     x2_MEfCreateThunder25,    x2_MEfCreateThunder31,
    x2_MEfCreateTepodon, x2_MEfCreateFlagWindow,   x2_MEfCreateWaveEffect, x2_MEfCreateSpray,        x2_MEfCreatePathStep,
    x2_MEfCreateSway,    x2_MEfCreateMissileTrail, x2_MEfCreateActorPath,  x2_MEfCreateActorHistory,
};

int x2_MSeFireSpawnCount[16] = {
    1, 8, 1, 1, 1, 1, 1, 1, 1, 8, 1, 1, 1, 1, 0, 0,
};

const char x2_MSeFireBufferFullText[24] = "MSeFire: ObjBuffer full";
const char x2_MSeFireCreateFailText[56] = "MSeFire: Failed to create an effect (ID:%d)";

const Quadword x2_McEfSTQtbl[4] = {
    0x000000003f8000000000000000000000,
    0x000000003f8000003f80000000000000,
    0x000000003f800000000000003f800000,
    0x000000003f8000003f8000003f800000,
};
