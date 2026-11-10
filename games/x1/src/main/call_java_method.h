/*
 * TU-local declarations of main/tu198 (src/main/call_java_method.c).
 */

#ifndef SRC_MAIN_CALL_JAVA_METHOD_H
#define SRC_MAIN_CALL_JAVA_METHOD_H

#include "main/Undulate.h"

#include "main/act_1.h"
#include "main/enemy_2.h"

/* The game loop state as far as this file reads it, the controlled actor and the flags, is
 * the view that the script files share (script.h). */
#include "script.h"

/*
 * The members of an entry of the enemy-work array `enepc` that the locator tests read. The
 * entry holds no addresses, so its offsets are the original ones (0x38b0 bytes per entry).
 */
typedef struct CallJavaEnemyWork {
    float locator_distance;
    u8 unmodeled_04[2];
    short locator_start_frame;
    short locator_end_frame;
    u8 unmodeled_0a[0x44 - 0x0a];
    short locator_current_frame;
    u8 unmodeled_46[2];
    signed char locator_mode;
    u8 unmodeled_49[0x37b8 - 0x49];
    int kick_event_type;
    u8 unmodeled_37bc[0x37e4 - 0x37bc];
    short active_locator_index;
    u8 unmodeled_37e6[0x38b0 - 0x37e6];
} CallJavaEnemyWork;

extern EnemyWork x1_enepc[16];
_Static_assert(sizeof(CallJavaEnemyWork) == 0x38b0, "one entry of the enemy-work array");
extern ScriptGameLoopState x1_GameLoopState;

extern float x1_LocaterAngle[16];

extern short x1_EventID;
extern signed char x1_FlagExEvent;
extern const char callJavaMethodStringBase[];

/* from src/math/main/correction13-main-002d6668-allocation-2125441c2df4/form-4/candidate.c (unit math-correction13-4,
 * function Get_LocaterType @ 0x002d6668) */
char x1_Get_LocaterType(short locator_index);

/* from src/math/main/correction13-main-002d6668-allocation-2125441c2df4/form-4/candidate.c (unit math-correction13-4,
 * function Get_LocaterType_Angle @ 0x002d6748) */
char x1_Get_LocaterType_Angle(float angle);

#endif /* SRC_MAIN_CALL_JAVA_METHOD_H */
