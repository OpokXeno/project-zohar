#include "common.h"
#include "game_id_light_set.h"
#include "main/game_id_light_set.h"
#include "main/Undulate.h"
#include "main/game_loop_state.h"
#include "main/xgl_2.h"
#include "main/xgl_thread.h"
#include "x1_step_audit.h"

/* UnduDataGetHeader list holding the light-id floor attributes, and the unit asked for (the
 * map default). */
#define UNDU_HEADER_ID_LIGHT 0x306
#define UNDU_UNIT_DEFAULT 0x8000

/* The query flags of the probe: floor at or below the actor, on its own level. */
#define ID_LIGHT_QUERY_FLAGS (UNDU_QUERY_FLOOR_BELOW | UNDU_QUERY_SAME_LEVEL)

/* Floor attribute word: bits 13-15 are the attribute type (3 = light), bits 8-12 the light
 * id. */
#define ATTR_TYPE_MASK 0xE000
#define ATTR_TYPE_LIGHT 0x6000
#define ATTR_ID_MASK 0x1F00
#define ATTR_ID_SHIFT 8

/* Actor.flags bit set whenever the actor's light changes. */
#define ID_LIGHT_FLAG_CHANGED 0x8000

/* Frames an actor's light blends towards a new light id. */
#define ID_LIGHT_BLEND_STEPS 4

/* The two bytes of the actor at +0x92 and +0x93 of the original record: the light id the
 * actor uses (0 = the studio light) and the blend steps left towards it. main/act_1.h does
 * not name them yet. */
#define ACTOR_LIGHT_ID(actor) ((actor)->unmodeled_92[0])
#define ACTOR_LIGHT_BLEND_STEPS(actor) ((actor)->unmodeled_92[1])

/*
 * The blend of an actor's light as the picture shows it. The logic takes one step of the
 * blend per logic frame and keeps its light as that step leaves it. A frame shorter than a
 * logic frame shows the colors at the part of the step that it reached, and the light is
 * given back to the logic's value at the next step. The directions jump with the step.
 */
typedef struct IdLightShow {
    StudioLight from;
    StudioLight to;
    short inUseId;
    uint64_t logicFrame;
    int blending; /* the last step blended */
    int shown;    /* the actor's light holds a value between from and to */
} IdLightShow;

extern Actor x1_actor[ACTOR_COUNT];

static IdLightShow sShow[ACTOR_COUNT];

static IdLightShow *show_of(const Actor *actor) {
    const int index = (int)(actor - x1_actor);

    if (index < 0 || index >= ACTOR_COUNT) {
        return 0;
    }
    return &sShow[index];
}

/* Puts the blend of one actor's light at the given part of its last step. */
static void show_blend(Actor *actor, IdLightShow *show, float reached) {
    StudioLight *light = &actor->light;
    int pair;

    if (!show->blending) {
        return;
    }
    if (reached >= 1.0f) {
        if (show->shown) {
            *light = show->to;
            show->shown = 0;
            actor->flags |= ID_LIGHT_FLAG_CHANGED;
        }
        return;
    }
    *light = show->to;
    x1_xglVectorInter(reached, &light->ambient_color, &show->from.ambient_color, &show->to.ambient_color);
    for (pair = 0; pair < 3; pair++) {
        x1_xglVectorInter(reached, &light->lights[pair].color, &show->from.lights[pair].color,
                          &show->to.lights[pair].color);
    }
    show->shown = 1;
    actor->flags |= ID_LIGHT_FLAG_CHANGED;
}

/* Puts every actor's blend at the part of the logic frame that a piece reaches. */
static void show_all(float reached) {
    const uint64_t frame = x1_xglStepLogicFrame();
    int i;

    for (i = 0; i < ACTOR_COUNT; i++) {
        IdLightShow *show = &sShow[i];

        if (!show->blending) {
            continue;
        }
        if (x1_actor[i].inUseId == 0 || x1_actor[i].inUseId != show->inUseId || show->logicFrame != frame) {
            show->blending = 0;
            show->shown = 0;
            continue;
        }
        show_blend(&x1_actor[i], show, reached);
    }
}

/*
 * Updates an actor's light from the light id in the floor attribute: either copies the
 * preset light or blends towards it over ID_LIGHT_BLEND_STEPS frames. With a null query the
 * built-in query block probes the floor at the actor's position first.
 *
 * The original copied the preset from the light table it addressed at 0x7F0 past the
 * background parameter block, which is the start of GameIdLight minus one entry. The preset
 * is taken from GameIdLight[id - 1] here, the entry the blend uses too.
 */
void x1_GameIdLightSet(Actor *x1_actor, UnduParam *query) {
    int id;
    const StudioLight *target;
    StudioLight *light = &x1_actor->light;
    float fraction;
    int pair;
    IdLightShow *show = show_of(x1_actor);
    const float reached = x1_StepPhase + x1_Step.dt;
    /* The player's pieces between logic frames show every blend, and the blends take their
     * steps on the logic frames alone. */
    if (!x1_Step.tick) {
        if (x1_actor == x1_GameLoopState.controlled_actor && !x1_step_player_whole()) {
            show_all(reached);
        }
        return;
    }
    if (show != 0 && show->shown) {
        if (x1_actor->inUseId != 0 && x1_actor->inUseId == show->inUseId) {
            *light = show->to;
        }
        show->shown = 0;
    }

    if (query == 0) {
        query = x1_UnduDefaultParam();
        x1_UnduParamInit(query);
        query->header = x1_UnduDataGetHeader(UNDU_HEADER_ID_LIGHT, UNDU_UNIT_DEFAULT);
        query->attrMask = ID_LIGHT_QUERY_FLAGS;
        x1_UnduCheck(&x1_actor->position.x, 0, query);
    }

    if ((query->attribute & ATTR_TYPE_MASK) == ATTR_TYPE_LIGHT) {
        id = (int)((query->attribute & ATTR_ID_MASK) >> ATTR_ID_SHIFT);
    } else {
        id = 0;
    }

    if (ACTOR_LIGHT_ID(x1_actor) != id) {
        ACTOR_LIGHT_BLEND_STEPS(x1_actor) = ID_LIGHT_BLEND_STEPS;
        if (ACTOR_LIGHT_ID(x1_actor) == 0) {
            *light = *x1_xglStudioGetLight2();
        }
        ACTOR_LIGHT_ID(x1_actor) = (unsigned char)id;
    }

    if (ACTOR_LIGHT_BLEND_STEPS(x1_actor) == 0) {
        if (id != 0) {
            x1_actor->flags |= ID_LIGHT_FLAG_CHANGED;
            *light = x1_GameIdLight[id - 1];
        }
    } else {
        x1_actor->flags |= ID_LIGHT_FLAG_CHANGED;
        if (id == 0) {
            target = x1_xglStudioGetLight2();
        } else {
            target = &x1_GameIdLight[id - 1];
        }
        if (show != 0) {
            show->from = *light;
        }
        ACTOR_LIGHT_BLEND_STEPS(x1_actor)--;
        fraction = zgs_console_div(1.0f, x1_I2F(ACTOR_LIGHT_BLEND_STEPS(x1_actor) + 1));
        x1_xglVectorInter(fraction, &light->ambient_color, &light->ambient_color, &target->ambient_color);
        for (pair = 0; pair < 3; pair++) {
            x1_xglVectorInter(fraction, &light->lights[pair].color, &light->lights[pair].color,
                              &target->lights[pair].color);
        }
        for (pair = 0; pair < 3; pair++) {
            light->lights[pair].direction = target->lights[pair].direction;
        }
        if (show != 0) {
            show->to = *light;
            show->inUseId = x1_actor->inUseId;
            show->logicFrame = x1_xglStepLogicFrame();
            show->blending = x1_actor->inUseId != 0;
            if (show->blending && !x1_step_player_whole()) {
                show_blend(x1_actor, show, reached);
            }
        }
        return;
    }
    if (show != 0) {
        show->blending = 0;
        show->shown = 0;
    }
}
