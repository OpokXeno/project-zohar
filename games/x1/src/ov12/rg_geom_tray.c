/*
 * OV12 original TU 56: 0x00a2dd58..0x00a2e698 (8 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_geom.h"
#include "ov12/rg_geom_tray.h"
#include "ov12/rg_heap.h"
#include "ov12/xrg_rand_int.h"
#include "engine/zgs_vec.h"

/* The 16 floats of an RgMatrix applied to a vector, all four lanes (the vector's w lane included). */
static inline Vector4 rgApplyMatrix(const float *matrix, Vector4 vector) {
    return zgs_vec_apply((const float(*)[4])matrix, vector);
}

/* Defined at the end of this file. */
extern const char x1_geomTrayAssertTrayNotNil[];
extern const char x1_geomTraySourcePath[];
extern const char x1_geomTrayAssertCheckNotNil[];
extern const char x1_geomTrayAssertResultNotNil[];

/* Clip-direction bits of _CalcIntersect: which tray bound already produced a
 * contact on that axis. */
#define RG_GEOM_TRAY_HIT_Z_LOW 0x1
#define RG_GEOM_TRAY_HIT_Z_HIGH 0x2
#define RG_GEOM_TRAY_HIT_X_LOW 0x4
#define RG_GEOM_TRAY_HIT_X_HIGH 0x8
#define RG_GEOM_TRAY_HIT_FLOOR 0x10

/* Movement along an axis below this threshold does not cross the bound. */
#define RG_GEOM_TRAY_MOVE_EPSILON 0.001f

/* Default width and height of a new tray. */
#define RG_GEOM_TRAY_DEFAULT_SIZE 100.0f

static void _InitRgGeomTray(RgGeom *geom) {
    RgGeomTray *tray = (RgGeomTray *)geom;

    if (geom == 0) {
        x1_assert_prog(x1_geomTrayAssertTrayNotNil, x1_geomTraySourcePath, 19);
    }
    x1_RgGeomInit(geom);
    x1_RgGeomSetType(geom, RG_GEOM_TYPE_TRAY);
    tray->width = RG_GEOM_TRAY_DEFAULT_SIZE;
    tray->height = RG_GEOM_TRAY_DEFAULT_SIZE;
    x1_XrgUnitMatrix(tray->local);
    x1_XrgUnitMatrix(tray->inverseLocal);
}

void x1_InitRgGeomTray(RgGeom *geom) {
    _InitRgGeomTray(geom);
}

RgGeom *x1_CreateRgGeomTray(void) {
    RgGeomTray *tray;

    tray = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGeomTray), x1_geomTraySourcePath, 37);
    _InitRgGeomTray(&tray->geom);
    return &tray->geom;
}

void x1_RgGeomTraySetSize(void *tray, float width, float height) {
    RgGeomTray *pTray = tray;

    if (pTray == 0) {
        x1_assert_prog(x1_geomTrayAssertTrayNotNil, x1_geomTraySourcePath, 48);
    }
    if (width <= 0.0f) {
        width = 0.0f;
    }
    if (height <= 0.0f) {
        height = 0.0f;
    }
    pTray->width = width;
    pTray->height = height;
}

void x1_RgGeomTraySetLocal(void *tray, RgMatrix source) {
    RgGeomTray *pTray = tray;

    x1_XrgCopyMatrix(pTray->local, source);
    x1_XrgInvMatrix(pTray->inverseLocal, source);
}

void x1_RgGeomTrayGetLocal(void *tray, RgMatrix destination) {
    RgGeomTray *pTray = tray;

    x1_XrgCopyMatrix(destination, pTray->local);
}

/*
 * Clip the old-to-current movement against the tray's two horizontal bounds
 * and its floor.  Each axis contributes at most one contact normal; when a
 * boundary crossing lies outside the movement segment, the endpoint is
 * clamped and the contact point is moved from the ball center to the surface.
 */
static int _CalcIntersect(RgVector clipped_position, RgVector last_contact, RgVector start_position,
                          RgVector end_position, RgVector normals[3], float width, float height, float radius) {
    struct RgGeomTrayMovement {
        float x;
        float y;
        float z;
    } movement;
    RgVector current_position;
    float boundary;
    float left_boundary;
    float right_boundary;
    float time;
    unsigned int hit_axes;
    int hit_count;

    hit_axes = 0;
    hit_count = 0;
    zgs_vec_store(current_position, zgs_vec_load(end_position));
    zgs_vec_store(last_contact, zgs_vec_load(current_position));

    /* Z bounds: the lower bound first, then the upper bound. */
    x1_XrgSubVectorXYZ(&movement.x, current_position, start_position);
    if (movement.z < -RG_GEOM_TRAY_MOVE_EPSILON) {
        boundary = radius - height;
        time = zgs_console_div(boundary - start_position[2], movement.z);
        if (time >= 0.0f && time <= 1.0f) {
            current_position[2] = boundary;
            last_contact[0] = start_position[0] + time * movement.x;
            last_contact[1] = start_position[1] + time * movement.y;
            last_contact[2] = start_position[2] + time * movement.z;
            x1_XrgSetVectorXYZ(normals[hit_count], 0.0f, 0.0f, 1.0f);
            hit_count++;
            hit_axes |= RG_GEOM_TRAY_HIT_Z_LOW;
        }
    }

    if ((hit_axes & RG_GEOM_TRAY_HIT_Z_LOW) == 0 && current_position[2] < radius - height) {
        current_position[2] = radius - height;
        zgs_vec_store(last_contact, zgs_vec_load(current_position));
        last_contact[2] -= radius;
        x1_XrgSetVectorXYZ(normals[hit_count], 0.0f, 0.0f, 1.0f);
        hit_count++;
        hit_axes |= RG_GEOM_TRAY_HIT_Z_LOW;
    }

    x1_XrgSubVectorXYZ(&movement.x, current_position, start_position);
    if (movement.z > RG_GEOM_TRAY_MOVE_EPSILON) {
        boundary = height - radius;
        time = zgs_console_div(boundary - start_position[2], movement.z);
        if (time >= 0.0f && time <= 1.0f) {
            current_position[2] = boundary;
            last_contact[0] = start_position[0] + time * movement.x;
            last_contact[1] = start_position[1] + time * movement.y;
            last_contact[2] = start_position[2] + time * movement.z;
            x1_XrgSetVectorXYZ(normals[hit_count], 0.0f, 0.0f, -1.0f);
            hit_count++;
            hit_axes |= RG_GEOM_TRAY_HIT_Z_HIGH;
        }
    }
    if ((hit_axes & RG_GEOM_TRAY_HIT_Z_HIGH) == 0 && current_position[2] > height - radius) {
        current_position[2] = height - radius;
        zgs_vec_store(last_contact, zgs_vec_load(current_position));
        last_contact[2] += radius;
        x1_XrgSetVectorXYZ(normals[hit_count], 0.0f, 0.0f, -1.0f);
        hit_count++;
        hit_axes |= RG_GEOM_TRAY_HIT_Z_HIGH;
    }

    /* X bounds: the lower bound first, then the upper bound. */
    x1_XrgSubVectorXYZ(&movement.x, current_position, start_position);
    if (movement.x < -RG_GEOM_TRAY_MOVE_EPSILON) {
        left_boundary = radius - width;
        time = zgs_console_div(left_boundary - start_position[0], movement.x);
        if (time >= 0.0f && time <= 1.0f) {
            current_position[0] = left_boundary;
            last_contact[0] = start_position[0] + time * movement.x;
            last_contact[1] = start_position[1] + time * movement.y;
            last_contact[2] = start_position[2] + time * movement.z;
            x1_XrgSetVectorXYZ(normals[hit_count], 1.0f, 0.0f, 0.0f);
            hit_count++;
            hit_axes |= RG_GEOM_TRAY_HIT_X_LOW;
        }
    }
    if ((hit_axes & RG_GEOM_TRAY_HIT_X_LOW) == 0 && current_position[0] < radius - width) {
        current_position[0] = radius - width;
        zgs_vec_store(last_contact, zgs_vec_load(current_position));
        last_contact[0] -= radius;
        x1_XrgSetVectorXYZ(normals[hit_count], 1.0f, 0.0f, 0.0f);
        hit_count++;
        hit_axes |= RG_GEOM_TRAY_HIT_X_LOW;
    }

    x1_XrgSubVectorXYZ(&movement.x, current_position, start_position);
    if (movement.x > RG_GEOM_TRAY_MOVE_EPSILON) {
        right_boundary = width - radius;
        time = zgs_console_div(right_boundary - start_position[0], movement.x);
        if (time >= 0.0f && time <= 1.0f) {
            current_position[0] = right_boundary;
            last_contact[0] = start_position[0] + time * movement.x;
            last_contact[1] = start_position[1] + time * movement.y;
            last_contact[2] = start_position[2] + time * movement.z;
            x1_XrgSetVectorXYZ(normals[hit_count], -1.0f, 0.0f, 0.0f);
            hit_count++;
            hit_axes |= RG_GEOM_TRAY_HIT_X_HIGH;
        }
    }
    if ((hit_axes & RG_GEOM_TRAY_HIT_X_HIGH) == 0 && current_position[0] > width - radius) {
        current_position[0] = width - radius;
        zgs_vec_store(last_contact, zgs_vec_load(current_position));
        last_contact[0] += radius;
        x1_XrgSetVectorXYZ(normals[hit_count], -1.0f, 0.0f, 0.0f);
        hit_count++;
        hit_axes |= RG_GEOM_TRAY_HIT_X_HIGH;
    }

    /* Floor (y). */
    if ((hit_axes & RG_GEOM_TRAY_HIT_FLOOR) == 0 && current_position[1] < radius) {
        current_position[1] = radius;
        zgs_vec_store(last_contact, zgs_vec_load(current_position));
        last_contact[1] = 0.0f;
        x1_XrgSetVectorXYZ(normals[hit_count], 0.0f, 1.0f, 0.0f);
        hit_count++;
    }

    zgs_vec_store(clipped_position, zgs_vec_load(current_position));
    return hit_count;
}

/*
 * Sweeps the ball from its previous position to its current one through the
 * tray.  Both path endpoints are taken into the tray's local space with the
 * inverse-local matrix and clipped by _CalcIntersect; the clipped position,
 * the last contact point and each contact normal are then brought back to
 * world space with the local matrix.  Returns non-zero when the ball touched
 * the tray.
 */
int x1_RgGeomTrayCheckBall(RgGeomTray *tray, RgGeomBall *ball, RgGeomTrayContact *contact) {
    RgVector clipped_position;
    RgVector last_contact;
    RgVector start_position;
    RgVector end_position;
    RgVector spare_position;
    unsigned int i;

    if (tray == 0) {
        x1_assert_prog(x1_geomTrayAssertTrayNotNil, x1_geomTraySourcePath, 226);
    }
    if (ball == 0) {
        x1_assert_prog(x1_geomTrayAssertCheckNotNil, x1_geomTraySourcePath, 227);
    }
    if (contact == 0) {
        x1_assert_prog(x1_geomTrayAssertResultNotNil, x1_geomTraySourcePath, 228);
    }

    /* Bring both path endpoints into tray-local space. */
    zgs_vec_store(start_position, zgs_vec_load(ball->point.oldPosition));
    zgs_vec_store(end_position, zgs_vec_load(ball->point.position));

    zgs_vec_store(start_position, rgApplyMatrix(tray->inverseLocal, zgs_vec_load(start_position)));
    zgs_vec_store(end_position, rgApplyMatrix(tray->inverseLocal, zgs_vec_load(end_position)));

    /* Clip the path in tray-local space. */
    contact->hit_count = _CalcIntersect(clipped_position, last_contact, start_position, end_position, contact->normals,
                                        tray->width, tray->height, ball->radius);

    /* Bring the last contact point, then the clipped position, back to world space. */
    zgs_vec_store(contact->last_contact, rgApplyMatrix(tray->local, zgs_vec_load(last_contact)));
    zgs_vec_store(contact->clipped_position, rgApplyMatrix(tray->local, zgs_vec_load(clipped_position)));

    /* Each contact normal is transformed to world space; its w lane is cleared first. */
    for (i = 0; i < contact->hit_count; i++) {
        contact->normals[i][3] = 0.0f;
        zgs_vec_store(contact->normals[i], rgApplyMatrix(tray->local, zgs_vec_load(contact->normals[i])));
    }

    return contact->hit_count != 0;
}

const char x1_geomTrayAssertTrayNotNil[16] = "pTray != NIL";

const char x1_geomTraySourcePath[24] = "../rg_geom_tray.euc.c";

const char x1_geomTrayAssertCheckNotNil[16] = "pCheck != NIL";

const char x1_geomTrayAssertResultNotNil[16] = "pResult != NIL";
