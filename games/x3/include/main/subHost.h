#ifndef INCLUDE_MAIN_SUBHOST_H
#define INCLUDE_MAIN_SUBHOST_H

#include "main/njPlane.h"
#include "main/njString.h"

/* A plane with a string on it, used for the boxed texts of the battle HUD. */
typedef struct SubHost {
    NjPlane plane;      /* 0x00 the box: offset and size, tint and level */
    u8 planeTail[0x40]; /* 0x80 the tail of the plane object */
    f32 pointX;         /* 0xC0 text offset inside the box */
    f32 pointY;         /* 0xC4 */
    u8 unk_C8[0x8];
    NjString subString; /* 0xD0 the string (line API) */
    u8 frameLevel;      /* the level of the frame drawn by subHostDrawFrame */
} SubHost;

_Static_assert(offsetof(SubHost, subString) == 0xD0, "the string lies at +0xD0");

void x3_subHostInit(SubHost *host, s32 styleFlags);
void x3_subHostSetText(SubHost *host, const char *text);
void x3_subHostSetTextOffset(SubHost *host, f32 pointX, f32 pointY, s32 stringX, s32 stringY);
void x3_subHostSetColor(SubHost *host, s32 red, s32 green, s32 blue);
void x3_subHostSetTint(SubHost *host, u64 rgba);
void x3_subHostSetAlpha(SubHost *host, s32 alpha);
void x3_subHostSetStyleFlags(SubHost *host, s32 styleFlags);
void x3_subHostSetFrameLevel(SubHost *host, u8 frameLevel);
void x3_subHostDrawFrame(SubHost *host);
void x3_subHostPlaceString(SubHost *host);

#endif /* INCLUDE_MAIN_SUBHOST_H */
