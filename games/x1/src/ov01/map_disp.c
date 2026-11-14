/*
 * OV01 original TU 10: 0x00a2c3a0..0x00a2c5a8 (9 functions)
 */
#include "common.h"
#include "map_disp.h"
#include "x1_item_key.h"

static const char *mapPartsName[2] = {"ten", "yuka"};
static unsigned int mapDispWork[4];
static MapMultiplier mapMul;

/* mapDispWork per map part: shown, or hidden (its name visibility reads 0 while hidden). */
#define MAP_DISP_SHOWN 0
#define MAP_DISP_HIDDEN 1

/* Resets both map parts to shown and the multiplier components to 1.0. */
void x1_mapInit(void) {
    mapDispWork[1] = MAP_DISP_SHOWN;
    mapMul.components[0] = 1.0f;
    mapDispWork[0] = MAP_DISP_SHOWN;
    mapMul.components[1] = 1.0f;
    mapMul.components[2] = 1.0f;
    mapMul.components[3] = 1.0f;
}

void x1_mapMulSet(const MapMultiplier *value) {
    mapMul = *value;
}

MapMultiplier *x1_mapMulGet(void) {
    return &mapMul;
}

void x1_mapDispOn(int mapId) {
    if (mapId < 2) {
        mapDispWork[mapId] = MAP_DISP_SHOWN;
    }
}

void x1_mapDispOff(int mapId) {
    if (mapId < 2) {
        mapDispWork[mapId] = MAP_DISP_HIDDEN;
    }
}

void x1_mapDispOnAll(void) {
    mapDispWork[1] = MAP_DISP_SHOWN;
    mapDispWork[0] = MAP_DISP_SHOWN;
}

void x1_mapDispOffAll(void) {
    mapDispWork[1] = MAP_DISP_HIDDEN;
    mapDispWork[0] = MAP_DISP_HIDDEN;
}

/*
 * Draws the map model for mapNo. Each part's name visibility follows
 * mapDispWork; nothing is drawn when both parts are hidden.
 */
void x1_mapDisp(int mapNo) {
    MapDispData *mapData;
    NmlModel *model;
    float matrix[4][4];
    int i;

    if (mapDispWork[0] == MAP_DISP_HIDDEN && mapDispWork[1] == MAP_DISP_HIDDEN) {
        return;
    }

    mapData = x1_dataMapLoadAdrGet(mapNo);
    x1_nmlModelSetTexture((char *)mapData + mapData->textureOffset);
    x1_xglMatrixStackUnit();
    x1_xglMatrixStackSave(matrix);
    x1_nmlModelSetPlace(matrix);
    x1_nmlModelSetMulColor(mapMul.components);
    model = (NmlModel *)((char *)mapData + mapData->entryOffset);

    for (i = 0; i < 2; i++) {
        if (mapDispWork[i] == MAP_DISP_HIDDEN) {
            x1_nmlModelSetNameVisible(model, mapPartsName[i], 0, 3);
        } else {
            x1_nmlModelSetNameVisible(model, mapPartsName[i], 1, 3);
        }
    }

    x1_nmlModelSetMapEntry();
    X1_KEY_OWNER(X1_KEY_BATTLE_MAP, 0);
    x1_nmlModelEntry(model);
    X1_KEY_OWNER_END();
}

void x1_mapDispTest(void) {}
