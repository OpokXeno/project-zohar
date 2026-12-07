#include "common.h"
#include "main/helpLine.h"

#include "shared.h"
#include "main/njPlane.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "main/xgl_2.h"
#include "engine/zgs_vec.h"
#include "main/xenoActor.h"
#include "main/m_math.h"
#include "main/cur_matrix_asm.h"
#include "main/xgl_light.h"
#include "main/damageNumbers.h"
#include "main/fontQueue.h"
#include "main/keyGuide.h"
#include "main/battleHudWidgets.h"

#define gDamageNumbers x3_gDamageNumbers

DamageNumberTable x3_gDamageNumbers;

/* Clears the 0x110-byte damage number slot at planeSlot. */
void x3_blockClear110(void *planeSlot) {
    memset(planeSlot, 0, 0x110);
}

/* Clears every damage number slot and resets its plane record. */
void x3_damageNumbersReset(void) {
    s32 groupNumber;
    s32 slotNumber;

    for (groupNumber = 0; groupNumber < 5; groupNumber++) {
        for (slotNumber = 0; slotNumber < 32; slotNumber++) {
            x3_blockClear110(&gDamageNumbers.groups[groupNumber][slotNumber]);
            x3_njPlaneInit(&gDamageNumbers.groups[groupNumber][slotNumber].plane);
            gDamageNumbers.groups[groupNumber][slotNumber].actor = 0;
        }
    }
}

/* Group world position (4 floats) of each group, read by damageNumberGroupPositionGet. They and the group actors are
 * defined in battleMarkerData.c. */
extern f32 x3_gDamageNumberGroupPositionsValue[5][4];
extern struct XenoActor *x3_gDamageNumberGroupActorPointers[5];
void x3_xenoActorJointPointTransform(XenoActor *actor, AlignedVector4 *result, s8 copyOnly);
float x3_xglCos(float angle);

/*
 * Starts a floating damage or heal number for an actor: reuses the actor's group or takes a free one, then fills the
 * first free slot and starts its life at 30 frames. markMask selects the word marks shown beside the number. The
 * scanned slots take the actor key too (kept: the store order).
 */
void x3_damageNumberSubmit(struct XenoActor *actor, s32 amount, s8 style, s32 markMask) {
    s32 slotNumber;
    s32 planeGroup;
    AlignedVector4 snapshot;
    AlignedVector4 actorPointA;
    AlignedVector4 actorPointB;
    float jitterRadius;
    float jitterX;
    float jitterY;
    float jitterZ;
    DamageNumberSlot *planeSlot;
    f32 *groupPosition;

    slotNumber = 0;
    if (amount < 0) {
        amount = 0;
    }
    planeGroup = 0;
    for (; slotNumber < 5; slotNumber++) {
        if (gDamageNumbers.groups[slotNumber][0].actor == actor) {
            planeGroup = slotNumber;
            break;
        }
    }
    if (slotNumber == 5) {
        for (slotNumber = 0; slotNumber < 5; slotNumber++) {
            if (gDamageNumbers.groups[slotNumber][0].actor == 0) {
                planeGroup = slotNumber;
                break;
            }
        }
    }
    for (slotNumber = 0; slotNumber < 32; slotNumber++) {
        planeSlot = &gDamageNumbers.groups[planeGroup][slotNumber];
        planeSlot->actor = actor;
        if (planeSlot->liveState <= 0) {
            planeSlot->markMask = 0;
            planeSlot->amount = amount;
            planeSlot->actor = actor;
            planeSlot->style = style;
            planeSlot->liveState = 1;
            planeSlot->markMask = markMask;
            planeSlot->lifeFrames = 30;
            x3_xenoActorJointPointTransform(planeSlot->actor, &planeSlot->worldPosition, 1);
            QuadwordCopyT0(&snapshot, &planeSlot->worldPosition);
            x3_XenoActorMulVector(planeSlot->actor, 2, &actorPointA, 0);
            x3_XenoActorMulVector(planeSlot->actor, 3, &actorPointB, 0);
            jitterRadius = (x3_MMathCalcDist(&actorPointA, &actorPointB) * 2) / 3.0f;
            switch (planeSlot->style) {
            case 3:
                jitterX = 0.0f;
                jitterY = -0.2f;
                jitterZ = 0.0f;
                break;
            case 1:
                jitterX = 0.0f;
                jitterY = 0.2f;
                jitterZ = 0.0f;
                break;
            case 4:
                jitterX = 0.0f;
                jitterY = 0.2f;
                jitterZ = 0.0f;
                break;
            case 2:
                jitterX = 0.0f;
                jitterY = 0.0f;
                jitterZ = 0.0f;
                break;
            case 5:
                jitterX = 0.0f;
                jitterY = 0.0f;
                jitterZ = 0.0f;
                break;
            default:
                jitterX = x3_xglSin(x3_MMathMakeRandom2PI()) * jitterRadius;
                jitterY = x3_xglCos(x3_MMathMakeRandom2PI()) * jitterRadius;
                jitterZ = x3_xglSin(x3_MMathMakeRandom2PI()) * jitterRadius;
                break;
            }
            planeSlot->worldPosition.x += jitterX;
            planeSlot->worldPosition.y += jitterY;
            planeSlot->worldPosition.z += jitterZ;
            x3_gDamageNumberGroupActorPointers[planeGroup] = actor;
            groupPosition = x3_gDamageNumberGroupPositionsValue[planeGroup];
            groupPosition[0] = planeSlot->worldPosition.x;
            groupPosition[1] = planeSlot->worldPosition.y;
            groupPosition[2] = planeSlot->worldPosition.z;
            groupPosition[3] = 1.0f;
            /* The original subtracted the snapshot (xyz) from the group position with a vector unit instruction. */
            zgs_vec_store(groupPosition, zgs_vec_sub_xyz(zgs_vec_load(groupPosition), zgs_vec_load(&snapshot)));
            planeSlot->level = 128.0f;
            planeSlot->animFrame = 34;
            if (planeSlot->markMask & 4) {
                planeSlot->markLevel[0] = 128.0f;
            }
            if (planeSlot->markMask & 2) {
                planeSlot->markLevel[1] = 128.0f;
            }
            if (planeSlot->markMask & 1) {
                planeSlot->markLevel[2] = 128.0f;
            }
            return;
        }
    }
}

/* Returns the world position record of the group owned by actor, or 0 when no group is owned by it. */
f32 *x3_damageNumberGroupPositionGet(struct XenoActor *actor) {
    s32 groupNumber;

    for (groupNumber = 0; groupNumber < 5; groupNumber++) {
        if (actor == x3_gDamageNumberGroupActorPointers[groupNumber]) {
            return x3_gDamageNumberGroupPositionsValue[groupNumber];
        }
    }
    return 0;
}

extern const char x3_gPlaneSlotDebugFormat[24];

void x3_xglFontDebugPrintf(s32 x, s32 y, const char *format, ...);

/* Debug print, no caller: prints "[group][slot]" at the screen position of every slot whose state is not 0. */
void x3_damageNumbersDebugPrint(void) {
    s32 groupNumber;
    s32 slotNumber;

    for (groupNumber = 0; groupNumber < 5; groupNumber++) {
        for (slotNumber = 0; slotNumber < 32; slotNumber++) {
            if (gDamageNumbers.groups[groupNumber][slotNumber].liveState != 0) {
                x3_xglFontDebugPrintf(50 * groupNumber + 10, 10 * slotNumber + 10, x3_gPlaneSlotDebugFormat, groupNumber,
                                   slotNumber);
            }
        }
    }
}

void x3_njPlaneSetLevel(NjPlane *plane, f32 level);
void x3_damageNumberGroupSortByLife(s32 planeGroup);
void x3__CurMatrixSet(Matrix4 *matrix);
void x3__CurSetViewScaleTrans(Vector4 *scale, Vector4 *translation);
int x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point);
XglCamera *x3_xglStudioGetActiveCamera(void);

/*
 * Steps every number: counts its life down, shrinks the digits, animates its word marks, projects the number to the
 * screen and places it. With drawFrame 0 an off-screen slot is skipped from the rest of its step.
 */
void x3_damageNumbersStep(s32 drawFrame) {
    s32 planeGroup;
    s32 slotNumber;
    s32 markIndex;
    s32 firstActiveMark;
    ScreenVector4 screen;
    struct {
        s32 x;
        s32 y;
    } cursor;
    XglCamera *camera;

    for (planeGroup = 0; planeGroup < 5; planeGroup++) {
        for (slotNumber = 0; slotNumber < 32; slotNumber++) {
            if (gDamageNumbers.groups[planeGroup][slotNumber].actor == 0) {
                gDamageNumbers.groups[planeGroup][slotNumber].liveState = 0;
            }
            if (gDamageNumbers.groups[planeGroup][slotNumber].liveState != 0) {
                gDamageNumbers.groups[planeGroup][slotNumber].lifeFrames -= 1;
                firstActiveMark = 3;
                for (markIndex = 2; markIndex >= 0; markIndex--) {
                    if (gDamageNumbers.groups[planeGroup][slotNumber].markLevel[markIndex] > 0.0f) {
                        firstActiveMark = markIndex;
                    }
                }
                if (firstActiveMark == 2 && gDamageNumbers.groups[planeGroup][slotNumber].lifeFrames <= 0) {
                    x3_blockClear110(&gDamageNumbers.groups[planeGroup][slotNumber]);
                    continue;
                }
                if (gDamageNumbers.groups[planeGroup][slotNumber].lifeFrames >= 21) {
                    gDamageNumbers.groups[planeGroup][slotNumber].animFrame -= 1;
                } else {
                    gDamageNumbers.groups[planeGroup][slotNumber].animFrame = 24;
                }
                if (gDamageNumbers.groups[planeGroup][slotNumber].lifeFrames < 20) {
                    gDamageNumbers.groups[planeGroup][slotNumber].level =
                        gDamageNumbers.groups[planeGroup][slotNumber].lifeFrames * 6.0f;
                }
                if (gDamageNumbers.groups[planeGroup][slotNumber].level >= 128.0f) {
                    gDamageNumbers.groups[planeGroup][slotNumber].level = 128.0f;
                }
                if (gDamageNumbers.groups[planeGroup][slotNumber].level < 0.0f) {
                    gDamageNumbers.groups[planeGroup][slotNumber].level = 0.0f;
                }
                x3_njPlaneSetLevel(&gDamageNumbers.groups[planeGroup][slotNumber].plane,
                                gDamageNumbers.groups[planeGroup][slotNumber].level);
                for (markIndex = 2; markIndex >= 0; markIndex--) {
                    if (gDamageNumbers.groups[planeGroup][slotNumber].markLevel[markIndex] != 0.0f) {
                        if (gDamageNumbers.groups[planeGroup][slotNumber].markFrames[markIndex] >= 4) {
                            gDamageNumbers.groups[planeGroup][slotNumber].markLevel[markIndex] -= 8.0f;
                        }
                        gDamageNumbers.groups[planeGroup][slotNumber].markFrames[markIndex] += 1;
                        if (gDamageNumbers.groups[planeGroup][slotNumber].markLevel[markIndex] < 0.0f) {
                            gDamageNumbers.groups[planeGroup][slotNumber].markLevel[markIndex] = 0.0f;
                        }
                        if (gDamageNumbers.groups[planeGroup][slotNumber].markFrames[markIndex] < 8) {
                            break;
                        }
                    }
                }
                camera = x3_xglStudioGetActiveCamera();
                x3__CurMatrixSet(&camera->volume[0].viewMatrix);
                x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
                if (x3__CurRotTransPersClipScreen(
                        &screen, (Vector4 *)&gDamageNumbers.groups[planeGroup][slotNumber].actor->position) != 0) {
                    gDamageNumbers.groups[planeGroup][slotNumber].onScreen = 0;
                    if (drawFrame == 0) {
                        continue;
                    }
                }
                if (x3__CurRotTransPersClipScreen(&screen, &gDamageNumbers.groups[planeGroup][slotNumber].worldPosition) !=
                    0) {
                    gDamageNumbers.groups[planeGroup][slotNumber].onScreen = 0;
                    if (drawFrame == 0) {
                        continue;
                    }
                }
                gDamageNumbers.groups[planeGroup][slotNumber].onScreen = 1;
                /* Screen values are in 1/16 pixel; 1792 and 1824 are subtracted as literal offsets. */
                cursor.x = screen.x / 16 - 1792;
                if ((f32)cursor.x < 60.0f) {
                    cursor.x = 60;
                } else if ((f32)cursor.x > 452.0f) {
                    cursor.x = 452;
                }
                cursor.y = screen.y / 16 - 1824;
                if (gDamageNumbers.groups[planeGroup][slotNumber].style == 0) {
                    if ((f32)cursor.y < 130.0f) {
                        cursor.y = 130;
                    } else if ((f32)cursor.y > 318.0f) {
                        cursor.y = 318;
                    }
                }
                gDamageNumbers.groups[planeGroup][slotNumber].screenPos[0] = cursor.x;
                gDamageNumbers.groups[planeGroup][slotNumber].screenPos[1] =
                    (f32)(cursor.y - 16) - (f32)(30 - gDamageNumbers.groups[planeGroup][slotNumber].lifeFrames);
                if (gDamageNumbers.groups[planeGroup][slotNumber].lifeFrames < 0) {
                    gDamageNumbers.groups[planeGroup][slotNumber].liveState = 0;
                }
            } else {
                x3_blockClear110(&gDamageNumbers.groups[planeGroup][slotNumber]);
            }
        }
        x3_damageNumberGroupSortByLife(planeGroup);
    }
}

/* Sorts one group's 32 slots by lifeFrames (ascending selection sort); the slot with the most life is state 2. */
void x3_damageNumberGroupSortByLife(s32 planeGroup) {
    s32 i;
    s32 j;
    DamageNumberSlot swapSlot;

    for (i = 0; i < 31; i++) {
        for (j = i + 1; j < 32; j++) {
            if (gDamageNumbers.groups[planeGroup][i].lifeFrames > gDamageNumbers.groups[planeGroup][j].lifeFrames) {
                swapSlot = gDamageNumbers.groups[planeGroup][i];
                gDamageNumbers.groups[planeGroup][i] = gDamageNumbers.groups[planeGroup][j];
                gDamageNumbers.groups[planeGroup][j] = swapSlot;
            }
        }
    }
    if (gDamageNumbers.groups[planeGroup][31].liveState != 0) {
        gDamageNumbers.groups[planeGroup][31].liveState = 2;
    }
    for (i = 0; i < 31; i++) {
        if (gDamageNumbers.groups[planeGroup][i].liveState != 0) {
            gDamageNumbers.groups[planeGroup][i].liveState = 1;
        }
    }
}

void x3_njPlaneSetOffset(NjPlane *plane, f32 x, f32 y);
void x3_njPlaneDrawNumberCentred(NjPlane *plane, s32 value, s32 mode);

const char x3_gPlaneSlotDebugFormat[24] = "[%d][%02d]";

/* Draws one group's live numbers: tint by style, offset the plane, then one word mark per shown mark bit. */
void x3_damageNumberGroupDraw(s32 planeGroup) {
    s32 slotNumber;
    s32 screenX;
    s32 screenY;
    s32 amount;
    HudLabel mark;

    for (slotNumber = 0; slotNumber < 32; slotNumber++) {
        if (gDamageNumbers.groups[planeGroup][slotNumber].liveState > 0) {
            screenX = gDamageNumbers.groups[planeGroup][slotNumber].screenPos[0];
            screenY = gDamageNumbers.groups[planeGroup][slotNumber].screenPos[1];
            amount = gDamageNumbers.groups[planeGroup][slotNumber].amount;
            if (gDamageNumbers.groups[planeGroup][slotNumber].onScreen != 0) {
                switch (gDamageNumbers.groups[planeGroup][slotNumber].style) {
                case 1:
                    x3_njPlaneSetTint(&gDamageNumbers.groups[planeGroup][slotNumber].plane, 68.0f, 203.0f, 68.0f);
                    break;
                case 2:
                    x3_njPlaneSetTint(&gDamageNumbers.groups[planeGroup][slotNumber].plane, 68.0f, 203.0f, 183.0f);
                    break;
                case 3:
                    x3_njPlaneSetTint(&gDamageNumbers.groups[planeGroup][slotNumber].plane, 169.0f, 108.0f, 120.0f);
                    break;
                case 4:
                    x3_njPlaneSetTint(&gDamageNumbers.groups[planeGroup][slotNumber].plane, 248.0f, 122.0f, 0.0f);
                    break;
                case 5:
                    x3_njPlaneSetTint(&gDamageNumbers.groups[planeGroup][slotNumber].plane, 148.0f, 117.0f, 167.0f);
                    break;
                default:
                    if (gDamageNumbers.groups[planeGroup][slotNumber].liveState == 2) {
                        x3_njPlaneSetTint(&gDamageNumbers.groups[planeGroup][slotNumber].plane, 196.0f, 196.0f, 196.0f);
                    } else {
                        x3_njPlaneSetTint(&gDamageNumbers.groups[planeGroup][slotNumber].plane, 101.0f, 101.0f, 101.0f);
                    }
                    break;
                }
                x3_njPlaneSetOffset(&gDamageNumbers.groups[planeGroup][slotNumber].plane, screenX, screenY);
                x3_njPlaneDrawNumberCentred(&gDamageNumbers.groups[planeGroup][slotNumber].plane, amount,
                                         gDamageNumbers.groups[planeGroup][slotNumber].animFrame);
                if ((gDamageNumbers.groups[planeGroup][slotNumber].markMask & 4) &&
                    gDamageNumbers.groups[planeGroup][slotNumber].markFrames[0] != 0) {
                    mark.draw.x = screenX;
                    mark.draw.y = screenY - gDamageNumbers.groups[planeGroup][slotNumber].markFrames[0] * 2 - 16;
                    mark.draw.planeMode = 0;
                    mark.draw.level = gDamageNumbers.groups[planeGroup][slotNumber].markLevel[0];
                    mark.draw.fontSize = 18;
                    mark.kind = 5;
                    x3_hudLabelDraw(&mark);
                }
                if ((gDamageNumbers.groups[planeGroup][slotNumber].markMask & 2) &&
                    gDamageNumbers.groups[planeGroup][slotNumber].markFrames[1] != 0) {
                    mark.draw.x = screenX;
                    mark.draw.y = screenY - gDamageNumbers.groups[planeGroup][slotNumber].markFrames[1] * 2 - 16;
                    mark.draw.planeMode = 0;
                    mark.draw.level = gDamageNumbers.groups[planeGroup][slotNumber].markLevel[1];
                    mark.draw.fontSize = 18;
                    mark.kind = 2;
                    x3_hudLabelDraw(&mark);
                }
                if ((gDamageNumbers.groups[planeGroup][slotNumber].markMask & 1) &&
                    gDamageNumbers.groups[planeGroup][slotNumber].markFrames[2] != 0) {
                    mark.draw.x = screenX;
                    mark.draw.y = screenY - gDamageNumbers.groups[planeGroup][slotNumber].markFrames[2] * 2 - 16;
                    mark.draw.planeMode = 0;
                    mark.draw.level = gDamageNumbers.groups[planeGroup][slotNumber].markLevel[2];
                    mark.draw.fontSize = 18;
                    mark.kind = 1;
                    x3_hudLabelDraw(&mark);
                }
            }
        }
    }
}

/* Draws the five groups of damage numbers. */
void x3_damageNumbersDraw(void) {
    s32 groupNumber;

    for (groupNumber = 0; groupNumber < 5; groupNumber++) {
        x3_damageNumberGroupDraw(groupNumber);
    }
}


/* Draws the sheet frame 0x19F (helpLineDrawRow) at font depth 0xFFFF01 and tint 0x80808080, then restores the font
 * state. */
void x3_hudSheetFrameDraw(void) {
    s32 savedStateMask;
    s32 savedColorIndex;

    savedColorIndex = x3_xglFontGetDepthIndex();
    savedStateMask = x3_xglFontGetStateMask();
    x3_xglFontSetDepthIndex(0xFFFF01);
    x3_fontQueueColorState(0x80808080);
    x3_helpLineDrawRow(0x19F);
    x3_fontQueueColorState(savedStateMask);
    x3_xglFontSetDepthIndex(savedColorIndex);
}


/* Draws the key guide guideIndex (keyGuideDrawAt) with the same font state as hudSheetFrameDraw. Not related to the
 * damage numbers. */
void x3_hudKeyGuideDraw(s32 guideIndex) {
    s32 savedStateMask;
    s32 savedColorIndex;

    savedColorIndex = x3_xglFontGetDepthIndex();
    savedStateMask = x3_xglFontGetStateMask();
    x3_xglFontSetDepthIndex(0xFFFF01);
    x3_fontQueueColorState(0x80808080);
    x3_keyGuideDrawAt(guideIndex);
    x3_fontQueueColorState(savedStateMask);
    x3_xglFontSetDepthIndex(savedColorIndex);
}
