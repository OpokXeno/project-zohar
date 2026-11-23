#ifndef FILE_PRIVATE_H

#define FILE_PRIVATE_H

#include "xgl_mc.h"
#include "main/xgl_mc.h"
#include "main/save_block.h"
#include "main/party.h"
#include "main/menu_1.h"
#include "main/e_message.h"
#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/xgl_render.h"

#include <stddef.h>

typedef struct SaveDataHead00 {
    u64 words[0x38 / 8];
    int unmodeled_38;
    int added_3c;
} SaveDataHead00;

typedef struct SaveDataBlock00 {
    u64 words[(0x163a0 - 0x40) / 8];
} SaveDataBlock00;

typedef struct SaveData00 {
    SaveDataHead00 head;
    SaveDataBlock00 block;
} SaveData00;

typedef struct SaveData01 {
    SaveDataHead00 head;
    int added_40;
    int added_44;
    byte unmodeled_48[8];
    SaveDataBlock00 block;
} SaveData01;

typedef union SaveDataVersions {
    SaveDataHeader header;
    SaveData00 version_00;
    SaveData01 version_01;
} SaveDataVersions;

/*
 * The save block (x1_SaveData, MC_SAVE_DATA_SIZE bytes) with the fields that the save screen
 * reads and writes. The offsets are those of main/save_block.h and docs/x1/save-block.md.
 * The block has no address in it, so the record is the same on every host. The staging copy
 * FileSaveData, which each slot is read into, is one of these records too.
 */
typedef struct FileSaveRecord {
    u64 version;
    u64 checksum;
    int save_count;     /* saves made with this game */
    int unit_map_count; /* saves made on map FILE_UNIT_MAP_NO */
    unsigned char unmodeled_18[0x60 - 0x18];
    XglClock date;    /* the clock reading of the save */
    XglClock elapsed; /* the play time */
    unsigned char unmodeled_70[0x10078 - 0x70];
    PartyDataPrefix party;
    unsigned char unmodeled_10200[0x10250 - 0x10200];
    short map_number;
    unsigned char chapter; /* the scenario rank, 1 to 3 */
    unsigned char unmodeled_10253[0x10718 - 0x10253];
    /* A byte of the third unit record, Shion's: her level, which a slot shows after "Shion:Lv". */
    unsigned char shion_level;
    unsigned char unmodeled_10719[0x15088 - 0x10719];
    /* The money. The original's save screen called the field play_time. */
    u64 money;
    unsigned char unmodeled_15090[0x15390 - 0x15090];
    unsigned char thumbnail[X1_SAVE_THUMBNAIL_SIZE];
    unsigned char unmodeled_16390[MC_SAVE_DATA_SIZE - 0x16390];
} FileSaveRecord;

_Static_assert(sizeof(FileSaveRecord) == MC_SAVE_DATA_SIZE, "the save block");
_Static_assert(offsetof(FileSaveRecord, version) == X1_SAVE_VERSION, "version");
_Static_assert(offsetof(FileSaveRecord, checksum) == X1_SAVE_CHECKSUM, "checksum");
_Static_assert(offsetof(FileSaveRecord, save_count) == X1_SAVE_COUNT, "save count");
_Static_assert(offsetof(FileSaveRecord, unit_map_count) == X1_SAVE_UNIT_MAP_COUNT, "unit map count");
_Static_assert(offsetof(FileSaveRecord, date) == X1_SAVE_DATE, "date");
_Static_assert(offsetof(FileSaveRecord, elapsed) == X1_SAVE_PLAY_TIME, "play time");
_Static_assert(offsetof(FileSaveRecord, party) == X1_SAVE_PARTY_STATE, "party state");
_Static_assert(offsetof(FileSaveRecord, map_number) == X1_SAVE_MAP_NO, "map number");
_Static_assert(offsetof(FileSaveRecord, chapter) == X1_SAVE_SCENARIO_RANK, "scenario rank");
_Static_assert(offsetof(FileSaveRecord, shion_level) ==
                   X1_SAVE_UNIT_RECORDS + 2 * X1_SAVE_UNIT_RECORD_SIZE + 0x14,
               "the level byte of the third unit record");
_Static_assert(offsetof(FileSaveRecord, money) == X1_SAVE_MONEY, "money");
_Static_assert(offsetof(FileSaveRecord, thumbnail) == X1_SAVE_THUMBNAIL, "thumbnail");

/* The slot table of the screen: the load progress, then one state per save slot. */
typedef struct FileObjectSystem {
    unsigned char unmodeled_00;
    unsigned char first_slot; /* the slot the list opened at */
    unsigned char load_state; /* FileObjectAllLoad's step, enum FileLoadState */
    unsigned char load_index; /* the slot it reads */
    signed char card_status[MC_SAVE_SLOT_COUNT];
    /* enum FileSlotState. PORT: by entry number: the save slots, then the placeholder entries and the
     * autosave entry (file.c's FILE_ENTRY_AUTOSAVE), which the list shows first. */
    unsigned char state[MC_SAVE_SLOT_COUNT + 5];
} FileObjectSystem;

typedef struct FileExplanation {
    unsigned char unmodeled_00[0x04];
    int color;
    unsigned char open;
    unsigned char unmodeled_09;
    short target_x;
    EMessageParam message;
} FileExplanation;

extern FileSaveRecord *x1_FileSaveData;
extern FileObjectSystem *x1_FileObjectDataSystem;

extern int x1_PartyAllPartyGet2(int *out, PartyDataPrefix *state);
extern void x1_PartyTimeDispChange(XglClock *elapsed);
extern XglClock *x1_PartyTimeUpDate(void);
extern void x1_xglClockRead(XglClock *clock);
extern void x1_MoveSlide(short *current, short *target, float rate);

#endif
