#ifndef INCLUDE_MAIN_SC_GET_H
#define INCLUDE_MAIN_SC_GET_H

/* Script effect record: the data of the type-list entry svGetScript returns. */
typedef struct SefScriptRecord {
    unsigned char unmodeled_00[0x10];
    short kind;                /* 0x10: 0x3C..0x3F or 0x49 */
    short operand;             /* 0x12: immediate offset, slot count or table index */
    unsigned short offsets[1]; /* 0x14: offset table for kinds 0x3E and 0x3F */
} SefScriptRecord;

/* Functions of src/main/sc_get.c that other files call. */

/* scGetKeyRecord and scGetKeyRecordFirst return the SefScriptRecord of a key (0 when there is none) and store its
 * offset in halfwords. */
SefScriptRecord *x2_scGetKeyRecord(int key, int *offset_out, int index);
SefScriptRecord *x2_scGetKeyRecordFirst(int key, int *offset_out);
void x2_sefAdvanceGroupKey(void);
/* The address base + table[index] * 2 (in bytes), or 0 for an absent entry. */
void *x2_scGetImmAdrImmIdx2(const void *base, unsigned short *table, int index);
short x2_scGetImmNumIdx(short *table, int index);
int x2_scOfsToAdr(int offset);

#endif /* INCLUDE_MAIN_SC_GET_H */
