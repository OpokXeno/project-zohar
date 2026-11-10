#ifndef ENEMY_1_H
#define ENEMY_1_H

#include "common.h"
#include "shared.h"
#include "main/enemy_1.h"
#include "main/act_1.h"
#include "main/Undulate.h"
#include "main/act_2.h"
#include "main/check.h"
#include "main/exm_2.h"
#include "main/game_id_light_set.h"
#include "main/game_loop_state.h"
#include "main/get.h"
#include "main/init_drill.h"
#include "main/init_uwamono_sys.h"
#include "main/pause_menu_page_enemy.h"
#include "main/pause_menu_page_uwamono.h"
#include "main/res_get_path.h"
#include "main/script.h"
#include "main/sef.h"
#include "main/set_motion.h"
#include "main/enemy_3.h"
#include "main/xgl_2.h"
#include "main/xgl_pad.h"
#include "main/xgl_font.h"
#include "main/xgl_sound.h"

/* The marker models Disp_EnemyMark collects. */
typedef struct EnemyMarkSet {
    void *none;
    void *exclamation;
    void *question;
    void *sphere;
} EnemyMarkSet;

extern Actor x1_actor[ACTOR_COUNT];
extern EnemyWorkEntry x1_enepc[ENEMY_COUNT];
extern MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];
extern GameResourceEntry x1_GameResource[GAME_RESOURCE_COUNT];
extern x1_s64 x1_EneTerritoryID[20];
extern EnemyPreset *x1_AdrsEnemy;
extern XglPadRecord x1_PadData[2];

/* Functions of main/set_motion.c. */
void x1_Set_Spline_By_Route(Actor *x1_actor, short route_offset);
void x1_Set_Spline_By_Random(Actor *x1_actor);
void x1_Script_Action(Actor *x1_actor);
void x1_Sound_FootStep(Actor *x1_actor);
void x1_Move_BeltConveyer(Actor *x1_actor);

/* Functions of main/get.c. */
void x1_GetBSplineLoop(short frame, short count, int period_value, Vector4 *points, Vector4 *destination);
void x1_GetBSplineLoopDummy(short frame, short count, short period, const Vector4 *points, Vector4 *destination,
                            const Actor *x1_actor);
int x1_Check_MoveSquare(const Vector4 *first, const Vector4 *second, Vector4 *destination, int map_index,
                        float radius);
int x1_Check_InsideFan(float facing, float radius, float fan_width_degrees, float crossing_radius,
                       const Vector4 *origin, const Vector4 *target, int map_index);
void x1_BSpline_Init(Vector4 *destination, const Vector3 *source);

/* Functions of main/init_uwamono_sys.c: the map unit at a point or on a segment
 * (-1 for none), and the break of a breakable unit. */
int x1_CrossCheckMapUnit(Vector4 *from, Vector4 *to);
int x1_CheckBrokenMapUnit(MapUnitRecord *unit);
void x1_SendBrokenSignal(MapUnitRecord *unit);

/* Other translation units. */
void x1_Check_Locater(Actor *x1_actor);
void x1_ACT_updateSequence(Actor *x1_actor);
void x1_sefDeleteEffectCf(SchedulerState *scheduler);
void x1_UnduParamInit(UnduParam *query);
float x1_UnduCheck(float *sample, void *output, UnduParam *query);

/* Functions of this translation unit used before their definition. */
int x1_TM_Check_Move(Actor *self);
unsigned char x1_TM_Enemy_Move_Step(int actor_number, Vector4 *step_limit, float speed);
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
void x1_Start_Enemy_Command(Actor *x1_actor);

#endif
