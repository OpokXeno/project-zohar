/* header_harvest: hand-maintained (owner header of main/tu158; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SYSTEMMESSAGETABLE_H
#define INCLUDE_MAIN_SYSTEMMESSAGETABLE_H

/* The system message table (gSystemMessageTable) and its reader. */

/* Text of system message index in the loaded message table; the empty string when no table is loaded or index is out of
 * range. */
char *x3_messageTextGet(int index);

/* Switches the system message table on: the table pointers point at gSystemMessageTable. */
void x3_systemMessageTableEnable(void);

/* Switches the system message table off: both pointers become 0, so every messageTextGet gives the empty string. */
void x3_systemMessageTableDisable(void);

#endif /* INCLUDE_MAIN_SYSTEMMESSAGETABLE_H */
