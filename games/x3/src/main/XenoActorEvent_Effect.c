#include "common.h"
#include "quadword.h"
#include "main/xenoActor.h"
#include "main/assert_fail.h"
#include "main/xgl_2.h"
#include "main/xgl_cd.h"
#include "main/TiMotionSolver.h"
#include "main/sefEffectRuntime.h"
#include "main/XenoActorEvent.h"
#include "main/srs.h"

#include <stdlib.h>

/* The effects of the event player: the effect files of an event, the effect groups of the descriptor and the effects
 * spawned from the effect records of each cluster.
 *
 * Port: the original built the names of the effect files in the scratchpad at 0x70000000. Here that work area is the
 * static sEffectNameWork of this file. The effect handles are the effect objects of the effect system, held as
 * pointers in the effect groups of the descriptor (XenoActorEvent.h). The original read the group and part numbers out
 * of the name with the library's atoi (atoi in the source); here it is the C library's atoi. The actor that
 * an effect record names is a XenoActor, and the two effects that move an actor's clip planes write its named members
 * instead of a view of fixed offsets. */

s32 x3_xenoActorEventClassifyId(const char *id);
s32 x3_xglCdServiceIfPending(void);

/* The work area of the effect names (the scratchpad of the original). */
static char sEffectNameWork[0x80];

/* Stores handle in the first empty handle of the group (16 handles); does nothing when all are full. */
void x3_xenoActorSlotBlockAdd(XevEffectGroup *group, struct SefEffectObject *handle) {
    s32 i;

    for (i = 0; i < 16; i++) {
        if (group->handles[i] == 0) {
            group->handles[i] = handle;
            return;
        }
    }
}

s32 x3_sefEffectIsAlive(struct SefEffectObject *effectObject);
void x3_sefEffectHandleRelease(struct SefEffectObject *effectObject);
void x3_sefHandleSetPosition(struct SefEffectObject *effectHandle, const void *position);
void x3_sefHandleSetRotation(struct SefEffectObject *effectHandle, const void *source);
void x3_sefHandleSetScale(struct SefEffectObject *effectHandle, const void *source);
void x3_sefHandleSetColour(struct SefEffectObject *effectHandle, const void *vector);
void x3_sefHandleSetVisible(struct SefEffectObject *effectHandle, s32 value);
void x3_sefHandleSetSpeed(struct SefEffectObject *effectHandle, float value);

/* Updates each live effect of the group: releases the effects that no longer exist, then pushes the group's position,
 * rotation, scale, colour, visibility and speed to the rest. */
void x3_xenoActorEffectGroupUpdate(XevEffectGroup *group) {
    s32 handleIndex;
    struct SefEffectObject **handleSlot;
    struct SefEffectObject *effectHandle;
    float valueSum;

    for (handleIndex = 15, handleSlot = group->handles; handleIndex >= 0; handleIndex--, handleSlot++) {
        effectHandle = *handleSlot;
        if (effectHandle == 0) {
            continue;
        }
        if (x3_sefEffectIsAlive(effectHandle) == 0) {
            x3_sefEffectHandleRelease(effectHandle);
            *handleSlot = 0;
            continue;
        }
        x3_sefHandleSetPosition(effectHandle, group->position);
        x3_sefHandleSetRotation(effectHandle, group->rotation);
        x3_sefHandleSetScale(effectHandle, group->scale);
        x3_sefHandleSetColour(effectHandle, group->colour);
        valueSum = group->colour[0] + group->colour[1] + group->colour[2];
        if (valueSum <= 0.0001f) {
            x3_sefHandleSetVisible(effectHandle, 0);
        } else {
            x3_sefHandleSetVisible(effectHandle, 1);
        }
        if (x3_xevHalfRateMode() != 0) {
            x3_sefHandleSetSpeed(effectHandle, group->speed + group->speed);
        } else {
            x3_sefHandleSetSpeed(effectHandle, group->speed);
        }
    }
}

const unsigned char x3_gEffectNameZero[8] = {0};
extern const char *x3_gEsdFilePrefixes[];

/* Builds the ESD path into destination: a group directory (number / 100 * 100 under the prefix of index) and the file
 * esd/<directory><prefix><number>_<part>.esd. */
void x3_xenoActorEventEsdPath(char *destination, s32 index, s32 number, s32 partNumber) {
    char groupDirectory[16];

    groupDirectory[0] = x3_gEffectNameZero[0];
    memset(groupDirectory + 1, 0, 15);
    sprintf(groupDirectory, "%s%03d/", x3_gEsdFilePrefixes[index], (number / 100) * 100);
    sprintf(destination, "esd/%s%s%03d_%03d.esd", groupDirectory, x3_gEsdFilePrefixes[index], number, partNumber);
}

void *x3_testLoadFile(unsigned char **bufferCursor, const char *name);

const char x3_gEffectHostParticlePathText[40] = "host0:/home/xeno/work/_particle/";

/* Loads the effect file named by path from the developer's host into the memory at *cursor (testLoadFile moves the
 * cursor), registers it under the key of its group and part numbers and adds its size to the effect bytes; logs when
 * the file is missing. */
void x3_xenoActorEventLoadEffectFile(const char *path, u8 **cursor) {
    u8 *cursorBefore;
    s32 groupNumber;
    s32 partNumber;
    s32 effectKey;
    void *loadResult;

    cursorBefore = *cursor;
    memset(sEffectNameWork, 0, 64);
    strcpy(sEffectNameWork, path);
    sEffectNameWork[5] = 0;
    groupNumber = atoi(sEffectNameWork + 2);
    partNumber = atoi(sEffectNameWork + 6);
    /* The host folder (32 characters and its terminator), then the ESD path over the terminator. */
    memcpy(sEffectNameWork, x3_gEffectHostParticlePathText, 33);
    x3_xenoActorEventEsdPath(sEffectNameWork + 0x20, 2, groupNumber, partNumber);
    loadResult = x3_testLoadFile(cursor, sEffectNameWork);
    if (loadResult != 0) {
        effectKey = (groupNumber << 12) | partNumber;
        x3_srsRegisterFileResult(loadResult, effectKey | 0x20000000, 0);
        x3_gXevDesc.effectBytes += *cursor - cursorBefore;
    } else {
        x3_debugLogSourcePosition("XenoActorEvent_Effect.euc.c", 181, "effect no file %s\n");
    }
}

extern const char x3_gEsdPrefixEf[];

/* Reads the effect file named by path from the disc into the memory at *cursor, registers it under the key of its
 * group and part numbers and moves the cursor past it, rounded up to 64 bytes; logs when the file is missing. */
void x3_xenoActorEventLoadEffectCd(const char *path, u8 **cursor) {
    u8 *cursorBefore;
    s32 groupNumber;
    s32 partNumber;
    u8 *fileData;
    s32 fileSize;
    s32 registerResult;

    cursorBefore = *cursor;
    memset(sEffectNameWork, 0, 64);
    strcpy(sEffectNameWork, path);
    sEffectNameWork[5] = 0;
    groupNumber = atoi(sEffectNameWork + 2);
    partNumber = atoi(sEffectNameWork + 6);
    /* "ef\\" and its terminator, then the ESD path over the terminator. */
    memcpy(sEffectNameWork, x3_gEsdPrefixEf, 4);
    x3_xenoActorEventEsdPath(sEffectNameWork + 3, 2, groupNumber, partNumber);
    fileData = *cursor;
    fileSize = x3_xglCdGetFileSize(sEffectNameWork);
    if (fileSize > 0) {
        *cursor = (u8 *)(((uintptr_t)*cursor + fileSize + 63) & ~(uintptr_t)63);
        x3_xglCdReadFile(sEffectNameWork, fileData, CD_READ_SYNC, CD_NOTIFY_CURRENT);
        while (x3_xglCdServiceIfPending() != 0) {
        }
        registerResult = x3_srsRegisterFileResult(fileData, (groupNumber << 12) | partNumber | 0x20000000, 0);
        if (registerResult == 0) {
            x3_debugLogSourcePosition("XenoActorEvent_Effect.euc.c", 241, "failed regist effect\n");
        }
        x3_gXevDesc.effectBytes += *cursor - cursorBefore;
    } else {
        x3_debugLogSourcePosition("XenoActorEvent_Effect.euc.c", 247, "effect no file %s\n", sEffectNameWork);
    }
}

/* A record of the unpacked resource pack: its kind and the four offsets of its data from the payload start. */
typedef struct XevPackRecord {
    s32 kind;
    s32 links[4];
} XevPackRecord;

/* Registers the effect named name whose data is at effectBase + the record's first link (nothing when the link is 0);
 * logs when the registration fails. */
void x3_xenoActorEventRegisterEffect(u8 *effectBase, const XevPackRecord *effectRef, const char *name) {
    s32 effectOffset;
    u8 *effectAddress;
    s32 groupNumber;
    s32 partNumber;
    s32 registerResult;

    effectOffset = effectRef->links[0];
    effectAddress = effectBase + effectOffset;
    if (effectOffset == 0) {
        return;
    }
    memset(sEffectNameWork, 0, 64);
    strcpy(sEffectNameWork, name);
    sEffectNameWork[5] = 0;
    groupNumber = atoi(sEffectNameWork + 2);
    partNumber = atoi(sEffectNameWork + 6);
    registerResult = x3_srsRegisterFileResult(effectAddress, (groupNumber << 12) | partNumber | 0x20000000, 0);
    if (registerResult == 0) {
        x3_debugLogSourcePosition("XenoActorEvent_Effect.euc.c", 288, "failed regist effect\n");
    }
}

/*
 * Returns the effect record that follows entriesToSkip records of the current cluster: the first record sits at the
 * cluster's effect offset, and each record is 0x60 bytes plus its variable size. With entriesToSkip 0 it returns the
 * first record.
 */
XevEffectRecord *x3_xenoActorEventTableGetEntry(const XevCluster *cluster, u32 entriesToSkip) {
    u32 walkedCount;
    u8 *currentActorEntry;

    walkedCount = 0;
    currentActorEntry = (u8 *)cluster + cluster->effectOffset;
    if (entriesToSkip != 0) {
        do {
            walkedCount += 1;
            currentActorEntry = currentActorEntry + sizeof(XevEffectRecord) +
                                ((const XevEffectRecord *)currentActorEntry)->variableSize;
        } while (walkedCount < entriesToSkip);
    }
    return (XevEffectRecord *)currentActorEntry;
}

XenoActor *x3_xenoCdActorSlotFind(s32 id);
void x3_sefRequestInitPlacedStop(SefSpawnRequest *request);
struct SefEffectObject *x3_sefSpawnEffectFromRequest(SefSpawnRequest *spawnRequest);
void x3_sefRunEffectFrames(struct SefEffectObject *effectObject, f32 frames, f32 frameStep);

/* Spawns or updates every effect of the current cluster (up to 64): reads its 15 values into its effect group, builds
 * the spawn request, classifies the effect by its ee%03d_%03d name and moves the clip planes of the actor it names, or
 * spawns the effect (paused 1 skips spawning) and updates the group's effects.
 *
 * Port: the original laid the spawn request over the end of the value array to save stack. The values are read and
 * stored before the request is set up, so two separate objects give the same result. */
void x3_xenoActorEventSpawnEffects(s32 paused) {
    XevEffectRecord *effectEntry;
    XevEffectGroup *effectSlot;
    float values[16];
    SefSpawnRequest request;
    char effectName[16];
    u8 *payloadCursor;
    s32 entryIndex;
    struct SefEffectObject *effectHandle;
    s32 effectKind;
    s32 objectFlagWord;
    s32 visibleValue;

    entryIndex = 0;
    if (x3_gXevDesc.cluster->effectCount == 0) {
        return;
    }
    do {
        if (entryIndex >= 64) {
            x3_debugLogSourcePosition("XenoActorEvent_Effect.euc.c", 331, "not enough effect buffer !!\n");
        } else {
            effectEntry = x3_xenoActorEventTableGetEntry(x3_gXevDesc.cluster, entryIndex);
            if (effectEntry == 0) {
                x3_assertFailed("pElemEff", "XenoActorEvent_Effect.euc.c", 337);
            }
            effectSlot = &x3_gXevDesc.effects[entryIndex];
            payloadCursor = (u8 *)effectEntry + sizeof(XevEffectRecord);
            x3_tiMotionReadAnimatedValues(values, &payloadCursor, x3_gXevDesc.clusterFrame, 15);
            visibleValue = 0.0f < values[9];
            effectSlot->startFrames = (s32)values[10];
            effectSlot->visible = visibleValue;
            effectSlot->position[0] = values[0];
            effectSlot->position[1] = values[1];
            effectSlot->position[2] = values[2];
            effectSlot->position[3] = 1.0f;
            effectSlot->rotation[0] = values[3];
            effectSlot->rotation[1] = values[4];
            effectSlot->rotation[2] = values[5];
            effectSlot->rotation[3] = 1.0f;
            effectSlot->scale[0] = values[6];
            effectSlot->scale[1] = values[7];
            effectSlot->scale[2] = values[8];
            effectSlot->scale[3] = 1.0f;
            effectSlot->speed = values[11];
            effectSlot->colour[0] = values[12];
            effectSlot->colour[1] = values[13];
            effectSlot->colour[2] = values[14];
            effectSlot->colour[3] = 1.0f;
            x3_sefRequestInitPlacedStop(&request);
            request.effectKey = (effectEntry->group << 12) | effectEntry->part | 0x20000000;
            request.target = 0;
            request.children[0] = 0;
            request.unk_3A = 0;
            QuadwordCopy(&request.vector40, effectSlot->position);
            QuadwordCopy(&request.vector50, effectSlot->rotation);
            QuadwordCopy(&request.vector60, effectSlot->scale);
            QuadwordCopy(&request.vector70, effectSlot->colour);
            if (effectEntry->actorId >= 0) {
                request.sourceActor = x3_xenoCdActorSlotFind(effectEntry->actorId);
            } else {
                request.sourceActor = 0;
            }
            sprintf(effectName, "ee%03d_%03d", effectEntry->group, effectEntry->part);
            effectKind = x3_xenoActorEventClassifyId(effectName);
            switch (effectKind) {
            case 1: {
                /* ee200_000 sets the first pair of clip planes of the actor from the position and rotation, and
                 * the clip rotation from the scale of the group. */
                XenoActor *effect = request.sourceActor;
                if (effect != 0) {
                    objectFlagWord = effect->drawFlags & 0xFFF7FFFF;
                    effect->drawFlags = objectFlagWord;
                    memcpy(&effect->clipPlaneA, effectSlot->position, sizeof(effect->clipPlaneA));
                    memcpy(&effect->clipPlaneB, effectSlot->rotation, sizeof(effect->clipPlaneB));
                    memcpy(&effect->clipRotation, effectSlot->scale, sizeof(effect->clipRotation));
                    if (effectSlot->visible != 0) {
                        effect->drawFlags = objectFlagWord | 0x80000;
                    }
                }
            } break;
            case 2: {
                /* ee200_001 sets the second pair of clip planes when the first pair is in use, else the first. */
                XenoActor *effect = request.sourceActor;
                if (effect != 0 && effectSlot->visible != 0) {
                    if (effect->drawFlags & 0x100000) {
                        memcpy(&effect->clipPlaneSecondA, effectSlot->position, sizeof(effect->clipPlaneSecondA));
                        memcpy(&effect->clipPlaneSecondB, effectSlot->rotation, sizeof(effect->clipPlaneSecondB));
                    } else {
                        memcpy(&effect->clipPlaneA, effectSlot->position, sizeof(effect->clipPlaneA));
                        memcpy(&effect->clipPlaneB, effectSlot->rotation, sizeof(effect->clipPlaneB));
                        effect->drawFlags = effect->drawFlags | 0x100000;
                    }
                }
            } break;
            case 0:
            default: {
                if (effectSlot->visible != 0) {
                    if (paused != 1) {
                        effectHandle = x3_sefSpawnEffectFromRequest(&request);
                        if (effectHandle != 0) {
                            x3_xenoActorSlotBlockAdd(effectSlot, effectHandle);
                            if (effectSlot->startFrames != 0) {
                                x3_sefRunEffectFrames(effectHandle, (float)effectSlot->startFrames, 4.0f);
                            }
                            x3_sefHandleSetSpeed(effectHandle, effectSlot->speed);
                            if (x3_xevHalfRateMode() != 0) {
                                x3_sefHandleSetSpeed(effectHandle, effectSlot->speed + effectSlot->speed);
                            }
                        } else {
                            x3_debugLogSourcePosition("XenoActorEvent_Effect.euc.c", 469,
                                                      "*** failed craete effect %d %d\n", effectEntry->group,
                                                      effectEntry->part);
                        }
                    }
                }
                x3_xenoActorEffectGroupUpdate(effectSlot);
            }
            }
        }
        entryIndex++;
    } while ((u32)entryIndex < x3_gXevDesc.cluster->effectCount);
}

const char x3_gEsdPrefixEe[8] = "ee";
const char x3_gEsdPrefixCe[8] = "ce";
const char x3_gEsdPrefixPe[8] = "pe";
const char x3_gEsdPrefixEf[8] = "ef\\";

const char *x3_gEsdFilePrefixes[] = {x3_gEsdPrefixPe, x3_gEsdPrefixCe, x3_gEsdPrefixEe, 0};
