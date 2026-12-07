/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_PXYPROFILE_H
#define INCLUDE_MAIN_PXYPROFILE_H

/* Frees every profile slot. */
void x3_pxyProfileClearEntries(void);
/* Starts the timer of the profile slot `name`, taking a free slot the first time. */
void x3_pxyProfileBegin(const char *name);
/* Adds the ticks since the start of the profile slot `name` to its total and formats its text line; returns the
 * total in milliseconds, 0 when no slot has the name. */
float x3_pxyProfileEnd(const char *name);
/* Draws the profile slots as text. */
void x3_pxyProfileDrawEntries(void);

#endif
