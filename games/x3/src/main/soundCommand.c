#include "common.h"
#include "shared.h"
#include "main/sound_driver.h"
#include "main/soundCommand.h"
#include "main/xc_decode.h"

/* The music queue: a command ring (sSoundCommandRing) for ADX slot 0 with 32 records, written at sSoundRingWriteIndex,
 * read at sSoundRingReadIndex, pending count sSoundRingCount. */
#define SOUND_RING_SIZE 0x20

/* Opcodes of struct SoundCommand. */
#define SOUND_CMD_STOP 0
#define SOUND_CMD_START 1
#define SOUND_CMD_PAUSE 2
#define SOUND_CMD_RESUME 3
#define SOUND_CMD_VOLUME 4

/* Driver state flags (sSoundStateFlags). */
#define SOUND_STATE_PLAYING 0x1
#define SOUND_STATE_PAUSED 0x2
#define SOUND_STATE_WAITING 0x4

/* Ticks per volume command: the wait (sSoundVolumeWaitTicks) is SOUND_VOLUME_TICKS / fadeStep frames. */
#define SOUND_VOLUME_TICKS 0x80

/* Used when musicQueuePlay / musicQueueFadeStop / musicQueueResume get a negative argument. */
#define SOUND_DEFAULT_LEVEL 0x7F
#define SOUND_DEFAULT_FADE_STEP 2

/* A command record for musicQueuePush: the opcode, then two 16-bit parameters. */
struct SoundCommand {
    /* 0x0 */ s32 opcode;
    union {
        struct {
            /* 0x4 */ s16 level;
            /* 0x6 */ s16 fadeStep; /* the fade step of a volume command */
        };
        /* 0x4 */ const char *entry; /* both halves written as one word (musicQueuePlay stores the lookup this way) */
    };
};

static s16 sSoundRingWriteIndex;
static s16 sSoundRingReadIndex;
static s16 sSoundRingCount;
static s16 sSoundStateFlags;
static struct SoundCommand sSoundCommandRing[SOUND_RING_SIZE];

/* Appends one command record to the 32-entry ring at sSoundCommandRing (write index sSoundRingWriteIndex, count
   sSoundRingCount). Returns 1 when stored, 0 when the ring is full. */
s32 x3_musicQueuePush(struct SoundCommand *command) {
    if (sSoundRingCount >= SOUND_RING_SIZE) {
        return 0;
    }
    sSoundCommandRing[sSoundRingWriteIndex] = *command;
    sSoundRingCount++;
    sSoundRingWriteIndex = (s16)(sSoundRingWriteIndex + 1) % SOUND_RING_SIZE;
    return 1;
}

typedef unsigned char u8;
typedef unsigned short u16;

/* Returns the number of commands waiting in the ring (sSoundRingCount). */
s16 x3_musicQueueCountGet(void) {
    return sSoundRingCount;
}

static s32 sSoundPlayingKey;
static s32 sSoundPlayingLevel;
static s32 sSoundVolumeWaitTicks;

/* Clears the command ring, the ring indexes, the state flags, the playing key and level and the volume wait, then
 * resets the slots. */
void x3_musicQueueReset(void) {
    memset(sSoundCommandRing, 0, sizeof(sSoundCommandRing));
    sSoundRingWriteIndex = 0;
    sSoundRingReadIndex = 0;
    sSoundRingCount = 0;
    sSoundStateFlags = 0;
    sSoundPlayingKey = 0;
    sSoundPlayingLevel = 0;
    sSoundVolumeWaitTicks = 0;
    x3_soundSlotsReset();
}

/* Clears the ring indexes, the count, the state flags and the playing key, then stops slot 0 (the ring contents stay).
 */
void x3_musicQueueClear(void) {
    sSoundRingWriteIndex = 0;
    sSoundRingReadIndex = 0;
    sSoundRingCount = 0;
    sSoundStateFlags = 0;
    sSoundPlayingKey = 0;
    x3_soundSlotStop(0);
}

/* Per-frame step of the music queue (ADX slot 0): while a volume change is waiting, counts its timer down;
   otherwise executes queued commands until the ring is empty or a command starts a wait. */
void x3_musicQueueUpdate(void) {
    struct SoundCommand *queuedCommand;

    if (sSoundStateFlags & SOUND_STATE_WAITING) {
        if (--sSoundVolumeWaitTicks <= 0) {
            sSoundVolumeWaitTicks = 0;
            sSoundStateFlags = sSoundStateFlags & ~SOUND_STATE_WAITING;
        }
    } else {
        while (sSoundRingCount != 0) {
            sSoundRingCount--;
            queuedCommand = &sSoundCommandRing[sSoundRingReadIndex];
            sSoundRingReadIndex = (s16)(sSoundRingReadIndex + 1) % SOUND_RING_SIZE;
            switch (queuedCommand->opcode) {
            case SOUND_CMD_STOP:
                sSoundStateFlags = 0;
                x3_soundSlotStop(0);
                break;
            case SOUND_CMD_START:
                /* the start command carries a 32-bit entry in the two parameter halves */
                x3_soundSlotStartNumbered(0, queuedCommand->entry);
                sSoundStateFlags = sSoundStateFlags | SOUND_STATE_PLAYING;
                break;
            case SOUND_CMD_PAUSE:
                x3_soundSlotSetPause(0, 1);
                sSoundStateFlags = sSoundStateFlags | SOUND_STATE_PAUSED;
                break;
            case SOUND_CMD_RESUME:
                x3_soundSlotSetPause(0, 0);
                sSoundStateFlags = sSoundStateFlags & ~SOUND_STATE_PAUSED;
                break;
            case SOUND_CMD_VOLUME:
                if (queuedCommand->fadeStep == 0) {
                    sSoundVolumeWaitTicks = 0;
                    x3_soundSlotSetVolume(0, queuedCommand->level, queuedCommand->fadeStep);
                    sSoundStateFlags = sSoundStateFlags & ~SOUND_STATE_WAITING;
                } else {
                    sSoundVolumeWaitTicks = SOUND_VOLUME_TICKS / queuedCommand->fadeStep;
                    x3_soundSlotSetVolume(0, queuedCommand->level, queuedCommand->fadeStep);
                    sSoundStateFlags = sSoundStateFlags | SOUND_STATE_WAITING;
                }
                break;
            }
            if (sSoundStateFlags & SOUND_STATE_WAITING) {
                break;
            }
        }
    }
}

/* Plays a music key on ADX slot 0 through the command ring. Key 0, or a key the lookup cannot resolve, only fades the
   playing sound out and stops it; the playing key only changes the level; any other key fades the old sound out, starts
   the new one and fades it in. Negative levels and steps use the defaults. */
int x3_musicQueuePlay(int key, int level, int fadeOutStep, int fadeInStep) {
    struct SoundCommand command;
    const char *entryName;

    if (level < 0) {
        level = SOUND_DEFAULT_LEVEL;
    }
    if (fadeOutStep < 0) {
        fadeOutStep = SOUND_DEFAULT_FADE_STEP;
    }
    if (fadeInStep < 0) {
        fadeInStep = SOUND_DEFAULT_FADE_STEP;
    }
    if (key != 0) {
        entryName = x3_xcKeyRecordName(key);
        if (entryName == 0) {
            key = 0;
        }
    }
    if (key == 0) {
        command.opcode = SOUND_CMD_VOLUME;
        command.level = 0;
        command.fadeStep = fadeOutStep;
        sSoundPlayingKey = 0;
        x3_musicQueuePush(&command);
        command.opcode = SOUND_CMD_STOP;
        x3_musicQueuePush(&command);
        return 1;
    }
    if (key == sSoundPlayingKey) {
        sSoundPlayingLevel = level;
        command.opcode = SOUND_CMD_VOLUME;
        command.level = level;
        command.fadeStep = fadeInStep;
        x3_musicQueuePush(&command);
        return 1;
    }
    command.opcode = SOUND_CMD_VOLUME;
    command.level = 0;
    command.fadeStep = fadeOutStep;
    x3_musicQueuePush(&command);
    command.opcode = SOUND_CMD_START;
    command.entry = entryName;
    x3_musicQueuePush(&command);
    command.opcode = SOUND_CMD_VOLUME;
    command.fadeStep = fadeInStep;
    command.level = level;
    x3_musicQueuePush(&command);
    sSoundPlayingKey = key;
    sSoundPlayingLevel = level;
    return 1;
}

/* Queues a volume fade to 0 (default fade step when negative), then stop. */
int x3_musicQueueFadeStop(int fadeStep) {
    struct SoundCommand command;
    sSoundPlayingKey = 0;
    if (fadeStep < 0) {
        fadeStep = SOUND_DEFAULT_FADE_STEP;
    }
    command.opcode = SOUND_CMD_VOLUME;
    command.level = 0;
    command.fadeStep = fadeStep;
    x3_musicQueuePush(&command);
    command.opcode = SOUND_CMD_STOP;
    x3_musicQueuePush(&command);
    return 1;
}

/* Queues SOUND_CMD_PAUSE on the music queue. */
s32 x3_musicQueuePause(void) {
    struct SoundCommand command;

    command.opcode = SOUND_CMD_PAUSE;
    x3_musicQueuePush(&command);
    return 1;
}

/* Restarts the volume: zero at once, a resume, then a fade to the playing level (sSoundPlayingLevel) with the requested
   step; a negative step uses SOUND_DEFAULT_FADE_STEP. */
s32 x3_musicQueueResume(s32 requestedMode) {
    struct SoundCommand command;
    s32 fadeStep;

    fadeStep = requestedMode;
    if (fadeStep < 0) {
        /* kept: the test on requestedMode stays; removing it changes the emitted code. */
        if (requestedMode) {
            fadeStep = SOUND_DEFAULT_FADE_STEP;
        } else {
            fadeStep = SOUND_DEFAULT_FADE_STEP;
        }
    }
    command.opcode = SOUND_CMD_VOLUME;
    command.level = 0;
    command.fadeStep = 0;
    x3_musicQueuePush(&command);
    command.opcode = SOUND_CMD_RESUME;
    x3_musicQueuePush(&command);
    command.opcode = SOUND_CMD_VOLUME;
    command.fadeStep = fadeStep;
    command.level = sSoundPlayingLevel;
    x3_musicQueuePush(&command);
    return 1;
}

/* .bss/.sbss, autobss: the uninitialized data of this file, in address order. */
static s16 sSoundRingWriteIndex;
static s16 sSoundRingReadIndex;
static s16 sSoundRingCount;
static s16 sSoundStateFlags;
static s32 sSoundPlayingKey;
static s32 sSoundPlayingLevel;
static s32 sSoundVolumeWaitTicks;
static struct SoundCommand sSoundCommandRing[SOUND_RING_SIZE];
u64 x3_gEffectScratchBuffer[162];
