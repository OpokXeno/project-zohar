#ifndef INCLUDE_MAIN_NML_FILTER_SET_H
#define INCLUDE_MAIN_NML_FILTER_SET_H

#include "main/nml_model_set.h"

/* nmlFilterStealthMake allocates 31 sixteen-byte records. Its draw consumer
 * witnesses fourteen XYZ records at +0x30 and fourteen UV records at +0x110.
 * Each record is one vector slot: the projection helper writes its integer
 * screen coordinates into the same storage it would hold a float vector in. */
union NmlStealthXYZ {
    Vector4 vector;
    struct {
        int x;
        int y;
        int z;
        int w;
    };
};

union NmlStealthUV {
    Vector4 vector;
    struct {
        int u;
        int v;
        int clipFlags;
        unsigned char unmodeled_0c[4];
    };
};

/*
 * The allocator's 31 sixteen-byte records, including actual endpoint
 * vectors.  The first endpoint's w is the squared camera distance of the
 * part centre; nmlModelEntry depth sorts a layout's stealth parts by it
 * within a sort class.
 */
struct NmlStealthGeometry {
    Vector4 endpoints[2];
    float sortClass;
    unsigned char unmodeled_24[0x0c];
    union NmlStealthXYZ xyz[14];
    union NmlStealthUV uv[14];
};

/* The passes of the model library's filters (src/main/nml_filter_set.c). Each draws into
 * the frame being built, at the target the flush has open. */
void x1_nmlFilterStealthMake(int partIndex, StudioCamera *camera, LayoutStore *model, float widthScale);
void x1_nmlFilterSetPacket(LayoutStore *model, int count);
void x1_nmlFilterSetFrameToBuffer(int displayBufferBase);
void x1_nmlFilterSetBufferToFrame(int frameBufferBase);
void x1_nmlFilterSetBufferRender(float opacity);
void x1_nmlFilterSetFrameAlphaClear(void);
void x1_nmlFilterSetTexClear(int frameBase);
void x1_nmlFilterBackClear(void);
void x1_nmlFilterSetFlatRender(LayoutStore *model);
void x1_nmlFilterSetTexFillDraw(int frameBase, LayoutStore *model);
int x1_nmlFilterSetVolumeCubeRender(Vector4 *minimum, Vector4 *maximum);

#endif /* INCLUDE_MAIN_NML_FILTER_SET_H */
