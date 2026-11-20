#ifndef INCLUDE_MAIN_CFE_ENTRY_H
#define INCLUDE_MAIN_CFE_ENTRY_H

/* Functions of src/main/cfe_entry.c that other files call. */

void *x2_cfeGetEntry(int index);
void x2_cfeRangeSetMax(int upper);
void x2_cfeRangeSetMin(int lower);
void x2_cfeRangeSetValue(int value);
int x2_cfeRangeGetValue(void);
int x2_cfeRangeGetMin(void);

#endif /* INCLUDE_MAIN_CFE_ENTRY_H */
