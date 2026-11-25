#include "common.h"
#include "main/set_motion.h"
#include "main/pause_menu_page_uwamono.h"
#include "shared.h"
#include "main/get.h"
#include "main/undulate.h"
#include "main/pad.h"
#include "main/game_camera.h"
#include "main/xgl_2.h"
#include "main/outer_product.h"


/* GetBSplineLoop: DataSpline holds the weight table (byte offset) at 2048 phases per control-point period; the sum is
 * divided by 6 * 4096. */
#define GET_BSPLINE_PHASES 2048
#define GET_BSPLINE_WEIGHTS_OFFSET 4304
#define GET_BSPLINE_WEIGHT_SCALE 24576.0f
/* Half and full turn of the angle values used by the Get_/unduCheck angle helpers. */
#define GET_PI 3.1415927f
#define GET_TWO_PI 6.2831855f

typedef struct Vector3 {
    float x, y, z;
} Vector3;

/* Functions and data used by other translation units. */
extern unsigned short *x2_DataSpline;
void x2_BSpline_Add(short frame, short count, short period, Vector4 *destination, const Vector3 *source, short offset);

float x2_Get_Decimal_Surplus_for_Radius(float angle) {
    if (angle <= 0.0f) {
        float negative_pi = -GET_PI;
        if (angle < negative_pi) {
            do {
                angle += GET_TWO_PI;
            } while (angle < negative_pi);
        }
    } else {
        while (GET_PI <= angle) {
            angle -= GET_TWO_PI;
        }
    }
    return angle;
}

#include "main/xgl_font.h"
#include "main/xgl_render.h"
#include "main/init_uwamono_sys.h"

/* Counts the turns of the right stick: the sector it points into (padDebugSector) advances as the stick turns
 * through sector_count sectors, and padDebugCount counts the full turns. The native GetAnalogR reads both
 * counters (runtimeGetAnalogR). Each frame it also prints them as the debug HUD "%2d(%3d)". */
extern int x2_padDebugSector;
extern int x2_padDebugCount;
extern const char x2_padDebugDirectionFormat[];

int x2_padRightStickRotate(int sector_count) {
    float angle = GET_PI - atan2f(x2_PadData[0].rightX, x2_PadData[0].rightY);
    float count = (float)sector_count;
    int sector = x2_padDebugSector;

    if (zgs_console_div((float)(sector + 1) * GET_TWO_PI, count) <= angle &&
        angle <= zgs_console_div((float)(sector + 2) * GET_TWO_PI, count)) {
        sector = (sector + 1) % (sector_count - 1);
        x2_padDebugSector = sector;
        if (sector == 0)
            x2_padDebugCount++;
    } else if (!(zgs_console_div((float)x2_padDebugSector * GET_TWO_PI, count) <= angle &&
                 angle <= zgs_console_div((float)(x2_padDebugSector + 1) * GET_TWO_PI, count))) {
        sector = 0;
        x2_padDebugSector = 0;
    }
    x2_xglFontDebugPrintf(192, 10, x2_padDebugDirectionFormat, x2_padDebugSector, x2_padDebugCount);
    return x2_padDebugCount;
}

/* Sweeps from start toward end through the Undu query block; returns 1 when the sweep end is within 0.01 of end. */
int x2_Check_Undu(int slotIndex, const Vector4 *from, const Vector4 *to, int map_block, int bits, Vector4 *hit,
               int attr_mask);

int x2_Check_MoveSquare(const Vector4 *first, const Vector4 *second, Vector4 *destination, float radius, int map_index) {
    Vector4 first_intersection;
    Vector4 first_crossing;
    Vector4 second_intersection;
    Vector4 second_crossing;
    Vector4 third_intersection;
    Vector4 third_crossing;
    Vector4 fourth_intersection;
    Vector4 fourth_crossing;
    Vector4 first_corner;
    Vector4 second_corner;
    union {
        int debug_color[4];
        float debug_color_alias[4];
    } dbg;
    int crossed;

    dbg.debug_color[0] = 0;
    dbg.debug_color[1] = 0;
    dbg.debug_color[2] = 255;
    crossed = 0;
    dbg.debug_color[3] = 128;
    first_corner.x = first->x;
    first_corner.y = second->y;
    first_corner.z = second->z;
    second_corner.x = second->x;
    second_corner.y = second->y;
    second_corner.z = first->z;
    {
        float adjusted_x;
        float z_delta;
        if ((first->x - second->x) < 0.0f) {
            adjusted_x = first->x + -0.1f;
        } else {
            adjusted_x = 0.1f + first->x;
        }
        z_delta = first->z - second->z;
        first_corner.x = adjusted_x;
        {
            float corner_z = second_corner.z;
            float adjusted_z;
            if (z_delta < 0.0f) {
                adjusted_z = corner_z + -0.1f;
            } else {
                adjusted_z = corner_z + 0.1f;
            }
            second_corner.z = adjusted_z;
        }
    }

    x2_Check_Undu(-1, second, &first_corner, map_index, -1, &first_intersection, 0);
    x2_Check_Undu(-1, second, &second_corner, map_index, -1, &second_intersection, 0);
    x2_CrossPointUwamono(second, &first_intersection, radius, &first_crossing);
    x2_CrossPointUwamono(second, &second_intersection, radius, &second_crossing);
    first_crossing.w = 0.1f;
    second_crossing.w = 0.1f;
    first_intersection = first_crossing;
    second_intersection = second_crossing;

    first_corner.x = second->x;
    first_corner.y = first->y;
    first_corner.z = first->z;
    second_corner.x = first->x;
    second_corner.y = first->y;
    second_corner.z = second->z;
    first_corner.x = (second->x - first->x) < 0.0f ? first_corner.x + -0.1f : first_corner.x + 0.1f;
    second_corner.z += (second->z - first->z) < 0.0f ? -0.1f : 0.1f;

    x2_Check_Undu(-1, first, &first_corner, map_index, -1, &third_intersection, 0);
    x2_Check_Undu(-1, first, &second_corner, map_index, -1, &fourth_intersection, 0);
    x2_CrossPointUwamono(first, &third_intersection, radius, &third_crossing);
    x2_CrossPointUwamono(first, &fourth_intersection, radius, &fourth_crossing);
    third_crossing.w = 0.1f;
    fourth_crossing.w = 0.1f;
    third_intersection = third_crossing;
    fourth_intersection = fourth_crossing;

    /* JP: ××
     * EN: XX */
    x2_xglFontDebugPrintf(8, 100, "\xa1\xdf\xa1\xdf");
    if (x2_Check_CrossingOver(second, &first_intersection, first, &fourth_intersection) == 1) {
        *destination = first_intersection;
        destination->z = second->z;
        crossed = 1;
        /* JP: 予想
         * EN: Forecast */
        x2_xglFontDebugPrintf(24, 100, "\xcd\xbd\xc1\xdb");
    }
    if (x2_Check_CrossingOver(second, &second_intersection, first, &third_intersection) == 1) {
        *destination = second_intersection;
        destination->x = second->x;
        crossed = 1;
        /* JP: 予想
         * EN: Forecast */
        x2_xglFontDebugPrintf(24, 100, "\xcd\xbd\xc1\xdb");
    }

    dbg.debug_color[0] = 255;
    dbg.debug_color[1] = 0;
    dbg.debug_color[2] = 0;
    dbg.debug_color[3] = 128;
    x2_uwamonoDrawLine(second, &first_intersection, 1);
    x2_uwamonoDrawLine(second, &second_intersection, 1);
    x2_uwamonoDrawLine(first, &third_intersection, 1);
    x2_uwamonoDrawLine(first, &fourth_intersection, 1);
    return crossed;
}

void x2_Get_Point_By_AngleLength(const Vector4 *source, Vector4 *destination, float angle, float length) {
    destination->x = source->x + sinf(angle) * length;
    destination->y = source->y;
    destination->z = source->z + cosf(angle) * length;
    destination->w = source->w;
}

/* Returns 1.0 when the height spans position.y to position.y + extent.y of uwamonoRecords entries a and b overlap, else
 * 0.0. */
float x2_uwamonoRecordsOverlap(int a, int b) {
    float firstEnd = x2_uwamonoRecords[a].position.y + x2_uwamonoRecords[a].extent.y;
    float secondEnd = x2_uwamonoRecords[b].position.y + x2_uwamonoRecords[b].extent.y;

    if (firstEnd < x2_uwamonoRecords[b].position.y) {
        return 0.0f;
    }
    if (secondEnd < x2_uwamonoRecords[a].position.y) {
        return 0.0f;
    }
    return 1.0f;
}

void x2_Get_MiddlePoint(const Vector4 *start, const Vector4 *following, short point_index, short point_count,
                     Vector4 *result) {
    if (point_index == point_count) {
        result->x = following->x;
        result->y = following->y;
        result->z = following->z;
        result->w = 1.0f;
    } else {
        result->x = start->x + zgs_console_div((following->x - start->x) * (float)point_index, (float)point_count);
        result->y = start->y + zgs_console_div((following->y - start->y) * (float)point_index, (float)point_count);
        result->z = start->z + zgs_console_div((following->z - start->z) * (float)point_index, (float)point_count);
        result->w = 1.0f;
    }
}

/* Weighted blend of two points: the running weight sums select the sample at which the blend of
   from and to is taken; the output point has w = 1. */
void x2_Get_MiddlePoint_Curve(const Vector4 *start, const Vector4 *following, short point_index, short point_count,
                           const float *curve_weights, const float *curve_values, short sample_count, Vector4 *result) {
    int span_start = 0;
    float sum_product = 0.0f;
    float part_product = 0.0f;
    float sum_weight = 0.0f;
    float part_weight = 0.0f;
    float prev_ratio = 0.0f;
    float blend = 0.0f;
    float ratio;
    int k;
    int sample;
    int total_weight;
    int reached_from = 0;

    if (point_index == 0) {
        result->x = start->x;
        result->y = start->y;
        result->z = start->z;
        result->w = 1.0f;
        return;
    }
    if (point_index == point_count) {
        result->x = following->x;
        result->y = following->y;
        result->z = following->z;
        result->w = 1.0f;
        return;
    }
    for (k = 0; k < sample_count; k++) {
        sum_weight += curve_weights[k];
        sum_product += curve_weights[k] * curve_values[k];
    }
    for (k = 0; k < sample_count; k++) {
        total_weight = (int)sum_weight;
        part_weight += curve_weights[k];
        part_product += curve_weights[k] * curve_values[k];
        sample = span_start;
        ratio = zgs_console_div(part_product, sum_product);
        /* Steps sample over the samples of this span. The blend and the point_index test sit in the
           loop condition (the original's shape: its first test is copied ahead of the loop with
           sample == span_start, and the span limit is recomputed on every step). */
        while (sample < (point_count * (int)part_weight) / total_weight &&
               (blend = prev_ratio + zgs_console_div((ratio - prev_ratio) * (float)(sample - span_start),
                                                     zgs_console_div((float)point_count * part_weight, sum_weight) -
                                                         (float)span_start),
                sample != point_index || (reached_from = 1, 0)))
            sample++;
        if (reached_from == 1)
            break;
        prev_ratio = ratio;
        span_start = sample;
    }
    result->x = start->x + (following->x - start->x) * blend;
    result->y = start->y + (following->y - start->y) * blend;
    result->z = start->z + (following->z - start->z) * blend;
    result->w = 1.0f;
}

void x2_Get_MiddlePoint_Parabora(const Vector4 *first, const Vector4 *second, int current, int total, float height,
                              Vector4 *destination) {
    int current_value = (short)current;
    int total_value = (short)total;
    int midpoint = (int)((short)total + ((unsigned int)(total << 16) >> 31)) >> 1;
    int delta = midpoint - current_value;
    float adjusted_height = zgs_console_div(height * (float)(delta * delta), (float)(midpoint * midpoint));
    height -= adjusted_height;

    if (current_value == total_value) {
        destination->x = second->x;
        destination->y = second->y;
        destination->z = second->z;
        destination->w = second->w;
    } else {
        destination->x = first->x + zgs_console_div((second->x - first->x) * (float)current_value, (float)total_value);
        destination->y =
            first->y + zgs_console_div((second->y - first->y) * (float)current_value, (float)total_value) + height;
        destination->z = first->z + zgs_console_div((second->z - first->z) * (float)current_value, (float)total_value);
        destination->w = first->w + zgs_console_div((second->w - first->w) * (float)current_value, (float)total_value);
    }
}

/* The shared probe block unduTest: the collision object plus 8 bytes nothing reads. */
typedef struct UnduTestProbe {
    MapCollisionObject object;
    unsigned char unmodeled_40[8];
} UnduTestProbe;

extern UnduTestProbe x2_unduTest;
extern u64 x2_eneTerritoryID[];

/* Wall probes around a point: one probe per step on the ring of the radius; when steps <= 0 a random
   start index is probed alone and the flags are cleared first. */
void x2_Check_Wall(const Vector4 *start, char *flags, short steps, int unused, int unused_arg, int territory_index,
                float radius, float span) {
    short first_index;
    short index;
    short end_index;

    first_index = 0;
    end_index = steps;
    if (steps <= 0) {
        first_index = x2_xglSRand() % (steps < 0 ? -steps : steps);
        end_index = first_index + 1;
        for (index = 0; index < (steps < 0 ? -steps : steps); index++)
            flags[index] = 0;
    }
    {
        Vector4 probe;
        float angle;

        probe.w = 0.0f;
        for (index = first_index; index < end_index; index++) {
            angle = zgs_console_div((float)index * GET_TWO_PI, (float)steps);
            probe.x = start->x + sinf(angle) * radius;
            probe.y = start->y;
            probe.z = start->z + cosf(angle) * radius;
            flags[index] = 0;
            if (x2_Get_HeightAttr(&probe, unused, 0, &x2_unduTest.object) == 0.0f) {
                flags[index] = 1;
            } else if (x2_HitCheckMapUnitPosSize(&probe, span) != -1) {
                flags[index] = 1;
            } else if (territory_index != 0 && (unsigned int)x2_unduTest.object.kind != x2_eneTerritoryID[territory_index]) {
                flags[index] = 1;
            }
        }
    }
}

void x2_Get_One_Step(float length, const Vector4 *source, const Vector4 *destination, Vector4 *output) {
    float x_step = destination->x - source->x;
    float z_step = destination->z - source->z;
    float inverse_distance = zgs_console_div(1.0f, x2_Get_Distance(source, destination));

    output->x = x_step * inverse_distance * length;
    output->y = 0.0f;
    output->z = z_step * inverse_distance * length;
    output->w = 1.0f;
}

/* Straight-line probe: Check_Undu sweep first, then per-step territory, wall and actor tests (X1 Check_Straight flow).
 */

short x2_Check_Straight(const Vector4 *first, const Vector4 *second, short steps, Vector4 *destination, int map_index,
                     int ready, short territory_index, float radius) {
    DoublewordAlignedVector4 cur;
    DoublewordAlignedVector4 prev;
    DoublewordAlignedVector4 sweep_hit;
    short step;

    prev = *first;
    if (x2_Check_Undu(-1, first, second, map_index, -1, &sweep_hit, 0) == 0) {
        *destination = sweep_hit;
        return 0;
    }
    step = 0;
    if (steps >= 0) {
        for (; step <= steps; step++) {
            cur.x = first->x + zgs_console_div((second->x - first->x) * (float)step, (float)steps);
            cur.y = first->y + zgs_console_div((second->y - first->y) * (float)step, (float)steps);
            cur.z = first->z + zgs_console_div((second->z - first->z) * (float)step, (float)steps);
            if ((territory_index != 0 && x2_Get_Attr(&cur, map_index, 0) != x2_eneTerritoryID[territory_index]) ||
                x2_HitCheckMapUnitPosSize(&cur, radius) != -1 || x2_Check_Actor(&cur, ready) == 1) {
                *destination = prev;
                return step - 1;
            }
            prev = cur;
        }
    }
    *destination = *second;
    return steps;
}

/* One-member union: the store of the block through it gets alias set 0, which orders the loads around it in
 * Check_Straight_ID. */
typedef union UnduTempView {
    MapCollisionObject object;
} UnduTempView;
extern UnduTempView x2_UnduTemp;

/* radius is passed by the callers and not read. */
int x2_Check_Straight_ID(float radius, const Vector4 *start, const Vector4 *end, short steps, Vector4 *result, int block) {
    short index;
    Vector4 pos;
    int entry;
    int last_step;
    int table_block;
    Vector4 cur;
    int found;

    x2_UnduTemp.object.block = x2_UnduDataGetHeader(block, -1);
    index = 0;
    cur.x = start->x;
    cur.y = start->y;
    cur.z = start->z;
    last_step = steps;
    if (last_step >= 0) {
        do {
            pos.x = start->x + zgs_console_div((end->x - start->x) * (float)index, steps);
            pos.y = start->y + zgs_console_div((end->y - start->y) * (float)index, steps);
            pos.z = start->z + zgs_console_div((end->z - start->z) * (float)index, steps);
            if (x2_UnduCheck(&pos, 0, &x2_UnduTemp.object) == -1000.0f || x2_HitCheckMapUnitPos(&pos) != -1) {
                result->x = cur.x;
                result->y = cur.y;
                result->z = cur.z;
                return (short)(index - 1);
            }
            index++;
            cur.x = pos.x;
            cur.y = pos.y;
            cur.z = pos.z;
        } while (index <= last_step);
    }
    result->x = end->x;
    result->y = end->y;
    result->z = end->z;
    return steps;
}

float x2_Get_Distance(const Vector4 *first, const Vector4 *second) {
    float first_x = first->x;
    float first_z = first->z;

    return __builtin_sqrtf((second->x - first_x) * (second->x - first_x) +
                           (second->z - first_z) * (second->z - first_z));
}

float x2_Get_Distance3D(const Vector4 *first, const Vector4 *second) {
    float first_x = first->x;
    float first_y = first->y;
    float first_z = first->z;

    return __builtin_sqrtf((second->x - first_x) * (second->x - first_x) +
                           (second->y - first_y) * (second->y - first_y) +
                           (second->z - first_z) * (second->z - first_z));
}

float x2_Get_Angle(const Vector4 *first, const Vector4 *second) {
    return atan2f(second->x - first->x, second->z - first->z);
}

const char x2_padDebugDirectionFormat[16] = "%2d(%3d)";

/* Three Get_Decimal_Surplus_for_Radius normalisations and the range test of X1 Check_Angle, after a span shortcut. */
int x2_Check_Angle(float angle, float from, float to) {
    double span = to - from;
    int inside;

    if (span < 0.0)
        span = -span;
    if (GET_TWO_PI <= span)
        return 1;

    from = x2_Get_Decimal_Surplus_for_Radius(from);
    to = x2_Get_Decimal_Surplus_for_Radius(to);
    angle = x2_Get_Decimal_Surplus_for_Radius(angle);
    if (from <= to) {
        if (from <= angle)
            return angle <= to;
        return 0;
    }
    if (from <= angle)
        return 1;
    inside = 0;
    if (angle <= to)
        inside = 1;
    return inside;
}

float x2_Get_Angle_Relative(const Vector4 *first, const Vector4 *second, float reference) {
    float relative = x2_Get_Angle(first, second) - reference;

    if (relative < -GET_PI)
        relative += GET_TWO_PI;
    if (GET_PI < relative)
        relative -= GET_TWO_PI;
    return relative;
}

/* True when the origin sees the midpoint of each edge of the quad (corner0..corner3) without that
   ray crossing another edge: the four midpoints are tested against the three other edges. */
int x2_uwamonoQuadEdgesVisible(const Vector4 *origin, const Vector4 *corner0, const Vector4 *corner1,
                            const Vector4 *corner2, const Vector4 *corner3) {
    Vector4 edge_midpoints[4];

    x2_Get_MiddlePoint(corner0, corner1, 1, 2, &edge_midpoints[0]);
    x2_Get_MiddlePoint(corner1, corner2, 1, 2, &edge_midpoints[1]);
    x2_Get_MiddlePoint(corner2, corner3, 1, 2, &edge_midpoints[2]);
    x2_Get_MiddlePoint(corner3, corner0, 1, 2, &edge_midpoints[3]);

    if (x2_Check_CrossingOver(origin, &edge_midpoints[0], corner1, corner2) == 1)
        return 0;
    if (x2_Check_CrossingOver(origin, &edge_midpoints[0], corner2, corner3) == 1)
        return 0;
    if (x2_Check_CrossingOver(origin, &edge_midpoints[0], corner3, corner0) == 1)
        return 0;
    if (x2_Check_CrossingOver(origin, &edge_midpoints[1], corner2, corner3) == 1)
        return 0;
    if (x2_Check_CrossingOver(origin, &edge_midpoints[1], corner3, corner0) == 1)
        return 0;
    if (x2_Check_CrossingOver(origin, &edge_midpoints[1], corner0, corner1) == 1)
        return 0;
    if (x2_Check_CrossingOver(origin, &edge_midpoints[2], corner3, corner0) == 1)
        return 0;
    if (x2_Check_CrossingOver(origin, &edge_midpoints[2], corner0, corner1) == 1)
        return 0;
    if (x2_Check_CrossingOver(origin, &edge_midpoints[2], corner1, corner2) == 1)
        return 0;
    if (x2_Check_CrossingOver(origin, &edge_midpoints[3], corner0, corner1) == 1)
        return 0;
    if (x2_Check_CrossingOver(origin, &edge_midpoints[3], corner1, corner2) == 1)
        return 0;
    return x2_Check_CrossingOver(origin, &edge_midpoints[3], corner2, corner3) != 1;
}

int x2_Check_CrossingOver(const Vector4 *first_start, const Vector4 *first_end, const Vector4 *second_start,
                       const Vector4 *second_end) {
    int first_start_side = x2_CheckPointLine(first_start, first_end, second_start);
    int first_end_side = x2_CheckPointLine(first_start, first_end, second_end);

    if (first_start_side != first_end_side) {
        int second_start_side = x2_CheckPointLine(second_start, second_end, first_start);
        int second_end_side = x2_CheckPointLine(second_start, second_end, first_end);

        if (second_start_side != second_end_side)
            return 1;
    }
    return 0;
}

/* Field-of-view test of a target from origin: range, angle sector, map sweep and height limits (X1 Check_InsideFan). */
int x2_Check_InsideFan(int slotIndex, const Vector4 *origin, float centerAngle, float range, const Vector4 *target,
                    float fanWidth, float radius, int mask) {
    Vector4 hit;
    int inside;

    if (range < x2_Get_Distance3D(origin, target))
        return 0;
    if (!x2_Check_Angle(x2_Get_Angle(origin, target), centerAngle - fanWidth * 0.5f, centerAngle + fanWidth * 0.5f))
        return 0;
    if (mask == -1 || slotIndex == -1)
        return 1;
    if (x2_CrossPointUwamono(origin, target, radius, &hit) == 1)
        return 0;
    inside = x2_Check_Undu(slotIndex, origin, target, mask, -1, &hit, 0);
    if (inside == 0)
        return inside;
    if (0.01f <= x2_Get_Distance(target, &hit) || 0.1f <= __builtin_fabsf(target->y - hit.y))
        return 0;
    if (3.2f < __builtin_fabsf(origin->y - target->y))
        return 0;
    return 1;
}

/* Angle cursor that moves toward a target by the shorter way round, divided by speed (same body as X1). */
float x2_Get_Cursol_by_Reduce_Speed_Angle_Loop(float current, float target, float speed) {
    float delta;

    if (current == target)
        return current;

    delta = target - current;
    if (__builtin_fabsf(delta) < GET_PI) {
        current += zgs_console_div(delta, speed);
    } else if (delta < -GET_PI) {
        current += zgs_console_div(delta + GET_TWO_PI, speed);
    } else {
        current -= zgs_console_div(GET_TWO_PI - delta, speed);
    }
    if (current <= -GET_PI)
        current += GET_TWO_PI;
    if (GET_PI <= current)
        current -= GET_TWO_PI;
    return current;
}

/* Nearest reachable ground point among eight points at radius 2 around the origin (X1 Get_EnemyIDPos flow). */
void x2_Get_EnemyIDPos(Vector4 *origin, Vector4 *destination) {
    Vector4 ring;
    Vector4 hit;
    Vector4 cross;
    int probeRange[4];
    float nearest = 1000.0f;
    float probeHeight;
    short i;

    *destination = *origin;
    probeRange[0] = 255;
    probeRange[1] = 127;
    probeRange[3] = 127;
    probeRange[2] = 0;
    x2_UnduParamInit(&x2_UnduTemp.object);
    x2_UnduTemp.object.record = 0;
    x2_UnduTemp.object.flags = 3;
    x2_UnduTemp.object.block = x2_UnduDataGetHeader(2048, 0x8000);
    probeHeight = x2_UnduCheck(origin, 0, &x2_UnduTemp.object);
    if (probeHeight != -1000.0f) {
        destination->x = origin->x;
        destination->y = origin->y;
        destination->z = origin->z;
    } else {
        for (i = 0; i < 8; i++) {
            do {
                float angle = (float)i * GET_TWO_PI * 0.125f;
                float distance;

                ring.x = origin->x + sinf(angle) * 2.0f;
                ring.y = origin->y;
                ring.z = origin->z + cosf(angle) * 2.0f;
                ring.w = 1.0f;
                x2_Check_Undu(-1, &ring, origin, 2048, -1, &hit, 0);
                x2_CrossPointUwamono(&ring, origin, 1.0f, &cross);
                if (x2_pxyTickScaleDouble != 0)
                    x2_uwamonoDrawLine(&ring, &hit, 3);
                distance = x2_Get_Distance(origin, &hit);
                if (distance != 0.0f && distance < nearest) {
                    nearest = distance;
                    destination->x = hit.x;
                    destination->y = hit.y;
                    destination->z = hit.z;
                }
            } while (0);
        }
    }
    destination->w = 1.0f;
}

float x2_Get_Multi_Max_Under(float value, float step, float maximum) {
    if (value < maximum) {
        maximum -= step;
        while (value <= maximum)
            value += step;
    } else {
        maximum -= step;
        while (!(value <= maximum))
            value -= step;
    }
    return value;
}

/* Height at a position under a query mode, with the parameter block the caller supplies. */
float x2_Get_HeightAttr(Vector4 *position, int unused, int attr_mask, MapCollisionObject *request) {
    x2_UnduParamInit(request);
    request->record = 0;
    request->flags = attr_mask;
    return x2_UnduCheck(position, 0, request);
}

float x2_unduGetSlotHeight(int map_index, const Vector4 *position, int unused, int map_key, int attr_mask) {
    Vector4 origin = *position;
    struct XenoActor *actor;

    x2_UnduParamInit(&x2_unduTest.object);
    x2_unduTest.object.flags = attr_mask | 0x4303;
    x2_unduTest.object.block = x2_UnduDataGetHeader(0x100, map_key);
    actor = x2_uwamonoRecords[map_index].body.actor;
    if (map_index != -1 && actor != 0)
        x2_unduTest.object.probeEnabled = actor->collision.probeEnabled;
    return x2_UnduCheck(&origin, 0, &x2_unduTest.object);
}

/* Attribute at a position through the shared query block, default header (no map index is used). */
int x2_Get_Attr(Vector4 *position, int unused, int attr_mask) {
    x2_UnduParamInit(&x2_unduTest.object);
    x2_unduTest.object.record = 0;
    x2_unduTest.object.flags = attr_mask;
    x2_UnduCheck(position, 0, &x2_unduTest.object);
    return x2_unduTest.object.kind;
}

/* Attribute at a position with the header of a map index; 0x100 keeps the header UnduParamInit set. */
int x2_Get_Attr_NU(Vector4 *position, int map_key, int attr_mask) {
    x2_UnduParamInit(&x2_unduTest.object);
    x2_unduTest.object.flags = attr_mask;
    x2_unduTest.object.record = 0;
    if (map_key != 0x100) {
        x2_unduTest.object.block = x2_UnduDataGetHeader(map_key, -1);
    }
    x2_UnduCheck(position, 0, &x2_unduTest.object);
    return x2_unduTest.object.kind;
}

/* Sweeps from start toward end through the Undu query block; returns 1 when the sweep end is within 0.01 of end. */
int x2_Check_Undu(int slotIndex, const Vector4 *from, const Vector4 *to, int map_block, int bits, Vector4 *hit,
               int attr_mask) {
    Vector4 delta;

    x2_UnduParamInit(&x2_unduTest.object);
    x2_unduTest.object.record = 0;
    x2_unduTest.object.flags = attr_mask;
    if (slotIndex != -1) {
        x2_unduTest.object.radius = x2_uwamonoRecords[slotIndex].extent.x;
    } else {
        x2_unduTest.object.radius = 0.0f;
    }
    x2_unduTest.object.block = x2_UnduDataGetHeader(map_block, bits);
    if (slotIndex != -1) {
        struct XenoActor *actor = x2_uwamonoRecords[slotIndex].body.actor;
        unsigned char enabled = 1;

        if (actor != 0)
            enabled = actor->collision.probeEnabled;
        x2_unduTest.object.probeEnabled = enabled;
    } else {
        x2_unduTest.object.probeEnabled = 1;
    }
    delta.x = to->x - from->x;
    delta.y = to->y - from->y;
    delta.z = to->z - from->z;
    delta.w = 1.0f;
    *hit = *from;
    x2_UnduCheck(hit, 0, &x2_unduTest.object);
    x2_UnduCheck(hit, &delta, &x2_unduTest.object);
    return x2_Get_Distance3D(to, hit) < 0.01f;
}

int x2_Get_Rnd(int min, int max) {
    return min + x2_xglSRand() % (max - min + 1);
}

/* The original game uses xglFRand() as if it returned 0 to 1, but it returns 1 to 2, so the result lies in
 * [maximum, 2 * maximum - minimum). Kept as it is. */
int x2_Get_RndFloatRange(float minimum, float maximum) {
    return (int)(minimum + (x2_xglFRand() * (maximum - minimum)));
}

/* facing is passed by the callers and not read. */
void x2_vectorCopyPoint(Vector4 *destination, const Vector4 *source, float facing) {
    float z;

    destination->x = source->x;
    destination->y = source->y;
    z = source->z;
    destination->w = 1.0f;
    destination->z = z;
}

void x2_BSpline_Add(short frame, short count, short period, Vector4 *destination, const Vector3 *source, short offset) {
    unsigned short index;

    index = (frame / period + offset) % count;
    destination[index].x = source->x;
    destination[index].y = source->y;
    destination[index].z = source->z;
    destination[index].w = 1.0f;
}

void x2_GetBSplineLoop(short frame, short count, int period_value, Vector4 *points, Vector4 *destination) {
    short period = period_value;
    unsigned short index = (frame / period) % count;
    unsigned short phase = (frame % period) * (GET_BSPLINE_PHASES / period);
    float first_weight = x2_DataSpline[(phase + GET_BSPLINE_WEIGHTS_OFFSET) / 2];
    float second_weight = x2_DataSpline[(phase + GET_BSPLINE_WEIGHTS_OFFSET + 2) / 2];
    float third_weight = x2_DataSpline[(phase + GET_BSPLINE_WEIGHTS_OFFSET + 4) / 2];
    float fourth_weight = x2_DataSpline[(phase + GET_BSPLINE_WEIGHTS_OFFSET + 6) / 2];
    unsigned short second_index = (index + 1) % count;
    unsigned short third_index = (index + 2) % count;
    unsigned short fourth_index = (index + 3) % count;

    destination->x = (first_weight * points[index].x + second_weight * points[second_index].x +
                      third_weight * points[third_index].x + fourth_weight * points[fourth_index].x) /
                     GET_BSPLINE_WEIGHT_SCALE;
    destination->y = (first_weight * points[index].y + second_weight * points[second_index].y +
                      third_weight * points[third_index].y + fourth_weight * points[fourth_index].y) /
                     GET_BSPLINE_WEIGHT_SCALE;
    destination->z = (first_weight * points[index].z + second_weight * points[second_index].z +
                      third_weight * points[third_index].z + fourth_weight * points[fourth_index].z) /
                     GET_BSPLINE_WEIGHT_SCALE;
}

/* Advances a per-actor spline cursor (frame in the state's trailStep, segment steps in its timerLimit) and interpolates
 * the current segment (X1 GetBSplineLoopDummy). */
void x2_GetBSplineLoopDummy(short frame, short count, short period, Vector4 *points, Vector4 *destination, int slot) {
    UwamonoState *cursor;
    int segment;
    unsigned short phase;
    unsigned short base;
    int next;
    int steps;
    int span;
    DoublewordVector4 *out = (DoublewordVector4 *)destination;

    cursor = x2_uwamonoRecords[slot].body.motions;
    segment = frame / period;
    phase = (unsigned short)(frame % period);
    base = (unsigned short)(segment % count);
    next = base + 1;
    steps = (int)zgs_console_div(x2_Get_Distance(&points[base], &points[next % count]), cursor->moveSpeed);
    cursor->timerLimit = (short)steps;
    if (phase >= cursor->timerLimit - 1) {
        cursor->trailStep = (short)((unsigned short)cursor->trailStep - cursor->trailStep % 128 + 128);
    } else {
        cursor->trailStep = (short)(cursor->trailStep + 1);
    }
    span = period * count;
    cursor->trailStep = cursor->trailStep % span;
    if (cursor->timerLimit == 0) {
        destination->x = points[base].x;
        destination->y = points[base].y;
        destination->z = points[base].z;
    } else {
        out->vector.x =
            points[base].x + zgs_console_div((points[next % count].x - points[base].x) * phase, cursor->timerLimit);
        out->vector.y =
            points[base].y + zgs_console_div((points[next % count].y - points[base].y) * phase, cursor->timerLimit);
        out->vector.z =
            points[base].z + zgs_console_div((points[next % count].z - points[base].z) * phase, cursor->timerLimit);
    }
    destination->w = 1.0f;
}

u64 x2_eneTerritoryID[20] = {0ULL,         134217728ULL, 150994944ULL, 167772160ULL, 184549376ULL,
                          201326592ULL, 218103808ULL, 234881024ULL, 251658240ULL, 0ULL,
                          0ULL,         402653184ULL, 419430400ULL, 436207616ULL, 452984832ULL,
                          469762048ULL, 486539264ULL, 503316480ULL, 520093696ULL, 0ULL};
unsigned short *x2_DataSpline = 0;
UnduTempView x2_UnduTemp = {0};
UnduTestProbe x2_unduTest = {0};
