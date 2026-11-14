/* The battle camera (ov01/m_cam.c) and the effect object core (ov01/m_ef.c, m_ef_create.c and
 * the creators m_ef_create_eac_00.c and m_ef_create_so_14.c).
 *
 * The camera is driven through its entry points with real camera records and two field
 * actors: set, move (straight, along an arc, with each curve), shake and stop. Every frame
 * the positions, the bank and the perspective angle are checked against an evaluation
 * written here: the curves as plain formulas, the coordinates as a straight interpolation.
 * The studio camera's matrices are then computed by the studio and checked against a plain
 * look-at: the eye at the origin of the camera, the target straight ahead and in the middle
 * of the picture, no roll without a bank. IsMoving must change on the frame the move ends.
 *
 * The effect objects: the effect pool of the main program is counted through its two entry
 * points, each ported creator is run through MEfCreate with a real request until it ends
 * (both end in their constructor), and the pool must be empty again. The geometry helpers of
 * m_ef.c are checked against plain formulas. */
#include "shared.h"
#include "main/act_1.h"
#include "main/m_ef_obj.h"
#include "main/xgl_camera.h"
#include "main/xgl_render.h"
/* The studio camera's own record, for its matrices. */
typedef struct XglCameraScreen XglCameraScreen;
typedef struct XglCamera XglCamera;
#include "xgl_camera.h"
#include "main/xgl_studio.h"
#include "ov01/data_unit_org_get.h"
#include "ov01/m_cam.h"
#include "ov01/m_ef.h"
#include "ov01/m_ef_create.h"
/* The effect scheduler's view of the camera records, with its prototypes of the camera
 * renamed out of the way. */
#define x1_MCamSet sdv_MCamSet
#define x1_MCamMove sdv_MCamMove
#define x1_MCamGetCurrentCoord sdv_MCamGetCurrentCoord
#define x1_MCamStopMove sdv_MCamStopMove
#define x1_MCamIsMoving sdv_MCamIsMoving
#define x1_MCamShake sdv_MCamShake
#include "sdv.h"
#undef x1_MCamSet
#undef x1_MCamMove
#undef x1_MCamGetCurrentCoord
#undef x1_MCamStopMove
#undef x1_MCamIsMoving
#undef x1_MCamShake
#include "zohar/zrt.h"

extern Actor x1_actor[ACTOR_COUNT];

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

/* The camera of the effect objects (main/m_ef_obj.c). */
extern MEfObjCamParams x1_mefCamParams;

#define MAIN_PACK X1_TEST_MAIN_PACK
#define PI 3.14159265358979

static int failures;
static int checks;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)

/* The camera's record is the effect scheduler's: src/main/sdv.h names the same types. */
_Static_assert(_Generic((SdvCameraPoint *)0, MCamPointParams *: 1, default: 0) &&
                   _Generic((SdvCameraMove *)0, MCamMoveRequest *: 1, default: 0),
               "MCamPointParams and SdvCameraPoint are one record");
_Static_assert(sizeof(MCamMoveRequest) == sizeof(SdvCameraMove) &&
                   offsetof(MCamMoveRequest, path) == offsetof(SdvCameraMove, path) &&
                   offsetof(MCamMoveRequest, fixOnArrival) == offsetof(SdvCameraMove, fixOnArrival),
               "MCamMoveRequest and SdvCameraMove agree");

/* ---- Stand-ins ---- */

/* Debug screens of the main program that the linked libraries reach and nothing here runs. */
__attribute__((weak)) unsigned char UmnDataBaseStateData[256], x1_ItemBoxTbl[256], x1_EvtItemTbl[256];
__attribute__((weak)) int x1_printflg, x1_lineflg, x1_dispflg, x1_collflg;
__attribute__((weak)) const char *x1_PauseMenuFieldObjectLabel[16];
#define DEBUG_STAND_IN(name)                                                                                           \
    __attribute__((weak)) void name(void) {}
DEBUG_STAND_IN(x1_HexToStr)
DEBUG_STAND_IN(x1_updateWind)
DEBUG_STAND_IN(x1_updateLight)
DEBUG_STAND_IN(x1_initLight3)
DEBUG_STAND_IN(x1_initLight2)
DEBUG_STAND_IN(x1_initCursor)
DEBUG_STAND_IN(x1_drawRect2)
DEBUG_STAND_IN(x1_drawBox2)

/* The attack and defence ranges of two units, in hundredths. */
static UnitInitData units[4];
UnitInitData *x1_dataUnitInitGet(int entry) {
    return entry >= 0 && entry < 4 ? &units[entry] : 0;
}

/* The creators of the files this test does not link: they are not run here. */
#define CREATOR(name)                                                                                                  \
    __attribute__((weak)) int name(MEfObjRecord *self) {                                                               \
        (void)self;                                                                                                    \
        return 0;                                                                                                      \
    }
CREATOR(x1_MEfCreate_MSP00)
CREATOR(x1_MEfCreate_BP00)
CREATOR(x1_MEfCreate_SMP01)
CREATOR(x1_MEfCreate_AMP02)
CREATOR(x1_MEfCreate_MSP02)
CREATOR(x1_MEfCreate_SOLB)
CREATOR(x1_MEfCreate_ECM01)
CREATOR(x1_MEfCreate_ECM02)
CREATOR(x1_MEfCreate_GAMERA)
CREATOR(x1_MEfCreate_EAD00)
CREATOR(x1_MEfCreate_DORA)
CREATOR(x1_MEfCreate_KOSBW02)

/* The effect pool counted through its entry points (linked with --wrap). */
void *__real_x1_MEfObjCreate(void);
int __real_x1_MEfObjDestroy(void *object);
static int live_objects, created_objects, destroyed_objects;
void *__wrap_x1_MEfObjCreate(void) {
    void *object = __real_x1_MEfObjCreate();
    if (object) {
        live_objects++;
        created_objects++;
    }
    return object;
}
int __wrap_x1_MEfObjDestroy(void *object) {
    int result = __real_x1_MEfObjDestroy(object);
    if (result) {
        live_objects--;
        destroyed_objects++;
    }
    return result;
}

/* ---- Helpers ---- */

static int finite4(const Vector4 *v) {
    return isfinite(v->x) && isfinite(v->y) && isfinite(v->z) && isfinite(v->w);
}

static int near(double a, double b, double tolerance) {
    return fabs(a - b) <= tolerance;
}

static int near3(const Vector4 *a, double x, double y, double z, double tolerance) {
    return near(a->x, x, tolerance) && near(a->y, y, tolerance) && near(a->z, z, tolerance);
}

/* The curves of the moves, as the comment of MCamIpType gives them. */
static double curve(int mode, int elapsed, int duration) {
    double r = (double)elapsed / duration;
    switch (mode) {
    case MCAM_IP_LINEAR: return r;
    case MCAM_IP_SINE_IN_OUT: return (1.0 - cos(PI * r)) / 2.0;
    case MCAM_IP_SINE_IN: return 1.0 - cos(PI * r / 2.0);
    case MCAM_IP_SINE_OUT: return sin(PI * r / 2.0);
    }
    return 0.0;
}

static void fixed_point(MCamPointParams *point, float x, float y, float z) {
    memset(point, 0, sizeof(*point));
    point->mode = MCAM_BASE_FIXED;
    point->fixedCoord.x = x;
    point->fixedCoord.y = y;
    point->fixedCoord.z = z;
    point->coordOffset.mode = MCAM_OFFSET_NONE;
}

static StudioCamera *camera;

/* One frame of the battle camera, then the studio's matrices of the camera. */
static void frame(void) {
    x1_MCamExec();
    x1_xglCameraMove(camera);
}

/*
 * The studio camera against a plain look-at from the eye to the target: the camera's origin
 * is the eye, its forward axis (-Z) points at the target, its X axis is level when there is
 * no bank, and the target projects to the middle of the picture in front of the camera.
 */
static void check_look_at(const Vector4 *eye, const Vector4 *target, int level, const char *what) {
    Vector4 origin = {0.0f, 0.0f, 0.0f, 1.0f};
    Vector4 forward_axis = {0.0f, 0.0f, -1.0f, 0.0f};
    Vector4 x_axis = {1.0f, 0.0f, 0.0f, 0.0f};
    Vector4 world, forward, side, clip;
    double dx = target->x - eye->x, dy = target->y - eye->y, dz = target->z - eye->z;
    double length = sqrt(dx * dx + dy * dy + dz * dz);
    Matrix4 *transform = &((XglCamera *)camera)->transform;

    x1_xglVectorMulMat(&world, *transform, &origin);
    x1_xglVectorMulMat(&forward, *transform, &forward_axis);
    x1_xglVectorMulMat(&side, *transform, &x_axis);
    x1_xglVectorMulMat(&clip, ((XglCamera *)camera)->volume[0].viewMatrix, target);
    CHECK(near3(&world, eye->x, eye->y, eye->z, 1e-3));
    CHECK(near3(&forward, dx / length, dy / length, dz / length, 2e-3));
    if (level)
        CHECK(near(side.y, 0.0, 1e-3));
    CHECK(clip.w > 0.0f);
    CHECK(near(clip.x / clip.w, 0.0, 2e-3) && near(clip.y / clip.w, 0.0, 2e-3));
    if (!near(clip.x / clip.w, 0.0, 2e-3) || !near3(&forward, dx / length, dy / length, dz / length, 2e-3))
        printf("%s: forward %.4f %.4f %.4f want %.4f %.4f %.4f, target at %.4f %.4f\n", what, forward.x, forward.y,
               forward.z, dx / length, dy / length, dz / length, clip.x / clip.w, clip.y / clip.w);
}

/* ---- The camera ---- */

static void test_take_control(void) {
    Vector4 coord;

    /* The studio camera before the battle: at (10, -20, 30), turned 90 degrees about Y. */
    camera->position.vector.x = 10.0f;
    camera->position.vector.y = -20.0f;
    camera->position.vector.z = 30.0f;
    camera->position.vector.w = 1.0f;
    camera->rotation.vector.x = 0.0f;
    camera->rotation.vector.y = (float)(PI / 2);
    camera->rotation.vector.z = 0.0f;
    camera->fov = 1.0f;
    CHECK(x1_MCamTakeControl() == 1);
    CHECK(x1_MCamIsActive());
    CHECK(x1_MCamTakeControl() == 0);
    CHECK(x1_MCamGetSysCam() == camera);
    /* Point 0 at the camera, point 1 one unit along the direction its rotation gives:
     * (-sin y cos x, sin x, -cos y cos x). */
    frame();
    x1_MCamGetCurrentCoord(&coord, 0);
    CHECK(near3(&coord, 10.0, -20.0, 30.0, 1e-4) && coord.w == 1.0f);
    x1_MCamGetCurrentCoord(&coord, 1);
    CHECK(near3(&coord, 9.0, -20.0, 30.0, 1e-3));
    x1_MCamGetCurrentCoord(&coord, 7);
    CHECK(coord.x == 0.0f && coord.y == 0.0f && coord.z == 0.0f && coord.w == 1.0f);
    /* The default perspective is 40 degrees, in the studio camera's own record too. */
    CHECK(near(camera->fov, 40.0 * PI / 180.0, 1e-5));
    CHECK(((XglCamera *)camera)->travel.fov == camera->fov);
    CHECK(near3(&((XglCamera *)camera)->travel.position, 10.0, -20.0, 30.0, 1e-4));
}

static void test_set(void) {
    MCamPointParams point;
    Vector4 coord, base, eye;
    Actor *first = &x1_actor[0], *second = &x1_actor[1];

    /* Point 0: a fixed point with an offset in x, y and z. */
    fixed_point(&point, 0.0f, -1.5f, 6.0f);
    point.coordOffset.mode = MCAM_OFFSET_XYZ;
    point.coordOffset.offset.x = 0.5f;
    point.coordOffset.offset.y = -0.25f;
    point.coordOffset.offset.z = 1.0f;
    x1_MCamSet(MCAM_POINT_COORD, &point);
    /* Point 1: the first actor's position. */
    memset(&point, 0, sizeof(point));
    point.mode = MCAM_BASE_ACTOR;
    point.actor = first;
    point.partSelector = 0;
    x1_MCamSet(MCAM_POINT_TARGET, &point);
    frame();
    x1_MCamGetCurrentCoord(&coord, 0);
    CHECK(near3(&coord, 0.5, -1.75, 7.0, 1e-5));
    x1_MCamGetCurrentCoord(&coord, 1);
    CHECK(near3(&coord, 2.0, -0.5, -3.0, 1e-5));
    /* The base coordinate of an actor point carries the actor's turn plus pi in w. */
    x1_MCamGetCurrentBaseCoord(&base, 1);
    CHECK(near(base.w, fmod(0.3 + PI, 2 * PI), 1e-5));
    x1_MCamGetCurrentEye(&eye);
    {
        double dx = 2.0 - 0.5, dy = -0.5 + 1.75, dz = -3.0 - 7.0, l = sqrt(dx * dx + dy * dy + dz * dz);
        CHECK(near3(&eye, dx / l, dy / l, dz / l, 1e-4));
    }
    CHECK(near3(&camera->position.vector, 0.5, -1.75, 7.0, 1e-5));
    {
        Vector4 eye_point = {0.5f, -1.75f, 7.0f, 1.0f}, target = {2.0f, -0.5f, -3.0f, 1.0f};
        check_look_at(&eye_point, &target, 1, "set");
    }

    /* Point 1 between the two actors at a ratio, with a polar offset of no length. */
    memset(&point, 0, sizeof(point));
    point.mode = MCAM_BASE_RATIO;
    point.actorA = first;
    point.actorB = second;
    point.ratio = 0.25f;
    x1_MCamSet(MCAM_POINT_TARGET, &point);
    frame();
    x1_MCamGetCurrentCoord(&coord, 1);
    CHECK(near3(&coord, 2.0 + 0.25 * (-4.0 - 2.0), -0.5, -3.0 + 0.25 * (5.0 + 3.0), 1e-5));
    CHECK(near(x1_MCamGetLengthActor(1), sqrt(6.0 * 6.0 + 8.0 * 8.0), 1e-4));

    /* Point 1 where the attack range of unit 1 and the defence range of unit 2 meet:
     * (length + attack - defence) / 2 from the first actor. */
    point.mode = MCAM_BASE_RANGE;
    point.atkUnitId = 1;
    point.defUnitId = 2;
    x1_MCamSet(MCAM_POINT_TARGET, &point);
    frame();
    x1_MCamGetCurrentCoord(&coord, 1);
    {
        double length = 10.0, along = (length + 3.0 - 1.0) * 0.5 / length;
        CHECK(near3(&coord, 2.0 + along * -6.0, -0.5, -3.0 + along * 8.0, 1e-4));
    }

    /* Bank and perspective. */
    point.bank = 0.2f;
    point.perspectiveAngle = 60.0f;
    x1_MCamSet(MCAM_POINT_BANK, &point);
    x1_MCamSet(MCAM_POINT_PERS, &point);
    frame();
    CHECK(near(camera->rotation.vector.z, 0.2, 1e-6));
    CHECK(near(camera->fov, 60.0 * PI / 180.0, 1e-5));
    point.bank = 0.0f;
    point.perspectiveAngle = 0.0f;
    x1_MCamSet(MCAM_POINT_BANK, &point);
    x1_MCamSet(MCAM_POINT_PERS, &point);
    frame();
    CHECK(near(camera->fov, 40.0 * PI / 180.0, 1e-5));

    /* The target back at a fixed point. */
    fixed_point(&point, 2.0f, -0.5f, -3.0f);
    x1_MCamSet(MCAM_POINT_TARGET, &point);
    frame();
}

/* A straight move of point 0 from where it is to a fixed point, with each curve. */
static void test_move_straight(void) {
    static const char *names[] = {"linear", "sine in-out", "sine in", "sine out"};
    MCamMoveRequest request;
    Vector4 start, coord;
    int mode, k, duration = 24;
    double worst = 0.0;

    for (mode = MCAM_IP_LINEAR; mode <= MCAM_IP_SINE_OUT; mode++) {
        float tx = mode & 1 ? 4.0f : -3.0f;
        x1_MCamGetCurrentCoord(&start, 0);
        memset(&request, 0, sizeof(request));
        fixed_point(&request.target, tx, -2.0f, 9.0f);
        request.path = 0;
        request.mode = mode;
        request.duration = duration;
        x1_MCamMove(MCAM_POINT_COORD, &request);
        CHECK(x1_MCamIsMoving(MCAM_POINT_COORD));
        for (k = 1; k <= duration; k++) {
            double r = curve(mode, k, duration);
            frame();
            x1_MCamGetCurrentCoord(&coord, 0);
            CHECK(finite4(&coord));
            CHECK(near3(&coord, start.x + (tx - start.x) * r, start.y + (-2.0 - start.y) * r,
                        start.z + (9.0 - start.z) * r, 2e-3));
            worst = fmax(worst, fabs(coord.x - (start.x + (tx - start.x) * r)));
            /* Moving until the frame that reaches the duration. */
            CHECK(x1_MCamIsMoving(MCAM_POINT_COORD) == (k < duration));
        }
        CHECK(near3(&camera->position.vector, tx, -2.0, 9.0, 1e-4));
        printf("move %s: %d frames, largest difference from the curve %.6f\n", names[mode], duration, worst);
    }
    {
        Vector4 target = {2.0f, -0.5f, -3.0f, 1.0f};
        check_look_at(&camera->position.vector, &target, 1, "after the moves");
    }
}

/* A move of the target that follows a moving actor: the drift of the actor is added. */
static void test_move_follow(void) {
    MCamMoveRequest request;
    Vector4 start, coord;
    Actor *first = &x1_actor[0];
    int k, duration = 10;

    x1_MCamGetCurrentCoord(&start, 1);
    memset(&request, 0, sizeof(request));
    request.target.mode = MCAM_BASE_ACTOR;
    request.target.actor = first;
    request.mode = MCAM_IP_LINEAR;
    request.duration = duration;
    request.fixOnArrival = 1;
    x1_MCamMove(MCAM_POINT_TARGET, &request);
    for (k = 1; k <= duration; k++) {
        /* The actor walks along x while the camera turns to it. */
        double r = (double)k / duration;
        float end_x = 2.0f, x;
        first->position.x = 2.0f + 0.1f * k;
        x = first->position.x;
        frame();
        x1_MCamGetCurrentCoord(&coord, 1);
        /* The straight path to the end stored at the start, plus the actor's drift scaled. */
        CHECK(near(coord.x, start.x + (end_x - start.x) * r + (x - end_x) * r, 1e-4));
    }
    CHECK(!x1_MCamIsMoving(MCAM_POINT_TARGET));
    /* Fixed on arrival: the point no longer follows the actor. */
    first->position.x = 7.0f;
    frame();
    x1_MCamGetCurrentCoord(&coord, 1);
    CHECK(near(coord.x, 2.0 + 0.1 * duration, 1e-4));
    first->position.x = 2.0f;
}

/* An arc of point 0 around point 1: the distance to the pivot goes straight from the start's
 * to the end's. */
static void test_move_arc(void) {
    MCamMoveRequest request;
    Vector4 start, pivot, coord;
    double d0, d1;
    int k, duration = 16;

    x1_MCamGetCurrentCoord(&start, 0);
    x1_MCamGetCurrentCoord(&pivot, 1);
    d0 = sqrt(pow(start.x - pivot.x, 2) + pow(start.y - pivot.y, 2) + pow(start.z - pivot.z, 2));
    memset(&request, 0, sizeof(request));
    fixed_point(&request.target, pivot.x + 8.0f, pivot.y - 1.0f, pivot.z);
    d1 = sqrt(64.0 + 1.0);
    request.path = 1;
    request.mode = MCAM_IP_SINE_IN_OUT;
    request.duration = duration;
    x1_MCamMove(MCAM_POINT_COORD, &request);
    for (k = 1; k <= duration; k++) {
        double r = curve(MCAM_IP_SINE_IN_OUT, k, duration), d;
        frame();
        x1_MCamGetCurrentCoord(&coord, 0);
        CHECK(finite4(&coord));
        d = sqrt(pow(coord.x - pivot.x, 2) + pow(coord.y - pivot.y, 2) + pow(coord.z - pivot.z, 2));
        CHECK(near(d, d0 + (d1 - d0) * r, 2e-2));
    }
    CHECK(near3(&coord, pivot.x + 8.0, pivot.y - 1.0, pivot.z, 5e-3));
    check_look_at(&coord, &pivot, 1, "after the arc");
}

/* Bank and perspective moves, and a stop half way. */
static void test_move_bank_pers(void) {
    MCamMoveRequest request;
    int k, duration = 12;
    float bank_start = camera->rotation.vector.z, fov_start = camera->fov;
    Vector4 coord, held;

    memset(&request, 0, sizeof(request));
    request.target.bank = 0.5f;
    request.target.perspectiveAngle = 70.0f;
    request.mode = MCAM_IP_SINE_OUT;
    request.duration = duration;
    x1_MCamMove(MCAM_POINT_BANK, &request);
    x1_MCamMove(MCAM_POINT_PERS, &request);
    for (k = 1; k <= duration; k++) {
        double r = curve(MCAM_IP_SINE_OUT, k, duration);
        frame();
        CHECK(near(camera->rotation.vector.z, bank_start + (0.5 - bank_start) * r, 1e-4));
        CHECK(near(camera->fov, fov_start + (70.0 * PI / 180.0 - fov_start) * r, 1e-4));
        CHECK(x1_MCamIsMoving(MCAM_POINT_BANK) == (k < duration));
        CHECK(x1_MCamIsMoving(MCAM_POINT_PERS) == (k < duration));
    }
    /* With a bank the camera's X axis leaves the level. */
    {
        Vector4 x_axis = {1.0f, 0.0f, 0.0f, 0.0f}, side;
        x1_xglVectorMulMat(&side, ((XglCamera *)camera)->transform, &x_axis);
        CHECK(fabs(side.y) > 0.1);
    }

    /* A zero duration is made one frame. */
    memset(&request, 0, sizeof(request));
    request.target.bank = 0.0f;
    request.duration = 0;
    x1_MCamMove(MCAM_POINT_BANK, &request);
    CHECK(request.duration == 1);
    frame();
    CHECK(camera->rotation.vector.z == 0.0f && !x1_MCamIsMoving(MCAM_POINT_BANK));

    /* Stop a coordinate move half way: the point stays where the move left it. */
    memset(&request, 0, sizeof(request));
    fixed_point(&request.target, -20.0f, 0.0f, 0.0f);
    request.duration = 10;
    x1_MCamMove(MCAM_POINT_COORD, &request);
    for (k = 0; k < 5; k++)
        frame();
    x1_MCamGetCurrentCoord(&held, 0);
    x1_MCamStopMove(MCAM_POINT_COORD);
    CHECK(!x1_MCamIsMoving(MCAM_POINT_COORD));
    for (k = 0; k < 5; k++)
        frame();
    x1_MCamGetCurrentCoord(&coord, 0);
    CHECK(near3(&coord, held.x, held.y, held.z, 1e-5));
    /* Unknown points are refused. */
    CHECK(x1_MCamIsMoving(9) == 0);
}

/* The shake: a hold phase on a sine of the phase, then a decay of the amplitude. */
static void test_shake(void) {
    Vector4 angle;
    double amplitude = 10.0 * PI / 180.0 * 0.5, step = (PI / 2) / 4, decay, phase = 0.0;
    int k, hold = 8, decay_frames = 4;

    decay = amplitude / decay_frames;
    x1_MCamShake(0x1 | 0x100, 10, 4, hold, decay_frames);
    CHECK(x1_MCamIsShaking());
    for (k = 1; k <= hold + decay_frames + 1; k++) {
        double offset;
        frame();
        x1_MCamGetCurrentAngle(&angle, 0);
        if (k <= hold) {
            phase = fmod(phase + step, 2 * PI);
            offset = amplitude * sin(phase);
        } else if (k <= hold + decay_frames) {
            amplitude -= decay;
            phase = fmod(phase + step, 2 * PI);
            offset = amplitude * sin(phase);
        } else {
            offset = 0.0;
        }
        CHECK(near(camera->rotation.vector.x, angle.x + offset, 2e-4));
        CHECK(near(camera->rotation.vector.y, angle.y, 1e-6));
        CHECK(near(camera->rotation.vector.z, offset, 2e-4));
        CHECK(x1_MCamIsShaking() == (k <= hold + decay_frames));
    }
    /* Without a phase step the offset flips side each frame; a zero amplitude stops it. */
    x1_MCamShake(0x10, 4, 0, 4, 0);
    frame();
    x1_MCamGetCurrentAngle(&angle, 0);
    {
        double a = 4.0 * PI / 180.0 * 0.5;
        /* From an offset of zero the first side is the negative one. */
        CHECK(near(camera->rotation.vector.y, angle.y - a, 1e-5));
        frame();
        CHECK(near(camera->rotation.vector.y, angle.y + a, 1e-5));
    }
    x1_MCamShake(0x10, 0, 0, 4, 0);
    CHECK(!x1_MCamIsShaking());
}

static void test_camera(void) {
    Actor *first = &x1_actor[0], *second = &x1_actor[1];

    memset(first, 0, sizeof(*first));
    memset(second, 0, sizeof(*second));
    first->position.x = 2.0f;
    first->position.y = -0.5f;
    first->position.z = -3.0f;
    first->rotation.y = 0.3f;
    second->position.x = -4.0f;
    second->position.y = -0.5f;
    second->position.z = 5.0f;
    units[1].atkRange = 300;
    units[2].defRange = 100;

    /* The picture size the studio cameras take their screen from. */
    x1_sRender.reso.frame_width = 512;
    x1_sRender.reso.frame_height = 448;
    x1_xglStudioInit();
    x1_xglStudioMainCameraInit();
    camera = x1_xglStudioGetCamera2(0);
    x1_MCamInit();
    CHECK(!x1_MCamIsActive());
    test_take_control();
    test_set();
    test_move_straight();
    test_move_follow();
    test_move_arc();
    test_move_bank_pers();
    test_shake();
    /* The camera given back is the one taken. */
    {
        float x = camera->position.vector.x;
        (void)x;
        CHECK(x1_MCamReleaseControl() == 1);
        CHECK(near3(&camera->position.vector, 10.0, -20.0, 30.0, 1e-6));
        CHECK(x1_MCamReleaseControl() == 0);
    }
}

/* ---- The effect objects ---- */

/* The free objects of the pool, found by taking them all and giving them back. */
static int pool_free(void) {
    void *taken[128];
    int count = 0, i;
    while (count < 128 && (taken[count] = x1_MEfObjCreate()) != 0)
        count++;
    for (i = 0; i < count; i++)
        x1_MEfObjDestroy(taken[i]);
    return count;
}

static void test_effect_objects(void) {
    MEfCreateParam request;
    int frame_index, before;

    x1_MEfObjInit();
    x1_MEfObjEnabled(1);
    before = pool_free();
    printf("effect pool: %d objects free\n", before);
    CHECK(before == 96);
    created_objects = destroyed_objects = live_objects = 0;

    /* EAC00 (type 3) and SO14 (type 11): each takes one object and gives it back in its
     * constructor, so the effect ends where it starts. */
    memset(&request, 0, sizeof(request));
    request.command_value = 3;
    request.spawn_context0 = &x1_actor[0];
    request.spawn_context1 = &x1_actor[1];
    CHECK(x1_MEfCreate(&request) == 1);
    CHECK(created_objects == 1 && destroyed_objects == 1 && live_objects == 0);
    request.command_value = 11;
    CHECK(x1_MEfCreate(&request) == 1);
    CHECK(created_objects == 2 && destroyed_objects == 2 && live_objects == 0);
    for (frame_index = 0; frame_index < 8; frame_index++) {
        x1_MEfObjExec1st();
        x1_MEfObjExec2nd();
    }
    CHECK(live_objects == 0);
    /* An unknown type creates nothing. */
    request.command_value = 14;
    CHECK(x1_MEfCreate(&request) == 0);
    request.command_value = -1;
    CHECK(x1_MEfCreate(&request) == 0);
    CHECK(created_objects == 2);
    /* A type of several objects with a creator this test does not link (ECM02, four objects):
     * every object is taken and given back. */
    request.command_value = 8;
    CHECK(x1_MEfCreate(&request) == 1);
    CHECK(created_objects == 6 && destroyed_objects == 6 && live_objects == 0);
    CHECK(pool_free() == 96);
    printf("effect objects: %d created, %d destroyed, %d alive\n", created_objects, destroyed_objects, live_objects);
}

/* The geometry helpers of m_ef.c against plain formulas. srsAtan2 reads a table in steps of
 * 1/1024 of the tangent. */
static void test_effect_geometry(void) {
    Vector4 from = {1.0f, 2.0f, 3.0f, 1.0f}, to = {4.0f, -1.0f, 7.0f, 1.0f}, angle, out, center;
    Matrix4 matrix;
    Actor *actor = &x1_actor[2];
    double d, horizontal;
    int i, rejected;

    x1_MEfCalcAngle(&angle, &from, &to);
    horizontal = sqrt(3.0 * 3.0 + 4.0 * 4.0);
    CHECK(near(angle.x, atan2(2.0 - -1.0, horizontal), 2e-3));
    CHECK(near(angle.y, atan2(3.0, 4.0), 2e-3));
    CHECK(angle.z == 0.0f && angle.w == 1.0f);

    memset(actor, 0, sizeof(*actor));
    actor->position.x = 3.0f;
    actor->position.y = -1.0f;
    actor->position.z = 2.0f;
    actor->position.w = 5.0f;
    actor->rotation.y = 0.0f;
    x1_MEfGetActorMatrix(&matrix, actor, (u32)MEF_POINT_ACTOR);
    for (i = 0; i < 3; i++)
        CHECK(matrix[i][i] == 1.0f);
    CHECK(matrix[3][0] == 3.0f && matrix[3][1] == -1.0f && matrix[3][2] == 2.0f && matrix[3][3] == 1.0f);
    x1_MEfGetActorCoord(&out, actor, (u32)MEF_POINT_ACTOR_RAISED);
    CHECK(near3(&out, 3.0, 1.5, 2.0, 1e-6) && out.w == 1.0f);
    x1_MEfGetActorMatrix(&matrix, 0, (u32)MEF_POINT_ACTOR);
    CHECK(matrix[0][0] == 1.0f && matrix[3][3] == 1.0f && matrix[3][0] == 0.0f);

    center.x = 1.0f;
    center.y = 2.0f;
    center.z = -3.0f;
    center.w = 1.0f;
    for (i = 0; i < 16; i++) {
        x1_MEfCalcCircumXZ(&out, &center, 2.5f);
        d = sqrt(pow(out.x - 1.0, 2) + pow(out.z + 3.0, 2));
        CHECK(near(d, 2.5, 1e-3) && out.y == 2.0f && finite4(&out));
    }

    /* The squares of the vertex makers around a point straight ahead of the camera. */
    {
        Vector4 ahead, vertices[4], screen[4], local = {0.0f, 0.0f, -5.0f, 1.0f};
        /* The camera given back has not been moved since the studio set it up: its screen
         * takes two moves to settle (the clip range is derived from the projection of the
         * move before). */
        x1_xglCameraMove(camera);
        x1_xglCameraMove(camera);
        x1_xglVectorMulMat(&ahead, ((XglCamera *)camera)->transform, &local);
        x1_MEfObjExec1st();
        /* The corners are points in the world, which the render services project with the
         * effect camera as the original's helper did. */
        x1_MEfMake4Vertex(vertices, &ahead, 0.25f);
        rejected = 0;
        for (i = 0; i < 4; i++) {
            CHECK(finite4(&vertices[i]));
            rejected +=
                x1_MMathRotTransPersClip(&screen[i], x1_mefCamParams.screen, x1_mefCamParams.matrix, &vertices[i]) != 0;
        }
        CHECK(rejected == 0);
        /* The projected corners are screen points of whole sixteenths of a pixel (SdvScreenPoint):
         * the square, 0.25 to each side of a point 5 ahead, is centred on the middle of the
         * drawing space and symmetric. */
        {
            SdvScreenQuad q[4];
            memcpy(q, screen, sizeof(q));
            printf("square corners: (%d %d) (%d %d) (%d %d) (%d %d)\n", q[0].point.x, q[0].point.y, q[1].point.x,
                   q[1].point.y, q[2].point.x, q[2].point.y, q[3].point.x, q[3].point.y);
            CHECK(q[0].point.x != q[2].point.x && q[0].point.y != q[1].point.y);
            CHECK(abs((q[0].point.x + q[2].point.x) / 2 - 0x8000) <= 16 &&
                  abs((q[0].point.y + q[1].point.y) / 2 - 0x8000) <= 16);
        }
        x1_MEfMake4Vertex2(vertices, &ahead, 0.25f, 0.4f);
        rejected = 0;
        for (i = 0; i < 4; i++)
            rejected +=
                x1_MMathRotTransPersClip(&screen[i], x1_mefCamParams.screen, x1_mefCamParams.matrix, &vertices[i]) != 0;
        CHECK(rejected == 0);
    }
}

int main(void) {
    FILE *probe;

    zrt_float_mode_enter();
    probe = fopen(MAIN_PACK, "rb");
    if (!probe) {
        printf("skipped: %s does not exist\n", MAIN_PACK);
        return 77;
    }
    fclose(probe);

    test_camera();
    test_effect_objects();
    test_effect_geometry();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
