#ifndef INCLUDE_MAIN_MENU_PARA_PT_RATE_GET_H
#define INCLUDE_MAIN_MENU_PARA_PT_RATE_GET_H

#include "shared.h"

/* MenuTextGet ids: the text kind in the high halfword, the item id below it. */
#define MENU_TEXT_WEAPON 0x30000
#define MENU_TEXT_BULLET 0x40000
#define MENU_TEXT_ACCESSORY 0x50000
#define MENU_TEXT_CHARACTER 0x60000

/* Functions and data used by other translation units. */
extern const char x1_MenuAgwsUnequipCommandLabel[];
extern const char x1_MenuAgwsNameLabel[];
extern const char x1_MenuAgwsRightShoulderCommandLabel[];
extern const char x1_MenuAgwsLeftShoulderCommandLabel[];
extern const char x1_MenuAgwsAccessoryCommandLabel[];
extern const char x1_MenuAgwsEngineUnitCommandLabel[];
/* Menu-local work storage and the original slot/point lookup tables. */
/* Font-script caption pointers; the strings keep their established owners. */
/* Tables consumed through the existing partial views. */
extern const char x1_MenuAgwsAssignPilotCommandLabel[];
extern const char x1_MenuAgwsEquipCommandLabel[];
extern const char x1_MenuAgwsPilotCommandLabel[];
extern const char x1_MenuAgwsListCommandLabel[];
extern const char x1_MenuAgwsRightArmCommandLabel[];
extern const char x1_MenuAgwsLeftArmCommandLabel[];
extern const char x1_MenuAgwsRightAltCommandLabel[];
extern const char x1_MenuAgwsLeftAltCommandLabel[];
extern const char x1_MenuAgwsAmmoCommandLabel[];
extern const char x1_MenuAgwsAssignCommandLabel[];
extern const char x1_MenuAgwsRemoveCommandLabel[];
/* MenuPasLengthGet (this TU, still assembler): the caption's pixel width. */
int x1_MenuPasLengthGet(const char *text);

#endif /* INCLUDE_MAIN_MENU_PARA_PT_RATE_GET_H */
