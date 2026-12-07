/* Script values that name an object of the program (x3_sb_ref.h). */
#include "x3_sb_ref.h"

#include "zohar/zlog.h"

#include <stddef.h>

/* Reference numbers start here, so that a small number a script made up is not taken for one. */
#define REF_BASE 0x40000000
#define REF_MAX 8192

static void *s_objects[REF_MAX];
static int s_count;

int x3_sb_ref(void *object) {
    int i;
    int free_slot = -1;

    if (object == NULL)
        return 0;
    for (i = 0; i < s_count; i++) {
        if (s_objects[i] == object)
            return REF_BASE + i;
        if (s_objects[i] == NULL && free_slot < 0)
            free_slot = i;
    }
    if (free_slot >= 0) {
        s_objects[free_slot] = object;
        return REF_BASE + free_slot;
    }
    ZDBG_LIMIT(s_count, REF_MAX - 1);
    if (s_count >= REF_MAX)
        return 0;
    s_objects[s_count] = object;
    return REF_BASE + s_count++;
}

void *x3_sb_deref(int reference) {
    if (reference < REF_BASE || reference >= REF_BASE + s_count)
        return NULL;
    return s_objects[reference - REF_BASE];
}

void x3_sb_ref_release_range(const void *start, size_t size) {
    const unsigned char *low = start;
    int i;

    if (start == NULL || size == 0)
        return;
    for (i = 0; i < s_count; i++) {
        const unsigned char *address = s_objects[i];
        if (address != NULL && address >= low && (size_t)(address - low) < size)
            s_objects[i] = NULL;
    }
    while (s_count > 0 && s_objects[s_count - 1] == NULL)
        s_count--;
}

void x3_sb_ref_reset(void) {
    s_count = 0;
}
