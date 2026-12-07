#ifndef INCLUDE_MAIN_MAPUNITHELPERS_H
#define INCLUDE_MAIN_MAPUNITHELPERS_H

typedef int s32;

typedef float f32;

/* Floor light ratio slot of the game state block: the key of a floor light colour and the three weights of the blend.
 */
typedef struct PointSlot {
    s32 key;
    f32 x;
    f32 y;
    f32 z;
} PointSlot;

#endif /* INCLUDE_MAIN_MAPUNITHELPERS_H */
