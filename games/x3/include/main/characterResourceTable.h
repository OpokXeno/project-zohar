/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_CHARACTERRESOURCETABLE_H
#define INCLUDE_MAIN_CHARACTERRESOURCETABLE_H

#include "shared.h"

/* The 0x44-byte (17-word) party costume record: word [slot - 1] holds the costume key of party slot 1..16. Not related
 * to a game over. Owned by main/gameOverTable. */
extern int x3_gPartyCostumes[];

/* Party slots 1..16 of the costume record gPartyCostumes. */
#define PARTY_COSTUME_SLOT_COUNT 16
/* Size in bytes of the costume record gPartyCostumes. */
#define PARTY_COSTUME_RECORD_SIZE 0x44
/* Entries of the character resource table gCharacterResourceTable, character ids 1..0xC2. */
#define CHARACTER_RESOURCE_COUNT 0xC2
/* Ids below this one (the party and the E.S.) return a scratch copy whose model key is the current costume. */
#define CHARACTER_RESOURCE_FIRST_FIXED_ID 13

/* One 12-byte entry of the character resource table (not a game-over table). */
typedef struct CharacterResourceEntry {
    int modelKey;            /* 0x00: the model modelKey (0x0200xxxx, 0x0205xxxx, 0x0206xxxx, 0x0208xxxx) */
    int battleMotionPackKey; /* 0x04: the battle motion pack modelKey (0x0301xxxx) */
    int fieldMotionPackKey;  /* 0x08: the field motion pack modelKey (0x0300xxxx), or 0 */
} CharacterResourceEntry;

int x3_partyCostumeGet(int slot);
int x3_partyCostumeSet(unsigned int slot, int value);
CharacterResourceEntry *x3_characterResourceGet(int id);
int x3_characterIdFindByModelKey(int key);
void *x3_weaponModelKeyAt(int slotNumber);

/* Tests flag 0x800 of the character record with this id; 0 when there is no record. Not related to the game-over table.
 */
s32 x3_characterInfoHasFlag800(s32 id);

#endif
