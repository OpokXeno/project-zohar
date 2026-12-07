#include "common.h"
typedef float f32;
typedef int s32;
typedef unsigned char u8;

#include "main/njPlane.h"
#include "main/selectPanel.h"

typedef union NjRowTransform {
    f32 words[12];
    u64 pairs[6];
} NjRowTransform;

void x3_njPlaneInit(NjPlane *plane);
void x3_njPlaneSetOffset(NjPlane *plane, f32 x, f32 y);
void x3_njPlaneSetSize(NjPlane *plane, f32 x, f32 y);
void x3_njPlaneSetLevel(NjPlane *plane, f32 level);
void x3_njPlaneTintVectorSetRgba(NjRowTransform *transform, s32 a, s32 b, s32 c, s32 d);
void x3_xglDirectQueueLineScaled(u64 start, u64 end, NjRowTransform *transform);
void x3_njPlaneDrawBoxBlend(NjPlane *plane, s32 a, s32 b, s32 c);
s32 x3_fontQueueColorState(s32 colour);
s32 x3_hudTextLookup(s32 index);
s32 x3_xglFontDrawStringScaled(s32 startX, s32 startY, s8 *text, s32 scale);

/* Draws the frame of the reserve member panel at (panelX, panelY): two boxes, five pairs of row lines and label text
 * id 12. */
void x3_reservePanelFrameDraw(s32 panelX, s32 panelY) {
    DrawPlaneSlot leftSlot;
    DrawPlaneSlot rightSlot;
    NjRowTransform transform;
    s32 rowY;
    s32 rowIndex;
    s32 textId;

    rowY = panelY + 15;
    x3_njPlaneTintVectorSetRgba(&transform, 50, 55, 66, 128);

    x3_njPlaneInit(&leftSlot.plane);
    x3_njPlaneSetOffset(&leftSlot.plane, panelX, panelY);
    x3_njPlaneSetSize(&leftSlot.plane, 131.0f, 120.0f);
    x3_njPlaneSetTint(&leftSlot.plane, 29.0f, 30.0f, 34.0f);
    x3_njPlaneSetLevel(&leftSlot.plane, 115.0f);

    x3_njPlaneInit(&rightSlot.plane);
    x3_njPlaneSetOffset(&rightSlot.plane, (panelX + 0x83), panelY);
    x3_njPlaneSetSize(&rightSlot.plane, 201.0f, 120.0f);
    x3_njPlaneSetTint(&rightSlot.plane, 29.0f, 30.0f, 34.0f);
    x3_njPlaneSetLevel(&rightSlot.plane, 115.0f);

    x3_njPlaneDrawBoxBlend(&leftSlot.plane, 0x11, 0x73312A29, 1);
    x3_njPlaneDrawBoxBlend(&rightSlot.plane, 0x11, 0x73312A29, 1);

    for (rowIndex = 0; rowIndex < 5; rowIndex++) {
        transform.words[4] = (panelX + 2);
        transform.words[8] = (panelX + 0x81);
        transform.words[9] = transform.words[5] = rowY;
        rowY += 22;
        x3_xglDirectQueueLineScaled(transform.pairs[2], transform.pairs[4], &transform);
        transform.words[4] = (panelX + 0x85);
        transform.words[8] = (panelX + 0x14B);
        x3_xglDirectQueueLineScaled(transform.pairs[2], transform.pairs[4], &transform);
    }

    x3_fontQueueColorState(0x80562E2D);
    textId = x3_hudTextLookup(12);
    x3_xglFontDrawStringScaled((panelX * 0x10 + 0x7078) & 0xFFF8, (panelY * 0x10 + 0x7218) & 0xFFF8, textId, 13);
}

/* Draws the three-column list frame at (panelX, panelY): three boxes, six row lines and three captions (text ids 11, 4,
 * 7). */
void x3_drawThreeColumnPanel(s32 panelX, s32 panelY) {
    DrawPlaneSlot firstColumn;
    DrawPlaneSlot secondColumn;
    DrawPlaneSlot thirdColumn;
    NjRowTransform transform;
    s32 rowY;
    s32 rowIndex;
    s32 textId;

    x3_njPlaneTintVectorSetRgba(&transform, 50, 55, 66, 128);

    x3_njPlaneInit(&firstColumn.plane);
    x3_njPlaneSetOffset(&firstColumn.plane, panelX, panelY);
    x3_njPlaneSetSize(&firstColumn.plane, 280.0f, 184.0f);
    x3_njPlaneSetTint(&firstColumn.plane, 29.0f, 30.0f, 34.0f);
    x3_njPlaneSetLevel(&firstColumn.plane, 115.0f);

    x3_njPlaneInit(&secondColumn.plane);
    x3_njPlaneSetOffset(&secondColumn.plane, (panelX + 280), panelY);
    x3_njPlaneSetSize(&secondColumn.plane, 60.0f, 184.0f);
    x3_njPlaneSetTint(&secondColumn.plane, 29.0f, 30.0f, 34.0f);
    x3_njPlaneSetLevel(&secondColumn.plane, 115.0f);

    x3_njPlaneInit(&thirdColumn.plane);
    x3_njPlaneSetOffset(&thirdColumn.plane, (panelX + 340), panelY);
    x3_njPlaneSetSize(&thirdColumn.plane, 60.0f, 184.0f);
    x3_njPlaneSetTint(&thirdColumn.plane, 29.0f, 30.0f, 34.0f);
    x3_njPlaneSetLevel(&thirdColumn.plane, 115.0f);

    x3_njPlaneDrawBoxBlend(&firstColumn.plane, 0x11, 0x73312A29, 1);
    x3_njPlaneDrawBoxBlend(&secondColumn.plane, 0x11, 0x73312A29, 1);
    x3_njPlaneDrawBoxBlend(&thirdColumn.plane, 0x11, 0x73312A29, 1);

    for (rowIndex = 0; rowIndex < 6; rowIndex++) {
        transform.words[4] = (panelX + 2);
        transform.words[8] = (panelX + 278);
        rowY = panelY + 37 + rowIndex * 22;
        transform.words[9] = transform.words[5] = rowY;
        x3_xglDirectQueueLineScaled(transform.pairs[2], transform.pairs[4], &transform);
        transform.words[4] = (panelX + 282);
        transform.words[8] = (panelX + 338);
        x3_xglDirectQueueLineScaled(transform.pairs[2], transform.pairs[4], &transform);
        transform.words[4] = (panelX + 342);
        transform.words[8] = (panelX + 398);
        x3_xglDirectQueueLineScaled(transform.pairs[2], transform.pairs[4], &transform);
    }

    x3_fontQueueColorState(0x80562E2D);
    textId = x3_hudTextLookup(11);
    x3_xglFontDrawStringScaled((((panelX + 0x707) << 4) + 8) & 0xFFF8, ((panelY << 4) + 0x7218) & 0xFFFF, textId, 13);
    textId = x3_hudTextLookup(4);
    x3_xglFontDrawStringScaled((((panelX + 0x82B) << 4) + 8) & 0xFFF8, ((panelY << 4) + 0x7218) & 0xFFFF, textId, 13);
    textId = x3_hudTextLookup(7);
    x3_xglFontDrawStringScaled((((panelX + 0x859) << 4) + 8) & 0xFFF8, ((panelY << 4) + 0x7218) & 0xFFFF, textId, 13);
}

static s32 sEsChoiceSelectors[6];

/* Returns word tableWordPos of sEsChoiceSelectors, the registry words from +0x1167C (the two selectors and the selected
 * row; the name is a leftover label, it holds no lookup table). */
s32 x3_esChoiceGetWord(s32 tableWordPos) {
    return sEsChoiceSelectors[tableWordPos];
}

s32 x3_gEsChoiceSelectedRows[4];

/* Returns 1 when the first word of gEsChoiceSelectedRows (the selected row of the choice panel) is 2, otherwise 0. */
s32 x3_esChoiceIsRowTwo(void) {
    s32 modeIndex;
    s32 isModeTwo;

    modeIndex = x3_gEsChoiceSelectedRows[0];
    isModeTwo = 0;
    switch (modeIndex) {
    case 2: isModeTwo = 1; break;
    case 3: isModeTwo = 0; break;
    case 1:
    default: isModeTwo = 0; break;
    }
    return isModeTwo;
}

extern u8 x3_gNjPlaneRegistryStorage[];

/* The record of the E.S. choice panel: the name texts of the first two E.S., the four choice texts with their help
 * texts, the four choice values and the current choice of each E.S. (the selectors). */
typedef struct EsChoiceEntry {
    s32 firstName;
    s32 secondName;
    s32 choiceTexts[4];
    s32 choiceHelpTexts[4];
    s32 candidateValues[4];
    s32 firstSelector;
    s32 secondSelector;
    s32 firstSelectedValue;
    s32 secondSelectedValue;
} EsChoiceEntry;

/* The nj plane registry at gNjPlaneRegistryStorage. */
typedef struct NjPlaneRegistry {
    u8 unk_00000[0x11670];
    f32 offset_x;
    f32 offset_y;
    EsChoiceEntry *currentSelectEntry;
    s32 currentFirstSelector;
    s32 currentSecondSelector;
} NjPlaneRegistry;

#define gNjPlaneRegistry (*(NjPlaneRegistry *)x3_gNjPlaneRegistryStorage)

/* Binds the E.S. choice panel to selectEntry: stores the entry and its two selectors in the registry and copies the
 * choice values they pick into its selected values. */
void x3_esChoicePanelBind(EsChoiceEntry *selectEntry) {
    gNjPlaneRegistry.currentFirstSelector = selectEntry->firstSelector;
    gNjPlaneRegistry.currentSelectEntry = selectEntry;
    gNjPlaneRegistry.currentSecondSelector = selectEntry->secondSelector;
    selectEntry->firstSelectedValue = selectEntry->candidateValues[selectEntry->firstSelector];
    selectEntry->secondSelectedValue = selectEntry->candidateValues[selectEntry->secondSelector];
}

static u8 sEsChoicePanelState[12];

/* Unbinds the E.S. choice panel: clears 0x20 bytes from sEsChoicePanelState, which is declared only 12 bytes long; the
 * real span is the registry +0x11670..+0x1168F (panel position, bound entry, selectors, selected row). */
void x3_esChoicePanelUnbind(void) {
    memset(&sEsChoicePanelState, 0, 0x20);
}

/* Sets the current plane offset of the nj plane registry to (x, y). */
void x3_njPlaneSetCurrentOffset(f32 x, f32 y) {
    gNjPlaneRegistry.offset_x = x;
    gNjPlaneRegistry.offset_y = y;
}

/* Empty state handler: does nothing. */
void x3_njStateNoOp(void) {}

typedef struct NjPlaneTextView {
    u8 unmodeled_00[0x100];
} NjPlaneTextView;

typedef struct NjPlaneEntry {
    s32 text;
    s32 pick;
    s32 value;
    s32 value2;
    s32 flag;
    s32 unmodeled_14;
} NjPlaneEntry;

typedef struct NjPlaneRegistryView {
    f32 headerX;
    f32 headerY;
    u8 unk_08[8];
    f32 originX;
    f32 originY;
    u8 unk_18[0x18];
    DrawPlaneSlot planeSlots[5];
    NjPlaneTextView text[2][0x80];
    NjPlaneEntry entries[0x80];
    u8 unk_10FF0[0x11670 - 0x10FF0];
    f32 offset_x;
    f32 offset_y;
    EsChoiceEntry *currentSelectEntry;
    s32 currentFirstSelector;
    s32 currentSecondSelector;
    u8 unk_11684[0x11690 - 0x11684];
    s32 activeSelectCount;
    s32 selectedEntry;
} NjPlaneRegistryView;

#define gNjPlaneRegistryView (*(NjPlaneRegistryView *)x3_gNjPlaneRegistryStorage)

void x3_njStringSetTint(void *string, u64 color);
void x3_njStringSetLineText(void *string, s32 value);
void x3_njStringSetFlags(void *string, s32 flags);
void x3_njStringSetPosition(void *string, f32 x, f32 y);
extern s32 x3_gEsChoiceRowY[];

/* Lays out the E.S. choice panel from the bound entry: the box, the row bar, the two name strings and the two choice
 * strings with the help text of each current choice. */
void x3_esChoicePanelLayout(void) {
    EsChoiceEntry *selectEntry;
    s32 firstSelector;
    s32 secondSelector;
    f32 sideOffsetX;
    f32 sideOffsetY;

    gNjPlaneRegistryView.activeSelectCount = 0;
    selectEntry = gNjPlaneRegistryView.currentSelectEntry;
    firstSelector = gNjPlaneRegistryView.currentFirstSelector;
    secondSelector = gNjPlaneRegistryView.currentSecondSelector;
    if (selectEntry->firstName != 0) {
        gNjPlaneRegistryView.activeSelectCount = 1;
    }
    if (selectEntry->secondName != 0) {
        gNjPlaneRegistryView.activeSelectCount = gNjPlaneRegistryView.activeSelectCount + 1;
    }
    if (gNjPlaneRegistryView.activeSelectCount < 0) {
        gNjPlaneRegistryView.activeSelectCount = 0;
    }

    gNjPlaneRegistryView.headerX = gNjPlaneRegistryView.offset_x;
    gNjPlaneRegistryView.headerY = gNjPlaneRegistryView.offset_y;
    gNjPlaneRegistryView.originX = 416.0f;
    gNjPlaneRegistryView.originY = 220.0f;
    x3_njPlaneSetTint(&gNjPlaneRegistryView.planeSlots[0].plane, 29.0f, 30.0f, 34.0f);
    x3_njPlaneSetLevel(&gNjPlaneRegistryView.planeSlots[0].plane, 115.0f);
    x3_njPlaneSetOffset(&gNjPlaneRegistryView.planeSlots[0].plane, gNjPlaneRegistryView.headerX,
                     gNjPlaneRegistryView.headerY);
    x3_njPlaneSetSize(&gNjPlaneRegistryView.planeSlots[0].plane, gNjPlaneRegistryView.originX, 118.0f);
    sideOffsetX = gNjPlaneRegistryView.headerX + 3.0f;
    sideOffsetY = x3_gEsChoiceRowY[gNjPlaneRegistryView.selectedEntry];
    x3_njPlaneSetSize(&gNjPlaneRegistryView.planeSlots[4].plane, 410.0f, 22.0f);
    x3_njPlaneSetOffset(&gNjPlaneRegistryView.planeSlots[4].plane, sideOffsetX, sideOffsetY);

    x3_njStringSetPosition(&gNjPlaneRegistryView.text[0][0], gNjPlaneRegistryView.headerX + 16.0f,
                        x3_gEsChoiceRowY[0] - 22.0f);
    x3_njStringSetTint(&gNjPlaneRegistryView.text[0][0], 0x80656565);
    x3_njStringSetLineText(&gNjPlaneRegistryView.text[0][0], gNjPlaneRegistryView.currentSelectEntry->firstName);
    x3_njStringSetPosition(&gNjPlaneRegistryView.text[0][1], gNjPlaneRegistryView.headerX + 16.0f,
                        x3_gEsChoiceRowY[1] - 22.0f);
    x3_njStringSetTint(&gNjPlaneRegistryView.text[0][1], 0x80656565);
    x3_njStringSetLineText(&gNjPlaneRegistryView.text[0][1], gNjPlaneRegistryView.currentSelectEntry->secondName);
    x3_njStringSetPosition(&gNjPlaneRegistryView.text[0][2],
                        gNjPlaneRegistryView.headerX + gNjPlaneRegistryView.originX * 0.5f, x3_gEsChoiceRowY[0]);
    x3_njStringSetFlags(&gNjPlaneRegistryView.text[0][2], 0x88C);
    x3_njStringSetTint(&gNjPlaneRegistryView.text[0][2], 0x80656565);
    x3_njStringSetLineText(&gNjPlaneRegistryView.text[0][2],
                        gNjPlaneRegistryView.currentSelectEntry->choiceTexts[firstSelector]);
    gNjPlaneRegistryView.entries[0].pick = gNjPlaneRegistryView.currentSelectEntry->choiceHelpTexts[firstSelector];
    x3_njStringSetPosition(&gNjPlaneRegistryView.text[0][3],
                        gNjPlaneRegistryView.headerX + gNjPlaneRegistryView.originX * 0.5f, x3_gEsChoiceRowY[1]);
    x3_njStringSetFlags(&gNjPlaneRegistryView.text[0][3], 0x88C);
    x3_njStringSetTint(&gNjPlaneRegistryView.text[0][3], 0x80656565);
    x3_njStringSetLineText(&gNjPlaneRegistryView.text[0][3],
                        gNjPlaneRegistryView.currentSelectEntry->choiceTexts[secondSelector]);
    gNjPlaneRegistryView.entries[1].pick = gNjPlaneRegistryView.currentSelectEntry->choiceHelpTexts[secondSelector];
}

s32 x3_sineWaveFastGet(void);
void x3_njPlaneDrawRectTwoColors(NjPlane *plane);
void x3_njStringDraw(void *p);
void x3_fontDrawRotatedSpriteU143(unsigned short *pos, s32 mode, s32 w, s32 h);
extern s32 x3_gEsChoiceSecondRowY[];

/* Draws the E.S. choice panel: the box, three row lines, the pulsing row bar, the caption, the selector arrows of each
 * active row and the name and choice strings. */
void x3_esChoicePanelDraw(void) {
    NjRowTransform transform;
    unsigned short screenPos[2];
    s32 rowIndex;
    s32 waveValue;
    s32 textId;

    x3_njPlaneDrawBoxBlend(&gNjPlaneRegistryView.planeSlots[0].plane, 0x11, 0x73312A29, 1);
    x3_njPlaneTintVectorSetRgba(&transform, 50, 55, 66, 128);

    for (rowIndex = 1; rowIndex < 4; rowIndex++) {
        transform.words[4] = gNjPlaneRegistryView.planeSlots[0].plane.offset_x + 3.0f;
        transform.words[8] =
            gNjPlaneRegistryView.planeSlots[0].plane.offset_x + gNjPlaneRegistryView.planeSlots[0].plane.width - 3.0f;
        transform.words[5] = transform.words[9] = gNjPlaneRegistryView.headerY + 15.0f + rowIndex * 22.0f;
        x3_xglDirectQueueLineScaled(transform.pairs[2], transform.pairs[4], &transform);
    }

    waveValue = x3_sineWaveFastGet();
    x3_njPlaneSetLevel(&gNjPlaneRegistryView.planeSlots[4].plane, (waveValue + 42));
    x3_njPlaneDrawRectTwoColors(&gNjPlaneRegistryView.planeSlots[4].plane);

    x3_fontQueueColorState(0x80562E2D);
    screenPos[0] = (s32)(gNjPlaneRegistryView.planeSlots[0].plane.offset_x + 8.0f) * 16 + 28664;
    screenPos[1] = (s32)(gNjPlaneRegistryView.planeSlots[0].plane.offset_y + 3.0f) * 16 + 29176;
    textId = x3_hudTextLookup(16);
    x3_xglFontDrawStringScaled(screenPos[0], screenPos[1], textId, 13);
    waveValue = x3_sineWaveFastGet();
    /* kept: the void-typed call shape of the original */
    ((void (*)(s32 colour))x3_fontQueueColorState)((s32)((long long)(waveValue + 42) << 24 | 0x00804848LL));

    if (gNjPlaneRegistryView.currentSelectEntry->firstName != 0) {
        screenPos[1] = (unsigned short)x3_gEsChoiceRowY[0] * 16 + 29224;
        screenPos[0] = (s32)(gNjPlaneRegistryView.planeSlots[0].plane.offset_x + 100.0f) * 16 + 28664;
        if (gNjPlaneRegistryView.currentFirstSelector > 0) {
            x3_fontDrawRotatedSpriteU143(&screenPos[0], 3, 256, 256);
        }
        screenPos[0] = (s32)(gNjPlaneRegistryView.planeSlots[0].plane.offset_x +
                             gNjPlaneRegistryView.planeSlots[0].plane.width - 116.0f) *
                           16 +
                       28664;
        if (gNjPlaneRegistryView.currentFirstSelector < 3) {
            x3_fontDrawRotatedSpriteU143(&screenPos[0], 1, 256, 256);
        }
    }

    if (gNjPlaneRegistryView.currentSelectEntry->secondName != 0) {
        screenPos[1] = (unsigned short)x3_gEsChoiceSecondRowY[0] * 16 + 29224;
        screenPos[0] = (s32)(gNjPlaneRegistryView.planeSlots[0].plane.offset_x + 100.0f) * 16 + 28664;
        if (gNjPlaneRegistryView.currentSecondSelector > 0) {
            x3_fontDrawRotatedSpriteU143(&screenPos[0], 3, 256, 256);
        }
        screenPos[0] = (s32)(gNjPlaneRegistryView.planeSlots[0].plane.offset_x +
                             gNjPlaneRegistryView.planeSlots[0].plane.width - 116.0f) *
                           16 +
                       28664;
        if (gNjPlaneRegistryView.currentSecondSelector < 3) {
            x3_fontDrawRotatedSpriteU143(&screenPos[0], 1, 256, 256);
        }
    }

    if (gNjPlaneRegistryView.currentSelectEntry->firstName != 0) {
        x3_njStringDraw(&gNjPlaneRegistryView.text[0][0]);
        x3_njStringDraw(&gNjPlaneRegistryView.text[0][2]);
    }
    if (gNjPlaneRegistryView.currentSelectEntry->secondName != 0) {
        x3_njStringDraw(&gNjPlaneRegistryView.text[0][1]);
        x3_njStringDraw(&gNjPlaneRegistryView.text[0][3]);
    }
}

s32 x3_mrPackModeBActive[3];
ReticleRecord x3_gEffectPool[8];
DrawPlaneBlock x3_gActionBannerPlanes;

u8 x3_gActionBannerIconBytes[11];

s32 x3_gEsChoiceRowY[] = {0xca};

s32 x3_gEsChoiceSecondRowY[] = {0xf6};

/* .bss, autobss: the uninitialized data of this file, in address order. */
u8 x3_gActionBannerColour;
