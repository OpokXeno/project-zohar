#include "common.h"
#include "shared.h"
#include "main/sound_driver.h"
#include "main/soundCue.h"

typedef int s32;

void *x3_soundCueCommand();

s32 x3_vmArgGet(s32 vm, s32 argIndex);

s32 x3_vmArgGetOrDefault(s32 vm, s32 argIndex, s32 fallbackValue);

s32 x3_vmArgTagIsZero(s32 vm, s32 argIndex);

s32 x3_soundChannelLookup(s32 voice);

/* Track record (kind 2, SOUND_CUE_TRACK in tu100.c) handed out by soundCueCommand. */
typedef struct SoundTrackRecord {
    /* 0x00 */ u8 unmodeled_00[0xC];
    /* 0x0C */ u8 soundNumber;
} SoundTrackRecord;

/* Script native se: starts sound arg 1 at volume arg 2 (default 0x7F) and pan arg 3 (offset 0x40, clamped to 0..0x7F).
 * With track arg 4 it reuses the live channel of a number below 256 and records the number in a track record.
 * Returns the voice handle. */
s32 x3_sbNativeSe(s32 vm) {
    s32 soundNumber;
    s32 volume;
    s32 pan = 0xFFFF;
    s32 track;
    s32 soundHandle;
    SoundTrackRecord *soundRecord;

    soundNumber = x3_vmArgGet(vm, 1);
    volume = x3_vmArgGetOrDefault(vm, 2, 0x7F);
    if (x3_vmArgTagIsZero(vm, 3) == 0) {
        pan = x3_vmArgGet(vm, 3) + 0x40;
        if (pan < 0) {
            pan = 0;
        }
        if (pan >= 0x80) {
            pan = 0x7F;
        }
    }
    track = x3_vmArgGetOrDefault(vm, 4, 0);
    if (track != 0 && soundNumber < 256) {
        soundHandle = x3_soundChannelLookup(soundNumber);
        if (soundHandle == 0) {
            soundHandle = x3_soundCueStart(soundNumber, volume, pan);
        }
    } else {
        soundHandle = x3_soundCueStart(soundNumber, volume, pan);
    }
    if (track != 0) {
        soundRecord = x3_soundCueCommand(2, soundHandle);
        soundRecord->soundNumber = soundNumber;
    }
    return soundHandle;
}

/* Script native seStop: stops sound arg 1 (soundCueCommand op 1, release). */
void x3_sbNativeSeStop(s32 vm) {
    s32 soundParam;
    soundParam = x3_vmArgGet(vm, 1);
    x3_soundCueCommand(1, soundParam);
}

/* Volume fade record (kind 3, SOUND_CUE_VOLUME_FADE in tu100.c) handed out by soundCueCommand. */
typedef struct SoundVolumeFadeRecord {
    /* 0x00 */ u8 unmodeled_00[0xC];
    /* 0x0C */ s16 startVolume;
    /* 0x0E */ s16 endVolume;
    /* 0x10 */ s16 fadeTick;
    /* 0x12 */ s16 durationTicks;
    /* 0x14 */ signed char stopWhenDone;
} SoundVolumeFadeRecord;

/* Script native seFade: starts a volume fade record (kind 3) for sound arg 1: start volume from the volume table,
 * end volume arg 2, duration arg 3 + 1 ticks, delay arg 4 (stored negated) and stop flag arg 5. */
s32 x3_sbNativeSeFade(s32 vm) {
    s32 soundNumber;
    s32 endVolume;
    s32 durationArg;
    s32 delayArg;
    s32 stopWhenDone;
    s32 negatedDelayArg;
    s32 startVolume;
    s32 durationTicks;
    SoundVolumeFadeRecord *soundRecord;

    soundNumber = x3_vmArgGet(vm, 1);
    endVolume = x3_vmArgGet(vm, 2);
    durationArg = x3_vmArgGet(vm, 3);
    delayArg = x3_vmArgGetOrDefault(vm, 4, 0);
    stopWhenDone = x3_vmArgGetOrDefault(vm, 5, 0);
    soundRecord = x3_soundCueCommand(3, soundNumber);
    startVolume = gSoundChannelVolumeBytes[(soundNumber & 0xff) * 4];
    negatedDelayArg = -delayArg;
    durationTicks = durationArg + 1;
    soundRecord->durationTicks = durationTicks;
    soundRecord->endVolume = endVolume;
    soundRecord->stopWhenDone = stopWhenDone;
    soundRecord->fadeTick = negatedDelayArg;
    soundRecord->startVolume = startVolume;
    return soundNumber;
}

/* Pan fade record (kind 4, SOUND_CUE_PAN_FADE in tu100.c) handed out by soundCueCommand. */
typedef struct SoundPanFadeRecord {
    /* 0x00 */ u8 unmodeled_00[0xC];
    /* 0x0C */ s16 startVolume;
    /* 0x0E */ s16 endVolume;
    /* 0x10 */ s16 fadeTick;
    /* 0x12 */ s16 durationTicks;
} SoundPanFadeRecord;

extern u8 gSoundChannelPanBytes[];

/* Script native sePan: starts a pan fade record (kind 4) for sound arg 1: start value from gSoundChannelPanBytes,
 * end value arg 2, duration arg 3 + 1 ticks and delay arg 4 (stored negated). */
s32 x3_sbNativeSePan(s32 vm) {
    s32 soundNumber;
    s32 endVolume;
    s32 durationArg;
    s32 delayArg;
    s32 negatedDelayArg;
    s32 startVolume;
    SoundPanFadeRecord *soundRecord;

    soundNumber = x3_vmArgGet(vm, 1);
    endVolume = x3_vmArgGet(vm, 2);
    durationArg = x3_vmArgGet(vm, 3);
    delayArg = x3_vmArgGetOrDefault(vm, 4, 0);
    soundRecord = x3_soundCueCommand(4, soundNumber);
    startVolume = gSoundChannelPanBytes[(soundNumber & 0xff) * 4];
    negatedDelayArg = -delayArg;
    soundRecord->durationTicks = durationArg + 1;
    soundRecord->endVolume = endVolume;
    soundRecord->fadeTick = negatedDelayArg;
    soundRecord->startVolume = startVolume;
    return soundNumber;
}

typedef signed char s8;

typedef unsigned short u16;

typedef float f32;

typedef unsigned char u8;

f32 x3_vmArgFloatGet();

s32 x3_vmArgGetOrDefault();

s32 x3_vmArgGet();

/* Record of kind 5 built by soundPointSourceCreate. */
typedef struct SoundOriginRecord {
    u8 unk_00;
    s8 soundNumber; /* 0x01 */
    u8 unk_02[2];
    u16 resultId; /* 0x04 */
    u8 unk_06[6];
    s8 voiceLevel;    /* 0x0C */
    s8 paramB;        /* 0x0D */
    s8 directionMode; /* 0x0E */
    s8 enabled;       /* 0x0F */
    f32 originX;      /* 0x10 */
    f32 originY;      /* 0x14 */
    f32 originZ;      /* 0x18 */
    f32 radius;       /* 0x1C */
    f32 extraScale;   /* 0x20, 256.0f / radius */
} SoundOriginRecord;

/* Script native sePos: creates an origin record (kind 5) for sound arg 1 at the position of args 2..4, radius arg 5
 * with its 256 / radius scale. It starts a voice when arg 9 is set; returns that voice, else the stored id. */
s32 x3_soundPointSourceCreate(s32 vm) {
    SoundOriginRecord *originRecord;
    s32 soundNumber;
    s32 enabled;
    s32 resultId;

    soundNumber = x3_vmArgGet(vm, 1);
    enabled = x3_vmArgGetOrDefault(vm, 9, 0);
    if (enabled != 0) {
        resultId = x3_soundCueStart(soundNumber, 0, 0x40);
    } else {
        resultId = 0;
    }
    originRecord = x3_soundCueCommand(5, resultId);
    originRecord->soundNumber = soundNumber;
    originRecord->originX = x3_vmArgFloatGet(vm, 2);
    originRecord->originY = x3_vmArgFloatGet(vm, 3);
    originRecord->originZ = x3_vmArgFloatGet(vm, 4);
    originRecord->radius = x3_vmArgFloatGet(vm, 5);
    originRecord->voiceLevel = x3_vmArgGetOrDefault(vm, 6, 0x7F);
    originRecord->paramB = x3_vmArgGetOrDefault(vm, 7, 0);
    originRecord->directionMode = x3_vmArgGetOrDefault(vm, 8, 0);
    originRecord->enabled = enabled;
    originRecord->extraScale = 256.0f / originRecord->radius;
    if (resultId == 0) {
        resultId = originRecord->resultId;
    }
    return resultId;
}

s32 x3_xglVectorLength();

struct DirectionVector {
    /* 0x0 */ f32 x;
    /* 0x4 */ f32 y;
    /* 0x8 */ f32 z;
};

/* Record of kind 6 built by soundLineSourceCreate. */
typedef struct SoundDirectionRecord {
    u8 unk_00;
    s8 soundNumber; /* 0x01 */
    u8 unk_02[2];
    u16 resultId; /* 0x04 */
    u8 unk_06[6];
    s8 voiceLevel;    /* 0x0C */
    s8 paramB;        /* 0x0D */
    s8 directionMode; /* 0x0E */
    s8 enabled;       /* 0x0F */
    f32 originX;      /* 0x10 */
    f32 originY;      /* 0x14 */
    f32 originZ;      /* 0x18 */
    f32 radius;       /* 0x1C */
    f32 dirX;         /* 0x20, normalized */
    f32 dirY;         /* 0x24 */
    f32 dirZ;         /* 0x28 */
    f32 length;       /* 0x2C */
} SoundDirectionRecord;

/* Zone record (kind 7, the zone view of SOUND_CUE_AREA_AMBIENT in tu100.c) built by soundAreaAmbientCreate. */
typedef struct SoundZoneRecord {
    u8 unk_00[0xC];
    s8 soundNumber; /* 0x0C */
    s8 areaId;      /* 0x0D */
    s8 voiceLevel;  /* 0x0E */
    s8 voicePan;    /* 0x0F */
    s8 zoneFlags;   /* 0x10 */
    s8 isActive;    /* 0x11 */
} SoundZoneRecord;

/* Script native seLine: creates a line record (kind 6) for sound arg 1 from the origin (args 2..4) to the end point
 * (args 5, 6 and z from arg 7), with the normalized direction, length, radius arg 8, level arg 9, pan arg 0xA and
 * mode arg 0xC. It starts a voice when arg 0xB is set; returns that voice, else the stored id. */
s32 x3_soundLineSourceCreate(s32 vm) {
    struct DirectionVector direction;
    f32 length;
    f32 deltaZ;
    f32 normX;
    f32 normY;
    f32 normZ;
    f32 lengthStored;
    f32 radius;
    f32 originX;
    f32 originY;
    f32 originZ;
    f32 endX;
    f32 endY;
    s32 soundNumber;
    s32 enabled;
    s32 directionMode;
    s32 resultId;
    SoundDirectionRecord *directionRecord;

    soundNumber = x3_vmArgGet(vm, 1);
    enabled = x3_vmArgGetOrDefault(vm, 0xB, 0);
    if (enabled != 0) {
        resultId = x3_soundCueStart(soundNumber, 0, 0x40);
    } else {
        resultId = 0;
    }
    directionRecord = x3_soundCueCommand(6, resultId);
    directionRecord->soundNumber = soundNumber;
    originX = x3_vmArgFloatGet(vm, 2);
    originY = x3_vmArgFloatGet(vm, 3);
    originZ = x3_vmArgFloatGet(vm, 4);
    endX = x3_vmArgFloatGet(vm, 5);
    endY = x3_vmArgFloatGet(vm, 6);
    deltaZ = x3_vmArgFloatGet(vm, 7) - originZ;
    direction.x = endX - originX;
    direction.z = deltaZ;
    direction.y = endY - originY;
    x3_xglVectorLength(&length, &direction.x);
    directionRecord->originX = originX;
    directionRecord->originY = originY;
    directionRecord->originZ = originZ;
    normX = direction.x / length;
    directionRecord->dirX = normX;
    normY = direction.y / length;
    directionRecord->dirY = normY;
    normZ = direction.z / length;
    directionRecord->dirZ = normZ;
    lengthStored = length;
    directionRecord->length = lengthStored;
    radius = x3_vmArgFloatGet(vm, 8);
    directionRecord->radius = radius;
    directionRecord->voiceLevel = x3_vmArgGetOrDefault(vm, 9, 0x7F);
    directionRecord->paramB = x3_vmArgGetOrDefault(vm, 0xA, 0);
    directionMode = x3_vmArgGetOrDefault(vm, 0xC, 0);
    directionRecord->enabled = enabled;
    directionRecord->directionMode = directionMode;
    if (resultId == 0) {
        resultId = directionRecord->resultId;
    }
    return resultId;
}

/* Script native seID: creates a zone record (kind 7) for sound arg 1 with area arg 2 and zone flags arg 5 (default 3),
 * level arg 3 (default 0x7F) and pan arg 4 (offset 0x40, clamped), and marks it active. */
void x3_soundAreaAmbientCreate(s32 vm) {
    s32 soundNumber;
    s32 areaId;
    s32 voiceLevel;
    s32 voicePan;
    s32 zoneFlags;
    SoundZoneRecord *soundParamRecord;

    voicePan = 0xFFFF;
    soundNumber = x3_vmArgGet(vm, 1);
    areaId = x3_vmArgGet(vm, 2);
    voiceLevel = x3_vmArgGetOrDefault(vm, 3, 0x7F);
    if (x3_vmArgTagIsZero(vm, 4) == 0) {
        voicePan = x3_vmArgGet(vm, 4) + 0x40;
        if (voicePan < 0) {
            voicePan = 0;
        }
        if (voicePan >= 0x80) {
            voicePan = 0x7F;
        }
    }
    zoneFlags = x3_vmArgGetOrDefault(vm, 5, 3);
    soundParamRecord = x3_soundCueCommand(7, 0);
    soundParamRecord->soundNumber = soundNumber;
    soundParamRecord->areaId = areaId;
    soundParamRecord->voiceLevel = voiceLevel;
    soundParamRecord->voicePan = voicePan;
    soundParamRecord->zoneFlags = zoneFlags;
    soundParamRecord->isActive = 1;
}


s32 x3_vmStringGet(s32 vm, s32 key);

/* One 64-byte ADX track path (mev/NAME) of the sound slot table at gSoundSlotTrackPaths (one per slot index). */
typedef struct SoundSlotPath {
    unsigned char unmodeled_00[0x40];
} SoundSlotPath;

extern SoundSlotPath x3_gSoundSlotTrackPaths[];

/* Script native adxLoad: builds the track path mev/NAME of the sound slot (arg 2, default 1) from the keyed
 * entry arg 1, pauses that slot, sets its volume to -1 and starts that ADX track. */
void x3_soundSlotLoadTrack(s32 vm) {
    s32 trackName;
    s32 soundSlot;
    SoundSlotPath *trackPath;
    s32 trackKey;

    trackKey = x3_vmArgGet(vm, 1);
    trackName = x3_vmStringGet(vm, trackKey);
    soundSlot = x3_vmArgGetOrDefault(vm, 2, 1);
    trackPath = &x3_gSoundSlotTrackPaths[soundSlot];
    sprintf(trackPath, "mev/%s", trackName);
    x3_soundSlotSetPause(soundSlot, 1);
    x3_soundSlotSetVolume(soundSlot, -1, 0);
    x3_soundSlotStartNumbered(soundSlot, (const char *)trackPath);
}

void x3_soundSlotClearLoopFlag(s32 soundSlotNumber);

void *x3_soundCueCommand(s32 op, s32 value);

/* The record soundCueCommand hands out for op 8: its word at 0x0C takes the track path of the slot. */
typedef struct SoundSlotRecord {
    /* 0x00 */ unsigned char unmodeled_00[0xC];
    /* 0x0C */ SoundSlotPath *trackPath;
} SoundSlotRecord;

/* Script native adxPlay: unpauses sound slot arg 1; mode 2 also attaches the slot track path, modes 1 and 2 clear its
 * loop flag. */
s32 x3_soundSlotPlayTrack(s32 vm) {
    s32 soundSlot;
    s32 loopMode;
    SoundSlotRecord *soundSlotRecord;

    soundSlot = x3_vmArgGetOrDefault(vm, 1, 1);
    loopMode = x3_vmArgGetOrDefault(vm, 2, 0);
    x3_soundSlotSetPause(soundSlot, 0);
    switch (loopMode) {
    case 2:
        soundSlotRecord = x3_soundCueCommand(8, soundSlot);
        soundSlotRecord->trackPath = &x3_gSoundSlotTrackPaths[soundSlot];
    case 1: x3_soundSlotClearLoopFlag(soundSlot); break;
    case 0:
    default: break;
    }
    return 1;
}

/* Script native adxFade: volume level (arg 1) and ramp step (arg 2) for the sound slot in arg 3 (default 1). */
void x3_sbNativeAdxFade(s32 vm) {
    s32 volumeLevel;
    s32 soundSlot;
    s32 rampStep;

    soundSlot = x3_vmArgGetOrDefault(vm, 3, 1);
    volumeLevel = x3_vmArgGet(vm, 1);
    rampStep = x3_vmArgGet(vm, 2);
    x3_soundSlotSetVolume(soundSlot, volumeLevel, rampStep);
}

/* The view of the listener (ops 9 and 0xA) and reverb preset (op 0xB) commands of soundCueCommand. */
typedef struct SoundRecord {
    /* 0x00 */ unsigned char unmodeled_00[0xC];
    /* 0x0C */ s32 id;
    /* 0x10 */ f32 position[3];
    /* 0x1C */ f32 scale;
} SoundRecord;

f32 x3_vmArgFloatGetOrDefault(s32, s32, f32);

/* Script native panMode: sets the listener mode (arg 1: 0 follows the leader; soundCueCommand op 9). */
void x3_soundListenerModeSet(s32 vm) {
    s32 recordId;

    recordId = x3_vmArgGet(vm, 1);
    x3_soundCueCommand(9, recordId);
}

/* Script native panPos: places the listener: target id arg 1 (default -3, a fixed position), audible radius arg 2
 * (default 10.0) and position from args 3..5 (default 0), then commits it with op 0xA. */
void x3_soundListenerPlace(s32 vm) {
    f32 scale;
    f32 positionX;
    f32 positionY;
    f32 positionZ;
    s32 id;
    SoundRecord *soundRecord;

    soundRecord = x3_soundCueCommand(9, -1);
    id = x3_vmArgGetOrDefault(vm, 1, -3);
    soundRecord->id = id;
    scale = x3_vmArgFloatGetOrDefault(vm, 2, 10.0f);
    soundRecord->scale = scale;
    positionX = x3_vmArgFloatGetOrDefault(vm, 3, 0.0f);
    soundRecord->position[0] = positionX;
    positionY = x3_vmArgFloatGetOrDefault(vm, 4, 0.0f);
    soundRecord->position[1] = positionY;
    positionZ = x3_vmArgFloatGetOrDefault(vm, 5, 0.0f);
    soundRecord->position[2] = positionZ;
    x3_soundCueCommand(0xA, 0);
}

/* Script native fx: selects the reverb preset arg 1 (soundCueCommand op 0xB). */
void x3_soundReverbPresetSelect(s32 vm) {
    s32 recordId;

    recordId = x3_vmArgGet(vm, 1);
    x3_soundCueCommand(0xB, recordId);
}

s32 x3_mapSoundAreaProbe(Vector4 *position, f32 *outDistance);

void x3_scQueueDefaultRequest(void);

void *x3_RgDispModelFindByKey(s32 mode);

/* The slot object RgDispModelFindByKey hands out: the probe reads the position at 0x40 of it. */
typedef struct MapProbeObject {
    /* 0x00 */ unsigned char unmodeled_00[0x40];
    /* 0x40 */ Vector4 position;
} MapProbeObject;

/* Script native roboFoot: probes the map under the player slot and queues a request chosen by arg 1 (0 default, 1/2
 * with hit). */
s32 x3_sbNativeMapProbeRequest(s32 vm) {
    s32 probeMode;
    MapProbeObject *playerSlot;
    s32 hit;
    f32 distance;

    probeMode = x3_vmArgGet(vm, 1);
    playerSlot = x3_RgDispModelFindByKey(0);
    if (playerSlot == 0) {
        return 0;
    }
    hit = x3_mapSoundAreaProbe(&playerSlot->position, &distance);
    switch (probeMode) {
    case 0: x3_scQueueDefaultRequest(); break;
    case 1: x3_footstepCommand(0, 0, hit, 0); break;
    case 2: x3_footstepCommand(0, 1, hit, 0); break;
    default: return 0;
    }
    return 1;
}

s32 x3_scriptBgmSet(s32 vm);
s32 x3_scriptBgmChange(s32 vm);
s32 x3_soundPointSourceCreate(s32 vm);
s32 x3_soundLineSourceCreate(s32 vm);
void x3_soundAreaAmbientCreate(s32 vm);
void x3_soundSlotLoadTrack(s32 vm);
s32 x3_soundSlotPlayTrack(s32 vm);
void x3_sbNativeAdxFade(s32 vm);
void x3_soundListenerModeSet(s32 vm);
void x3_soundListenerPlace(s32 vm);
void x3_soundReverbPresetSelect(s32 vm);
s32 x3_sbNativeMapProbeRequest(s32 vm);

/* One record of the sound native table: the script name, the native and its argument count. */
typedef struct SoundNativeRecord {
    const char *name;
    int (*func)();
    s32 argumentCount;
} SoundNativeRecord;

SoundNativeRecord x3_gSbSoundNativeTable[17] = {
    {"setBGM", x3_scriptBgmSet, 1},
    {"changeBGM", x3_scriptBgmChange, 1},
    {"se", x3_sbNativeSe, 1},
    {"seStop", x3_sbNativeSeStop, 1},
    {"seFade", x3_sbNativeSeFade, 3},
    {"sePan", x3_sbNativeSePan, 3},
    {"sePos", x3_soundPointSourceCreate, 5},
    {"seLine", x3_soundLineSourceCreate, 8},
    {"seID", x3_soundAreaAmbientCreate, 2},
    {"adxLoad", x3_soundSlotLoadTrack, 1},
    {"adxPlay", x3_soundSlotPlayTrack, 0},
    {"adxFade", x3_sbNativeAdxFade, 2},
    {"panMode", x3_soundListenerModeSet, 1},
    {"panPos", x3_soundListenerPlace, 1},
    {"fx", x3_soundReverbPresetSelect, 1},
    {"roboFoot", x3_sbNativeMapProbeRequest, 1},
    {0, 0, 0},
};

SoundSlotPath x3_gSoundSlotTrackPaths[4];
