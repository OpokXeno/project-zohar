/* The game's random number generators. They lived in the system library's vector math file
 * (src/main/xgl_2.c) and move here as they are, so that they can be used before that file is
 * ported. Two are integer generators in C. The third used the random number register of the
 * console's vector unit, which is reproduced here from its documented behavior. */
#include "x1_port.h"

void x1_xglRandSeedInit(void);
unsigned short x1_xglSRand(void);
unsigned int x1_xglLRand(void);
float x1_xglFRand(void);
void x1_xglFSrand(float seed);

static unsigned long long iRandSeed;

void x1_xglRandSeedInit(void) {
    iRandSeed = 0x12345678ULL;
}

/* Advances the random seed and returns its next 15-bit value. */
unsigned short x1_xglSRand(void) {
    iRandSeed = iRandSeed * 1103515245ULL + 12345ULL;
    return (iRandSeed >> 16) & 0x7fff;
}

/* Advances the random seed and returns a 32-bit value built from it. */
unsigned int x1_xglLRand(void) {
    int first = iRandSeed * 1103515245LL + 12345LL;
    unsigned long long next = (unsigned int)(first * 1103515245 + 12345);

    iRandSeed = next;
    return (unsigned int)(first << 16) + (unsigned int)(next >> 16);
}

/* The vector unit's random register: a 23-bit shift register. A step shifts it left by one
 * and feeds in the exclusive or of its bits 4 and 22. Read as a float, the 23 bits are the
 * fraction of a number from 1.0 up to, but not including, 2.0. Seeding takes the fraction
 * bits of a float. The exact feedback taps have not been checked against the console yet. */
static uint32_t vector_random = 0;

/* Returns the next value of the vector unit's random generator. */
float x1_xglFRand(void) {
    uint32_t feedback = ((vector_random >> 4) ^ (vector_random >> 22)) & 1u;
    uint32_t bits;
    float value;

    vector_random = ((vector_random << 1) | feedback) & 0x7fffffu;
    bits = 0x3f800000u | vector_random;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

/* Seeds the vector unit's random generator with seed. */
void x1_xglFSrand(float seed) {
    uint32_t bits;

    memcpy(&bits, &seed, sizeof(bits));
    vector_random = bits & 0x7fffffu;
}
