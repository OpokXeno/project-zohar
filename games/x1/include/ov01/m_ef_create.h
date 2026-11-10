#ifndef INCLUDE_OV01_M_EF_CREATE_H
#define INCLUDE_OV01_M_EF_CREATE_H

#include "shared.h"
#include "main/m_ef_obj.h"
#include "main/sc_get.h"
#include "main/sv_get_image_item.h"

/* The creation request of an effect object: the missile spawn record that the script
 * machine's MISSILE command fills (main/sc_get.h). MEfCreate reads its command_value as the
 * effect type and copies the whole record to the start of each object's work area. */
typedef MissileSpawn MEfCreateParam;

/* A pooled object of MEfObjCreate (main/m_ef_obj.c) as MEfCreate fills it: the object's head,
 * then its work area, which starts with the creation request. The constructors lay their
 * own records over the work area. */
typedef struct MEfObjRecord MEfObjRecord;

struct MEfObjRecord {
    MEfObjHead head;
    MEfCreateParam work __attribute__((aligned(16)));
};

_Static_assert(__builtin_offsetof(MEfObjRecord, work) == __builtin_offsetof(MEfObj, work) &&
                   sizeof(MEfCreateParam) <= MEF_OBJ_WORK_BYTES,
               "the request is the start of an effect object's work area");

/* The primitives an effect object draws in its second pass: the collection of the effect
 * drawing code (SGsPacket of main/sv_get_image_item.h), which MGsGPInit empties and
 * MGsGPTerm draws into the frame being built. */
typedef SGsPacket MEfGsPacket;

void x1_MGsGPInit(MEfGsPacket *packet, void *address, int size);
void x1_MGsGPTerm(MEfGsPacket *packet);

/* The original's packet words and register values, still written by the effect creators
 * that are not ported yet. One quadword of a GIF packet: a GIF tag, an A+D register write, or a
 * packed RGBAQ / XYZ2 register value; also a trail position or a vector.
 * Shared by the effect TUs that build their own GS packet. */
typedef union MEfGsQword {
    Quadword whole;
    unsigned short nloop; /* low halfword of a GIF tag: NLOOP and EOP */
    struct {
        u64 tag;
        u64 registers;
    } gif;
    struct {
        u64 data;
        unsigned char address;
    } ad;
    u32 channel[4]; /* packed RGBAQ: red, green, blue, alpha */
    struct {
        int r, g, b, a;
    } rgba;
    struct {
        int x, y, z, adc;
    } xyz;
    float element[4];
    Vector4 vector;
} MEfGsQword;

/* GIF tags of the effect packets. The setup tag is EOP, NREG 1, PACKED, with
 * one A+D register write (SETUP_REGS); a strip is a triangle strip with
 * Gouraud shading and alpha blending (PRIM 0x4C) whose vertices are
 * RGBAQ XYZ2 pairs (STRIP_REGS). XYZ_ADC marks a vertex as not culled. */
#define MEF_GS_SETUP_TAG 0x1000000000008000
#define MEF_GS_SETUP_REGS 0xE
#define MEF_GS_STRIP_PRIM 0x4C
#define MEF_GS_STRIP_REGS 0x5151
#define MEF_GS_XYZ_ADC 0x8000

/* The textured strip tag: NREG 3, PRIM 0x54 (triangle strip, textured, alpha
 * blended, PRE set), registers ST, RGBAQ, XYZ2 (0x512). */
#define MEF_GS_TEXTURED_STRIP_TAG 0x302A400000008000
#define MEF_GS_TEXTURED_STRIP_REGS 0x512

/* The A+D values every effect packet writes after its setup tag: TEST_1
 * (alpha test on, alpha greater than the 0 reference; depth test on, GEQUAL),
 * ZBUF_1 (PSMZ24 storage with the depth write mask set, so no depth write)
 * and ALPHA_1 (Cs * As + Cd, additive). */
#define MEF_GS_TEST_1_ALPHA_GREATER_ZGEQUAL 0x5000D
#define MEF_GS_ZBUF_1_PSMZ24_NO_DEPTH_WRITE 0x131000000
#define MEF_GS_ALPHA_1_ADDITIVE 0x48
/* TEX1_1: MMAG (bit 5) and MMIN (bits 6-8) both set to linear filtering. */
#define MEF_GS_TEX1_1_LINEAR_FILTER 0x60

/* Functions and data used by other translation units. */
/* Creates the objects of an effect of type param->command_value. Returns 0 for an unknown
 * type or a full pool. */
int x1_MEfCreate(MEfCreateParam *param);

#endif /* INCLUDE_OV01_M_EF_CREATE_H */
