/*
 * TU-local declarations of ov01/tu013 (src/ov01/snd.c).
 */

#ifndef SRC_OV01_SND_H
#define SRC_OV01_SND_H

#include "shared.h"
#include "ov01/obj.h"
#include "ov01/calc.h"
#include "ov01/snd.h"

/*
 * Sound-effect type: picks a unit's sound file name in dataSndSeNameGet and tags a loaded
 * bank with its 1-based index. Type 0 names the unit's base file. 3 to 5 are the banks of the
 * weapons of an A.G.W.S. (weaponId[seType - 3]) and of the techniques of an enemy
 * (normalTechniqueId[seType - 3]). Party members name their banks with the suffix table:
 * 4 is "_AT2" and 23 "_CV".
 */
typedef enum SndSeType {
    SND_SE_TYPE_NONE = 0,           /* no bank loaded: rejected by sndSeRegChk */
    SND_SE_TYPE_BASE = 0,           /* the name request for the base bank file */
    SND_SE_TYPE_SLOT_FIRST = 3,     /* first per-slot bank */
    SND_SE_TYPE_AT2 = 4,            /* player character "_AT2" */
    SND_SE_TYPE_SLOT_LAST = 5,      /* last per-slot bank */
    SND_SE_TYPE_CV = 23,            /* player character "_CV" */
    SND_SE_TYPE_STED_BTST = 0x18,   /* battle-start voice, btst table (entryPhase31) */
    SND_SE_TYPE_STED_BTED = 0x19,   /* battle-end voice, bted table (entryPhase51) */
    SND_SE_TYPE_EFFECT_FIRST = 0x1A /* from here up, seType - this names an effect */
} SndSeType;

/* Sound-effect registration layout: SND_SE_REG_COUNT slots, the first
 * SND_SE_REG_HALF serving character ids below SND_SE_REG_SPLIT_ID and the rest
 * the others; each slot holds SND_SE_BANK_COUNT banks. */
#define SND_SE_REG_COUNT 6
#define SND_SE_REG_HALF 3
#define SND_SE_REG_SPLIT_ID 0x21
#define SND_SE_BANK_COUNT 5

/*
 * The load of one battle sound container: its type, the block it was read into (its own
 * allocation of the game memory, sized to the file rounded up to whole CD sectors, null while
 * none is loaded), that size and the file's own size.
 */
typedef struct {
    SndSeType seType; /* the resolved type; SND_SE_TYPE_NONE on lookup failure */
    void *dest;
    int size;
    int fileSize;
} SndSeLoadWork;

/*
 * One sound bank of a registration: the load of its container, then its "sed" and "swd"
 * blocks inside a loaded container (dataSndSeLoad2, dataSndSeRegLoad2), which sndSeTrans
 * checks and sends to the sound driver.
 */
typedef struct {
    SndSeLoadWork work;
    void *sed;
    void *swd;
} SndSeRegBank;

/* One sound registration: the character id it serves, then its five banks. */
typedef struct {
    int id;
    SndSeRegBank bank[SND_SE_BANK_COUNT];
} SndSeRegDat;

/*
 * A battle sound container (data\yamamoto\snd\sed\*.bin) is disc layout: little-endian
 * words, the number of offset words, the file size, then one pair of offsets per bank, the
 * "seds" block and the "swdm" block, from the file start. snd.c reads it through accessors
 * that add the base and check the offsets against the loaded size.
 */
#define SND_CONTAINER_COUNT_WORD 0x00
#define SND_CONTAINER_SIZE_WORD 0x04
#define SND_CONTAINER_OFFSETS 0x08

extern int x1_dataNormIdxGet(BattleUnit *unit, int seType);

/*
 * The deferred sound-effect object sndSeTransPlay allocates and sndSeTransPlayObj plays back
 * once the sound driver has the bank: the unit, the sound-effect id and the sound number.
 * They follow the owner and exec words of the object task node, which this task leaves
 * as the pool cleared them: objExec2 visits every task of the pool and calls a nonzero exec.
 */
typedef struct {
    ObjectTaskNode node;
    BattleUnit *unit;
    int seId;
    int pan;
} SndSePlayTask;

/* The object task pool's slots are 0x80 bytes (src/ov01/obj.h). */
#define SND_OBJECT_TASK_BYTES 0x80
_Static_assert(sizeof(SndSePlayTask) <= SND_OBJECT_TASK_BYTES, "the play task fits a task slot");

/* The object task pool (src/ov01/obj.c): a node whose scheduler callback is callback. */
ObjectTask *x1_objEntryPure(int (*callback)(XglTaskPrefix *task));

/*
 * The loaded battle music: the set number, the normal sequence, the alternate sequence (the
 * victory jingle, null for a set without one) and the wave bank, each in its own block of the
 * game memory, with the sizes rounded up to whole CD sectors.
 */
typedef struct {
    int mode;
    void *smdNormal;
    void *smdAlt;
    void *swd;
    int smdSize;
    int smdAltSize;
    int swdSize;
} SndMuData;

extern SndMuData x1_sndMuDat;

/* Nonzero while a transfer to the sound memory is still running (src/main/ssd_1.c). */
extern int x1_SsdSpuDmaCompleted(int wait);
extern void x1_SsdCheckSpuMemory(int value);

extern void x1_xglSoundSendSmd(void *smd);
/* Returns the bank id it also stores into the swd header (0xffff when none). */
extern int x1_xglSoundSendSwd(void *swd, int bank);
extern int x1_xglSoundSendSed(void *sed, int bank);
extern void x1_xglSoundSendEffect(void *swd, void *sed, int bank);
extern void x1_xglSoundSequenceNormal(int volume);
extern void x1_xglSoundSequenceFadeOut(int time);
extern void x1_xglSoundSequenceNormal3(int channel, int volume, int time);

int x1_sndMuPlay(void);
int x1_sndBankGet(BattleUnit *unit, int id);

#endif /* SRC_OV01_SND_H */
