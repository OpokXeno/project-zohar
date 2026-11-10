/*
 * OV01 original TU 22: 0x00a337a0..0x00a33f08 (11 functions)
 */
#include "common.h"
#include "m_ef.h"
#include "main/act_1.h"
#include "main/act_2.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "x1_vecmath.h"

const char x1_efMEfCheckWorkSizeTheSizeOfHasOverflowedText[64] =
    "MEfCheckWorkSize: The size of %s has overflowed [%d > %d]";

const char x1_efMEfGetActorMatrixActorIsNULLText[40] = "MEfGetActorMatrix: actor is NULL";
const char x1_efMEfGetActorMatrixInvalidPointText[40] = "MEfGetActorMatrix: Invalid point (%d)";
const char x1_efMEfGetActorMatrixPointIsOutOfRangeText[48] = "MEfGetActorMatrix: point is out of range (%d)";

const MEfCornerAngles x1_mefVertex2CornerTable = {{0.0f, 1.5707964f, 4.712389f, 3.1415927f}};

/*
 * Rejects and logs an effect work request whose size exceeds the fixed
 * 0x400-byte work buffer; accepts everything at or below it.
 */
int x1_MEfCheckWorkSize(const char *name, int size) {
    if (size > MEF_WORK_BUFFER_SIZE) {
        x1_MOutputDebugStringWarn(x1_efMEfCheckWorkSizeTheSizeOfHasOverflowedText, name, size, MEF_WORK_BUFFER_SIZE);
        return 0;
    }
    return 1;
}

/*
 * MEfCalcAngle: the pitch/yaw pair that turns "from" towards "to".
 * destination->z and destination->w are those of the constant vector (0,0,0,1).
 * The horizontal distance is the square root of the XZ lengths; the height
 * difference is from - to.
 */
Vector4 *x1_MEfCalcAngle(Vector4 *destination, const Vector4 *from, const Vector4 *to) {
    Vector4 direction;
    float distanceXZ = 0.0f;

    x1_vu0_lqc2(1, from);
    x1_vu0_lqc2(2, to);
    x1_vu0_vsub(X1_VU0_X | X1_VU0_Z, 3, 2, 1);
    x1_vu0_vmul(X1_VU0_X | X1_VU0_Z, 4, 3, 3);
    x1_vu0_vadd_bc(X1_VU0_X, 4, 4, 4, X1_LANE_Z);
    x1_vu0_vsqrt(4, X1_LANE_X);
    x1_vu0_vsub(X1_VU0_Y, 3, 1, 2);
    x1_vu0_sqc2(3, &direction);
    x1_vu0_sqc2(0, destination);
    x1_vu0_vaddq(X1_VU0_X, 1, 0);
    distanceXZ = x1_bits_float(x1_vu0_qmfc2_word(1));
    destination->x = x1_srsAtan2(direction.y, distanceXZ);
    destination->y = x1_srsAtan2(direction.x, direction.z);
    return destination;
}

/*
 * MEfCalcAngleMatrix: recovers the yaw/pitch pair of matrix from the direction
 * its local -Z axis (0,0,-1,1) is rotated to. out->z and out->w are those of the
 * constant vector (0,0,0,1) and are never overwritten;
 * out->x is pitch, out->y is yaw. MMathCalcAngleMatrix in src/main/m_math.c
 * reads the direction from the matrix's third row instead, so it uses
 * MMathCalcLengthXZ without the negation.
 */
Vector4 *x1_MEfCalcAngleMatrix(Vector4 *out, Matrix4 *matrix) {
    Vector4 direction;

    x1_vu0_vmove(X1_VU0_XYZW, 1, 0);
    x1_vu0_vsub_bc(X1_VU0_Z, 1, 0, 0, X1_LANE_W);
    x1_vu0_sqc2(1, &direction);
    x1_MMathApplyMatrix(&direction, matrix, &direction);
    x1_vu0_sqc2(0, out);
    out->x = x1_srsAtan2(direction.y, -x1_MMathCalcLengthXZ(&direction));
    out->y = x1_srsAtan2(direction.x, direction.z);
    return out;
}

/*
 * MEfGetActorMatrix: the world matrix of one point of an actor. coordinate
 * -1 is the actor's own yaw and position, -2 the same raised to a fixed
 * height of 1.5, and 0..0x27 an accessory joint whose matrix is copied out of
 * the actor's matrix block. Anything else, or no actor, leaves the identity.
 */
Matrix4 *x1_MEfGetActorMatrix(Matrix4 *destination, Actor *x1_actor, u32 coordinate) {
    int joint;

    /* The identity, built by rotating the constant (0,0,0,1) one lane per row. */
    x1_vu0_vmr32(X1_VU0_XYZW, 1, 0);
    x1_vu0_vmr32(X1_VU0_XYZW, 2, 1);
    x1_vu0_vmr32(X1_VU0_XYZW, 3, 2);
    x1_vu0_sqc2(0, (*destination)[3]);
    x1_vu0_sqc2(1, (*destination)[2]);
    x1_vu0_sqc2(2, (*destination)[1]);
    x1_vu0_sqc2(3, (*destination)[0]);

    if (x1_actor == 0) {
        x1_MOutputDebugStringWarn(x1_efMEfGetActorMatrixActorIsNULLText);
    } else if (coordinate == MEF_POINT_ACTOR) {
        x1_MMathRotateMatrixY(destination, destination, x1_actor->rotation.y);
        x1_vu0_lqc2(1, &x1_actor->position);
        x1_vu0_vmove(X1_VU0_W, 1, 0);
        x1_vu0_sqc2(1, (*destination)[3]);
    } else if (coordinate == MEF_POINT_ACTOR_RAISED) {
        x1_MMathRotateMatrixY(destination, destination, x1_actor->rotation.y);
        x1_vu0_lqc2(1, &x1_actor->position);
        x1_vu0_vmove(X1_VU0_W, 1, 0);
        x1_vu0_sqc2(1, (*destination)[3]);
        (*destination)[3][1] = 1.5f;
    } else if (coordinate < MEF_POINT_ACCESSORY_COUNT) {
        joint = x1_ACT_jointGetAccessories((Actor *)x1_actor, coordinate);
        if (joint < 0) {
            x1_MOutputDebugStringWarn(x1_efMEfGetActorMatrixInvalidPointText, coordinate);
        } else {
            const Matrix4 *jointMatrix = (const Matrix4 *)x1_actor->jointMatrices + joint;

            QuadwordCopyMatrix(destination, jointMatrix);
        }
    } else {
        x1_MOutputDebugStringWarn(x1_efMEfGetActorMatrixPointIsOutOfRangeText, coordinate);
    }
    return destination;
}

/*
 * MEfGetActorCoord: the translation row of MEfGetActorMatrix, with w = 1.
 */
Vector4 *x1_MEfGetActorCoord(Vector4 *destination, Actor *x1_actor, u32 coordinate) {
    Matrix4 matrix;

    x1_MEfGetActorMatrix(&matrix, x1_actor, coordinate);
    x1_vu0_lqc2(1, matrix[3]);
    x1_vu0_vmove(X1_VU0_W, 1, 0);
    x1_vu0_sqc2(1, destination);
    return destination;
}

/*
 * Binds texture when it is not null, sets the placement matrix, then draws the
 * entry with the model system.
 */
void x1_MEfDrawModel(Matrix4 *place, NmlModel *model, const char *texture) {
    if (texture != 0) {
        x1_nmlModelSetTexture(texture);
    }
    x1_nmlModelSetPlace(place);
    x1_nmlModelEntry(model);
}

/*
 * Builds the four corners of a square of the given half-size around source,
 * on the camera basis vectors in mefCamParams, transforms and perspective-
 * projects each of them, and returns how many the clipper rejected.
 */
int x1_MEfMake4Vertex(Vector4 *dst, const Vector4 *source, float size) {
    const MEfObjCamParams *cam = &x1_mefCamParams;
    int rejected = 0;
    Matrix4 corner;
    Vector4 offset;
    Vector4 *vertex;
    int i;

    /* The four basis rows, all loaded before any is stored. */
    QuadwordCopyMatrixT0(corner, cam->basis);

    /* Put source in the translation row, with that row's w lane 1 rather than
       source's own w. */
    x1_vu0_lqc2(1, source);
    x1_vu0_vmove(X1_VU0_W, 1, 0);
    x1_vu0_sqc2(1, corner[3]);

    vertex = dst;
    for (i = 0; i < 4; i++) {
        /* Clear the offset to the origin with w = 1. */
        x1_vu0_sqc2(0, &offset);

        offset.x = (i & 2) ? -size : size;
        offset.y = (i & 1) ? -size : size;

        x1_MMathApplyMatrix(&offset, &corner, &offset);
        if (x1_MMathRotTransPersClip(vertex, cam->screen, cam->matrix, &offset)) {
            rejected++;
        }
        vertex++;
    }
    return rejected;
}

/*
 * As MEfMake4Vertex, but the corners sit at angleBase plus the per-corner
 * bearings of mefVertex2CornerTable, so the quad need not be axis aligned.
 */
int x1_MEfMake4Vertex2(Vector4 *dst, const Vector4 *source, float size, float angleBase) {
    const MEfObjCamParams *cam = &x1_mefCamParams;
    int rejected = 0;
    MEfCornerAngles angleTable;
    Matrix4 corner;
    Vector4 offset;
    Vector4 *vertex;
    float cosine;
    float sine;
    int i;

    angleTable = x1_mefVertex2CornerTable;

    QuadwordCopyMatrixT0(corner, cam->basis);

    x1_vu0_lqc2(1, source);
    x1_vu0_vmove(X1_VU0_W, 1, 0);
    x1_vu0_sqc2(1, corner[3]);

    /* The corners sit on the diagonal, so the radius that reaches the same
       extent as MEfMake4Vertex's axis-aligned square is size times sqrt(2). */
    size = size * 1.414f;

    vertex = dst;
    for (i = 0; i < 4; i++) {
        float angle = angleBase + angleTable.angle[i];

        x1_vu0_sqc2(0, &offset);

        Vu0Cos(cosine, angle);
        offset.x = size * cosine;

        Vu0Sin(sine, angle);
        offset.y = size * sine;

        x1_MMathApplyMatrix(&offset, &corner, &offset);
        if (x1_MMathRotTransPersClip(vertex, cam->screen, cam->matrix, &offset)) {
            rejected++;
        }
        vertex++;
    }
    return rejected;
}

/*
 * Places a point at a random bearing on the circle of the given radius around
 * center, in the XZ plane, and returns the output pointer.
 */
Vector4 *x1_MEfCalcCircumXZ(Vector4 *out, Vector4 *center, float radius) {
    float angle;
    float cosine;
    float sine;
    Vector4 offset;

    angle = x1_MMathMakeRandom2PI();

    /* Clear offset to the origin with its w lane 1: the constant (0,0,0,1). */
    x1_vu0_sqc2(0, &offset);

    /* The cosine and sine routines of the vector unit's resident program: the processor
       has no scalar cosine or sine instruction. */
    Vu0Cos(cosine, angle);
    offset.x = radius * cosine;

    Vu0Sin(sine, angle);
    offset.z = radius * sine;

    /* Translate the point to center. Only xyz is summed, so the w lane is center's. */
    x1_vu0_lqc2(1, center);
    x1_vu0_lqc2(2, &offset);
    x1_vu0_vadd(X1_VU0_XYZ, 1, 1, 2);
    x1_vu0_sqc2(1, &offset);

    QuadwordCopy(out, &offset);
    return out;
}

/*
 * Scatters a point randomly around source, inside the actor-relative XY plane
 * whose orientation is the bearing from actor to source, and returns the
 * output pointer.
 */
Vector4 *x1_MEfScatterXY(Vector4 *out, const Vector4 *source, const Vector4 *x1_actor, float spread) {
    Vector4 angles;
    Matrix4 matrix;
    float cosine;
    float sine;
    float randomAngle;
    float randomLength;

    x1_MEfCalcAngle(&angles, x1_actor, source);
    x1_MMathRotateMatrixYX(&matrix, 0, &angles);

    /* Put actor at the translation row of the matrix, with that row's w lane 1
       rather than actor's own w. */
    x1_vu0_lqc2(1, x1_actor);
    x1_vu0_vmove(X1_VU0_W, 1, 0);
    x1_vu0_sqc2(1, matrix[3]);

    randomAngle = x1_MMathMakeRandom2PI();
    randomLength = spread * x1_MMathMakeRandom();

    /* Clear angles to the origin with w = 1. */
    x1_vu0_sqc2(0, &angles);

    Vu0Cos(cosine, randomAngle);
    angles.x = randomLength * cosine;

    Vu0Sin(sine, randomAngle);
    angles.y = randomLength * sine;

    x1_MMathApplyMatrix(out, &matrix, &angles);
    return out;
}

/* Returns the world position of a weapon coordinate: the actor matrix applied to the local position, with w = 1. */
Vector4 *x1_MEfCalcWeaponCoord(Vector4 *destination, const MEfWeaponCoord *weapon) {
    Matrix4 actor_matrix;

    x1_MEfGetActorMatrix(&actor_matrix, weapon->x1_actor, weapon->coordinate);
    x1_MMathApplyMatrix(destination, &actor_matrix, &weapon->local_position);
    destination->w = 1.0f;
    return destination;
}
