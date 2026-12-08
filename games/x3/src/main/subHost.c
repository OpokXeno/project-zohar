#include "common.h"

#include "main/subHost.h"

/* Initialises a sub-host record (a plane with a string on it, used for the boxed texts of the battle HUD): its njPlane
 * at offset 0, the string at 0xD0 with its style flags, the text offset and the frame level. Called by
 * commandListStateAInit. */
void x3_subHostInit(SubHost *host, s32 styleFlags) {
    x3_njPlaneInit(&host->plane);
    x3_njStringReset(&host->subString);
    x3_njStringSetFlags(&host->subString, styleFlags);
    host->pointX = 0.0f;
    host->pointY = 0.0f;
    host->frameLevel = 0;
}

/* Sets the text of the sub-host string (njStringSetLineText is the text setter of the line API). */
void x3_subHostSetText(SubHost *host, const char *text) {
    x3_njStringSetLineText(&host->subString, text);
}

/* Stores the text offset (pointX, pointY) in the sub-host record and moves its string to (stringX, stringY). */
void x3_subHostSetTextOffset(SubHost *host, f32 pointX, f32 pointY, s32 stringX, s32 stringY) {
    host->pointX = pointX;
    host->pointY = pointY;
    x3_njStringSetPosition(&host->subString, (f32)stringX, (f32)stringY);
}

/* Sets the color of the sub-host string. */
void x3_subHostSetColor(SubHost *host, s32 red, s32 green, s32 blue) {
    x3_njStringSetColor(&host->subString, red, green, blue);
}

/* Sets the colour (tint, a packed word) of the sub-host string; it does not set a style. */
void x3_subHostSetTint(SubHost *host, u64 rgba) {
    x3_njStringSetTint(&host->subString, rgba);
}

/* Sets the alpha of the sub-host string. */
void x3_subHostSetAlpha(SubHost *host, s32 alpha) {
    x3_njStringSetAlpha(&host->subString, alpha);
}

/* Sets the flags of the sub-host string. */
void x3_subHostSetStyleFlags(SubHost *host, s32 styleFlags) {
    x3_njStringSetFlags(&host->subString, styleFlags);
}
