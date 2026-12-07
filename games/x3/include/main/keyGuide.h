/* header_harvest: hand-maintained (owner header of main/tu175; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_KEYGUIDE_H
#define INCLUDE_MAIN_KEYGUIDE_H

/* Functions of main/tu175 used by other TUs. */

#include "shared.h"

/* Entries of gKeyGuideEntries and gKeyGuidePrevEntries. */
#define KEY_GUIDE_MAX_ENTRIES 8

/* Sets the text of the key-guide entry with this button mask, or appends one while fewer than KEY_GUIDE_MAX_ENTRIES
   exist. */
void x3_keyGuideAddEntry(s32 buttonMask, const char *text);
/* Removes the key-guide entry with this button mask and text. */
void x3_keyGuideRemoveEntry(s32 buttonMask, const char *text);
/* Restarts the key-guide fade and measures the entries; called after the last keyGuideAddEntry. */
void x3_keyGuideCommit(void);
/* Per-frame tick of the key guide: fade and scroll. */
void x3_keyGuideUpdate(void);
/* Rebuilds the key guide from setupFlags bits (0x01..0x20, one fixed button and message each) and an optional
   text for the 0x80 button. */
void x3_keyGuideSetStandard(s32 setupFlags, const char *buttonText);

/* Draws the key guide on row y at its scroll offset. */
void x3_keyGuideDrawAt(s32 y);

/* Clears the whole key guide: both entry lists, the fade, the scroll and the total width. */
void x3_keyGuideReset(void);

#endif /* INCLUDE_MAIN_KEYGUIDE_H */
