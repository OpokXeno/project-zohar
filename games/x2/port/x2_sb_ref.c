/* Script values that name an object of the program (x2_sb_ref.h). */
#include "x2_sb_ref.h"

#include "zohar/zlog.h"

#include <stddef.h>

/* Reference numbers start here, so that a small number a script made up is not taken for one. */
#define REF_BASE 0x40000000
#define REF_MAX 1024

static void *s_objects[REF_MAX];
static int s_count;

int x2_sb_ref(void *object) {
    int i;

    if (object == NULL)
        return 0;
    for (i = 0; i < s_count; i++) {
        if (s_objects[i] == object)
            return REF_BASE + i;
    }
    ZDBG_LIMIT(s_count, REF_MAX - 1);
    if (s_count >= REF_MAX)
        return 0;
    s_objects[s_count] = object;
    return REF_BASE + s_count++;
}

void *x2_sb_deref(int reference) {
    if (reference < REF_BASE || reference >= REF_BASE + s_count)
        return NULL;
    return s_objects[reference - REF_BASE];
}

void x2_sb_ref_reset(void) {
    s_count = 0;
}
