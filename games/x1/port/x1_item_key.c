/* The stable keys of the model entries of a frame (x1_item_key.h). Plain statics of the port,
 * outside the game's memory range. The owners given by their address are in
 * x1_item_key_owner.c, so that only the code that draws actors and map units links the arrays. */
#include "x1_item_key.h"

#include "main/act_1.h"
#include "main/sef.h"

#include <stddef.h>
#include <string.h>

/* The owner named by the callers now, and the group of its entries when another object's
 * (x1_key_group_actor), 0 for their own. */
static int sKind;
static int sNumber;
static uint32_t sGroup;

/* The generations: one per actor slot and per particle handle, one for the map and its units,
 * one for the battle stage. */
static uint16_t sActorGeneration[ACTOR_COUNT];
static uint16_t sParticleGeneration[SEF_PARTICLE_COUNT];
static uint16_t sMapGeneration, sBattleMapGeneration;

/* The entries of the frame being entered: the key of each entry number without its block, and
 * the parent model it was entered under. */
static uint64_t sEntryKey[X1_KEY_ENTRIES];
static const void *sEntryParent[X1_KEY_ENTRIES];
static const void *sEntryModel[X1_KEY_ENTRIES];
static uint32_t sEntryGroup[X1_KEY_ENTRIES];
static int sEntryCount;

/* The model header bytes the hash covers: the name and the counts that follow it. */
#define KEY_HEADER_FIRST 0x10
#define KEY_HEADER_END 0x50

void x1_key_owner(int kind, int number) {
    sKind = kind > X1_KEY_NONE && kind < X1_KEY_KINDS ? kind : X1_KEY_NONE;
    sNumber = sKind == X1_KEY_NONE ? 0 : number;
    sGroup = 0;
}

void x1_key_born(int kind, int number) {
    switch (kind) {
    case X1_KEY_ACTOR:
        if (number >= 0 && number < ACTOR_COUNT)
            sActorGeneration[number]++;
        break;
    case X1_KEY_EFFECT_PARTICLE:
        if (number >= 0 && number < SEF_PARTICLE_COUNT)
            sParticleGeneration[number]++;
        break;
    case X1_KEY_MAP:
    case X1_KEY_MAP_UNIT: sMapGeneration++; break;
    case X1_KEY_BATTLE_MAP: sBattleMapGeneration++; break;
    default: break;
    }
}

static unsigned int generation_of(int kind, int number) {
    switch (kind) {
    case X1_KEY_ACTOR: return number >= 0 && number < ACTOR_COUNT ? sActorGeneration[number] : 0;
    case X1_KEY_EFFECT_PARTICLE: return number >= 0 && number < SEF_PARTICLE_COUNT ? sParticleGeneration[number] : 0;
    case X1_KEY_MAP:
    case X1_KEY_MAP_UNIT: return sMapGeneration;
    case X1_KEY_BATTLE_MAP: return sBattleMapGeneration;
    default: return 0;
    }
}

void x1_key_group_of_actor(int number) {
    if (number >= 0 && number < ACTOR_COUNT)
        sGroup = (uint32_t)X1_KEY_ACTOR << 28 | (uint32_t)(number & 0xffff) << 12 |
                 (generation_of(X1_KEY_ACTOR, number) & 0xfffu);
}

/* Whether the owner kind has a number of its own that tells its models apart. */
static int numbered(int kind) {
    return kind == X1_KEY_ACTOR || kind == X1_KEY_MAP_UNIT || kind == X1_KEY_EFFECT_PARTICLE || kind == X1_KEY_MENU;
}

/* A 16-bit hash of the model's header (FNV-1a folded), the same for every copy of one model. */
static unsigned int header_hash(const void *model) {
    const unsigned char *p = model;
    uint32_t h = 2166136261u;
    int i;
    if (p == NULL)
        return 0;
    for (i = KEY_HEADER_FIRST; i < KEY_HEADER_END; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return (h ^ (h >> 16)) & 0xffffu;
}

void x1_key_frame_begin(void) {
    sEntryCount = 0;
}

void x1_key_note_entry(int model_index, const void *model, const void *parent) {
    unsigned int number, link = 0, copy = 0;
    uint64_t key;
    int i;

    if (model_index < 0 || model_index >= X1_KEY_ENTRIES)
        return;
    number = numbered(sKind) ? (unsigned int)sNumber & 0xffffu : header_hash(model);
    key = (uint64_t)(unsigned int)sKind << 60 | (uint64_t)number << 44 |
          (uint64_t)(generation_of(sKind, sNumber) & 0xfffu) << 32;
    /* Entry numbers run up from 0 in a frame. The entries noted before this one are those of
     * the frame up to it. */
    sEntryCount = model_index;
    if (parent != NULL) {
        /* Two owners can enter one model data as parent (two copies of a character): the
         * children are counted per owner. */
        link = 1;
        for (i = 0; i < model_index; i++)
            link += sEntryParent[i] == parent && (sEntryKey[i] & ~(uint64_t)0xffffffff) == key;
        link = link > 0xff ? 0xff : link;
    }
    key |= (uint64_t)link << 24;
    for (i = 0; i < model_index; i++)
        copy += (sEntryKey[i] & ~(uint64_t)0xffffff) == key;
    key |= (uint64_t)(copy > 0xff ? 0xff : copy) << 16;
    sEntryKey[model_index] = key;
    sEntryParent[model_index] = parent;
    sEntryModel[model_index] = model;
    sEntryGroup[model_index] = sGroup;
    sEntryCount = model_index + 1;
}

uint32_t x1_key_group(int model_index) {
    int depth;

    if (model_index < 0 || model_index >= sEntryCount)
        return 0;
    /* Up through the parents: the nearest entry before it of the model it was entered under. */
    for (depth = 0; depth < 8 && sEntryParent[model_index] != NULL; depth++) {
        int i = model_index - 1;
        while (i >= 0 && sEntryModel[i] != sEntryParent[model_index])
            i--;
        if (i < 0)
            break;
        model_index = i;
    }
    return sEntryGroup[model_index] != 0 ? sEntryGroup[model_index] : (uint32_t)(sEntryKey[model_index] >> 32);
}

uint64_t x1_key_item(int model_index, int block) {
    if (model_index < 0 || model_index >= sEntryCount)
        return (uint64_t)(unsigned int)block & 0xffffu;
    return sEntryKey[model_index] | ((uint64_t)(unsigned int)block & 0xffffu);
}
