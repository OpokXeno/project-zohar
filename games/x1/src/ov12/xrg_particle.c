/*
 * OV12 original TU 84: 0x00a48c08..0x00a49f70 (20 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_singleton_id.h"
#include "ov12/rg_draw.h"
#include "ov12/rg_get_frame_time.h"
#include "ov12/xrg_particle.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/xrg_bxx_pic.h"
#include "x1_frame.h"
#include "x1_nml.h"
#include "engine/zgs_vec.h"
#include "zohar/zr.h"

/* The model library queues a function that draws with the frame services where it sends direct data. */
extern void x1_nmlModelDirectDraw(int mode, void (*draw)(void *user), void *user);

/* Particles drawn per drawing function before it is queued. */
#define XRG_PARTICLE_DISP_BATCH 32
/* Particles whose projected depth reaches this are skipped. */
#define XRG_PARTICLE_DEPTH_LIMIT 28000.0f
/* Largest projected half-size, in sixteenths of a pixel, a sprite may have. */
#define XRG_PARTICLE_SPRITE_HALF_MAX 2047u
/* Upper bound of a particle's size (appearance.vec[0]). */
#define XRG_PARTICLE_SIZE_MAX 100.0f
/* The range of the drawing space of the original's graphics chip, 4096 pixels in sixteenths. */
#define XRG_PARTICLE_COORD_LIMIT 0x10000
/*
 * The drawing space has its origin 1792 pixels left of and 1824 pixels above the picture's
 * top left corner. The 2D interface counts from the corner.
 */
#define XRG_PARTICLE_HOME_X 28672
#define XRG_PARTICLE_HOME_Y 29184
/* The constant of the blend that adds the sprite to the picture, 128 is 1.0. */
#define XRG_PARTICLE_BLEND_FIXED 0x80

/* The picture the particles of one request are cut from, as its image and texture ranges. */
typedef struct XrgParticleSprite {
    ZrImage *image;
    float sLow;
    float tLow;
    float sHigh;
    float tHigh;
} XrgParticleSprite;

/* What a batch hands to the model library: the state and the sprites, four corners each. */
typedef struct XrgParticleBatch {
    ZrState state;
    int count;
    Zr2dVertex vertex[];
} XrgParticleBatch;

const char x1_particleAssertDriverNotNil[] = "pDrv != NIL";

const char x1_particleSourcePath[] = "../xrg_particle.euc.c";

const char x1_particleAssertReqCalcNumBelowMax[] = "pDrv->m_uReqCalcNum < REQ_CALC_MAX";

const char x1_particleAssertPointsNotNil[] = "pPoints != NIL";

const char x1_particleAssertReqDispNumBelowMax[] = "pDrv->m_uReqDispNum < REQ_DISP_MAX";

const char x1_particleAssertPicNotNil[] = "pPic != NIL";

const char x1_particleAssertPNotNil[] = "p != NIL";

const char x1_particleAssertArrayNotNil[24] = "pArray != NIL";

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
    zgs_vec_store(dst, zgs_vec_add(zgs_vec_load(dst), zgs_vec_load(add)));
}

/* The four lanes of v converted to fixed point with fraction_bits into the words of row. */
static inline void _StoreFixed(XrgParticleRow *row, Vector4 v, int fraction_bits) {
    row->word[0] = zgs_vec_to_fixed(v.x, fraction_bits);
    row->word[1] = zgs_vec_to_fixed(v.y, fraction_bits);
    row->word[2] = zgs_vec_to_fixed(v.z, fraction_bits);
    row->word[3] = zgs_vec_to_fixed(v.w, fraction_bits);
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

/*
 * The positions that the particles had before the last logic frame moved them, for the pictures
 * between two logic frames: a picture shows each particle between that position and the one the
 * logic frame left. The positions are copied as a calc request begins and are valid for the logic
 * frame that copied them.
 */
#define XRG_PARTICLE_SHOWN_ARRAYS 256
#define XRG_PARTICLE_SHOWN_POINTS 32768

typedef struct XrgParticleShown {
    const XrgParticle *array;
    int count;
    float (*before)[4];
} XrgParticleShown;

static XrgParticleShown s_particleShown[XRG_PARTICLE_SHOWN_ARRAYS];
static int s_particleShownCount;
static float s_particleShownPool[XRG_PARTICLE_SHOWN_POINTS][4];
static int s_particleShownUsed;
static unsigned int s_particleShownSerial;

/* Copies the positions of an array that a calc request is about to move. */
static void _ShownBefore(const XrgParticle *particle, int count) {
    int i;

    if (s_particleShownSerial != x1_RgShownSerial) {
        s_particleShownSerial = x1_RgShownSerial;
        s_particleShownCount = 0;
        s_particleShownUsed = 0;
    }
    if (count <= 0 || s_particleShownCount >= XRG_PARTICLE_SHOWN_ARRAYS ||
        s_particleShownUsed + count > XRG_PARTICLE_SHOWN_POINTS) {
        return;
    }
    s_particleShown[s_particleShownCount].array = particle;
    s_particleShown[s_particleShownCount].count = count;
    s_particleShown[s_particleShownCount].before = &s_particleShownPool[s_particleShownUsed];
    for (i = 0; i < count; i++) {
        __builtin_memcpy(s_particleShownPool[s_particleShownUsed + i], particle[i].position.vec, sizeof(float[4]));
    }
    s_particleShownUsed += count;
    s_particleShownCount++;
}

/* The positions before the last logic frame of an array that it moved, or 0. */
static float (*_ShownFind(const XrgParticle *particle, int count))[4] {
    int i;

    if (s_particleShownSerial != x1_RgShownSerial) {
        return 0;
    }
    for (i = 0; i < s_particleShownCount; i++) {
        if (s_particleShown[i].array == particle && s_particleShown[i].count == count) {
            return s_particleShown[i].before;
        }
    }
    return 0;
}

static RgDrawView *s_pCurView_00A511F4;

/* The batch's drawing function, called by the model library's flush: every sprite as a strip. */
static void _DrawBatch(void *user) {
    const XrgParticleBatch *batch = user;
    ZrFrame *frame = x1_frame_current();
    int anchor = x1_frame_anchor();
    int i;

    /* The sprites lie at projected points, in the picture's own space: whatever anchor is current here
     * must not move them. */
    x1_frame_anchor_set(ZR_ANCHOR_CENTRE);
    zr_2d_set_state(frame, &batch->state);
    for (i = 0; i < batch->count; i++) {
        zr_2d_strip(frame, &batch->vertex[i * 4], 4);
    }
    x1_frame_anchor_set(anchor);
}

/* Queues the sprites of a batch with the state of the request. */
static void _SendBatch(const XrgParticleSprite *sprite, const Zr2dVertex *vertices, int count, int mode) {
    XrgParticleBatch *batch;

    batch = x1_nml_frame_alloc(sizeof(*batch) + (size_t)count * 4 * sizeof(vertices[0]));
    if (batch == 0) {
        return;
    }
    /* The sprites are added to the picture with a constant, written whatever the alpha test
     * says (the original's test never passes and keeps the color on failure), where their
     * depth is greater and without writing depth. */
    zr_state_default(&batch->state);
    batch->state.blend = ZR_BLEND_FIXED_ADD;
    batch->state.fixed_alpha = XRG_PARTICLE_BLEND_FIXED;
    batch->state.alpha_test = ZR_ATEST_NEVER;
    batch->state.alpha_fail = ZR_AFAIL_COLOR_ONLY;
    batch->state.depth_test = ZR_DEPTH_GREATER;
    batch->state.depth_write = 0;
    batch->state.texture.kind = ZR_TEXTURE_IMAGE;
    batch->state.texture.image = sprite->image;
    batch->state.texture_function = ZR_TFX_MODULATE;
    batch->state.texture_alpha = 1;
    batch->state.filter_linear = 0;
    batch->state.clamp_u = 1;
    batch->state.clamp_v = 1;
    batch->count = count;
    memcpy(batch->vertex, vertices, (size_t)count * 4 * sizeof(vertices[0]));
    x1_nmlModelDirectDraw(mode, _DrawBatch, batch);
}

/* One corner of a sprite at a position of the drawing space. */
static void _Corner(Zr2dVertex *vertex, int x, int y, int z, uint32_t rgba, float s, float t) {
    memset(vertex, 0, sizeof(*vertex));
    vertex->x = x - XRG_PARTICLE_HOME_X;
    vertex->y = y - XRG_PARTICLE_HOME_Y;
    vertex->z = (uint32_t)z & 0xFFFFFFu;
    vertex->rgba = rgba;
    vertex->s = s;
    vertex->t = t;
    vertex->q = 1.0f;
    vertex->fog = 255;
}

static RgDrawView *s_pCurView_00A511F4;

/*
 * Projects the particles and queues the visible ones as sprites of a textured, blended
 * strip of four corners. Particles are handled in batches of XRG_PARTICLE_DISP_BATCH.
 */
static void x1__Disp(XrgParticle *pPoints, unsigned int count, const XrgParticleSprite *sprite) {
    float depthLimit = XRG_PARTICLE_DEPTH_LIMIT;
    Zr2dVertex vertices[XRG_PARTICLE_DISP_BATCH * 4];
    RgDrawView *pView = s_pCurView_00A511F4;
    unsigned int done;
    int n;
    int rem;
    int sprites;
    Matrix4 view;
    Vector4 axisX;
    Vector4 axisY;
    Vector4 scaledAxis;
    const XrgParticle *first = pPoints;
    float shownAppearance[4];
    float (*before)[4] = x1_RgShownReached < 1.0f ? _ShownFind(pPoints, (int)count) : 0;

    /* The view matrix and the axis vectors, kept for the whole call. */
    __builtin_memcpy(view, pView->viewMatrix, sizeof(view));
    axisX = zgs_vec_load(pView->axisX);
    axisY = zgs_vec_load(pView->axisY);
    scaledAxis = axisX;
    scaledAxis.x *= 0.375f;
    scaledAxis.y *= 0.375f;
    for (done = 0; done < count; done += XRG_PARTICLE_DISP_BATCH) {
        n = XRG_PARTICLE_DISP_BATCH;
        rem = count - done;
        if (!(n < rem)) {
            n = rem;
        }
        sprites = 0;
        for (; n-- > 0; pPoints++) {
            /* The point through the view matrix, its clip judgement against its own w, then
             * the perspective division and axisY + p * axisX on all four lanes. */
            float shownPosition[4];
            Vector4 point;
            Vector4 screen;
            Vector4 half;
            Vector4 extent;
            int center[4];
            int size[2];
            unsigned int mask;
            float reciprocal;
            float intensity;
            uint32_t channel;
            uint32_t rgba;
            int ix;
            int iy;
            int x0;
            int x1;

            /* The position the picture shows: on the way from where the particle was before the
             * last logic frame to where that left it. */
            __builtin_memcpy(shownPosition, pPoints->position.vec, sizeof(shownPosition));
            if (before != 0) {
                const float *was = before[pPoints - first];
                int axis;

                for (axis = 0; axis < 3; axis++) {
                    shownPosition[axis] = x1_RgShownBetween(was[axis], shownPosition[axis]);
                }
            }
            point = zgs_vec_apply_point(view, zgs_vec_load(shownPosition));
            mask = zgs_vec_clip_judgement(point, point.w) & 0x3f;
            reciprocal = zgs_vec_quotient(1.0f, point.w);
            screen = zgs_vec_add(axisY, zgs_vec_mul(zgs_vec_scale(point, reciprocal), axisX));
            screen.w = 0.0f;
            /* A particle outside the view, or at or beyond the depth limit, is skipped. */
            if (mask != 0 || !(screen.z < depthLimit)) {
                continue;
            }
            center[0] = zgs_vec_to_fixed(screen.x, 4);
            center[1] = zgs_vec_to_fixed(screen.y, 4);
            center[2] = zgs_vec_to_fixed(screen.z, 4);
            center[3] = zgs_vec_to_fixed(screen.w, 4);
            /* The half size of the sprite on the screen: the particle's size, halved and
             * divided by the depth, along the view's scaled axes. */
            /* The size, the brightness and the two turns change by their rates once per logic
             * frame: a picture inside the logic frame shows them that much short of its end. */
            {
                int k;

                for (k = 0; k < 4; k++) {
                    shownAppearance[k] = pPoints->appearance.vec[k];
                    if (before != 0) {
                        shownAppearance[k] -= pPoints->appearanceRate.vec[k] * RG_FRAME_TIME * (1.0f - x1_RgShownReached);
                    }
                }
                if (before != 0) {
                    if (shownAppearance[0] < 0.0f) {
                        shownAppearance[0] = 0.0f;
                    }
                    if (shownAppearance[1] < 0.0f) {
                        shownAppearance[1] = 0.0f;
                    } else if (shownAppearance[1] > 1.0f) {
                        shownAppearance[1] = 1.0f;
                    }
                }
            }
            half = zgs_vec_make(shownAppearance[0] * 0.5f, shownAppearance[0] * 0.5f, 0.0f, 1.0f);
            half = zgs_vec_scale(half, reciprocal);
            extent = zgs_vec_mul(half, scaledAxis);
            if (pPoints->appearance.word[2] != 0) {
                extent.x *= cosf(shownAppearance[2]);
            }
            if (pPoints->appearance.word[3] != 0) {
                extent.y *= cosf(shownAppearance[3]);
            }
            size[0] = zgs_vec_to_fixed(extent.x, 4);
            size[1] = zgs_vec_to_fixed(extent.y, 4);
            ix = size[0];
            if ((unsigned int)(ix - 1) >= XRG_PARTICLE_SPRITE_HALF_MAX) {
                continue;
            }
            /* Every channel is the particle's intensity of 128. */
            intensity = shownAppearance[1];
            channel = (uint32_t)zgs_vec_to_fixed(128.0f * intensity, 0) & 0xFFu;
            rgba = channel | channel << 8 | channel << 16 | channel << 24;
            x0 = center[0] - ix;
            x1 = center[0] + ix;
            if (x0 > 0 && x1 < XRG_PARTICLE_COORD_LIMIT) {
                Zr2dVertex *quad = &vertices[sprites * 4];

                iy = size[1];
                _Corner(&quad[0], x0, center[1] - iy, center[2], rgba, sprite->sLow, sprite->tLow);
                _Corner(&quad[1], x1, center[1] - iy, center[2], rgba, sprite->sHigh, sprite->tLow);
                _Corner(&quad[2], x0, center[1] + iy, center[2], rgba, sprite->sLow, sprite->tHigh);
                _Corner(&quad[3], x1, center[1] + iy, center[2], rgba, sprite->sHigh, sprite->tHigh);
                sprites++;
            }
        }
        /* Queue the batch when it holds sprites. */
        if (sprites != 0) {
            _SendBatch(sprite, vertices, sprites, pView->projectionMode);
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
        if (x1_RgShownTrack) {
            _ShownBefore(req->particle, req->count);
        }
        _Calc(req->particle, req->count, req->rate, elapsed);
    }
    pDrv->m_uReqCalcNum = 0;
}

/* Declared here: the assertion texts are defined at the end of this file. */
extern const char x1_particleAssertEnvNotNil[];
extern const char x1_particleAssertViewNotNil[];

/* Draw callback: draws each display request's particles with the request's picture through _Disp. */
void x1__DrawDriver(void *pObject, RgDrawStudio *pStudio) {
    XrgParticleDriver *driver = pObject;
    RgDrawView *pView;
    XrgParticleDispReq *req;
    RgBxxPic *pic;
    XrgParticleSprite sprite;
    unsigned int i;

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
        sprite.image = x1_XrgBxxPicImage(pic);
        if (sprite.image == 0) {
            continue;
        }
        /* The sprite takes the picture inset by half a texel on every side. */
        sprite.sLow = 0.5f / (float)pic->width;
        sprite.tLow = 0.5f / (float)pic->height;
        sprite.sHigh = ((float)pic->width - 0.5f) / (float)pic->width;
        sprite.tHigh = ((float)pic->height - 0.5f) / (float)pic->height;
        x1__Disp(req->pPoints, req->count, &sprite);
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
        memset(pElement, 0, sizeof(*pElement));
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

const char x1_particleAssertD128Size[] = "sizeof(D128) == 16";

const char x1_particleAssertEnvNotNil[16] = "pEnv != NIL";

const char x1_particleAssertViewNotNil[16] = "pView != NIL";
