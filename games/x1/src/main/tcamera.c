#include "common.h"
#include "shared.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "main/tcamera.h"
#include "camera.h"
#include "main/game_init_camera.h"
#include "main/game_loop_state.h"
#include "main/field_step.h"
#include "main/game_camera.h"
#include "main/nml_model_set.h"
#include "main/spl.h"
#include "main/xgl_2.h"
#include "main/xgl_font.h"
#include "main/fcv2.h"
#include "quadword.h"
#include "engine/zgs_vec.h"

#define TCAMERA_ROTATION(camera) (&((TCamera *)(camera))->rotation)
#define TCAMERA_TRANSLATION(camera) (&((TCamera *)(camera))->translation)

/* Field of view of a TCamera (+0x94), set by TCAMERA_setFov and TCAMERA_fovSPL. */
#define TCAMERA_FOV(camera) (((TCamera *)(camera))->fieldOfView)

/*
 * The cursor of a motion pack read. The original kept it at the start of the
 * scratchpad. The cursor of the first format (FCVPack) is private to
 * main/fcv2.c, so it gets storage that is larger than that record and
 * aligned for its pointers.
 */
typedef union TCameraPackCursor {
    FCV2Pack second;
    void *words[8];
} TCameraPackCursor;

typedef unsigned int CameraVectorStorage __attribute__((mode(TI)));

typedef union {
    Vector4 vector;
    CameraVectorStorage storage;
} MpackInterest;

/*
 * TCAMERA_get indexes the camera table `tcamera`; Java_xeno_Camera_create__I
 * (src/main/camera.c) computes the same `tcamera + camera_id * 0x12c0` address.
 */
extern CameraWork x1_tcamera[];

extern PadPrefix x1_PadData[];

extern float x1_SPL_getValue(void *spline, int index, float frame);
extern StudioCamera *x1_xglStudioGetActiveCamera(void);
extern void x1_DB_incPos(int x, int y);
/* The pack readers of main/fcv2.c, which its header does not declare. */
extern void x1_FCV_resetPack(FCVPack *pack, void *source);
extern void x1_FCV2_resetPack(FCV2Pack *pack, FCV2CurveData *curve);
extern void x1_nmlModelSetGlobalFogCol(const Vector4 *color);

const char x1_translationXFormat[] = "TX %7.3f";

const char x1_translationYFormat[] = "TY %7.3f";

const char x1_translationZFormat[] = "TZ %7.3f";

const char x1_interestXFormat[] = "IX %7.3f";

const char x1_interestYFormat[] = "IY %7.3f";

const char x1_interestZFormat[] = "IZ %7.3f";

const char x1_rotationXFormat[] = "RX %7.3f";

const char x1_rotationYFormat[] = "RY %7.3f";

const char x1_rotationZFormat[] = "RZ %7.3f";

const char x1_fovValueFormat[] = "FOV%7.3f";

const char x1_translationVectorFormat[24] = "trans (%f %f %f)";

const char x1_rotationVectorFormat[24] = "rotate(%f %f %f)";

const char x1_fovFormat[24] = "fov (%f)";

static int camDisp = 0;

static MpackInterest mpack_interest;

TCamera *x1_TCAMERA_get(int camera_id) {
    return (TCamera *)&x1_tcamera[camera_id];
}

/* Prints the active camera's translation, look-at or rotation, and field of view. */
void x1_TCAMERA_info(void) {
    StudioCamera *camera = x1_xglStudioGetActiveCamera();
    Vector4 *translation = &camera->position.vector;
    Vector4 *rotation = &camera->rotation.vector;
    Vector4 *interest = &mpack_interest.vector;

    x1_DB_println(x1_translationXFormat, (double)translation->x);
    x1_DB_println(x1_translationYFormat, (double)translation->y);
    x1_DB_println(x1_translationZFormat, (double)translation->z);
    x1_DB_incPos(0, 6);
    if (interest->w > 0.0f) {
        x1_DB_println(x1_interestXFormat, (double)interest->x);
        x1_DB_println(x1_interestYFormat, (double)interest->y);
        x1_DB_println(x1_interestZFormat, (double)interest->z);
        interest->w = 0.0f;
    } else {
        x1_DB_println(x1_rotationXFormat, (double)(rotation->x / 3.1415927f * 180.0f));
        x1_DB_println(x1_rotationYFormat, (double)(rotation->y / 3.1415927f * 180.0f));
        x1_DB_println(x1_rotationZFormat, (double)(rotation->z / 3.1415927f * 180.0f));
    }
    x1_DB_incPos(0, 6);
    x1_DB_println(x1_fovValueFormat, (double)(camera->fov / 3.1415927f * 180.0f));
}

/*
 * Reads the camera's translation, look-at point, roll and field of view from
 * the packed curve source at frame, using a packed cursor in the scratchpad.
 * The translation and look-at point give yaw and pitch through the same
 * subtraction TCAMERA_setView uses. Roll and field of view are degrees
 * converted to radians.
 */
void x1_TCAMERA_transMPack(TCamera *camera, void *source, float frame) {
    Vector4 *translation = TCAMERA_TRANSLATION(camera);
    Vector4 *rotation = TCAMERA_ROTATION(camera);
    float interest[4];
    Vector4 direction;
    float yaw;
    float radiansPerDegree;
    float positionScale;
    TCameraPackCursor cursor;
    FCVPack *pack = (FCVPack *)&cursor;

    x1_FCV_resetPack(pack, source);
    positionScale = 0.1f;
    translation->x = x1_FCV_getPackValue(pack, frame) * positionScale;
    translation->y = x1_FCV_getPackValue(pack, frame) * positionScale;
    translation->z = x1_FCV_getPackValue(pack, frame) * positionScale;
    interest[0] = x1_FCV_getPackValue(pack, frame) * positionScale;
    interest[1] = x1_FCV_getPackValue(pack, frame) * positionScale;
    interest[2] = x1_FCV_getPackValue(pack, frame) * positionScale;
    zgs_vec_store(&direction, zgs_vec_sub_xyz(zgs_vec_load(translation), zgs_vec_load(interest)));
    yaw = x1_xglAtan2(direction.x, direction.z);
    radiansPerDegree = 3.1415927f;
    rotation->y = yaw;
    rotation->x = -x1_xglAtan2(direction.y, direction.x * x1_xglSin(yaw) + direction.z * x1_xglCos(rotation->y));
    rotation->z = x1_FCV_getPackValue(pack, frame) / 180.0f * radiansPerDegree;
    TCAMERA_FOV(camera) = x1_FCV_getPackValue(pack, frame) / 180.0f * radiansPerDegree;
}

CameraVectorStorage x1_TCAMERA_mpackGetInterest(volatile MpackInterest *interest) {
    CameraVectorStorage value = mpack_interest.storage;
    interest->storage = value;
    return value;
}

/*
 * Same as TCAMERA_transMPack, read through the FCV2 pack reader. The look-at
 * point it reads is also stored in mpack_interest.
 */
void x1_TCAMERA_transMPack2(TCamera *camera, void *source, float frame) {
    Vector4 *translation = TCAMERA_TRANSLATION(camera);
    Vector4 *rotation = TCAMERA_ROTATION(camera);
    MpackInterest interest;
    Vector4 direction;
    TCameraPackCursor cursor;
    FCV2Pack *pack = &cursor.second;

    x1_FCV2_resetPack(pack, source);
    translation->x = x1_FCV2_getPackValue(pack, frame);
    translation->y = x1_FCV2_getPackValue(pack, frame);
    translation->z = x1_FCV2_getPackValue(pack, frame);
    interest.vector.x = x1_FCV2_getPackValue(pack, frame);
    interest.vector.y = x1_FCV2_getPackValue(pack, frame);
    interest.vector.z = x1_FCV2_getPackValue(pack, frame);
    interest.vector.w = 1.0f;
    QuadwordCopy(&mpack_interest.storage, &interest.storage);
    direction = zgs_vec_sub_xyz(*translation, interest.vector);
    rotation->y = x1_xglAtan2(direction.x, direction.z);
    rotation->x = -x1_xglAtan2(direction.y, direction.x * x1_xglSin(rotation->y) + direction.z * x1_xglCos(rotation->y));
    rotation->z = x1_FCV2_getPackValue(pack, frame);
    TCAMERA_FOV(camera) = x1_FCV2_getPackValue(pack, frame);
}

void x1_TCAMERA_viewMPack(TCamera *camera, void *source, float frame) {}

/*
 * The values that a script writes directly to a camera are shown along the logic frame when it
 * moves them on every logic frame (x1_FieldStepScript). A step longer than these limits is a cut:
 * a distance in world units, an angle in radians. A camera that another owner drives is left to
 * it. While the game's own camera code drives the camera a script can still write it on every
 * logic frame (the long elevators carry the camera that way): the value is then shown along the
 * logic frame only if the game's camera code did not write it after the script.
 */
#define CAMERA_MOVE_DISTANCE 2.0f
#define CAMERA_MOVE_TURN 0.5f
#define CAMERA_MOVE_FOV 0.35f

static int cameraWritten(const TCamera *camera) {
    const StudioCamera *studioCamera = (const StudioCamera *)camera;

    return studioCamera->state != STUDIO_CAMERA_STATE_EXTERNAL;
}

static void cameraWrote(const TCamera *camera, const float *value) {
    const StudioCamera *studioCamera = (const StudioCamera *)camera;

    if (studioCamera->state == STUDIO_CAMERA_STATE_GAME) {
        x1_FieldStepScriptWrote(value);
    }
}

static void cameraWillWrite(TCamera *camera, float *value, int count, int angles, float limit) {
    if (cameraWritten(camera)) {
        x1_FieldStepScript(value, count, angles, limit);
    }
}

void x1_TCAMERA_setTranslate(TCamera *camera, float x, float y, float z) {
    Vector4 *translation = TCAMERA_TRANSLATION(camera);

    cameraWillWrite(camera, &translation->x, 3, 0, CAMERA_MOVE_DISTANCE);
    translation->x = x;
    translation->y = y;
    translation->z = z;
    cameraWrote(camera, &translation->x);
}

void x1_TCAMERA_setFov(TCamera *camera, float degrees) {
    cameraWillWrite(camera, &TCAMERA_FOV(camera), 1, 0, CAMERA_MOVE_FOV);
    TCAMERA_FOV(camera) = degrees / 180.0f * 3.1415927f;
    cameraWrote(camera, &TCAMERA_FOV(camera));
}

void x1_TCAMERA_setRoll(TCamera *camera, float degrees) {
    cameraWillWrite(camera, &TCAMERA_ROTATION(camera)->x, 3, 1, CAMERA_MOVE_TURN);
    TCAMERA_ROTATION(camera)->z = degrees / 180.0f * 3.1415927f;
    cameraWrote(camera, &TCAMERA_ROTATION(camera)->x);
}

void x1_TCAMERA_setRotate(TCamera *camera, float pitchDegrees, float yawDegrees, float rollDegrees) {
    Vector4 *rotation = TCAMERA_ROTATION(camera);

    cameraWillWrite(camera, &rotation->x, 3, 1, CAMERA_MOVE_TURN);
    rotation->x = pitchDegrees / 180.0f * 3.1415927f;
    rotation->y = yawDegrees / 180.0f * 3.1415927f;
    rotation->z = rollDegrees / 180.0f * 3.1415927f;
    cameraWrote(camera, &rotation->x);
}

/* Turns the camera to look at (x, y, z): sets yaw and pitch from the translation to that point. */
void x1_TCAMERA_setView(TCamera *camera, float x, float y, float z) {
    float home[4];
    Vector4 dir;
    Vector4 *rotation;
    Vector4 *translation;
    float yaw;
    float sine;
    float cosine;
    float denom;

    translation = TCAMERA_TRANSLATION(camera);
    rotation = TCAMERA_ROTATION(camera);
    cameraWillWrite(camera, &rotation->x, 3, 1, CAMERA_MOVE_TURN);
    home[0] = x;
    home[1] = y;
    home[2] = z;
    zgs_vec_store(&dir, zgs_vec_sub_xyz(zgs_vec_load(translation), zgs_vec_load(home)));
    yaw = x1_xglAtan2(dir.x, dir.z);
    rotation->y = yaw;
    sine = x1_xglSin(yaw);
    cosine = x1_xglCos(rotation->y);
    denom = dir.x * sine + dir.z * cosine;
    rotation->x = -x1_xglAtan2(dir.y, denom);
    cameraWrote(camera, &rotation->x);
}

void x1_TCAMERA_transSPL(TCamera *camera, void *spline, float frame) {
    x1_SPL_getValueXYZ(&TCAMERA_TRANSLATION(camera)->x, spline, frame);
}

void x1_TCAMERA_rotateSPL(TCamera *camera, void *spline, float frame) {
    Vector4 *rotation = TCAMERA_ROTATION(camera);
    float angles[3];

    x1_SPL_getValueXYZ(angles, spline, frame);
    rotation->x = (angles[0] / 180.0f) * 3.1415927f;
    rotation->y = (angles[1] / 180.0f) * 3.1415927f;
    rotation->z = (angles[2] / 180.0f) * 3.1415927f;
}

/* Turns the camera to look at the spline point at frame, with yaw and pitch as in TCAMERA_setView. */
void x1_TCAMERA_viewSPL(TCamera *camera, void *spline, float frame) {
    Vector4 *translation = TCAMERA_TRANSLATION(camera);
    Vector4 *rotation = TCAMERA_ROTATION(camera);
    float point[4];
    Vector4 direction;
    float yaw;
    float sine;
    float cosine;
    float pitchDenominator;

    x1_SPL_getValueXYZ(point, spline, frame);
    zgs_vec_store(&direction, zgs_vec_sub_xyz(zgs_vec_load(translation), zgs_vec_load(point)));
    yaw = x1_xglAtan2(direction.x, direction.z);
    rotation->y = yaw;
    sine = x1_xglSin(yaw);
    cosine = x1_xglCos(rotation->y);
    pitchDenominator = direction.x * sine + direction.z * cosine;
    rotation->x = -x1_xglAtan2(direction.y, pitchDenominator);
}

/* Sets the translation to a reference point plus offset; mode 1 uses entry 0 of the reference, other modes entry 1. */
void x1_TCAMERA_transCNS(TCamera *camera, Vector4 **reference_position, Vector4 *offset, int mode) {
    Vector4 *translation = TCAMERA_TRANSLATION(camera);
    float point[4];

    if (mode == 0) {
        point[0] = (*reference_position)[1].x;
        point[1] = (*reference_position)[1].y;
        point[2] = (*reference_position)[1].z;
    } else if (mode == 1) {
        point[0] = (*reference_position)[0].x;
        point[1] = (*reference_position)[0].y;
        point[2] = (*reference_position)[0].z;
    } else {
        point[0] = (*reference_position)[1].x;
        point[1] = (*reference_position)[1].y;
        point[2] = (*reference_position)[1].z;
    }
    zgs_vec_store(translation, zgs_vec_add_xyz(zgs_vec_load(point), zgs_vec_load(offset)));
}

/* Turns the camera to look at a reference point plus offset, with the same mode choice as TCAMERA_transCNS. */
void x1_TCAMERA_viewCNS(TCamera *camera, Vector4 **reference_position, Vector4 *offset, int mode) {
    Vector4 *rotation = TCAMERA_ROTATION(camera);
    float point[4];
    Vector4 direction;
    float yaw;
    float sine;
    float cosine;
    float pitchDenominator;

    if (mode == 0) {
        point[0] = (*reference_position)[1].x;
        point[1] = (*reference_position)[1].y;
        point[2] = (*reference_position)[1].z;
    } else if (mode == 1) {
        point[0] = (*reference_position)[0].x;
        point[1] = (*reference_position)[0].y;
        point[2] = (*reference_position)[0].z;
    } else {
        point[0] = (*reference_position)[1].x;
        point[1] = (*reference_position)[1].y;
        point[2] = (*reference_position)[1].z;
    }
    zgs_vec_store(point, zgs_vec_add_xyz(zgs_vec_load(point), zgs_vec_load(offset)));
    zgs_vec_store(&direction, zgs_vec_sub_xyz(zgs_vec_load(TCAMERA_TRANSLATION(camera)), zgs_vec_load(point)));
    yaw = x1_xglAtan2(direction.x, direction.z);
    rotation->y = yaw;
    sine = x1_xglSin(yaw);
    cosine = x1_xglCos(rotation->y);
    pitchDenominator = direction.x * sine + direction.z * cosine;
    rotation->x = -x1_xglAtan2(direction.y, pitchDenominator);
}

void x1_TCAMERA_rollSPL(TCamera *camera, void *spline, float frame) {
    Vector4 *rotation = TCAMERA_ROTATION(camera);

    rotation->z = x1_SPL_getValue(spline, 0, frame) / 180.0f * 3.1415927f;
}

void x1_TCAMERA_fovSPL(TCamera *camera, void *spline, float frame) {
    TCAMERA_FOV(camera) = x1_SPL_getValue(spline, 0, frame) / 180.0f * 3.1415927f;
}

/*
 * Sampling between logic frames. On the tick of a logic frame a channel samples its curve at its
 * frame counter, and the picture at the end of that logic frame shows that sample. Inside the
 * logic frame the parameter therefore moves from the one sampled on the tick before (from) to the
 * counter (to), in proportion to the part of the logic frame that has passed. A channel that
 * starts over, changes mode or was not sampled on the tick before jumps to its counter as in the
 * original. A frame of the original rate samples at the counter itself.
 */
typedef struct TCameraChannelSpan {
    float from;
    float to;
    int mode;
    unsigned int update; /* the tick that sampled the channel last */
} TCameraChannelSpan;

static TCameraChannelSpan channelSpan[STUDIO_CAMERA_COUNT][4];

/* Ticks of TCAMERA_update, and the logic frame of the last one. */
static unsigned int channelUpdate;
static uint64_t channelLogicFrame = (uint64_t)-1;

/* The parameter at which a channel samples on this piece. On the tick it also records the span. */
static float TCameraChannelFrame(int cameraIndex, int channel, int mode, int tick, float frame) {
    TCameraChannelSpan *span = &channelSpan[cameraIndex][channel];
    /* The part of the logic frame that has passed at the end of the piece. */
    const float phase = x1_StepPhase + x1_Step.dt;

    if (tick) {
        float to = frame;
        float from = span->to;

        if (span->mode != mode || span->update + 1u != channelUpdate || !(from <= to && to - from <= 1.0f)) {
            from = to;
        }
        span->from = from;
        span->to = to;
        span->mode = mode;
        span->update = channelUpdate;
    }
    if (phase >= 1.0f) {
        return span->to;
    }
    return span->from + (span->to - span->from) * phase;
}

/*
 * Applies one camera's translate, view, roll and field-of-view channels. On the tick of a logic
 * frame the frame counters advance as in the original, on the other pieces they stay.
 */
static void TCameraChannels(int cameraIndex, TCamera *camera, int tick) {
    CameraWork *work = &x1_tcamera[cameraIndex];
    int mode;
    float frame;

    /* Translation channel first, then the view channel. */
    mode = work->mode[CAMERA_CHANNEL_TRANSLATE];
    switch (mode) {
    case CAMERA_MODE_MOTION_PACK2:
        frame = TCameraChannelFrame(cameraIndex, CAMERA_CHANNEL_TRANSLATE, mode, tick, work->translate.packed.frame);
        x1_TCAMERA_transMPack2(camera, work->translate.packed.source, frame);
        if (tick) {
            work->frame[CAMERA_CHANNEL_TRANSLATE]++;
        }
        break;
    case CAMERA_MODE_MOTION_PACK:
        frame = TCameraChannelFrame(cameraIndex, CAMERA_CHANNEL_TRANSLATE, mode, tick,
                                    (float)work->frame[CAMERA_CHANNEL_TRANSLATE]);
        x1_TCAMERA_transMPack(camera, work->translate.packed.source, frame);
        if (tick) {
            work->frame[CAMERA_CHANNEL_TRANSLATE]++;
        }
        break;
    case CAMERA_MODE_SPLINE:
        frame = TCameraChannelFrame(cameraIndex, CAMERA_CHANNEL_TRANSLATE, mode, tick,
                                    (float)work->frame[CAMERA_CHANNEL_TRANSLATE]);
        x1_TCAMERA_transSPL(camera, &work->translate.spline, frame);
        if (!tick) {
            break;
        }
        if (work->translate.spline.first_key >= 0) {
            work->frame[CAMERA_CHANNEL_TRANSLATE]++;
            if (work->translate.spline.last_key < work->frame[CAMERA_CHANNEL_TRANSLATE]) {
                work->frame[CAMERA_CHANNEL_TRANSLATE] = work->translate.spline.last_key;
            }
        } else {
            work->frame[CAMERA_CHANNEL_TRANSLATE]++;
        }
        break;
    case CAMERA_MODE_CONSTANT:
        x1_TCAMERA_transCNS(camera, &work->translate.constant.reference_position, &work->translate.constant.offset,
                            work->translate.constant.reference_mode);
        break;
    }

    mode = work->mode[CAMERA_CHANNEL_VIEW];
    switch (mode) {
    case CAMERA_MODE_MOTION_PACK:
        frame =
            TCameraChannelFrame(cameraIndex, CAMERA_CHANNEL_VIEW, mode, tick, (float)work->frame[CAMERA_CHANNEL_VIEW]);
        x1_TCAMERA_viewMPack(camera, work->view.packed.source, frame);
        if (tick) {
            work->frame[CAMERA_CHANNEL_VIEW]++;
        }
        break;
    case CAMERA_MODE_SPLINE:
    case CAMERA_MODE_ROTATE_SPLINE:
        frame =
            TCameraChannelFrame(cameraIndex, CAMERA_CHANNEL_VIEW, mode, tick, (float)work->frame[CAMERA_CHANNEL_VIEW]);
        if (mode == CAMERA_MODE_SPLINE) {
            x1_TCAMERA_viewSPL(camera, &work->view.spline, frame);
        } else {
            x1_TCAMERA_rotateSPL(camera, &work->view.spline, frame);
        }
        if (!tick) {
            break;
        }
        if (work->view.spline.first_key >= 0) {
            work->frame[CAMERA_CHANNEL_VIEW]++;
            if (work->view.spline.last_key < work->frame[CAMERA_CHANNEL_VIEW]) {
                work->frame[CAMERA_CHANNEL_VIEW] = work->view.spline.last_key;
            }
        } else {
            work->frame[CAMERA_CHANNEL_VIEW]++;
        }
        break;
    case CAMERA_MODE_CONSTANT:
        x1_TCAMERA_viewCNS(camera, &work->view.constant.reference_position, &work->view.constant.offset,
                           work->view.constant.reference_mode);
        break;
    }

    if (work->mode[CAMERA_CHANNEL_ROLL] == CAMERA_MODE_SPLINE) {
        frame = TCameraChannelFrame(cameraIndex, CAMERA_CHANNEL_ROLL, CAMERA_MODE_SPLINE, tick,
                                    (float)work->frame[CAMERA_CHANNEL_ROLL]);
        x1_TCAMERA_rollSPL(camera, &work->roll.spline, frame);
        if (tick) {
            work->frame[CAMERA_CHANNEL_ROLL]++;
        }
    }
    if (work->mode[CAMERA_CHANNEL_FOV] == CAMERA_MODE_SPLINE) {
        frame = TCameraChannelFrame(cameraIndex, CAMERA_CHANNEL_FOV, CAMERA_MODE_SPLINE, tick,
                                    (float)work->frame[CAMERA_CHANNEL_FOV]);
        x1_TCAMERA_fovSPL(camera, &work->fov.spline, frame);
        if (tick) {
            work->frame[CAMERA_CHANNEL_FOV]++;
        }
    }
}

/*
 * The fog of a camera definition is applied to the models on every piece and read by nothing
 * else, so the picture can show it along the logic frame without touching the definition. A
 * fog that a script writes on two logic frames in a row, switched on before and after (a zero
 * distance is off), by a step that is a fraction of its values, is shown from the values the
 * previous logic frame applied to the values of this one. Anything else shows at once.
 */
#define FOG_VALUES 8 /* the four parameters, then the four colour components */
#define FOG_SLIDE_RATIO 0.25f
#define FOG_SLIDE_COLOR 64.0f

typedef struct {
    int written;
    uint64_t written_frame;
    int written_before; /* the logic frame before the last write was written on too */
    int applied;        /* last holds what a logic frame applied */
    uint64_t applied_frame;
    int decided;
    uint64_t decided_frame;
    int slide;
    float last[FOG_VALUES];
    float before[FOG_VALUES];
} FogWork;

static FogWork fogWork[CF_CAMERA_COUNT];

/* A script wrote the fog of one camera definition, or of all of them with a negative index. */
void x1_TCAMERA_fogWritten(int index) {
    int first = index < 0 ? 0 : index;
    int last = index < 0 ? CF_CAMERA_COUNT : index + 1;
    uint64_t frame = x1_xglStepLogicFrame();
    int i;

    if (last > CF_CAMERA_COUNT) {
        last = CF_CAMERA_COUNT;
    }
    for (i = first; i < last; i++) {
        FogWork *work = &fogWork[i];

        if (work->written && work->written_frame == frame) {
            continue;
        }
        work->written_before = work->written && work->written_frame + 1 == frame;
        work->written = 1;
        work->written_frame = frame;
    }
}

static void fogRead(float values[FOG_VALUES], const CfCameraDefinition *definition) {
    int i;

    for (i = 0; i < 4; i++) {
        values[i] = definition->fog_parameters[i];
    }
    values[4] = definition->fog_color.x;
    values[5] = definition->fog_color.y;
    values[6] = definition->fog_color.z;
    values[7] = definition->fog_color.w;
}

/* Decides on the piece that starts a logic frame whether the fog slides along it. */
static void fogDecide(FogWork *work, const float now[FOG_VALUES], uint64_t frame) {
    int on = now[0] != 0.0f && now[1] != 0.0f;
    int i;

    work->decided = 1;
    work->decided_frame = frame;
    work->slide = 0;
    if (on && work->applied && work->applied_frame + 1 == frame && work->written && work->written_frame == frame &&
        work->written_before && work->last[0] != 0.0f && work->last[1] != 0.0f) {
        work->slide = 1;
        for (i = 0; i < FOG_VALUES; i++) {
            float step = now[i] - work->last[i];
            float size = now[i] < 0.0f ? -now[i] : now[i];
            float old = work->last[i] < 0.0f ? -work->last[i] : work->last[i];

            if (step < 0.0f) {
                step = -step;
            }
            if (old > size) {
                size = old;
            }
            if (i < 4 ? step > size * FOG_SLIDE_RATIO : step > FOG_SLIDE_COLOR) {
                work->slide = 0;
            }
        }
    }
    for (i = 0; i < FOG_VALUES; i++) {
        work->before[i] = work->last[i];
        work->last[i] = now[i];
    }
    work->applied = 1;
    work->applied_frame = frame;
}

/* Sets the fog of the active camera from its definition, at the part of the logic frame that the
 * piece reaches. */
static void TCameraFog(const StudioCamera *studioCamera, int tick) {
    if (studioCamera->active != 0) {
        int index = x1_GameLoopState.active_camera;
        CfCameraDefinition *definition = &x1_CfCameraDefine[index];
        float *fog = definition->fog_parameters;

        if (fog[0] != 0.0f && fog[1] != 0.0f) {
            float reached = x1_StepPhase + x1_Step.dt;
            FogWork *work = index >= 0 && index < CF_CAMERA_COUNT ? &fogWork[index] : 0;

            if (work != 0 && tick) {
                float now[FOG_VALUES];

                fogRead(now, definition);
                fogDecide(work, now, x1_xglStepLogicFrame());
            }
            if (work != 0 && work->slide && work->decided_frame == x1_xglStepLogicFrame() && reached < 1.0f) {
                float shown[FOG_VALUES];
                float now[FOG_VALUES];
                Vector4 color;
                int i;

                fogRead(now, definition);
                for (i = 0; i < FOG_VALUES; i++) {
                    shown[i] = work->before[i] + (now[i] - work->before[i]) * reached;
                }
                color.x = shown[4];
                color.y = shown[5];
                color.z = shown[6];
                color.w = shown[7];
                x1_nmlModelSetGlobalFogDist(shown[0], shown[1], shown[2], shown[3]);
                x1_nmlModelSetGlobalFogCol(&color);
                return;
            }
            x1_nmlModelSetGlobalFogDist(fog[0], fog[1], fog[2], fog[3]);
            x1_nmlModelSetGlobalFogCol(&definition->fog_color);
        }
    }
}

/*
 * Per-frame camera update, on the piece that starts a logic frame: applies each camera's
 * translate, view, roll and field-of-view channels, advancing their frame counters, and sets the
 * fog of the active camera. L1 with SELECT toggles the debug readout.
 */
void x1_TCAMERA_update(void) {
    int cameraIndex;
    float radiansPerHalfTurn;

    if ((x1_PadData[0].half_2a & PAD_L1) != 0 && (x1_PadData[0].half_28 & PAD_SELECT) != 0) {
        camDisp = (camDisp + 1) & 1;
    }

    channelUpdate++;
    channelLogicFrame = x1_xglStepLogicFrame();
    radiansPerHalfTurn = 3.1415927f;
    for (cameraIndex = 0; cameraIndex < STUDIO_CAMERA_COUNT; cameraIndex++) {
        StudioCamera *studioCamera = x1_xglStudioGetCamera2(cameraIndex);
        Vector4 *position = &studioCamera->position.vector;
        Vector4 *rotation = &studioCamera->rotation.vector;

        if (camDisp != 0 && studioCamera->active != 0) {
            x1_xglFontDebugPrintf(0, 0x10, x1_translationVectorFormat, (double)position->x, (double)position->y,
                               (double)position->z);
            x1_xglFontDebugPrintf(0, 0x18, x1_rotationVectorFormat, (double)(rotation->x / radiansPerHalfTurn * 180.0f),
                               (double)(rotation->y / radiansPerHalfTurn * 180.0f),
                               (double)(rotation->z / radiansPerHalfTurn * 180.0f));
            x1_xglFontDebugPrintf(0, 0x20, x1_fovFormat, (double)(TCAMERA_FOV(studioCamera) / radiansPerHalfTurn * 180.0f));
        }

        if (studioCamera->state != STUDIO_CAMERA_STATE_EXTERNAL) {
            TCameraChannels(cameraIndex, (TCamera *)studioCamera, 1);
        }
        TCameraFog(studioCamera, 1);
    }
}

/* The same channels on a piece without a tick: sampled further into the logic frame, the frame
 * counters unchanged. */
void x1_TCAMERA_piece(void) {
    int cameraIndex;

    /* The spans are of the tick of this logic frame, or there is nothing to move along. */
    if (channelLogicFrame != x1_xglStepLogicFrame()) {
        return;
    }
    for (cameraIndex = 0; cameraIndex < STUDIO_CAMERA_COUNT; cameraIndex++) {
        StudioCamera *studioCamera = x1_xglStudioGetCamera2(cameraIndex);

        if (studioCamera->state != STUDIO_CAMERA_STATE_EXTERNAL) {
            TCameraChannels(cameraIndex, (TCamera *)studioCamera, 0);
        }
        TCameraFog(studioCamera, 0);
    }
}

/* Sets every camera's mode channels to CAMERA_MODE_IDLE. */
void x1_TCAMERA_init(void) {
    CameraWork *cameras = x1_tcamera;
    int cameraIndex;
    int modeIndex;

    for (cameraIndex = 0; cameraIndex < STUDIO_CAMERA_COUNT; cameraIndex++) {
        int *modes = cameras[cameraIndex].mode;
        for (modeIndex = 3; modeIndex >= 0; modeIndex--) {
            modes[modeIndex] = CAMERA_MODE_IDLE;
        }
    }
}

void x1_TCAMERA_setFCurve(void) {}
