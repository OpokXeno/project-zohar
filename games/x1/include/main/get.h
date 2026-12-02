#ifndef INCLUDE_MAIN_GET_H
#define INCLUDE_MAIN_GET_H

#include "shared.h"

typedef struct Vector3 {
    float x, y, z;
} Vector3;

int x1_Get_Rnd(int min, int max);
int x1_Check_Angle(float angle, float rangeStart, float rangeEnd);

float x1_Get_Angle_Relative(const Vector4 *first, const Vector4 *second, float reference);

/* Functions and data used by other translation units. */
extern unsigned short *x1_DataSpline;
void x1_Get_Point_By_AngleLength(const Vector4 *source, Vector4 *destination, float angle, float length);
float x1_Get_Distance(const Vector4 *first, const Vector4 *second);
int x1_Check_CrossingOver(const Vector4 *first_start, const Vector4 *first_end, const Vector4 *second_start,
                       const Vector4 *second_end);
float x1_Get_Angle(const Vector4 *first, const Vector4 *second);
int x1_Get_Attr(const Vector4 *position, int mapIndex, int attrMask);
int x1_Check_Undu(const Vector4 *x1_start, const Vector4 *end, int map_index, Vector4 *destination, int query_mode,
               int excluded_units, int flags);
float x1_Get_Height(const Vector4 *position, int mapIndex, int attrMask);
void x1_Get_EnemyIDPos(const Vector4 *origin, Vector4 *destination);
/*
 * Returns 1 when target is within radius of origin and inside the fan of fan_width_degrees centered on facing; unless
 * map_index is -1 a clear map path is also required. The four floats come first: on the PS2 (MIPS EABI) floats and
 * pointers used separate registers, so callers that put them in another order still worked there, but not on x64.
 */
int x1_Check_InsideFan(float facing, float radius, float fan_width_degrees, float crossing_radius,
                       const Vector4 *origin, const Vector4 *target, int map_index);
int x1_Check_InsideFan_Wooo(const Vector4 *origin, const Vector4 *target, float facing, float radius,
                         float fanWidthDegrees);
float x1_Get_Cursol_by_Reduce_Speed_Angle_Loop(float current, float target, float speed);
void x1_Check_Wall(float distance_scale, float wall_parameter, const float *position, signed char *blocked,
                int count_argument, int map_index, u8 actor_number, int territory);
int x1_Check_Straight(const Vector4 *x1_start, const Vector4 *end, short steps, x1_u64 *destination, float radius,
                   int map_index, int excluded_actors, int territory);
void x1_BSpline_Add(short frame, short count, short period, Vector4 *destination, const Vector3 *source, short offset);
void x1_Get_One_Step(float length, const Vector4 *source, const Vector4 *destination, Vector4 *output);
float x1_Get_Decimal_Surplus_for_Radius(float angle);
float x1_Get_Distance3D(const Vector4 *first, const Vector4 *second);
void x1_Get_MiddlePoint(const float *x1_start, const float *following, short point_index, short point_count, float *result);
float x1_Get_Multi_Max_Under(float value, float step, float maximum);
int x1_Get_Attr_NU(const Vector4 *position, int mapIndex, int attrMask);

#endif /* INCLUDE_MAIN_GET_H */
