/* The developer's checks of the step layer, see x1_step_audit.h. */
#include "x1_step_audit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "zohar/zp.h"

int x1_step_audit_mode(void) {
    static int mode = -1;

    if (mode < 0) {
        const char *value = getenv("X1_STEP_AUDIT");

        mode = (value == 0 || value[0] == '\0' || value[0] == '0') ? 0
             : value[0] == '2'                                     ? 2
             : value[0] == '3'                                     ? 3
                                                                   : 1;
    }
    return mode;
}

int x1_step_freeze(void) {
    static int freeze = -1;

    if (freeze < 0) {
        const char *value = getenv("X1_STEP_FREEZE");

        freeze = value != 0 && value[0] != '\0' && value[0] != '0';
    }
    return freeze;
}

static double as_float(unsigned int bits) {
    float value;

    memcpy(&value, &bits, sizeof(value));
    return (double)value;
}

void x1_step_audit_word(int actor, const char *model, unsigned int offset, unsigned int old_value,
                        unsigned int new_value) {
    fprintf(stderr, "step audit: actor %d (%s) word +0x%x changed with no time gone by: %08x -> %08x (%g -> %g)\n",
            actor, model ? model : "?", offset, old_value, new_value, as_float(old_value), as_float(new_value));
}

void x1_step_audit_memory(size_t block_bytes, const char *model, size_t offset, unsigned int old_value,
                          unsigned int new_value) {
    fprintf(stderr,
            "step audit: game memory block of %zu bytes (matrices of %s) changed at +0x%zx (matrix %zu word %zu) "
            "with no time gone by: %08x -> %08x (%g -> %g)\n",
            block_bytes, model ? model : "?", offset, offset / 64, offset % 64 / 4, old_value, new_value,
            as_float(old_value), as_float(new_value));
}

void x1_step_audit_matrices(int actor, const char *model, int parent, const size_t *joints, int count, size_t word,
                            float old_value, float new_value) {
    int i;

    fprintf(stderr, "step audit: drawn matrices of actor %d (%s, parent %d) differ with no time gone by, joints", actor,
            model ? model : "?", parent);
    for (i = 0; i < count; i++)
        fprintf(stderr, " %zu", joints[i]);
    fprintf(stderr, ": the first at word %zu, %g -> %g\n", word, (double)old_value, (double)new_value);
}

void x1_step_audit_jump(int actor, int tick, float squared_move) {
    fprintf(stderr, "step jump: %d %d %g\n", actor, tick, (double)squared_move);
}

void x1_step_test_delay(void) {
    static int ms = -1;

    if (ms < 0) {
        const char *value = getenv("X1_STEP_DELAY_MS");

        ms = value ? atoi(value) : 0;
    }
    if (ms > 0)
        zp_sleep_until_ns(zp_time_ns() + (uint64_t)ms * 1000000ull);
}

int x1_step_player_whole(void) {
    static int whole = -1;

    if (whole < 0) {
        const char *value = getenv("X1_STEP_PLAYER_WHOLE");

        whole = value != 0 && value[0] != '\0' && value[0] != '0';
    }
    return whole;
}
