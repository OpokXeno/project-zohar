#ifndef ENEMY_1_H
#define ENEMY_1_H

#include "common.h"
#include "shared.h"
#include "main/enemy_1.h"
#include "main/act_1.h"
#include "main/Undulate.h"
#include "main/act_2.h"
#include "main/check.h"
#include "main/init_drill.h"
#include "main/init_uwamono_sys.h"
#include "main/pause_menu_page_enemy.h"
#include "main/pause_menu_page_uwamono.h"
#include "main/sef.h"
#include "main/xgl_2.h"
#include "main/xgl_font.h"
#include "main/xgl_sound.h"

typedef struct EnemyPreset {
    float route_step_length;
    float chase_distance;
    float value_c8;
    float chase_speed;
    float sight_angle;
    float sight_distance;
    float hearing_distance;
    float body_radius;
    float value_108;
    unsigned short value_d8;
    unsigned short pause_interval;
    unsigned short value_dc;
    unsigned short threat_interval;
    unsigned short value_2c;
    unsigned char move_kind;
    unsigned char unmodeled_2f;
    unsigned short chase_frame_limit;
    unsigned short initial_motion_id;
    float locator_distance;
    unsigned short locator_start_frame;
    unsigned short locator_end_frame;
    int state_flags;
    float value_3858;
    unsigned char unmodeled_44[0xc];
} EnemyPreset;

typedef struct EnemyMarkSet {
    void *none;
    void *exclamation;
    void *question;
    void *sphere;
} EnemyMarkSet;

typedef struct EnemyMapUnit {
    unsigned char unmodeled_000[0x300];
} EnemyMapUnit;

typedef struct EnemyGameLoopState {
    unsigned char unmodeled_00[4];
    struct Actor *player;
    unsigned char unmodeled_08[0x29f8c];
    short encount_reset;
    unsigned char unmodeled_29f96[0x9a];
} EnemyGameLoopState;

typedef struct EnemyResourceRecord {
    void *motion;
    unsigned char unmodeled_04[0xc];
} EnemyResourceRecord;

typedef struct EnemyPadView {
    unsigned char unmodeled_00[0x28];
    unsigned short held;
    unsigned short pressed;
} EnemyPadView;

extern EnemyMapUnit x1_MapUnit[64];
extern x1_s64 x1_EneTerritoryID[20];
/* Head of the actor records as the functions that index actor[] directly
 * read it. Measured: GCC 2.96 gives their position accesses alias set 0 (the
 * original overlays the position vector with a float array and a doubleword
 * pair), which the canonical Actor.position (a plain vector shared with
 * other matched objects) cannot reproduce, so this TU indexes the array
 * through this view and hands Actor pointers to the rest. */
typedef struct EnemyActorHead {
    u32 flags;
    unsigned char unmodeled_04[0x0c];
    union {
        AlignedVector4 position;
        DoublewordVector4 position_pair;
        float position_f[4];
    };
    unsigned char unmodeled_20[0x62];
    unsigned char kind;
    unsigned char unmodeled_83[3];
    short inUseId;
    unsigned char unmodeled_88[0x9e4 - 0x88];
    float target_angle;
    float body_radius;
    unsigned char unmodeled_9ec[0xa70 - 0x9ec];
} EnemyActorHead;

extern EnemyActorHead x1_actor[64];
extern EnemyWorkEntry x1_enepc[16];
extern EnemyGameLoopState x1_GameLoopState;
extern unsigned short CoolDown_0;
extern unsigned short CoolDown_1;
extern const float ESCAPE_RESET_DISTANCE;
extern const float ESCAPE_SPEED;
extern const float ROUTE_CHASE_RESET_DISTANCE;
extern const float ROUTE_CHASE_SPEED;
extern const char x1_witnessedText[];
extern const char x1_fieldObjectText[];
extern const char x1_newText[];
extern const char x1_goStraightText[];
extern const char x1_addText[];
extern EnemyPreset *x1_AdrsEnemy;
extern EnemyResourceRecord x1_GameResource[128];
extern const char x1_finalInitMethodName[];
extern EnemyPadView x1_PadData;
extern short x1_EfTab_Code[];
extern short x1_EfTab_Intr[];
extern float x1_EfTab_Scal[];
extern const char x1_animTimeFormat[];
extern const char x1_animStartFormat[];
extern const char x1_animFinalFormat[];
extern const char x1_animSpeedFormat[];
extern const char x1_animNumberFormat[];
extern const char x1_animBlendFormat[];
extern float ROUTE_NEAR_LOOKBACK_DISTANCE;
extern float ROUTE_HALF_TURN_RADIANS;
extern float ROUTE_DIRECTION_FULL_TURN;
extern const float ROUTE_FAR_LOOKBACK_DISTANCE;
extern float ROUTE_RANDOM_HALF_TURN_RADIANS;
extern float ROUTE_RETREAT_FULL_TURN;
extern const float ENEMY_DRIFT_DAMPING;

float x1_Get_Angle(const Vector4 *from, const Vector4 *to);
float sinf(float x);
float cosf(float x);
int x1_TM_Check_Move(Actor *self);
void x1_Set_Spline_By_Route(Actor *x1_actor, int route);
void x1_Set_Spline_By_Random();
void x1_BSpline_Init(Vector4 *points, const Vector4 *origin, float angle);
int x1_Get_Rnd(int low, int high);

int x1_Check_MoveSquare(float radius, const Vector4 *to, const Vector4 *from, Vector4 *square, int map_index);

void x1_TM_Check_Move_at_GoBack(Actor *x1_actor);
int x1_Get_Attr(const Vector4 *position, int map_index, int attr_mask);

int x1_Check_Undu(Vector4 *x1_start, Vector4 *end, int map_index, Vector4 *hit, int a, int b, int attr_mask);

int x1_CheckBrokenMapUnit(EnemyMapUnit *unit);
int x1_CrossCheckMapUnit(const Vector4 *from, const Vector4 *to);
void x1_SendBrokenSignal(EnemyMapUnit *unit);
void x1_Check_Encount(Actor *x1_actor, int enable, signed char command);

unsigned char x1_TM_Enemy_Move_Step(int actor_number, Vector4 *step_limit, float goback_x);

float x1_Get_Distance(const Vector4 *from, const Vector4 *to);
float x1_Get_Height(const Vector4 *position, int map_index, int attr_mask);

void x1_Get_Point_By_AngleLength(const Vector4 *origin, Vector4 *point, float angle, float length);

void x1_GetBSplineLoop(short parameter, short point_count, int stride, Vector4 *points, Vector4 *result);

short x1_Get_DefaultMotion(Actor *x1_actor, int mode);
void x1_Set_Motion(Actor *x1_actor, short motion, int mode);
void x1_Enemy_ActionReady(Actor *x1_actor, int action);
void x1_Homing_Search(Actor *x1_actor);
void *x1_sefDeleteEffectCf(void *effect);
void x1_Homing_Add(unsigned char number, float x, float y, float z, short value);
void x1_CallMethod_I(const char *method, int value);
void x1_UnduParamInit(void *undulation);

float x1_UnduCheck(const Vector4 *position, void *velocity, void *undulation);

void x1_GameIdLightSet(Actor *x1_actor, void *query);
void x1_ACT_updateSequence(Actor *x1_actor);
void x1_Actor_LookAt(Actor *x1_actor);
void x1_Check_Locater(Actor *x1_actor);
void x1_Script_Action(Actor *x1_actor);
void x1_Get_EnemyIDPos(const Vector4 *origin, Vector4 *destination);
void x1_Start_Enemy_Command(Actor *x1_actor);

int x1_Check_InsideFan(float facing, float radius, float fan_width_degrees, float crossing_radius, const Vector4 *origin,
                    const Vector4 *target, int map_index);

int x1_Check_InsideFan_Wooo(float facing, float radius, float fan_width_degrees, float crossing_radius,
                         const Vector4 *origin, const Vector4 *target, int map_index);

void x1_Check_Discovery(Actor *x1_actor);
void x1_Sound_FootStep(Actor *x1_actor);
int x1_RES_GetEnemySeType(short sound_effect_id);
int x1_RES_GetEnemySeBank(short sound_effect_id);
int x1_SCRIPT_getCfTime(void);
void x1_Move_BeltConveyer(Actor *x1_actor);

float x1_Get_Cursol_by_Reduce_Speed_Angle_Loop(float current, float target, float speed);

void x1_Disp_EnemyMark(Actor *x1_actor);
void x1_Enemy_Init(Actor *self);
void x1_Enemy_Pause(Actor *x1_actor);
void x1_Enemy_Threat(Actor *x1_actor);
void x1_Enemy_Route(Actor *self);
void x1_Enemy_Found(Actor *x1_actor);
void x1_Enemy_Chase(Actor *self);
void x1_Enemy_Tentacle(Actor *self);
void x1_Enemy_Stiff(Actor *x1_actor);
void x1_Enemy_Unique(Actor *x1_actor);
void x1_Enemy_Damage_Explosion(Actor *x1_actor);
void x1_Enemy_Damage_Electric(Actor *x1_actor);
void x1_Enemy_Damage_Seal(Actor *x1_actor);
void x1_Enemy_Escape(Actor *x1_actor);
void x1_Enemy_Route_Chase(Actor *self);

void x1_GetBSplineLoopDummy(short parameter, short point_count, int stride, Vector4 *points, Vector4 *result,
                         Actor *x1_actor);

void x1_Check_Wall(float scale, float radius, const Vector4 *origin, signed char directions[16], int status_count,
                int map_index, unsigned char number, int territory);

short x1_Check_Straight(float radius, const Vector4 *from, const Vector4 *to, int mask, Vector4 *hit, int map_index,
                     int number, int territory);

void x1_BSpline_Add(short parameter, short point_count, short stride, Vector4 *points, const Vector4 *point, short offset);

void x1_Get_One_Step(float length, const Vector4 *source, const Vector4 *destination, float *output);

float atan2f(float y, float x);

#endif
