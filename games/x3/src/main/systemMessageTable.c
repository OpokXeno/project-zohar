#include "common.h"
#include "main/systemMessageTable.h"
#include "x3_text.h"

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

/* PORT: the system messages that name the memory card, its slots or the console, and the text each one shows in their
 * place. The saves are files of a folder: there is one place to save to, nothing to insert and nothing to format. The
 * messages that took the slot number no longer take a number. */
static const struct {
    short index;
    X3TextId text;
} sComputerMessages[] = {
#define X3_COMPUTER_MESSAGE(index, text_id) {index, text_id},
#include "x3_computer_messages.inc"
#undef X3_COMPUTER_MESSAGE
};

/* Text of system message index from the table at gSystemMessageTableStart (gSystemMessageTable is a message table, not
 * an allocator): word 0 is the count, word index + 1 the offset of the text from the table. A missing table or an index
 * out of range gives the empty string. */
char *x3_messageTextGet(int index) {
    unsigned int *table = (unsigned int *)x3_gSystemMessageTableStart;
    unsigned int i;

    if (table == 0 || index < 0 || index >= table[0]) {
        return "";
    }
    /* PORT: the messages about the memory card and the console are worded for a save folder on a computer. */
    for (i = 0; i < sizeof(sComputerMessages) / sizeof(sComputerMessages[0]); i++) {
        if (sComputerMessages[i].index == index) {
            return (char *)x3_text(sComputerMessages[i].text);
        }
    }
    return (char *)table + table[index + 1];
}
