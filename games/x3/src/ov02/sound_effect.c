/*
 * Battle TU 90: 0x00ab1918..0x00ab1a40 (8 functions). The sound effect slots of the battle: init, binding and state.
 */
#include "common.h"
#include "shared.h"
#include "ov02/sound_effect.h"
#include "ov02/battle_sound_slots.h"
#include "main/sound_driver.h"

/* Sound object record; the bound unit pointer sits at 0xA0. */
typedef struct SeEmitter {
    unsigned char unk_00[0xA0];
    void *boundUnit;
} SeEmitter;

static s32 gSeInitialized = 0;

/* Clears the sound effect initialization flag, so the next call initializes the sound system again. */
void x3_seResetInitialized(void) {
    gSeInitialized = 0;
}

/* Initializes the sound slot system the first time any sound effect function runs. */
void x3_seInitOnce(void) {
    if (gSeInitialized == 0) {
        x3_soundSlotSystemInit();
        gSeInitialized = 1;
    }
}

/* Assigns the bank to the sound slot of the emitter's bound unit. */
void x3_seBindObjectSound(SeEmitter *emitter, void *bank) {
    x3_seInitOnce();
    x3_unitSoundSlotAssign(emitter->boundUnit, bank);
}

/* Stores the bank as the current action sound (soundSlotStateSet). */
void x3_seCurrentBankSet(void *bank) {
    x3_seInitOnce();
    x3_soundSlotStateSet(bank);
}

/* Loads the bank into the event slot (soundSlotLoadEvent). */
void x3_seLoadEventBank(void *bank) {
    x3_seInitOnce();
    x3_soundSlotLoadEvent(bank);
}

/* Polls the sound slot load; when it is ready, clears the initialization flag and returns 1. */
s32 x3_seReleaseIfReady(void) {
    s32 isReady;

    isReady = x3_soundSlotLoadUpdate();
    if (isReady != 0) {
        x3_seResetInitialized();
        isReady = 1;
    }
    return isReady;
}

/* Starts the default voice of the given number. */
void x3_seStartDefaultVoice(s32 voice) {
    x3_seVoiceStartDefault(voice);
}

/* An empty callback. */
void x3_seNoOpCallback(void) {}
