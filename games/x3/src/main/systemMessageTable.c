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
    {422, X3_TEXT_MAIN_SAVE_PC_VIBRATION},        /* Set analog controller (DUALSHOCK 2) vibration. */
    {602, X3_TEXT_MAIN_SAVE_PC_FOLDER},           /* MEMORY CARD slot 1 */
    {603, X3_TEXT_MAIN_SAVE_PC_FOLDER},           /* MEMORY CARD slot 2 */
    {605, X3_TEXT_MAIN_SAVE_PC_TITLE_SAVE},       /* Save / MEMORY CARD slot %d */
    {606, X3_TEXT_MAIN_SAVE_PC_TITLE_LOAD},       /* Load / MEMORY CARD slot %d */
    {608, X3_TEXT_MAIN_SAVE_PC_PREPARE_QUESTION}, /* Format memory card? */
    {650, X3_TEXT_MAIN_SAVE_PC_CHECKING_SHORT},   /* Select MEMORY CARD slot to save. */
    {651, X3_TEXT_MAIN_SAVE_PC_CHECKING_SHORT},   /* Select MEMORY CARD slot to load. */
    {652, X3_TEXT_MAIN_SAVE_PC_NO_ACCESS},        /* The card is not properly inserted in slot %d. */
    {653, X3_TEXT_MAIN_SAVE_PC_NO_SPACE},         /* Insufficient space on the card in slot %d, %dKB needed */
    {654, X3_TEXT_MAIN_SAVE_PC_FOLDER_NOT_READY}, /* The card in slot %d is unformatted. */
    {655, X3_TEXT_MAIN_SAVE_PC_PREPARING},        /* Formatting the card in slot %d. */
    {656, X3_TEXT_MAIN_SAVE_PC_PREPARE_FAILED},   /* Format failed. */
    {657, X3_TEXT_MAIN_SAVE_PC_CHECKING},         /* Checking the card in slot %d. */
    {660, X3_TEXT_MAIN_SAVE_PC_CREATING},         /* Creating Xenosaga III save data on the card in slot %d. */
    {662, X3_TEXT_MAIN_SAVE_PC_LOADING_SELECTED}, /* Loading selected data from the card in slot %d. */
    {663, X3_TEXT_MAIN_SAVE_PC_SAVING},           /* Saving to the card in slot %d. */
    {664, X3_TEXT_MAIN_SAVE_PC_LOADING},          /* Loading data. Please do not remove the card. */
    {665, X3_TEXT_MAIN_SAVE_PC_SAVE_FAILED},      /* Save failed. Check the card in slot %d. */
    {666, X3_TEXT_MAIN_SAVE_PC_LOAD_FAILED},      /* Load failed. Check the card in slot %d. */
    {826, X3_TEXT_MAIN_SAVE_PC_CHECKING_SHORT},   /* Select a MEMORY CARD slot. */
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
