#ifndef INCLUDE_OV01_M_GS_H
#define INCLUDE_OV01_M_GS_H

#include "shared.h"
#include "main/m_se_obj.h"

/* Functions of the ov01 scene (src/ov01/scene.c and src/ov01/m_gs.c) that other files call. */

void x2_ov01SceneSystemsShutdown(void);
void x2_ov01SceneStateReset(void);
void x2_ov01EffectPauseSet(s16 value);
s16 x2_ov01EffectPauseGet(void);
int x2_ov01TickCountGet(void);

/* Effect constructors are called as int (*)(): each takes its own host view of the MSeObj. */
typedef int (*MSeFireCallback)();

/* The effect constructors MSeFireCallbacks names. Each reads the new MSeObj (main/m_se_obj.h) as its own host struct
 * (the header above, then its block at +0x20), defined in the effect file of the constructor. */
struct MEfStepObject;
struct MEfPathObject;
struct TrailHost;
struct FlagWindowHost;
struct MEfMissileTrailObject;
struct MEfSpiralObject;
struct SprayHost;
struct MEfSwayObject;
struct MEfThunder25Effect;
struct MEfThunder31Effect;
struct WaveHost;
struct MEfActorPathObject;
struct MEfHistoryObject;

int x2_MEfCreateWait(struct MEfStepObject *object);
int x2_MEfCreateHermitePath(struct MEfStepObject *object);
int x2_MEfCreateSpiral(struct MEfSpiralObject *object);
int x2_MEfCreateThunder25(struct MEfThunder25Effect *object);
int x2_MEfCreateThunder31(struct MEfThunder31Effect *object);
int x2_MEfCreateTepodon(struct TrailHost *object);
int x2_MEfCreateFlagWindow(struct FlagWindowHost *object);
int x2_MEfCreateWaveEffect(struct WaveHost *host);
int x2_MEfCreateSpray(struct SprayHost *host);
int x2_MEfCreatePathStep(struct MEfPathObject *object);
int x2_MEfCreateSway(struct MEfSwayObject *object);
int x2_MEfCreateMissileTrail(struct MEfMissileTrailObject *object);
int x2_MEfCreateActorPath(struct MEfActorPathObject *object);
int x2_MEfCreateActorHistory(struct MEfHistoryObject *object);

void x2_MSeFireEntryClear(MSeFireEntry *entry);
void x2_MSeFire(MSeFireEntry *entry);

/* A 128-bit GS quadword. */
typedef unsigned int Quadword __attribute__((mode(TI)));

/* One quadword of a GIF packet: a GIF tag, an A+D register write or a packed
 * register value. */
typedef union MEfGsQword {
    Quadword whole;
    unsigned short nloop; /* low halfword of a GIF tag: NLOOP and EOP */
    int words[4];
    struct {
        u64 tag;
        u64 registers;
    } gif;
    struct {
        u64 data;
        unsigned char address;
    } ad;
} MEfGsQword;

/* The packet of an effect's drawing pass, which MGsGPInit prepares and MGsGPTerm ends. The original wrote the
 * records of the graphics chip into it and MGsGPTerm sent them; in the port the effects draw as they put their
 * primitives and the packet only keeps these fields. By default it points at a static buffer of m_gs.c (the
 * scratchpad in the original) with a fixed capacity; a caller that supplies its own buffer address also supplies
 * that buffer's capacity.
 *
 *   data      the work area: MGsGPInit's default/custom value.
 *   capacity  the buffer's byte capacity, set by MGsGPInit; no function in
 *             m_gs.c reads it back.
 *   current   the open GIF tag; reset to data by MGsGPInit and MGsGPTerm.
 *   count     quadwords written, handed on by MGsGPTerm and reset
 *             to zero after each flush.
 *   regCount  registers per loop of the open tag (m_ef_path.c writes it); MGsGPInit
 *             and MGsGPTerm reset it to zero.
 */
typedef struct MGsPacket {
    void *data;          /* +0x00 */
    int capacity;        /* +0x04 */
    MEfGsQword *current; /* +0x08 */
    int count;           /* +0x0C */
    int regCount;        /* +0x10 */
} MGsPacket;

/* The camera parameter block MEfCamParams (MEfCameraParams, at 0x0061B2C0 in main) comes from main/m_se_obj.h. */

/* GS packet constants shared by the effect files (one name per value). */
#define MEF_GIF_TAG_EOP 0x8000
#define MEF_GS_SETUP_TAG 0x1000000000008000
#define MEF_GS_SETUP_REGS 0xE
#define MEF_GS_STRIP_PRIM 0x4C
#define MEF_GS_STRIP_REGS 0x5151
#define MEF_GS_RGBAQ_XYZ2_REGS 0x51
#define MEF_GS_XYZ_ADC 0x8000
#define MEF_GS_TEST_1 0x47
#define MEF_GS_TEST_1_ZGEQUAL 0x5000C
#define MEF_GS_TEST_1_ATE_ATST_GREATER_ZGEQUAL 0x5000D
#define MEF_GS_ZBUF_1 0x4E
#define MEF_GS_ZBUF_1_DEPTH_WRITE 0x31000000
#define MEF_GS_ZBUF_1_NO_DEPTH_WRITE 0x131000000
#define MEF_GS_ALPHA_1 0x42
#define MEF_GS_ALPHA_1_ADDITIVE 0x48
#define MEF_GS_ALPHA_1_ADDITIVE_FIX 0x8000000048
#define MEF_GS_LINE_TAG 0x3004C00000008000
#define MEF_GS_LINE_REGS 0x551
#define MEF_GS_TRIANGLE_TAG 0x4045C00000008000
#define MEF_GS_TRIANGLE_REGS 0x5551

/* The packet of an effect's drawing pass (src/ov01/m_gs.c). */
void x2_MGsGPInit(MGsPacket *packet, void *address, int size);
void x2_MGsGPTerm(MGsPacket *packet);

#endif /* INCLUDE_OV01_M_GS_H */
