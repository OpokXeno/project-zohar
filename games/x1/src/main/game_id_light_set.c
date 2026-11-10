#include "common.h"
#include "game_id_light_set.h"
#include "main/game_id_light_set.h"
#include "main/Undulate.h"
#include "quadword.h"

#define ID_LIGHT_COUNT 16

/* UnduDataGetHeader group holding the light-id floor attributes, and the unit
 * asked for (the map default). */
#define UNDU_HEADER_ID_LIGHT 0x306
#define UNDU_UNIT_DEFAULT 0x8000

/* Scratchpad layout of the terrain query: the block, then its scratch area. */
#define ID_LIGHT_QUERY_SCRATCH_OFFSET 0x40

/* Ground attribute word: bits 13-15 are the attribute type (3 = light), bits
 * 8-12 the light id. */
#define ATTR_TYPE_MASK 0xE000
#define ATTR_TYPE_LIGHT 0x6000
#define ATTR_ID_MASK 0x1F00
#define ATTR_ID_SHIFT 8

/* IdLightActor.flags bit set whenever the actor's light changes. */
#define ID_LIGHT_FLAG_CHANGED 0x8000

/* Frames an actor's light blends towards a new light id. */
#define ID_LIGHT_BLEND_STEPS 4

/* The background parameter block; its light preset table starts at offset 0x7F0. */
typedef struct x1_GameBgDrawType2 {
    unsigned char unmodeled_00[0x7F0];
    IdLightSet lights[ID_LIGHT_COUNT];
} x1_GameBgDrawType2;

extern x1_GameBgDrawType2 x1_GameBgDrawType2Param;
extern IdLightSet x1_GameIdLight[];

extern void x1_UnduParamInit(void *param);
extern void *x1_xglStudioGetLight2(void);
extern void x1_UnduCheck(void *position, void *exclude, void *param);
extern float x1_I2F(int value);

extern void x1_xglVectorInter(IdLightQuadword *destination, IdLightQuadword *x1_start, const IdLightQuadword *end,
                           float fraction);

/*
 * Updates an actor's light from the light id in the terrain attribute: either copies the preset
 * light or blends towards it over ID_LIGHT_BLEND_STEPS frames. With a null query, the query is
 * built in the scratchpad and the actor's position is checked first.
 */
void x1_GameIdLightSet(IdLightActor *x1_actor, IdLightQuery *query) {
    int id;
    const IdLightSet *target;
    IdLightSet *studio;
    float fraction;

    if (query == 0) {
        query = (IdLightQuery *)SCRATCHPAD_BASE;
        x1_UnduParamInit(query);
        query->header = x1_UnduDataGetHeader(UNDU_HEADER_ID_LIGHT, UNDU_UNIT_DEFAULT);
        query->scratch = (void *)(SCRATCHPAD_BASE + ID_LIGHT_QUERY_SCRATCH_OFFSET);
        query->attrMask = 0x810;
        x1_UnduCheck(&x1_actor->position, 0, (void *)SCRATCHPAD_BASE);
    }

    if ((query->attribute & ATTR_TYPE_MASK) == ATTR_TYPE_LIGHT) {
        id = (query->attribute & ATTR_ID_MASK) >> ATTR_ID_SHIFT;
    } else {
        id = 0;
    }

    if (x1_actor->lightId != id) {
        x1_actor->blendSteps = ID_LIGHT_BLEND_STEPS;
        if (x1_actor->lightId == 0) {
            studio = x1_xglStudioGetLight2();
            x1_actor->light = *studio;
        }
        x1_actor->lightId = id;
    }

    if (x1_actor->blendSteps == 0) {
        if (id != 0) {
            x1_actor->flags |= ID_LIGHT_FLAG_CHANGED;
            x1_actor->light = x1_GameBgDrawType2Param.lights[id];
        }
    } else {
        x1_actor->flags |= ID_LIGHT_FLAG_CHANGED;
        if (id == 0) {
            target = x1_xglStudioGetLight2();
        } else {
            target = &x1_GameIdLight[id] - 1;
        }
        x1_actor->blendSteps--;
        fraction = 1.0f / x1_I2F(x1_actor->blendSteps + 1);
        x1_xglVectorInter(&x1_actor->light.ambientColor, &x1_actor->light.ambientColor, &target->ambientColor, fraction);
        x1_xglVectorInter(&x1_actor->light.lights[0].color, &x1_actor->light.lights[0].color, &target->lights[0].color,
                       fraction);
        x1_xglVectorInter(&x1_actor->light.lights[1].color, &x1_actor->light.lights[1].color, &target->lights[1].color,
                       fraction);
        x1_xglVectorInter(&x1_actor->light.lights[2].color, &x1_actor->light.lights[2].color, &target->lights[2].color,
                       fraction);
        QuadwordCopy(&x1_actor->light.lights[0].direction, &target->lights[0].direction);
        QuadwordCopy(&x1_actor->light.lights[1].direction, &target->lights[1].direction);
        QuadwordCopy(&x1_actor->light.lights[2].direction, &target->lights[2].direction);
    }
}
