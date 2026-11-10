#ifndef INCLUDE_MAIN_SRS_H
#define INCLUDE_MAIN_SRS_H

/* Battle slots of the resource state. */
#define SRS_CHARACTER_SLOTS 3       /* party members that own weapon data */
#define SRS_WEAPONS_PER_CHARACTER 3 /* weapon effects loaded per party member */
#define SRS_COMBO_SLOTS 3           /* enemy combo data slots */
#define SRS_EFFECT_SLOTS 24         /* loaded cf effect slots */

/* Image-mapper resource types: every slot of the resource state is indexed by
 * the type it registers with svAddImageMapper. srsAnalyzeEftNo reports the
 * same numbers as the effect category. */
typedef enum {
    SRS_RES_IMAGE = 0,
    SRS_RES_EFFECT_IMAGE = 1,
    SRS_RES_WEAPON = 2, /* 3 characters x 3 weapon effects */
    SRS_RES_COMBO = 11, /* 3 enemy combo slots */
    SRS_RES_BATTLE_IMAGE = 14,
    SRS_RES_CF_IMAGE = 15,
    SRS_RES_EFFECT = 16, /* 24 loaded effect slots */
    SRS_RES_COUNT = 40
} SrsResourceType;

/*
 * The resource state shared with sef.c: what is loaded, and where in the effect pool.
 * A runtime record with real pointers. Each data pointer is the start of an effect file
 * or pack as it was read: a list of chunks that nothing writes to. The pending mapper
 * arguments and resource numbers are tables indexed by the resource type each data
 * pointer registers with svAddImageMapper.
 */
typedef struct SrsMemRes {
    void *x1_image;
    void *effectImage;
    void *weaponData[SRS_CHARACTER_SLOTS][SRS_WEAPONS_PER_CHARACTER];
    void *comboData[SRS_COMBO_SLOTS];
    void *battleImage;
    void *cfImage;
    void *effectData[SRS_EFFECT_SLOTS];
    short pending[SRS_RES_COUNT];
    short no[SRS_RES_COUNT];
    void *effectExtra[SRS_EFFECT_SLOTS];
} SrsMemRes;

extern SrsMemRes x1__srsMemRes;

/* The party and enemy slots that sresLoadBattleData loads packs for. A reload flag is
 * cleared when its slot has been handled. */
typedef struct SrsBattlePrm {
    short charNo[3];
    short enemyNo[3];
    unsigned char unmodeled_0C[6];
    short weaponEffect[3][3];
    short charReload[3];
    short enemyReload[3];
    unsigned char unmodeled_30[4];
} SrsBattlePrm;

/*
 * Effect numbers, names and categories. Three functions are left to src/main/srs.h until
 * the files that declare them by hand with other types are ported: x1_srsEftNo2WeaponID
 * and x1_srsGetBossWaitEftNo, which return short, and x1_sresLoadBattleData, which takes
 * a SrsBattlePrm.
 */
char *x1_srsAnalyzeEftNo(int effectNo, int *charNo, int *effectType);
int x1_srsGetEffect2Idx(int effectNo);
int x1_srsGetEffectType(int effectNo);
char *x1_srsGetEsdData(int index);
char *x1_srsGetEsdData2(int effectNo);
char *x1_srsGetEffectData(int index);
char *x1_srsGetEffectName(int effectNo);
char *x1_srsGetEffectName2(int effectNo);
char **x1_srsGetComboData(int index);
int x1_srsEffectNameToID(char *effectName);
int x1_srsGetWeaponEffectIdx(int effectNo);
short x1_srsEftNoWeaponEffectID(int effectNo);
short x1_srsWeapon2EffectID(int weaponID);
char *x1_sefGetEffectName(int effectNo);

/* Loading. */
void x1_srsSetLoadMode(int load_mode);
int x1_srsGetLoadMode(void);
void x1_srsSetViewPath(char *path);
void x1_srsChangeSeparator(char *path);
void x1_srsInitCdRead(void);
int x1_srsLeaveCdRead(void);
void x1_srsCdReadCallback(int code);
int x1_srsFileLoad(void *buffer, const char *name, int mode);
int x1_srsLoadEffectData(void *buffer, int effectNo);
int x1_srsFileLoadCf(int cfId, int effectNo);
int x1_srsMemoryLoadCf(void *data, int effectNo, int size);

/* The resource state. */
void x1_sresInitMemoryRes(void);
void x1_sresLoadCommonMemory(void);
void x1_sresLoadCfMemory(void);
void x1_sresDataMapping(void);
void x1_sresFreeReloaderMemoryNo(int no);
void x1_sresFreeReloaderMemory(int freeCf);
void x1_sresFreeMemoryRes(void);

#endif /* INCLUDE_MAIN_SRS_H */
