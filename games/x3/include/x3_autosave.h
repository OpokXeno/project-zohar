/* The automatic save of Episode III (zgame.h, ZGameModule.autosave_wait_reason and autosave_write; the
 * program's side is app/autosave.h).
 *
 * The save is the image the save screen writes at a save terminal (main/saveScreen.c, main/mcSaveImage.c): the
 * thumbnail encoded from the last finished frame, then x3_xglMcImagePack. It is written into the autosave slot of
 * the game's store (x3_saves.h, ZSV_SLOT_AUTOSAVE). The image holds the player's position and the place (the
 * state record, main/gameLoopRuntime.c x3_stateSave), and a load of any save starts there
 * (x3_gameStartSavedPlacement), so an autosave needs no change to the load. The save and load screens show the slot
 * first, above slot 1, and load it as they load any slot. The on and off switch is the program's setting
 * saves.autosave (ZGameRunArgs.autosave_on). */
#ifndef X3_AUTOSAVE_H
#define X3_AUTOSAVE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ZGameModule.autosave_wait_reason: null in the field with the player in control, where the field step would open
 * its main menu or a save terminal its screen, otherwise the key of the reason (app/lang). */
const char *x3_autosave_wait_reason(void);
/* ZGameModule.autosave_write. */
int x3_autosave_write(void);

/* For the save and load screens. */
/* 1 when the screens show the autosave row: the automatic save is on, or an autosave exists. */
int x3_autosave_entry_shown(void);
/* The state of the autosave slot (ZSV_SLOT_), and its write time in seconds since 1970 when not null. */
int x3_autosave_slot_state(uint64_t *write_time);
/* Reads the autosave's image (sizeof(SaveImage), 0x130B0 bytes): Z_OK or the store's error. */
int x3_autosave_read(void *image, unsigned size);
/* 1 when the autosave was written after the save with this save number (0 to 99, the store's slot of that number). */
int x3_autosave_newer_than(int save_number);
/* The texts of the row, from the game's text tables (English, whatever the interface language): its label, the
 * note of a row without an autosave, and the note of the save screen, where it cannot be chosen. */
void x3_autosave_entry_texts(unsigned char *label, unsigned char *empty, unsigned char *locked, int size);
/* How long ago the autosave was written ("12 min ago"). */
void x3_autosave_age_text(unsigned char *out, int size);

/* Saving away from save terminals (the setting saves.save_anywhere, ZGameRunArgs.save_anywhere_on): 1 when the main
 * menu adds its Save row. */
int x3_save_anywhere_on(void);
/* 1 when the field is in normal player control where the main menu may offer Save (not during a battle, loading,
 * script or temporary scene with LOOP_FLAG_SCENE_RETURN). */
int x3_save_anywhere_field_ready(void);
/* The label and help line of the main menu's Save row, from the game's text table. */
const char *x3_save_anywhere_label(void);
const char *x3_save_anywhere_help(void);
/* Set when the main menu leaves on its Save row (main/mainMenu.c) and cleared when the field opens the save screen
 * (main/gameScene.c). */
extern int x3_gMainMenuSaveChosen;

#ifdef __cplusplus
}
#endif

#endif
