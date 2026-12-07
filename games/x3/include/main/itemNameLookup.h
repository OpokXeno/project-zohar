#ifndef INCLUDE_MAIN_ITEMNAMELOOKUP_H
#define INCLUDE_MAIN_ITEMNAMELOOKUP_H

/* Functions of itemNameLookup.c used by other TUs. */

#include "shared.h"

/* The name text of item itemId of item category category (0..8), or null for any other category. */
char *x3_itemNameByCategory(s32 category, s32 itemId);
/* 1 when the game is cleared (flag bit or bitmap flag 0xC7). */
s32 x3_gameClearedTest(void);
/* The story progress the unlock tests use: 0x189 once the game is cleared, else the save state index. */
s32 x3_storyProgressOrClearGet(void);

#endif /* INCLUDE_MAIN_ITEMNAMELOOKUP_H */
