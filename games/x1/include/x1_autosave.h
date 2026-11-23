/* The automatic save of Episode I (zgame.h, ZGameModule.autosave_wait_reason and autosave_write;
 * the program's side is app/autosave.h).
 *
 * The save is the block the save screen writes (main/file.c, x1_FileAutosaveBuild), written into the
 * autosave slot of the game's store (x1_saves.h, ZSV_SLOT_AUTOSAVE). The save and load screen shows
 * the slot first, before slot 1, and loads it as it loads any slot. */
#ifndef X1_AUTOSAVE_H
#define X1_AUTOSAVE_H

#include <stdint.h>

/* ZGameModule.autosave_wait_reason: null in a field with the player in control, where the field
 * would open its pause screen or its menu, otherwise the key of the reason. */
const char *x1_autosave_wait_reason(void);
/* ZGameModule.autosave_write. */
int x1_autosave_write(void);

/* For the save and load screen. */
/* 1 when the screen shows the autosave entry: the automatic save is on, or an autosave exists. */
int x1_autosave_entry_shown(void);
/* The state of the autosave slot (ZSV_SLOT_), and its write time in seconds since 1970 when not null. */
int x1_autosave_slot_state(uint64_t *write_time);
/* Reads the autosave's block: Z_OK or the store's error. */
int x1_autosave_read(void *block, unsigned size);
/* 1 when the autosave was written after the save of a slot of the store. */
int x1_autosave_newer_than(int slot);
/* The texts of the entry, from the game's text tables (English, whatever the interface language): its label,
 * the note of an entry without an autosave, and the note of the save screen, where it cannot be chosen. */
void x1_autosave_entry_texts(char *label, char *empty, char *locked, int size);
/* How long ago the autosave was written ("12 min ago"), for the tag of its entry. */
void x1_autosave_age_text(char *out, int size);

/* Saving away from the save points (the setting saves.save_anywhere, ZGameRunArgs.save_anywhere_on): 1 when
 * the main menu offers its Save row. */
int x1_save_anywhere_on(void);
/* main/menu_top_command_check.c: 1 when the menu was left through its Save row. */
extern int x1_MenuTopSaveChosen;
/* main/game.c: opens the save screen where the player stands, as a save symbol does. The save symbol, the
 * menu's Save row and the debug tools' Save anywhere all go through it. */
void x1_GameSaveScreenOpen(void);

/* main/file.c: the save block the save screen would write here, the game's state left as it was. */
void x1_FileAutosaveBuild(unsigned char *block);
/* main/game.c: the field's own conditions for a save, see x1_autosave_wait_reason; called once the
 * debug gate's conditions hold. */
enum X1AutosaveWait {
    X1_AUTOSAVE_WAIT_NONE = 0,
    X1_AUTOSAVE_WAIT_SCRIPT,
    X1_AUTOSAVE_WAIT_BATTLE,
    X1_AUTOSAVE_WAIT_DISC,
    X1_AUTOSAVE_WAIT_MENU
};
int x1_GameAutosaveWait(void);

#endif
