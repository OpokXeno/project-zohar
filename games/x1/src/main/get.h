/*
 * Declarations that only src/main/get.c uses.
 */

#ifndef SRC_MAIN_GET_H
#define SRC_MAIN_GET_H

#include "shared.h"
#include "main/Undulate.h"
#include "main/get.h"
#include "main/act_1.h"

/*
 * UnduDataGetHeader's result type. This file only carries a pointer to it, so
 * it stays opaque here.
 */
typedef struct LayoutHeader LayoutHeader;

/*
 * The start of the game loop's state record as far as this file reads it: the
 * player's own actor, the second word of the original record. The actor's
 * record is the one of main/act_1.h, whose data_header is the collision data
 * header that map 0 stands for.
 */
typedef struct GetGameLoopState {
    u32 unmodeled_00;
    struct Actor *player_actor;
} GetGameLoopState;

/*
 * The angle constants of this file, which are defined with its data. Each
 * function has its own copies of pi and of the full circle, as the original
 * had, and the names say what a function does with the value.
 */

/* Bounds of an angle and the full circle that brings it back between them. */
extern volatile const float k_negative_pi;
extern volatile const float kFullCircleAdd;
extern volatile const float k_positive_pi;
extern const float kFullCircleSub;

extern volatile const float radius_neg_pi;
extern const float radius_two_pi_a;
extern volatile const float radius_two_pi_b;
extern volatile const float radius_pi;
extern volatile const float kAbsBoundPi;

/* The bound of the difference of two angles. */
extern volatile const float kNegPi;

/* Added to a difference below minus pi: cursor = current + (delta + 2 pi) / speed. */
extern volatile const float kTwoPiAddend;

/* The difference is subtracted from it: cursor = current - (2 pi - delta) / speed. */
extern volatile const float kTwoPiSubtrahend;

extern volatile const float kNegPiLimit;

/* The low and high bounds at which the cursor wraps, and what is added at the low one. */
extern volatile const float kTwoPiWrapLo;
extern volatile const float kPiLimit;
extern volatile const float kTwoPiWrapHi;

extern GetGameLoopState x1_GameLoopState;

/* The query block that the height and attribute functions share. */
extern UnduParam x1_UnduTest;

extern const float getRandomFloat;



void x1_Get_MiddlePoint_Parabora(const ParabolaVec *first, const ParabolaVec *second, int current, int total, float height,
                              ParabolaVec *destination);

/* Sets a query block of the collision code to its defaults. */
extern void x1_UnduParamInit(UnduParam *param);

float x1_Get_HeightAttr(const Vector4 *position, int mapIndex, int attrMask, UnduParam *param);

#endif /* SRC_MAIN_GET_H */
