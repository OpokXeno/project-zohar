/* What the debug panels of Episode II look up in the game's own data to show names instead of numbers:
 *
 *   the names of the party members, the items of the four boxes, the skills of the tree, the learned skills,
 *     ethers and pair attacks: read through the calls the menus and the battle use for the same texts (the bat.dat
 *     tables), so that no game text is in the program
 *   the lists of the movies, the sound banks, the songs and the voice streams: the keys of the converted packs
 *     (movie\NAME.sfd, sound\vsf\NAME.vsf, sound\smf\NAME.mid, sound\adx\NAME.adx), read once from the pack
 *     files beside the main pack
 * Only reads. */
#ifndef X2_DEBUG_DATA_H
#define X2_DEBUG_DATA_H

#include <stddef.h>

#include "zohar/zdbg.h"

/* Whether the name tables (bat.dat) are loaded. The name calls below return an empty text until they are. */
int x2_debug_data_ready(void);

/* The name of the party member (1 to 15) and of the other things, written into out with the game's control
 * characters left out. Each returns out, which is empty when the game has no name for it. */
const char *x2_debug_member_name(int id, char *out, size_t size);
/* An item of a box: category 1 usable items, 2 accessories, 3 key items, 4 secret keys. */
const char *x2_debug_item_name(int category, int id, char *out, size_t size);
/* The highest id with a name in the category, 0 for a category that does not exist. */
int x2_debug_item_last(int category);
/* The skill code (1 to 59), the ether flag (1 to 104), the pair attack (1 to 16) and the record of the skill tree
 * (group * 32 + slot * 4 + sub, 0 to 111). */
const char *x2_debug_skill_name(int code, char *out, size_t size);
const char *x2_debug_ether_name(int flag, char *out, size_t size);
const char *x2_debug_pair_name(int pair, char *out, size_t size);
const char *x2_debug_tree_name(int record, char *out, size_t size);
/* An entry of a member's equip list (an index of the selection records). */
const char *x2_debug_entry_name(int entry, char *out, size_t size);

/* The lists of the packs, sorted by name. Each fills out with up to max choices whose value is the position in
 * the list and whose name and label are the file name without its folder and extension, and returns the count
 * (0 when the packs cannot be read). A name with a folder keeps it with a slash. */
enum { X2_DEBUG_LIST_MOVIES, X2_DEBUG_LIST_BANKS, X2_DEBUG_LIST_SONGS, X2_DEBUG_LIST_STREAMS, X2_DEBUG_LIST_KINDS };
int x2_debug_list(int kind, ZdbgChoice *out, int max);
/* The name in a list at a position, or null. */
const char *x2_debug_list_name(int kind, int index);

#endif
