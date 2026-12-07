#include "main/xgl_thread.h"
#include "common.h"
#include "look.h"
#include "main/look.h"
#include "quadword.h"
#include "engine/zgs_vec.h"

/* actor->look_mode: which point the head and eyes aim at. */
enum LookMode {
    LOOK_MODE_ENEMY_PLACE = 1,
    LOOK_MODE_CAMERA = 2,
    LOOK_MODE_SELF = 3,
    LOOK_MODE_TARGET_HEAD = 4,
    LOOK_MODE_TARGET_EYE = 5
};

/* actor->look_eye_control: 1 plays the idle table, 14 tracks look_eye_angle, 2..12 index s_aEyeControl. */
enum LookEyeMode { EYE_MODE_DEFAULT = 0, EYE_MODE_IDLING = 1, EYE_MODE_FIXED = 13, EYE_MODE_TRACK = 14 };

#define LOOK_ENEMY_COUNT 16

enum LookEyeComponent { EYE_YAW, EYE_PITCH, EYE_DURATION, EYE_STEP };

extern EnemyWorkEntry x1_enepc[LOOK_ENEMY_COUNT];
extern const char x1_eyeTargetShionName[];
extern const char x1_eyeTargetKosmosName[];
extern const char x1_eyeTargetMomoName[];

extern StudioCamera *x1_xglStudioGetActiveCamera(void);

static int look_get_place(Actor *x1_actor, LookAlignedVector4 *place);
void *x1_LOOK_eye_cont(LookJointWork *work, void *channels, Actor *x1_actor, int side);

static inline void look_copy_place(LookAlignedVector4 *place, const Vector4 *source) {
    QuadwordCopy(place, source);
}

/* The look angle rows of an actor: [n][0] and [n][3] are eye n's yaw and pitch
 * (LOOK_eye_cont), [0][1] the sebo angle, [1][1] and [1][2] the head's Y and Z angles. */
static inline float *look_angles(Actor *x1_actor, int row) {
    return &x1_actor->cleared600[row].x;
}

static inline void look_zero_vector(Vector4 *destination) {
    QuadwordZero(destination);
}

static inline void look_copy_matrix(Matrix4 destination, Matrix4 source) {
    QuadwordCopyMatrix(destination, source);
}

/*
 * Returns the arc sine of value: pi/2 minus sqrt(1 - value) times a cubic in value. The
 * console's square root takes the magnitude, so a value just above 1 (a matrix element rounded
 * past it) gives a root near 0 and an angle near pi/2, where IEEE gives NaN.
 */
float x1_xglAsin(float value) {
    float root = zgs_vec_root(1.0f - value);
    float result;
    float cubic = xglAsin_cubic;
    float quadratic = xglAsin_quadratic;
    float linear = xglAsin_linear;
    float pi_over_two_approx = xglAsin_pi_over_two_approx;

    result = value * cubic;
    result += quadratic;
    result *= value;
    result -= linear;
    result *= value;
    result += pi_over_two_approx;
    return xglAsin_pi_over_two - root * result;
}

/* Moves *angle one step of limit toward zero; an angle within limit of zero becomes 0. */
void x1_look_limit(float *angle, float limit) {
    /* A step per logic frame, taken by the part of one since the pose before. */
    limit *= x1_StepSince;
    if (limit <= 0.0f) {
        return;
    }
    if (__builtin_fabsf(*angle) < limit) {
        *angle = 0.0f;
        return;
    }
    if (limit <= *angle) {
        *angle -= limit;
    }
    if (*angle <= -limit) {
        *angle += limit;
    }
}

/* Moves *angle toward target by at most step; it snaps to target when within one step. */
void x1_look_limit_add(float *angle, float target, float step) {
    float delta = *angle - target;

    /* The steps are per logic frame, and the angles turn with every pose: a pose that follows
     * the one before by a part of a logic frame turns by that part. */
    step *= x1_StepSince;
    if (step <= 0.0f) {
        return;
    }

    if (__builtin_fabsf(delta) < step) {
        *angle = target;
        return;
    }
    if (step <= delta) {
        *angle -= step;
    }
    delta = *angle - target;
    if (delta <= -step) {
        *angle += step;
    }
}

/* Stores the look point selected by actor->lookMode in *place. Returns 0 when a point was found, 1 otherwise. */
static int look_get_place(Actor *x1_actor, LookAlignedVector4 *place) {
    Actor *target;
    int result = 1;
    EnemyLookTarget *enemyEntry = 0;
    unsigned short mode = x1_actor->look_mode;

    if (x1_actor->number < LOOK_ENEMY_COUNT)
        enemyEntry = &x1_enepc[x1_actor->number].look_target;

    switch (mode) {
    case LOOK_MODE_ENEMY_PLACE: {
        const float *enemyPlace;

        if (enemyEntry != 0) {
            enemyPlace = enemyEntry->lookat_point;
            if (enemyPlace != 0) {
                result = 0;
                memcpy(&place->v, enemyPlace, sizeof(place->v));
            }
        }
        break;
    }
    case LOOK_MODE_CAMERA:
        look_copy_place(place, &x1_xglStudioGetActiveCamera()->position.vector);
        result = 0;
        break;
    case LOOK_MODE_SELF:
        place->v.x = x1_actor->look_point[0];
        place->v.y = x1_actor->look_point[1];
        place->v.z = x1_actor->look_point[2];
        place->v.w = x1_actor->look_eye_speed;
        result = 0;
        break;
    case LOOK_MODE_TARGET_HEAD: {
        const LookModelRecord *model;

        target = x1_actor->look_target;
        if (target == 0)
            break;
        model = target->modelResource;
        if (model != 0) {
            if (model->detail >= 8)
                look_copy_place(place, &target->look_head_position);
            else
                look_copy_place(place, &target->globalPosition);
        }
        result = 0;
        break;
    }
    case LOOK_MODE_TARGET_EYE: {
        /* The target of this mode is a map unit (Chr.look_unit). */
        struct MapUnitRecord *unit = x1_actor->look_target;

        if (unit == 0)
            break;
        look_copy_place(place, &unit->globalPosition);
        result = 0;
        break;
    }
    }
    return result;
}

void x1_LOOK_target_init(void) {}

void x1_LOOK_target_doit(void) {}

/*
 * Joint continuation: adds a z rotation to the joint element, aimed at the look place
 * or limited when there is no place.
 */
void *x1_LOOK_sebo_cont(JntWork *work, JntStaticChannel *channels, void *argument) {
    Actor *x1_actor = argument;
    Matrix4 matrix;
    Matrix4 rootMatrix;
    LookAlignedVector4 place;
    Vector4 localPlace;

    if (x1_actor != 0) {
        float weight = x1_actor->look_speed;
        LookJointElement *element = &work->elements[work->current_index];

        if (!(__builtin_fabsf(weight) < LOOK_SEBO_MIN_WEIGHT)) {

            do {
                if (weight <= 0.0f)
                    weight = 1.0f;
                {
                    int placeStatus = look_get_place(x1_actor, &place);

                    if (placeStatus == 0) {
                        float *angle;

                        place.v.w = 1.0f;
                        look_copy_matrix(matrix, work->matrix_buffer[work->current_index - 1].elements);
                        look_copy_matrix(rootMatrix, work->root_matrix.elements);
                        matrix[0][3] = 0.0f;
                        matrix[1][3] = 0.0f;
                        matrix[2][3] = 0.0f;
                        rootMatrix[0][3] = 0.0f;
                        rootMatrix[1][3] = 0.0f;
                        rootMatrix[2][3] = 0.0f;
                        x1_xglMatrixMul(matrix, rootMatrix, matrix);
                        x1_xglMatrixInverse(matrix, matrix);
                        {
                            Vector4 targetAngle;

                            look_zero_vector(&targetAngle);
                            x1_xglVectorMulMat(&localPlace, matrix, &place.v);
                            angle = &look_angles(x1_actor, 0)[1];
                            targetAngle.y = x1_xglAtan2(localPlace.x, localPlace.z);
                            x1_look_limit_add(angle, targetAngle.y, weight * LOOK_SEBO_STEP);
                        }
                        element->rotation[2] += *angle * LOOK_SEBO_ROTATION_SCALE;
                    } else {
                        float *angle = &look_angles(x1_actor, 0)[1];

                        x1_look_limit(angle, weight * LOOK_SEBO_LIMIT);
                        element->rotation[2] += *angle * LOOK_SEBO_ROTATION_SCALE;
                    }
                }
            } while (0);
        }
    }
    return channels;
}

/* Joint continuation for the head: aims it at the look place and adds its rotation to the joint element. */
void *x1_LOOK_head_cont(JntWork *work, JntStaticChannel *channels, void *argument) {
    Actor *x1_actor = argument;
    Matrix4 matrix;
    Matrix4 rootMatrix;
    LookAlignedVector4 place;
    Matrix4 currentMatrix;
    Vector4 rotation;
    Vector4 localPlace;
    LookJointElement *element;
    float weight;
    float horizontalDistance;

    if (x1_actor != 0) {
        weight = x1_actor->look_speed;
        x1_actor->drawEnv.flags &= ~0x80U;
        element = &work->elements[work->current_index];
        if (!(__builtin_fabsf(weight) < LOOK_HEAD_MIN_WEIGHT)) {
            if (weight <= 0.0f)
                weight = 1.0f;
            /* Compose the joint's world matrix and store the head position. */
            x1_CUR_MATRIX_Set(work->matrix_buffer[work->current_index - 1].elements);
            x1_CUR_MATRIX_Txyz4s(&element->translation);
            x1_CUR_MATRIX_Rzyx4s((const int *)element->rotation); /* the angles are passed as their float bits, as in jnt.c */
            x1_CUR_MATRIX_Get(currentMatrix);
            x1_MATRIX_convert4(matrix, currentMatrix);
            x1_MATRIX_convert4(rootMatrix, work->root_matrix.elements);
            x1_xglMatrixMul(matrix, rootMatrix, matrix);
            QuadwordCopy(&x1_actor->look_head_position, matrix[3]);
            x1_actor->humanKind = 1;
            x1_actor->look_head_position.y += LOOK_HEAD_POSITION_Y_OFFSET;
            /* Aim at the look place, clamping the head angles to their limits. */
            if (look_get_place(x1_actor, &place) == 0) {
                place.v.w = 1.0f;
                QuadwordZero(&rotation);
                x1_xglMatrixInverse(matrix, matrix);
                x1_xglVectorMulMat(&localPlace, matrix, &place.v);
                rotation.y = x1_xglAtan2(localPlace.z, localPlace.x);
                horizontalDistance = __builtin_sqrtf(localPlace.z * localPlace.z + localPlace.x * localPlace.x);
                rotation.z = x1_xglAtan2(localPlace.y, horizontalDistance);
                if (rotation.z > 0.0f) {
                    if (rotation.z > LOOK_HEAD_Z_MAX_ANGLE)
                        rotation.z = LOOK_HEAD_Z_MAX_ANGLE;
                } else if (rotation.z < LOOK_HEAD_Z_MIN_ANGLE) {
                    rotation.z = LOOK_HEAD_Z_MIN_ANGLE;
                }
                if (rotation.y > 0.0f) {
                    if (rotation.y > LOOK_HEAD_Y_MAX_ANGLE)
                        rotation.y = LOOK_HEAD_Y_MAX_ANGLE;
                } else if (rotation.y < LOOK_HEAD_Y_MIN_ANGLE) {
                    rotation.y = LOOK_HEAD_Y_MIN_ANGLE;
                }
                rotation.y *= LOOK_HEAD_Y_SCALE;
                rotation.z *= LOOK_HEAD_Z_SCALE;
                x1_look_limit_add(&look_angles(x1_actor, 1)[1], rotation.y, weight * LOOK_HEAD_Y_STEP);
                x1_look_limit_add(&look_angles(x1_actor, 1)[2], rotation.z, weight * LOOK_HEAD_Z_STEP);
            } else {
                x1_look_limit(&look_angles(x1_actor, 1)[1], weight * LOOK_HEAD_Y_LIMIT);
                x1_look_limit(&look_angles(x1_actor, 1)[2], weight * LOOK_HEAD_Z_LIMIT);
            }
            /* Convert the look angles into the joint's rotation. */
            x1_xglMatrixUnit(matrix);
            x1_xglMatrixRotX(matrix, matrix, look_angles(x1_actor, 1)[2]);
            x1_xglMatrixRotY(matrix, matrix, look_angles(x1_actor, 1)[1]);
            element->rotation[0] += x1_xglAtan2(matrix[1][2], matrix[2][2]);
            element->rotation[1] -= x1_xglAsin(matrix[0][2]);
            element->rotation[2] += x1_xglAtan2(matrix[0][1], matrix[0][0]);
        }
    }
    return channels;
}

/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
static float s_fEyeOffset = 0.0f;

void *x1_LOOK_eyeL_cont(JntWork *work, JntStaticChannel *channels, void *argument) {
    Actor *x1_actor = argument;
    s_fEyeOffset = LOOK_EYE_L_OFFSET;
    return x1_LOOK_eye_cont(work, channels, x1_actor, 0);
}

void *x1_LOOK_eyeR_cont(JntWork *work, JntStaticChannel *channels, void *argument) {
    Actor *x1_actor = argument;
    s_fEyeOffset = LOOK_EYE_R_OFFSET;
    return x1_LOOK_eye_cont(work, channels, x1_actor, 1);
}

static const float s_aEyeIdling[22][4];

static const float s_aEyeControl[15][4];

static const float s_aEyeDefault[1][4];

/*
 * Joint continuation for one eye (side 0 for LOOK_eyeL_cont, 1 for LOOK_eyeR_cont): applies
 * the eye mode's angles, aims the eye at the look place and adds the per-side offsets.
 */
void *x1_LOOK_eye_cont(LookJointWork *work, void *channels, Actor *x1_actor, int side) {
    Matrix4 jointMatrix;
    Matrix4 rootMatrix;
    LookAlignedVector4 targetPlace;
    Vector4 localPlace;
    Vector4 angles;
    LookJointElement *element;
    LookEyeState *eyes;
    float eyeWeight;
    float yawScale;
    float pitchScale;
    float horizontalDistance;
    float step;
    int controlled;
    unsigned int mode;
    Actor *owner;
    const LookModelRecord *model;

    owner = x1_actor->parent;
    if (owner != 0)
        x1_actor = owner;
    if (x1_actor != 0) {
        eyeWeight = x1_actor->look_eye_speed;
        controlled = 0;
        element = work->elements + work->current_index;
        eyes = x1_actor->look_eyes;
        pitchScale = 1.0f;
        yawScale = pitchScale;
        if (eyeWeight <= 0.0f)
            eyeWeight = 1.0f;
        model = x1_actor->modelResource;
        if (model != 0) {
            const char *name = model->name;
            if (strstr(name, x1_eyeTargetShionName) || strstr(name, x1_eyeTargetKosmosName) ||
                strstr(name, x1_eyeTargetMomoName)) {
                pitchScale *= LOOK_EYE_IDLE_SCALE;
                yawScale *= LOOK_EYE_IDLE_SCALE;
            }
        }
        mode = x1_actor->look_eye_control;
        switch (mode) {
        case EYE_MODE_IDLING:
            x1_look_limit_add(&eyes[side].yaw, s_aEyeIdling[eyes[side].frame][EYE_YAW],
                           s_aEyeIdling[eyes[side].frame][EYE_STEP]);
            x1_look_limit_add(&eyes[side].pitch, s_aEyeIdling[eyes[side].frame][EYE_PITCH],
                           s_aEyeIdling[eyes[side].frame][EYE_STEP]);
            /* The idle table counts logic frames. */
            if (x1_Step.tick) {
                eyes[side].timer++;
            }
            if (eyes[side].timer >= (int)s_aEyeIdling[eyes[side].frame][EYE_DURATION]) {
                eyes[side].timer = 0;
                eyes[side].frame++;
                {
                    const float *next = s_aEyeIdling[eyes[side].frame];

                    if (next[EYE_DURATION] < 0.0f)
                        eyes[side].frame = 0;
                }
            }
            controlled = 1;
            break;
        case EYE_MODE_TRACK:
            yawScale = LOOK_EYE_TRACK_STEP;
            yawScale = eyeWeight * yawScale;
            x1_look_limit_add(&eyes[side].yaw, x1_actor->look_eye_angle[0], yawScale);
            x1_look_limit_add(&eyes[side].pitch, x1_actor->look_eye_angle[1], yawScale);
            controlled = 1;
            break;
        case 7:
        case 8:
        case 9:
            if (side != 0)
                yawScale = -yawScale;
            /* fall through */
        case 2:
        case 3:
        case 4:
        case 5:
        case 6:
        case 10:
        case 11:
        case 12:
            x1_look_limit_add(&eyes[side].yaw, s_aEyeControl[mode][EYE_YAW] * yawScale, s_aEyeControl[mode][EYE_STEP]);
            x1_look_limit_add(&eyes[side].pitch, s_aEyeControl[x1_actor->look_eye_control][EYE_PITCH] * pitchScale,
                           s_aEyeControl[x1_actor->look_eye_control][EYE_STEP]);
            controlled = 1;
            break;
        case EYE_MODE_FIXED: controlled = 1; break;
        case EYE_MODE_DEFAULT: break;
        }
        /* Modes that set no control angles return the eye to its rest pose. */
        if (!controlled) {
            const float *rest = s_aEyeDefault[0];

            x1_look_limit_add(&eyes[side].yaw, rest[EYE_YAW], rest[EYE_STEP]);
            x1_look_limit_add(&eyes[side].pitch, rest[EYE_PITCH], rest[EYE_STEP]);
        }
        /* Aim the eye at the look place; without one, pull the angles toward zero. */
        if (look_get_place(x1_actor, &targetPlace) == 0) {
            targetPlace.v.w = 1.0f;
            look_copy_matrix(jointMatrix, work->matrix_buffer[work->current_index - 1].elements);
            look_copy_matrix(rootMatrix, work->root_matrix.elements);
            jointMatrix[0][3] = 0.0f;
            jointMatrix[1][3] = 0.0f;
            jointMatrix[2][3] = 0.0f;
            rootMatrix[0][3] = 0.0f;
            rootMatrix[1][3] = 0.0f;
            rootMatrix[2][3] = 0.0f;
            x1_xglMatrixMul(jointMatrix, rootMatrix, jointMatrix);
            x1_xglMatrixInverse(jointMatrix, jointMatrix);
            x1_xglVectorMulMat(&localPlace, jointMatrix, &targetPlace.v);
            localPlace.z += s_fEyeOffset;
            angles.y = x1_xglAtan2(localPlace.z, localPlace.x);
            horizontalDistance = __builtin_sqrtf(localPlace.z * localPlace.z + localPlace.x * localPlace.x);
            step = LOOK_EYE_STEP;
            step = eyeWeight * step;
            angles.z = x1_xglAtan2(localPlace.y, horizontalDistance);
            x1_look_limit_add(&look_angles(x1_actor, side)[0], angles.y, step);
            x1_look_limit_add(&look_angles(x1_actor, side)[3], angles.z, step);
            element->rotation[1] -= look_angles(x1_actor, side)[0] * LOOK_EYE_ROTATION_SCALE * LOOK_EYE_YAW_ROTATION_SCALE;
            element->rotation[0] += look_angles(x1_actor, side)[3] * LOOK_EYE_ROTATION_SCALE * LOOK_EYE_ROTATION_SCALE;
        } else {
            step = LOOK_EYE_LIMIT;
            step = eyeWeight * step;
            x1_look_limit(&look_angles(x1_actor, side)[0], step);
            x1_look_limit(&look_angles(x1_actor, side)[3], step);
            element->rotation[1] -= look_angles(x1_actor, side)[0] * LOOK_EYE_ROTATION_SCALE * LOOK_EYE_YAW_ROTATION_SCALE;
            element->rotation[0] += look_angles(x1_actor, side)[3] * LOOK_EYE_ROTATION_SCALE * LOOK_EYE_ROTATION_SCALE;
        }
        /* Add the per-side eye offsets to the joint rotation. */
        element->rotation[1] += eyes[side].yaw;
        element->rotation[0] += eyes[side].pitch;
    }
    return channels;
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
static const float s_aEyeIdling[22][4] = {
    {0.0f, 0.01745329424738884f, 30.0f, 0.0052359881810843945f},
    {0.0f, 0.0f, 45.0f, 0.0052359881810843945f},
    {0.0f, 0.0087266471236944199f, 50.0f, 0.0052359881810843945f},
    {0.0f, 0.0f, 40.0f, 0.0052359881810843945f},
    {0.0087266471236944199f, 0.0f, 20.0f, 0.0052359881810843945f},
    {0.0f, 0.0017453293548896909f, 10.0f, 0.0052359881810843945f},
    {0.0f, 0.0f, 10.0f, 0.0052359881810843945f},
    {0.0017453293548896909f, 0.0017453293548896909f, 25.0f, 0.0052359881810843945f},
    {0.0f, 0.0017453293548896909f, 10.0f, 0.0052359881810843945f},
    {0.0017453293548896909f, 0.0f, 15.0f, 0.0052359881810843945f},
    {0.0f, 0.0034906587097793818f, 20.0f, 0.0052359881810843945f},
    {0.0017453293548896909f, 0.0017453293548896909f, 10.0f, 0.0052359881810843945f},
    {0.0f, 0.0f, 10.0f, 0.0052359881810843945f},
    {0.0f, 0.034906588494777679f, 100.0f, 0.0052359881810843945f},
    {0.0f, 0.0087266471236944199f, 50.0f, 0.0052359881810843945f},
    {0.0f, 0.0f, 40.0f, 0.0052359881810843945f},
    {0.0087266471236944199f, 0.0f, 20.0f, 0.0052359881810843945f},
    {0.0f, 0.0f, 100.0f, 0.0052359881810843945f},
    {0.0f, 0.034906588494777679f, 15.0f, 0.0069813174195587635f},
    {0.0f, 0.0f, 8.0f, 0.0052359881810843945f},
    {0.0f, 0.0f, 150.0f, 0.0052359881810843945f},
    {0.0f, 0.0f, -1.0f, 0.00087266467744484544f}};

static const float s_aEyeControl[15][4] = {{0.0f, 0.0f, 0.0f, 0.010471976362168789f},
                                           {0.0f, 0.0f, 0.0f, 0.010471976362168789f},
                                           {0.0f, 0.0872664675116539f, 0.0f, 0.010471976362168789f},
                                           {0.13962635397911072f, 0.0872664675116539f, 0.0f, 0.010471976362168789f},
                                           {-0.13962635397911072f, 0.0872664675116539f, 0.0f, 0.010471976362168789f},
                                           {0.13962635397911072f, 0.0f, 0.0f, 0.010471976362168789f},
                                           {-0.13962635397911072f, 0.0f, 0.0f, 0.010471976362168789f},
                                           {0.13962635397911072f, 0.0f, 0.0f, 0.010471976362168789f},
                                           {0.13962635397911072f, -0.0872664675116539f, 0.0f, 0.010471976362168789f},
                                           {0.13962635397911072f, 0.0872664675116539f, 0.0f, 0.010471976362168789f},
                                           {0.0f, -0.0872664675116539f, 0.0f, 0.010471976362168789f},
                                           {0.13962635397911072f, -0.0872664675116539f, 0.0f, 0.010471976362168789f},
                                           {-0.13962635397911072f, -0.0872664675116539f, 0.0f, 0.010471976362168789f},
                                           {0.0f, 0.0f, 0.0f, 0.010471976362168789f},
                                           {0.0f, 0.01745329424738884f, 0.0f, 0.010471976362168789f}};

static const float s_aEyeDefault[1][4] = {{0.0f, 0.0f, 0.0f, 0.0034906587097793818f}};

const char x1_eyeTargetShionName[8] = "shion";

const char x1_eyeTargetKosmosName[8] = "kosmos";

const char x1_eyeTargetMomoName[8] = "momo";
