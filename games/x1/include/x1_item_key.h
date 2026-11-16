/* The stable key of a model entry: one 64-bit value per block of an entered model that names the
 * same geometry in every frame it is drawn (ZrDrawItem.key), so that what a renderer keeps of a
 * block from one frame to the next is found again in the next one.
 *
 * The model library's entry number of a frame cannot do that: it counts the entries of the frame
 * in their order, so a model entered earlier, or one that leaves, renumbers every model after it.
 * The key is built from who entered the model instead:
 *
 *   bits 63 to 60  owner kind (X1_KEY_)
 *   bits 59 to 44  owner number: the actor's slot, the map unit's index, the particle's handle,
 *                  the menu. Kinds without a number of their own take a 16-bit hash of the
 *                  model's header, so that two models of one owner differ
 *   bits 43 to 32  owner generation: advanced each time the owner's slot is taken again (an
 *                  actor or a particle created, a map or a battle stage loaded)
 *   bits 31 to 24  parent link: 0 for a model entered on its own, else 1 + its place among the
 *                  models entered as children of the same parent model in the frame
 *   bits 23 to 16  copy: the place of the entry among the entries of the frame with the same
 *                  bits 63 to 24, for the owners that enter one model more than once
 *   bits 15 to 0   block index
 *
 * Culling does not change a key: a model outside the view is entered and keyed like any other,
 * only its blocks are not drawn.
 *
 * The callers of the model library's entries name the owner just before the entry
 * (X1_KEY_OWNER), the entry builds the key of its entry number (x1_key_note_entry), and the flush
 * hands the key with each item. Everything here is a plain static of the port, outside the
 * game's memory, written on every entry. */
#ifndef X1_ITEM_KEY_H
#define X1_ITEM_KEY_H

#include <stdint.h>

/* Kinds of owners. */
enum {
    X1_KEY_NONE = 0,
    X1_KEY_ACTOR = 1,           /* number: the actor's slot */
    X1_KEY_MAP = 2,             /* the field map */
    X1_KEY_MAP_UNIT = 3,        /* number: the map unit's index */
    X1_KEY_BATTLE_MAP = 4,      /* the battle stage's map */
    X1_KEY_EFFECT_BATTLE = 5,   /* a model of a battle effect object */
    X1_KEY_EFFECT_PARTICLE = 6, /* number: the handle of the model particle */
    X1_KEY_EFFECT_LIBRARY = 7,  /* a model of the robot game's effect library */
    X1_KEY_MENU = 8,            /* number: X1_KEY_MENU_ */
    X1_KEY_KINDS = 9
};
enum { X1_KEY_MENU_MAIN = 1, X1_KEY_MENU_ENEMY = 2, X1_KEY_MENU_TITLE = 3, X1_KEY_MENU_ITEM = 4 };

/* The owner of the models entered from now on (kind X1_KEY_NONE for none). */
void x1_key_owner(int kind, int number);
/* The owner is the actor at this address of the actor array. */
void x1_key_owner_actor(const void *actor);
/* The owner is the map unit at this address of the map unit array. */
void x1_key_owner_unit(const void *unit);
#define X1_KEY_OWNER(kind, number) x1_key_owner(kind, number)
#define X1_KEY_OWNER_ACTOR(actor) x1_key_owner_actor(actor)
#define X1_KEY_OWNER_UNIT(unit) x1_key_owner_unit(unit)
#define X1_KEY_OWNER_END() x1_key_owner(X1_KEY_NONE, 0)

/* The models entered from now on, until the owner is named again, belong to the object of the
 * actor at this address of the actor array, or of the actor at the root of its family (a map unit
 * a character carries): x1_key_group gives that actor's group. Their keys stay their owner's. */
void x1_key_group_actor(const void *actor);
/* The same for the actor of slot number. */
void x1_key_group_of_actor(int number);

/* A new owner takes the slot number of kind: its keys differ from those of the slot's last
 * owner. X1_KEY_MAP advances the generation of the map and of its units. */
void x1_key_born(int kind, int number);

/* Entries of a frame the table holds: the model library's NML_MODEL_MAX. */
#define X1_KEY_ENTRIES 512

/* For the model library. x1_key_frame_begin starts the entries of a new frame (its entry numbers
 * start again at 0). x1_key_note_entry builds the key of entry model_index from the owner named
 * now, the model's header (model) and the parent model it is entered under (parent, null for
 * none). x1_key_item gives the key of a block of that entry. */
void x1_key_frame_begin(void);
void x1_key_note_entry(int model_index, const void *model, const void *parent);
uint64_t x1_key_item(int model_index, int block);
/* The object entry model_index belongs to: bits 63 to 32 of the key of the entry it was entered
 * under, followed up through the parents (a character's face and hair entered under its body),
 * or of its own key. 0 for an entry the table does not hold. */
uint32_t x1_key_group(int model_index);

/* The fields of a key. */
static inline int x1_key_kind(uint64_t key) {
    return (int)(key >> 60);
}
static inline int x1_key_number(uint64_t key) {
    return (int)((key >> 44) & 0xffff);
}
static inline int x1_key_generation(uint64_t key) {
    return (int)((key >> 32) & 0xfff);
}
static inline int x1_key_parent_link(uint64_t key) {
    return (int)((key >> 24) & 0xff);
}
static inline int x1_key_copy(uint64_t key) {
    return (int)((key >> 16) & 0xff);
}
static inline int x1_key_block(uint64_t key) {
    return (int)(key & 0xffff);
}

#endif
