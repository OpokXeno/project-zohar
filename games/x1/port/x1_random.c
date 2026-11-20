/* The game's random number generators. They lived in the system library's vector math file
 * (src/main/xgl_2.c) and move here as they are, so that they can be used before that file is
 * ported. Two are integer generators in C. The third used the random number register of the
 * console's vector unit, which is reproduced here from its documented behavior. */
#include "x1_port.h"
#include "engine/zgs_vec.h"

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

/* The vector unit's random register lives in the engine's vector library (zgs_vec_random_next). */

/* Returns the next value of the vector unit's random generator. */
float x1_xglFRand(void) {
    return zgs_vec_random_next();
}

/* Seeds the vector unit's random generator with seed. */
void x1_xglFSrand(float seed) {
    zgs_vec_random_seed(seed);
}
