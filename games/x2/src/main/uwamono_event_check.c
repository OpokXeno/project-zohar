#include "common.h"
#include "shared.h"
#include "main/game_camera.h"
#include "main/pad.h"
#include "main/xgl_font.h"
#include "main/game_data.h"
#include "main/undulate.h"
#include "main/sef.h"
#include "ov01/sb_vm.h"
#include "main/get.h"
#include "main/res_get_path.h"
#include "main/uwamono_event_check.h"
#include "main/pause_menu_page_uwamono.h"
#include "main/se_bank_load.h"

#include "main/xgl_2.h"
#define UWAMONO_RECORD_COUNT 256
#define FOOT_STEP_TABLE_COUNT 44
#define FOOT_EFFECT_FIRST 500
#define FOOT_EFFECT_SECOND 501
#define FOOT_SOUND_NONE -1
/* 50 degrees in radians: the half-angle of the search fan. */
#define UWAMONO_SEARCH_FAN_ANGLE 0.87266469f

extern int x2_uwamonoEventIds[];
extern unsigned char x2_mapSceneScriptBuffer[];
int x2_Check_InsideID(int index, int other, int third);

typedef struct FootStepEntry {
    int key;
    int rising[4];
    int falling[4];
} FootStepEntry;

typedef struct FootStepTable {
    FootStepEntry entries[FOOT_STEP_TABLE_COUNT];
    unsigned int tailEntries[30];
} FootStepTable;

extern FootStepTable x2_footStepTable;
/* Float view of a word: entry 0 of footStepEffectLevelTable is the denormal 0x00000020, which the compiler flushes if
 * written as a float. */
typedef union FloatWord {
    unsigned int bits;
    float value;
} FloatWord;

extern FloatWord x2_footStepEffectLevelTable[];

void x2_Sound_FootStep(int index) {
    MapCollisionObject probe;
    UwamonoState *motions;
    UwamonoRecord *record;
    struct XenoActor *actor;
    SefEffectRecord *effect;
    float surfaceLevel;
    float soundCueValue;
    int tableIndex;
    int i;
    int soundBank;
    int surfaceKind;
    int previousFrame;
    int currentFrame;
    int soundCue;
    int effectId;
    int stepped;
    Vector4 *position;

    record = &x2_uwamonoRecords[index];
    motions = record->body.motions;
    actor = record->body.actor;
    soundCue = FOOT_SOUND_NONE;
    effectId = -1;
    stepped = 0;
    x2_UnduParamInit(&probe);
    position = &actor->position;
    probe.block = x2_UnduDataGetHeader(0x700, motions->footId);
    x2_UnduCheck(position, 0, &probe);
    soundBank = x2_seFootBankFromKind(record->key, probe.kind);
    surfaceKind = (unsigned char)probe.kind + 1;
    previousFrame = x2_F2I(motions->stepFrame);
    currentFrame = x2_F2I(actor->frame);
    if (record->key <= 0x6FFFF) {
        tableIndex = -1;
        for (i = 0; i < FOOT_STEP_TABLE_COUNT; i++) {
            if (x2_footStepTable.entries[i].key == record->key) {
                tableIndex = i;
                break;
            }
        }
        switch (actor->mode) {
        case 0:
            if (surfaceKind == 10) {
                if (record->form == 1.0f) {
                    if (previousFrame < 4 && currentFrame >= 4) {
                        effectId = FOOT_EFFECT_FIRST;
                        soundCue = -2;
                    }
                    if (previousFrame < 42 && currentFrame >= 42) {
                        effectId = FOOT_EFFECT_SECOND;
                        soundCue = -2;
                    }
                } else if (currentFrame == 5 || currentFrame == 27) {
                    soundCue = -2;
                }
                stepped = 1;
            }
            break;
        case 1:
            if (tableIndex != -1) {
                for (i = 0; i < 4; i++) {
                    if (previousFrame < x2_footStepTable.entries[tableIndex].rising[i] &&
                        currentFrame >= x2_footStepTable.entries[tableIndex].rising[i]) {
                        soundCue = soundBank;
                        stepped = 1;
                        effectId = FOOT_EFFECT_FIRST + i % 2;
                        break;
                    }
                }
                if (i != 4) {
                    break;
                }
            }
            {
                if (record->form == 1.0f) {
                    if (previousFrame < 4 && currentFrame >= 4) {
                        effectId = FOOT_EFFECT_FIRST;
                        soundCue = soundBank;
                    }
                    if (previousFrame < 23 && currentFrame >= 23) {
                        soundCue = soundBank;
                        effectId = FOOT_EFFECT_SECOND;
                    }
                } else {
                    if (surfaceKind == 50 && (unsigned int)(record->key - 0x14002) < 2U) {
                        break;
                    }
                    if (previousFrame < 2 && currentFrame >= 2) {
                        effectId = FOOT_EFFECT_FIRST;
                        soundCue = soundBank;
                    }
                    if (previousFrame < 26 && currentFrame >= 26) {
                        soundCue = soundBank;
                        effectId = FOOT_EFFECT_SECOND;
                    }
                }
                goto setMoved;
            }
            break;
        case 2:
            if (tableIndex != -1) {
                for (i = 0; i < 4; i++) {
                    if (previousFrame < x2_footStepTable.entries[tableIndex].falling[i] &&
                        currentFrame >= x2_footStepTable.entries[tableIndex].falling[i]) {
                        soundCue = soundBank;
                        stepped = 1;
                        effectId = FOOT_EFFECT_FIRST + i % 2;
                        break;
                    }
                }
                if (i != 4) {
                    break;
                }
            }
            {
                if (record->form == 1.0f) {
                    if (previousFrame < 16 && currentFrame >= 16) {
                        effectId = FOOT_EFFECT_FIRST;
                        soundCue = soundBank;
                    }
                    if (previousFrame < 4 && currentFrame >= 4) {
                        soundCue = soundBank;
                        effectId = FOOT_EFFECT_SECOND;
                    }
                } else {
                    if (surfaceKind == 50 && (unsigned int)(record->key - 0x14002) < 2U) {
                        break;
                    }
                    if ((unsigned int)(record->key - 0x14002) < 2U) {
                        if (previousFrame < 2 && currentFrame >= 2) {
                            effectId = FOOT_EFFECT_FIRST;
                            soundCue = soundBank;
                        }
                        if (previousFrame < 15 && currentFrame >= 15) {
                            soundCue = soundBank;
                            effectId = FOOT_EFFECT_SECOND;
                        }
                    } else {
                        if (previousFrame < 6 && currentFrame >= 6) {
                            effectId = FOOT_EFFECT_FIRST;
                            soundCue = soundBank;
                        }
                        if (previousFrame < 19 && currentFrame >= 19) {
                            soundCue = soundBank;
                            effectId = FOOT_EFFECT_SECOND;
                        }
                    }
                }
            /* Case 1 jumps into the tail of case 2: duplicating the three statements into case 1 changes the code. */
            setMoved:
                stepped = 1;
                if (tableIndex != -1) {
                    soundCue = FOOT_SOUND_NONE;
                }
            }
            break;
        }
        if (index == x2_uwamonoCurrentIndex && actor->velocity.y != 0.0f) {
            effectId = -1;
            soundCue = FOOT_SOUND_NONE;
        }
        if (!(actor->drawFlags & 0x10000000) && !(record->flags & 0x4000) && effectId != -1) {
            effect = x2_sefCreateEffectCf((effectId << 0xC) | surfaceKind | 0x10000000, 0, 0);
            if ((unsigned int)(surfaceKind - 10) < 10U &&
                (surfaceLevel = x2_footStepEffectLevelTable[surfaceKind].value) != -1000.0f) {
                if (effect != 0) {
                    effect->fieldA5C = surfaceLevel;
                }
            }
            if (effect != 0) {
                x2_sefSetRecordOwner(effect, actor);
            }
        }
        soundCueValue = (float)soundCue;
        motions->stepFrame = actor->frame;
        if (soundCueValue != motions->soundCue) {
            if (soundCue < 0) {
                motions->soundCue = -1.0f;
                return;
            }
            if (stepped == 1) {
                if (index == x2_uwamonoCurrentIndex) {
                    x2_seTonePlay(soundCue);
                } else {
                    int pan = x2_seVoicePanVolumeFromPosition(&position->x);
                    if (pan != 0) {
                        x2_seTonePlay((pan << 8) + soundCue + 0x01000000);
                    }
                }
            }
            motions->soundCue = soundCueValue;
        }
    }
}

/* Queues event kind `slot` (its script id from uwamonoEventIds) with two record ids.
 * The search handlers below all send kind 2. */
void x2_uwamonoSendEvent(int slot, int first, int second) {
    SbMessage message;
    int eventId;

    eventId = x2_uwamonoEventIds[slot];
    if (eventId != -1) {
        message.kind = slot;
        message.args[0] = first;
        message.args[1] = second;
        x2_sbThreadEnqueue((struct SbImageHeader *)x2_mapSceneScriptBuffer, eventId, &message, 0);
    }
}

void x2_uwamonoSearchArcHit(int index, int other, int third) {
    UwamonoRecord *records;
    UwamonoRecord *record;
    struct XenoActor *actor;
    float thirdWidth;
    UwamonoRecord *thirdRecord;
    int thirdStride;
    int hit;

    records = x2_uwamonoRecords;
    record = &records[index];
    actor = record->body.actor;
    hit = x2_Check_InsideID(index, other, third);
    thirdStride = third * 17;
    if (hit != 0) {
        thirdRecord = &records[third];
        thirdWidth = thirdRecord->turnTo.x;
        if (!(thirdWidth < 6.28f) || x2_Check_Angle(actor->direction.y, records[other].turnFrom.x - thirdWidth * 0.5f,
                                                 records[other].turnFrom.x + thirdWidth * 0.5f) != 0) {
            x2_uwamonoSendEvent(2, records[actor->moved].id, records[other].id);
        }
    }
}

void x2_uwamonoSearchFacingHit(int index, int other, int third) {
    UwamonoRecord *records;
    UwamonoRecord *record;
    struct XenoActor *actor;
    UwamonoRecord *thirdRecord;
    float thirdWidth;
    float halfWidth;
    float upper;
    float lower;

    records = x2_uwamonoRecords;
    record = &records[index];
    actor = record->body.actor;
    if ((x2_gameWork.control & 0x20000000) != 0) {
        return;
    }
    if ((x2_PadData[0].pressed & PAD_CIRCLE) == 0) {
        return;
    }
    if (x2_Check_InsideID(index, other, third) == 0) {
        return;
    }
    records = x2_uwamonoRecords;
    thirdRecord = &x2_uwamonoRecords[third];
    thirdWidth = thirdRecord->turnTo.x;
    halfWidth = thirdWidth * 0.5f;
    upper = x2_uwamonoRecords[other].turnFrom.x + halfWidth;
    lower = x2_uwamonoRecords[other].turnFrom.x - halfWidth;
    if (x2_Check_Angle(actor->rotation.y, lower, upper) == 0) {
        return;
    }
    x2_uwamonoSendEvent(2, records[actor->moved].id, records[other].id);
}

void x2_uwamonoSearchTouchHitShape3(int index, int other, int third) {
    UwamonoRecord *record;
    struct XenoActor *actor;

    record = &x2_uwamonoRecords[index];
    actor = record->body.actor;
    if (x2_Check_InsideID(index, other, third) != 0) {
        x2_uwamonoSendEvent(2, x2_uwamonoRecords[actor->moved].id, x2_uwamonoRecords[other].id);
    }
}

void x2_uwamonoSearchFacingHitShape4(int index, int other, int third) {
    UwamonoRecord *const records = x2_uwamonoRecords;
    UwamonoRecord *record;
    struct XenoActor *actor;
    UwamonoRecord *thirdRecord;
    float thirdWidth;
    float halfWidth;
    float upper;
    float lower;
    float otherAngle;

    record = &records[index];
    actor = record->body.actor;
    if ((x2_gameWork.control & 0x20000000) != 0) {
        return;
    }
    if ((x2_PadData[0].pressed & 0x20) == 0) {
        return;
    }
    if (x2_Check_InsideID(index, other, third) == 0) {
        return;
    }
    thirdRecord = &records[third];
    thirdWidth = thirdRecord->turnTo.x;
    halfWidth = thirdWidth * 0.5f;
    otherAngle = x2_uwamonoRecords[other].turnFrom.x;
    lower = otherAngle - halfWidth;
    upper = otherAngle + halfWidth;
    if (x2_Check_Angle(actor->rotation.y, lower, upper) == 0) {
        return;
    }
    x2_uwamonoSendEvent(2, records[actor->moved].id, records[other].id);
}

extern unsigned char x2_locaterHitFlag;

void x2_EventCheck_Square_Button_Center(int index, int other, int third) {
    struct XenoActor *actor = x2_uwamonoRecords[index].body.actor;

    if ((x2_gameWork.control & 0x20000000) == 0) {
        if ((x2_PadData[0].pressed & PAD_CIRCLE) != 0) {
            float angle;
            float radius;
            angle = x2_uwamonoRecords[other].turnTo.x / 3.14159265f * 180.0f;
            radius = actor->radius;
            if (x2_Check_InsideFan(-1, &actor->position, actor->rotation.y, UWAMONO_SEARCH_FAN_ANGLE,
                                &x2_uwamonoRecords[other].position, angle, radius, -1) != 0) {
                if (x2_Check_InsideID(index, other, third) != 0) {
                    x2_uwamonoSendEvent(2, x2_uwamonoRecords[actor->moved].id, x2_uwamonoRecords[other].id);
                }
            }
        }
    }
}

void x2_uwamonoSearchPlainHit(int index, int other, int third) {
    struct XenoActor *actor;

    actor = x2_uwamonoRecords[index].body.actor;
    if (x2_Check_InsideID(index, other, third) != 0) {
        x2_uwamonoSendEvent(2, x2_uwamonoRecords[actor->moved].id, x2_uwamonoRecords[other].id);
    }
}

void x2_EventCheck_Circle_Button_Center_Unused(int index, int other, int third) {
    struct XenoActor *actor = x2_uwamonoRecords[index].body.actor;

    if ((x2_gameWork.control & 0x20000000) == 0) {
        if ((x2_PadData[0].pressed & PAD_CIRCLE) != 0) {
            float angle;
            float radius;
            angle = x2_uwamonoRecords[other].turnTo.x / 3.14159265f * 180.0f;
            radius = actor->radius;
            if (x2_Check_InsideFan(-1, &actor->position, actor->rotation.y, UWAMONO_SEARCH_FAN_ANGLE,
                                &x2_uwamonoRecords[other].position, angle, radius, -1) != 0) {
                if (x2_Check_InsideID(index, other, third) != 0) {
                    x2_uwamonoSendEvent(2, x2_uwamonoRecords[actor->moved].id, x2_uwamonoRecords[other].id);
                }
            }
        }
    }
}

void x2_uwamonoSearchCircleFacing(int index, int other, int third) {
    struct XenoActor *actor = x2_uwamonoRecords[index].body.actor;

    if ((x2_gameWork.control & 0x20000000) == 0) {
        if ((x2_PadData[0].pressed & PAD_CIRCLE) != 0) {
            int otherIndex = other;
            if (x2_Check_InsideID(index, other, third) != 0) {
                float centerAngle = x2_uwamonoRecords[otherIndex].turnFrom.x;
                struct UwamonoRecord *thirdRecord = &x2_uwamonoRecords[third];
                float halfWidth = thirdRecord->turnTo.x * 0.5f;
                if (x2_Check_Angle(actor->rotation.y, centerAngle - halfWidth, centerAngle + halfWidth) != 0) {
                    x2_uwamonoSendEvent(2, x2_uwamonoRecords[actor->moved].id, x2_uwamonoRecords[otherIndex].id);
                }
            }
        }
    }
}

void x2_uwamonoSearchTouchHitShape7(int index, int other, int third) {
    struct XenoActor *actor;

    actor = x2_uwamonoRecords[index].body.actor;
    if (x2_Check_InsideID(index, other, third) != 0) {
        x2_uwamonoSendEvent(2, x2_uwamonoRecords[actor->moved].id, x2_uwamonoRecords[other].id);
    }
}

void x2_uwamonoSearchTouchHitShape11(int index, int other, int third) {
    struct XenoActor *actor;

    actor = x2_uwamonoRecords[index].body.actor;
    if (x2_Check_InsideID(index, other, third) != 0) {
        x2_uwamonoSendEvent(2, x2_uwamonoRecords[actor->moved].id, x2_uwamonoRecords[other].id);
    }
}

void x2_uwamonoSearchPlainHitShape9(int index, int other, int third) {
    struct XenoActor *actor;

    actor = x2_uwamonoRecords[index].body.actor;
    if (x2_Check_InsideID(index, other, third) != 0) {
        x2_uwamonoSendEvent(2, x2_uwamonoRecords[actor->moved].id, x2_uwamonoRecords[other].id);
    }
}

void x2_Check_Locater(int index) {
    struct XenoActor *actor;
    struct UwamonoRecord *records;
    float centerY;
    float halfHeight;
    int candidate;
    int linkedIndex;

    actor = x2_uwamonoRecords[index].body.actor;
    linkedIndex = -1;
    if (x2_gameWork.loadStage != 0) {
        return;
    }
    if ((x2_gameWork.control & CONTROL_MAP_LOADED) != 0) {
        if (x2_gameWork.entryKey != -1) {
            return;
        }
    }
    for (candidate = 0; candidate < UWAMONO_RECORD_COUNT; candidate++) {
        if (x2_uwamonoRecords[candidate].kind != 7) {
            continue;
        }
        if (x2_uwamonoRecords[candidate].searchShape == 0) {
            continue;
        }
        if (x2_uwamonoRecords[candidate].searchShape == 10) {
            continue;
        }
        halfHeight = x2_uwamonoRecords[candidate].extent.y * 0.5f;
        centerY = x2_uwamonoRecords[candidate].position.y;
        if (actor->position.y < centerY - halfHeight) {
            continue;
        }
        if (centerY + halfHeight < actor->position.y) {
            continue;
        }
        linkedIndex = x2_uwamonoRecords[candidate].partnerLink;
        if (x2_Check_InsideID(index, candidate, linkedIndex) == 1) {
            break;
        }
    }
    if (candidate == UWAMONO_RECORD_COUNT || candidate == -1 || linkedIndex == -1) {
        *(int *)actor->unmodeled_790 = -1;
        return;
    }
    x2_locaterHitFlag = 0;
    records = x2_uwamonoRecords;
    switch (records[candidate].searchShape) {
    case 1:
        if (*(int *)actor->unmodeled_790 != candidate) {
            x2_uwamonoSearchArcHit(index, candidate, linkedIndex);
        }
        break;
    case 2: x2_uwamonoSearchFacingHit(index, candidate, linkedIndex); break;
    case 3:
        if (*(int *)actor->unmodeled_790 != candidate) {
            x2_uwamonoSearchTouchHitShape3(index, candidate, linkedIndex);
        }
        break;
    case 4: x2_uwamonoSearchFacingHitShape4(index, candidate, linkedIndex); break;
    case 5: x2_EventCheck_Square_Button_Center(index, candidate, linkedIndex); break;
    case 6: x2_uwamonoSearchPlainHit(index, candidate, linkedIndex); break;
    case 7:
        if (*(int *)actor->unmodeled_790 != candidate) {
            x2_uwamonoSearchTouchHitShape7(index, candidate, linkedIndex);
        }
        break;
    case 11:
        if (*(int *)actor->unmodeled_790 != candidate) {
            x2_uwamonoSearchTouchHitShape11(index, candidate, linkedIndex);
        }
        break;
    case 8: x2_uwamonoSearchCircleFacing(index, candidate, linkedIndex); break;
    case 9: x2_uwamonoSearchPlainHitShape9(index, candidate, linkedIndex); break;
    case 10: break;
    }
    *(int *)actor->unmodeled_790 = candidate;
    /* JP: ロケータ = %3d,%3d
     * EN: Locator = %3d,%3d */
    x2_xglFontDebugPrintf(8, 128, "\xa5\xed\xa5\xb1\xa1\xbc\xa5\xbf = %3d,%3d", candidate, linkedIndex);
}

short x2_locaterWork = 0;
unsigned char x2_locaterHitFlag = 0;
int x2_padDebugSector = 0;

int x2_padDebugCount = 0;

FootStepTable x2_footStepTable = {
    {{0x18004, {-1, -1, -1, -1}, {-1, -1, -1, -1}}, {0x18008, {14, 28, -1, -1}, {4, 14, -1, -1}},
     {0x1800A, {-1, -1, -1, -1}, {-1, -1, -1, -1}}, {0x1800B, {5, 28, -1, -1}, {3, 15, -1, -1}},
     {0x1800C, {0, 3, 9, 13}, {1, 4, 7, 10}},       {0x1802B, {22, 44, -1, -1}, {22, 44, -1, -1}},
     {0x1803C, {5, 28, -1, -1}, {3, 15, -1, -1}},   {0x18031, {14, 28, -1, -1}, {4, 14, -1, -1}},
     {0x18052, {-1, -1, -1, -1}, {0, 10, -1, -1}},  {0x18003, {7, 31, -1, -1}, {2, 14, -1, -1}},
     {0x18009, {22, 44, -1, -1}, {22, 44, -1, -1}}, {0x1801E, {10, 30, -1, -1}, {11, 23, -1, -1}},
     {0x18028, {22, 44, -1, -1}, {22, 44, -1, -1}}, {0x1802C, {22, 44, -1, -1}, {22, 44, -1, -1}},
     {0x18032, {8, 31, -1, -1}, {15, 31, -1, -1}},  {0x18034, {8, 31, -1, -1}, {15, 31, -1, -1}},
     {0x18036, {-1, -1, -1, -1}, {-1, -1, -1, -1}}, {0x18017, {15, 41, -1, -1}, {9, 21, -1, -1}},
     {0x18019, {17, 42, -1, -1}, {10, 28, -1, -1}}, {0x18001, {3, 22, -1, -1}, {4, 16, -1, -1}},
     {0x18006, {6, 24, -1, -1}, {3, 14, -1, -1}},   {0x1802E, {15, 30, -1, -1}, {2, 12, -1, -1}},
     {0x18037, {19, 37, -1, -1}, {6, 17, -1, -1}},  {0x18025, {18, 35, -1, -1}, {10, 19, -1, -1}},
     {0x1802F, {18, 35, -1, -1}, {10, 19, -1, -1}}, {0x18011, {20, 39, -1, -1}, {12, 23, -1, -1}},
     {0x18039, {-1, -1, -1, -1}, {-1, -1, -1, -1}}, {0x1803B, {-1, -1, -1, -1}, {-1, -1, -1, -1}},
     {0x1803E, {8, 18, 24, 35}, {4, 6, 13, 15}},    {0x18040, {18, 35, -1, -1}, {2, 14, -1, -1}},
     {0x18042, {-1, -1, -1, -1}, {-1, -1, -1, -1}}, {0x18043, {-1, -1, -1, -1}, {-1, -1, -1, -1}},
     {0x18044, {-1, -1, -1, -1}, {-1, -1, -1, -1}}, {0x18046, {19, 41, -1, -1}, {3, 15, -1, -1}},
     {0x18047, {14, 27, -1, -1}, {5, 16, -1, -1}},  {0x1804A, {-1, -1, -1, -1}, {-1, -1, -1, -1}},
     {0x1804B, {18, 35, -1, -1}, {-1, -1, -1, -1}}, {0x1803D, {-1, -1, -1, -1}, {-1, -1, -1, -1}},
     {0x18045, {-1, -1, -1, -1}, {-1, -1, -1, -1}}, {0x18048, {-1, -1, -1, -1}, {-1, -1, -1, -1}},
     {0x1804D, {-1, -1, -1, -1}, {-1, -1, -1, -1}}, {0x1804E, {-1, -1, -1, -1}, {-1, -1, -1, -1}},
     {0x1803A, {-1, -1, -1, -1}, {-1, -1, -1, -1}}, {0x18024, {-1, -1, -1, -1}, {-1, -1, -1, -1}}},
    {0x10026U, 0x1U,       0x10U,    0x8000000U, 0x10026U, 0x1U,       0x20U,    0x8000000U, 0x10026U, 0x2U,
     0x10U,    0x8000000U, 0x10026U, 0x2U,       0x20U,    0x8000000U, 0x10023U, 0x1U,       0x10U,    0x8000000U,
     0x10023U, 0x1U,       0x20U,    0x8000000U, 0x10023U, 0x2U,       0x10U,    0x8000000U, 0x10023U, 0x2U}};

FloatWord x2_footStepEffectLevelTable[20] = {{0x00000020u}, {0x01000000u}, {0x00000000u}, {0x00000000u}, {0x00000000u},
                                          {0x00000000u}, {0x00000000u}, {0x00000000u}, {0x00000000u}, {0x00000000u},
                                          {0x3F000000u}, {0xC47A0000u}, {0xC08CCCCDu}, {0xC15CCCCDu}, {0xC0266666u},
                                          {0xBF000000u}, {0x3E99999Au}, {0x3727C5ACu}, {0xC0B66666u}, {0xC47A0000u}};

/* Script id of each event kind (uwamonoSendEvent); -1 sends nothing. Kind 8 (uwamono_record.c) is read one entry past
 * these eight in the original. */
int x2_uwamonoEventIds[8] = {0};

/* Two endpoints of the sector at angle +/- half its width, both one unit out from source. */
typedef struct UwamonoSector {
    unsigned char unmodeled_0000[0xA0];
    float angle; /* +0xA0 */
    unsigned char unmodeled_00A4[0xC];
    float width; /* +0xB0 */
} UwamonoSector;

void x2_uwamonoGetSectorEnds(Vector4 *source, UwamonoSector *sector) {
    Vector4 leftEnd;
    Vector4 rightEnd;

    x2_Get_Point_By_AngleLength(source, &leftEnd, sector->angle - sector->width * 0.5f, 1.0f);
    x2_Get_Point_By_AngleLength(source, &rightEnd, sector->angle + sector->width * 0.5f, 1.0f);
    x2_uwamonoDrawLine(source, &leftEnd, 2);
    x2_uwamonoDrawLine(source, &rightEnd, 3);
}

/* JP: 距離差 = %8f, %8f
 * EN: Distance difference = %8f, %8f */
const char x2_insideDistanceDebugFormat[32] = "\265\367\316\245\272\271 = %8f, %8f";

int x2_Check_InsideID(int moverIndex, int sectorIndex, int otherIndex) {
    UwamonoRecord *mover = &x2_uwamonoRecords[moverIndex];
    UwamonoRecord *sector = &x2_uwamonoRecords[sectorIndex];
    UwamonoRecord *other = &x2_uwamonoRecords[otherIndex];
    Vector4 moverAhead;
    Vector4 rangeMin;
    Vector4 rangeMax;
    double moverDistance;
    AlignedVector4 segmentStart;
    AlignedVector4 segmentEnd;
    float distance;
    float flatHeight;
    DoublewordVector4 sectorEnd;
    union {
        int limitWords[4];
        float limitFloats[4];
    } limitBlock;
    AlignedVector4 moverPosition;
    Vector4 *previousPosition;
    struct XenoActor *moverActor;

    moverActor = x2_uwamonoRecords[moverIndex].body.actor;
    moverPosition = moverActor->position;
    limitBlock.limitWords[0] = 0xFF;
    limitBlock.limitWords[1] = 0x7F;
    limitBlock.limitWords[2] = 0;
    limitBlock.limitWords[3] = 0x7F;
    segmentStart.x = sector->position.x;
    segmentStart.y = sector->position.y;
    segmentStart.z = sector->position.z;
    segmentStart.w = 1.0f;
    segmentEnd.x = other->position.x;
    segmentEnd.y = other->position.y;
    segmentEnd.z = other->position.z;
    segmentEnd.w = 1.0f;

    switch (sector->searchShape - 1) {
    case 0:
        previousPosition = &moverActor->previous.vector;
        x2_uwamonoDrawLine(&segmentStart, &segmentEnd, 3);
        x2_Get_MiddlePoint(&segmentStart, &segmentEnd, 1, 2, &sectorEnd.vector);
        x2_uwamonoGetSectorEnds(&sectorEnd.vector, (UwamonoSector *)sector);
        if (x2_Check_CrossingOver(&sector->position, &other->position, previousPosition, &moverPosition)) {
            return 1;
        }
        if (x2_uwamonoQuadEdgesVisible(&moverPosition, &sector->previous, &sector->position, &other->position,
                                    &other->previous)) {
            return 1;
        }
        if (x2_uwamonoQuadEdgesVisible(previousPosition, &sector->previous, &sector->position, &other->position,
                                    &other->previous)) {
            return 1;
        }
        if (x2_uwamonoQuadEdgesVisible(&moverPosition, &other->previous, &other->position, &sector->position,
                                    &sector->previous)) {
            return 1;
        }
        return x2_uwamonoQuadEdgesVisible(previousPosition, &other->previous, &other->position, &sector->position,
                                       &sector->previous) != 0;
    case 1:
        x2_Get_Point_By_AngleLength(&moverPosition, &moverAhead, moverActor->rotation.y, mover->form);
        x2_uwamonoDrawLine(&segmentStart, &segmentEnd, 3);
        x2_Get_MiddlePoint(&segmentStart, &segmentEnd, 1, 2, &sectorEnd.vector);
        x2_uwamonoGetSectorEnds(&sectorEnd.vector, (UwamonoSector *)sector);
        return x2_Check_CrossingOver(&sector->position, &other->position, &moverAhead, &moverPosition);
    case 2:
    case 3:
    case 4:
    case 5:
        distance = x2_Get_Distance(&sector->position, &other->position);
        segmentEnd.y = 0.0f;
        flatHeight = segmentEnd.y;
        segmentEnd.x = 0.1f;
        x2_DispPillar(&segmentStart, 0.1f, flatHeight, 1);
        segmentEnd.x = distance;
        segmentEnd.y = flatHeight;
        x2_DispPillar(&segmentStart, distance, flatHeight, 1);
        sectorEnd.words[0] = *(u64 *)&segmentStart;
        sectorEnd.words[1] = *(u64 *)&segmentStart.z;
        moverDistance = x2_Get_Distance(&sector->position, &moverPosition);
        x2_xglFontDebugPrintf(8, 0x6C, x2_insideDistanceDebugFormat, (double)distance, moverDistance);
        x2_uwamonoGetSectorEnds(&sectorEnd.vector, (UwamonoSector *)sector);
        if (distance < x2_Get_Distance(&sector->position, &moverPosition)) {
            return 0;
        }
        return 1;
    case 6:
    case 7:
    case 8:
        distance = x2_Get_Distance(&sector->position, &other->position);
        sectorEnd.words[0] = *(u64 *)&segmentStart;
        sectorEnd.words[1] = *(u64 *)&segmentStart.z;
        segmentEnd.x = segmentStart.x + distance;
        segmentEnd.z = segmentStart.z + distance;
        segmentStart.x -= distance;
        segmentStart.z -= distance;
        x2_uwamonoDrawSegmentBox(&segmentStart, &segmentEnd, limitBlock.limitWords);
        rangeMin.z = sector->position.z - distance;
        rangeMax.z = sector->position.z + distance;
        rangeMin.x = sector->position.x - distance;
        rangeMax.x = sector->position.x + distance;
        x2_uwamonoGetSectorEnds(&sectorEnd.vector, (UwamonoSector *)sector);
        break;
    case 10: {
        float sideSpan;
        distance = x2_Get_Distance(&sector->position, &other->position);
        sideSpan = 0.3f;
        sectorEnd.words[0] = *(u64 *)&segmentStart;
        sectorEnd.words[1] = *(u64 *)&segmentStart.z;
        segmentEnd.x = segmentStart.x + sideSpan;
        segmentEnd.z = segmentStart.z;
        segmentStart.x -= sideSpan;
        segmentStart.z -= distance;
        x2_uwamonoDrawSegmentBox(&segmentStart, &segmentEnd, limitBlock.limitWords);
        rangeMin.x = sector->position.x - sideSpan;
        rangeMax.x = sector->position.x + sideSpan;
        rangeMin.z = sector->position.z - distance;
        rangeMax.z = sector->position.z;
        x2_uwamonoGetSectorEnds(&sectorEnd.vector, (UwamonoSector *)sector);
        break;
    }
    default: return 0;
    }

    if (moverPosition.x < rangeMin.x || rangeMax.x < moverPosition.x || moverPosition.z < rangeMin.z ||
        rangeMax.z < moverPosition.z) {
        return 0;
    }
    return 1;
}
