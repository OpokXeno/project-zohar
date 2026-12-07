#ifndef INCLUDE_MAIN_CHANNELTABLEDEBUG_H
#define INCLUDE_MAIN_CHANNELTABLEDEBUG_H

#include "shared.h"

/* The pages of the developers' screen effect test. A page is a root (its title and its array of rows) and a row is
 * a record. Rows hold real pointers in the port, so the records are larger than the console's 0xA0 bytes. Every
 * place steps from one record to the next with sizeof. */
typedef struct ChannelRoot ChannelRoot;

typedef struct ChannelRecord {
    const char *name; /* the label of the row, 0 ends the array */
    union {
        s32 typedValue;   /* the value of the row */
        float floatValue; /* the value of a row printed as a float (display type 2) */
        char text[0x80];  /* the text of a row printed as text (display type 4), over the value and the 0x7C bytes
                             after it */
    };
    s32 displayType;            /* how the row is printed, 0 to 5 */
    s32 visible;                /* 0 for rows that the cursor skips */
    void (*fn8C)(void);         /* text function: fills the text buffer of the table set for this row */
    void (*fn90)(void);         /* Circle handler */
    void (*fn94)(void);         /* Left handler */
    void (*fn98)(void);         /* Right handler */
    ChannelRoot *childTable;    /* the page that opens below this row, or 0 */
} ChannelRecord;

struct ChannelRoot {
    const char *title;       /* the title of the page, 0 ends an array of roots */
    ChannelRecord *records;  /* the rows of the page */
    s32 cursorIndex;
    s32 recordCount;
};

/* The table set: the stack of up to ten pages, the selected level and the text buffer the text functions fill. */
typedef struct ChannelTableSet {
    ChannelRoot *channelTables[10];
    s32 selected;
    s32 ready;
    char text[0x100];
    ChannelRecord *drawnRecord;
} ChannelTableSet;

extern ChannelTableSet x3_gChannelTableSet;
extern s32 x3_gChannelTableEnabled;

void x3_channelTableDebugPrintf(int x, int y, const char *format, ...);
void x3_channelTableDebugPrintfUnconditional(int x, int y, const char *format, ...);
void x3_channelTableEnabledSet(s32 enabled);
ChannelRoot *x3_channelTableSelectedRootGet(void);
/* The record under the cursor of the selected page, and the value word of it. */
ChannelRecord *x3_channelTableSelectedRecordGet(void);
s32 *x3_channelTableSelectedValue(void);
/* The record being drawn. */
ChannelRecord *x3_channelTableDrawnRecordGet(void);
void x3_channelTableResetRecords(ChannelRoot *rootArray);
void x3_channelTableBegin(ChannelRoot *tableRoots);
void x3_channelTableEnterChild(void);
void x3_channelTableMenuUpdate(void);
void x3_channelTableToggleTerminator(void);
void x3_effectTestMenuRun(void);

#endif /* INCLUDE_MAIN_CHANNELTABLEDEBUG_H */
