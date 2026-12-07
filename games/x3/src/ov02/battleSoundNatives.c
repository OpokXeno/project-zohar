#include "common.h"
#include "main/sb_natives.h"
#include "x3_original_defect.h"
#include "ov02/kaogura.h"
#include "ov02/exp_record.h"
#include "ov02/battleSoundNatives.h"
#include "ov02/robo.h"
#include "shared.h"
#include "ov02/calc.h"
#include "main/sound_driver.h"
#include "ov02/unit_tbl.h"


extern int x3_gMapFieldType;


/* Script native learnSPset: adds the action keys of form argument 1 (formActionKeysAdd). */
int x3_batLearnSPSet(SbThread *call, int *status) {
    int formIndex;
    formIndex = x3_vmArgGet(call, 1);
    x3_formActionKeysAdd(formIndex);
    return 1;
}

/* Form index 1 and 2 add the action keys 13 to 16 and set the mode of their battle entry slots (2 or 3); index 3 adds
 * key 2 and index 4 adds key 5. */
void x3_formActionKeysAdd(s32 formIndex) {
    switch (formIndex) {
    case 1:
        x3_specialAttackLearn(13, 0x17);
        x3_specialAttackLearn(14, 0x1A);
        x3_specialAttackLearn(15, 0x1D);
        x3_specialAttackLearn(16, 0x20);
        x3_battleEntrySlot(13)->modeNumber = 2;
        x3_battleEntrySlot(14)->modeNumber = 2;
        x3_battleEntrySlot(15)->modeNumber = 2;
        x3_battleEntrySlot(16)->modeNumber = 2;
        break;
    case 2:
        x3_specialAttackLearn(13, 0x18);
        x3_specialAttackLearn(14, 0x1B);
        x3_specialAttackLearn(15, 0x1E);
        x3_specialAttackLearn(16, 0x21);
        x3_battleEntrySlot(13)->modeNumber = 3;
        x3_battleEntrySlot(14)->modeNumber = 3;
        x3_battleEntrySlot(15)->modeNumber = 3;
        x3_battleEntrySlot(16)->modeNumber = 3;
        break;
    case 3: x3_specialAttackLearn(2, 6); return;
    case 4: x3_specialAttackLearn(5, 15);
    }
}

/* Script native learnElset: sets the ether flag 0x41 to 0x44 (argument 1 is 1 to 4) on the keys 1 to 7; other values do
 * nothing. */
int x3_batLearnElSet(SbThread *call, int *status) {
    int flagNumber;

    switch (x3_vmArgGet(call, 1)) {
    case 1: flagNumber = 0x41; break;
    case 2: flagNumber = 0x42; break;
    case 3: flagNumber = 0x43; break;
    case 4: flagNumber = 0x44; break;
    default: return 1;
    }
    x3_etherLearn(1, flagNumber);
    x3_etherLearn(2, flagNumber);
    x3_etherLearn(3, flagNumber);
    x3_etherLearn(4, flagNumber);
    x3_etherLearn(5, flagNumber);
    x3_etherLearn(6, flagNumber);
    x3_etherLearn(7, flagNumber);
    return 1;
}

/* Script native mapFieldType: stores argument 1 as the field type of the map. It does not play music; the E.S. battle
 * reads it back with batMapFieldTypeGet. */
int x3_batMapFieldTypeSet(SbThread *call, int *status) {
    x3_gMapFieldType = x3_vmArgGet(call, 1);
    return 1;
}

/* Returns the field type that batMapFieldTypeSet (native mapFieldType) stored. */
int x3_batMapFieldTypeGet(void) {
    return x3_gMapFieldType;
}

void x3_soundLayoutModeSelect(int value);

/* Script native sndMode: selects the song set of argument 1 (soundLayoutModeSelect). */
int x3_batSndMode(SbThread *call, int *status) {
    x3_soundLayoutModeSelect(x3_vmArgGet(call, 1));
    return 1;
}

s32 x3_soundSlotSetVolume(s32 slot, s32 volume, s32 mode);

/* Script native bgm: starts the keyed entry of argument 1 on sound slot 0 at full volume (0x7F). */
#define SOUND_VOLUME_FULL 0x7F

int x3_batBgm(SbThread *call, int *status) {
    int entryKey;
    const char *soundEntry;
    entryKey = x3_vmArgGet(call, 1);
    soundEntry = x3_vmStringGet(call, entryKey);
    x3_soundSlotStartNumbered(0, soundEntry);
    x3_soundSlotSetVolume(0, SOUND_VOLUME_FULL, 0xF);
    return 1;
}

/* Script native adxPlay: starts the keyed entry of argument 1 on sound slot 1 at full volume. */
int x3_batAdxPlay(SbThread *call, int *status) {
    int entryKey;
    const char *soundEntry;
    entryKey = x3_vmArgGet(call, 1);
    soundEntry = x3_vmStringGet(call, entryKey);
    x3_soundSlotStartNumbered(1, soundEntry);
    x3_soundSlotSetVolume(1, SOUND_VOLUME_FULL, 0);
    return 1;
}

s32 x3_soundSlotStatus(s32 slot);

/* Script native adxWait: sets the busy flag while the status of sound slot 1 is outside 5 to 6; the VM calls it again
 * next frame. */
int x3_batAdxWait(SbThread *unused_arg0, int *busy) {
    if ((x3_soundSlotStatus(1) - 5) >= 2U) {
        *busy = 1;
    }
    return 1;
}

void x3_sceneMaskSet(s32 maskOn);
/* The caption name the face cut-in reads. */
extern const char *x3_gCaptionEntry;

/* Script native caption: clears the scene mask, stores the keyed entry of argument 1 (the caption name) in
 * gCaptionEntry and starts it as a face cut-in without a picture. */
int x3_batCaption(SbThread *call, int *status) {
    x3_sceneMaskSet(0);
    x3_gCaptionEntry = x3_vmStringGet(call, x3_vmArgGet(call, 1));
    x3_faceCutInStart(0, 0, &x3_gCaptionEntry, 0);
    return 1;
}

void x3_faceCutInsUpdate(void);
/* Script native captionWait: sets the busy flag while a face cut-in record is in use; the scene mask is set when the
 * wait ends. */
int x3_batCaptionWait(SbThread *unused_arg0, int *busy) {
    x3_faceCutInsUpdate();
    if (x3_faceCutInsAllFree() == 0) {
        *busy = 1;
    } else {
        x3_sceneMaskSet(1);
    }
    return 1;
}

#include "main/xenoActor.h"
#include "main/xgl_2.h"

/* Script native scale: scales unit argument 1 on x, y and z by argument 2 percent. */
int x3_batScale(SbThread *call, int *status) {
    BattleUnit *battleUnit;
    float scale;

    battleUnit = x3_unitTblEntryGet(x3_vmArgGet(call, 1));
    scale = x3_vmArgGet(call, 2) / 100.0f;
    if (battleUnit == 0 || battleUnit->motionActor == 0) {
        /* B19: the original wrote motionActor->scale through the null unit or actor. */
        X3_ORIGINAL_DEFECT(B19, "scale: the script names a unit slot that is empty");
        return 1;
    }
    ((Vector4Elements *)&battleUnit->motionActor->scale)->component[0] = scale;
    ((Vector4Elements *)&battleUnit->motionActor->scale)->component[1] = scale;
    ((Vector4Elements *)&battleUnit->motionActor->scale)->component[2] = scale;
    return 1;
}

/* .bss: the uninitialized data of this file, in address order (gMapFieldType holds the field type). */
int x3_gMapFieldType;
