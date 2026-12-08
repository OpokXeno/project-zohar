#include "common.h"
#include "shared.h"
#include "main/fontQueue.h"
#include "main/njPlane.h"
#include "main/hudSequence.h"

typedef int s32;

typedef signed char s8;

void x3_actionBannerInit(void);
/* The text of the banner line (hudBarsAndBanner.c still declares it as a word). */
void x3_actionBannerSetText(const char *text);
void x3_actionBannerSetColour(s32 bannerColour);
void x3_actionBannerSetIcon(s32 bannerIcon);
void x3_fontQueueRectTwoColors(FontRect *rect, u32 firstColour, u32 secondColour, u32 colourNibbles);
s32 x3_xglFontGetDepthIndex(void);
s32 x3_xglFontGetStateMask(void);
void x3_xglFontSetDepthIndex(s32 colourIndex);

void x3_njPlaneInit(NjPlane *plane);
void x3_njPlaneSetLevel(NjPlane *plane, f32 level);
void x3_njPlaneSetMode(NjPlane *plane, s32 mode);
void x3_njPlaneSetOffset(NjPlane *plane, f32 x, f32 y);
void x3_hudShadowRuleDraw(s32 x, s32 y, s32 colourIndex, s32 level);
void x3_njPlaneDrawDigitsLeft(NjPlane *plane, s32 value, s32 count, s32 unused);
void x3_njPlaneDrawGlyph(NjPlane *plane, s32 glyph, s32 unused);
void x3_njPlaneSetBounds(NjPlane *plane, s32 x, s32 y, s32 width, s32 height);
void x3_njPlaneSetSize(NjPlane *plane, f32 x, f32 y);

/* An NjPlane is followed by an unmodeled 0x40-byte tail in the plane objects (tu369, tu385). */
typedef struct PlaneSlot {
    NjPlane plane;
    u8 unk_80[0x40];
} PlaneSlot;

/* Draws the counter box: a rect and a shadow pair at the origin, a red plane with two digits of the counter value, and a
 * framed glyph plane 18. */
void x3_layoutDrawCounterBox(void) {
    f32 origin[2];
    FontRect rect;
    PlaneSlot digitPlane;
    PlaneSlot framePlane;
    s32 colourIndex;
    s32 stateMask;

    colourIndex = x3_xglFontGetDepthIndex();
    stateMask = x3_xglFontGetStateMask();
    origin[0] = x3_gMainGlobals[0].counterBoxX;
    origin[1] = x3_gMainGlobals[0].counterBoxY;
    x3_xglFontSetDepthIndex(0x00FFFF01);
    rect.left = CELL_GS_X((s32)origin[0]);
    rect.top = CELL_GS_Y((s32)origin[1]);
    rect.right = CELL_GS_X((s32)origin[0] + 65);
    rect.bottom = CELL_GS_Y((s32)origin[1] + 55);
    x3_fontQueueRectTwoColors(&rect, 0, x3_gMainGlobals[0].counterBoxFade << 24, 0x101);
    x3_hudShadowRuleDraw((s32)(origin[0] + 3.0f), (s32)(origin[1] + 55.0f), 0x3F, x3_gMainGlobals[0].counterBoxFade);
    x3_njPlaneInit(&digitPlane.plane);
    x3_njPlaneSetTint(&digitPlane.plane, 255.0f, 92.0f, 92.0f);
    x3_njPlaneSetLevel(&digitPlane.plane, (f32)x3_gMainGlobals[0].counterBoxFade);
    x3_njPlaneSetMode(&digitPlane.plane, 2);
    x3_njPlaneSetOffset(&digitPlane.plane, origin[0] + 50.0f, origin[1] + 27.0f);
    x3_njPlaneDrawDigitsLeft(&digitPlane.plane, x3_gMainGlobals[0].counterValue, 2, 0);
    x3_njPlaneInit(&framePlane.plane);
    x3_njPlaneSetMode(&framePlane.plane, 16);
    x3_njPlaneSetOffset(&framePlane.plane, origin[0] + 3.0f, origin[1] + 7.0f);
    x3_njPlaneSetSize(&framePlane.plane, 52.0f, 17.0f);
    x3_njPlaneSetBounds(&framePlane.plane, 0, 0, 52, 17);
    x3_njPlaneSetLevel(&framePlane.plane, (f32)x3_gMainGlobals[0].counterBoxFade);
    x3_njPlaneDrawGlyph(&framePlane.plane, 18, 0);
    x3_fontQueueColorState(stateMask);
    x3_xglFontSetDepthIndex(colourIndex);
}

/* Shows captionText as the caption line: resets the plane block, sets draw flags A and B, then sets the layout text
 * (actionBannerSetText). */
void x3_entryCaptionShow(const char *captionText, s32 entryDrawFlagB, s32 entryDrawFlagA) {
    x3_actionBannerInit();
    x3_actionBannerSetColour(entryDrawFlagA);
    x3_actionBannerSetIcon(entryDrawFlagB);
    x3_actionBannerSetText(captionText);
}

/* Hides the caption line: resets the plane block and sets the layout text to 0. */
void x3_entryCaptionHide(void) {
    x3_actionBannerInit();
    x3_actionBannerSetText(0);
}

struct XenoActor;
/* The actor of the label slot (battleHudWidgets.c still declares it as a word). */
void x3_unitMarkerBind(struct XenoActor *actor);

/* Binds actor to a label slot (unitMarkerBind). The original declared no argument and passed the caller's first
 * argument on: the robo_menu caller passes the actor. */
void x3_labelSlotBindActor(struct XenoActor *actor) {
    x3_unitMarkerBind(actor);
}

void x3_unitMarkersReset(void);

/* Resets the label slots (unitMarkersReset, tu374.c). */
void x3_entryLabelSlotsReset(void) {
    x3_unitMarkersReset();
}

void x3_bannerStart(void);
void x3_bannerSetIcon(s8 sceneLinkSetting);

/* Stores iconNumber as the start bonus banner icon (bannerSetIcon, tu375.c), then starts the banner (bannerStart). */
void x3_esBonusBannerShow(s8 iconNumber) {
    x3_bannerSetIcon(iconNumber);
    x3_bannerStart();
}

void x3_bannerStop(void);

/* Ends the banner: clears its state counters (bannerStop, tu375.c). */
void x3_esBonusBannerEnd(void) {
    x3_bannerStop();
}

extern s32 x3_gLayoutPointTable[32];
u8 *x3_hudTextLookup(s32 key);
void x3_xglFontBindAtlas(void);

/* Draws the caption text record (hudTextLookup(49)) over a dark rect at the gLayoutPointTable[30..31] cell. */
void x3_layoutDrawCaptionBox(void) {
    NjTextRecord textRecord;
    FontRect rect;
    s32 colourIndex;
    s32 stateMask;
    s32 cellX;
    s32 cellY;

    colourIndex = x3_xglFontGetDepthIndex();
    stateMask = x3_xglFontGetStateMask();
    x3_xglFontSetDepthIndex(0x00FFFFF1);
    x3_xglFontBindAtlas();
    textRecord.x = x3_gLayoutPointTable[30] + 10;
    textRecord.y = x3_gLayoutPointTable[31];
    textRecord.planeMode = 0;
    textRecord.fontSize = 18;
    textRecord.text = (const char *)x3_hudTextLookup(49);
    textRecord.tint[0] = 72.0f;
    textRecord.tint[1] = 119.0f;
    textRecord.tint[2] = 114.0f;
    textRecord.level = 128.0f;
    cellX = (u16)x3_gLayoutPointTable[30];
    cellY = (u16)x3_gLayoutPointTable[31];
    rect.left = CELL_GS_X(cellX);
    rect.top = CELL_GS_Y(cellY);
    rect.right = CELL_GS_X(cellX + 100);
    rect.bottom = CELL_GS_Y(cellY + 19);
    x3_fontQueueRectTwoColors(&rect, 0x60000000, 0, 0x101);
    x3_njPlaneDrawTextRecord(&textRecord);
    x3_fontQueueColorState(stateMask);
    x3_xglFontSetDepthIndex(colourIndex);
}