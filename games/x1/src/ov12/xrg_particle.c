/*
 * OV12 original TU 84: 0x00a48c08..0x00a49f70 (20 functions)
 */
#include "common.h"
#include "shared.h"
#include "main/xgl_packet.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_singleton_id.h"
#include "ov12/rg_draw.h"
#include "ov12/xrg_particle.h"
#include "ov12/xrg_rand_int.h"
#include "main/nml_model_set.h"
#include "ov12/xrg_bxx_ps2.h"
#include "x1_vec.h"

/* The GS register _Disp resets; not in main/xgl_packet.h. */
#define SCE_GS_PABE 0x49

/* Particles drawn per packet before it is sent. */
#define XRG_PARTICLE_DISP_BATCH 32
/* Particles whose projected depth reaches this are skipped. */
#define XRG_PARTICLE_DEPTH_LIMIT 28000.0f
/* Largest projected half-size, in 12.4 fixed point, a sprite may have. */
#define XRG_PARTICLE_SPRITE_HALF_MAX 2047u
/* Upper bound of a particle's size (appearance.vec[0]). */
#define XRG_PARTICLE_SIZE_MAX 100.0f
/* The GS primitive coordinate range, 4096 pixels in 12.4 fixed point. */
#define XRG_PARTICLE_GS_COORD_LIMIT 0x10000
/* One sprite is a textured, alpha-blended triangle strip of eight vertices. */
#define XRG_PARTICLE_SPRITE_PRIM (GS_PRIM_TRISTRIP | GS_PRIM_TME | GS_PRIM_ABE | GS_PRIM_FST)
/* Its register list: RGBAQ, then (UV, XYZF2) four times. */
#define XRG_PARTICLE_SPRITE_NREG 9
#define XRG_PARTICLE_SPRITE_REGS 0x434343431ULL

/*
 * _openVifGif and _openVifGifAD build the 128-bit GIF tag that sceVif1PkOpenGifTag
 * takes: bit 15 is EOP, bit 46 is PRE, bits 47..57 are PRIM, bits 60..63 are NREG, and
 * the high 64 bits hold the REGS descriptor. The union stores the two halves as 64-bit
 * fields and reads the 16 bytes back as one quadword.
 */
typedef union XrgParticleGifTag {
    struct {
        u64 lo;
        u64 hi;
    } part;
    Quadword quad;
} XrgParticleGifTag;

static void _openVifGif(XglPacket *packet, unsigned int prim, unsigned int nreg, u64 regs) {
    XrgParticleGifTag tag;

    tag.part.lo = (1u << 15) | (1ULL << 46) | ((u64)prim << 47) | ((u64)nreg << 60);
    tag.part.hi = regs;
    sceVif1PkAlign(packet, 2, 3);
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkOpenGifTag(packet, tag.quad);
}

/* Fixed GIF tag for the A+D path: EOP set, NREG 1 and REGS 0xE (the A+D register code). */
const XrgParticleGifTag x1_particleGifTag = {.part = {0x1000000000008000ULL, 0x000000000000000EULL}};

const char x1_particleAssertDriverNotNil[] = "pDrv != NIL";

const char x1_particleSourcePath[] = "../xrg_particle.euc.c";

const char x1_particleAssertReqCalcNumBelowMax[] = "pDrv->m_uReqCalcNum < REQ_CALC_MAX";

const char x1_particleAssertPointsNotNil[] = "pPoints != NIL";

const char x1_particleAssertReqDispNumBelowMax[] = "pDrv->m_uReqDispNum < REQ_DISP_MAX";

const char x1_particleAssertPicNotNil[] = "pPic != NIL";

const char x1_particleAssertPNotNil[] = "p != NIL";

const char x1_particleAssertArrayNotNil[24] = "pArray != NIL";

static void _openVifGifAD(XglPacket *packet) {
    XrgParticleGifTag tag;

    tag = x1_particleGifTag;
    sceVif1PkCnt(packet, 0);
    sceVif1PkAlign(packet, 2, 3);
    sceVif1PkOpenDirectCode(packet, 0);
    sceVif1PkOpenGifTag(packet, tag.quad);
}

/* Closes the GIF tag and the direct-HL code section of the packet. */
static void _closeVifGif(XglPacket *packet) {
    sceVif1PkCloseGifTag(packet);
    sceVif1PkCloseDirectHLCode(packet);
}

static void _InitDriver(XrgParticleDriver *driver) {
    if (driver == 0) {
        x1_assert_prog(x1_particleAssertDriverNotNil, x1_particleSourcePath, 128);
    }
    driver->params0 = 0;
    driver->params1 = 0;
    driver->m_uReqCalcNum = 0;
    driver->m_uReqDispNum = 0;
}

static void _DisposeDriver(XrgParticleDriver *driver) {
    if (driver == 0) {
        x1_assert_prog(x1_particleAssertDriverNotNil, x1_particleSourcePath, 138);
    }
}

/* Multiplies the four lanes of v by factor in place. */
static inline void _Damp(float *v, float factor) {
    v[0] *= factor;
    v[1] *= factor;
    v[2] *= factor;
    v[3] *= factor;
}
/* Stores src * elapsed in tmp and returns dst, which the caller then adds into. */
static inline float *_ScaleFor(float *dst, float *tmp, float *src, float elapsed) {
    tmp[0] = src[0] * elapsed;
    tmp[1] = src[1] * elapsed;
    tmp[2] = src[2] * elapsed;
    tmp[3] = src[3] * elapsed;
    return dst;
}

/* dst += add on all four lanes. */
static inline void _AddInto(float *dst, const float *add) {
    x1_vec_store(dst, x1_vec_add(x1_vec_load(dst), x1_vec_load(add)));
}

/* The four lanes of v converted to fixed point with fraction_bits into the words of row. */
static inline void _StoreFixed(XrgParticleRow *row, Vector4 v, int fraction_bits) {
    row->word[0] = x1_vec_to_fixed(v.x, fraction_bits);
    row->word[1] = x1_vec_to_fixed(v.y, fraction_bits);
    row->word[2] = x1_vec_to_fixed(v.z, fraction_bits);
    row->word[3] = x1_vec_to_fixed(v.w, fraction_bits);
}

/* Wraps an angle into [-pi, pi] by steps of 2*pi. */
static inline float _WrapAngle(float angle) {
    while (XRG_PI < angle) {
        angle -= XRG_TWO_PI;
    }
    while (angle < -XRG_PI) {
        angle += XRG_TWO_PI;
    }
    return angle;
}

static inline void _ClampState(XrgParticle *e, float zero, float sizeMax, float one) {
    e->appearance.vec[0] = (e->appearance.vec[0] < zero)
                               ? 0.0f
                               : ((sizeMax < e->appearance.vec[0]) ? XRG_PARTICLE_SIZE_MAX : e->appearance.vec[0]);
    e->appearance.vec[1] =
        (e->appearance.vec[1] < zero) ? 0.0f : ((one < e->appearance.vec[1]) ? 1.0f : e->appearance.vec[1]);
    e->appearance.vec[2] = _WrapAngle(e->appearance.vec[2]);
    e->appearance.vec[3] = _WrapAngle(e->appearance.vec[3]);
}

/*
 * Advances count particles by elapsed. Without a positive rate they move freely;
 * with one, velocity is damped each step.
 */
static void _Calc(XrgParticle *particle, int count, float rate, float elapsed) {
    float tmp[4];
    float factor;
    float *scratch;
    int old;
    XrgParticle *e = particle;
    float zero = 0.0f;
    float sizeMax = XRG_PARTICLE_SIZE_MAX;
    float one = 1.0f;

    /* No positive rate: the particles are advanced without damping. */
    if (rate <= zero) {
        for (;;) {
            old = count;
            count--;
            if (old == 0) {
                break;
            }
            scratch = tmp;
            {
                float *dst = _ScaleFor(e->velocity.vec, tmp, e->acceleration.vec, elapsed);

                _AddInto(dst, scratch);
            }
            {
                float *dst = _ScaleFor(e->position.vec, tmp, e->velocity.vec, elapsed);

                _AddInto(dst, scratch);
            }
            {
                float *dst = _ScaleFor(e->appearance.vec, tmp, e->appearanceRate.vec, elapsed);

                _AddInto(dst, scratch);
            }
            _ClampState(e, zero, sizeMax, one);
            e++;
        }
        return;
    }
    factor = one - rate * elapsed;
    for (; (unsigned int)count-- != 0;) {
        {
            float *dst = _ScaleFor(e->velocity.vec, tmp, e->acceleration.vec, elapsed);

            _AddInto(dst, tmp);
        }
        {
            float *dst = _ScaleFor(e->position.vec, tmp, e->velocity.vec, elapsed);

            _AddInto(dst, tmp);
        }
        {
            float *dst = _ScaleFor(e->appearance.vec, tmp, e->appearanceRate.vec, elapsed);

            _AddInto(dst, tmp);
        }
        _Damp(e->velocity.vec, factor);
        _ClampState(e, zero, sizeMax, one);
        e++;
    }
}

static RgDrawView *s_pCurView_00A511F4;

/*
 * Projects the particles and sends the visible ones as GS sprite packets. Particles
 * are handled in batches of XRG_PARTICLE_DISP_BATCH.
 */
static void x1__Disp(XrgParticle *pPoints, unsigned int count, long long tex0, XrgParticleRow *rows) {
    float depthLimit = XRG_PARTICLE_DEPTH_LIMIT;
    XrgParticleRow work[13];
    unsigned char *packet = (unsigned char *)work;
    RgDrawView *pView;
    unsigned int done;
    int n;
    int rem;
    int ret;
    int mask;
    XrgParticleRow *pStore;
    Matrix4 view;
    Vector4 axisX;
    Vector4 axisY;
    float reciprocal;

    *(DoublewordAlignedVector4 *)&work[2] = (DoublewordAlignedVector4){128.0f, 128.0f, 128.0f, 128.0f};
    pView = s_pCurView_00A511F4;
    sceVif1PkInit((XglPacket *)packet, SCRATCHPAD_BASE);
    _openVifGifAD((XglPacket *)packet);
    sceVif1PkAddGsAD((XglPacket *)packet, SCE_GS_TEXFLUSH, 0);
    sceVif1PkAddGsAD((XglPacket *)packet, SCE_GS_TEST_1, 0x73001ULL);
    sceVif1PkAddGsAD((XglPacket *)packet, SCE_GS_CLAMP_1, 0x3fc003fc000ULL);
    sceVif1PkAddGsAD((XglPacket *)packet, SCE_GS_PABE, 0);
    sceVif1PkAddGsAD((XglPacket *)packet, SCE_GS_ALPHA_1, 0x8000000068ULL);
    sceVif1PkAddGsAD((XglPacket *)packet, SCE_GS_TEX0_1, (unsigned long long)tex0);
    _closeVifGif((XglPacket *)packet);

    /* The view matrix and the axis vectors, kept for the whole call. */
    __builtin_memcpy(view, pView->viewMatrix, sizeof(view));
    axisX = x1_vec_load(pView->axisX);
    axisY = x1_vec_load(pView->axisY);
    x1_vec_store(&work[4], axisX);
    work[4].vec[0] *= 0.375f;
    work[4].vec[1] *= 0.375f;
    x1_XrgUnitVector(work[3].vec);
    pStore = &work[5];
    for (done = 0; done < count; done += XRG_PARTICLE_DISP_BATCH) {
        n = XRG_PARTICLE_DISP_BATCH;
        rem = count - done;
        if (!(n < rem)) {
            n = rem;
        }
        for (; n-- > 0; pPoints++) {
            XrgParticleRow *pDir = &work[3];
            XrgParticleRow *pScratch = &work[6];
            XrgParticleRow *pScale = &work[7];
            XrgParticleRow *pSprite = &work[12];
            XrgParticleRow *pConst = &work[2];

            {
                /* The point through the view matrix, its clip judgement against its own w,
                 * then the perspective division and axisY + p * axisX on all four lanes. */
                Vector4 point = x1_vec_apply_point(view, x1_vec_load(pPoints));
                Vector4 screen;

                mask = (int)(x1_vec_clip_judgement(point, point.w) & 0x3f);
                reciprocal = x1_vec_quotient(1.0f, point.w);
                screen = x1_vec_add(axisY, x1_vec_mul(x1_vec_scale(point, reciprocal), axisX));
                screen.w = 0.0f;
                x1_vec_store(pScratch, screen);
                _StoreFixed(pStore, screen, 4);
            }
            /* The newest clip judgement rejects particles outside the view. */
            if (mask != 0) {
                continue;
            }
            /* Particles at or beyond the depth limit are skipped. */
            if (work[6].vec[2] < depthLimit) {
                int ix;
                int iy;
                int x0;
                int x1;
                Quadword corner;

                work[3].vec[1] = work[3].vec[0] = pPoints->appearance.vec[0] * 0.5f;
                x1_vec_store(pDir, x1_vec_scale(x1_vec_load(pDir), reciprocal));
                work[7].vec[0] = work[3].vec[0] * work[4].vec[0];
                work[7].vec[1] = work[3].vec[1] * work[4].vec[1];
                work[7].vec[2] = work[3].vec[2] * work[4].vec[2];
                work[7].vec[3] = work[3].vec[3] * work[4].vec[3];
                if (pPoints->appearance.word[2] != 0) {
                    work[7].vec[0] *= cosf(pPoints->appearance.vec[2]);
                }
                if (pPoints->appearance.word[3] != 0) {
                    work[7].vec[1] *= cosf(pPoints->appearance.vec[3]);
                }
                _StoreFixed(pScale, x1_vec_load(pScale), 4);
                ix = work[7].word[0];
                if ((unsigned int)(ix - 1) >= XRG_PARTICLE_SPRITE_HALF_MAX) {
                    continue;
                }
                work[12].vec[0] = pPoints->appearance.vec[1];
                _StoreFixed(pSprite, x1_vec_scale(x1_vec_load(pConst), pSprite->vec[0]), 0);
                corner = work[5].quad;
                work[8].quad = corner;
                work[9].quad = corner;
                x0 = work[8].word[0] - ix;
                x1 = work[9].word[0] + ix;
                work[10].quad = corner;
                work[11].quad = corner;
                work[8].word[0] = x0;
                work[9].word[0] = x1;
                if (x0 > 0) {
                    x0 = XRG_PARTICLE_GS_COORD_LIMIT;
                    if (x1 < x0) {
                        iy = work[7].word[1];
                        work[10].word[0] -= ix;
                        work[8].word[1] -= iy;
                        work[9].word[1] -= iy;
                        work[11].word[0] += ix;
                        work[10].word[1] += iy;
                        work[11].word[1] += iy;
                        _openVifGif((XglPacket *)packet, XRG_PARTICLE_SPRITE_PRIM, XRG_PARTICLE_SPRITE_NREG,
                                    XRG_PARTICLE_SPRITE_REGS);
                        sceVif1PkAddGsPacked((XglPacket *)packet, work[12].quad);
                        sceVif1PkAddGsPacked((XglPacket *)packet, rows[0].quad);
                        sceVif1PkAddGsPacked((XglPacket *)packet, work[8].quad);
                        sceVif1PkAddGsPacked((XglPacket *)packet, rows[1].quad);
                        sceVif1PkAddGsPacked((XglPacket *)packet, work[9].quad);
                        sceVif1PkAddGsPacked((XglPacket *)packet, rows[2].quad);
                        sceVif1PkAddGsPacked((XglPacket *)packet, work[10].quad);
                        sceVif1PkAddGsPacked((XglPacket *)packet, rows[3].quad);
                        sceVif1PkAddGsPacked((XglPacket *)packet, work[11].quad);
                        _closeVifGif((XglPacket *)packet);
                    }
                }
            }
        }
        /* Send the batch when its packet holds data, then start a new packet. */
        if ((ret = sceVif1PkSize((XglPacket *)packet)) != 0) {
            x1_nmlModelDirectSend(pView->projectionMode, (void *)SCRATCHPAD_BASE, ret);
            sceVif1PkInit((XglPacket *)packet, SCRATCHPAD_BASE);
        }
    }
}

static XrgParticleDriver *CreateXrgParticleDriver(void) {
    XrgParticleDriver *driver;

    driver = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(XrgParticleDriver), x1_particleSourcePath, 340);
    _InitDriver(driver);
    return driver;
}

void x1_DisposeXrgParticleDriver(XrgParticleDriver *pDrv) {
    if (pDrv == 0) {
        x1_assert_prog(x1_particleAssertDriverNotNil, x1_particleSourcePath, 347);
    }
    _DisposeDriver(pDrv);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pDrv, x1_particleSourcePath, 349);
}

/* The singleton destructor. */
static void _WrapperDestruct(void *driver) {
    x1_DisposeXrgParticleDriver(driver);
}

/* Returns the singleton particle driver, creating and registering it on first use. */
XrgParticleDriver *x1_InstanceOfXrgParticleDriver(void) {
    XrgParticleDriver *driver;

    driver = x1_RgSingletonIDGet(RG_SINGLETON_PARTICLE_DRIVER);
    if (driver == 0) {
        driver = CreateXrgParticleDriver();
        x1_RgSingletonIDEntry(RG_SINGLETON_PARTICLE_DRIVER, driver, _WrapperDestruct);
    }
    return driver;
}

void x1_XrgParticleDriverSet(XrgParticleDriver *driver, int params0, int params1) {
    if (driver == 0) {
        x1_assert_prog(x1_particleAssertDriverNotNil, x1_particleSourcePath, 373);
    }
    driver->params0 = params0;
    driver->params1 = params1;
}

/* Queues a calc request for pPoints; XrgParticleDriverPassTime runs it. */
void x1_XrgParticleDriverPassTimeReq(XrgParticleDriver *driver, XrgParticle *pPoints, int count, float rate) {
    unsigned int idx;

    if (driver == 0) {
        x1_assert_prog(x1_particleAssertDriverNotNil, x1_particleSourcePath, 392);
    }
    if (driver->m_uReqCalcNum >= REQ_CALC_MAX) {
        x1_assert_prog(x1_particleAssertReqCalcNumBelowMax, x1_particleSourcePath, 394);
    }
    if (pPoints == 0) {
        x1_assert_prog(x1_particleAssertPointsNotNil, x1_particleSourcePath, 395);
    }
    idx = driver->m_uReqCalcNum++;
    driver->calcReq[idx].particle = pPoints;
    driver->calcReq[idx].count = count;
    driver->calcReq[idx].rate = rate;
}

/* Queues a display request that draws pPoints with the picture pPic. */
void x1_XrgParticleDriverDispReq(XrgParticleDriver *driver, XrgParticle *pPoints, int count, RgBxxPic *pPic) {
    unsigned int idx;

    if (driver == 0) {
        x1_assert_prog(x1_particleAssertDriverNotNil, x1_particleSourcePath, 417);
    }
    if (driver->m_uReqDispNum >= REQ_DISP_MAX) {
        x1_assert_prog(x1_particleAssertReqDispNumBelowMax, x1_particleSourcePath, 419);
    }
    if (pPoints == 0) {
        x1_assert_prog(x1_particleAssertPointsNotNil, x1_particleSourcePath, 420);
    }
    if (pPic == 0) {
        x1_assert_prog(x1_particleAssertPicNotNil, x1_particleSourcePath, 421);
    }
    idx = driver->m_uReqDispNum++;
    driver->dispReq[idx].pPoints = pPoints;
    driver->dispReq[idx].count = count;
    driver->dispReq[idx].pPic = pPic;
}

/* Runs every queued calc request for elapsed time, then clears the queue. */
void x1_XrgParticleDriverPassTime(XrgParticleDriver *pDrv, float elapsed) {
    unsigned int i;
    XrgParticleCalcReq *req;

    if (pDrv == 0) {
        x1_assert_prog(x1_particleAssertDriverNotNil, x1_particleSourcePath, 438);
    }
    for (i = 0; i < pDrv->m_uReqCalcNum; i++) {
        req = &pDrv->calcReq[i];
        _Calc(req->particle, req->count, req->rate, elapsed);
    }
    pDrv->m_uReqCalcNum = 0;
}

/* Declared here: the assertion texts are defined at the end of this file. */
extern const char x1_particleAssertEnvNotNil[];
extern const char x1_particleAssertViewNotNil[];

/* Draw callback: sends each display request's texture and draws its particles through _Disp. */
void x1__DrawDriver(void *pObject, RgDrawStudio *pStudio) {
    XrgParticleDriver *driver = pObject;
    RgDrawView *pView;
    RgBxx *pOwner = 0;
    XrgParticleDispReq *req;
    RgBxxPic *pic;
    XrgParticleRow rows[4];
    long long tex0;
    unsigned int i;
    int dx;
    int dy;
    int py;

    if (driver == 0) {
        x1_assert_prog(x1_particleAssertDriverNotNil, x1_particleSourcePath, 459);
    }
    if (pStudio == 0) {
        x1_assert_prog(x1_particleAssertEnvNotNil, x1_particleSourcePath, 460);
    }
    pView = x1_RgDrawStudioGetView(pStudio);
    if (pView == 0) {
        x1_assert_prog(x1_particleAssertViewNotNil, x1_particleSourcePath, 462);
    }
    s_pCurView_00A511F4 = pView;
    for (i = 0; i < driver->m_uReqDispNum; i++) {
        req = &driver->dispReq[i];
        pic = req->pPic;
        if (pic->pOwner != pOwner) {
            pOwner = pic->pOwner;
            x1_nmlModelDirectSendXtx(pView->projectionMode, x1_RgBxxGetXtx(pOwner));
        }
        tex0 = x1_XrgBxxPs2Tex0(pic);
        rows[0].quad = 0;
        rows[0].word[0] = pic->x * 16 + 8;
        rows[0].word[1] = pic->y * 16 + 8;
        rows[1].quad = rows[0].quad;
        rows[2].quad = rows[0].quad;
        rows[3].quad = rows[0].quad;
        dx = pic->width * 16 - 16;
        dy = pic->height * 16 - 16;
        rows[3].word[0] += dx;
        rows[1].word[0] += dx;
        rows[3].word[1] += dy;
        rows[2].word[1] += dy;
        x1__Disp(req->pPoints, req->count, tex0, rows);
    }
}

static void _ClearReqDisp(void *pObject) {
    XrgParticleDriver *driver = pObject;

    if (driver == 0) {
        x1_assert_prog(x1_particleAssertDriverNotNil, x1_particleSourcePath, 504);
    }
    driver->m_uReqDispNum = 0;
}

/* Queues the driver's draw callback in the draw list. */
void x1_XrgParticleDriverDisp(XrgParticleDriver *driver) {
    if (driver == 0) {
        x1_assert_prog(x1_particleAssertPNotNil, x1_particleSourcePath, 511);
    }
    x1_RgDrawReq(x1_InstanceOfRgDraw(), driver, x1__DrawDriver, _ClearReqDisp, 2, -2);
}

/*
 * Creates the particle array: count elements of sizeof(XrgParticle), each
 * vector cleared and position's w lane set to 1.0f. The array is
 * asserted non-null before it is initialised.
 */
XrgParticle *x1_CreateArrayOfXrgParticle(int count) {
    XrgParticle *pArray;
    XrgParticle *pElement;
    unsigned int i;

    pArray = x1_RgHeapAlloc(x1_InstanceOfRgHeapData(), count * sizeof(XrgParticle), x1_particleSourcePath, 524);
    if (pArray == 0) {
        x1_assert_prog(x1_particleAssertPointsNotNil, x1_particleSourcePath, 526);
    }
    pElement = pArray;
    for (i = 0; i < count; i++) {
        pElement->position.quad = 0;
        pElement->velocity.quad = 0;
        pElement->acceleration.quad = 0;
        pElement->appearance.quad = 0;
        pElement->appearanceRate.quad = 0;
        pElement->position.vec[3] = 1.0f;
        pElement++;
    }
    return pArray;
}

void x1_DisposeArrayOfXrgParticle(XrgParticle *array) {
    if (array == 0) {
        x1_assert_prog(x1_particleAssertArrayNotNil, x1_particleSourcePath, 543);
    }
    x1_RgHeapFree(x1_InstanceOfRgHeapData(), array, x1_particleSourcePath, 544);
}

static RgDrawView *s_pCurView_00A511F4 = 0;

const char x1_particleAssertD128Size[] = "sizeof(D128) == 16";

const char x1_particleAssertEnvNotNil[16] = "pEnv != NIL";

const char x1_particleAssertViewNotNil[16] = "pView != NIL";
