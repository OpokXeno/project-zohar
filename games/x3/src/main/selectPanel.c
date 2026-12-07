#include "common.h"
#include "main/njPlaneRegistry.h"
#include "main/selectPanel.h"
#include "main/xglFontDraw.h"
#include "main/sineWaves.h"

const char *x3_hudTextLookup(s32 key);
void x3_fontQueueColorState(s32 colour);

/* Draws the frame of the reserve member panel at (panelX, panelY): two boxes, five pairs of row lines and label text
 * id 12. */
void x3_reservePanelFrameDraw(s32 panelX, s32 panelY) {
    DrawPlaneSlot leftSlot;
    DrawPlaneSlot rightSlot;
    NjLineColour colour;
    f32 rowY;
    s32 rowIndex;
    const char *textId;

    rowY = panelY + 15;
    x3_njLineColourSet(&colour, 50, 55, 66, 128);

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
        x3_njLineDraw((panelX + 2), rowY, (panelX + 0x81), rowY, colour);
        x3_njLineDraw((panelX + 0x85), rowY, (panelX + 0x14B), rowY, colour);
        rowY += 22;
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
    NjLineColour colour;
    f32 rowY;
    s32 rowIndex;
    const char *textId;

    x3_njLineColourSet(&colour, 50, 55, 66, 128);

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
        rowY = panelY + 37 + rowIndex * 22;
        x3_njLineDraw((panelX + 2), rowY, (panelX + 278), rowY, colour);
        x3_njLineDraw((panelX + 282), rowY, (panelX + 338), rowY, colour);
        x3_njLineDraw((panelX + 342), rowY, (panelX + 398), rowY, colour);
    }

    x3_fontQueueColorState(0x80562E2D);
    textId = x3_hudTextLookup(11);
    x3_xglFontDrawStringScaled((((panelX + 0x707) << 4) + 8) & 0xFFF8, ((panelY << 4) + 0x7218) & 0xFFFF, textId, 13);
    textId = x3_hudTextLookup(4);
    x3_xglFontDrawStringScaled((((panelX + 0x82B) << 4) + 8) & 0xFFF8, ((panelY << 4) + 0x7218) & 0xFFFF, textId, 13);
    textId = x3_hudTextLookup(7);
    x3_xglFontDrawStringScaled((((panelX + 0x859) << 4) + 8) & 0xFFF8, ((panelY << 4) + 0x7218) & 0xFFFF, textId, 13);
}

#define gNjPlaneRegistry x3_gNjPlaneRegistryStorage

/* Returns word tableWordPos of the registry words from OLD+0x1167C: the two selectors (0 and 1), the active count (5)
 * and the unused words between them (0). It holds no lookup table, the name is a leftover label. */
s32 x3_esChoiceGetWord(s32 tableWordPos) {
    switch (tableWordPos) {
    case 0: return gNjPlaneRegistry.modeState.esChoice.currentFirstSelector;
    case 1: return gNjPlaneRegistry.modeState.esChoice.currentSecondSelector;
    case 5: return gNjPlaneRegistry.modeState.esChoice.activeSelectCount;
    default: return 0;
    }
}

/* Returns 1 when the selected row of the choice panel is 2, otherwise 0. */
s32 x3_esChoiceIsRowTwo(void) {
    s32 modeIndex;
    s32 isModeTwo;

    modeIndex = gNjPlaneRegistry.modeState.esChoice.selectedEntry;
    isModeTwo = 0;
    switch (modeIndex) {
    case 2: isModeTwo = 1; break;
    case 3: isModeTwo = 0; break;
    case 1:
    default: isModeTwo = 0; break;
    }
    return isModeTwo;
}

/* Binds the E.S. choice panel to selectEntry: stores the entry and its two selectors in the registry and copies the
 * choice values they pick into its selected values. */
void x3_esChoicePanelBind(EsChoiceEntry *selectEntry) {
    gNjPlaneRegistry.modeState.esChoice.currentFirstSelector = selectEntry->firstSelector;
    gNjPlaneRegistry.modeState.esChoice.currentSelectEntry = selectEntry;
    gNjPlaneRegistry.modeState.esChoice.currentSecondSelector = selectEntry->secondSelector;
    selectEntry->firstSelectedValue = selectEntry->candidateValues[selectEntry->firstSelector];
    selectEntry->secondSelectedValue = selectEntry->candidateValues[selectEntry->secondSelector];
}

/* Unbinds the E.S. choice panel: clears the registry words from the panel position to the active count (the original
 * cleared 0x20 bytes from a 12-byte label, whose real span was registry +0x11670..+0x1168F). */
void x3_esChoicePanelUnbind(void) {
    memset(&gNjPlaneRegistry.modeState.esChoice.offset_x, 0, 0x20);
}

/* Sets the current plane offset of the nj plane registry to (x, y). */
void x3_njPlaneSetCurrentOffset(f32 x, f32 y) {
    gNjPlaneRegistry.modeState.esChoice.offset_x = x;
    gNjPlaneRegistry.modeState.esChoice.offset_y = y;
}

/* Empty state handler: does nothing. */
void x3_njStateNoOp(void) {}

extern s32 x3_gEsChoiceRowY[];

/* Lays out the E.S. choice panel from the bound entry: the box, the row bar, the two name strings and the two choice
 * strings with the help text of each current choice. */
void x3_esChoicePanelLayout(void) {
    EsChoiceEntry *selectEntry;
    s32 firstSelector;
    s32 secondSelector;
    f32 sideOffsetX;
    f32 sideOffsetY;

    gNjPlaneRegistry.modeState.esChoice.activeSelectCount = 0;
    selectEntry = gNjPlaneRegistry.modeState.esChoice.currentSelectEntry;
    firstSelector = gNjPlaneRegistry.modeState.esChoice.currentFirstSelector;
    secondSelector = gNjPlaneRegistry.modeState.esChoice.currentSecondSelector;
    if (selectEntry->firstName != 0) {
        gNjPlaneRegistry.modeState.esChoice.activeSelectCount = 1;
    }
    if (selectEntry->secondName != 0) {
        gNjPlaneRegistry.modeState.esChoice.activeSelectCount = gNjPlaneRegistry.modeState.esChoice.activeSelectCount + 1;
    }
    if (gNjPlaneRegistry.modeState.esChoice.activeSelectCount < 0) {
        gNjPlaneRegistry.modeState.esChoice.activeSelectCount = 0;
    }

    gNjPlaneRegistry.head.headerX = gNjPlaneRegistry.modeState.esChoice.offset_x;
    gNjPlaneRegistry.head.headerY = gNjPlaneRegistry.modeState.esChoice.offset_y;
    gNjPlaneRegistry.head.originX = 416.0f;
    gNjPlaneRegistry.head.originY = 220.0f;
    x3_njPlaneSetTint(&gNjPlaneRegistry.head.planeSlots[0].plane, 29.0f, 30.0f, 34.0f);
    x3_njPlaneSetLevel(&gNjPlaneRegistry.head.planeSlots[0].plane, 115.0f);
    x3_njPlaneSetOffset(&gNjPlaneRegistry.head.planeSlots[0].plane, gNjPlaneRegistry.head.headerX,
                     gNjPlaneRegistry.head.headerY);
    x3_njPlaneSetSize(&gNjPlaneRegistry.head.planeSlots[0].plane, gNjPlaneRegistry.head.originX, 118.0f);
    sideOffsetX = gNjPlaneRegistry.head.headerX + 3.0f;
    sideOffsetY = x3_gEsChoiceRowY[gNjPlaneRegistry.modeState.esChoice.selectedEntry];
    x3_njPlaneSetSize(&gNjPlaneRegistry.head.planeSlots[4].plane, 410.0f, 22.0f);
    x3_njPlaneSetOffset(&gNjPlaneRegistry.head.planeSlots[4].plane, sideOffsetX, sideOffsetY);

    x3_njStringSetPosition(&gNjPlaneRegistry.head.text[0][0], gNjPlaneRegistry.head.headerX + 16.0f,
                        x3_gEsChoiceRowY[0] - 22.0f);
    x3_njStringSetTint(&gNjPlaneRegistry.head.text[0][0], 0x80656565);
    x3_njStringSetLineText(&gNjPlaneRegistry.head.text[0][0], gNjPlaneRegistry.modeState.esChoice.currentSelectEntry->firstName);
    x3_njStringSetPosition(&gNjPlaneRegistry.head.text[0][1], gNjPlaneRegistry.head.headerX + 16.0f,
                        x3_gEsChoiceRowY[1] - 22.0f);
    x3_njStringSetTint(&gNjPlaneRegistry.head.text[0][1], 0x80656565);
    x3_njStringSetLineText(&gNjPlaneRegistry.head.text[0][1], gNjPlaneRegistry.modeState.esChoice.currentSelectEntry->secondName);
    x3_njStringSetPosition(&gNjPlaneRegistry.head.text[0][2],
                        gNjPlaneRegistry.head.headerX + gNjPlaneRegistry.head.originX * 0.5f, x3_gEsChoiceRowY[0]);
    x3_njStringSetFlags(&gNjPlaneRegistry.head.text[0][2], 0x88C);
    x3_njStringSetTint(&gNjPlaneRegistry.head.text[0][2], 0x80656565);
    x3_njStringSetLineText(&gNjPlaneRegistry.head.text[0][2],
                        gNjPlaneRegistry.modeState.esChoice.currentSelectEntry->choiceTexts[firstSelector]);
    gNjPlaneRegistry.head.entries[0].pick = gNjPlaneRegistry.modeState.esChoice.currentSelectEntry->choiceHelpTexts[firstSelector];
    x3_njStringSetPosition(&gNjPlaneRegistry.head.text[0][3],
                        gNjPlaneRegistry.head.headerX + gNjPlaneRegistry.head.originX * 0.5f, x3_gEsChoiceRowY[1]);
    x3_njStringSetFlags(&gNjPlaneRegistry.head.text[0][3], 0x88C);
    x3_njStringSetTint(&gNjPlaneRegistry.head.text[0][3], 0x80656565);
    x3_njStringSetLineText(&gNjPlaneRegistry.head.text[0][3],
                        gNjPlaneRegistry.modeState.esChoice.currentSelectEntry->choiceTexts[secondSelector]);
    gNjPlaneRegistry.head.entries[1].pick = gNjPlaneRegistry.modeState.esChoice.currentSelectEntry->choiceHelpTexts[secondSelector];
}

void x3_fontDrawRotatedSpriteU143(unsigned short *pos, s32 mode, s32 w, s32 h);
extern s32 x3_gEsChoiceSecondRowY[];

/* Draws the E.S. choice panel: the box, three row lines, the pulsing row bar, the caption, the selector arrows of each
 * active row and the name and choice strings. */
void x3_esChoicePanelDraw(void) {
    NjLineColour colour;
    unsigned short screenPos[2];
    s32 rowIndex;
    s32 waveValue;
    const char *textId;

    x3_njPlaneDrawBoxBlend(&gNjPlaneRegistry.head.planeSlots[0].plane, 0x11, 0x73312A29, 1);
    x3_njLineColourSet(&colour, 50, 55, 66, 128);

    for (rowIndex = 1; rowIndex < 4; rowIndex++) {
        f32 rowLineY = gNjPlaneRegistry.head.headerY + 15.0f + rowIndex * 22.0f;

        x3_njLineDraw(gNjPlaneRegistry.head.planeSlots[0].plane.offset_x + 3.0f, rowLineY,
                      gNjPlaneRegistry.head.planeSlots[0].plane.offset_x + gNjPlaneRegistry.head.planeSlots[0].plane.width - 3.0f,
                      rowLineY, colour);
    }

    waveValue = x3_sineWaveFastGet();
    x3_njPlaneSetLevel(&gNjPlaneRegistry.head.planeSlots[4].plane, (waveValue + 42));
    x3_njPlaneDrawRectTwoColors(&gNjPlaneRegistry.head.planeSlots[4].plane);

    x3_fontQueueColorState(0x80562E2D);
    screenPos[0] = (s32)(gNjPlaneRegistry.head.planeSlots[0].plane.offset_x + 8.0f) * 16 + 28664;
    screenPos[1] = (s32)(gNjPlaneRegistry.head.planeSlots[0].plane.offset_y + 3.0f) * 16 + 29176;
    textId = x3_hudTextLookup(16);
    x3_xglFontDrawStringScaled(screenPos[0], screenPos[1], textId, 13);
    waveValue = x3_sineWaveFastGet();
    /* kept: the void-typed call shape of the original */
    ((void (*)(s32 colour))x3_fontQueueColorState)((s32)((long long)(waveValue + 42) << 24 | 0x00804848LL));

    if (gNjPlaneRegistry.modeState.esChoice.currentSelectEntry->firstName != 0) {
        screenPos[1] = (unsigned short)x3_gEsChoiceRowY[0] * 16 + 29224;
        screenPos[0] = (s32)(gNjPlaneRegistry.head.planeSlots[0].plane.offset_x + 100.0f) * 16 + 28664;
        if (gNjPlaneRegistry.modeState.esChoice.currentFirstSelector > 0) {
            x3_fontDrawRotatedSpriteU143(&screenPos[0], 3, 256, 256);
        }
        screenPos[0] = (s32)(gNjPlaneRegistry.head.planeSlots[0].plane.offset_x +
                             gNjPlaneRegistry.head.planeSlots[0].plane.width - 116.0f) *
                           16 +
                       28664;
        if (gNjPlaneRegistry.modeState.esChoice.currentFirstSelector < 3) {
            x3_fontDrawRotatedSpriteU143(&screenPos[0], 1, 256, 256);
        }
    }

    if (gNjPlaneRegistry.modeState.esChoice.currentSelectEntry->secondName != 0) {
        screenPos[1] = (unsigned short)x3_gEsChoiceSecondRowY[0] * 16 + 29224;
        screenPos[0] = (s32)(gNjPlaneRegistry.head.planeSlots[0].plane.offset_x + 100.0f) * 16 + 28664;
        if (gNjPlaneRegistry.modeState.esChoice.currentSecondSelector > 0) {
            x3_fontDrawRotatedSpriteU143(&screenPos[0], 3, 256, 256);
        }
        screenPos[0] = (s32)(gNjPlaneRegistry.head.planeSlots[0].plane.offset_x +
                             gNjPlaneRegistry.head.planeSlots[0].plane.width - 116.0f) *
                           16 +
                       28664;
        if (gNjPlaneRegistry.modeState.esChoice.currentSecondSelector < 3) {
            x3_fontDrawRotatedSpriteU143(&screenPos[0], 1, 256, 256);
        }
    }

    if (gNjPlaneRegistry.modeState.esChoice.currentSelectEntry->firstName != 0) {
        x3_njStringDraw(&gNjPlaneRegistry.head.text[0][0]);
        x3_njStringDraw(&gNjPlaneRegistry.head.text[0][2]);
    }
    if (gNjPlaneRegistry.modeState.esChoice.currentSelectEntry->secondName != 0) {
        x3_njStringDraw(&gNjPlaneRegistry.head.text[0][1]);
        x3_njStringDraw(&gNjPlaneRegistry.head.text[0][3]);
    }
}

ReticleRecord x3_gEffectPool[8];
DrawPlaneBlock x3_gActionBannerPlanes;


/* The y of the two choice rows (the original read the second from the word that follows, the first of the second table). */
s32 x3_gEsChoiceRowY[2] = {0xca, 0xf6};

s32 x3_gEsChoiceSecondRowY[] = {0xf6};

/* .bss, autobss: the uninitialized data of this file, in address order. */
