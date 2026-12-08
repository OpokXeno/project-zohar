#ifndef INCLUDE_MAIN_MENUPAD_H
#define INCLUDE_MAIN_MENUPAD_H

#include "shared.h"

/* Menu pad snapshot at gMenuPad (pad 0, masked once per frame). */
typedef struct MenuPad {
    u16 directionHeld;            /* +0x00 */
    u16 directionPressed;         /* +0x02: the buttons pressed this frame */
    u16 repeated;                 /* +0x04: the repeated-buttons word */
    u16 previousDirectionPressed; /* +0x06 */
    u16 groupPressed;             /* +0x08 */
    u16 groupRepeated;            /* +0x0A: the repeated directions of the stick */
    s8 rightStickX;               /* +0x0C */
    s8 rightStickY;               /* +0x0D */
    s8 leftStickX;                /* +0x0E */
    s8 leftStickY;                /* +0x0F */
} MenuPad;

extern MenuPad x3_gMenuPad[];

MenuPad *x3_menuPadGet(void);

void x3_menuPadReset(void);

s32 x3_menuPadPressedTest(s32 mask);

#endif /* INCLUDE_MAIN_MENUPAD_H */
