/*
 * OV02 original TU 58: 0x00a975d8..0x00a982e8 (14 functions)
 */
#include "common.h"
#include "main/runtime.h"
#include "ov02/battle_counters_dump.h"
#include "ov02/battle_counters.h"
#include "ov02/battle_text.h"
#include "main/battle_shared.h"
#include "shared.h"

#define DUMP_FILE_COUNT 50
/* Party and E.S. units of BattleCounterBody, and the frame rate counterSeconds divides by. */
#define PLAYER_COUNTER_COUNT 10
#define ES_UNIT_FIRST_ID 0xD
#define ES_COUNTER_COUNT 4
#define COUNTER_FRAME_RATE 30

void x3_systemMessageTableEnable(void);

int x3_stubReturnZeroSecondary(int value);

/* Rewinds the buffer pointers, then dumps the counter file of every number in 0..DUMP_FILE_COUNT-1 that
 * stubReturnZeroSecondary accepts. */
void x3_battleCountersDumpAll(void) {
    int i;

    x3_systemMessageTableEnable();
    for (i = 0; i < DUMP_FILE_COUNT; i++) {
        if (x3_stubReturnZeroSecondary(i) != 0) {
            x3_battleCountersDump(i);
        }
    }
}

const char x3_gEmptyEntry[8] = {0};
/* The weapon entry text of id, or the empty entry text when there is none. */
const char *x3_battleWeaponTextOrEmpty(s32 id) {
    const char *entryOrEmpty;

    entryOrEmpty = x3_battleWeaponEntryTextGet(id, 0);
    if (entryOrEmpty == 0) {
        entryOrEmpty = x3_gEmptyEntry;
    }
    return entryOrEmpty;
}

/* The armor entry text of id, or the empty entry text when there is none. */
const char *x3_battleArmorTextOrEmpty(s32 id) {
    const char *entryOrEmpty;

    entryOrEmpty = x3_battleArmorEntryTextGet(id, 0);
    if (entryOrEmpty == 0) {
        entryOrEmpty = x3_gEmptyEntry;
    }
    return entryOrEmpty;
}

/* The accessory entry text of id, or the empty entry text when there is none. */
const char *x3_battleAccessoryTextOrEmpty(s32 id) {
    const char *entryOrEmpty;

    entryOrEmpty = x3_battleAccessoryEntryTextGet(id, 0);
    if (entryOrEmpty == 0) {
        entryOrEmpty = x3_gEmptyEntry;
    }
    return entryOrEmpty;
}

/* The E.S. frame entry text of id, or the empty entry text when there is none. */
const char *x3_battleEsFrameTextOrEmpty(s32 id) {
    const char *entryOrEmpty;

    entryOrEmpty = x3_battleEsFrameEntryTextGet(id, 0);
    if (entryOrEmpty == 0) {
        entryOrEmpty = x3_gEmptyEntry;
    }
    return entryOrEmpty;
}

/* The E.S. generator entry text of id, or the empty entry text when there is none. */
const char *x3_battleEsGeneratorTextOrEmpty(s32 id) {
    const char *entryOrEmpty;

    entryOrEmpty = x3_battleEsGeneratorEntryTextGet(id, 0);
    if (entryOrEmpty == 0) {
        entryOrEmpty = x3_gEmptyEntry;
    }
    return entryOrEmpty;
}

/* The E.S. CPU entry text of id, or the empty entry text when there is none. */
const char *x3_battleEsCpuTextOrEmpty(s32 id) {
    const char *entryOrEmpty;

    entryOrEmpty = x3_battleEsCpuEntryTextGet(id, 0);
    if (entryOrEmpty == 0) {
        entryOrEmpty = x3_gEmptyEntry;
    }
    return entryOrEmpty;
}

/* The E.S. disk entry text of id, or the empty entry text when there is none. */
const char *x3_battleEsDiskTextOrEmpty(s32 id) {
    const char *entryOrEmpty;

    entryOrEmpty = x3_battleEsDiskEntryTextGet(id, 0);
    if (entryOrEmpty == 0) {
        entryOrEmpty = x3_gEmptyEntry;
    }
    return entryOrEmpty;
}

char *x3_messageTextGet(int index);

/* Message 0 gives the text "From the beginning" (はじめから), not an empty text; any other id is looked up in the
 * message table. */
char *x3_messageGetOrFromBeginning(s32 messageId) {
    char *text;

    if (messageId == 0) {
        /* JP: はじめから
         * EN: From the beginning */
        text = "\244\317\244\270\244\341\244\253\244\351";
    } else {
        text = x3_messageTextGet(messageId);
    }
    return text;
}

const char x3_gDumpFilePrefix[48] = "host0:/home/xeno3/work/testplaydata/xeno3_";
const char x3_gDumpCsvExtension[8] = "csv";

int sceWrite(int descriptor, const void *buffer, int size);

/* Writes an EUC-JP text to the file as Shift-JIS; returns 1 when all of it was written. */
s32 x3_dumpWriteText(s32 descriptor, const char *text) {
    char *shiftJis;
    s32 length;
    s32 written;

    shiftJis = x3_eucToShiftJis(text);
    length = strlen(shiftJis);
    written = sceWrite(descriptor, shiftJis, length);
    return written == strlen(shiftJis);
}

static char gDumpLine[512];
static char gDumpCell[512];
extern const char *x3_gDumpDirectory;
extern const char *x3_gDumpExtension;
extern const char x3_gDumpLineEnd[];

int sceOpen(const char *path, int flags, ...);


int sceClose(int descriptor);

/* Dumps the battle counter block to a numbered file, one sprintf line at a time. */
void x3_battleCountersDump(s32 fileNumber) {
    s32 hours;
    s32 minutes;
    s32 seconds;
    BattleCounterBlock *counterRecord;
    s32 fd;
    s32 i;

    counterRecord = x3_battleCountersGet();
    sprintf(gDumpLine, "%s%02d.%s", x3_gDumpDirectory, fileNumber, x3_gDumpExtension);
    /* 0x602: write, create and truncate; 0x1FF: the file mode. */
    fd = sceOpen(gDumpLine, 0x602, 0x1FF);
    if (fd >= 0) {
        /* JP: ゼノサーガ ＥＰ\255\267 テストプレイデータ\n\n
         * EN: Xenosaga EP III test play data */
        sprintf(gDumpLine, "\245\274\245\316\245\265\241\274\245\254 \243\305\243\320\255\267 "
                           "\245\306\245\271\245\310\245\327\245\354\245\244\245\307\241\274\245\277\n\n");
        x3_dumpWriteText(fd, gDumpLine);
        /* JP: 開始位置,%s\n
         * EN: Start position,%s */
        sprintf(gDumpLine, "\263\253\273\317\260\314\303\326,%s\n",
                x3_messageGetOrFromBeginning(counterRecord->startPosition));
        x3_dumpWriteText(fd, gDumpLine);
        /* JP: 終了位置,%s\n
         * EN: End position,%s */
        sprintf(gDumpLine, "\275\252\316\273\260\314\303\326,%s\n",
                x3_messageGetOrFromBeginning(counterRecord->endPosition));
        x3_dumpWriteText(fd, gDumpLine);
        /* JP: \n■キャラバトル\n\n
         * EN: \n■Character battles\n\n */
        sprintf(gDumpLine, "\n\242\243\245\255\245\343\245\351\245\320\245\310\245\353\n\n");
        x3_dumpWriteText(fd, gDumpLine);
        /* JP: 名前,Ｌｖ,戦闘参加数,スキル習得数,武器Ｌ,武器Ｒ,防具,リング,ブレスレット,ネックレス\n
         * EN: Name,Lv,Battles joined,Skills learned,Weapon L,Weapon R,Armor,Ring,Bracelet,Necklace\n */
        sprintf(gDumpLine,
                "\314\276\301\260,\243\314\243\366,\300\357\306\256\273\262\262\303\277\364,"
                "\245\271\245\255\245\353\275\254\306\300\277\364,\311\360\264\357\243\314,\311\360\264\357\243\322,"
                "\313\311\266\361,\245\352\245\363\245\260,\245\326\245\354\245\271\245\354\245\303\245\310,"
                "\245\315\245\303\245\257\245\354\245\271\n");
        x3_dumpWriteText(fd, gDumpLine);

        for (i = 0; i < PLAYER_COUNTER_COUNT; i++) {
            sprintf(gDumpLine, "%s,%d,%d,%d,%s,%s,%s,%s,%s,%s\n", x3_batUnitNameGet(i + 1),
                    counterRecord->body.players[i].level, counterRecord->body.players[i].battleEntryCount,
                    counterRecord->body.players[i].skillCount,
                    x3_battleWeaponTextOrEmpty(counterRecord->body.players[i].weaponLeft),
                    x3_battleWeaponTextOrEmpty(counterRecord->body.players[i].weaponRight),
                    x3_battleArmorTextOrEmpty(counterRecord->body.players[i].armor),
                    x3_battleAccessoryTextOrEmpty(counterRecord->body.players[i].accessories[0]),
                    x3_battleAccessoryTextOrEmpty(counterRecord->body.players[i].accessories[1]),
                    x3_battleAccessoryTextOrEmpty(counterRecord->body.players[i].accessories[2]));
            x3_dumpWriteText(fd, gDumpLine);
        }

        x3_battleCountersDumpMode(fd, 0);
        /* JP: \n■Ｅ．Ｓ．バトル\n\n
         * EN: \n■E.S. battles\n\n */
        sprintf(gDumpLine, "\n\242\243\243\305\241\245\243\323\241\245\245\320\245\310\245\353\n\n");
        x3_dumpWriteText(fd, gDumpLine);
        /* JP:
         * 名前,戦闘参加数,武器Ｌ,武器Ｒ,フレーム,ジェネレータ,ＣＰＵ,ディスク1,ディスク2,ディスク3,ディスク4,ディスク5,ディスク6,ディスク7,ディスク8,ディスク9,ディスク10\n
         * EN: Name,Battles joined,Weapon L,Weapon R,Frame,Generator,CPU,Disk 1,Disk 2,Disk 3,Disk 4,Disk 5,Disk 6,Disk
         * 7,Disk 8,Disk 9,Disk 10\n */
        sprintf(gDumpLine,
                "\314\276\301\260,\300\357\306\256\273\262\262\303\277\364,\311\360\264\357\243\314,"
                "\311\360\264\357\243\322,\245\325\245\354\241\274\245\340,"
                "\245\270\245\247\245\315\245\354\241\274\245\277,\243\303\243\320\243\325,"
                "\245\307\245\243\245\271\245\2571,\245\307\245\243\245\271\245\2572,\245\307\245\243\245\271\245\2573,"
                "\245\307\245\243\245\271\245\2574,\245\307\245\243\245\271\245\2575,\245\307\245\243\245\271\245\2576,"
                "\245\307\245\243\245\271\245\2577,\245\307\245\243\245\271\245\2578,\245\307\245\243\245\271\245\2579,"
                "\245\307\245\243\245\271\245\25710\n");
        x3_dumpWriteText(fd, gDumpLine);

        for (i = 0; i < ES_COUNTER_COUNT; i++) {
            sprintf(gDumpLine, "%s,%d,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s\n",
                    x3_batUnitNameGet(i + ES_UNIT_FIRST_ID), counterRecord->body.es[i].battleEntryCount,
                    x3_battleWeaponTextOrEmpty(counterRecord->body.es[i].weaponLeft),
                    x3_battleWeaponTextOrEmpty(counterRecord->body.es[i].weaponRight),
                    x3_battleEsFrameTextOrEmpty(counterRecord->body.es[i].frame),
                    x3_battleEsGeneratorTextOrEmpty(counterRecord->body.es[i].generator),
                    x3_battleEsCpuTextOrEmpty(counterRecord->body.es[i].cpu),
                    x3_battleEsDiskTextOrEmpty(counterRecord->body.es[i].disks[0]),
                    x3_battleEsDiskTextOrEmpty(counterRecord->body.es[i].disks[1]),
                    x3_battleEsDiskTextOrEmpty(counterRecord->body.es[i].disks[2]),
                    x3_battleEsDiskTextOrEmpty(counterRecord->body.es[i].disks[3]),
                    x3_battleEsDiskTextOrEmpty(counterRecord->body.es[i].disks[4]),
                    x3_battleEsDiskTextOrEmpty(counterRecord->body.es[i].disks[5]),
                    x3_battleEsDiskTextOrEmpty(counterRecord->body.es[i].disks[6]),
                    x3_battleEsDiskTextOrEmpty(counterRecord->body.es[i].disks[7]),
                    x3_battleEsDiskTextOrEmpty(counterRecord->body.es[i].disks[8]),
                    x3_battleEsDiskTextOrEmpty(counterRecord->body.es[i].disks[9]));
            x3_dumpWriteText(fd, gDumpLine);
        }

        x3_battleCountersDumpMode(fd, 1);
        /* JP: \n■全体\n\n
         * EN: \n■Overall\n\n */
        sprintf(gDumpLine, "\n\242\243\301\264\302\316\n\n");
        x3_dumpWriteText(fd, gDumpLine);

        x3_splitSecondsToHms(counterRecord->playTime, &hours, &minutes, &seconds);
        /* JP: プレイ時間,%d:%d:%d\n
         * EN: Play time,%d:%d:%d\n */
        sprintf(gDumpLine, "\245\327\245\354\245\244\273\376\264\326,%d:%d:%d\n", hours, minutes, seconds);
        x3_dumpWriteText(fd, gDumpLine);
        /* JP: エンカウント数,%d\n
         * EN: Encounters,%d\n */
        sprintf(gDumpLine, "\245\250\245\363\245\253\245\246\245\363\245\310\277\364,%d\n", counterRecord->battleCount);
        x3_dumpWriteText(fd, gDumpLine);
        /* JP: 逃亡数,%d\n
         * EN: Escapes,%d\n */
        sprintf(gDumpLine, "\306\250\313\264\277\364,%d\n", counterRecord->escapeCount);
        x3_dumpWriteText(fd, gDumpLine);
        /* JP: 金,%d\n
         * EN: Money,%d\n */
        sprintf(gDumpLine, "\266\342,%d\n", counterRecord->gold);
        x3_dumpWriteText(fd, gDumpLine);
        /* JP: セグメント数,%d\n
         * EN: Segments,%d\n */
        sprintf(gDumpLine, "\245\273\245\260\245\341\245\363\245\310\277\364,%d\n", counterRecord->segmentCount);
        x3_dumpWriteText(fd, gDumpLine);
        /* JP: ブースト使用数,%d\n
         * EN: Boost uses,%d\n */
        sprintf(gDumpLine, "\245\326\241\274\245\271\245\310\273\310\315\321\277\364,%d\n", counterRecord->boostCount);
        x3_dumpWriteText(fd, gDumpLine);
        /* JP: チャージ使用数,%d\n
         * EN: Charge uses,%d\n */
        sprintf(gDumpLine, "\245\301\245\343\241\274\245\270\273\310\315\321\277\364,%d\n", counterRecord->chargeCount);
        x3_dumpWriteText(fd, gDumpLine);
        /* JP: \nID,■アーツ使用回数,,,■エーテル使用回数,,,■必殺技使用回数\n
         * EN: \nID,Arts uses,,,Ether uses,,,Special move uses\n */
        sprintf(gDumpLine, "\nID,\242\243\245\242\241\274\245\304\273\310\315\321\262\363\277\364,,,"
                           "\242\243\245\250\241\274\245\306\245\353\273\310\315\321\262\363\277\364,,,"
                           "\242\243\311\254\273\246\265\273\273\310\315\321\262\363\277\364\n");
        x3_dumpWriteText(fd, gDumpLine);

        for (i = 0; i < ITEM_NUMBER_COUNT; i++) {
            sprintf(gDumpLine, "%d,", i + 1);
            if (i < ITEM_NUMBER_COUNT && (counterRecord->body.artsUses[i] & BATTLE_COUNTER_OWNED_FLAG)) {
                sprintf(gDumpCell, "%s,%d,,", x3_battleArtsEntryTextGet(i + 1, 0),
                        counterRecord->body.artsUses[i] & BATTLE_COUNTER_USE_MASK);
            } else {
                sprintf(gDumpCell, ",,,");
            }
            strcat(gDumpLine, gDumpCell);
            if (i < SLOT_NUMBER_COUNT && (counterRecord->body.etherUses[i] & BATTLE_COUNTER_OWNED_FLAG)) {
                sprintf(gDumpCell, "%s,%d,,", x3_battleEtherEntryTextGet(i + 1, 0),
                        counterRecord->body.etherUses[i] & BATTLE_COUNTER_USE_MASK);
            } else {
                sprintf(gDumpCell, ",,,");
            }
            strcat(gDumpLine, gDumpCell);
            if (i < ACTION_KEY_NUMBER_COUNT && (counterRecord->body.specialUses[i] & BATTLE_COUNTER_OWNED_FLAG)) {
                sprintf(gDumpCell, "%s,%d,,", x3_battleSpecialEntryTextGet(i + 1, 0),
                        counterRecord->body.specialUses[i] & BATTLE_COUNTER_USE_MASK);
            } else {
                sprintf(gDumpCell, ",,,");
            }
            strcat(gDumpLine, gDumpCell);
            strcat(gDumpLine, x3_gDumpLineEnd);
            x3_dumpWriteText(fd, gDumpLine);
        }

        sceClose(fd);
    }
}

const char x3_gDumpLineEnd[8] = "\n";

/* Frames to seconds at the given frame rate. */
static inline s32 counterSeconds(s32 frames, s32 rate) {
    return frames / rate;
}

/* Writes the average time and turns of mode slot, then the same for its boss battles. */
void x3_battleCountersDumpMode(s32 fileDescriptor, s32 modeSlot) {
    s32 hours;
    s32 minutes;
    s32 seconds;
    BattleCounterBlock *counterRecord;
    s32 averageValue;
    s32 averageTurns;

    counterRecord = x3_battleCountersGet();
    averageValue = counterSeconds(counterRecord->body.modes[modeSlot].frames, COUNTER_FRAME_RATE);
    if (counterRecord->body.modes[modeSlot].count > 0) {
        averageValue /= counterRecord->body.modes[modeSlot].count;
    }
    x3_splitSecondsToHms(averageValue, &hours, &minutes, &seconds);
    /* JP: \n平均戦闘時間,%d:%d:%d\n
     * EN: \nAverage battle time,%d:%d:%d\n */
    sprintf(gDumpLine, "\n\312\277\266\321\300\357\306\256\273\376\264\326,%d:%d:%d\n", hours, minutes, seconds);
    x3_dumpWriteText(fileDescriptor, gDumpLine);
    averageValue = counterSeconds(counterRecord->body.modes[modeSlot].bossFrames, COUNTER_FRAME_RATE);
    if (counterRecord->body.modes[modeSlot].bossCount > 0) {
        averageValue /= counterRecord->body.modes[modeSlot].bossCount;
    }
    x3_splitSecondsToHms(averageValue, &hours, &minutes, &seconds);
    /* JP: ボス平均戦闘時間,%d:%d:%d\n
     * EN: Boss average battle time,%d:%d:%d\n */
    sprintf(gDumpLine, "\245\334\245\271\312\277\266\321\300\357\306\256\273\376\264\326,%d:%d:%d\n", hours, minutes,
            seconds);
    x3_dumpWriteText(fileDescriptor, gDumpLine);
    averageTurns = counterRecord->body.modes[modeSlot].turns;
    if (counterRecord->body.modes[modeSlot].count > 0) {
        averageTurns /= counterRecord->body.modes[modeSlot].count;
    }
    /* JP: 平均戦闘ターン数,%d\n
     * EN: Average battle turns,%d\n */
    sprintf(gDumpLine, "\312\277\266\321\300\357\306\256\245\277\241\274\245\363\277\364,%d\n", averageTurns);
    x3_dumpWriteText(fileDescriptor, gDumpLine);
    averageValue = counterRecord->body.modes[modeSlot].bossTurns;
    if (counterRecord->body.modes[modeSlot].bossCount > 0) {
        averageValue /= counterRecord->body.modes[modeSlot].bossCount;
    }
    /* JP: ボス平均戦闘ターン数,%d\n
     * EN: Boss average battle turns,%d\n */
    sprintf(gDumpLine, "\245\334\245\271\312\277\266\321\300\357\306\256\245\277\241\274\245\363\277\364,%d\n",
            averageValue);
    x3_dumpWriteText(fileDescriptor, gDumpLine);
}

/* Splits a count of seconds into hours, minutes and seconds (SECONDS_PER_HOUR and SECONDS_PER_MINUTE). */
void x3_splitSecondsToHms(s32 total_seconds, s32 *hours, s32 *minutes, s32 *seconds) {
    s32 remaining_seconds;
    s32 remaining_minutes_seconds;
    s32 seconds_part;
    s32 minutes_part;
    s32 hours_part;

    remaining_seconds = total_seconds;
    hours_part = remaining_seconds / SECONDS_PER_HOUR;
    *hours = hours_part;
    remaining_minutes_seconds = remaining_seconds - (hours_part * SECONDS_PER_HOUR);
    minutes_part = remaining_minutes_seconds / SECONDS_PER_MINUTE;
    *minutes = minutes_part;
    seconds_part = remaining_minutes_seconds - (minutes_part * SECONDS_PER_MINUTE);
    *seconds = seconds_part;
}

/* The EUC-JP single shift 2 byte, which introduces a half-width katakana. */
#define EUC_SS2 0x8E

static u8 gShiftJisBuffer[512];

/* Converts an EUC-JP string to Shift-JIS in gShiftJisBuffer: EUC_SS2 introduces a half-width katakana (one byte),
 * a byte of 0x01..0x7E is ASCII, and any other byte starts a two-byte JIS character whose lead and trail bytes are
 * computed with the constants of the JIS to Shift-JIS formula (kept as written). */
char *x3_eucToShiftJis(const char *text) {
    const u8 *eucSource = (const u8 *)text;
    int length;
    int inPos;
    int outPos;

    length = strlen(text);
    outPos = 0;
    inPos = 0;
    while (inPos < length) {
        if (eucSource[inPos] == EUC_SS2) {
            gShiftJisBuffer[outPos] = eucSource[inPos + 1];
            inPos += 2;
            outPos += 1;
        } else if (eucSource[inPos] >= 1 && eucSource[inPos] <= 0x7E) {
            gShiftJisBuffer[outPos] = eucSource[inPos];
            inPos += 1;
            outPos += 1;
        } else {
            if (eucSource[inPos] < 0xDF) {
                gShiftJisBuffer[outPos] = ((eucSource[inPos] + 1) >> 1) + 0x30;
            } else {
                gShiftJisBuffer[outPos] = ((eucSource[inPos] + 1) >> 1) + 0x70;
            }
            if (eucSource[inPos] % 2 == 1) {
                gShiftJisBuffer[outPos + 1] = eucSource[inPos + 1] + 0x9F;
                if (gShiftJisBuffer[outPos + 1] >= 0x7F) {
                    gShiftJisBuffer[outPos + 1]++;
                }
            } else {
                gShiftJisBuffer[outPos + 1] = eucSource[inPos + 1] + 0xFE;
            }
            inPos += 2;
            outPos += 2;
        }
    }
    gShiftJisBuffer[outPos] = 0;
    return (char *)gShiftJisBuffer;
}

const char *x3_gDumpDirectory = x3_gDumpFilePrefix;
const char *x3_gDumpExtension = x3_gDumpCsvExtension;

/* .bss: the uninitialized data of this file, in address order. */
static u8 gShiftJisBuffer[512];
static char gDumpLine[512];
static char gDumpCell[512];
