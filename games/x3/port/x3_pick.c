/* The game's descriptions for the pick tool (x3_pick.h): what the owner of a draw is, from the address of the model
 * file in the key of a scene item. Only reads the game's records: the address is dereferenced only when a record of the
 * game holds it. */
#include "x3_pick.h"

#include "x3_boot.h"
#include "x3_debug_world.h"
#include "main/nml_model_set.h"
#include "main/rg_dispmodel.h"
#include "main/stageState.h"
#include "main/xenoActor.h"

#include "zohar/zdbg_pick.h"
#include "zohar/zr_views.h"

#include <stdio.h>
#include <string.h>

extern RgDispModel x3_gMapUnitTable[RG_DISPMODEL_SLOT_COUNT];
extern int x3_XenoActorPoolCount;
XenoActor *x3_XenoActorPoolGet(int pooledActorIndex);

/* The bits of a key that hold the model's address: 16 to 59 (the part number is below, the pass tag above). */
#define KEY_MODEL_BITS 0x0FFFFFFFFFFF0000ull

int x3_pick_key_matches(uint64_t key, const void *model) {
    return model != 0 && ((key ^ ((uint64_t)(uintptr_t)model << 16)) & KEY_MODEL_BITS) == 0;
}

static void add_line(char *out, size_t size, const char *line) {
    size_t used = strlen(out);

    if (line[0] == 0 || used + 2 >= size)
        return;
    snprintf(out + used, size - used, "%s%s", used ? "\n" : "", line);
}

/* The draw pass of the tag in the top four bits, once the model's bits are known (pxy_packet_state.c). */
static const char *pass_name(uint64_t key, const void *model) {
    switch ((key ^ ((uint64_t)(uintptr_t)model << 16)) >> 60) {
    case 0: return "the model";
    case 3: return "the flat shadow";
    case 4: return "the shadow receiver";
    case 5: return "the shadow caster";
    default: return "a pass";
    }
}

static void describe_item(void *user, const ZrSceneItemRecord *item, char *out, size_t size) {
    const int part = (int)(item->key & 0xffff);
    const XenoActor *stage;
    char line[512];
    int i;

    (void)user;
    out[0] = 0;
    if (!x3_boot_in_game())
        return;
    /* A map unit. */
    for (i = 0; i < RG_DISPMODEL_SLOT_COUNT; i++) {
        const RgDispModel *unit = &x3_gMapUnitTable[i];
        const void *model;

        if (!(unit->modelFlags & 1) || unit->actor == 0)
            continue;
        model = unit->actor->rsrc[XAct_Rsrc_MDL];
        if (x3_pick_key_matches(item->key, model)) {
            x3_debug_world_unit_text(unit, line, sizeof(line));
            add_line(out, size, line);
            snprintf(line, sizeof(line), "part %d of its model, %s", part, pass_name(item->key, model));
            add_line(out, size, line);
            return;
        }
    }
    /* The map model. */
    stage = x3_stateBlockGet()->stageModel;
    if (stage && x3_pick_key_matches(item->key, stage->rsrc[XAct_Rsrc_MDL])) {
        const PxyModelHeader *model = stage->rsrc[XAct_Rsrc_MDL];

        snprintf(line, sizeof(line), "The map model %.32s, part %d, %s", model->name, part,
                 pass_name(item->key, model));
        add_line(out, size, line);
        return;
    }
    /* Any other actor of the pool (battle units, effects with a model). */
    for (i = 0; i < x3_XenoActorPoolCount; i++) {
        const XenoActor *actor = x3_XenoActorPoolGet(i);
        const PxyModelHeader *model;

        if (actor == 0 || !(actor->attr & 1))
            continue;
        model = actor->rsrc[XAct_Rsrc_MDL];
        if (x3_pick_key_matches(item->key, model)) {
            snprintf(line, sizeof(line), "Actor %d of the pool at %.2f %.2f %.2f\nmodel %.32s, part %d, %s", i,
                     (double)actor->position.x, (double)actor->position.y, (double)actor->position.z, model->name, part,
                     pass_name(item->key, model));
            add_line(out, size, line);
            return;
        }
    }
    add_line(out, size, "No owner: no map unit, map model or actor holds this model file.");
}

static void describe_tag(void *user, uint32_t tag, char *out, size_t size) {
    (void)user;
    (void)tag;
    if (size > 0)
        out[0] = 0;
}

void x3_pick_register(void) {
    ZdbgPickGame game;

    memset(&game, 0, sizeof(game));
    game.describe_item = describe_item;
    game.describe_tag = describe_tag;
    zdbg_pick_set_game(&game);
}
