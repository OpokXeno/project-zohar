#include "common.h"
#include "main/systemMessageTable.h"

extern unsigned char *x3_gBufferCursor;
unsigned char *x3_gSystemMessageTableStart = 0;

/* Switches the system message table off: both pointers become 0, so every messageTextGet gives the empty string. */
void x3_systemMessageTableDisable(void) {
    x3_gSystemMessageTableStart = 0;
    x3_gBufferCursor = 0;
}

extern unsigned char x3_gSystemMessageTable[];

/* Switches the system message table on: both pointers point at gSystemMessageTable, which holds the table. */
void x3_systemMessageTableEnable(void) {
    x3_gBufferCursor = x3_gSystemMessageTable;
    x3_gSystemMessageTableStart = x3_gSystemMessageTable;
}

/* Text of system message index from the table at gSystemMessageTableStart (gSystemMessageTable is a message table, not
 * an allocator): word 0 is the count, word index + 1 the offset of the text from the table. A missing table or an index
 * out of range gives the empty string. */
char *x3_messageTextGet(int index) {
    unsigned int *table = (unsigned int *)x3_gSystemMessageTableStart;

    if (table == 0 || index < 0 || index >= table[0]) {
        return "";
    }
    return (char *)table + table[index + 1];
}
