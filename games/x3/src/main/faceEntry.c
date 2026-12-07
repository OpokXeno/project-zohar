#include "common.h"

typedef unsigned char u8;

typedef signed char s8;

typedef float f32;

typedef union FaceEntryWord {
    int i;
    f32 f;
} FaceEntryWord;

/* Face entry of an event message window (its face picture is drawn by facePictureDraw): type byte at +0x02
   (0 bright, 1 dimmed), enable flag at +0x03, scale at +0x0C. */
typedef struct FaceEntry {
    u8 unk_00[0x02];
    s8 type;
    s8 enableFlag;
    int *unk_04;
    int *unk_08;
    f32 scale;
    FaceEntryWord unk_10;
} FaceEntry;

/* Stores the type byte (+0x02) of a face entry (0 bright, 1 dimmed). */
void x3_faceEntrySetType(FaceEntry *entry, s8 type) {
    entry->type = type;
}

/* Resets the scale (+0x0C) of a face entry to 1.0. */
void x3_faceEntryResetScale(FaceEntry *entry) {
    entry->scale = 1.0f;
}

/* Sets the enable flag at +0x03. Enabling also stores the float 1.0 at +0x10,
   disabling stores int 0 there. */
void x3_faceEntrySetEnabled(FaceEntry *entry, int enabled) {
    if (enabled != 0) {
        entry->unk_10.f = 1.0f;
    } else {
        entry->unk_10.i = 0;
    }
    entry->enableFlag = enabled;
}