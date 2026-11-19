/*
 * OV12 original TU 38: 0x00a22a78..0x00a239d0 (17 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/rg_disp_gameinfo.h"
#include "ov12/rg_geom_point.h"
#include "ov12/rg_get_frame_time.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_error.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_battle_common_data.h"
#include "ov12/rg_robot.h"
#include "ov12/rg_weapon.h"
#include "ov12/rg_bxx.h"

/* RgDispGameInfo.state: how the marker follows the sub robot. */
#define RG_DISP_GAME_INFO_TRACKING 0 /* shown, following the target in 3D */
#define RG_DISP_GAME_INFO_FADE_OUT 1 /* fading out */
#define RG_DISP_GAME_INFO_HIDDEN 2   /* hidden, parked at the 2D offset */
#define RG_DISP_GAME_INFO_FADE_IN 3  /* fading in (also while confused) */

#define RG_DISP_GAME_INFO_FADE_STEP 0.1f
/* Radius in pixels the 3D marker is clamped to around the screen center. */
#define RG_DISP_GAME_INFO_CLAMP_RADIUS 180.0f
/* Distance in world units beyond which the marker's closeness factor is zero. */
#define RG_DISP_GAME_INFO_FAR_DISTANCE 50.0f
/* Weapon indicator intensity: BRIGHT when the weapon is not busy, DIM when it is. */
#define RG_DISP_GAME_INFO_BRIGHT 0x80
#define RG_DISP_GAME_INFO_DIM 0x20
#define RG_DISP_GAME_INFO_ALPHA_MAX 127
#define RG_DISP_GAME_INFO_WEAPON_SLOTS 3

/* Rectangle mode: jitter, angle, scale and picture size flags, and anchor value 5 in the low bits. */
#define RG_DISP_GAME_INFO_COLOR_RECT_MODE                                                                              \
    (XRG_PAINT2D_MODE_JITTER | XRG_PAINT2D_MODE_ANGLE | XRG_PAINT2D_MODE_SCALE | XRG_PAINT2D_MODE_PIC_SIZE | 5)

/* Strings defined at the end of this file: marker picture names and the state error. */
extern const char x1_dispGameInfoUnknownLockOnStateFormat[];
extern const char x1_dispGameInfoPicture001Name[];
extern const char x1_dispGameInfoPicture002Name[];
extern const char x1_dispGameInfoPicture003Name[];
extern const char x1_dispGameInfoPolygonPictureName[];
extern const char x1_dispGameInfoPicture011Name[];
extern const char x1_dispGameInfoPicture012Name[];
extern const char x1_dispGameInfoPicture013Name[];
extern const char x1_dispGameInfoPicture014Name[];
/* Defined here: dispGameInfoPictureNotFoundFormat ("not exist '%s' picture"), before _paint_one_texture_alpha. */
extern const char x1_dispGameInfoPictureNotFoundFormat[];

const char x1_dispGameInfoAssertInfoNotNil[16] = "pInfo != NIL";
const char x1_dispGameInfoSourcePath[32] = "../rg_disp_gameinfo.euc.c";

/* Sets the default state of a marker info block and creates its paint object. */
void x1__InitInfo(RgDispGameInfo *pInfo) {
    RgBxx *dispTex;
    XrgPaint2D *paint;

    if (pInfo == 0) {
        x1_assert_prog(x1_dispGameInfoAssertInfoNotNil, x1_dispGameInfoSourcePath, 73);
    }
    pInfo->hostRobot = 0;
    pInfo->subRobot = 0;
    dispTex = x1_RgBattleCommonDataGetDispTex(x1_InstanceOfRgBattleCommonData());
    pInfo->value1 = 1.0f;
    pInfo->alpha = 1.0f;
    pInfo->state = RG_DISP_GAME_INFO_HIDDEN;
    pInfo->studio = -2;
    pInfo->dispTex = dispTex;
    paint = x1_CreateXrgPaint2D_sub(x1_dispGameInfoSourcePath, 90);
    pInfo->paint = paint;
    x1_XrgPaint2DSetDrawPrio(paint, 4);
    x1_XrgPaint2DSetDrawID(pInfo->paint, pInfo->studio);
    pInfo->swayPhase = 0;
    pInfo->pulsePhase = 0;
    pInfo->swayBefore = 0.0f;
    pInfo->pulseBefore = 0.0f;
    pInfo->alphaBefore = pInfo->alpha;
    x1_XrgClearVector(pInfo->anchor);
}

void x1__DisposeInfo(RgDispGameInfo *pInfo) {
    if (pInfo == 0) {
        x1_assert_prog(x1_dispGameInfoAssertInfoNotNil, x1_dispGameInfoSourcePath, 100);
    }
    x1_DisposeXrgPaint2D_sub(pInfo->paint, x1_dispGameInfoSourcePath, 101);
}

void x1__SetHostRobot(RgDispGameInfo *pInfo, RgStatus *hostRobot) {
    if (pInfo == 0) {
        x1_assert_prog(x1_dispGameInfoAssertInfoNotNil, x1_dispGameInfoSourcePath, 108);
    }
    pInfo->hostRobot = hostRobot;
}

void x1__SetSubRobot(RgDispGameInfo *pInfo, RgStatus *subRobot) {
    if (pInfo == 0) {
        x1_assert_prog(x1_dispGameInfoAssertInfoNotNil, x1_dispGameInfoSourcePath, 114);
    }
    pInfo->subRobot = subRobot;
}

/* Only checks pInfo; the sway and pulse phases advance in _DispInfo. */
void x1__PassTimeInfo(RgDispGameInfo *pInfo, float deltaTime) {
    if (pInfo == 0) {
        x1_assert_prog(x1_dispGameInfoAssertInfoNotNil, x1_dispGameInfoSourcePath, 122);
    }
}

const char x1_dispGameInfoPictureNotFoundFormat[24] = "not exist '%s' picture";

/* Draws the named picture from the display texture at (x, y) with blendMode; reports an error when it is missing. */
void x1__paint_one_texture_alpha(RgDispGameInfo *pInfo, const char *pictureName, int x, int y, int blendMode) {
    RgBxxPic *pic;

    pic = x1_RgBxxGetPic(pInfo->dispTex, pictureName);
    if (pic == 0) {
        x1_RgError(x1_dispGameInfoPictureNotFoundFormat, x1_dispGameInfoSourcePath, 133, pictureName);
    }
    x1_XrgPaint2DUseTexture(pInfo->paint, pic);
    x1_XrgPaint2DAlpha(pInfo->paint, blendMode);
    x1_XrgPaint2DDrawXYWH(pInfo->paint, XRG_PAINT2D_MODE_PIC_SIZE, x, y, 0, 0);
}

void x1__paint_one_texture(RgDispGameInfo *pInfo, const char *pictureName, int x, int y) {
    x1__paint_one_texture_alpha(pInfo, pictureName, x, y, 0);
}

/* Binds the named picture as the paint texture and sets its blend mode; reports an error when it is missing. */
void x1__paint_set_tex_alpha(RgDispGameInfo *pInfo, const char *pictureName, int blendMode) {
    RgBxxPic *pic;

    pic = x1_RgBxxGetPic(pInfo->dispTex, pictureName);
    if (pic == 0) {
        x1_RgError(x1_dispGameInfoPictureNotFoundFormat, x1_dispGameInfoSourcePath, 150, pictureName);
    }
    x1_XrgPaint2DUseTexture(pInfo->paint, pic);
    x1_XrgPaint2DAlpha(pInfo->paint, blendMode);
}

/* Draws a colour rectangle at (x, y) with the given angle and scale; intensity sets its red, green and blue. */
void x1__paint_xy_color(RgDispGameInfo *pInfo, int x, int y, float angle, float scale, int intensity) {
    XrgPaint2DRGBA color = {intensity, intensity, intensity, RG_DISP_GAME_INFO_ALPHA_MAX};
    XrgPaint2DRect rectangle;

    x1_InitXrgPaint2DRect(&rectangle, RG_DISP_GAME_INFO_COLOR_RECT_MODE);
    rectangle.x = x;
    rectangle.y = y;
    rectangle.scale = scale;
    rectangle.angle = angle;
    x1_XrgPaint2DColor(pInfo->paint, &color);
    x1_XrgPaint2DDrawRect(pInfo->paint, &rectangle);
}

/*
 * Draws the lock-on marker of the sub robot as seen from the host robot: advances the
 * sway and pulse phases, updates the fade state, then paints the marker and the weapon indicators.
 */
void x1__DispInfo(RgDispGameInfo *pInfo) {
    RgVector hostPos;
    RgVector subPos;
    RgVector delta;
    RgVector anchor;
    RgStatus *hostRobot;
    RgGeomPoint *hostGeom;
    RgGeomPoint *subGeom;
    RgWeapon *weapon;
    XrgPaint2DOffsetOverride *offsetBlock;
    XrgPaint2D *paint;
    unsigned int flags;
    int confused;
    float spread;
    float glow;
    float clamped;
    float distance;
    float alpha;
    float angle;
    float radius;
    float xArm;
    float yArm;
    float cosWeighted;
    float sinWeighted;
    float a4;
    float a5;
    float wrapped5;
    float swayShown;
    float pulseShown;
    float unit;
    int y;
    int x;
    int sway;
    int intensity;
    unsigned int state;

    paint = pInfo->paint;
    if (pInfo->subRobot != 0) {
        const float pi = XRG_PI;

        offsetBlock = &pInfo->offset;
        /* The phases advance once per logic frame: the pictures between two of them draw the
         * phase on its way from the one before. */
        if (x1_RgShownTick) {
            pInfo->swayBefore = pInfo->swayPhase;
            pInfo->pulseBefore = pInfo->pulsePhase;
            pInfo->alphaBefore = pInfo->alpha;
            a4 = pInfo->swayPhase + 0.09817477f;
            while (a4 > pi) {
                a4 -= XRG_TWO_PI;
            }
            if (a4 < -XRG_PI) {
                do {
                    a4 += XRG_TWO_PI;
                } while (a4 < -XRG_PI);
            }
            pInfo->swayPhase = a4;
            wrapped5 = pInfo->pulsePhase + 0.33379424f;
            while (wrapped5 > XRG_PI) {
                wrapped5 -= XRG_TWO_PI;
            }
            if (wrapped5 < -XRG_PI) {
                do {
                    wrapped5 += XRG_TWO_PI;
                } while (wrapped5 < -XRG_PI);
            }
            pInfo->pulsePhase = wrapped5;
        }
        swayShown = x1_RgShownBetweenAngle(pInfo->swayBefore, pInfo->swayPhase);
        pulseShown = x1_RgShownBetweenAngle(pInfo->pulseBefore, pInfo->pulsePhase);

        flags = x1_RgRobotGetStatusFlags(pInfo->hostRobot);
        hostRobot = pInfo->hostRobot;
        hostGeom = x1_RgRobotGetGeom(hostRobot);
        subGeom = x1_RgRobotGetGeom(pInfo->subRobot);
        x1___RgGeomPointGetPos(hostGeom, hostPos, x1_dispGameInfoSourcePath, 201);
        x1___RgGeomPointGetPos(subGeom, subPos, x1_dispGameInfoSourcePath, 202);
        confused = x1_RgRobotIsConfused(hostRobot);
        x1_XrgSubVector(delta, hostPos, subPos);
        distance = x1_XrgLengthVector(delta);
        clamped = distance < 0.0f
                      ? 0.0f
                      : (RG_DISP_GAME_INFO_FAR_DISTANCE < distance ? RG_DISP_GAME_INFO_FAR_DISTANCE : distance);
        unit = 1.0f;
        distance = unit - clamped / RG_DISP_GAME_INFO_FAR_DISTANCE;
        alpha = unit;
        unit = distance;
        spread = (distance - 0.5f) * XRG_HALF_PI;
        glow = 0.75f + distance * 0.6f;
        /* The marker follows the sub robot along its step of the last logic frame. */
        if (x1_RgShownReached < 1.0f) {
            RgVector oldPos;
            int axis;

            x1___RgGeomPointGetOldPos(subGeom, oldPos, x1_dispGameInfoSourcePath, 203);
            for (axis = 0; axis < 3; axis++) {
                subPos[axis] = x1_RgShownBetween(oldPos[axis], subPos[axis]);
            }
        }

        /* While the host is confused, the marker jitters around the host and fades in. */
        if (confused != 0) {
            if (x1_RgShownTick) {
                pInfo->anchor[0] = hostPos[0] + x1_XrgRand(-50.0f, 50.0f);
                pInfo->anchor[1] = hostPos[1] + x1_XrgRand(-10.0f, 10.0f);
                pInfo->anchor[2] = hostPos[2] + x1_XrgRand(-50.0f, 50.0f);
                pInfo->anchor[3] = alpha;
            }
            x1_XrgPaint2DOffset3DForce(paint, pInfo->anchor, RG_DISP_GAME_INFO_CLAMP_RADIUS);
            if (x1_RgShownTick) {
                pInfo->alpha = alpha;
                pInfo->state = RG_DISP_GAME_INFO_FADE_IN;
            }
        } else {
            /* Fade the marker in or out, or track the sub robot, by its state. */
            state = pInfo->state;
            switch (state) {
            case RG_DISP_GAME_INFO_FADE_OUT:
                if (x1_RgShownTick) {
                    pInfo->alpha -= RG_DISP_GAME_INFO_FADE_STEP;
                    if (pInfo->alpha < 0.0f) {
                        pInfo->alpha = 0.0f;
                        pInfo->state = RG_DISP_GAME_INFO_HIDDEN;
                    }
                }
                /* fallthrough */
            case RG_DISP_GAME_INFO_HIDDEN:
                if (x1_RgShownTick && (flags & 1)) {
                    pInfo->state = RG_DISP_GAME_INFO_FADE_IN;
                }
                x1_XrgPaint2DOffset2D(paint, offsetBlock->cx, offsetBlock->cy);
                pInfo->alpha = 0.0f;
                break;
            case RG_DISP_GAME_INFO_FADE_IN:
                if (x1_RgShownTick) {
                    pInfo->alpha += RG_DISP_GAME_INFO_FADE_STEP;
                    if (pInfo->alpha > alpha) {
                        pInfo->alpha = alpha;
                        pInfo->state = RG_DISP_GAME_INFO_TRACKING;
                    }
                }
                /* fallthrough */
            case RG_DISP_GAME_INFO_TRACKING:
                if (x1_RgShownTick && (flags & 1) == 0) {
                    pInfo->state = RG_DISP_GAME_INFO_FADE_OUT;
                }
                x1_XrgPaint2DOffset3DForce(paint, subPos, RG_DISP_GAME_INFO_CLAMP_RADIUS);
                break;
            default: x1_RgError(x1_dispGameInfoUnknownLockOnStateFormat, x1_dispGameInfoSourcePath, 263, pInfo->state); break;
            }
        }
        x1_XrgPaint2DOffsetResult(pInfo->paint, offsetBlock);
        alpha = x1_RgShownBetween(pInfo->alphaBefore, pInfo->alpha);
        x1__paint_set_tex_alpha(pInfo, x1_dispGameInfoPicture001Name, XRG_PAINT2D_BLEND_ADD);
        x1__paint_xy_color(pInfo, 0, 0, spread, alpha, RG_DISP_GAME_INFO_BRIGHT);
        x1__paint_set_tex_alpha(pInfo, x1_dispGameInfoPicture002Name, XRG_PAINT2D_BLEND_ADD);
        x1__paint_xy_color(pInfo, 0, 0, 0.0f, alpha, RG_DISP_GAME_INFO_BRIGHT);
        x1__paint_set_tex_alpha(pInfo, x1_dispGameInfoPicture003Name, XRG_PAINT2D_BLEND_ADD);
        x1__paint_xy_color(pInfo, 0, 0, 0.0f, alpha * glow, RG_DISP_GAME_INFO_BRIGHT);

        /* Put the marker on the offset arm, pulsing its length; without an offset it sways at the centre. */
        if (pInfo->state == RG_DISP_GAME_INFO_TRACKING) {
            if (confused == 0) {
                if (offsetBlock->flag != 0) {
                    angle = atan2f(offsetBlock->direction[1], offsetBlock->direction[0]);
                    a5 = pulseShown;
                    while (a5 > XRG_PI) {
                        a5 -= XRG_TWO_PI;
                    }
                    if (a5 < -XRG_PI) {
                        do {
                            a5 += XRG_TWO_PI;
                        } while (a5 < -XRG_PI);
                    }
                    radius = 5.0f * sinf(a5);
                    xArm = cosf(angle) * radius;
                    yArm = sinf(angle) * radius;
                    angle += XRG_HALF_PI;
                    cosWeighted = cosf(-angle) * xArm;
                    x = (int)(cosWeighted - sinf(-angle) * yArm);
                    sinWeighted = sinf(-angle) * xArm;
                    y = (int)(sinWeighted + cosf(-angle) * yArm);
                } else {
                    y = 0;
                    x = 0;
                    angle = swayShown;
                }
                x1__paint_set_tex_alpha(pInfo, x1_dispGameInfoPolygonPictureName, XRG_PAINT2D_BLEND_ADD);
                x1__paint_xy_color(pInfo, x, y, angle, 1.0f, RG_DISP_GAME_INFO_BRIGHT);
            }
        }

        /* Show the indicators of the first three weapons once the marker is visible enough. */
        if (0.3f < pInfo->alpha) {
            sway = (int)(sinf(4.0f * swayShown) * 8.0f);
            weapon = x1_RgRobotGetWeapon(hostRobot, 0);
            if (weapon != 0 && x1_RgWeaponIsTargetting(weapon) != 0 && 0.0f < x1_RgWeaponGetShotNum(weapon)) {
                intensity = RG_DISP_GAME_INFO_BRIGHT;
                if (x1_RgWeaponIsNotBusy(weapon) == 0) {
                    intensity = RG_DISP_GAME_INFO_DIM;
                }
                x1__paint_set_tex_alpha(pInfo, x1_dispGameInfoPicture011Name, XRG_PAINT2D_BLEND_ADD);
                x1__paint_xy_color(pInfo, sway - 0x30, 0, 0.0f, 1.0f, intensity);
            }
            weapon = x1_RgRobotGetWeapon(hostRobot, 1);
            if (weapon != 0 && x1_RgWeaponIsTargetting(weapon) != 0 && 0.0f < x1_RgWeaponGetShotNum(weapon)) {
                intensity = RG_DISP_GAME_INFO_BRIGHT;
                if (x1_RgWeaponIsNotBusy(weapon) == 0) {
                    intensity = RG_DISP_GAME_INFO_DIM;
                }
                x1__paint_set_tex_alpha(pInfo, x1_dispGameInfoPicture012Name, XRG_PAINT2D_BLEND_ADD);
                x1__paint_xy_color(pInfo, 0x30 - sway, 0, 0.0f, 1.0f, intensity);
            }
            weapon = x1_RgRobotGetWeapon(hostRobot, 2);
            if (weapon != 0 && x1_RgWeaponIsTargetting(weapon) != 0 && 0.0f < x1_RgWeaponGetShotNum(weapon)) {
                sway -= 0x30;
                intensity = RG_DISP_GAME_INFO_BRIGHT;
                if (x1_RgWeaponIsNotBusy(weapon) == 0) {
                    intensity = RG_DISP_GAME_INFO_DIM;
                }
                x1__paint_set_tex_alpha(pInfo, x1_dispGameInfoPicture013Name, XRG_PAINT2D_BLEND_ADD);
                x1__paint_xy_color(pInfo, 0, sway, 0.0f, 1.0f, intensity);
                x1__paint_set_tex_alpha(pInfo, x1_dispGameInfoPicture014Name, XRG_PAINT2D_BLEND_ADD);
                x1__paint_xy_color(pInfo, 0, -sway, 0.0f, 1.0f, intensity);
            }
        }
    }
    x1_XrgPaint2DFlush(pInfo->paint);
}

RgDispGameInfo *x1_CreateRgDispGameInfo(RgBxx *dispTex) {
    RgDispGameInfo *pInfo;

    pInfo = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), RG_DISP_GAME_INFO_SIZE, x1_dispGameInfoSourcePath, 360);
    x1__InitInfo(pInfo);
    return pInfo;
}

void x1_DisposeRgDispGameInfo(RgDispGameInfo *pInfo) {
    if (pInfo == 0) {
        x1_assert_prog(x1_dispGameInfoAssertInfoNotNil, x1_dispGameInfoSourcePath, 367);
    }
    x1__DisposeInfo(pInfo);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pInfo, x1_dispGameInfoSourcePath, 369);
}

void x1_RgDispGameInfoSetHostRobot(RgDispGameInfo *pInfo, RgStatus *hostRobot) {
    if (pInfo == 0) {
        x1_assert_prog(x1_dispGameInfoAssertInfoNotNil, x1_dispGameInfoSourcePath, 378);
    }
    x1__SetHostRobot(pInfo, hostRobot);
}

void x1_RgDispGameInfoSetSubRobot(RgDispGameInfo *pInfo, RgStatus *subRobot) {
    if (pInfo == 0) {
        x1_assert_prog(x1_dispGameInfoAssertInfoNotNil, x1_dispGameInfoSourcePath, 385);
    }
    x1__SetSubRobot(pInfo, subRobot);
}

void x1_RgDispGameInfoSetStudio(RgDispGameInfo *pInfo, int studio) {
    if (pInfo == 0) {
        x1_assert_prog(x1_dispGameInfoAssertInfoNotNil, x1_dispGameInfoSourcePath, 394);
    }
    pInfo->studio = studio;
    x1_XrgPaint2DSetDrawID(pInfo->paint, studio);
}

void x1_RgDispGameInfoPassTime(RgDispGameInfo *pInfo, float deltaTime) {
    if (pInfo == 0) {
        x1_assert_prog(x1_dispGameInfoAssertInfoNotNil, x1_dispGameInfoSourcePath, 405);
    }
    x1__PassTimeInfo(pInfo, deltaTime);
}

void x1_RgDispGameInfoDisplay(RgDispGameInfo *pInfo) {
    if (pInfo == 0) {
        x1_assert_prog(x1_dispGameInfoAssertInfoNotNil, x1_dispGameInfoSourcePath, 411);
    }
    x1__DispInfo(pInfo);
}

const char x1_dispGameInfoUnknownLockOnStateFormat[24] = "unknown lock-on-stat %d";

const char x1_dispGameInfoPicture001Name[8] = "001.bmp";

const char x1_dispGameInfoPicture002Name[8] = "002.bmp";

const char x1_dispGameInfoPicture003Name[8] = "003.bmp";

const char x1_dispGameInfoPolygonPictureName[16] = "polygon.bmp";

const char x1_dispGameInfoPicture011Name[8] = "011.bmp";

const char x1_dispGameInfoPicture012Name[8] = "012.bmp";

const char x1_dispGameInfoPicture013Name[8] = "013.bmp";

const char x1_dispGameInfoPicture014Name[8] = "014.bmp";
