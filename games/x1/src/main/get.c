#include "common.h"
#include "shared.h"
#include "main/init_uwamono_sys.h"
#include "main/Undulate.h"
#include "main/get.h"
#include "main/game_loop_state.h"
#include "main/xgl_2.h"
#include "main/check.h"
#include "main/outer_product.h"
#include "main/xgl_font.h"
#include "engine/zgs_console_float.h"

/* UnduDataGetHeader selects by identifier unless this bit is set: then the low bits index the map's header table. */
#define GET_UNDU_HEADER_BY_INDEX 0x8000

/* Directions Check_Octpus samples at most. */
#define GET_OCTPUS_DIRECTIONS 16

/* GetBSplineLoop: DataSpline holds the weight table (byte offset) at 2048 phases per control-point period. The sum is
 * divided by 6 * 4096. */
#define GET_BSPLINE_PHASES 2048
#define GET_BSPLINE_WEIGHTS_OFFSET 4304
#define GET_BSPLINE_WEIGHT_SCALE 24576.0f

typedef struct ParabolaVec {
    float x, y, z, w;
} ParabolaVec;

typedef struct LayoutHeader LayoutHeader;

extern EnemyWorkEntry x1_enepc[ENEMY_COUNT];
extern UnduParam x1_UnduTest;
extern UnduParam x1_UnduTemp;
extern const float x1_unduDistanceTolerance;
extern const float x1_getPi;
extern const float x1_fanMinDistance;
extern const float x1_fanHeightTolerance;
extern const float x1_fanMaxHeightDelta;
extern const char x1_moveSquarePlaceholderText[];
extern const char x1_moveSquareForecastText[];
extern x1_s64 x1_EneTerritoryID[20];
extern const float x1_wallFullTurnRadians;
extern const float x1_wallAngleStep;

extern void x1_UnduParamInit(UnduParam *param);
extern float x1_UnduCheck(const Vector4 *position, void *exclude, UnduParam *param);
/* Declared here, not at the top: moving it up changes the original code. */
#include "main/get.h"
#include "get.h"

/* Wraps an angle in radians into the range [-pi, pi). */
float x1_Get_Decimal_Surplus_for_Radius(float angle) {
    if (angle <= 0.0f) {
        float negative_pi = -3.1415927f;
        if (angle < negative_pi) {
            do {
                angle += 6.2831855f;
            } while (angle < negative_pi);
        }
    } else {
        while (3.1415927f <= angle) {
            angle -= 6.2831855f;
        }
    }
    return angle;
}

/*
 * Checks the two L-shaped routes between first and second, through the other
 * two corners of their rectangle, for walls. Returns 1 and writes a crossing
 * point to destination when Check_CrossingOver reports a crossing.
 */
int x1_Check_MoveSquare(const Vector4 *first, const Vector4 *second, Vector4 *destination, int map_index,
                        float radius) {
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
    int debug_color[4];
    float first_x = first->x;
    float second_x = second->x;
    float second_y = second->y;
    float second_z = second->z;
    float first_z = first->z;
    int crossed = 0;

    debug_color[0] = 0;
    debug_color[1] = 0;
    debug_color[2] = 255;
    debug_color[3] = 128;
    first_corner.x = first_x;
    first_corner.y = second_y;
    first_corner.z = second_z;
    second_corner.x = second_x;
    second_corner.y = second_y;
    second_corner.z = first_z;
    /* Nudge the first corner's x and the second corner's z by 0.1. */
    {
        float adjusted_x = (first_x - second_x) < 0.0f ? first_x + -0.1f : first_x + 0.1f;
        float z_delta = first_z - second_z;
        first_corner.x = adjusted_x;
        {
            float corner_z = second_corner.z;
            float adjusted_z = corner_z + (z_delta < 0.0f ? -0.1f : 0.1f);
            second_corner.z = adjusted_z;
        }
    }
    x1_Check_Undu(second, &first_corner, map_index, &first_intersection, 1, 0, 0);
    x1_Check_Undu(second, &second_corner, map_index, &second_intersection, 1, 0, 0);
    x1_CrossPointUwamono(second, &first_intersection, radius, &first_crossing);
    x1_CrossPointUwamono(second, &second_intersection, radius, &second_crossing);
    first_crossing.w = 0.1f;
    second_crossing.w = 0.1f;
    first_intersection = first_crossing;
    second_intersection = second_crossing;

    /* Second pair of routes: y comes from first, one of x or z from second. */
    first_corner.x = second->x;
    first_corner.y = first->y;
    first_corner.z = first->z;
    second_corner.x = first->x;
    second_corner.y = first->y;
    second_corner.z = second->z;
    first_corner.x += (second->x - first->x) < 0.0f ? -0.1f : 0.1f;
    second_corner.z += (second->z - first->z) < 0.0f ? -0.1f : 0.1f;
    x1_Check_Undu(first, &first_corner, map_index, &third_intersection, 1, 0, 0);
    x1_Check_Undu(first, &second_corner, map_index, &fourth_intersection, 1, 0, 0);
    x1_CrossPointUwamono(first, &third_intersection, radius, &third_crossing);
    x1_CrossPointUwamono(first, &fourth_intersection, radius, &fourth_crossing);
    third_crossing.w = 0.1f;
    fourth_crossing.w = 0.1f;
    third_intersection = third_crossing;
    fourth_intersection = fourth_crossing;

    /* Draw the placeholder text, then store each crossing that is found. */
    x1_xglFontDebugPrintf(8, 0x64, x1_moveSquarePlaceholderText);
    if (x1_Check_CrossingOver(second, &first_intersection, first, &fourth_intersection) == 1) {
        *destination = first_intersection;
        destination->z = second->z;
        crossed = 1;
        x1_xglFontDebugPrintf(8, 0x64, x1_moveSquareForecastText);
    }
    if (x1_Check_CrossingOver(second, &second_intersection, first, &third_intersection) == 1) {
        *destination = second_intersection;
        destination->x = second->x;
        crossed = 1;
        x1_xglFontDebugPrintf(8, 0x64, x1_moveSquareForecastText);
    }
    return crossed;
}

/* Writes the point length units away from source at angle, in the xz plane. */
void x1_Get_Point_By_AngleLength(const Vector4 *source, Vector4 *destination, float angle, float length) {
    destination->x = source->x + sinf(angle) * length;
    destination->y = source->y;
    destination->z = source->z + cosf(angle) * length;
    destination->w = source->w;
}

/* Writes the point at point_index / point_count of the way from start to following. W is 1. */
void x1_Get_MiddlePoint(const float *x1_start, const float *following, short point_index, short point_count,
                        float *result) {
    if (point_index == point_count) {
        result[0] = following[0];
        result[1] = following[1];
        result[2] = following[2];
        result[3] = 1.0f;
    } else {
        result[0] =
            x1_start[0] + zgs_console_div((following[0] - x1_start[0]) * (float)point_index, (float)point_count);
        result[1] =
            x1_start[1] + zgs_console_div((following[1] - x1_start[1]) * (float)point_index, (float)point_count);
        result[2] =
            x1_start[2] + zgs_console_div((following[2] - x1_start[2]) * (float)point_index, (float)point_count);
        result[3] = 1.0f;
    }
}

/*
 * Interpolates between first and second at current / total and raises y by an
 * arc that is zero at both ends and full at the midpoint of the sequence.
 */
void x1_Get_MiddlePoint_Parabora(const ParabolaVec *first, const ParabolaVec *second, int current, int total,
                                 float height, ParabolaVec *destination) {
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

/*
 * Marks in blocked each of count directions around position at distance_scale:
 * 1 when Get_HeightAttr returns 0, a map unit is hit, or the territory differs.
 * A count <= 0 checks one random direction. The other entries are cleared.
 */
void x1_Check_Wall(float distance_scale, float wall_parameter, const float *position, signed char *blocked,
                   int count_argument, int map_index, u8 actor_number, int territory) {
    short count = (short)count_argument;
    short first = 0;
    short end = count;
    short index;
    Vector4 sample;
    const float full_turn = 6.2831855f;
    float angle;

    if (count <= 0) {
        first = x1_xglSRand() % (count < 0 ? -(int)count : (int)count);
        end = first + 1;
        for (index = 0; index < (count < 0 ? -(int)count : (int)count); index++)
            blocked[index] = 0;
    }

    sample.w = 0.0f;
    index = first;
    if (index < end) {
        float direction_count = (float)count;
        do {
            float direction_index = (float)index;
            angle = direction_index * full_turn;
            angle = zgs_console_div(angle, direction_count);
            sample.x = position[0] + sinf(angle) * distance_scale;
            sample.y = position[1];
            sample.z = position[2] + cosf(angle) * distance_scale;
            blocked[index] = 0;
            if (!x1_Get_HeightAttr(&sample, map_index, 0, &x1_UnduTest)) {
                blocked[index] = 1;
            } else if (x1_HitCheckMapUnitPosSize(&sample, wall_parameter) != -1) {
                blocked[index] = 1;
            } else if (territory != 0 && x1_UnduTest.attribute != x1_EneTerritoryID[territory]) {
                blocked[index] = 1;
            }
            index++;
        } while (index < end);
    }
}

/*
 * Samples count directions around origin at the given length, ranks them by
 * the distance their straight check reaches, applies four random swaps to the
 * ranking and writes the first entry to destination.
 */
void x1_Check_Octpus(float length, float radius, const Vector4 *origin, Vector4 *destination, int count_argument,
                     int map_index, int excluded_actors, int territory) {
    short count = (short)count_argument;
    Vector4 sample;
    Vector4 checked[GET_OCTPUS_DIRECTIONS];
    float distance[GET_OCTPUS_DIRECTIONS];
    signed char used[GET_OCTPUS_DIRECTIONS];
    short ranked[GET_OCTPUS_DIRECTIONS];
    short iteration;

    iteration = 0;
    if (count > 0) {
        float full_turn = 6.2831855f;
        float direction_count = count;
        do {
            float angle = (float)iteration;
            angle *= full_turn;
            angle = zgs_console_div(angle, direction_count);
            sample.x = origin->x + sinf(angle) * length;
            sample.y = origin->y;
            sample.z = origin->z + cosf(angle) * length;
            sample.w = 0.0f;
            x1_Check_Straight(origin, &sample, 16, (x1_u64 *)&checked[iteration], radius, map_index, excluded_actors,
                              (short)territory);
            distance[iteration] = x1_Get_Distance(origin, &checked[iteration]);
            used[iteration] = 0;
            iteration++;
        } while (iteration < count);
    }
    for (iteration = 0; iteration < count; iteration++) {
        short direction;
        short best = -1;
        float farthest = -1.0f;
        for (direction = 0; direction < count; direction++) {
            if (farthest < distance[direction] && used[direction] == 0) {
                farthest = distance[direction];
                best = direction;
            }
        }
        ranked[iteration] = best;
        used[best] = 1;
    }
    for (iteration = 0; iteration < 4; iteration++) {
        short first = x1_xglSRand() % count;
        short second = x1_xglSRand() % count;
        short temporary = ranked[first];
        ranked[first] = ranked[second];
        ranked[second] = temporary;
    }
    *destination = checked[ranked[0]];
}

/*
 * Searches the count wall slots around the circle, alternating outward from
 * angle, and returns the angle of the first free slot (wall_flags entry 0).
 * Returns 0 when no slot is free.
 */
float x1_Get_WallSpace(int unused, const signed char *wall_flags, short count, float angle) {
    int signed_count = count;
    float count_as_float = (float)signed_count;
    int half_count = count / 2;
    short checked = 0;
    short selected = 0;
    short x1_start = (short)(int)(zgs_console_div(angle, zgs_console_div(x1_wallFullTurnRadians, count_as_float)) +
                                  (float)half_count);

    if (half_count > 0) {
        short steps = half_count;
        int forward = x1_start + steps;
        int backward = x1_start + signed_count + steps;
        do {
            if (wall_flags[forward % signed_count] == 0) {
                selected = (short)(forward % signed_count);
                break;
            }
            forward++;
            if (wall_flags[backward % signed_count] == 0) {
                selected = (short)(backward % signed_count);
                break;
            }
            backward--;
            checked++;
        } while (checked < steps);
    }
    return (float)selected * zgs_console_div(x1_wallAngleStep, count_as_float);
}

/*
 * Writes a point length units from source toward destination in the xz plane. An enemy that
 * has reached its step limit stands on it: the distance is 0, the console's 1 / 0 is the
 * largest float and its products with the zero steps are 0, so the step is 0. IEEE would give
 * infinity and then NaN, which reached the enemy's position.
 */
void x1_Get_One_Step(float length, const Vector4 *source, const Vector4 *destination, Vector4 *output) {
    float x_step = destination->x - source->x;
    float z_step = destination->z - source->z;
    float inverse_distance = zgs_console_div(1.0f, x1_Get_Distance(source, destination));

    output->x = zgs_console_mul(zgs_console_mul(x_step, inverse_distance), length);
    output->y = 0.0f;
    output->z = zgs_console_mul(zgs_console_mul(z_step, inverse_distance), length);
    output->w = 1.0f;
}

/*
 * Walks from start toward end in steps and stops before the first sample blocked
 * by a map unit, the territory or an actor. Writes the last clear point to
 * destination and returns its step index.
 */
int x1_Check_Straight(const Vector4 *x1_start, const Vector4 *end, short steps, x1_u64 *destination, float radius,
                      int map_index, int excluded_actors, int territory) {
    Vector4 current;
    Vector4 previous;
    Vector4 intersection;
    short territory_index = (short)territory;
    short step;
    __builtin_memcpy(&previous, x1_start, sizeof(previous));

    if (x1_Check_Undu(x1_start, end, map_index, &intersection, 1, 0, 0x10) == 0) {
        __builtin_memcpy(destination, &intersection, sizeof(intersection));
        return 0;
    }
    step = 0;
    if (steps >= 0) {
        float step_count = (float)steps;
        do {
            current.x = x1_start->x + zgs_console_div((end->x - x1_start->x) * (float)step, step_count);
            current.y = x1_start->y + zgs_console_div((end->y - x1_start->y) * (float)step, step_count);
            current.z = x1_start->z + zgs_console_div((end->z - x1_start->z) * (float)step, step_count);
            if ((territory_index != 0 &&
                 x1_Get_Attr(&current, map_index, 0x10) != x1_EneTerritoryID[territory_index]) ||
                x1_HitCheckMapUnitPosSize(&current, radius) != -1 ||
                x1_Check_Actor((const Vector4 *)&current, (short)excluded_actors) == 1) {
                __builtin_memcpy(destination, &previous, sizeof(previous));
                return (short)(step - 1);
            }
            __builtin_memcpy(&previous, &current, sizeof(current));
            step++;
        } while (step <= steps);
    }
    __builtin_memcpy(destination, end, sizeof(*end));
    return steps;
}

/*
 * Walks count segments from start toward end on map_index. Stops before a sample
 * with no ground or a map unit in the way. Writes the last clear point to
 * destination (end when none is blocked) and returns its index.
 */
int x1_Check_Straight_ID(const Vector4 *x1_start, const Vector4 *end, short count, Vector4 *destination,
                         int map_index) {
    Vector4 current;
    Vector4 previous;
    short checked = 0;
    int signed_count = count;

    x1_UnduTemp.header = x1_UnduDataGetHeader(map_index, GET_UNDU_HEADER_BY_INDEX);
    previous.x = x1_start->x;
    previous.y = x1_start->y;
    previous.z = x1_start->z;
    if (signed_count >= 0) {
        float count_as_float = (float)signed_count;
        do {
            float step = (float)checked;
            current.x = x1_start->x + zgs_console_div((end->x - x1_start->x) * step, count_as_float);
            current.y = x1_start->y + zgs_console_div((end->y - x1_start->y) * step, count_as_float);
            current.z = x1_start->z + zgs_console_div((end->z - x1_start->z) * step, count_as_float);
            if (x1_UnduCheck(&current, 0, &x1_UnduTemp) == GROUND_HEIGHT_NONE ||
                x1_HitCheckMapUnitPos(&current) != -1) {
                destination->x = previous.x;
                destination->y = previous.y;
                destination->z = previous.z;
                return (short)(checked - 1);
            }
            checked++;
            previous.x = current.x;
            previous.y = current.y;
            previous.z = current.z;
        } while (checked <= signed_count);
    }
    destination->x = end->x;
    destination->y = end->y;
    destination->z = end->z;
    return signed_count;
}

float x1_Get_Distance(const Vector4 *first, const Vector4 *second) {
    float first_x = first->x;
    float first_z = first->z;

    return __builtin_sqrtf((second->x - first_x) * (second->x - first_x) +
                           (second->z - first_z) * (second->z - first_z));
}

float x1_Get_Distance3D(const Vector4 *first, const Vector4 *second) {
    float first_x = first->x;
    float first_y = first->y;
    float first_z = first->z;

    return __builtin_sqrtf((second->x - first_x) * (second->x - first_x) +
                           (second->y - first_y) * (second->y - first_y) +
                           (second->z - first_z) * (second->z - first_z));
}

float x1_Get_Angle(const Vector4 *first, const Vector4 *second) {
    return atan2f(second->x - first->x, second->z - first->z);
}

/*
 * Returns 1 when angle lies between rangeStart and rangeEnd. Both ends are
 * wrapped into [-pi, pi), and a range that starts above its end wraps through pi.
 */
int x1_Check_Angle(float angle, float rangeStart, float rangeEnd) {
    rangeStart = x1_Get_Decimal_Surplus_for_Radius(rangeStart);
    rangeEnd = x1_Get_Decimal_Surplus_for_Radius(rangeEnd);
    angle = x1_Get_Decimal_Surplus_for_Radius(angle);

    if (rangeStart <= rangeEnd) {
        if (rangeStart <= angle && angle <= rangeEnd) {
            return 1;
        }
        return 0;
    }
    if (rangeStart <= angle || angle <= rangeEnd) {
        return 1;
    }
    return 0;
}

/* Returns the angle from first to second minus reference, wrapped into [-pi, pi]. */
float x1_Get_Angle_Relative(const Vector4 *first, const Vector4 *second, float reference) {
    float relative = x1_Get_Angle(first, second) - reference;

    if (relative < -3.1415927f)
        relative += 6.2831855f;
    if (3.1415927f < relative)
        relative -= 6.2831855f;
    return relative;
}

/* Returns 1 when segment first_start-first_end crosses segment second_start-second_end. */
int x1_Check_CrossingOver(const Vector4 *first_start, const Vector4 *first_end, const Vector4 *second_start,
                          const Vector4 *second_end) {
    int first_start_side = x1_CheckPointLine(first_start, first_end, second_start);
    int first_end_side = x1_CheckPointLine(first_start, first_end, second_end);

    if (first_start_side != first_end_side) {
        int second_start_side = x1_CheckPointLine(second_start, second_end, first_start);
        int second_end_side = x1_CheckPointLine(second_start, second_end, first_end);

        if (second_start_side != second_end_side)
            return 1;
    }
    return 0;
}

/*
 * Returns 1 when target is within radius of origin and inside the fan of
 * fan_width_degrees centered on facing. Unless map_index is -1, a clear map path
 * from origin to target is also required.
 */
int x1_Check_InsideFan(float facing, float radius, float fan_width_degrees, float crossing_radius,
                       const Vector4 *origin, const Vector4 *target, int map_index) {
    Vector4 intersection;
    float angle;
    float half_width;

    if (radius < x1_Get_Distance3D(origin, target)) {
        return 0;
    }
    angle = x1_Get_Angle(origin, target);
    half_width = fan_width_degrees / 180.0f * x1_getPi * 0.5f;
    if (x1_Check_Angle(angle, facing - half_width, facing + half_width) == 0) {
        return 0;
    }
    if (map_index == -1) {
        return 1;
    }
    if (x1_Check_Undu(origin, target, map_index, &intersection, 1, 0, 0x400) == 0) {
        return 0;
    }
    if (x1_fanMinDistance <= x1_Get_Distance(target, &intersection)) {
        return 0;
    }
    if (x1_fanHeightTolerance <= __builtin_fabsf(target->y - intersection.y)) {
        return 0;
    }
    if (x1_fanMaxHeightDelta < __builtin_fabsf(origin->y - target->y)) {
        return 0;
    }
    return x1_CrossPointUwamono(origin, target, crossing_radius, &intersection) != 1;
}

/* Returns 1 when target is within radius of origin and inside the fan of fanWidthDegrees around facing. */
int x1_Check_InsideFan_Wooo(const Vector4 *origin, const Vector4 *target, float facing, float radius,
                            float fanWidthDegrees) {
    int inside = 0;

    if (!(radius < x1_Get_Distance3D(origin, target))) {
        float angle = x1_Get_Angle(origin, target);
        float halfWidth = (fanWidthDegrees / 180.0f) * 3.1415927f * 0.5f;

        inside = x1_Check_Angle(angle, facing - halfWidth, facing + halfWidth) != 0;
    }
    return inside;
}

/*
 * Steps the angle current toward target along the shorter arc by 1/speed of the
 * remaining difference, and returns the result wrapped into [-pi, pi].
 */
float x1_Get_Cursol_by_Reduce_Speed_Angle_Loop(float current, float target, float speed) {
    float x1_cursor;

    if (current == target)
        return current;
    /* The difference is computed first. The same variable then holds the adjusted position. */
    x1_cursor = target - current;
    /* __builtin_fabsf keeps the absolute value inline instead of calling fabsf. */
    if (__builtin_fabsf(x1_cursor) < 3.1415927f)
        x1_cursor = current + zgs_console_div(x1_cursor, speed);
    else if (x1_cursor < -3.1415927f)
        x1_cursor = current + zgs_console_div(x1_cursor + 6.2831855f, speed);
    else
        x1_cursor = current - zgs_console_div(6.2831855f - x1_cursor, speed);
    if (x1_cursor <= -3.1415927f)
        x1_cursor += 6.2831855f;
    if (3.1415927f <= x1_cursor)
        x1_cursor -= 6.2831855f;
    return x1_cursor;
}

/*
 * Writes a point near origin to destination: origin itself when UnduCheck finds
 * ground there, otherwise the nearest of eight points 2 units around it, probed
 * on map 772.
 */
void x1_Get_EnemyIDPos(const Vector4 *origin, Vector4 *destination) {
    Vector4 sample;
    Vector4 checked;
    Vector4 intersection;
    short index = 0;
    float nearest = 1000.0f;
    int debugColor[4]; /* RGBA. Written but never read in the release build */

    *destination = *origin;
    x1_UnduParamInit(&x1_UnduTemp);
    x1_UnduTemp.queryFlags = 0;
    x1_UnduTemp.attrMask = 3;
    debugColor[0] = 255;
    debugColor[1] = 127;
    debugColor[2] = 0;
    debugColor[3] = 128;
    x1_UnduTemp.header = x1_UnduDataGetHeader(772, GET_UNDU_HEADER_BY_INDEX);
    if (x1_UnduCheck(origin, 0, &x1_UnduTemp) != GROUND_HEIGHT_NONE) {
        destination->x = origin->x;
        destination->y = origin->y;
        destination->z = origin->z;
    } else {
        for (; index < 8; index++) {
            float angle = (float)index * 6.2831855f * 0.125f;
            float distance;
            sample.x = origin->x + 2.0f * sinf(angle);
            sample.y = origin->y;
            sample.z = origin->z + 2.0f * cosf(angle);
            sample.w = 1.0f;
            x1_Check_Undu(&sample, origin, 772, &checked, 1, 0, 0);
            x1_CrossPointUwamono(&sample, origin, 1.0f, &intersection);
            distance = x1_Get_Distance(origin, &checked);
            if (distance != 0.0f && distance < nearest) {
                nearest = distance;
                destination->x = checked.x;
                destination->y = checked.y;
                destination->z = checked.z;
            }
        }
    }
    destination->w = 1.0f;
}

float x1_Get_Multi_Max_Under(float value, float step, float maximum) {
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

/* The collision data header of the player's actor, which map 0 stands for. */
static LayoutHeader *player_data_header(void) {
    return x1_GameLoopState.controlled_actor->data_header;
}

/*
 * Runs a height query at position into param with attrMask (bit 0x800 always
 * set) and returns its result. Map 0 uses the player's data header. Other maps
 * look up their header by index.
 */
float x1_Get_HeightAttr(const Vector4 *position, int mapIndex, int attrMask, UnduParam *param) {
    x1_UnduParamInit(param);
    param->attrMask = (short)(attrMask | 0x800);
    param->queryFlags = 0;
    if (mapIndex == 0) {
        param->header = player_data_header();
    } else {
        param->header = x1_UnduDataGetHeader(mapIndex, GET_UNDU_HEADER_BY_INDEX);
    }
    return x1_UnduCheck(position, 0, param);
}

/* Runs the height query at position into UnduTest, with the header choice of Get_HeightAttr, and
 * returns its result. */
float x1_Get_Height(const Vector4 *position, int mapIndex, int attrMask) {
    x1_UnduParamInit(&x1_UnduTest);
    x1_UnduTest.queryFlags = 0;
    x1_UnduTest.attrMask = (short)(attrMask | 0x800);
    if (mapIndex == 0) {
        x1_UnduTest.header = player_data_header();
    } else {
        x1_UnduTest.header = x1_UnduDataGetHeader(mapIndex, GET_UNDU_HEADER_BY_INDEX);
    }
    return x1_UnduCheck(position, 0, &x1_UnduTest);
}

/* Returns the attribute at position on mapIndex. AttrMask always gets bit 0x800 set. */
int x1_Get_Attr(const Vector4 *position, int mapIndex, int attrMask) {
    x1_UnduParamInit(&x1_UnduTest);
    x1_UnduTest.queryFlags = 0;
    x1_UnduTest.attrMask = (short)(attrMask | 0x800);
    if (mapIndex == 0) {
        x1_UnduTest.header = player_data_header();
    } else {
        x1_UnduTest.header = x1_UnduDataGetHeader(mapIndex, GET_UNDU_HEADER_BY_INDEX);
    }
    x1_UnduCheck(position, 0, &x1_UnduTest);
    return (int)x1_UnduTest.attribute;
}

/* Like Get_Attr, but attrMask is used without the 0x800 bit. */
int x1_Get_Attr_NU(const Vector4 *position, int mapIndex, int attrMask) {
    x1_UnduParamInit(&x1_UnduTest);
    x1_UnduTest.queryFlags = 0;
    x1_UnduTest.attrMask = (short)attrMask;
    if (mapIndex == 0) {
        x1_UnduTest.header = player_data_header();
    } else {
        x1_UnduTest.header = x1_UnduDataGetHeader(mapIndex, GET_UNDU_HEADER_BY_INDEX);
    }
    x1_UnduCheck(position, 0, &x1_UnduTest);
    return (int)x1_UnduTest.attribute;
}

/*
 * Traces from start toward end on map_index. Writes the point reached to
 * destination and returns 1 when it lands within tolerance of end.
 */
int x1_Check_Undu(const Vector4 *x1_start, const Vector4 *end, int map_index, Vector4 *destination, int query_mode,
                  int excluded_units, int flags) {
    Vector4 delta;

    x1_UnduParamInit(&x1_UnduTest);
    x1_UnduTest.queryFlags = 0;
    x1_UnduTest.attrMask = (short)(flags | 0x813);
    if (map_index == 0) {
        x1_UnduTest.header = player_data_header();
    } else {
        x1_UnduTest.header = x1_UnduDataGetHeader(map_index, GET_UNDU_HEADER_BY_INDEX);
    }
    delta.x = end->x - x1_start->x;
    delta.y = end->y - x1_start->y;
    delta.z = end->z - x1_start->z;
    delta.w = 1.0f;
    *destination = *x1_start;
    x1_UnduTest.query_mode = query_mode;
    x1_UnduTest.excluded_units = excluded_units;
    x1_UnduCheck(destination, &delta, &x1_UnduTest);
    return x1_Get_Distance3D(end, destination) <= x1_unduDistanceTolerance;
}

int x1_Get_Rnd(int min, int max) {
    return min + x1_xglSRand() % (max - min + 1);
}

void x1_BSpline_Init(Vector4 *destination, const Vector3 *source) {
    short i;

    for (i = 0; i < 4; i++) {
        destination[i].x = source->x;
        destination[i].y = source->y;
        destination[i].z = source->z;
        destination[i].w = 1.0f;
    }
}

/* Stores source as control point (frame / period + offset) modulo count, with w set to 1. */
void x1_BSpline_Add(short frame, short count, short period, Vector4 *destination, const Vector3 *source, short offset) {
    unsigned short index;

    index = (frame / period + offset) % count;
    destination[index].x = source->x;
    destination[index].y = source->y;
    destination[index].z = source->z;
    destination[index].w = 1.0f;
}

/*
 * Evaluates the spline through four consecutive points at frame with the
 * DataSpline weights and writes the xyz result to destination.
 */
void x1_GetBSplineLoop(short frame, short count, int period_value, Vector4 *points, Vector4 *destination) {
    short period = period_value;
    unsigned short index = (frame / period) % count;
    unsigned short phase = (frame % period) * (GET_BSPLINE_PHASES / period);
    float first_weight = x1_DataSpline[(phase + GET_BSPLINE_WEIGHTS_OFFSET) / 2];
    float second_weight = x1_DataSpline[(phase + GET_BSPLINE_WEIGHTS_OFFSET + 2) / 2];
    float third_weight = x1_DataSpline[(phase + GET_BSPLINE_WEIGHTS_OFFSET + 4) / 2];
    float fourth_weight = x1_DataSpline[(phase + GET_BSPLINE_WEIGHTS_OFFSET + 6) / 2];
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

/*
 * Advances the actor's spline parameter by one step of its move speed and writes
 * the interpolated position to destination. The number of steps of the current
 * segment is kept in the enemy's hit_limit.
 */
void x1_GetBSplineLoopDummy(short frame, short count, short period, const Vector4 *points, Vector4 *destination,
                            const Actor *x1_actor) {
    int actor_number = x1_actor->number;
    int period_index = frame / period;
    unsigned short phase = frame % period;
    EnemyWorkEntry *state = &x1_enepc[actor_number];
    const EnemyParams *parameters = &x1_actor->enemy;
    int index = (unsigned short)(period_index % count);
    int next = index + 1;

    /* A move speed of 0 gives the console's largest float, and its conversion saturates to
     * 0x7fffffff, which the short keeps as -1. IEEE's infinity converted to 0x80000000 here,
     * kept as 0, which takes the branch below that holds the actor on the point. */
    state->hit_limit =
        zgs_console_to_int(zgs_console_div(x1_Get_Distance(&points[index], &points[next % count]), parameters->move_speed));
    if (phase >= state->hit_limit - 1) {
        state->spline_parameter = state->spline_parameter - state->spline_parameter % 128 + 128;
    } else {
        state->spline_parameter++;
    }
    state->spline_parameter %= period * count;
    {
        short segment_steps = state->hit_limit;
        if (segment_steps == 0) {
            destination->x = points[index].x;
            destination->y = points[index].y;
            destination->z = points[index].z;
        } else {
            int following = next % count;
            float phase_value = phase;
            float step_count = segment_steps;
            {
                float coordinate = points[index].x;
                coordinate += zgs_console_div((points[following].x - coordinate) * phase_value, step_count);
                destination->x = coordinate;
            }
            {
                float coordinate = points[index].y;
                coordinate += zgs_console_div((points[following].y - coordinate) * phase_value, step_count);
                destination->y = coordinate;
                coordinate = points[index].z;
                coordinate += zgs_console_div((points[following].z - coordinate) * phase_value, step_count);
                destination->z = coordinate;
            }
        }
    }
    destination->w = 1.0f;
}

/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
const float x1_wallFullTurnRadians = 6.2831854820251465f;

const float x1_wallAngleStep = 6.2831854820251465f;

const float x1_getPi = 3.1415927410125732f;

const float x1_fanMinDistance = 0.0099999997764825821f;

const float x1_fanHeightTolerance = 0.10000000149011612f;

const float x1_fanMaxHeightDelta = 3.2000000476837158f;

const float x1_unduDistanceTolerance = 0.05000000074505806f;

/* JP: ××
 * EN: XX */
const char x1_moveSquarePlaceholderText[8] = "\241\337\241\337";

/* JP: 予想
 * EN: Forecast */
const char x1_moveSquareForecastText[8] = "\315\275\301\333";

unsigned short *x1_DataSpline = 0;
