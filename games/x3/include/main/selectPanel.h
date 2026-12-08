/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_MAIN_SELECTPANEL_H
#define INCLUDE_MAIN_SELECTPANEL_H

#include "shared.h"
#include "main/njPlane.h"
#include "main/njString.h"

struct XenoActor;

/* Four rows of four floats seen as a matrix (the corner matrix of a plane) or as four vectors. */
typedef union ReticleCornerSet {
    NjMatrix matrix;
    Vector4 vectors[4];
} ReticleCornerSet;

/* One effect pool record, the target reticle of an actor (0xE40 bytes): the actor it follows and the one of the last
 * tick, the screen position of its joint point, the state words its tick checks, 16 corner offsets, 14 planes (four
 * corner glyphs, six scaled glyphs and four lines) and the spinning copies of the corners with their two rotation
 * matrices. The two actor pointers fill the 0x10 bytes the original's two words and its pad did. */
typedef struct ReticleRecord {
    struct XenoActor *actor;     /* 0x00 */
    struct XenoActor *prevActor; /* 0x08: the actor of the last tick */
    Vector4 viewVector;          /* 0x10: the joint point of the actor */
    s32 unmodeled_20;
    s32 refreshFlag;     /* 0x24: set while the record follows an actor */
    s32 projected;       /* 0x28 */
    s32 changed;         /* 0x2C: reticleSetActor sets it when another record already follows the actor, the tick
                            clears it and sets it again when the view vector was refreshed */
    s32 colourSet;       /* 0x30 */
    s32 counter;         /* 0x34: the ticks since the actor was taken, capped at 30 */
    u8 unmodeled_38[8];
    ReticleCornerSet corners[4];  /* 0x040: 16 corner offsets, of which the planes of the first cell of each set read */
    NjPlaneWithTail cells[14];    /* 0x140 */
    ReticleCornerSet spinA[4];    /* 0xBC0 */
    ReticleCornerSet spinB[4];    /* 0xCC0 */
    Matrix4 spinMatrixA;          /* 0xDC0 */
    Matrix4 spinMatrixB;          /* 0xE00 */
} ReticleRecord;

_Static_assert(sizeof(ReticleRecord) == 0xE40, "the reticle record is 0xE40 bytes");
_Static_assert(offsetof(ReticleRecord, cells) == 0x140, "the reticle planes start at +0x140");
_Static_assert(offsetof(ReticleRecord, spinA) == 0xBC0, "the spinning corners start at +0xBC0");

/* One NjPlane slot of the HUD plane block (0xC0 bytes). */
typedef struct DrawPlaneSlot {
    NjPlane plane; /* 0x00 */
    u8 unmodeled_80[0x40];
} DrawPlaneSlot;

/* The action banner block: its extent, nine frame pieces and nine glow pieces, the text string, a clear vector, the fade
 * stage and the colour kind and icon mode of the banner. The original put the string in the place of a nineteenth plane
 * slot and kept the kind and mode in the two bytes after the block. */
typedef struct DrawPlaneBlock {
    f32 posX;        /* 0x00 the banner position, set to 256 by actionBannerInit (the extent of the original) */
    f32 posY;        /* 0x04 */
    s32 frameWidth;  /* 0x08 */
    s32 pieceHeight; /* 0x0C */
    DrawPlaneSlot framePieces[9]; /* 0x10 */
    DrawPlaneSlot glowPieces[9];  /* 0x6D0 */
    NjString text;                /* 0xD90 */
    f32 fade[4];                  /* the original's clear vector at 0xE90: the fade levels of the four passes */
    s32 stateWord;                /* 0xEA0 the stage of the fade */
    s8 kind;                      /* 0xEA4 colour kind: 1, 2 or other */
    s8 mode;                      /* 0xEA5 icon mode: 1, 2 or 3 */
} DrawPlaneBlock;

/* The record of the E.S. choice panel: the name texts of the first two E.S., the four choice texts with their help
 * texts, the four choice values and the current choice of each E.S. (the selectors). The texts are pointers. */
typedef struct EsChoiceEntry {
    const char *firstName;
    const char *secondName;
    const char *choiceTexts[4];
    const char *choiceHelpTexts[4];
    s32 candidateValues[4];
    s32 firstSelector;
    s32 secondSelector;
    s32 firstSelectedValue;
    s32 secondSelectedValue;
} EsChoiceEntry;

void x3_esChoicePanelBind(EsChoiceEntry *selectEntry);

extern ReticleRecord x3_gEffectPool[8];
extern DrawPlaneBlock x3_gActionBannerPlanes;

#endif /* INCLUDE_MAIN_SELECTPANEL_H */
