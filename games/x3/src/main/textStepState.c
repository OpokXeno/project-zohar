#include "common.h"
#include "main/textStepState.h"

void x3_textAgeWindow(void *);

/* Per-frame state update of one text step (TextStep viewed as TextTag): runs the steps its status word (tagFlags)
 * selects (countdown, frame advance, timer, progress), then the wait state, pad input and completion checks. */
void x3_textStepStateUpdate(TextTag *tag) {
    extern void x3_textStepHoldCountdown(TextTag *);
    extern void x3_textStepFlashFrameAdvance(TextTag *);
    extern void x3_textStepOpenTimerAdvance(TextTag *);
    extern void x3_textStepCloseTimerTick(TextTag *);
    extern void x3_textStepChangeProgressAdvance(TextTag *);
    extern void x3_textStepUpdateWaitState(TextTag *);
    extern void x3_textStepPollPadInput(TextTag *);
    extern void x3_textStepSkipAll(TextTag *);
    extern void x3_textStepCompletionCheck(TextTag *);
    extern void x3_textStepTryResolveWait(TextTag *);

    tag->statusBits &= ~0x100;
    x3_textAgeWindow(&tag->bufferHead);
    if (tag->statusBits & 0x80) {
        x3_textStepHoldCountdown(tag);
    }
    if (tag->statusBits & 0x200) {
        x3_textStepFlashFrameAdvance(tag);
    }
    if (tag->statusBits & 0x2) {
        x3_textStepOpenTimerAdvance(tag);
    }
    if (tag->statusBits & 0x4) {
        x3_textStepCloseTimerTick(tag);
    }
    if (tag->statusBits & 0x10) {
        x3_textStepChangeProgressAdvance(tag);
    }
    if (tag->statusBits & 0x16) {
        return;
    }
    x3_textStepUpdateWaitState(tag);
    if (tag->statusBits & 0x10) {
        return;
    }
    x3_textStepPollPadInput(tag);
    if (tag->textFlags & 0x10) {
        x3_textStepSkipAll(tag);
    }
    x3_textStepCompletionCheck(tag);
    if (tag->statusBits & 0x96) {
        return;
    }
    if (tag->statusBits & 0x400) {
        x3_textStepTryResolveWait(tag);
    }
}

typedef unsigned short u16;

/* Port 0 of PadData (the controller record of xgl_pad.c; include/main/xgl_pad.h has the full layout). */
typedef struct PadPort {
    u8 unk_00[0x28];
    u16 held;    /* 0x28 */
    u16 pressed; /* 0x2A */
} PadPort;

extern PadPort x3_PadData[2];
extern u16 gPadDataPressed[];

/* Counts ticksLeft down by one per frame (adding 0xFF wraps the byte by -1); once it is already zero,
 * flag 0x80 clears. */
void x3_textStepHoldCountdown(TextTag *tag) {
    unsigned int ticks;
    ticks = tag->ticksLeft;
    if (ticks != 0) {
        tag->ticksLeft = ticks + 0xFF;
        return;
    }
    tag->statusBits &= ~0x80;
}

/* Counts the frames of the flash after the balloon opened; at 12 frames flag 0x200 clears. */
void x3_textStepFlashFrameAdvance(TextTag *tag) {
    tag->frameCount = tag->frameCount + 1;
    if (tag->frameCount >= 0xC) {
        tag->statusBits &= ~0x200;
    }
}

f32 x3_textStepAdvanceRate();

/* Advances the timer by one frame step. At 1.0 the timer stops; with input bit 0x1 and no
 * flags 0x60 the frame counter (flag 0x200) starts from zero. */
void x3_textStepOpenTimerAdvance(TextTag *tag) {
    f32 updatedTimer;

    updatedTimer = tag->openTimer + x3_textStepAdvanceRate();
    tag->openTimer = updatedTimer;
    if (updatedTimer < 1.0f) {
        return;
    }
    if (tag->textFlags & 0x1) {
        if (!(tag->statusBits & 0x60)) {
            tag->statusBits |= 0x200;
            tag->frameCount = 0;
        }
    }
    tag->openTimer = 1.0f;
    tag->statusBits &= ~0x62;
}

s32 x3_stepStateResetToPending(void *);

/* Counts timer down by one step of textStepAdvanceRate(); once it is no longer above zero, the timer
 * stops at 0, flags 0x64 clear and the step state goes back to pending. */
void x3_textStepCloseTimerTick(TextTag *tag) {
    f32 remaining;

    remaining = tag->openTimer - x3_textStepAdvanceRate();
    tag->openTimer = remaining;
    if (!(remaining > 0.0f)) {
        tag->openTimer = 0.0f;
        tag->statusBits &= ~0x64;
        x3_stepStateResetToPending(tag);
    }
}

/* Adds one step of textStepAdvanceRate() to progress, clamped at 1.0; reaching 1.0 clears flag 0x10. */
void x3_textStepChangeProgressAdvance(TextTag *tag) {
    f32 progress;

    progress = tag->progress + x3_textStepAdvanceRate();
    tag->progress = progress;
    if (!(progress < 1.0f)) {
        tag->progress = 1.0f;
        tag->statusBits &= ~0x10;
    }
}

s32 x3_textStepStartPageChange();

/* At the end of the text (read and write cursors equal, no buffered head, the byte at readCursor not NUL): input bit
 * 0x4 syncs the window and marks the step started; bit 0x8 does the same while pad button 0x20 is pressed, otherwise it
 * sets flag 0x100. */
void x3_textStepUpdateWaitState(TextTag *tag) {
    extern s32 x3_stepStateSyncWindow();
    s32 updatedFlags;
    s32 *updatedFlagsPointer;

    if (tag->cursor == tag->windowEnd && tag->bufferHead == 0 && *tag->cursor != 0) {
        if (tag->textFlags & 4) {
            x3_stepStateSyncWindow(tag);
            x3_textStepStartPageChange(tag, 0);
        }
        if (tag->textFlags & 8) {
            if (!(!(gPadDataPressed[0] & 0x20))) {
                x3_stepStateSyncWindow(tag);
                x3_textStepStartPageChange(tag, 0);
            } else {
                /* kept: the flags go through a pointer, the compiled code keeps the local in memory */
                updatedFlags = tag->statusBits | 0x100;
                updatedFlagsPointer = &updatedFlags;
                tag->statusBits = *updatedFlagsPointer;
            }
        }
    }
}

/* Picks the step mode from the pad: with input bit 0x8, pressed button 0x20 gives mode 2, held 0x20 gives
 * mode 1, otherwise mode 0; without bit 0x8 the mode is 0. */
void x3_textStepPollPadInput(TextTag *tag) {
    extern s32 x3_stepStateAdvanceText();
    if (tag->textFlags & 8) {
        if (x3_PadData[0].pressed & 0x20) {
            x3_stepStateAdvanceText(tag, 2);
            return;
        }
        if (x3_PadData[0].held & 0x20) {
            x3_stepStateAdvanceText(tag, 1);
            return;
        }
        x3_stepStateAdvanceText(tag, 0);
        return;
    }
    x3_stepStateAdvanceText(tag, 0);
}

/* While pad button 0x40 (CROSS) is pressed, skips to the end of the message: clears unk_62 and advances the text (mode
 * 0) until the write cursor stops moving, syncing the window after each non-NUL byte. */
void x3_textStepSkipAll(TextTag *tag) {
    extern s32 x3_stepStateSyncWindow(void *);
    extern s32 x3_stepStateAdvanceText(void *, s32);
    s8 *previousNode;

    if (gPadDataPressed[0] & 0x40) {
        tag->unk_62 = 0;
        do {
            previousNode = tag->windowEnd;
            x3_stepStateAdvanceText(tag, 0);
            if (*tag->windowEnd != 0) {
                x3_stepStateSyncWindow(tag);
            }
        } while (previousNode != tag->windowEnd);
    }
}

/* Completion check: when the read and write cursors are at the end of the text, flags 0x400
 * are set for the input handling the text step selects and flag 0x100 is always set. */
void x3_textStepCompletionCheck(TextTag *tag) {
    if (tag->cursor != tag->windowEnd || tag->bufferHead != 0 || *tag->cursor != 0) {
        return;
    }
    if (tag->textFlags & 0x4) {
        tag->statusBits |= 0x400;
    }
    if (tag->textFlags & 0x8) {
        if (gPadDataPressed[0] & 0x20) {
            tag->statusBits |= 0x400;
        }
    }
    if (tag->textFlags & 0x10) {
        if (gPadDataPressed[0] & 0x40) {
            tag->statusBits |= 0x400;
        }
    }
    tag->statusBits |= 0x100;
}

s32 x3_textStepCloseWhenHeld(void *);
s32 stringFindSubstring(s32, s32 *);

/* If stringFindSubstring(unk_4C, "<f") finds nothing, updates the hold state; otherwise sets flag 0x800. */
void x3_textStepTryResolveWait(TextTag *tag) {
    if (stringFindSubstring(tag->unk_4C, "<f") == 0) {
        x3_textStepCloseWhenHeld(tag);
        return;
    }
    tag->statusBits |= 0x800;
}
