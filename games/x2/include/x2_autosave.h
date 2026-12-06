/* The automatic save of Episode II (zgame.h, ZGameModule.autosave_wait_reason and autosave_write;
 * the program's side is app/autosave.h).
 *
 * The save is the image the save screen writes (main/save_screen.c, x2_saveAutosaveBuild), written into the
 * autosave slot of the game's store (x2_saves.h, ZSV_SLOT_AUTOSAVE). The save and load screens show the slot
 * first, above slot 1, and load it as they load any slot. */
#ifndef X2_AUTOSAVE_H
#define X2_AUTOSAVE_H

#include <stdint.h>

/* ZGameModule.autosave_wait_reason: null in the field with the player in control, where the field loop would
 * open its menu, otherwise the key of the reason. */
const char *x2_autosave_wait_reason(void);
/* ZGameModule.autosave_write. */
int x2_autosave_write(void);

/* For the save and load screens. */
/* 1 when the screens show the autosave row: the automatic save is on, or an autosave exists. */
int x2_autosave_entry_shown(void);
/* The state of the autosave slot (ZSV_SLOT_), and its write time in seconds since 1970 when not null. */
int x2_autosave_slot_state(uint64_t *write_time);
/* Reads the autosave's image: Z_OK or the store's error. */
int x2_autosave_read(void *image, unsigned size);
/* 1 when the autosave was written after the save of a slot (0 for the first) of the store. */
int x2_autosave_newer_than(int slot);
/* The texts of the row, from the game's text tables (English, whatever the interface language): its label, the
 * note of a row without an autosave, and the note of the save screen, where it cannot be chosen. */
void x2_autosave_entry_texts(unsigned char *label, unsigned char *empty, unsigned char *locked, int size);
/* How long ago the autosave was written ("12 min ago"). */
void x2_autosave_age_text(unsigned char *out, int size);

/* Saving away from the save points (the setting saves.save_anywhere, ZGameRunArgs.save_anywhere_on): 1 when the
 * main menu offers its Save card. */
int x2_save_anywhere_on(void);
/* main/menu_scene.c: 1 when the menu was left through its Save card. */
extern int x2_menuSaveChosen;
/* main/save_screen.c: 1 while the save screen writes saves that load where the party stood. */
extern int x2_saveKeepPosition;
/* main/save_screen.c: 1 while the load screen is opened over a running field and must leave its resources alone. */
extern int x2_loadOverField;
/* main/game_data.c: opens the save screen where the player stands. anywhere 0 is a save point's (the save keeps the
 * original's data), 1 the menu's Save card or the debug tools' save (the save loads where the party stood). */
void x2_GameSaveScreenOpen(int anywhere);
/* The help line of the menu's Save card, from the game's text tables. */
const unsigned char *x2_save_anywhere_help(void);

/* main/save_screen.c: the save image the save screen would write here, the game's state left as it was. */
void x2_saveAutosaveBuild(unsigned char *image);

#endif
