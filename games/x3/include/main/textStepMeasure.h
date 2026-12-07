#ifndef INCLUDE_MAIN_TEXTSTEPMEASURE_H
#define INCLUDE_MAIN_TEXTSTEPMEASURE_H

typedef unsigned char u8;

typedef int s32;

/* View of a text step or movie layer record: redrawFlags at +0x00, pendingCount at +0x38. */
typedef struct TextStepRecord {
    s32 redrawFlags;
    u8 unk_04[0x38 - 0x04];
    s32 pendingCount;
} TextStepRecord;

#endif /* INCLUDE_MAIN_TEXTSTEPMEASURE_H */
