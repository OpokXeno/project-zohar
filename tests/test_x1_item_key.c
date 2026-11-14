/* The key builder of the model entries (x1_item_key.h), without data or a graphics device.
 *
 * Frames of entries are built the way the model library does (an owner named, then the entry
 * noted for its entry number) and the keys of one model are compared from frame to frame while
 * other models enter before it, leave, or enter and are culled (a culled model is entered and
 * keyed like any other, so for the builder it is one more entry). The checks also cover the
 * fields of a key, children under one parent model, copies of one owner, models without an owner
 * and a slot taken by a new owner. */
#include "x1_item_key.h"

#include <stdio.h>
#include <string.h>

/* The game's printf goes to the log: the test prints to the console. */
#undef printf

static int checks, failures;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(cond)) {                                                                                                 \
            failures++;                                                                                                \
            printf("FAILED line %d: %s\n", __LINE__, #cond);                                                           \
        }                                                                                                              \
    } while (0)

/* Model headers: the builder hashes the bytes from 0x10 to 0x50 of a model without an owner. */
static unsigned char body[0x60], face[0x60], prop[0x60], map[0x60];

typedef struct Entry {
    int kind, number;
    const void *model, *parent;
} Entry;

/* Enters a frame's models in order and returns the key of block 3 of each. */
static void frame(const Entry *entries, int count, uint64_t *keys) {
    int i;

    x1_key_frame_begin();
    for (i = 0; i < count; i++) {
        x1_key_owner(entries[i].kind, entries[i].number);
        x1_key_note_entry(i, entries[i].model, entries[i].parent);
        x1_key_owner(X1_KEY_NONE, 0);
    }
    for (i = 0; i < count; i++)
        keys[i] = x1_key_item(i, 3);
}

int main(void) {
    uint64_t a[8], b[8], c[8];

    memcpy(body + 0x11, "BODY", 4);
    memcpy(face + 0x11, "FACE", 4);
    memcpy(prop + 0x11, "PROP", 4);
    memcpy(map + 0x11, "MAP", 3);
    x1_key_born(X1_KEY_ACTOR, 4);
    x1_key_born(X1_KEY_ACTOR, 9);
    x1_key_born(X1_KEY_MAP, 0);

    /* The map, actor 4 with a face, and two copies of an unowned prop. */
    {
        const Entry first[] = {
            {X1_KEY_MAP, 0, map, 0},   {X1_KEY_ACTOR, 4, body, 0}, {X1_KEY_ACTOR, 4, face, body},
            {X1_KEY_NONE, 0, prop, 0}, {X1_KEY_NONE, 0, prop, 0},
        };
        frame(first, 5, a);
    }
    CHECK(x1_key_kind(a[1]) == X1_KEY_ACTOR && x1_key_number(a[1]) == 4 && x1_key_generation(a[1]) == 1);
    CHECK(x1_key_parent_link(a[1]) == 0 && x1_key_parent_link(a[2]) == 1);
    CHECK(x1_key_block(a[1]) == 3 && x1_key_copy(a[1]) == 0);
    CHECK(x1_key_kind(a[3]) == X1_KEY_NONE && x1_key_copy(a[3]) == 0 && x1_key_copy(a[4]) == 1);
    CHECK(a[3] != a[4] && a[1] != a[2]);
    CHECK(x1_key_number(a[0]) != x1_key_number(a[3])); /* unowned models: the header hash */

    /* Actor 9 with the same body and face enters first (whether drawn or culled, it is entered),
     * and a third prop copy enters last: the first frame's keys stay. */
    {
        const Entry second[] = {
            {X1_KEY_ACTOR, 9, body, 0}, {X1_KEY_ACTOR, 9, face, body}, {X1_KEY_MAP, 0, map, 0},
            {X1_KEY_ACTOR, 4, body, 0}, {X1_KEY_ACTOR, 4, face, body}, {X1_KEY_NONE, 0, prop, 0},
            {X1_KEY_NONE, 0, prop, 0},  {X1_KEY_NONE, 0, prop, 0},
        };
        frame(second, 8, b);
    }
    CHECK(b[2] == a[0] && b[3] == a[1] && b[4] == a[2] && b[5] == a[3] && b[6] == a[4]);
    CHECK(b[0] != a[1] && b[1] != a[2] && x1_key_parent_link(b[1]) == 1);

    /* Actor 4 leaves: the map and the props keep theirs. */
    {
        const Entry third[] = {
            {X1_KEY_MAP, 0, map, 0},
            {X1_KEY_NONE, 0, prop, 0},
            {X1_KEY_NONE, 0, prop, 0},
        };
        frame(third, 3, c);
    }
    CHECK(c[0] == a[0] && c[1] == a[3] && c[2] == a[4]);

    /* A new actor in slot 4 and a new map: other keys for the same models. */
    x1_key_born(X1_KEY_ACTOR, 4);
    x1_key_born(X1_KEY_MAP, 0);
    {
        const Entry fourth[] = {
            {X1_KEY_MAP, 0, map, 0},
            {X1_KEY_ACTOR, 4, body, 0},
            {X1_KEY_ACTOR, 4, face, body},
        };
        frame(fourth, 3, c);
    }
    CHECK(c[0] != a[0] && c[1] != a[1] && c[2] != a[2]);
    CHECK(x1_key_generation(c[1]) == 2);

    /* An entry number the frame has not reached gives the block alone. */
    CHECK(x1_key_item(7, 3) == 3);

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
