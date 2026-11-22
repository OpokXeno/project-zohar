#ifndef INCLUDE_MAIN_BG_LAYER_H
#define INCLUDE_MAIN_BG_LAYER_H

/* Background layers (src/main/bg_layer.c): the layer index shared by the per-layer tables and bgLayerObjects. */
enum {
    BG_BACK = 0,
    BG_MIDDLE = 1,
    BG_FRONT = 2,
    BG_MENUBG = 3, /* the menu background, loaded first; its state byte is index 3 */
    BG_OBJECT_COUNT = 3
};

/* Layer state byte: BG_LAYER_DONE marks a finished layer. */
#define BG_LAYER_DONE 0x80

/* Functions of src/main/bg_layer.c that other files call. */

void x2_bgLayerInit(void);
void x2_bgLayerLoadAll(void);
void x2_bgLayerAdvance(int index);
void x2_bgLayerResetState(void);
void x2_bgLayerCameraSetup(void);
void x2_bgLayerClearFlags(int index);
void x2_bgLayerClearAllFlags(void);
void x2_bgLayerRelease(void);
/* PORT: the layers take a picture width that changed (xglRenderPictureWidth). */
void x2_bgLayerPictureWidth(void);

#endif /* INCLUDE_MAIN_BG_LAYER_H */
