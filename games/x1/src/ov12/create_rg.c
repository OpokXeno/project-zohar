/*
 * OV12 original TU 32: 0x00a1fa30..0x00a1fbd8 (3 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/create_rg.h"
#include "ov12/rg_charmgr.h"
#include "ov12/rg_effect_env.h"
#include "ov12/rg_particle_effect.h"
#include "ov12/xrg_rand_int.h"

/* Character-buffer slots that must be free before an effect is created. */
#define CREATE_RG_BUFFER_CHARS 0x14

/* Lookup buffer for RgEffectEnvGetParticleData: 0x2C0 bytes, four essence records of 0xB0 bytes each. */
#define RG_PARTICLE_ESSENCE_WORDS 0xB0

/*
 * Creates a hit particle effect at local, named by the first of name1 and name2 that is
 * not empty, unless the character manager reports its buffer full for the required slots.
 */
void x1_CreateRgHitEffect(RgMatrix local, const char *name1, const char *name2) {
    int essences[RG_PARTICLE_ESSENCE_WORDS];
    const char *name;
    RgParticleEffect *particle;
    int shotCount;

    name = name1;
    if (name == 0 || name[0] == 0) {
        name = name2;
    }
    if (name != 0 && name[0] != 0 && x1_RgCharMgrIsFullOfBuffer(x1_InstanceOfRgCharMgr(), CREATE_RG_BUFFER_CHARS) == 0) {
        shotCount = x1_RgEffectEnvGetParticleData(x1_InstanceOfRgEffectEnv(), name, essences);
        if (shotCount != 0) {
            particle = x1_CreateRgParticleEffect((RgParticleEffectEssence *)essences, shotCount);
            if (particle != 0) {
                x1_CreateRgParticleEffectChar(particle);
                x1_RgParticleEffectSetShootLocal(particle, local);
            }
        }
    }
}

/* Creates a hit effect at a position with an identity orientation. */
void x1_CreateRgHitEffectPos(RgVector position, const char *name1, const char *name2) {
    RgMatrix local;

    x1_XrgUnitMatrix(local);
    x1_XrgCopyVector(local + 12, position);
    local[15] = 1.0f;
    x1_CreateRgHitEffect(local, name1, name2);
}

/* Creates a hit effect at a position, oriented along direction. */
void x1_CreateRgHitEffectPosDir(RgVector position, RgVector direction, const char *name1, const char *name2) {
    RgMatrix local;

    x1_XrgCalcMatrixZtoY(local, direction, x1_XrgVectorY());
    x1_XrgCopyVector(local + 12, position);
    local[15] = 1.0f;
    x1_CreateRgHitEffect(local, name1, name2);
}
