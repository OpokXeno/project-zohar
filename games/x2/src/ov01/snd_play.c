#include "common.h"
#include "main/sound_driver.h"
#include "main/yajima_test.h"
#include "ov01/data_file_load.h"
#include "ov01/unit_cmd.h"
#include "ov01/handle_state.h"
#include "ov01/snd_play.h"
#include "main/se_bank_load.h"
#include "ov01/data_record_get.h"

extern unsigned char seDefaultVolume[];

#include "shared.h"

/* An SE voice id is the owner's handle in the top byte, then the code (as in handle_state.c). */
/* Pan passed to seVoiceStart: 0x40, the middle of the pan range. */
#define SE_PAN_CENTER 0x40
/* Background music tracks run from 1 to BGM_TRACK_COUNT. */
#define BGM_TRACK_COUNT 6

/* Starts the object's voice for `code`; a negative volume selects the default SE volume. */
void x2_seObjectVoiceStart(BattleUnit *object, int code, int volume) {
    int voice;

    voice = (object->stats->handle << SE_VOICE_TAG_SHIFT) + code;
    if (volume < 0) {
        volume = seDefaultVolume[0];
    }
    x2_seVoiceStart(voice, volume, SE_PAN_CENTER);
}

/* Starts the object's voice for `code` at the default SE volume (volume -1). */
void x2_seObjectVoiceStartDefault(BattleUnit *object, int code) {
    x2_seObjectVoiceStart(object, code, -1);
}

/* Sets the file of stream slot `slot` to `handle`. */
void x2_streamSlotSetFile(int slot, const char *file) {
    x2_adxSetSlotFile(slot, file);
}

/* Stops a stream slot (bgmStop passes 0). The original forwards its argument to soundSlotStop. */
void x2_streamSlotStop(int index) {
    x2_soundSlotStop(index);
}

extern char *x2_bgmTrackHandles[BGM_TRACK_COUNT];

/* Plays background music track `track` (1 to BGM_TRACK_COUNT) on stream slot 0, from its handle in bgmTrackHandles. */
void x2_bgmPlayTrack(int track) {
    if ((unsigned int)(track - 1) < BGM_TRACK_COUNT) {
        x2_soundSlotStop(0);
        x2_bgmSlotLevelSet(0);
        x2_streamSlotSetFile(0, x2_bgmTrackHandles[track - 1]);
    }
}

/* Plays the sound for `code`: the key path (state 0, 6 to 8, 10) looks up the object's table key row and
   plays the voice at `code - keyRowValue + 17`; the other states open the battle stream. */
void x2_unitPlayActionSound(BattleUnit *object, int code) {
    TecRecord *record;
    int keyRowValue;
    char *handle;
    int i;

    record = x2_tecRecordGet(code);
    switch (record->techClass) {
    case 0:
    case 6:
    case 7:
    case 8:
    case 10:
        keyRowValue = 0;
        if (object->stats->key == 3) {
            keyRowValue = 11;
        } else {
            if (object->stats->key == 6) {
                keyRowValue = 27;
            } else {
                for (i = 0; i < 10; i++) {
                    keyRowValue = x2_tableKeyRowGet(object->stats->key)->entries[i];
                    if (keyRowValue != 0) {
                        break;
                    }
                }
            }
        }
        if (keyRowValue != 0) {
            x2_seObjectVoiceStartDefault(object, code - keyRowValue + 17);
        }
        keyRowValue = 0;
        break;
    default:
        handle = x2_dataBattleCodePathGet(object, code);
        if (handle != 0) {
            x2_soundSlotReopen(1);
            x2_actionSoundSlotLevelSet(1);
            x2_streamSlotSetFile(1, handle);
        }
        handle = 0;
        break;
    }
}

/* Plays the battle action stream of the unit's key in mode (dataBattleActionPathGet) on slot 1. */
void x2_streamPlayByKey(BattleUnit *unit, int mode) {
    char *path;

    path = x2_dataBattleActionPathGet(unit->stats->key, mode);
    if (path != 0) {
        x2_soundSlotReopen(1);
        x2_streamKeySlotLevelSet(1);
        x2_streamSlotSetFile(1, path);
    }
}

/* Music track names of menu_wep_sp_panel.c's rodata, indexed by track (track 0 is unused). */
extern char x2_bgmFanfareName[];
extern char x2_bgmLastBossName[];
extern char x2_bgmBoss02Name[];
extern char x2_bgmBoss01Name[];
extern char x2_bgmBattle02Name[];
extern char x2_bgmBattle01Name[];

char *x2_bgmTrackHandles[BGM_TRACK_COUNT] = {
    x2_bgmBattle01Name, x2_bgmBattle02Name, x2_bgmBoss01Name, x2_bgmBoss02Name, x2_bgmLastBossName, x2_bgmFanfareName,
};
