#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_drop_weapon.h"
#include "ov12/rg_get_frame_time.h"

/* Transparency a dropped weapon loses each tick. */
#define RG_DROP_WEAPON_FADE_STEP 0.15f

/* Defined here: the assert strings. */
const char x1_dropWeaponAssertDropNotNil[] = "pDrop != NIL";
const char x1_dropWeaponSourcePath[] = "../rg_drop_weapon.euc.c";

static void _InitDrop(RgDropWeapon *pDrop, XrgActor *x1_actor);
static void x1__PassTime(RgChar *pChar, float deltaTime);

/* Fades the dropped weapon actor by one step per tick. A drop without an actor is marked hidden, and a hidden drop is
 * freed. */
static void x1__PassTime(RgChar *pChar, float deltaTime) {
    RgDropWeapon *pDrop;
    XrgActor *x1_actor;
    int hidden;
    float transparency;
    float clampedTransparency;

    pDrop = (RgDropWeapon *)pChar;
    if (pDrop == 0) {
        x1_assert_prog(x1_dropWeaponAssertDropNotNil, x1_dropWeaponSourcePath, 34);
    }

    hidden = pDrop->hidden;
    x1_actor = pDrop->x1_actor;
    if (hidden == 0) {
        if (x1_actor == 0) {
            pDrop->hidden = 1;
            return;
        }
        {
            if (x1_RgShownTrack && pDrop->shownSerial != x1_RgShownSerial) {
                pDrop->transparencyBefore = pDrop->transparency < 0.0f ? 0.0f : (pDrop->transparency > 1.0f ? 1.0f : pDrop->transparency);
                pDrop->shownSerial = x1_RgShownSerial;
            }
            transparency = pDrop->transparency - RG_DROP_WEAPON_FADE_STEP;
            pDrop->transparency = transparency;
            clampedTransparency = 0.0f;
            if (!(transparency < 0.0f)) {
                if (!(transparency < 0.0f)) {
                    clampedTransparency = 1.0f;
                    if (!(transparency > 1.0f)) {
                        clampedTransparency = transparency;
                    }
                }
                x1_XrgActorSetTransparent(x1_actor, clampedTransparency);
                return;
            }
            x1_XrgActorSetDraw(x1_actor, 0);
            return;
        }
    } else {
        do {
            x1_RgCharFree(pChar);
        } while (0);
    }
    return;
}

/* Draws the actor of a drop weapon unless the drop is hidden. */
static void x1__Disp(RgDropWeapon *pDrop) {
    XrgActor *x1_actor;

    if (pDrop == 0) {
        x1_assert_prog(x1_dropWeaponAssertDropNotNil, x1_dropWeaponSourcePath, 61);
    }
    if (pDrop->hidden == 0) {
        x1_actor = pDrop->x1_actor;
        if (x1_actor != 0) {
            /* A picture between two logic frames shows the fade on its way from the factor before. */
            if (x1_RgShownTrack && x1_RgShownReached < 1.0f && pDrop->shownSerial == x1_RgShownSerial &&
                !(pDrop->transparency < 0.0f)) {
                float after = pDrop->transparency > 1.0f ? 1.0f : pDrop->transparency;

                x1_XrgActorSetTransparent(x1_actor, x1_RgShownBetween(pDrop->transparencyBefore, after));
            }
            /*
             * The original calls XrgActorDraw with jal and returns through
             * the epilogue, not a sibling jump. The compiler keeps the call
             * out of tail position only inside a loop, so the do/while (0)
             * stays.
             */
            do {
                x1_XrgActorDraw(x1_actor);
            } while (0);
        }
    }
}

static void x1__Destruct(RgChar *pChar) {
    RgDropWeapon *pDrop = (RgDropWeapon *)pChar;

    if (pDrop == 0) {
        x1_assert_prog(x1_dropWeaponAssertDropNotNil, x1_dropWeaponSourcePath, 75);
    }
    if (pDrop->x1_actor != 0) {
        x1_DisposeXrgActor(pDrop->x1_actor);
    }
}

/* Installs the destruct, pass-time and display methods, and sets the actor, hidden flag and transparency. */
static void _InitDrop(RgDropWeapon *pDrop, XrgActor *x1_actor) {
    if (pDrop == 0) {
        x1_assert_prog(x1_dropWeaponAssertDropNotNil, x1_dropWeaponSourcePath, 86);
    }
    x1_RgCharDestructMethod(&pDrop->rgChar, x1__Destruct);
    x1_RgCharPassTimeMethod(&pDrop->rgChar, x1__PassTime);
    x1_RgCharDispMethod(&pDrop->rgChar, (void (*)(RgChar *))x1__Disp);
    pDrop->hidden = 0;
    pDrop->x1_actor = x1_actor;
    pDrop->transparency = 1.0f;
    pDrop->shownSerial = 0;
    pDrop->transparencyBefore = 1.0f;
}

RgDropWeapon *x1_CreateRgDropWeapon(XrgActor *x1_actor) {
    RgDropWeapon *pDrop;

    pDrop = (RgDropWeapon *)x1_RgCharAlloc(sizeof(RgDropWeapon), RG_CHAR_TYPE_DROP_WEAPON);
    _InitDrop(pDrop, x1_actor);
    return pDrop;
}
