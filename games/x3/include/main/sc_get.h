#ifndef INCLUDE_MAIN_SC_GET_H
#define INCLUDE_MAIN_SC_GET_H

/* Functions and variables of src/main/sc_get.c that other files use. */

#include "shared.h"

/* The script record of an effect key (the data of the type list entry): the kind at +0x10 and the halfword words that
 * follow it. The words hold offsets (in halfwords from the start of the record) and counts. */
typedef struct ScScript {
    u8 unknown_00[0x10];
    s16 scriptKind;
    u16 scriptWords[8];
} ScScript;

/* Looks up effect key effectKey and returns its script, or 0. Writes the resolved index to *outValue (0 when the kind
 * sets none) and the list's release flag to *entryKind when the pointer is not null. sefScriptKind gets the script kind,
 * sefSpecListAddress the address of the spec list (a pointer, 0 for none) for kinds 0x40, 0x42 and 0x49, and
 * sefOwnerGroupDelay the delay between targets in frames. */
ScScript *x3_scScriptLookup(s32 effectKey, s32 *outValue, s32 selector, s32 *entryKind);

extern s32 x3_sefScriptKind;
extern s32 x3_sefOwnerGroupDelay;
extern const void *x3_sefSpecListAddress;
extern u16 x3_gSefExecSteps;

/* The address base + table[index] * 2 (in bytes), or 0 for an absent entry. */
void *x3_scGetImmAdrImmIdx2(const void *base, unsigned short *table, int index);
short x3_scGetImmNumIdx(short *table, int index);
int x3_scOfsToAdr(int offset);

void x3_scQueueDefaultRequest(void);

#endif /* INCLUDE_MAIN_SC_GET_H */
