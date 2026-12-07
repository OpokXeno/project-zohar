/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SOUNDCUE_H
#define INCLUDE_MAIN_SOUNDCUE_H

#include "shared.h"

/* The sound cue list of main/soundCue.c: 64 records of these kinds (ambient tracks, fades, positional sources, area
 * zones, sound slots and the listener), pushed and run by soundCueCommand. */

/* Kinds of SoundCueRecord. */
enum {
    SOUND_CUE_FREE = 0,
    SOUND_CUE_TRACK = 2, /* a started voice followed until it ends */
    SOUND_CUE_VOLUME_FADE = 3,
    SOUND_CUE_PAN_FADE = 4,
    SOUND_CUE_POINT_SOURCE = 5, /* volume and pan follow the distance to a point */
    SOUND_CUE_LINE_SOURCE = 6,  /* the same for the nearest point of a segment */
    SOUND_CUE_AREA_AMBIENT = 7, /* ambient voice of a map area */
    SOUND_CUE_SOUND_SLOT = 8,   /* one of the numbered sound slots */
    SOUND_CUE_LISTENER = 9      /* where the listener is placed */
};

/* Operations of soundCueCommand besides pushing a record of the given kind. */
enum {
    SOUND_CUE_OP_RELEASE = 1,
    SOUND_CUE_OP_LISTENER = 9,
    SOUND_CUE_OP_REFRESH_LISTENER = 10,
    SOUND_CUE_OP_SELECT_PRESET = 11
};

/* One 0x30-byte cue record; the kind selects the view of the union at +0x0C. */
typedef struct SoundCueRecord {
    u8 kind;         /* +0x00 */
    u8 soundNumber;  /* +0x01 */
    u16 voiceHandle; /* +0x02 */
    u16 recordId;    /* +0x04: n + 0x200 for a pushed record */
    u8 unk_06[6];
    union {
        const char *slotTrackPath; /* kind 8: the track path handed to soundSlotStartNumbered */
        struct {
            s32 targetId; /* +0x0C: slot object kind, or -3 for the position below */
            Vector4 pos;  /* +0x10: w = audible radius */
        } listener;
        struct {
            u16 startVolume;   /* +0x0C */
            u16 endVolume;     /* +0x0E */
            s16 fadeTick;      /* +0x10: starts negative, the fade runs once it is above 0 */
            s16 durationTicks; /* +0x12 */
            u8 stopWhenDone;   /* +0x14 */
        } fade;
        struct {
            u8 volumeLow;       /* +0x0C */
            u8 volumeHigh;      /* +0x0D */
            u8 isMono;          /* +0x0E */
            u8 voicePreStarted; /* +0x0F */
            Vector4 pos;        /* +0x10: w = radius */
            Vector4 dir;        /* +0x20: x = 256 / radius for a point, the axis for a line */
        } positional;
        struct {
            u8 soundNumber; /* +0x0C */
            u8 areaId;      /* +0x0D */
            u8 voiceLevel;  /* +0x0E */
            u8 voicePan;    /* +0x0F */
            u8 zoneFlags;   /* +0x10: bit 0 fades the voice in */
            u8 isActive;    /* +0x11 */
        } zone;
    } u;
} SoundCueRecord;

/* Pushes a record of the given kind, or runs one of the SOUND_CUE_OP_* operations. Returns the record (0 for the
 * operations that return none). */
SoundCueRecord *x3_soundCueCommand(int cueOperation, int operationArg);

/* The footstep command (see main/soundCue.c): group 0 is the leader, a group above 0 another walking unit. */
void x3_footstepCommand(s32 cueGroup, s32 cueMode, s32 soundId, Vector4 *pos);

/* Sets two driver parameters and copies the group tags of the bank named bankName. */
void x3_soundBankTagsSet(void *driverParamFirst, void *driverParamSecond, signed char *bankName);

/* Resets the cue list: stops the positional voices, keeps the ambient voice when an ambient
 * record existed, clears the state and fills slotGroupTags with the sorted distinct group tags
 * of the cue list resource (unused slots get 0xFF). */
void x3_soundCueReset(void);

/* Resets the sound cue state (soundCueReset) and clears the ambient voice handle at system reset. */
void x3_soundCueResetAtSystemReset(void);

/* Re-enables the cue list and starts again every voice and sound slot that soundCueSnapshotSave saved. */
void x3_soundCueSnapshotRestore(void);

/* Snapshots the voices the cue list depends on into savedVoices (and the start argument of each
 * sound slot), then calls soundChannelsReset. soundCueSnapshotRestore starts them again. */
void x3_soundCueSnapshotSave(void);

#endif
