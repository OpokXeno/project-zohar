#include "common.h"
#include "shared.h"
#include "call_java_method.h"
#include "main/Undulate.h"
#include "main/get.h"
#include "main/pause_menu_page_uwamono.h"
#include "main/xgl_dma.h"

/*
 * Event locator kinds, named after their EventCheck_* handlers. The value is
 * also the method id Call_JavaMethod receives, and Get_LocaterType returns it
 * (or -1) for the locator's angle.
 */
enum {
    EVENT_LOCATOR_LINE_BUTTON = 1,
    EVENT_LOCATOR_LINE_TOUCH = 2,
    EVENT_LOCATOR_CIRCLE_BUTTON = 3,
    EVENT_LOCATOR_SQUARE_BUTTON_CENTER = 4,
    EVENT_LOCATOR_SQUARE_BUTTON = 5,
    EVENT_LOCATOR_SQUARE_TOUCH = 6
};

/* LocaterAngle holds one (min, max) angle pair per locator kind slot. */
#define EVENT_LOCATOR_ANGLE_COUNT 8

/* UnduDataGetHeader index of the locator points; each locator is a pair of consecutive headers. */
#define EVENT_LOCATOR_DATA_INDEX 0x207
#define EVENT_LOCATOR_HEADER_LIMIT 100

typedef struct EventLocatorFunctionData {
    unsigned char unmodeled_00[0x64];
    u32 locator_flags;
} EventLocatorFunctionData;

typedef struct EventLocatorFunctionActor {
    u32 flags;
    void (*update)(struct EventLocatorFunctionActor *x1_actor);
    void (*draw)(struct EventLocatorFunctionActor *x1_actor);
    u32 quadword_alignment_gap;
    Vector4 position;
    Vector4 previous_position;
    Vector4 velocity;
    Vector4 acceleration;
    Vector4 rotation;
    Vector4 scale;
    Vector4 global_position;
    u8 number;
    u8 unmodeled_81[0xc0 - 0x81];
    EventLocatorFunctionData event_data;
    u8 unmodeled_128[0x9e8 - 0x128];
    float interaction_radius;
} EventLocatorFunctionActor;

typedef struct InsideActor {
    u32 flags;
    void (*update)(struct InsideActor *);
    void (*draw)(struct InsideActor *);
    u32 quadword_alignment_gap;
    DoublewordAlignedVector4 position;
    Vector4 previous_position;
    Vector4 velocity;
    Vector4 acceleration;
    Vector4 rotation;
    Vector4 scale;
    unsigned char unmodeled_70[0x80 - 0x70];
    unsigned char number;
    unsigned char unmodeled_81[0x9e8 - 0x81];
    float interaction_radius;
} InsideActor;

void x1_CallMethod_II(const char *method_name, int event_type, int event_id);

extern void x1_Call_JavaMethod(void *x1_actor, int method_id);

extern int x1_Check_InsideID(void *x1_actor, LayoutHeader *first, LayoutHeader *second);

/* Defined in another TU. Called with the actor's position, the first locator header, -1, the actor's rotation.y, the 50
 * and 60 degree bounds, and the actor's interaction radius. */
extern int x1_Check_InsideFan(Vector4 *origin, LayoutHeader *target, int flag, float facing, float minDegrees,
                           float maxDegrees, float radius);

/*
 * Sends the KickEvent for the actor's enemy record: event type 100 for the
 * active actor, otherwise the record's kick event type. `method_id` is not read.
 */
void x1_Call_JavaMethod(void *x1_actor, int method_id) {
    CallJavaActorPrefix *actor_record;
    CallJavaEnemyWork *enemy_work;
    (void)method_id;
    actor_record = x1_actor;
    enemy_work = &((CallJavaEnemyWork *)x1_enepc)[actor_record->number];
    if (x1_GameLoopState->active_actor == actor_record) {
        x1_CallMethod_II("KickEvent", 100, x1_EventID);
    } else {
        x1_CallMethod_II("KickEvent", enemy_work->kick_event_type, x1_EventID);
    }
    x1_FlagExEvent = 1;
}

void x1_EventCheck_Line_Button(void *x1_actor, LayoutHeader *first, LayoutHeader *second) {
    if ((x1_PadData.half_2a & 0x20) && (x1_Check_InsideID(x1_actor, first, second) != 0)) {
        x1_Call_JavaMethod(x1_actor, 1);
    }
}

void x1_EventCheck_Line_Touch(void *x1_actor, LayoutHeader *first, LayoutHeader *second) {
    if (x1_Check_InsideID(x1_actor, first, second) != 0) {
        x1_Call_JavaMethod(x1_actor, EVENT_LOCATOR_LINE_TOUCH);
    }
}

void x1_EventCheck_Circle_Button(void *x1_actor, LayoutHeader *first, LayoutHeader *second) {
    if ((x1_PadData.half_2a & PAD_CIRCLE) && (x1_Check_InsideID(x1_actor, first, second) != 0)) {
        x1_Call_JavaMethod(x1_actor, EVENT_LOCATOR_CIRCLE_BUTTON);
    }
}

void x1_EventCheck_Square_Button_Center(EventLocatorFunctionActor *x1_actor, LayoutHeader *first, LayoutHeader *second) {
    if ((x1_PadData.half_2a & PAD_CIRCLE) &&
        (x1_Check_InsideFan(&x1_actor->position, first, -1, x1_actor->rotation.y, 50.0f, 60.0f, x1_actor->interaction_radius) !=
         0) &&
        (x1_Check_InsideID(x1_actor, first, second) != 0)) {
        x1_Call_JavaMethod(x1_actor, EVENT_LOCATOR_SQUARE_BUTTON_CENTER);
    }
}

void x1_EventCheck_Square_Button(void *x1_actor, LayoutHeader *first, LayoutHeader *second) {
    if ((x1_PadData.half_2a & PAD_CIRCLE) && (x1_Check_InsideID(x1_actor, first, second) != 0)) {
        x1_Call_JavaMethod(x1_actor, EVENT_LOCATOR_SQUARE_BUTTON);
    }
}

void x1_EventCheck_Square_Touch(void *x1_actor, LayoutHeader *first, LayoutHeader *second) {
    if (x1_Check_InsideID(x1_actor, first, second) != 0) {
        x1_Call_JavaMethod(x1_actor, EVENT_LOCATOR_SQUARE_TOUCH);
    }
}

/*
 * Finds the first locator pair that contains the actor and dispatches to the
 * handler for its kind. The touch kinds fire when the actor enters a locator,
 * not again while it stays inside the same one.
 */
void x1_Check_Locater(EventLocatorFunctionActor *x1_actor) {
    EventLocatorFunctionActor *actor_record;
    CallJavaEnemyWork *enemy_work;
    EventLocatorFunctionData *event_data;
    LayoutHeader *first_header;
    LayoutHeader *second_header;
    short pair_index;
    int locator_type;

    first_header = 0;
    second_header = 0;
    actor_record = x1_actor;
    enemy_work = &((CallJavaEnemyWork *)x1_enepc)[actor_record->number];
    event_data = &actor_record->event_data;

    if ((x1_GameLoopState->flags & 0x400) != 0) {
        return;
    }
    if ((x1_FLAG_FRAME_60 != 0) && ((x1_PadData.half_28 & PAD_L3) != 0)) {
        return;
    }
    if ((event_data->locator_flags & 0x40000) == 0) {
        return;
    }

    /* Scan the locator header pairs for one that contains the actor. */
    pair_index = 0;
    while (pair_index < EVENT_LOCATOR_HEADER_LIMIT) {
        first_header = x1_UnduDataGetHeader(EVENT_LOCATOR_DATA_INDEX, pair_index);
        second_header = x1_UnduDataGetHeader(EVENT_LOCATOR_DATA_INDEX, pair_index + 1);
        if ((first_header == 0) || (second_header == 0)) {
            break;
        }
        if (x1_Check_InsideID(actor_record, first_header, second_header) == 1) {
            break;
        }
        pair_index += 2;
    }

    if ((pair_index == EVENT_LOCATOR_HEADER_LIMIT) || (first_header == 0) || (second_header == 0)) {
        enemy_work->active_locator_index = -1;
        return;
    }

    x1_FlagExEvent = 0;
    pair_index /= 2;
    x1_EventID = pair_index;
    locator_type = x1_Get_LocaterType(pair_index);

    switch (locator_type) {
    case EVENT_LOCATOR_LINE_BUTTON: x1_EventCheck_Line_Button(actor_record, first_header, second_header); break;
    case EVENT_LOCATOR_LINE_TOUCH:
        if (enemy_work->active_locator_index != x1_EventID) {
            x1_EventCheck_Line_Touch(actor_record, first_header, second_header);
        }
        break;
    case EVENT_LOCATOR_CIRCLE_BUTTON: x1_EventCheck_Circle_Button(actor_record, first_header, second_header); break;
    case EVENT_LOCATOR_SQUARE_BUTTON_CENTER:
        x1_EventCheck_Square_Button_Center(actor_record, first_header, second_header);
        break;
    case EVENT_LOCATOR_SQUARE_BUTTON: x1_EventCheck_Square_Button(actor_record, first_header, second_header); break;
    case EVENT_LOCATOR_SQUARE_TOUCH:
        if (enemy_work->active_locator_index != x1_EventID) {
            x1_EventCheck_Square_Touch(actor_record, first_header, second_header);
        }
        break;
    }
    enemy_work->active_locator_index = pair_index;
}

/* Returns the locator kind for the angle of the locator at `locator_index`, or -1 when no LocaterAngle range contains
 * it. */
char x1_Get_LocaterType(short locator_index) {
    int offset;
    LayoutHeader *locator_header;
    float angle;
    short type;

    offset = locator_index * 2;
    locator_header = x1_UnduDataGetHeader(EVENT_LOCATOR_DATA_INDEX, offset);
    x1_UnduDataGetHeader(EVENT_LOCATOR_DATA_INDEX, offset + 1);
    angle = locator_header->locator.w;
    type = 0;
    while (type < EVENT_LOCATOR_ANGLE_COUNT) {
        if (x1_LocaterAngle[type * 2] < angle) {
            if (angle < x1_LocaterAngle[type * 2 + 1]) {
                break;
            }
        }
        type += 1;
    }
    return type == EVENT_LOCATOR_ANGLE_COUNT ? -1 : (char)type;
}

/* Returns the locator kind whose LocaterAngle range contains `angle`, or -1. */
char x1_Get_LocaterType_Angle(float angle) {
    short type;

    type = 0;
    while (type < EVENT_LOCATOR_ANGLE_COUNT) {
        if (x1_LocaterAngle[type * 2] < angle) {
            if (angle < x1_LocaterAngle[type * 2 + 1]) {
                break;
            }
        }
        type += 1;
    }
    return type == EVENT_LOCATOR_ANGLE_COUNT ? -1 : (char)type;
}

/*
 * Returns 1 when the actor is inside the locator bounded by the two headers,
 * else 0. The test depends on the kind from the first header's angle: the
 * line kinds check for a crossing, the circle kind a distance, and the square
 * kinds an axis-aligned box.
 */
int x1_Check_InsideID(void *actor_ptr, LayoutHeader *first, LayoutHeader *second) {
    InsideActor *x1_actor = actor_ptr;
    Vector4 bounds[3];
    Vector4 first_point;
    Vector4 second_point;
    int color[4];
    DoublewordAlignedVector4 origin[1];
    DoublewordAlignedVector4 adjusted;
    CallJavaEnemyWork *enemy;
    float radius;
    float first_x;
    float first_z;
    float first_point_x;
    float first_point_z;
    float pillar_far_x;
    float origin_x;
    float origin_z;
    const float *coordinates;
    int locator_type;

    locator_type = x1_Get_LocaterType_Angle(first->locator.w);
    enemy = &((CallJavaEnemyWork *)x1_enepc)[x1_actor->number];
    __builtin_memcpy(&origin[0], &x1_actor->position, sizeof(origin[0]));
    /* Mode 10 moves the test origin along the actor's facing by an interpolated distance. */
    if (enemy->locator_mode == 10) {
        float x1_start = x1_actor->interaction_radius;
        float interpolated = x1_start + (enemy->locator_distance - x1_start) *
                                         (float)(enemy->locator_current_frame - enemy->locator_start_frame) /
                                         (float)(enemy->locator_end_frame - enemy->locator_start_frame);
        x1_Get_Point_By_AngleLength(&x1_actor->position, &adjusted, x1_actor->rotation.y, interpolated);
        __builtin_memcpy(&origin[0], &adjusted, sizeof(origin[0]));
    }
    color[0] = 255;
    color[1] = 127;
    color[3] = 128;
    color[2] = 0;
    first_point.x = first->locator.x;
    first_point.y = first->locator.y;
    first_point.z = first->locator.z;
    first_point.w = 1.0f;
    second_point.x = second->locator.x;
    second_point.y = second->locator.y;
    second_point.z = second->locator.z;
    second_point.w = 1.0f;

    switch (locator_type - 1) {
    case EVENT_LOCATOR_LINE_BUTTON - 1: {
        Vector4 *position = &origin[0];
        x1_Get_Point_By_AngleLength(position, &bounds[0], x1_actor->rotation.y, 1.0f);
        return x1_Check_CrossingOver(&first->locator, &second->locator, &bounds[0], position);
    }
    case EVENT_LOCATOR_LINE_TOUCH - 1:
        return x1_Check_CrossingOver(&first->locator, &second->locator, &x1_actor->previous_position, &origin[0]);
    case EVENT_LOCATOR_CIRCLE_BUTTON - 1:
        radius = x1_Get_Distance(&first->locator, &second->locator);
        second_point.y = 0.0f;
        second_point.x = radius;
        if (x1_FLAG_FRAME_60 != 0) {
            x1_DispPillar(&first_point, &second_point, color);
        }
        if (radius < x1_Get_Distance(&first->locator, &origin[0]))
            return 0;
        return 1;
    case EVENT_LOCATOR_SQUARE_BUTTON_CENTER - 1:
    case EVENT_LOCATOR_SQUARE_BUTTON - 1:
    case EVENT_LOCATOR_SQUARE_TOUCH - 1:
        radius = x1_Get_Distance(&first->locator, &second->locator);
        coordinates = &first->locator.x;
        origin_x = origin[0].x;
        first_x = coordinates[0];
        first_point_x = first_point.x;
        pillar_far_x = first_point_x + radius;
        first_point_z = first_point.z;
        second_point.z = first_point_z + radius;
        first_point.z -= radius;
        first_z = coordinates[2];
        bounds[1].x = first_x - radius;
        first_point.x -= radius;
        bounds[2].x = first_x + radius;
        bounds[1].z = first_z - radius;
        bounds[2].z = first_z + radius;
        second_point.x = pillar_far_x;
        if (origin_x < bounds[1].x || bounds[2].x < origin_x)
            return 0;
        origin_z = origin[0].z;
        if (origin_z < bounds[1].z)
            return 0;
        if (bounds[2].z < origin_z)
            return 0;
        return 1;
    default: return 0;
    }
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
/* Font-script labels printed by the Yoshikawa test screen (yosikawa_test.c). */
/* JP: 芳川テスト
 * EN: Yoshikawa test */
const char x1_CallJavaMethodYosikawaTestText[16] = "\013\xCB\xA7\xC0\xEE\xA5\xC6\xA5\xB9\xA5\xC8";

/* Text: {reset}HairTest */
const char x1_CallJavaMethodHairTestLabel[16] = "\013HairTest";

/* Text: {reset}WindTest */
const char x1_CallJavaMethodWindTestLabel[16] = "\013WindTest";

/* Text: {reset}ColliTest */
const char x1_CallJavaMethodColliTestLabel[16] = "\013ColliTest";
