/*
 * OV12 original TU 33: 0x00a1fbd8..0x00a20040 (9 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/rg_effect_env.h"
#include "ov12/rg_singleton_id.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_bxx.h"
#include "ov12/rg_filesys.h"
#include "ov12/rg_linkdata.h"
#include "ov12/rg_particle_effect.h"

/* Number of particle effect slots that RgEffectEnvGetParticleData fills. */
#define RG_EFFECT_ENV_PARTICLE_SLOTS 4

/* One archive entry: the essence, then data nothing here reads, up to the 0x100-byte entry stride. */
typedef struct RgEffectEnvLinkEntry {
    RgParticleEffectEssence essence;
    u8 unmodeled_b0[0x100 - 0xB0];
} RgEffectEnvLinkEntry;

const char x1_effectEnvAssertEnvNotNil[] = "pEnv != NIL";
const char x1_effectEnvSourcePath[] = "../rg_effect_env.euc.c";
const char x1_effectEnvShotModelFileName[] = "shot.rbg";
const char x1_effectEnvDataDirectory[] = "data\\nisimori\\";
const char x1_effectEnvParticleDataFileName[] = "particle_effect.rpl";
const char x1_effectEnvBxxFileName[] = "effect.bxx";

const char x1_effectEnvAssertNameNotNil[] = "pszName != NIL";
const char x1_effectEnvAssertResultNotNil[] = "aResult != NIL";

static void _InitEnv(RgEffectEnv *pEnv) {
    if (pEnv == 0) {
        x1_assert_prog(x1_effectEnvAssertEnvNotNil, x1_effectEnvSourcePath, 25);
    }
    pEnv->bxx = 0;
    pEnv->shotMdl = 0;
    pEnv->particleData = 0;
}

/* Disposes the loaded bxx, shot model and particle data, then resets the environment. */
static void _DestructEnv(RgEffectEnv *pEnv) {
    if (pEnv == 0) {
        x1_assert_prog(x1_effectEnvAssertEnvNotNil, x1_effectEnvSourcePath, 33);
    }
    if (pEnv->bxx != 0) {
        x1_DisposeRgBxx_sub(pEnv->bxx, x1_effectEnvSourcePath, 36);
    }
    if (pEnv->shotMdl != 0) {
        x1_DisposeRgFileSysData_sub(pEnv->shotMdl, x1_effectEnvSourcePath, 39);
    }
    if (pEnv->particleData != 0) {
        x1_DisposeRgFileSysData_sub(pEnv->particleData, x1_effectEnvSourcePath, 42);
    }
    _InitEnv(pEnv);
}

static void _WrapperDestruct(void *pEnv) {
    _DestructEnv(pEnv);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pEnv, x1_effectEnvSourcePath, 46);
}

/* Returns the singleton effect environment, creating it on first use. */
RgEffectEnv *x1_InstanceOfRgEffectEnv(void) {
    RgEffectEnv *pEnv;

    pEnv = x1_RgSingletonIDGet(RG_SINGLETON_EFFECT_ENV);
    if (pEnv == 0) {
        pEnv = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgEffectEnv), x1_effectEnvSourcePath, 56);
        _InitEnv(pEnv);
        x1_RgSingletonIDEntry(RG_SINGLETON_EFFECT_ENV, pEnv, _WrapperDestruct);
    }
    return pEnv;
}

/* Loads the shot model, particle data and bxx file that are not loaded yet. */
void x1_RgEffectEnvLoadData(RgEffectEnv *pEnv) {
    if (pEnv == 0) {
        x1_assert_prog(x1_effectEnvAssertEnvNotNil, x1_effectEnvSourcePath, 68);
    }
    if (pEnv->shotMdl == 0) {
        pEnv->shotMdl = x1_RgFileSysRead(x1_InstanceOfRgFileSys(), x1_effectEnvShotModelFileName, x1_effectEnvDataDirectory);
    }
    if (pEnv->particleData == 0) {
        pEnv->particleData =
            x1_RgFileSysRead(x1_InstanceOfRgFileSys(), x1_effectEnvParticleDataFileName, x1_effectEnvDataDirectory);
    }
    if (pEnv->bxx == 0) {
        pEnv->bxx = x1_LoadRgBxx_sub(x1_effectEnvBxxFileName, x1_effectEnvSourcePath, 74);
    }
}

/* Disposes the loaded bxx, shot model and particle data and clears their pointers. */
void x1_RgEffectEnvDisposeData(RgEffectEnv *pEnv) {
    if (pEnv == 0) {
        x1_assert_prog(x1_effectEnvAssertEnvNotNil, x1_effectEnvSourcePath, 82);
    }
    if (pEnv->bxx != 0) {
        x1_DisposeRgBxx_sub(pEnv->bxx, x1_effectEnvSourcePath, 84);
        pEnv->bxx = 0;
    }
    if (pEnv->shotMdl != 0) {
        x1_DisposeRgFileSysData_sub(pEnv->shotMdl, x1_effectEnvSourcePath, 88);
        pEnv->shotMdl = 0;
    }
    if (pEnv->particleData != 0) {
        x1_DisposeRgFileSysData_sub(pEnv->particleData, x1_effectEnvSourcePath, 92);
        pEnv->particleData = 0;
    }
}

RgBxx *x1_RgEffectEnvGetBxx(RgEffectEnv *pEnv) {
    if (pEnv == 0) {
        x1_assert_prog(x1_effectEnvAssertEnvNotNil, x1_effectEnvSourcePath, 104);
    }
    return pEnv->bxx;
}

RgFileSysData *x1_RgEffectEnvGetShotMdl(RgEffectEnv *pEnv) {
    if (pEnv == 0) {
        x1_assert_prog(x1_effectEnvAssertEnvNotNil, x1_effectEnvSourcePath, 112);
    }
    return pEnv->shotMdl;
}

/*
 * Resumes the particle effect essences of the named link-data entry into aResult.
 * Returns the number of slots that have a texture name, or 0 when the entry is missing.
 */
int x1_RgEffectEnvGetParticleData(RgEffectEnv *pEnv, const char *pszName, void *aResult) {
    RgFileSysData *particleData;
    RgLinkData linkData;
    RgEffectEnvLinkEntry *linkEntry;
    RgParticleEffectEssence *slot;
    int count;
    unsigned int index;

    if (pEnv == 0) {
        x1_assert_prog(x1_effectEnvAssertEnvNotNil, x1_effectEnvSourcePath, 124);
    }
    if (pszName == 0) {
        x1_assert_prog(x1_effectEnvAssertNameNotNil, x1_effectEnvSourcePath, 125);
    }
    if (aResult == 0) {
        x1_assert_prog(x1_effectEnvAssertResultNotNil, x1_effectEnvSourcePath, 126);
    }
    particleData = pEnv->particleData;
    if (particleData == 0) {
        return 0;
    }
    x1_InitRgLinkData(&linkData, particleData->data);
    linkEntry = x1_RgLinkDataGet(&linkData, pszName);
    if (linkEntry == 0) {
        return 0;
    }
    slot = aResult;
    count = 0;
    index = 0;
    do {
        x1_RgParticleEffectEssenceResume(slot, &linkEntry->essence);
        index++;
        if (slot->textureName[0] != 0) {
            count++;
        }
        linkEntry++;
        slot++;
    } while (index < RG_EFFECT_ENV_PARTICLE_SLOTS);
    return count;
}
