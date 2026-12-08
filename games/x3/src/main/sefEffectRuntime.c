#include "common.h"
#include "main/sc_get.h"
#include "main/sefEffectRuntime.h"
#include "main/sefEffectTable.h"
#include "main/sefGeometry.h"
#include "main/sv_get_image_item.h"
#include "main/xenoActor.h"
#include "main/xgl_thread.h"
#include "quadword.h"
#include "vu0_macro.h"

extern int x3_sefEffectRecordCount;
extern SefEffectRecord *x3_sefEffectRecords;
extern SefEntryTableShort x3_sefEffectEntryTable;
extern int x3_gSefAllocRecordCursor;
extern int x3_gSefEffectSlotCursor;
extern int x3_gSefFieldTypeFlags[];
SefEffectRecord *x3_sefGetScheduler(void);
int x3_sefCreateScheduler(unsigned short *tableId, const SefLinkedContext *scheduleRequest,
                          const Vector4 *scheduleOffset, const void *loadTag, int reuseIndex);
int x3_sefScheduleEffectRecord(unsigned short *table, const SefLinkedContext *request, const Vector4 *offset,
                               const void *loadTag, int delayFrames, int reuseIndex, int flag, int loadFlags);
void x3_sefReleaseEffectRecord(int recordIndex);
int x3_sefEffectFlagTest(int mask);
void x3_sefRunEffectStep(void);
void x3_sefInstallDrawCallbacks(void);
void x3_sefClearEffectTallies(void);
int x3_sefRunEffectRecords(SefEffectRecord *only);
void x3_sdvExecOwnerAlters(SefEffectRecord *record);
void x3_sefEffectGroupStep(SefEffectGroup *group);
int x3_sefCountOwnerGroupRecords(int effectKey, unsigned short createdStep);
void x3_sefClearOwnerGroupFlags(int effectKey, unsigned short createdStep, int mask);
void x3_sefRegisterGroupCenter(int effectKey, unsigned short createdStep);
int x3_sefCountFlaggedEffects(const SefEffectRecord *record);
int x3_srsParseEffectFileName(char *fileName);
void x3_svSceneFlagsSet(unsigned int mask);
void x3_scWaterCrossingTableReset(int mode);

/* The kind of record flags: the record is kept for the replay after a battle and is not released here. */
#define SEF_RECORD_KEPT 0x04000000

/* Calls sefReleaseEffectRecord for every in-use effect record whose bit 0x04000000 (a record kept for replay) is clear.
 */
void x3_sefReleaseUnflaggedRecords(void) {
    int i;

    for (i = 0; i < x3_sefEffectRecordCount; i++) {
        if (x3_sefEffectRecords[i].inUse != 0 && (x3_sefEffectRecords[i].flags & SEF_RECORD_KEPT) == 0) {
            x3_sefReleaseEffectRecord(i);
        }
    }
}

/* sefKeptEffectKeys: effect keys, -1 terminated. */
int x3_sefKeptEffectKeys[] = {0x00136014, 0x00136015, -1, 0};

/* Calls sefReleaseEffectRecord for every in-use effect record whose effect key is not in the sefKeptEffectKeys list
 * (the two effects kept in an E.S. battle). */
void x3_sefReleaseUnlistedEffects(void) {
    int i;
    int keyIndex;
    int isUnlisted;

    for (i = 0; i < x3_sefEffectRecordCount; i++) {
        if (x3_sefEffectRecords[i].inUse != 0) {
            isUnlisted = 1;
            for (keyIndex = 0; x3_sefKeptEffectKeys[keyIndex] != -1; keyIndex++) {
                if (x3_sefEffectRecords[i].effectKey == x3_sefKeptEffectKeys[keyIndex]) {
                    isUnlisted = 0;
                }
            }
            if (isUnlisted == 1) {
                x3_sefReleaseEffectRecord(i);
            }
        }
    }
}

/*
 * Releases the in-use effect records and the groups whose image list carries the file key fileKey (the effect key of
 * the file). A negative fileKey matches every record and group.
 */
void x3_sefReleaseFileEffects(int fileKey) {
    int i;

    for (i = 0; i < x3_sefEffectRecordCount; i++) {
        if (x3_sefEffectRecords[i].inUse != 0) {
            if (fileKey < 0 || x3_svResourceTypeLists[x3_sefEffectRecords[i].mapper].effectKey == fileKey) {
                x3_sefReleaseSlotsByKey(i, 1);
                x3_sefReleaseEffectRecord(i);
            }
        }
    }
    for (i = 0; i < SEF_GROUP_COUNT; i++) {
        SefEffectGroup *group = x3_sefGetActorSlot(i);

        if (group != 0) {
            if (fileKey < 0 || x3_svResourceTypeLists[group->mapper].effectKey == fileKey) {
                x3_sefEffectInstanceRelease(group);
            }
        }
    }
}

/*
 * Releases the effect records and groups of the effect key effectKey. A negative effectKey matches all of them (and
 * resets the record and slot cursors), a key of kind 3 or with sub number 0 names a file and goes to
 * sefReleaseFileEffects instead.
 */
void x3_sefReleaseOwnerEffects(int effectKey) {
    int i;

    if (effectKey < 0) {
        x3_gSefAllocRecordCursor = 0;
        x3_gSefEffectSlotCursor = 0;
    }
    if ((effectKey > 0 && ((effectKey >> 28) & 3) == 3) || (effectKey & 0x3ff) == 0) {
        x3_sefReleaseFileEffects(effectKey);
        return;
    }
    for (i = 0; i < x3_sefEffectRecordCount; i++) {
        if (x3_sefEffectRecords[i].inUse != 0 && (effectKey < 0 || x3_sefEffectRecords[i].effectKey == effectKey)) {
            x3_sefReleaseSlotsByKey(i, 1);
            x3_sefReleaseEffectRecord(i);
        }
    }
    for (i = 0; i < SEF_GROUP_COUNT; i++) {
        SefEffectGroup *group = x3_sefGetActorSlot(i);

        if (group != 0 && (group->effectKey == effectKey || effectKey < 0)) {
            x3_sefEffectInstanceRelease(group);
        }
    }
}

/* Releases the effect or group a handle names: a record (handleClass 0) frees itself when in use. */
void x3_sefEffectHandleRelease(SefEffectObject *effectObject) {
    if (effectObject != 0) {
        if (effectObject->handleClass == 0) {
            SefEffectRecord *record = (SefEffectRecord *)effectObject;
            int effectIndex = record->recordIndex;

            if (x3_sefEffectRecords[effectIndex].inUse != 0) {
                x3_sefReleaseSlotsByKey(effectIndex, 1);
                x3_sefReleaseEffectRecord(effectIndex);
            }
        } else {
            x3_sefEffectInstanceRelease((SefEffectGroup *)effectObject);
        }
    }
}

/* Per-frame effect update, the game loop's flag 0x400 resets the draw state instead. */
void x3_sefFrameUpdate(void) {
    if (x3_gGameLoopRuntimeStorage.loopFlags & 0x400) {
        x3_sefResetDrawState();
        return;
    }
    if (x3_sefEffectFlagTest(1) == 0 && !x3_StepDrawRun) {
        x3_sefRunEffectStep();
    }
    x3_sefInstallDrawCallbacks();
}

/*
 * Runs the effect object for `frames` frames, `frameStep` at a time (with no object, the whole effect system). The
 * step of the keyframe block holds the step in thousandths for the length of the run and is restored afterwards.
 */
void x3_sefRunEffectFrames(SefEffectObject *effectObject, float frames, float frameStep) {
    float elapsed;
    int savedStep;

    if (frameStep <= 0.0f) {
        return;
    }
    savedStep = x3_sefKeyframeStepBlock.stepThousandths;
    x3_sefKeyframeStepBlock.stepThousandths = (int)((frameStep + 0.0001f) * 1000.0f);
    elapsed = 0.0f;
    if (effectObject == 0) {
        while (elapsed < frames) {
            elapsed += frameStep;
            x3_sefRunEffectStep();
        }
    } else {
        x3_sefClearEffectTallies();
        if (effectObject->handleClass == 0) {
            SefEffectRecord *record = (SefEffectRecord *)effectObject;

            elapsed = 0.0f;
            while (elapsed < frames) {
                elapsed += frameStep;
                x3_sefRunEffectRecords(record);
                x3_sdvExecOwnerAlters(record);
                x3_sefEffectGroupStep(x3_sefFindEffectById(record->recordIndex));
            }
        } else {
            for (elapsed = 0.0f; elapsed < frames; elapsed += frameStep) {
                x3_sefEffectGroupStep((SefEffectGroup *)effectObject);
            }
        }
    }
    x3_sefKeyframeStepBlock.stepThousandths = savedStep;
}

/*
 * Runs the records and groups of the source actor for `frames` frames, `frameStep` at a time, a negative effectKey
 * matches every effect key.
 */
void x3_sefRunGroupEffectFrames(struct XenoActor *sourceActor, int effectKey, float frames, float frameStep) {
    int i;

    if (sourceActor != 0) {
        for (i = 0; i < x3_sefEffectRecordCount; i++) {
            if (x3_sefEffectRecords[i].inUse != 0 && x3_sefEffectRecords[i].sourceActor == sourceActor) {
                if (x3_sefEffectRecords[i].effectKey == effectKey || effectKey < 0) {
                    x3_sefRunEffectFrames((SefEffectObject *)&x3_sefEffectRecords[i], frames, frameStep);
                }
            }
        }
        for (i = 0; i < SEF_GROUP_COUNT; i++) {
            SefEffectGroup *group = x3_sefGetActorSlot(i);

            if (group != 0 && group->sourceActor == sourceActor) {
                if (group->effectKey == effectKey || effectKey < 0) {
                    x3_sefRunEffectFrames((SefEffectObject *)group, frames, frameStep);
                }
            }
        }
    }
}

/* Starts the effect object for effectScale frames, stepping one frame at a time. */
void x3_sefEffectStartScaled(SefEffectObject *effectObject, float effectScale) {
    x3_sefRunEffectFrames(effectObject, effectScale, 1.0f);
}

/*
 * Resets a request block: clears it, then writes the reset values (speed 1.0, no record to reuse, the origin in the
 * position and the rotation and (1, 1, 1, 1) in the scale and the colour).
 */
static void sefRequestReset(SefSpawnRequest *request) {
    memset(request, 0, sizeof(*request));
    request->speed = 1.0f;
    request->reuseRecord = -1;
    request->unk_3A = 0;
    request->unk_3C = 0;
    Vu0SetOrigin(&request->vector40);
    Vu0SetOrigin(&request->vector50);
    request->vector60.x = 1.0f;
    request->vector60.y = 1.0f;
    request->vector60.z = 1.0f;
    request->vector60.w = 1.0f;
    request->vector70.x = 1.0f;
    request->vector70.y = 1.0f;
    request->vector70.z = 1.0f;
    request->vector70.w = 1.0f;
}

/* Initialises a request block with play state 0: the effect attaches to its actors. */
void x3_sefRequestInitAttached(SefSpawnRequest *request) {
    sefRequestReset(request);
    request->playState = 0;
}

/* Initialises a request block with play state 1: the effect is placed with the vectors of the block. */
void x3_sefRequestInitPlaced(SefSpawnRequest *request) {
    sefRequestReset(request);
    request->playState = 1;
}

/* Initialises a request block with play state 2 (treated like state 1 by the spawn code). */
void x3_sefRequestInitPlacedStop(SefSpawnRequest *request) {
    sefRequestReset(request);
    request->playState = 2;
}

/* The effect system's reference of the list of an effect file: one more user. */
static void sefIncrementRef(int listIndex) {
    x3_svResourceTypeLists[listIndex].userCount++;
}

/*
 * The output link of the spawn modes that make a group: when the script has a spec list, a group is built for it (its
 * link key is the record index) and the request's vectors are stored in its transform record. Returns the group, or
 * null, and the new record index in *linkKey.
 */
static SefEffectGroup *sefLinkGroupOutput(const SefSpawnRequest *request, const ScScript *tag, int *linkKey,
                                          int effectKey, const SefLinkedContext *requestKey) {
    SefEffectGroup *group = 0;

    if (x3_sefSpecListAddress != 0) {
        *linkKey = x3_sefGroupSpawn(x3_sefSpecListAddress, tag, *linkKey, effectKey, requestKey->source,
                                    requestKey->target);
        if (*linkKey >= 0) {
            SefEffectTransform *output;

            group = x3_sefGetActorSlot(*linkKey);
            output = x3_sefGetEffectTransform(group->transform);
            if (output != 0) {
                QuadwordCopyT0(&output->position, &request->vector40);
                QuadwordCopyT0(&output->scale, &request->vector60);
                QuadwordCopyT0(&output->colour, &request->vector70);
                output->effectKey = effectKey;
            }
        }
    }
    return group;
}

/*
 * Spawns the effect a request describes: picks the scheduler table of its group, creates the scheduler entry for the
 * current spawn mode (sefScriptKind), then either stores the vectors of an early request in the entry or keeps the key
 * block for the next request. Returns the record, or the group when no record was made.
 */
SefEffectObject *x3_sefSpawnEffectFromRequest(SefSpawnRequest *spawnRequest) {
    SefLinkedContext requestKey;
    int schedTableOffset;
    int schedTableFlag;
    int otherSchedOffset;
    SefEffectRecord *ownerGroupSlot = 0;
    int ownerGroupCount;
    SefEffectRecord *schedSlot = 0;
    SefEffectGroup *group = 0;
    SefEffectRecord *sched;
    ScScript *schedTable;
    ScScript *otherSchedTable;
    int effectKey;
    int schedIndex;
    int spawnMode;
    int anySlotBusy;
    int subSlotNumber;
    SefEffectSlot *effectSlot;

    if (spawnRequest->effectName) {
        effectKey = x3_srsParseEffectFileName((char *)spawnRequest->effectName);
    } else {
        effectKey = spawnRequest->effectKey;
    }
    if (spawnRequest->playState && ((effectKey >> 12) & 0x3FF) == 200) {
        return 0;
    }
    sched = x3_sefGetScheduler();
    schedIndex = -1;
    schedTableFlag = 0;
    schedTable = x3_scScriptLookup(effectKey, &schedTableOffset, 1, &schedTableFlag);
    if (!schedTable) {
        return 0;
    }
    memset(&requestKey, 0, sizeof(requestKey));
    requestKey.source = spawnRequest->sourceActor;
    requestKey.target = spawnRequest->target;
    requestKey.actors[0] = spawnRequest->children[0];
    requestKey.actors[1] = spawnRequest->children[1];
    requestKey.actors[2] = spawnRequest->children[2];
    requestKey.actors[3] = spawnRequest->children[3];
    requestKey.effectKey = effectKey;
    requestKey.scale = spawnRequest->speed;
    requestKey.word20 = spawnRequest->unk_3A;
    requestKey.word22 = spawnRequest->unk_3C;
    requestKey.word24 = spawnRequest->unk_18;
    requestKey.word28 = spawnRequest->unk_1C;
    requestKey.word2C = spawnRequest->unk_20;
    x3_gSbStudioBlock[2] &= ~0x10ULL;
    spawnMode = x3_sefScriptKind;
    if (spawnMode == 64) {
        if (schedTableOffset) {
            schedIndex = x3_sefCreateScheduler((unsigned short *)schedTable + schedTableOffset, &requestKey, 0,
                                               schedTable, spawnRequest->reuseRecord);
            if (schedIndex >= 0) {
                schedSlot = sched + schedIndex;
                subSlotNumber = 0;
                anySlotBusy = 0;
                for (; subSlotNumber < 32; subSlotNumber++) {
                    if (schedSlot->slotIds[subSlotNumber] >= 0) {
                        anySlotBusy = 1;
                        break;
                    }
                }
                if (!anySlotBusy) {
                    sefIncrementRef(schedSlot->mapper);
                    schedSlot = 0;
                    x3_sefReleaseEffectRecord(schedIndex);
                    schedIndex = -1;
                }
            }
        }
        group = sefLinkGroupOutput(spawnRequest, schedTable, &schedIndex, effectKey, &requestKey);
    } else if (spawnMode == 62 || spawnMode == 65 || spawnMode == 66) {
        ownerGroupCount = x3_sefCountOwnerGroupRecords(effectKey, x3_gSefExecSteps);
        if (x3_sefScriptKind == 65) {
            x3_svSceneFlagsSet(1);
        }
        if (ownerGroupCount == 0) {
            otherSchedTable = x3_scScriptLookup(effectKey, &otherSchedOffset, 0, 0);
            if (otherSchedTable) {
                schedIndex = x3_sefCreateScheduler((unsigned short *)otherSchedTable + otherSchedOffset, &requestKey,
                                                   0, otherSchedTable, -1);
                if (schedIndex >= 0) {
                    SefEffectRecord *schedEntry = sched + schedIndex;

                    if (x3_sefCountFlaggedEffects(schedEntry) == 0) {
                        schedEntry->flags = (schedEntry->flags | 0x08000000) & 0xFDFFFFFF;
                    } else {
                        schedEntry->flags |= 0x0A000000;
                    }
                    ownerGroupSlot = &sched[schedIndex];
                    if (x3_sefScriptKind == 65) {
                        ownerGroupSlot->flags |= 0x00802000;
                    }
                }
            }
            if (x3_sefScriptKind == 66) {
                group = sefLinkGroupOutput(spawnRequest, schedTable, &schedIndex, effectKey, &requestKey);
            }
        } else {
            x3_sefClearOwnerGroupFlags(effectKey, x3_gSefExecSteps, 0x02000000);
            x3_gSbStudioBlock[2] |= 0x10ULL;
        }
        if (schedTableOffset) {
            schedIndex = x3_sefScheduleEffectRecord((unsigned short *)schedTable + schedTableOffset, &requestKey, 0,
                                                    schedTable, x3_sefOwnerGroupDelay * ownerGroupCount, -1, 1, 0);
            if (schedIndex >= 0) {
                schedSlot = sched + schedIndex;
                if (x3_sefScriptKind == 65) {
                    schedSlot->flags |= 0x00804000;
                }
                effectSlot = x3_sefGetEffectSlot(schedSlot->slotIds[0]);
                if (effectSlot && schedTableFlag) {
                    effectSlot->flags |= 0x20000000;
                }
            }
        }
        x3_sefRegisterGroupCenter(effectKey, x3_gSefExecSteps);
    } else {
        schedIndex = x3_sefCreateScheduler((unsigned short *)schedTable + schedTableOffset, &requestKey, 0, schedTable,
                                           spawnRequest->reuseRecord);
        if (schedIndex >= 0) {
            schedSlot = sched + schedIndex;
            if (x3_sefScriptKind == 61) {
                schedSlot->flags |= 0x00800000;
            }
        }
    }
    if (schedSlot) {
        sefIncrementRef(schedSlot->mapper);
    }
    if (ownerGroupSlot) {
        sefIncrementRef(ownerGroupSlot->mapper);
    }
    if (group) {
        sefIncrementRef(group->mapper);
    }
    if (schedSlot == 0) {
        return (SefEffectObject *)group;
    }
    schedSlot->scalePercent = spawnRequest->spawnCounter;
    if (spawnRequest->playState == 0) {
        SefLinkedContext *keys = x3_sefGetRequestKeys();

        keys->source = spawnRequest->sourceActor;
        keys->word20 = spawnRequest->unk_3A;
        keys->target = spawnRequest->target;
        keys->word22 = spawnRequest->unk_3C;
        keys->actors[0] = spawnRequest->children[0];
        keys->effectKey = effectKey;
        keys->scale = spawnRequest->speed;
        keys->actors[1] = spawnRequest->children[1];
        keys->actors[2] = spawnRequest->children[2];
        keys->actors[3] = spawnRequest->children[3];
    } else {
        QuadwordCopyT0(&schedSlot->position, &spawnRequest->vector40);
        QuadwordCopyT0(&schedSlot->rotation, &spawnRequest->vector50);
        QuadwordCopyT0(&schedSlot->scale, &spawnRequest->vector60);
        QuadwordCopyT0(&schedSlot->color, &spawnRequest->vector70);
        schedSlot->flags |= 0x12;
    }
    return (SefEffectObject *)schedSlot;
}

/* Stores the field type of the stage: resets the water crossing table with it (scWaterCrossingTableReset), then sets
 * the three x3_gSefFieldTypeFlags words: field type 1 clears them all, 2 clears word 2 and sets words 0 and 1, any
 * other type sets them all. Word 0 lets line effects keep their gravity and word 1 their bounce (seft.c), word 2 is
 * not read. */
void x3_sefSetFieldType(int fieldType) {
    x3_scWaterCrossingTableReset(fieldType);
    switch (fieldType) {
    case 1:
        x3_gSefFieldTypeFlags[0] = 0;
        x3_gSefFieldTypeFlags[1] = 0;
        x3_gSefFieldTypeFlags[2] = 0;
        break;
    case 2:
        x3_gSefFieldTypeFlags[2] = 0;
        x3_gSefFieldTypeFlags[0] = 1;
        x3_gSefFieldTypeFlags[1] = 1;
        break;
    default:
        x3_gSefFieldTypeFlags[0] = 1;
        x3_gSefFieldTypeFlags[1] = 1;
        x3_gSefFieldTypeFlags[2] = 1;
        break;
    }
}

/* Returns the effectEntryFlags of the entry of the actor, or 0 when there is none. */
int x3_sefActorFlagsGet(struct XenoActor *actor) {
    int i;

    if (actor != 0) {
        for (i = 0; i < x3_sefEffectEntryTable.effectEntryCount; i++) {
            if (x3_sefEffectEntryTable.effectEntries[i].owner == actor) {
                return x3_sefEffectEntryTable.effectEntries[i].effectEntryFlags;
            }
        }
    }
    return 0;
}

/* Returns the count of live slots of a record, or 0 for a group handle. */
unsigned char x3_sefEffectLiveSlotCount(SefEffectObject *effectObject) {
    if ((effectObject != 0) && (effectObject->handleClass == 0)) {
        return ((SefEffectRecord *)effectObject)->liveSlotCount;
    }
    return 0;
}

/* Returns nonzero while the effect still plays: for a record its slot list or its keyed-group flag, for a group
 * sefGroupIsAlive (the group has live emitters). */
int x3_sefEffectIsAlive(SefEffectObject *effectObject) {
    int isFlagged = 0;

    if (effectObject != 0) {
        if (effectObject->handleClass == 0) {
            SefEffectRecord *record = (SefEffectRecord *)effectObject;

            isFlagged = record->slotList != 0;
            if (isFlagged == 0) {
                isFlagged = x3_sefKeyedSlotIsFlagged(record->recordIndex);
            }
        } else {
            isFlagged = x3_sefGroupIsAlive((SefEffectGroup *)effectObject);
        }
    }
    return isFlagged;
}
