#ifndef INCLUDE_MAIN_GAME_MAP_OBJECT_H
#define INCLUDE_MAIN_GAME_MAP_OBJECT_H

#include "main/game_data.h"

/* Functions and data of src/main/game_map_object.c that other files use. */

void x2_mapResourceSwitch(int id, signed char mode);
int x2_DispMapObject(void);
/* The draws of x2_DispMapObject alone, for a draw run between two logic frames. */
void x2_DispMapObjectDraw(void);
/* PORT: the pose check of the map models (X2_STEP_POSE): at the start of logic frame logic, each model
 * that the logic frame before drew, shown at the part reached, must be in the form that logic frame
 * drew it in. */
void x2_mapObjectStepAudit(unsigned long long logic, float reached);
/* PORT: keeps the form that logic frame logic draws the model of record index in (its model type,
 * the tilt of its part and its transform), paired with the form of the logic frame before when
 * that one drew the same model and the move is no cut. */
void x2_mapObjectStepKeep(int index, int type, float tilt, const float matrix[4][4], unsigned long long logic);
/* PORT: the transform and the tilt of the model of record index for a picture at the part r of
 * the logic frame that kept it last. */
void x2_mapObjectStepFormAt(int index, float r, float matrix[4][4], float *tilt);
void x2_mapObjectsDraw(void);

/* The map object resources, loaded by mapObjectResourcesLoad in the order of mapObjectResourceNames: four data files,
 * then the (model, texture) pair of every extra-object type (see MAP_MODEL_SLOT in game_map_object.c). */
#define MAP_RESOURCE_COUNT 54
enum {
    MAP_RESOURCE_KOWAREMONO = 0,   /* kowaremono.dat: the 48-byte object name rows */
    MAP_RESOURCE_TREASURE_BOX = 1, /* treasurebox.dat: the uwamono event table */
    MAP_RESOURCE_ENEMY_ORDER = 2,  /* enemyorder.dat: the uwamono key rows */
    MAP_RESOURCE_SPLINE = 3        /* spline.dat */
};
extern void *x2_mapObjectResources[MAP_RESOURCE_COUNT];

/* Bit n of the hide masks is set while map block entry n is hidden: the main object and the second pack
 * (mapObjectTable); the second pack's part mask is a separate word array. The three lie one after the other, as in
 * the original: a main object with more than 256 entries has its bits above 255 in the second mask and beyond, which
 * the code that clears and reads them goes on to (words is the view of all three). */
typedef struct MapMaskBlock {
    union {
        struct {
            MapBits main;
            MapBits second;
            int part[10];
        };
        unsigned int words[8 + 8 + 10];
    };
} MapMaskBlock;
extern MapMaskBlock x2_mapMaskBlock;
/* Frames the SQUARE attack on a map object still counts (game_camera.c counts it down, -1 once it ran out). */
extern int x2_uwamonoSquareWaitCount;

#endif /* INCLUDE_MAIN_GAME_MAP_OBJECT_H */
