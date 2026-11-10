#include "common.h"
#include "main/xgl_mc.h"
#include "main/maptbl.h"
#include "main/xgl_font.h"
#include "main/xgl_sound.h"
#include "main/look_at_player.h"
#include "main/res_get_path.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "main/act_1.h"
#include "main/enemy_1.h"
#include "main/game_movie.h"
#include "main/ssd_2.h"
#include "main/ssd_init.h"
#include "main/xgl_2.h"
#include "main/xgl_cd.h"
#include "main/game.h"

/* Scene resource script. */
#define SCENE_PATH_COUNT 20             /* tbl_0_00366420 directories */
#define RES_PATH_MAX 0x100              /* path and name buffers */
#define SCENE_TXT_SIZE 0x800            /* scene script buffer */
#define SCENE_TXT_SIGNATURE 0x6E637323  /* "#scn" */
#define SCENE_TXT_EMPTY_FILL 0xCDCDCDCD /* signature value before the script is read */
#define ARX_SIGNATURE 0x00585241        /* "ARX\0" compressed resource */
#define ARC_HEADER_WORDS 0x40
#define RES_WORK_BASE 0x0112A000 /* first resource work address */

/* Resource id layout: scene (0x0fffffff), model slot (0x1000 per root entry),
 * alias group (0x100 per child) and the face flag. */
#define RES_SCENE_ID_MASK 0x0fffffff
#define RES_ID_MODEL_STEP 0x1000
#define RES_ID_GROUP_STEP 0x100
#define RES_ID_FACE 0x10000
#define RES_ID_FACE_MASK 0xFFFF0000
#define RES_ID_MOTION_BASE_MAX 0x02FFFFFF /* motion ids up to here are mapped to a base pack */
#define RES_ID_MOTION_NAMED_TAG 0x03000000

/* Sound banks written by the resource script. */
#define SOUND_BANK_FOOT 2       /* leader foot-step effects (loadse) */
#define SOUND_BANK_ENV 3        /* map environment effects (loadse) */
#define SOUND_BANK_ENEMY_BASE 4 /* enemy/NPC effect banks 4 .. 11 */
#define ENEMY_SE_BANK_COUNT 8
#define ENEMY_SE_BANK_STRIDE 0x10000
#define ENEMY_SE_BANK_ADDRESS_BASE 0x40000

/* EnemySeBank.type, selected by the command name. */
enum EnemySeKind { ENEMY_SE_ENEMY = 0, ENEMY_SE_NPC = 1 };

/* GameMpeg2Play mode. */
enum Mpeg2Mode { MPEG2_MODE_BATTLE = 1, MPEG2_MODE_NORMAL = 2, MPEG2_MODE_NOFADE = 5 };

#define MOTION_ID_MAX 14

typedef struct {
    const char *name;
    u16 ids[MOTION_ID_MAX];
} MotionEntry;

typedef struct {
    u16 *table;
    u16 count;
    u16 group;
} FaceEntry;

typedef struct {
    u16 id;
    u8 type;
    u8 foot;
    char name[16];
} EnemySeEntry;

/* search_key walks this object in 12-byte records: it compares the first
 * string with the requested key and walks the string-pointer list at +4.
 * search_key does not read the third pointer (path_prefix), which
 * RES_GetMdlFileNameSub uses. */
typedef struct ResourceKeyEntry {
    const char *key;
    union {
        const char **names;                /* CIDn, MU, ... lists of alias names */
        struct ResourceKeyEntry *children; /* model: the key table nested under it */
    } aliases;
    const char *path_prefix;
} ResourceKeyEntry;

/*
 * The game loop's state record, as far as this TU reads it: the flags word
 * that command_player_lock sets a bit in, and the scene id that
 * GameResourceWorkReload reloads. The other bytes are not modelled. The
 * object is defined outside this file.
 */
typedef struct {
    u8 unmodeled_00[0x10];
    u32 flags; /* +0x10 */
    u8 unmodeled_14[4];
    int scene_id; /* +0x18 */
    u8 unmodeled_1c[0x34];
    s16 map_id;
    u16 unmodeled_52;
    void *map_load_result;
} GameLoopStatePrefix;

typedef struct {
    const char *name;
    char *(*callback)(int, char *);
    void *unmodeled_08;
} GameResourceCommand;

struct SaveDataLeaderSeIndex {
    u8 unmodeled_00[0x100A4];
    u16 leader_se_index;
};

typedef struct {
    u8 unmodeled_00[14];
    u16 sequence_id;
} SoundLoadBuffer;

typedef struct {
    float (*matrix)[4];
    void *lex_file;
    void *texture_file;
    void *id_file;
    void *think_file;
    u8 unmodeled_14[12];
    float matrix_storage[4][4];
} SubMapLoadState;

typedef struct {
    void *first_file;
    void *second_file;
    void *third_file;
    u8 unmodeled_0c[4];
} ResourceFileSet;

extern MotionEntry x1_cfMtnList[31];
extern FaceEntry x1_faceTbl[7];
static const char *AID0[128];
static const char *CID0[54];
static const char *CID1[89];
static const char *CID2[32];
static const char *CID3[29];
static const char *CID4[17];
static const char *CID5[10];
static const char *CID6[81];
static const char *EID0[56];
static const char *EID1[15];
static const char *EID2[7];
static const char *EID3[8];
static const char *EID4[8];
static const char *EID5[7];
static const char *EID6[2];
static const char *EID7[5];
static const char *EID8[4];
static const char *EIDf[34];
static const char *MID0[182];
static const char *MU[131];
static const char *MUF[11];
static const char *MUS[11];
static const char *MUW[21];
static const char *MUX[11];
static const char *RID0[7];
static const char *RID1[14];
static const char *RID2[11];
static const char *TRE[11];
static const char *WID0[11];
static const char *WID1[18];
static const char *WID2[6];
static const char *WID3[9];
static const char *WID4[6];
static const char *WID5[2];
static const char *WID6[50];
static const char *WID7[12];
static const char *WID8[2];
extern GameLoopStatePrefix x1_GameLoopState;
extern const char x1_soundSwdPathFormat[];
extern const char x1_soundSedPathFormat[];
extern const char x1_soundSmdPathFormat[];
extern const char x1_lexSuffix[];
extern const char x1_xtxSuffix[];
extern const char x1_idSuffix[];
extern const char x1_faceSuffix[];
extern const char x1_resourceDumpRowFormat[];
extern const char x1_jntSuffix[];
extern const char x1_motionFpkPathFormat[];
extern const char x1_ResZ8Name[8];
extern const char x1_ResCSName[8];
extern const char x1_ResMOName[8];
extern const char x1_ResKMName[8];
extern const char x1_ResSOName[8];
extern const char x1_ResJRName[8];

/* Original objects of other TUs referenced by this TU's initialized DATA. */
extern const char x1_ResShionCfName[16];
extern const char x1_ResKosmosCfName[16];
extern const char x1_ResChaosCfName[16];
extern const char x1_ResMomoCfName[8];
extern const char x1_ResJrCfName[8];
extern const char x1_ResZiggyCfName[16];
extern const char x1_ResShitanCfName[16];
extern const char x1_ResAllenCfName[16];
extern const char x1_ResOldwCfName[8];
extern const char x1_ResOldmCfName[8];
extern const char x1_ResMiddlemCfName[16];
extern const char x1_ResMiddlewCfName[16];
extern const char x1_ResSoldierwCfName[16];
extern const char x1_ResSoldiermCfName[16];
extern const char x1_ResWomanCfName[16];
extern const char x1_ResYoungmCfName[16];
extern const char x1_ResYoungwCfName[16];
extern const char x1_ResGuno001CfName[16];
extern const char x1_ResGuno301Name[16];
extern const char x1_ResGuno302Name[16];
extern const char x1_ResGuno303Name[16];
extern const char x1_ResGuno304Name[16];
extern const char x1_ResGuno305Name[16];
extern const char x1_ResGuno323Name[16];
extern const char x1_ResGuno324Name[16];
extern const char x1_ResGuno325Name[16];
extern const char x1_ResGuno307Name[16];
static char *command_enenpcse(int command, char *x1_cursor, int mode);
extern int x1_GameDiskChange(int disk_number);
extern void x1_Intermission(int save_number);
extern void x1_SCRIPT_fade(int time);
static char *command_mpeg2_core(int command, char *x1_cursor, int mode);
static int next_arc_size(void *address);
extern void x1_Enemy_LoadPreset(void *address, const char *name);
extern void x1_ACT_init(void);
extern void x1_MapChangeFadeSet(void);
/* A nonzero `flags` is a loader called as (resource type, resource id or name, slot address). */
void *x1_RES_loadFile(int command, int callback, int resource_id, int flags);
static char *search_key(char *x1_cursor, ResourceKeyEntry *table, int *id);
extern int x1_sefLoadEffectCfName(int cf_id, char *effect_name);
extern int x1_sefLoadMemoryEffectCfName(void *data, char *effect_name, int size);
extern void x1_GameCfPlayerLoadResource(int resource_set);
extern void x1_SCRIPT_frameLock2Battle(void);
void *x1_GameResourceRealloc(void *address, int size);
extern void x1_MapReset(void);
extern void x1_xglSoundLoadEffect(const char *name, void *address, int bank);
extern int x1_SsdCheckPlayEffectFileID(u16 file_id);
extern void x1_xglSoundSendSmd(void *address);
extern char *x1_MAP_getPath(char *name);
extern char *x1_MapGetName(int scene_id);
/* OV01's dataThinkNameGet: writes the path of a scene's think file. */
extern int x1_dataThinkNameGet(char *path, int scene_id);
int x1_GameResourceGetIndex(void *address);
static int RES_GetMdlFileNameSub(char *dst, int selector);
int x1_GameResourceSearch(int type, int key);
static int RES_loadFileSubMapSub(char *name, const char *suffix, void *buffer);
static int RES_loadFileSub(int callback, int resource_id, void *address);
u8 x1_ScenePath = 0;

static ResourceKeyEntry CID[8] = {{x1_ResEmptyName, CID0, x1_ResPcPath},   {x1_ResEmptyName, CID1, x1_ResNpcPath},
                                  {x1_ResEmptyName, CID2, x1_ResPplPath},  {x1_ResEmptyName, CID3, x1_ResPplPath},
                                  {x1_ResEmptyName, CID4, x1_ResPplPath},  {x1_ResEmptyName, CID5, x1_ResPplPath},
                                  {x1_ResEmptyName, CID6, x1_ResCitiPath}, {0, 0, 0}};

static ResourceKeyEntry RID[4] = {
    {x1_ResVxName, RID0, x1_ResVxVxPath}, {x1_ResAgName, RID1, x1_ResAgAgPath}, {x1_ResEmptyName, RID2, x1_ResEtcPath}, {0, 0, 0}};

static ResourceKeyEntry WID[10] = {{x1_ResKosName, WID0, x1_ResPcKosPath},  {x1_ResMmoName, WID1, x1_ResPcMmoPath},
                                   {x1_ResZigName, WID2, x1_ResPcZigPath},  {x1_ResJrPrefixName, WID3, x1_ResPcJrPath},
                                   {x1_ResStnName, WID4, x1_ResPcStnPath},  {x1_ResSonName, WID5, x1_ResPcSonPath},
                                   {x1_ResEmptyName, WID6, x1_ResRoboPath}, {x1_ResEmptyName, WID7, x1_ResEnemyPath},
                                   {x1_ResChoName, WID8, x1_ResPcChoPath},  {0, 0, 0}};

static ResourceKeyEntry EID[17] = {{x1_ResGunoName, EID0, x1_ResGunoGunoPath},
                                   {x1_ResUtmaName, EID1, x1_ResUtmaUtmaPath},
                                   {x1_ResUtreName, EID2, x1_ResUtreUtrePath},
                                   {x1_ResUtsoName, EID3, x1_ResUtsoUtsoPath},
                                   {x1_ResUtroName, EID4, x1_ResUtroUtroPath},
                                   {x1_ResFemaName, EID5, x1_ResFemaFemaPath},
                                   {x1_ResFeroName, EID6, x1_ResFeroFeroPath},
                                   {x1_ResFesoName, EID7, x1_ResFesoFesoPath},
                                   {x1_ResFereName, EID8, x1_ResFereFerePath},
                                   {x1_ResSeparatorName, EID8, x1_ResGunoGunoPath},
                                   {x1_ResSeparatorName, EID8, x1_ResGunoGunoPath},
                                   {x1_ResSeparatorName, EID8, x1_ResGunoGunoPath},
                                   {x1_ResSeparatorName, EID8, x1_ResGunoGunoPath},
                                   {x1_ResSeparatorName, EID8, x1_ResGunoGunoPath},
                                   {x1_ResSeparatorName, EID8, x1_ResGunoGunoPath},
                                   {x1_ResBossName, EIDf, x1_ResBossBossPath},
                                   {0, 0, 0}};

static ResourceKeyEntry MID[2] = {{x1_ResEmptyName, MID0, x1_ResMobj000MobjPath}, {0, 0, 0}};

static ResourceKeyEntry AID[2] = {{x1_ResEmptyName, AID0, x1_ResAobj000AccPath}, {0, 0, 0}};

static ResourceKeyEntry MOBJ[10] = {{x1_ResMuName, MU, x1_ResMuobjMUPath},     {x1_ResMuwName, MUW, x1_ResMuwobjMuwPath},
                                    {x1_ResTreName, TRE, x1_ResTreobjTrePath}, {x1_ResTreName, TRE, x1_ResTreobjTrePath},
                                    {x1_ResMuxName, MUX, x1_ResMuxobjMuxPath}, {x1_ResMuxName, MUX, x1_ResMuxobjMuxPath},
                                    {x1_ResMufName, MUF, x1_ResMufobjMufPath}, {x1_ResMufName, MUF, x1_ResMufobjMufPath},
                                    {x1_ResMusName, MUS, x1_ResMusobjMusPath}, {0, 0, 0}};

static ResourceKeyEntry model[9] = {
    {x1_ResCidName, {.children = CID}, x1_ResCharPath},
    {x1_ResCidName, {.children = CID}, x1_ResCharPath},
    {x1_ResRidName, {.children = RID}, x1_ResRoboPath},
    {x1_ResWidName, {.children = WID}, x1_ResWeaponPath},
    {x1_ResEidName, {.children = EID}, x1_ResEnemyPath},
    {x1_ResMidName, {.children = MID}, x1_ResObjPath},
    {x1_ResAidName, {.children = AID}, x1_ResObjPath},
    {x1_ResEmptyName, {.children = MOBJ}, x1_ResObjPath},
    {0, 0, 0},
};

static const char *tbl_0_00366420[SCENE_PATH_COUNT] = {
    x1_ResDataScenePath,         x1_ResDataSceneTestPath,     x1_ResDataSceneCheckPath,    x1_ResDataSceneCfPath,
    x1_ResDataSceneEventPath,    x1_ResDataSceneGashPath,     x1_ResDataSceneFujiPath,     x1_ResDataSceneKojimaPath,
    x1_ResDataSceneSakisakoPath, x1_ResDataSceneKonishiPath,  x1_ResDataSceneKojiPath,     x1_ResDataSceneNvYonePath,
    x1_ResDataSceneNakaharaPath, x1_ResDataSceneYajimaPath,   x1_ResDataSceneKuramotoPath, x1_ResDataSceneKeiichiPath,
    x1_ResDataSceneSatoPath,     x1_ResDataSceneSugisawaPath, x1_ResDataSceneYagiPath,     x1_ResDataSceneItaiPath};

GameResourceEntry x1_GameResource[GAME_RESOURCE_COUNT] = {0};

static const char *CID0[54] = {x1_ResShionShion4Name,
                               x1_ResKosmosName,
                               x1_ResChaosName,
                               x1_ResMomoName,
                               x1_ResJrName,
                               x1_ResZiggyName,
                               x1_ResShitanName,
                               x1_ResShionChName,
                               x1_ResShion1Shion5Name,
                               x1_ResShion2Name,
                               x1_ResShion3Name,
                               x1_ResShionName,
                               x1_ResShion5Shion1Name,
                               x1_ResKosmos1Name,
                               x1_ResKosmos2Name,
                               x1_ResKosmos3Name,
                               x1_ResKosmos5Name,
                               x1_ResChaos1Name,
                               x1_ResChaos2Name,
                               x1_ResMomo1Name,
                               x1_ResMomo2Name,
                               x1_ResMomo3Name,
                               x1_ResMomo4Name,
                               x1_ResJr1Name,
                               x1_ResJr2Name,
                               x1_ResJr3Name,
                               x1_ResZiggy1Name,
                               x1_ResShitan1Name,
                               x1_ResShitan2Name,
                               x1_ResShionHShion4HName,
                               x1_ResKosmosHName,
                               x1_ResChaosHName,
                               x1_ResMomoHName,
                               x1_ResJrHName,
                               x1_ResZiggyHName,
                               x1_ResShitanHName,
                               x1_ResKosmosH1Name,
                               x1_ResKosmosH2Name,
                               x1_ResKosmosH3Name,
                               x1_ResKosmosH4Name,
                               x1_ResKosmosH5Name,
                               x1_ResKosmosH6Name,
                               x1_ResShion1HShion5HName,
                               x1_ResJr1HName,
                               x1_ResShion2HName,
                               x1_ResShion3HName,
                               x1_ResJr4Name,
                               x1_ResShion4HShionHName,
                               x1_ResShion5HShion1HName,
                               x1_ResMomo5Name,
                               x1_ResMomo5HName,
                               x1_ResMomo6Name,
                               x1_ResShion6HName,
                               0};

static const char *CID1[89] = {x1_ResMarglisName,
                               x1_ResMarglis1Name,
                               x1_ResGaignunName,
                               x1_ResGaignun1Name,
                               x1_ResAlbeltName,
                               x1_ResAlbelt1Name,
                               x1_ResAllenName,
                               x1_ResAllen1Name,
                               x1_ResKebinName,
                               x1_ResKebin1Name,
                               x1_ResKebin2Name,
                               x1_ResVirgilName,
                               x1_ResVirgil1Name,
                               x1_ResVirgil2Name,
                               x1_ResVirgil3Name,
                               x1_ResVirgil4Name,
                               x1_ResFriedName,
                               x1_ResEllyName,
                               x1_ResMatehwsName,
                               x1_ResMatehws1Name,
                               x1_ResTonnyName,
                               x1_ResHammerName,
                               x1_ResAndrewName,
                               x1_ResAndrew1Name,
                               x1_ResAndrew2Name,
                               x1_ResAndrew3Name,
                               x1_ResAndrew4Name,
                               x1_ResFebName,
                               x1_ResYuriName,
                               x1_ResJoachimName,
                               x1_ResSellersName,
                               x1_ResMaryName,
                               x1_ResShelleyName,
                               x1_ResAbelName,
                               x1_ResHelmerName,
                               x1_ResVoyagerName,
                               x1_ResMiyukiName,
                               x1_ResLapisName,
                               x1_ResCeciliaName,
                               x1_ResCathName,
                               x1_ResShiDadName,
                               x1_ResShiMamName,
                               x1_ResStepMamName,
                               x1_ResPelegriName,
                               x1_ResTogashiName,
                               x1_ResMoriyamaName,
                               x1_ResHynlinName,
                               x1_ResShalronName,
                               x1_ResKJoachName,
                               x1_ResAndWifeName,
                               x1_ResAndDaugName,
                               x1_ResElly2Name,
                               x1_ResVanName,
                               x1_ResChiefName,
                               x1_ResCecilia1Name,
                               x1_ResCath1Name,
                               x1_ResJoachim1Name,
                               x1_ResMarglisHName,
                               x1_ResAlbeltHName,
                               x1_ResAllenHName,
                               x1_ResKebinHName,
                               x1_ResVirgilHName,
                               x1_ResFriedHName,
                               x1_ResMatehwsHMatehwsName,
                               x1_ResEllyHName,
                               x1_ResKebin1HName,
                               x1_ResVirgil2HName,
                               x1_ResVirgil4HName,
                               x1_ResAndrew5Name,
                               x1_ResAndrew6Name,
                               x1_ResAndrew7Name,
                               x1_ResAndrew8Name,
                               x1_ResAlbelt2HName,
                               x1_ResVirgil1HName,
                               x1_ResVirgil3HName,
                               x1_ResAndrewHAndrewName,
                               x1_ResAndrewHAndrew1Name,
                               x1_ResAndrewHAndrew2Name,
                               x1_ResAndrewHAndrew3Name,
                               x1_ResAndrewHAndrew4Name,
                               x1_ResAndrewHAndrew5Name,
                               x1_ResAndrewHAndrew6Name,
                               x1_ResGaignunHName,
                               x1_ResTonnyHTonnyName,
                               x1_ResHammerHHammerName,
                               x1_ResFeb1Name,
                               x1_ResAlbelt3HName,
                               x1_ResAndrew9Name,
                               0};

static const char *CID2[32] = {x1_ResSpaceName,   x1_ResVecMName,    x1_ResVecM1Name,   x1_ResVecM2Name,
                               x1_ResVecWName,    x1_ResVecW1Name,   x1_ResOffMName,    x1_ResOffM1Name,
                               x1_ResOffM2Name,   x1_ResOffM3Name,   x1_ResOffWName,    x1_ResOffW1Name,
                               x1_ResPilotName,   x1_ResSoldName,    x1_ResEngName,     x1_ResEngOffName,
                               x1_ResSuukiName,   x1_ResRwMName,     x1_ResRwM1Name,    x1_ResRwM2Name,
                               x1_ResRwWName,     x1_ResRwW1Name,    x1_ResRwW2Name,    x1_ResEsoldName,
                               x1_ResBrealMName,  x1_ResBrealM1Name, x1_ResBrealM2Name, x1_ResBrealM3Name,
                               x1_ResBrealM4Name, x1_ResBrealWName,  x1_ResBrealW1Name, 0};

static const char *CID3[29] = {x1_ResCommiName,
                               x1_ResCommi1Name,
                               x1_ResCommi2Name,
                               x1_ResCommi3Name,
                               x1_ResCommi4Name,
                               x1_ResCommi5Name,
                               x1_ResGoveWName,
                               x1_ResGoveW1Name,
                               x1_ResGoveW2Name,
                               x1_ResUSoldName,
                               x1_ResUSpaceName,
                               x1_ResRealMName,
                               x1_ResRealM1Name,
                               x1_ResRealM2Name,
                               x1_ResRealWName,
                               x1_ResRealW1Name,
                               x1_ResRealW2Name,
                               x1_ResRealW2Name,
                               x1_ResRealW2Name,
                               x1_ResRealW2Name,
                               x1_ResRealW2Name,
                               x1_ResRealW2Name,
                               x1_ResRealW2Name,
                               x1_ResRealW2Name,
                               x1_ResRealW2Name,
                               x1_ResRealW2Name,
                               x1_ResRealW2Name,
                               x1_ResUSoldsName,
                               0};

static const char *CID4[17] = {x1_ResDuName,
                               x1_ResDu1Name,
                               x1_ResDu2Name,
                               x1_ResHyakuName,
                               x1_ResAssMName,
                               x1_ResAssM1Name,
                               x1_ResAssM2Name,
                               x1_ResAssWName,
                               x1_ResGoveMName,
                               x1_ResGoveM1Name,
                               x1_ResGoveM2Name,
                               x1_ResGoveM2Name,
                               x1_ResGoveM2Name,
                               x1_ResKanchoName,
                               x1_ResAssM3Name,
                               x1_ResAssM4Name,
                               0};

static const char *CID5[10] = {x1_ResContName,   x1_ResUticMName,  x1_ResUticM1Name, x1_ResUticM2Name, x1_ResUticWName,
                               x1_ResUticW1Name, x1_ResUticW2Name, x1_ResPolMName,   x1_ResPolWName,   0};

static const char *CID6[81] = {x1_ResManAName,    x1_ResManA1Name,   x1_ResManA2Name,
                               x1_ResManBName,    x1_ResManB1Name,   x1_ResManB2Name,
                               x1_ResOjiAName,    x1_ResOjiA1Name,   x1_ResOjiA2Name,
                               x1_ResOjiBName,    x1_ResOjiB1Name,   x1_ResOjiB2Name,
                               x1_ResJijiAName,   x1_ResJijiA1Name,  x1_ResJijiA2Name,
                               x1_ResJijiBName,   x1_ResJijiB1Name,  x1_ResJijiB2Name,
                               x1_ResKidsmAName,  x1_ResKidsmA1Name, x1_ResKidsmA2Name,
                               x1_ResKidsmBName,  x1_ResKidsmB1Name, x1_ResKidsmB2Name,
                               x1_ResBoyAName,    x1_ResBoyA1Name,   x1_ResBoyA2Name,
                               x1_ResBoyBName,    x1_ResBoyB1Name,   x1_ResBoyB2Name,
                               x1_ResWmanAName,   x1_ResWmanA1Name,  x1_ResWmanA2Name,
                               x1_ResWmanBName,   x1_ResWmanB1Name,  x1_ResWmanB2Name,
                               x1_ResObaAName,    x1_ResObaA1Name,   x1_ResObaA2Name,
                               x1_ResObaBName,    x1_ResObaB1Name,   x1_ResObaB2Name,
                               x1_ResBabaAName,   x1_ResBabaA1Name,  x1_ResBabaA2Name,
                               x1_ResBabaBName,   x1_ResBabaB1Name,  x1_ResBabaB2Name,
                               x1_ResKidswAName,  x1_ResKidswA1Name, x1_ResKidswA2Name,
                               x1_ResKidswBName,  x1_ResKidswB1Name, x1_ResKidswB2Name,
                               x1_ResGirlAName,   x1_ResGirlA1Name,  x1_ResGirlA2Name,
                               x1_ResGirlBName,   x1_ResGirlB1Name,  x1_ResGirlB2Name,
                               x1_ResBreadName,   x1_ResBarOjiName,  x1_ResBarMName,
                               x1_ResDoctorName,  x1_ResNurseName,   x1_ResCleChName,
                               x1_ResRobotName,   x1_ResKingName,    x1_ResCleObaName,
                               x1_ResBreadChName, x1_ResInnGirlName, x1_ResMouthName,
                               x1_ResGoroName,    x1_ResPilotNoName, x1_ResKingCatName,
                               x1_ResBartenName,  x1_ResSpyName,     x1_ResInnOjiName,
                               x1_ResScotName,    x1_ResEngOjiName,  0};

static const char *RID0[7] = {
    x1_ResFile01Name, x1_ResFile02Name, x1_ResFile03Name, x1_ResFile04Name, x1_ResFile05Name, x1_ResFile06Name, 0};

static const char *RID1[14] = {x1_ResSuffix01Name, x1_ResSuffix02Name,
                               x1_ResSuffix03Name, x1_ResSuffix04Name,
                               x1_ResSuffix05Name, x1_ResFile01CvName,
                               x1_ResFile01HoName, x1_ResFile01Ho2Name,
                               x1_ResFile02HoName, x1_ResSuffix06Name,
                               x1_ResFile07Name,   x1_ResFile08Name,
                               x1_ResFile09Name,   0};

static const char *RID2[11] = {x1_ResUknGName,
                               x1_ResVx1MName,
                               x1_ResTs01Name,
                               x1_ResUkunBName,
                               x1_ResUkunSName,
                               x1_ResGrFinalName,
                               x1_ResGrHeadName,
                               x1_ResGrHandName,
                               x1_ResGrBodyName,
                               x1_ResGrLegName,
                               0};

static const char *WID0[11] = {x1_ResHw01Name,
                               x1_ResHw02Name,
                               x1_ResHw03Name,
                               x1_ResHw04Name,
                               x1_ResHw05Name,
                               x1_ResHw06Name,
                               x1_ResBw01Name,
                               x1_ResBw02Name,
                               x1_ResBw03Name,
                               x1_ResBw04Name,
                               0};

static const char *WID1[18] = {x1_ResRd01Name, x1_ResRd02Name, x1_ResRd03Name, x1_ResRd04Name, x1_ResRd05Name, x1_ResRd06Name,
                               x1_ResRd07Name, x1_ResRd08Name, x1_ResRd09Name, x1_ResRd10Name, x1_ResRd11Name, x1_ResRd12Name,
                               x1_ResRd13Name, x1_ResRd14Name, x1_ResRd15Name, x1_ResRd16Name, x1_ResRd17Name, 0};

static const char *WID2[6] = {x1_ResSw01Name, x1_ResBw01Name, x1_ResBw02Name, x1_ResBw03Name, x1_ResBw04Name, 0};

static const char *WID3[9] = {x1_ResGun01Name,  x1_ResGun02Name,  x1_ResGun03Name,
                              x1_ResGun04Name,  x1_ResGun05Name,  x1_ResJrHg06Name,
                              x1_ResJrHg07Name, x1_ResJrHg08Name, 0};

static const char *WID4[6] = {x1_ResSw01Name, x1_ResSw02Name, x1_ResSw03Name, x1_ResSw04Name, x1_ResSw05Name, 0};

static const char *WID5[2] = {x1_ResMboxName, 0};

static const char *WID6[50] = {x1_ResAx00Name,   x1_ResBd00Name,   x1_ResBd01Name,  x1_ResWct00Name,  x1_ResHg00Name,
                               x1_ResHg01Name,   x1_ResHmr00Name,  x1_ResDlc00Name, x1_ResHmr02Name,  x1_ResMg00Name,
                               x1_ResMg01Name,   x1_ResRf00Name,   x1_ResRf01Name,  x1_ResRf02Name,   x1_ResBam00Name,
                               x1_ResBs00Name,   x1_ResDrl00Name,  x1_ResDrl01Name, x1_ResLsr00Name,  x1_ResPbk00Name,
                               x1_ResFl00Name,   x1_ResGnd00Name,  x1_ResGlg00Name, x1_ResHb00Name,   x1_ResMsp00Name,
                               x1_ResMsp02Name,  x1_ResBl00Name,   x1_ResCb00Name,  x1_ResEac00Name,  x1_ResBp00Name,
                               x1_ResLgc00Name,  x1_ResAmp02Name,  x1_ResMsp01Name, x1_ResMsp03Name,  x1_ResShb00Name,
                               x1_ResFsd00Name,  x1_ResVsd00Name,  x1_ResBbc00Name, x1_ResBw00Name,   x1_ResEad00Name,
                               x1_ResEcm01Name,  x1_ResEcm02Name,  x1_ResSmp01Name, x1_ResWire00Name, x1_ResSol00Name,
                               x1_ResDeff00Name, x1_ResGlg00RName, x1_ResHb00RName, x1_ResMsp02RName, 0};

static const char *WID7[12] = {x1_ResAcc018Name, x1_ResAcc028Name, x1_ResAcc029Name,  x1_ResAcc030Name,
                               x1_ResAcc031Name, x1_ResAcc032Name, x1_ResAcc033Name,  x1_ResAcc034Name,
                               x1_ResAcc035Name, x1_ResAcc036Name, x1_ResEwpHg01Name, 0};

static const char *WID8[2] = {x1_ResWingName, 0};

static const char *EID0[56] = {
    x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name, x1_ResFile004Name, x1_ResFile005Name, x1_ResFile006Name, x1_ResFile007Name,
    x1_ResFile008Name, x1_ResFile009Name, x1_ResFile010Name, x1_ResFile011Name, x1_ResFile012Name, x1_ResFile013Name, x1_ResFile014Name,
    x1_ResFile015Name, x1_ResFile016Name, x1_ResFile017Name, x1_ResFile018Name, x1_ResFile019Name, x1_ResFile020Name, x1_ResFile021Name,
    x1_ResFile022Name, x1_ResFile023Name, x1_ResFile024Name, x1_ResFile025Name, x1_ResFile301Name, x1_ResFile302Name, x1_ResFile303Name,
    x1_ResFile304Name, x1_ResFile305Name, x1_ResFile306Name, x1_ResFile307Name, x1_ResFile308Name, x1_ResFile309Name, x1_ResFile310Name,
    x1_ResFile311Name, x1_ResFile312Name, x1_ResFile313Name, x1_ResFile314Name, x1_ResFile315Name, x1_ResFile316Name, x1_ResFile317Name,
    x1_ResFile318Name, x1_ResFile319Name, x1_ResFile320Name, x1_ResFile321Name, x1_ResFile322Name, x1_ResFile323Name, x1_ResFile324Name,
    x1_ResFile325Name, x1_ResEmptyName,   x1_ResEmptyName,   x1_ResEmptyName,   x1_ResEmptyName,   x1_ResFile114Name, 0};

static const char *EID1[15] = {x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name, x1_ResFile004Name, x1_ResFile005Name,
                               x1_ResFile006Name, x1_ResFile007Name, x1_ResFile008Name, x1_ResFile009Name, x1_ResFile010Name,
                               x1_ResFile011Name, x1_ResFile012Name, x1_ResFile013Name, x1_ResFile014Name, 0};

static const char *EID2[7] = {
    x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name, x1_ResFile004Name, x1_ResFile005Name, x1_ResFile006Name, 0};

static const char *EID3[8] = {x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name, x1_ResFile004Name,
                              x1_ResFile005Name, x1_ResFile006Name, x1_ResFile007Name, 0};

static const char *EID4[8] = {x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name, x1_ResFile004Name,
                              x1_ResFile005Name, x1_ResFile006Name, x1_ResFile007Name, 0};

static const char *EID5[7] = {
    x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name, x1_ResFile004Name, x1_ResFile005Name, x1_ResFile006Name, 0};

static const char *EID6[2] = {x1_ResFile001Name, 0};

static const char *EID7[5] = {x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name, x1_ResFile004Name, 0};

static const char *EID8[4] = {x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name, 0};

static const char *EIDf[34] = {x1_ResFile001Name, x1_ResFile002Name,
                               x1_ResFile003Name, x1_ResFile004Name,
                               x1_ResFile005Name, x1_ResFile006Name,
                               x1_ResFile007Name, x1_ResFile008Name,
                               x1_ResFile009Name, x1_ResFile010Name,
                               x1_ResFile011Name, x1_ResFile012Name,
                               x1_ResFile013Name, x1_ResFile014Name,
                               x1_ResFile015Name, x1_ResFile016Name,
                               x1_ResFile017Name, x1_ResFile018Name,
                               x1_ResFile019Name, x1_ResFile020Name,
                               x1_ResFile021Name, x1_ResFile022Name,
                               x1_ResFile023Name, x1_ResFile024Name,
                               x1_ResFile025Name, x1_ResFile026Name,
                               x1_ResFile027Name, x1_ResFile028Name,
                               x1_ResFile029Name, x1_ResFile030Name,
                               x1_ResFile031Name, x1_ResFile032Name,
                               x1_ResFile033Name, 0};

static const char *MID0[182] = {
    x1_ResFile000Name, x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name, x1_ResFile004Name, x1_ResFile005Name, x1_ResFile006Name,
    x1_ResFile007Name, x1_ResFile008Name, x1_ResFile009Name, x1_ResFile010Name, x1_ResFile011Name, x1_ResFile012Name, x1_ResFile013Name,
    x1_ResFile014Name, x1_ResFile015Name, x1_ResFile016Name, x1_ResFile017Name, x1_ResFile018Name, x1_ResFile019Name, x1_ResFile020Name,
    x1_ResFile021Name, x1_ResFile022Name, x1_ResFile023Name, x1_ResFile024Name, x1_ResFile025Name, x1_ResFile026Name, x1_ResFile027Name,
    x1_ResFile028Name, x1_ResFile029Name, x1_ResFile030Name, x1_ResFile031Name, x1_ResFile032Name, x1_ResFile033Name, x1_ResFile034Name,
    x1_ResFile035Name, x1_ResFile036Name, x1_ResFile037Name, x1_ResFile038Name, x1_ResFile039Name, x1_ResFile040Name, x1_ResFile041Name,
    x1_ResFile042Name, x1_ResFile043Name, x1_ResFile044Name, x1_ResFile045Name, x1_ResFile046Name, x1_ResFile047Name, x1_ResFile048Name,
    x1_ResFile049Name, x1_ResFile050Name, x1_ResFile051Name, x1_ResFile052Name, x1_ResFile053Name, x1_ResFile054Name, x1_ResFile055Name,
    x1_ResFile056Name, x1_ResFile057Name, x1_ResFile058Name, x1_ResFile059Name, x1_ResFile060Name, x1_ResFile061Name, x1_ResFile062Name,
    x1_ResFile063Name, x1_ResFile064Name, x1_ResFile065Name, x1_ResFile066Name, x1_ResFile067Name, x1_ResFile068Name, x1_ResFile069Name,
    x1_ResFile070Name, x1_ResFile071Name, x1_ResFile072Name, x1_ResFile073Name, x1_ResFile074Name, x1_ResFile075Name, x1_ResFile076Name,
    x1_ResFile077Name, x1_ResFile078Name, x1_ResFile079Name, x1_ResFile080Name, x1_ResFile081Name, x1_ResFile082Name, x1_ResFile083Name,
    x1_ResFile084Name, x1_ResFile085Name, x1_ResFile086Name, x1_ResFile087Name, x1_ResFile088Name, x1_ResFile089Name, x1_ResFile090Name,
    x1_ResFile091Name, x1_ResFile092Name, x1_ResFile093Name, x1_ResFile094Name, x1_ResFile095Name, x1_ResFile096Name, x1_ResFile097Name,
    x1_ResFile098Name, x1_ResFile099Name, x1_ResFile100Name, x1_ResFile101Name, x1_ResFile102Name, x1_ResFile103Name, x1_ResFile104Name,
    x1_ResFile105Name, x1_ResFile106Name, x1_ResFile107Name, x1_ResFile108Name, x1_ResFile109Name, x1_ResFile110Name, x1_ResFile111Name,
    x1_ResFile112Name, x1_ResFile113Name, x1_ResFile114Name, x1_ResFile115Name, x1_ResFile116Name, x1_ResFile117Name, x1_ResFile118Name,
    x1_ResFile119Name, x1_ResFile120Name, x1_ResFile121Name, x1_ResFile122Name, x1_ResFile123Name, x1_ResFile124Name, x1_ResFile125Name,
    x1_ResFile126Name, x1_ResFile127Name, x1_ResFile128Name, x1_ResFile129Name, x1_ResFile130Name, x1_ResFile131Name, x1_ResFile132Name,
    x1_ResFile133Name, x1_ResFile134Name, x1_ResFile135Name, x1_ResFile136Name, x1_ResFile137Name, x1_ResFile138Name, x1_ResFile139Name,
    x1_ResFile140Name, x1_ResFile141Name, x1_ResFile142Name, x1_ResFile143Name, x1_ResFile144Name, x1_ResFile145Name, x1_ResFile146Name,
    x1_ResFile147Name, x1_ResFile148Name, x1_ResFile149Name, x1_ResFile150Name, x1_ResFile151Name, x1_ResFile152Name, x1_ResFile153Name,
    x1_ResFile154Name, x1_ResFile155Name, x1_ResFile156Name, x1_ResFile157Name, x1_ResFile158Name, x1_ResFile159Name, x1_ResFile160Name,
    x1_ResFile161Name, x1_ResFile162Name, x1_ResFile163Name, x1_ResFile164Name, x1_ResFile165Name, x1_ResFile166Name, x1_ResFile167Name,
    x1_ResFile168Name, x1_ResFile169Name, x1_ResFile170Name, x1_ResFile171Name, x1_ResFile172Name, x1_ResFile173Name, x1_ResFile174Name,
    x1_ResFile175Name, x1_ResFile176Name, x1_ResFile177Name, x1_ResFile178Name, x1_ResFile179Name, x1_ResFile180Name, 0};

static const char *AID0[128] = {x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name, x1_ResFile004Name,
                                x1_ResFile005Name, x1_ResFile006Name, x1_ResFile007Name, x1_ResFile008Name,
                                x1_ResFile009Name, x1_ResFile010Name, x1_ResFile011Name, x1_ResFile012Name,
                                x1_ResFile013Name, x1_ResFile014Name, x1_ResFile015Name, x1_ResFile016Name,
                                x1_ResFile017Name, x1_ResFile018Name, x1_ResFile019Name, x1_ResFile020Name,
                                x1_ResFile021Name, x1_ResFile022Name, x1_ResFile023Name, x1_ResFile024Name,
                                x1_ResFile025Name, x1_ResFile026Name, x1_ResFile027Name, x1_ResFile028Name,
                                x1_ResFile029Name, x1_ResFile030Name, x1_ResFile031Name, x1_ResFile032Name,
                                x1_ResFile033Name, x1_ResFile034Name, x1_ResFile035Name, x1_ResFile036Name,
                                x1_ResFile037Name, x1_ResFile038Name, x1_ResFile039Name, x1_ResFile040Name,
                                x1_ResFile041Name, x1_ResFile042Name, x1_ResFile043Name, x1_ResFile044Name,
                                x1_ResFile045Name, x1_ResFile046Name, x1_ResFile047Name, x1_ResFile048Name,
                                x1_ResFile049Name, x1_ResFile050Name, x1_ResFile051Name, x1_ResFile052Name,
                                x1_ResFile053Name, x1_ResFile054Name, x1_ResFile055Name, x1_ResFile056Name,
                                x1_ResFile057Name, x1_ResFile058Name, x1_ResFile059Name, x1_ResFile060Name,
                                x1_ResFile061Name, x1_ResFile062Name, x1_ResFile063Name, x1_ResFile064Name,
                                x1_ResFile065Name, x1_ResFile066Name, x1_ResFile067Name, x1_ResFile068Name,
                                x1_ResFile069Name, x1_ResFile070Name, x1_ResFile071Name, x1_ResFile072Name,
                                x1_ResFile073Name, x1_ResFile074Name, x1_ResFile075Name, x1_ResFile076Name,
                                x1_ResFile077Name, x1_ResFile078Name, x1_ResFile079Name, x1_ResFile080Name,
                                x1_ResFile081Name, x1_ResFile082Name, x1_ResFile083Name, x1_ResFile084Name,
                                x1_ResFile085Name, x1_ResFile086Name, x1_ResFile087Name, x1_ResFile088Name,
                                x1_ResFile089Name, x1_ResFile090Name, x1_ResFile091Name, x1_ResFile092Name,
                                x1_ResFile093Name, x1_ResFile094Name, x1_ResFile095Name, x1_ResFile096Name,
                                x1_ResFile097Name, x1_ResFile098Name, x1_ResFile099Name, x1_ResFile100Name,
                                x1_ResFile101Name, x1_ResFile102Name, x1_ResFile103Name, x1_ResFile104Name,
                                x1_ResFile105Name, x1_ResFile106Name, x1_ResFile107Name, x1_ResFile108Name,
                                x1_ResFile109Name, x1_ResFile110Name, x1_ResFile111Name, x1_ResFile112Name,
                                x1_ResFile113Name, x1_ResFile114Name, x1_ResFile115Name, x1_ResFile116Name,
                                x1_ResFile117Name, x1_ResFile118Name, x1_ResFile119Name, x1_ResFile120Name,
                                x1_ResFile121Name, x1_ResFile122Name, x1_ResFile123Name, x1_ResFile124Name,
                                x1_ResFile125Name, x1_ResFile126Name, x1_ResFile127Name, 0};

static const char *MU[131] = {x1_ResFile001Name,
                              x1_ResFile002Name,
                              x1_ResFile003Name,
                              x1_ResFile004Name,
                              x1_ResFile005Name,
                              x1_ResFile006Name,
                              x1_ResFile007Name,
                              x1_ResFile008Name,
                              x1_ResFile009Name,
                              x1_ResFile010Name,
                              x1_ResFile011Name,
                              x1_ResFile012Name,
                              x1_ResFile013Name,
                              x1_ResFile014Name,
                              x1_ResFile015Name,
                              x1_ResFile016Name,
                              x1_ResFile017Name,
                              x1_ResFile018Name,
                              x1_ResFile019Name,
                              x1_ResFile020Name,
                              x1_ResFile021Name,
                              x1_ResFile022Name,
                              x1_ResFile023Name,
                              x1_ResFile024Name,
                              x1_ResFile025Name,
                              x1_ResFile026Name,
                              x1_ResFile027Name,
                              x1_ResFile028Name,
                              x1_ResFile029Name,
                              x1_ResFile030Name,
                              x1_ResFile031Name,
                              x1_ResFile032Name,
                              x1_ResFile033Name,
                              x1_ResFile034Name,
                              x1_ResFile035Name,
                              x1_ResFile036Name,
                              x1_ResFile037Name,
                              x1_ResFile038Name,
                              x1_ResFile039Name,
                              x1_ResFile040Name,
                              x1_ResFile041Name,
                              x1_ResFile042Name,
                              x1_ResFile043Name,
                              x1_ResFile044Name,
                              x1_ResFile045Name,
                              x1_ResFile046Name,
                              x1_ResFile047Name,
                              x1_ResFile048Name,
                              x1_ResFile049Name,
                              x1_ResFile050Name,
                              x1_ResFile051Name,
                              x1_ResFile052Name,
                              x1_ResFile053Name,
                              x1_ResFile054Name,
                              x1_ResFile055Name,
                              x1_ResFile056Name,
                              x1_ResFile057Name,
                              x1_ResFile058Name,
                              x1_ResFile059Name,
                              x1_ResFile060Name,
                              x1_ResFile061Name,
                              x1_ResFile062Name,
                              x1_ResFile063Name,
                              x1_ResFile064Name,
                              x1_ResFile065Name,
                              x1_ResFile066Name,
                              x1_ResFile067Name,
                              x1_ResFile068Name,
                              x1_ResFile069Name,
                              x1_ResFile070Name,
                              x1_ResFile071Name,
                              x1_ResFile072Name,
                              x1_ResFile073Name,
                              x1_ResFile074Name,
                              x1_ResFile075Name,
                              x1_ResFile076Name,
                              x1_ResFile077Name,
                              x1_ResFile078Name,
                              x1_ResFile079Name,
                              x1_ResFile080Name,
                              x1_ResFile081Name,
                              x1_ResFile082Name,
                              x1_ResFile083Name,
                              x1_ResFile084Name,
                              x1_ResFile085Name,
                              x1_ResFile086Name,
                              x1_ResFile087Name,
                              x1_ResFile088Name,
                              x1_ResFile089Name,
                              x1_ResFile090Name,
                              x1_ResFile091Name,
                              x1_ResFile092Name,
                              x1_ResFile093Name,
                              x1_ResFile094Name,
                              x1_ResFile095Name,
                              x1_ResFile096Name,
                              x1_ResFile097Name,
                              x1_ResFile098Name,
                              x1_ResFile099Name,
                              x1_ResFile100Name,
                              x1_ResFile101Name,
                              x1_ResFile102Name,
                              x1_ResFile103Name,
                              x1_ResFile104Name,
                              x1_ResFile105Name,
                              x1_ResFile106Name,
                              x1_ResFile107Name,
                              x1_ResFile108Name,
                              x1_ResFile109Name,
                              x1_ResFile110Name,
                              x1_ResFile111Name,
                              x1_ResFile112Name,
                              x1_ResFile113Name,
                              x1_ResFile114Name,
                              x1_ResFile115Name,
                              x1_ResFile116Name,
                              x1_ResFile117Name,
                              x1_ResFile118Name,
                              x1_ResFile119Name,
                              x1_ResFile120Name,
                              x1_ResFile121Name,
                              x1_ResFile122Name,
                              x1_ResFile123Name,
                              x1_ResFile124Name,
                              x1_ResFile125Name,
                              x1_ResFile126Name,
                              x1_ResFile127Name,
                              x1_ResFile128Name,
                              x1_ResFile129Name,
                              x1_ResFile130Name,
                              0};

static const char *MUW[21] = {
    x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name, x1_ResFile004Name, x1_ResFile005Name, x1_ResFile006Name, x1_ResFile007Name,
    x1_ResFile008Name, x1_ResFile009Name, x1_ResFile010Name, x1_ResFile011Name, x1_ResFile012Name, x1_ResFile013Name, x1_ResFile014Name,
    x1_ResFile015Name, x1_ResFile016Name, x1_ResFile017Name, x1_ResFile018Name, x1_ResFile019Name, x1_ResFile020Name, 0};

static const char *TRE[11] = {x1_ResFile001Name,
                              x1_ResFile002Name,
                              x1_ResFile003Name,
                              x1_ResFile004Name,
                              x1_ResFile005Name,
                              x1_ResFile006Name,
                              x1_ResFile007Name,
                              x1_ResFile008Name,
                              x1_ResFile009Name,
                              x1_ResFile010Name,
                              0};

static const char *MUX[11] = {x1_ResFile001Name,
                              x1_ResFile002Name,
                              x1_ResFile003Name,
                              x1_ResFile004Name,
                              x1_ResFile005Name,
                              x1_ResFile006Name,
                              x1_ResFile007Name,
                              x1_ResFile008Name,
                              x1_ResFile009Name,
                              x1_ResFile010Name,
                              0};

static const char *MUF[11] = {x1_ResFile001Name,
                              x1_ResFile002Name,
                              x1_ResFile003Name,
                              x1_ResFile004Name,
                              x1_ResFile005Name,
                              x1_ResFile006Name,
                              x1_ResFile007Name,
                              x1_ResFile008Name,
                              x1_ResFile009Name,
                              x1_ResFile010Name,
                              0};

static const char *MUS[11] = {x1_ResFile001Name,
                              x1_ResFile002Name,
                              x1_ResFile003Name,
                              x1_ResFile004Name,
                              x1_ResFile005Name,
                              x1_ResFile006Name,
                              x1_ResFile007Name,
                              x1_ResFile008Name,
                              x1_ResFile009Name,
                              x1_ResFile010Name,
                              0};

void (*x1_GameResourceReadFileCallback)(void) = 0;

static GameResourceCommand command[24];

static const char *tbl_1_00366470[7];

static char dummy_3[15];

static const char root_4[6];

static const char dummy_5[6];

static char base_6[13];

static char base_7[29];

static char base_8[24];

static const char base_9[6];

static char base_2[18];

static const char *tbl_1_00366470[7] = {x1_ResEmptyName, x1_ResSOName, x1_ResKMName, x1_ResCSName, x1_ResMOName, x1_ResJRName, x1_ResZ8Name};

static char base_2[18] = "data\\movie\\mpeg2\\";

static char dummy_3[15] = "data\\map\\dummy";

static char base_6[13] = "data\\motion\\";

static char base_7[29] = "data\\movie\\small\\mvs0000.ipu";

static char base_8[24] = "data\\texture\\fm0000.xtx";

const char x1_lexSuffix[8] = ".lex";

const char x1_xtxSuffix[8] = ".xtx";

const char x1_idSuffix[8] = ".id";

static const char root_4[6] = "data\\";

static const char dummy_5[6] = "dummy";

const char x1_faceSuffix[8] = "_face";

const char x1_jntSuffix[8] = ".jnt";

static const char base_9[6] = "data\\";

unsigned char x1_ModelPath = 0;

/* Face id tables, referenced by faceTbl. */
static u16 facePC[54];

static u16 faceNPC[89];

static u16 facePPL1[32];

static u16 facePPL2[29];

static u16 facePPL3[17];

static u16 facePPL4[10];

static u16 faceNPC[89] = {0,   0,   258, 0,   5,   0,   5,   0,   263, 266, 0,   266, 269, 269, 269, 269, 269, 0,
                          0,   0,   275, 0,   0,   0,   279, 279, 279, 279, 0,   0,   0,   0,   0,   0,   0,   0,
                          0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
                          0,   0,   311, 286, 0,   0,   0,   0,   324, 0,   0,   0,   0,   0,   324, 279, 279, 279,
                          279, 315, 324, 324, 332, 333, 334, 335, 336, 337, 338, 0,   0,   0,   0,   0,   332};

static u16 facePPL1[32] = {0,   0, 0, 0, 0, 0, 517, 0, 0, 0,   0,   0,   0,   0,   0,   0,
                           769, 0, 0, 0, 0, 0, 0,   0, 0, 537, 537, 537, 537, 537, 542, 542};

static u16 facePPL2[29] = {0, 0,   0,   0, 0, 0, 0, 783, 783, 783, 0, 0, 0, 780, 780,
                           0, 783, 783, 0, 0, 0, 0, 0,   0,   0,   0, 0, 0, 0};

static u16 facePPL3[17] = {0, 0, 0, 514, 0, 772, 773, 0, 0, 0, 1033, 1033, 1033, 1033, 309, 1031, 772};

static u16 facePPL4[10] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

MotionEntry x1_cfMtnList[31] = {
    {.name = x1_ResShionCfName, .ids = {1, 9, 10, 11, 12, 13, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResKosmosCfName, .ids = {2, 14, 15, 16, 17, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResChaosCfName, .ids = {3, 18, 19, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResMomoCfName, .ids = {4, 20, 21, 22, 23, 50, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResJrCfName, .ids = {5, 24, 25, 26, 47, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResZiggyCfName, .ids = {6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResShitanCfName, .ids = {7, 28, 29, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResAllenCfName, .ids = {263, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResOldwCfName, .ids = {1579, 1582, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResOldmCfName, .ids = {1549, 1552, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResMiddlemCfName, .ids = {1543, 1546, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResMiddlewCfName, .ids = {1573, 1576, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResSoldierwCfName, .ids = {1289, 542, 523, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResSoldiermCfName, .ids = {526, 536, 525, 513, 527, 1288, 537, 519, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResWomanCfName, .ids = {1567, 1570, 783, 533, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResYoungmCfName, .ids = {1537, 1540, 780, 530, 529, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResYoungwCfName, .ids = {1591, 1594, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResGuno001CfName, .ids = {16385, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResGuno301Name, .ids = {16410, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResGuno302Name, .ids = {16411, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResGuno303Name, .ids = {16412, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResGuno304Name, .ids = {16413, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResGuno305Name, .ids = {16414, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResGuno323Name, .ids = {16432, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResGuno324Name, .ids = {16433, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResGuno325Name, .ids = {16434, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResGuno301Name, .ids = {16410, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResGuno302Name, .ids = {16411, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResGuno303Name, .ids = {16412, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = x1_ResGuno307Name, .ids = {16416, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {.name = 0, .ids = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}}};

FaceEntry x1_faceTbl[7] = {{.table = facePC, .count = 54, .group = 0},
                        {.table = faceNPC, .count = 89, .group = 256},
                        {.table = facePPL1, .count = 32, .group = 512},
                        {.table = facePPL2, .count = 29, .group = 768},
                        {.table = facePPL3, .count = 17, .group = 1024},
                        {.table = facePPL4, .count = 10, .group = 1280},
                        {.table = 0, .count = 0, .group = 0}};

static u16 facePC[54] = {0x0000, 0x0001, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0001, 0x0001,
                         0x0001, 0x0001, 0x0001, 0x0002, 0x0002, 0x0002, 0x0002, 0x0003, 0x0003, 0x0004, 0x0004,
                         0x0004, 0x0004, 0x0005, 0x0005, 0x0005, 0x0006, 0x0000, 0x0000, 0x001E, 0x0000, 0x0000,
                         0x0000, 0x0000, 0x0000, 0x0000, 0x001F, 0x001F, 0x001F, 0x001F, 0x0025, 0x001F, 0x001E,
                         0x0022, 0x001E, 0x001E, 0x0005, 0x001E, 0x001E, 0x0004, 0x0021, 0x0004, 0x001E};

static u8 arcno;

static u32 *arcfileaddr;

static int arcfilepreload;

static EnemySeEntry EnemySeBank[ENEMY_SE_BANK_COUNT];

static char foot_name[16];

static char env_name[0x10];

typedef struct {
    u32 signature;
} SceneTextHeader;

typedef union {
    SceneTextHeader header;
    u8 text[SCENE_TXT_SIZE];
} SceneTextBuffer;

static SceneTextBuffer scene_txt_buffer;

static u32 archeader[ARC_HEADER_WORDS];

static u8 GameResourceWorkReloadTable[0x80];

static u8 GameResourceWorkReloadLeader;

static void default_callback(void) {
    x1_xglSleep();
}

const char *x1_RES_getPath(void) {
    if (x1_ScenePath >= SCENE_PATH_COUNT)
        x1_ScenePath = 0;
    return tbl_0_00366420[x1_ScenePath];
}

/*
 * Appends the scene script name for resource_id (cf or ev prefix, scene number,
 * .txt) to the current scene directory in path. Returns a pointer to the "txt" extension.
 */
static char *RES_getScenePath(char *path, int resource_id) {
    const char *scene_path = x1_RES_getPath();
    int scene_id;

    while ((*path = *scene_path) != 0) {
        path++;
        scene_path++;
    }

    if (resource_id <= RES_SCENE_ID_MASK) {
        path[0] = 'c';
        path[1] = 'f';
    } else {
        path[0] = 'e';
        path[1] = 'v';
    }

    scene_id = resource_id & RES_SCENE_ID_MASK;

    path[5] = '0' + scene_id % 10;
    scene_id /= 10;
    path[4] = '0' + scene_id % 10;
    scene_id /= 10;
    path[3] = '0' + scene_id % 10;
    scene_id /= 10;
    path[2] = '0' + scene_id % 10;
    path[6] = '.';
    path[7] = 't';
    path[8] = 'x';
    path[9] = 't';
    path[10] = 0;

    return path + 7;
}

/* Returns the effect bank address assigned to sound_id, or -1 when no bank has it. */
int x1_RES_GetEnemySeBank(int sound_id) {
    int index = 0;
    int bank = ENEMY_SE_BANK_ADDRESS_BASE;

    for (; index < ENEMY_SE_BANK_COUNT; index++) {
        if (EnemySeBank[index].id == sound_id)
            return bank;
        bank += ENEMY_SE_BANK_STRIDE;
    }
    return -1;
}

int x1_RES_GetEnemySeType(int sound_id) {
    int index;

    for (index = 0; index < ENEMY_SE_BANK_COUNT; index++) {
        if (EnemySeBank[index].id == sound_id)
            return EnemySeBank[index].type;
    }
    return -1;
}

int x1_RES_GetEnemySeFoot(int sound_id) {
    int index;

    for (index = 0; index < ENEMY_SE_BANK_COUNT; index++) {
        if (EnemySeBank[index].id == sound_id)
            return EnemySeBank[index].foot;
    }
    return -1;
}

const char *x1_RES_GetEnemySeName(int index) {
    if (index < ENEMY_SE_BANK_COUNT)
        return EnemySeBank[index].name;
    return 0;
}

/* Returns the first id of the cfMtnList group that contains id, or 1 when none does. */
static int RES_GetMotBaseID(int id) {
    MotionEntry *entry = x1_cfMtnList;
    u16 *slot;
    u16 base;

    id &= 0xffff;
    while (entry->name != 0) {
        slot = entry->ids;
        base = *slot;
        while (*slot != 0) {
            if (*slot == id)
                return base;
            slot++;
        }
        entry++;
    }
    return 1;
}

/*
 * Maps a face id through the faceTbl entry of its group. Returns the face id
 * unchanged when that table has no entry for it.
 */
static int convert_face(int value) {
    FaceEntry *entry = x1_faceTbl;
    int face = value;
    int key = face & 0x7f00;
    u16 converted;

    face &= 0xffff;

    while (entry->count != 0) {
        if (entry->group == key) {
            converted = entry->table[face & 0xff];
            if (converted != 0)
                face = converted;
            break;
        }
        entry++;
    }
    return face;
}

/*
 * Converts a lookup type and key to the form the resource table stores: face
 * and motion ids are mapped, named motions get a tag, and file keys become the
 * slot index. Returns 1 when the key was converted.
 */
static int resource_typeid_translate(int index, int *type, int *key) {
    switch ((unsigned short)*type) {
    case RES_TYPE_MODEL:
        if ((*key & RES_ID_FACE_MASK) == RES_ID_FACE) {
            *key = convert_face(*key & 0xFFFF) + RES_ID_FACE;
            return 1;
        }
        return 0;
    case RES_TYPE_MOTION:
        if (*key <= RES_ID_MOTION_BASE_MAX) {
            *key = RES_GetMotBaseID(*key);
            return 1;
        }
        return 0;
    case RES_TYPE_MOTION_NAMED:
        *type = RES_TYPE_MOTION;
        *key = index | RES_ID_MOTION_NAMED_TAG;
        return 1;
    case RES_TYPE_FILE: *key = index; return 1;
    default: return 0;
    }
}

/*
 * Returns the index of the first resource matching type and key, where -1 matches
 * any value. Returns -1 for file-type searches and when nothing matches.
 */
int x1_GameResourceSearch(int type, int key) {
    int index;
    int resource_type;
    int resource_key;

    if (type == RES_TYPE_FILE)
        return -1;
    index = 0;
    while (index < GAME_RESOURCE_COUNT) {
        resource_type = type;
        resource_key = key;
        resource_typeid_translate(index, &resource_type, &resource_key);
        if ((type == -1 || x1_GameResource[index].state == resource_type) &&
            (key == -1 || x1_GameResource[index].handle == resource_key))
            return index;
        index++;
    }
    return -1;
}

static int resource_get_free(void) {
    int index;

    for (index = 0; index < GAME_RESOURCE_COUNT; index++) {
        if (x1_GameResource[index].state == GAME_RESOURCE_FREE)
            return index;
    }
    return -1;
}

/* Returns the address of the first free resource slot, but not below RES_WORK_BASE. */
void *x1_GameResourceGetFreeAddr(void) {
    unsigned char *free_address = x1_GameResource[resource_get_free()].address;

    /* Fixed EE RAM addresses, like the resource buffers of GameResourceInit. */
    if (free_address <= (unsigned char *)(RES_WORK_BASE - 1))
        return (void *)RES_WORK_BASE;
    return free_address;
}

/*
 * Returns the address of the first free slot larger than size. When no slot fits,
 * it sets the reload flag and returns RES_WORK_BASE.
 */
unsigned char *x1_GameResourceWorkAlloc(int size) {
    int index;
    GameResourceEntry *entry;

    GameResourceWorkReloadLeader = 0;
    entry = x1_GameResource;
    GameResourceWorkReloadTable[0] = 0;
    index = 0;
    do {
        if (entry->state == GAME_RESOURCE_FREE) {
            if (entry->size > size)
                return entry->address;
            break;
        }
        index++;
        entry++;
    } while (index < GAME_RESOURCE_COUNT);
    GameResourceWorkReloadTable[0] = 1;
    return (unsigned char *)RES_WORK_BASE;
}

/*
 * Reloads the current scene after GameResourceWorkAlloc could not fit a block;
 * otherwise sets the map change fade.
 */
void x1_GameResourceWorkReload(void) {
    if (GameResourceWorkReloadTable[0] != 0) {
        x1_ACT_init();
        x1_GameResourceLoad(x1_GameLoopState.scene_id);
        return;
    }
    x1_MapChangeFadeSet();
}

/*
 * Carves size bytes (rounded up to 64) from the first free slot, splitting the slot
 * in two. Returns the address, or 0 when no slot is free.
 */
void *x1_GameResourceAlloc(int size) {
    int index;

    index = resource_get_free();
    if (index == -1)
        return 0;

    size = (size + 63) & ~63;
    x1_GameResource[index + 1].address = x1_GameResource[index].address + size;
    x1_GameResource[index + 1].size = x1_GameResource[index].size - size;
    x1_GameResource[index].size = size;
    x1_GameResource[index].state = RES_TYPE_ALLOC;
    x1_GameResource[index].handle = x1_xglSRand();
    return x1_GameResource[index].address;
}

/*
 * Resizes the block at address to size (rounded up to 64) by taking or giving back
 * space from the following free slot. Returns address, or 0 when the block cannot grow.
 */
void *x1_GameResourceRealloc(void *address, int size) {
    int index;
    int combined_size;
    unsigned char *old_address;

    index = x1_GameResourceGetIndex(address);
    if (index < 0)
        return 0;
    if (x1_GameResource[index + 1].state == GAME_RESOURCE_FREE) {
        combined_size = x1_GameResource[index].size + x1_GameResource[index + 1].size;
        size = (size + 63) & ~63;
        old_address = x1_GameResource[index].address;
        x1_GameResource[index].size = size;
        x1_GameResource[index + 1].address = old_address + size;
        x1_GameResource[index + 1].size = combined_size - size;
        return address;
    }
    return 0;
}

/*
 * Copies the next entry of the scene archive to address, extracting ARX-compressed
 * data, and returns its size. The first call also reads the archive header.
 */
static int next_arc_size(void *address) {
    u8 *source;
    int size;
    int remaining;
    u32 *dst;
    u32 *src;

    if (arcno == 0) {
        dst = archeader;
        src = arcfileaddr;
        remaining = *arcfileaddr >> 2;
        while (remaining >= 0) {
            *dst = *src;
            src++;
            dst++;
            remaining--;
        }
        size = archeader[1];
        source = (u8 *)arcfileaddr + ((archeader[0] + 0x40) & 0xFFFFFFC0);
    } else {
        size = archeader[arcno + 1] - archeader[arcno];
        source = (u8 *)arcfileaddr + ((archeader[0] + 0x40) & 0xFFFFFFC0u) + archeader[arcno];
    }
    arcno++;
    if (size > 0) {
        if (*(u32 *)source == ARX_SIGNATURE)
            size = x1_xglArxExtract((u32 *)address, (u32 *)source);
        else
            memcpy(address, source, size);
    }
    if (archeader[0] >> 2 <= (u32)arcno)
        arcfileaddr = 0;
    return size;
}

/* Returns the start of the next line, skipping blank characters and ";" comment lines. */
static u8 *next_line(u8 *x1_cursor) {
    for (;;) {
        while (*x1_cursor != '\n' && *x1_cursor != '\r')
            x1_cursor++;
        while (*x1_cursor == ' ' || *x1_cursor == '\t' || *x1_cursor == '\n' || *x1_cursor == '\r')
            x1_cursor++;
        if (*x1_cursor != ';')
            return x1_cursor;
    }
}

static u8 *skip_space(u8 *x1_cursor) {
    while (*x1_cursor == ' ' || *x1_cursor == '\t')
        x1_cursor++;
    return x1_cursor;
}

/*
 * Matches the text at cursor against table, descending into alias tables, and
 * stores the resulting resource id in *id. Returns the input position after the
 * match; when nothing matches, *id is 0 and cursor is returned.
 */
static char *search_key(char *x1_cursor, ResourceKeyEntry *table, int *id) {
    ResourceKeyEntry *record = table;
    int root_id = 0;

    while (record->key != 0) {
        const char *root_key = record->key;
        char *root_input = x1_cursor;

        for (;;) {
            char expected = *root_key;
            char root_character = *root_input;

            /* At the end of a root key, try its alias table. */
            if (expected == '\0') {
                ResourceKeyEntry *child = record->aliases.children;
                int child_id = root_id;

                if (child->key != 0) {
                    do {
                        const char *child_key = child->key;
                        char *child_input = root_input;

                        for (;;) {
                            char child_expected = *child_key;
                            char child_character = *child_input;
                            if (child_expected == '\0') {
                                const char **leaf = child->aliases.names;
                                int leaf_id = child_id + 1;

                                if (*leaf != 0) {
                                    do {
                                        const char *leaf_key = *leaf;
                                        char *leaf_input = child_input;
                                        char leaf_expected;

                                        for (;;) {
                                            char input_character;
                                            leaf_expected = *leaf_key;
                                            input_character = *leaf_input;
                                            if (leaf_expected == '+') {
                                                leaf_expected = *++leaf_key;
                                            }
                                            if (leaf_expected == ',')
                                                leaf_expected = '\0';
                                            if (leaf_expected == '\0') {
                                                if (input_character == ',' || input_character == ' ' ||
                                                    input_character == '\t' || input_character == '\n' ||
                                                    input_character == '\r') {
                                                    *id = leaf_id;
                                                    return leaf_input;
                                                }
                                            }
                                            if ((u8)(leaf_expected - 'a') < 26)
                                                leaf_expected -= 'a' - 'A';
                                            if (input_character == leaf_expected) {
                                                leaf_input++;
                                                leaf_key++;
                                            } else {
                                                leaf++;
                                                leaf_id++;
                                                break;
                                            }
                                        }
                                    } while (*leaf != 0);
                                }
                            }
                            if (child_expected >= 'a' && child_expected <= 'z')
                                child_expected -= 'a' - 'A';
                            if (child_character != child_expected)
                                break;
                            child_input++;
                            child_key++;
                        }
                        child++;
                        child_id += 0x100;
                    } while (child->key != 0);
                }
            }
            if (expected >= 'a' && expected <= 'z')
                expected -= 'a' - 'A';
            if (root_character != expected)
                break;
            root_input++;
            root_key++;
        }
        record++;
        root_id += 0x1000;
    }
    *id = 0;
    return x1_cursor;
}

/* Parses the decimal number after the command and resets that resource slot. */
static char *command_reset(int command, char *x1_cursor) {
    int resource_id = 0;

    if ((unsigned char)((unsigned char)x1_cursor[0] + 0xD0) < 10) {
        do {
            int digit = (unsigned char)x1_cursor[0];
            int parsed_id;

            x1_cursor++;
            resource_id = resource_id * 10;
            parsed_id = resource_id + digit;
            resource_id = parsed_id - '0';
        } while ((unsigned char)((unsigned char)x1_cursor[0] + 0xD0) < 10);
    }
    x1_GameResourceReset(resource_id);
    return x1_cursor;
}

/*
 * Parses the map name after the command and loads it. A leading "-" loads the map
 * data without switching to the map.
 */
static char *command_loadmap(int command, char *x1_cursor) {
    MapNameGroup *group;
    int group_id;
    int name_index;
    void *load_result;
    int no_load;
    char **name_entry;
    const char *name_cursor;
    char *input_cursor;

    no_load = 0;
    if ((u8)*x1_cursor == '-') {
        x1_cursor++;
        no_load = 1;
    }

    group_id = 0;
    for (group = x1_maptbl; group->names != 0; group++) {
        name_entry = group->names;
        for (name_index = 0; name_index < group->count; name_index++) {
            name_cursor = *name_entry;
            input_cursor = x1_cursor;
            for (;;) {
                if (*name_cursor == 0 &&
                    (*input_cursor == ' ' || *input_cursor == '\t' || *input_cursor == '\n' || *input_cursor == '\r')) {
                    x1_cursor = input_cursor;
                    group_id += name_index;
                    goto map_name_found;
                }
                if ((u8)*input_cursor++ != (u8)*name_cursor)
                    break;
                name_cursor++;
            }
            name_entry++;
        }
        group_id += MAP_GROUP_SIZE;
    }

    if (group_id >= MAP_ID_LIMIT)
        group_id = 0;

map_name_found:
    load_result = x1_RES_loadFile(command, RES_TYPE_MAP, group_id, 0);
    if (no_load == 0) {
        x1_GameLoopState.map_id = (s16)group_id;
        x1_GameLoopState.map_load_result = load_result;
        x1_MapChangeFadeSet();
        x1_MapReset();
    }
    return x1_cursor;
}

/* Parses a model key and loads it as a model resource. */
static char *command_loadact(int command, char *x1_cursor, int mode) {
    int resource_id = 0;
    char *next_cursor = search_key(x1_cursor, model, &resource_id);

    x1_RES_loadFile(command, RES_TYPE_MODEL, resource_id, 0);
    return next_cursor;
}

/* Parses a model key and loads its face variant (the key plus RES_ID_FACE). */
static char *command_loadface(int command, char *x1_cursor, int mode) {
    int resource_id = 0;
    char *next_cursor = search_key(x1_cursor, model, &resource_id);

    x1_RES_loadFile(command, RES_TYPE_MODEL, resource_id + RES_ID_FACE, 0);
    return next_cursor;
}

/*
 * Parses a motion name and its foot-step number, loads the named motion, and stores
 * the foot-step number in its resource.
 */
static char *command_loadmot(int command, char *x1_cursor) {
    char name[0x100];
    char *dst = name;
    int character;
    int motion_id;
    int first;
    short value;
    int foot_step;

    character = (u8)*x1_cursor;
    value = character;
    while ((character & 0xff) != ',' && (character & 0xff) != ' ' && (character & 0xff) != '\t' &&
           (character & 0xff) != '\n' && (character & 0xff) != '\r') {
        *dst = value;
        dst++;
        x1_cursor++;
        character = (u8)*x1_cursor;
        value = character;
    }
    *dst = '\0';

    for (;;) {
        first = (u8)character;
        if (first == ',' || first == ' ' || first == '\t') {
            x1_cursor++;
            character = (u8)*x1_cursor;
            continue;
        }
        break;
    }

    motion_id = 0;
    while ((u8)((u8)character + 0xD0) < 10U) {
        int digit;
        int parsed_id;

        digit = (u8)*x1_cursor;
        x1_cursor++;
        motion_id = motion_id * 10;
        parsed_id = motion_id + digit;
        motion_id = parsed_id - '0';
        character = *x1_cursor & 0xff;
    }

    foot_step = motion_id;
    motion_id = 0;
    {
        ActorResource *resource = x1_RES_loadFile(command, RES_TYPE_MOTION_NAMED, (int)name, 0);

        resource->foot_step_no = foot_step;
    }
    return x1_cursor;
}

/* Returns the foot-step number of the actor's first animation pack, or 0 when it has none. */
u8 x1_RES_GetFootStepNo(Actor *x1_actor) {
    ActorResource *resource = x1_actor->animPackTables[0];
    u8 foot_step_no = 0;

    if (resource != 0) {
        foot_step_no = resource->foot_step_no;
    }
    return foot_step_no;
}

/* Parses a decimal id and loads it as a texture resource. */
static char *command_loadtex(int command, char *x1_cursor, int mode) {
    int resource_id = 0;

    (void)mode;
    if ((unsigned char)((unsigned char)x1_cursor[0] + 0xD0) < 10) {
        do {
            int digit;
            int parsed_id;

            digit = (unsigned char)x1_cursor[0];
            x1_cursor++;
            resource_id = resource_id * 10;
            parsed_id = resource_id + digit;
            resource_id = parsed_id - '0';
        } while ((unsigned char)((unsigned char)x1_cursor[0] + 0xD0) < 10);
    }
    x1_RES_loadFile(command, RES_TYPE_TEXTURE, resource_id, 0);
    return x1_cursor;
}

/* Parses a decimal id and loads it as a movie resource. */
static char *command_loadmovie(int command, char *x1_cursor, int mode) {
    int resource_id = 0;

    (void)mode;
    if ((unsigned char)((unsigned char)x1_cursor[0] + 0xD0) < 10) {
        do {
            int digit;
            int parsed_id;

            digit = (unsigned char)x1_cursor[0];
            x1_cursor++;
            resource_id = resource_id * 10;
            parsed_id = resource_id + digit;
            resource_id = parsed_id - '0';
        } while ((unsigned char)((unsigned char)x1_cursor[0] + 0xD0) < 10);
    }
    x1_RES_loadFile(command, RES_TYPE_MOVIE, resource_id, 0);
    return x1_cursor;
}

/* Loads the effect named effect_name into address, from the archive when one is open. */
static void command_loadeffect_sub(int type, char *effect_name, void *address) {
    if (arcfileaddr != 0) {
        x1_sefLoadMemoryEffectCfName(address, effect_name, next_arc_size(address));
        return;
    }
    x1_sefLoadEffectCfName((int)address, effect_name);
}

/* Parses an effect name up to the next blank and loads it as an effect resource. */
static char *command_loadeffect(int command, char *x1_cursor, int mode) {
    char effect_name[256];
    char *dst;
    int character;

    dst = effect_name;
    character = (u8)*x1_cursor;
    if ((u8)character != ' ' && (u8)character != '\t' && (u8)character != '\n' && (u8)character != '\r') {
        do {
            *dst = character;
            dst++;
            x1_cursor++;
            character = (u8)*x1_cursor;
        } while ((u8)character != ' ' && (u8)character != '\t' && (u8)character != '\n' && (u8)character != '\r');
    }
    *dst = 0;
    x1_RES_loadFile(command, RES_TYPE_EFFECT, (int)effect_name, (int)command_loadeffect_sub);
    return x1_cursor;
}

/* Loads the enemy preset into the preset address, from the archive when one is open. */
static int command_loadene_sub(int type, const char *name, void *address) {
    if (arcfileaddr != 0)
        next_arc_size(x1_AdrsEnemyPreset);
    else
        x1_Enemy_LoadPreset(x1_AdrsEnemyPreset, name);

    return 0;
}

/* Parses an enemy preset name and loads it as an enemy preset resource. */
static char *command_loadene(int command, char *x1_cursor, int mode) {
    char name[256];
    char *dst = name;
    int character = (u8)*x1_cursor;
    if ((u8)character != ' ' && (u8)character != '\t' && (u8)character != '\n' && (u8)character != '\r') {
        for (;;) {
            *dst = character;
            dst++;
            x1_cursor++;
            character = (u8)*x1_cursor;
            if ((u8)character == ' ' || (u8)character == '\t' || (u8)character == '\n' || (u8)character == '\r')
                break;
        }
    }
    *dst = 0;
    x1_RES_loadFile(command, RES_TYPE_ENEMY_PRESET, (int)name, (int)&command_loadene_sub);
    return x1_cursor;
}

/*
 * Parses a script name, appends ".evt" to the current scene directory, and loads
 * and runs it unless flag 0x40 is set.
 */
static char *command_script(int command, char *x1_cursor, int mode) {
    char script_name[256];
    char *dst;
    const char *path;
    int character;

    dst = script_name;
    path = x1_RES_getPath();
    while ((*dst = *path) != 0) {
        path++;
        dst++;
    }
    character = (u8)*x1_cursor;
    if ((u8)character != ' ' && (u8)character != '\t' && (u8)character != '\n' && (u8)character != '\r') {
        for (;;) {
            *dst = character;
            dst++;
            x1_cursor++;
            character = (u8)*x1_cursor;
            if ((u8)character == ' ' || (u8)character == '\t' || (u8)character == '\n' || (u8)character == '\r')
                break;
        }
    }
    dst[0] = '.';
    dst[1] = 'e';
    dst[2] = 'v';
    dst[3] = 't';
    dst[4] = 0;
    if ((x1_GameLoopState.flags & 0x40) == 0) {
        x1_SCRIPT_load2(script_name);
        x1_SCRIPT_exec2();
    }
    return x1_cursor;
}

static char *command_player(int command, char *x1_cursor, int mode) {
    x1_GameCfPlayerLoadResource(0);
    return x1_cursor;
}

/*
 * Allocates the slot for resource_id when it is empty, otherwise reallocates it.
 * Returns result.
 */
static int command_dummy(int resource_id, int result) {
    if (x1_GameResource[resource_id + 1].address == 0)
        x1_GameResourceAlloc(0);
    else
        x1_GameResourceRealloc(x1_GameResource[resource_id].address, 0);
    return result;
}

/*
 * Writes the leader foot-step sound name to dst: the two-letter prefix of the
 * leader bank entry, "_", then foot_name.
 */
void x1_RES_GetLeaderSeName(char *dst) {
    struct SaveDataLeaderSeIndex *save = (struct SaveDataLeaderSeIndex *)x1_SaveData;
    const char *src = tbl_1_00366470[save->leader_se_index];
    char *out = dst;
    u8 second;

    out[0] = src[0];
    second = src[1];
    src = foot_name;
    out[2] = '_';
    out[1] = second;
    out += 3;
    while ((*out = *src) != 0) {
        out++;
        src++;
    }
}

void x1_RES_GetMapEnvSeName(char *name) {
    char *env = env_name;

    while ((*name = *env) != 0) {
        env++;
        name++;
    }
}

/*
 * Parses the foot-step, environment and sequence fields of a loadse command, separated
 * by blanks or commas. Loads the matching effect banks and sequence.
 */
static u8 *command_loadse(int command, u8 *x1_cursor) {
    char sound_name[0x40];
    char sequence_name[0x40];
    char path[0x100];
    int character;
    unsigned char *address;
    u16 file_id;
    int keep_current;
    u8 set_normal;
    int first_size;
    int second_size;
    char *name_end;
    char *sequence_end;
    void *second_address;

    address = x1_GameResourceGetFreeAddr();
    name_end = sound_name;
    for (;;) {
        character = *x1_cursor;
        if ((character & 0xff) == ',' || (character & 0xff) == ' ' || (character & 0xff) == '\t' ||
            (character & 0xff) == '\n' || (character & 0xff) == '\r')
            break;
        *name_end++ = character;
        x1_cursor++;
    }
    *name_end = 0;

    keep_current = 0;
    for (;;) {
        character = *x1_cursor;
        if ((character & 0xff) == ',' || (character & 0xff) == ' ' || (character & 0xff) == '\t') {
            x1_cursor++;
            continue;
        }
        break;
    }
    name_end = env_name;
    goto environment_name_test;

environment_name_copy:
    if (character == '-') {
        keep_current = 1;
        x1_cursor++;
        goto environment_name_done;
    }
    *name_end++ = character;
    character = *++x1_cursor;

environment_name_test:
    if ((u8)character != ',' && (u8)character != ' ' && (u8)character != '\t' && (u8)character != '\n' &&
        (u8)character != '\r')
        goto environment_name_copy;

environment_name_done:
    *name_end = 0;

    set_normal = 0;
    for (;;) {
        character = *x1_cursor;
        if ((character & 0xff) == ',' || (character & 0xff) == ' ' || (character & 0xff) == '\t') {
            x1_cursor++;
            continue;
        }
        break;
    }
    sequence_end = sequence_name;
    while ((u8)character != ',' && (u8)character != ' ' && (u8)character != '\t' && (u8)character != '\n' &&
           (u8)character != '\r') {
        if ((u8)character == '+') {
            set_normal = 1;
            break;
        }
        *sequence_end++ = character;
        character = *++x1_cursor;
    }
    *sequence_end = 0;

    /* Leader foot-step sounds: an empty name loads the default effects. */
    if (sound_name[0] == 0) {
        x1_xglSoundLoadEffect(0, 0, SOUND_BANK_FOOT);
    } else {
        const char *src;
        char *dst = foot_name;
        if (sound_name[0] == 'S' && sound_name[1] == 'O' && sound_name[2] == '_')
            src = sound_name + 3;
        else
            src = sound_name;
        while ((*dst = *src) != 0) {
            src++;
            dst++;
        }
    }

    /* Map environment effects. A "-" name keeps the bank contents when they still play. */
    if (env_name[0] == 0) {
        x1_xglSoundLoadEffect(0, 0, SOUND_BANK_ENV);
    } else {
        file_id = x1_SoundWork.effect_banks[SOUND_BANK_ENV].handle;
        ((SoundLoadBuffer *)address)->sequence_id = file_id;
        if (arcfileaddr != 0) {
            first_size = next_arc_size((void *)address);
            second_address = (void *)(address + first_size);
            second_size = next_arc_size(second_address);
        } else {
            sprintf(path, x1_soundSwdPathFormat, env_name);
            first_size = x1_xglCdReadFile(path, address, 0, 0);
            second_address = address + first_size;
            sprintf(path, x1_soundSedPathFormat, env_name);
            second_size = x1_xglCdReadFile(path, second_address, 0, 0);
        }
        if (file_id != ((SoundLoadBuffer *)address)->sequence_id) {
            keep_current = 0;
        } else {
            int request_status;
            int effect_result;
            int sequence_result;
            x1_SsdCheckPlayEffectFileID(file_id);
            do {
                request_status = x1_SsdGetResultValue(&effect_result);
            } while (request_status < 0);
            x1_SsdGetSeqPlayStatus(file_id);
            do {
                request_status = x1_SsdGetResultValue(&sequence_result);
            } while (request_status < 0);
            if (effect_result == 0) {
                if (sequence_result != 1)
                    keep_current = 0;
            }
        }
        if (!keep_current && first_size > 0 && second_size > 0)
            x1_xglSoundSendEffect(address, second_address, SOUND_BANK_ENV);
    }

    /* A "." sequence name sends no sequence; any other name loads and sends its SMD. */
    if (sequence_name[0] != 0) {
        if (sequence_name[0] == '.') {
            x1_xglSoundSendSmd(0);
        } else {
            int size;
            if (arcfileaddr != 0) {
                size = next_arc_size(address);
            } else {
                sprintf(path, x1_soundSmdPathFormat, sequence_name);
                size = x1_xglCdReadFile(path, address, 0, 0);
            }
            if (size != 0) {
                x1_xglSoundSendSmd(address);
                if (set_normal)
                    x1_xglSoundSequenceNormal(SOUND_VOLUME_MAX);
            }
        }
    }
    return x1_cursor;
}

/*
 * Parses a list of sequence names, one per sequence slot, and sends each loaded
 * sequence to its slot. A "+" prefix sets normal volume; a "-" prefix skips the send
 * when that sequence is already playing in the slot.
 */
static u8 *command_loadsmd(int command, u8 *x1_cursor) {
    char name[0x40];
    char path[0x100];
    s16 character;
    unsigned char *address;
    int sequence_index;
    int first_character;

    sequence_index = 0;
    address = x1_GameResourceGetFreeAddr();
    first_character = *x1_cursor;
    if ((u8)first_character != '\n' && (u8)first_character != '\r') {
        int separator_value;

        do {
            char *name_end;
            int stop_current;
            int set_normal;
            int file_size;
            int request_status;
            int sequence_status;
            u16 sequence_id;

            character = *x1_cursor;
            set_normal = 0;
            stop_current = 0;
            name_end = name;
            if ((u8)character != ',' && (u8)character != ' ' && (u8)character != '\t' && (u8)character != '\n' &&
                (u8)character != '\r') {
                for (;;) {
                    if ((character & 0xff) == '+') {
                        x1_cursor++;
                        set_normal = 1;
                    } else if ((character & 0xff) == '-') {
                        x1_cursor++;
                        stop_current = 1;
                    } else {
                        *name_end++ = character;
                        x1_cursor++;
                    }
                    character = *x1_cursor;
                    if ((u8)character == ',' || (u8)character == ' ' || (u8)character == '\t' ||
                        (u8)character == '\n' || (u8)character == '\r')
                        break;
                }
            }

            sequence_id = x1_SoundWork.channels[sequence_index].sequence;
            *name_end = '\0';
            ((SoundLoadBuffer *)address)->sequence_id = sequence_id;
            if (arcfileaddr != 0) {
                file_size = next_arc_size((void *)address);
            } else {
                const char *sequence_format = x1_soundSmdPathFormat;

                sprintf(path, sequence_format, name);
                file_size = x1_xglCdReadFile(path, address, 0, 0);
            }

            if (sequence_id != ((SoundLoadBuffer *)address)->sequence_id) {
                stop_current = 0;
            } else {
                x1_SsdGetSeqPlayStatus(sequence_id);
                do {
                    request_status = x1_SsdGetResultValue(&sequence_status);
                } while (request_status < 0);
                if (sequence_status != 1)
                    stop_current = 0;
            }
            if (!stop_current && file_size > 0) {
                x1_xglSoundSendSmd2(address, sequence_index);
                if (set_normal)
                    x1_xglSoundSequenceNormal2(sequence_index, SOUND_VOLUME_MAX);
            }

            for (;;) {
                first_character = *x1_cursor;
                separator_value = first_character & 0xff;
                if (separator_value == ',' || separator_value == ' ' || separator_value == '\t') {
                    x1_cursor++;
                } else {
                    break;
                }
            }
            sequence_index++;
        } while (separator_value != '\n' && separator_value != '\r');
    }
    return x1_cursor;
}

/* Parses a movie name, appends ".pss", and plays it in the given mode. */
static char *command_mpeg2_core(int command, char *x1_cursor, int mode) {
    char movie_name[256];
    char *dst;
    const char *base;
    int character;

    dst = movie_name;
    base = base_2;
    while ((*dst = *base) != 0) {
        dst++;
        base++;
    }
    character = (u8)*x1_cursor;
    if ((u8)character != ' ' && (u8)character != '\t' && (u8)character != '\n' && (u8)character != '\r') {
        for (;;) {
            *dst = (u8)character;
            x1_cursor++;
            character = (u8)*x1_cursor;
            dst++;
            if ((u8)character == ' ' || (u8)character == '\t' || (u8)character == '\n' || (u8)character == '\r')
                break;
        }
    }
    dst[0] = '.';
    dst[1] = 'p';
    dst[2] = 's';
    dst[3] = 's';
    dst[4] = 0;
    x1_GameMpeg2Play(movie_name, mode);
    return x1_cursor;
}

static char *command_mpeg2(int command, char *x1_cursor) {
    return command_mpeg2_core(command, x1_cursor, MPEG2_MODE_NORMAL);
}

static char *command_mpeg2battle(int command, char *x1_cursor, int mode) {
    x1_SCRIPT_fade(2);
    return command_mpeg2_core(command, x1_cursor, MPEG2_MODE_BATTLE);
}

static char *command_mpeg2nofade(int command, char *x1_cursor) {
    return command_mpeg2_core(command, x1_cursor, MPEG2_MODE_NOFADE);
}

static char *command_event2battle(int command, char *x1_cursor, int mode) {
    x1_SCRIPT_frameLock2Battle();
    return x1_cursor;
}

static char *command_player_lock(int command, char *x1_cursor, int mode) {
    x1_GameLoopState.flags |= GAME_LOOP_FLAG_PLAYER_LOCK;
    return x1_cursor;
}

/*
 * Parses an enemy or NPC sound command (model key, sound name, foot-step number),
 * records it in EnemySeBank, and loads its effect bank. mode is the ENEMY_SE_* kind.
 */
static char *command_enenpcse(int command, char *x1_cursor, int mode) {
    char name[0x40];
    char *dst;
    char *next;
    int character;
    int resource_id;
    int motion_id;
    int slot;
    unsigned char *address;
    int first_size;
    int second_size;
    void *second_address;

    resource_id = 0;
    next = search_key(x1_cursor, model, &resource_id);
    for (;;) {
        character = (u8)*next;
        if ((character & 0xff) == ',' || (character & 0xff) == ' ' || (character & 0xff) == '\t') {
            next++;
            continue;
        }
        break;
    }
    dst = name;
    while ((u8)character != ',' && (u8)character != ' ' && (u8)character != '\t' && (u8)character != '\n' &&
           (u8)character != '\r') {
        *dst++ = character;
        next++;
        character = (u8)*next;
    }
    *dst = '\0';
    for (;;) {
        character = (u8)*next;
        if ((character & 0xff) == ',' || (character & 0xff) == ' ' || (character & 0xff) == '\t') {
            next++;
            continue;
        }
        break;
    }
    motion_id = 0;
    while ((u8)((u8)character + 0xD0) < 10U) {
        motion_id *= 10;
        motion_id += (u8)*next - '0';
        next++;
        character = *next & 0xff;
    }

    /* Use the first free enemy sound slot, or the last one when all are taken. */
    address = x1_GameResourceGetFreeAddr();
    for (slot = 0; slot < ENEMY_SE_BANK_COUNT - 1; slot++) {
        if (EnemySeBank[slot].id == 0)
            break;
    }
    EnemySeBank[slot].id = resource_id;
    EnemySeBank[slot].type = mode;
    EnemySeBank[slot].foot = motion_id;
    strcpy(EnemySeBank[slot].name, name);

    if (arcfileaddr != 0) {
        first_size = next_arc_size(address);
        second_address = address + first_size;
        second_size = next_arc_size(second_address);
        if (first_size != 0 && second_size != 0)
            x1_xglSoundSendEffect(address, second_address, slot + SOUND_BANK_ENEMY_BASE);
    } else {
        x1_xglSoundLoadEffect(name, address, slot + SOUND_BANK_ENEMY_BASE);
    }
    return next;
}

static char *command_enese(int command, char *x1_cursor, int mode) {
    return command_enenpcse(command, x1_cursor, ENEMY_SE_ENEMY);
}

static char *command_npcse(int command, char *x1_cursor, int mode) {
    return command_enenpcse(command, x1_cursor, ENEMY_SE_NPC);
}

static char *command_disk(int command, char *x1_cursor, int mode) {
    x1_GameDiskChange((unsigned char)x1_cursor[0] - '0');
    return x1_cursor;
}

static char *command_save(int command, char *x1_cursor, int mode) {
    int save_number = 0;

    (void)mode;
    if ((unsigned char)((unsigned char)x1_cursor[0] + 0xD0) < 10) {
        do {
            int digit = (unsigned char)x1_cursor[0];
            int parsed_number;

            x1_cursor++;
            save_number = save_number * 10;
            parsed_number = save_number + digit;
            save_number = parsed_number - '0';
        } while ((unsigned char)((unsigned char)x1_cursor[0] + 0xD0) < 10);
    }
    x1_Intermission(save_number);
    return x1_cursor;
}

/*
 * Reads the scene script of scene_number. When its archive (the same name with an
 * "a" extension) exists, preloads it near the top of EE RAM for GameResourceLoad.
 */
void x1_GameResourcePreLoad(int scene_number) {
    char path[256];
    char *archive_path;
    int archive_size;

    archive_path = RES_getScenePath(path, scene_number);
    arcfilepreload = 0;
    if (x1_xglCdGetFileSize(path) > 0) {
        x1_xglCdReadFile(path, scene_txt_buffer.text, 1, 1);

        archive_path[0] = 'a';
        archive_path[1] = '\0';
        archive_size = x1_xglCdGetFileSize(path);
        if (archive_size > 0) {
            arcfilepreload = EE_RAM_END - ((archive_size + 2047) & -2048);
            x1_xglCdReadFile(path, (void *)arcfilepreload, 1, 1);
        }
    }
}

static void readreq(const char *name, void *buffer) {
    x1_xglCdReadFile(name, buffer, 0, 1);
}

/*
 * Loads the resources of scene_id: reads its script and archive (or uses the
 * preloaded archive), then runs each command line of the script up to #end.
 */
void x1_GameResourceLoad(int scene_id) {
    char path[0x100];
    u8 *x1_cursor;
    char *extension;
    int file_size;

    arcno = 0;
    x1_GameLoopState.scene_id = scene_id;
    if (arcfilepreload != 0) {
        arcfileaddr = (u32 *)arcfilepreload;
    } else {
        scene_txt_buffer.header.signature = SCENE_TXT_EMPTY_FILL;
        arcfileaddr = 0;
        extension = RES_getScenePath(path, scene_id);
        readreq(path, scene_txt_buffer.text);
        *extension++ = 'a';
        *extension = '\0';
        file_size = x1_xglCdGetFileSize(path);
        if (file_size > 0) {
            arcfileaddr = (u32 *)(EE_RAM_END - ((file_size + 0x7FF) & ~0x7FF));
            x1_xglCdReadFile(path, arcfileaddr, 0, 1);
        }
    }

    x1_cursor = scene_txt_buffer.text;
    if (scene_txt_buffer.header.signature == SCENE_TXT_SIGNATURE) {
        int resource_id;

        /* Each command line starts with a resource number, then the command name. */
        x1_cursor = next_line(x1_cursor);
        for (;;) {
            GameResourceCommand *entry;

            if (*x1_cursor == '#') {
                if (x1_cursor[1] == 'e' && x1_cursor[2] == 'n' && x1_cursor[3] == 'd')
                    break;
                continue;
            } else {
                resource_id = 0;
                x1_cursor = skip_space(x1_cursor);
                if ((unsigned char)(*x1_cursor + 0xD0) < 10) {
                    do {
                        resource_id *= 10;
                        resource_id += *x1_cursor++ - '0';
                    } while ((unsigned char)(*x1_cursor + 0xD0) < 10);
                }
                x1_cursor = skip_space(x1_cursor);
                entry = command;
                {
                    int matched = 0;
                    while (entry->name != 0) {
                        const char *name = entry->name;
                        u8 *scan = x1_cursor;
                        char name_character;

                        for (;;) {
                            u8 name_byte;

                            name_character = *name;
                            name_byte = (u8)*name++;
                            if (name_character == '\0' && ((char)*scan == ' ' || (char)*scan == '\t' ||
                                                           (char)*scan == '\n' || (char)*scan == '\r')) {
                                x1_cursor = scan;
                                matched = 1;
                                break;
                            }
                            if (*scan != name_byte)
                                break;
                            scan++;
                        }
                        if (matched)
                            break;
                        entry++;
                    }
                    if (matched) {
                        x1_cursor = skip_space(x1_cursor);
                        x1_cursor = (u8 *)entry->callback(resource_id, (char *)x1_cursor);
                    }
                }
            }
            x1_cursor = next_line(x1_cursor);
        }
        arcfileaddr = 0;
        arcfilepreload = 0;
    }
}

/*
 * Reads the map file name with suffix from the map directory into buffer, using the
 * dummy map file when it is missing. Returns the file size.
 */
static int RES_loadFileSubMapSub(char *name, const char *suffix, void *buffer) {
    char path[0x100];
    char *dst = path;
    char *fallback_dst;
    const char *prefix_cursor;
    const char *fallback_cursor;
    int size;

    prefix_cursor = x1_MAP_getPath(name);
    while (*prefix_cursor != 0) {
        *dst++ = *prefix_cursor++;
    }
    prefix_cursor = name;
    while (*prefix_cursor != 0) {
        *dst++ = *prefix_cursor++;
    }
    prefix_cursor = suffix;
    if (*prefix_cursor != 0) {
        do {
            *dst++ = *prefix_cursor++;
        } while (*prefix_cursor != 0);
    }
    *dst = 0;
    size = x1_xglCdGetFileSize(path);
    if (size <= 0) {
        fallback_dst = path;
        fallback_cursor = dummy_3;
        while (*fallback_cursor != 0) {
            *fallback_dst++ = *fallback_cursor++;
        }
        fallback_cursor = suffix;
        while (*fallback_cursor != 0) {
            *fallback_dst++ = *fallback_cursor++;
        }
        *fallback_dst = 0;
        size = x1_xglCdGetFileSize(path);
    }
    readreq(path, buffer);
    return size;
}

/*
 * Loads the lex, texture, id and think files of the map scene_id into end_address,
 * each aligned to 16 bytes. Returns the total size of the map block.
 */
static int RES_loadFileSubMap(u8 *end_address, int scene_id) {
    char *map_name;
    SubMapLoadState *state = (void *)end_address;
    int file_size;
    char path[0x100];

    state->matrix = state->matrix_storage;
    x1_xglMatrixUnit(state->matrix);
    end_address = (u8 *)(state->matrix + 4);
    map_name = x1_MapGetName(scene_id);
    state->lex_file = end_address;

    if (arcfileaddr != 0)
        file_size = next_arc_size(end_address);
    else
        file_size = RES_loadFileSubMapSub(map_name, x1_lexSuffix, end_address);
    end_address = (u8 *)(((u32)end_address + file_size + 0xF) & ~0xF);
    state->texture_file = end_address;

    if (arcfileaddr != 0)
        file_size = next_arc_size(end_address);
    else
        file_size = RES_loadFileSubMapSub(map_name, x1_xtxSuffix, end_address);
    if (file_size <= 0) {
        state->texture_file = 0;
    } else {
        end_address = (u8 *)(((u32)end_address + file_size + 0xF) & ~0xF);
    }
    state->id_file = end_address;

    if (arcfileaddr != 0)
        file_size = next_arc_size(end_address);
    else
        file_size = RES_loadFileSubMapSub(map_name, x1_idSuffix, end_address);
    if (file_size <= 0) {
        state->id_file = 0;
    } else {
        end_address = (u8 *)(((u32)end_address + file_size + 0xF) & ~0xF);
    }
    state->think_file = end_address;

    if (X1_OVERLAY_CALL(1, x1_dataThinkNameGet)(path, scene_id) != 0) {
        if (arcfileaddr != 0)
            file_size = next_arc_size(state->think_file);
        else
            file_size = x1_xglCdReadFile(path, state->think_file, 0, 1);
    } else {
        file_size = -1;
    }
    if (file_size <= 0) {
        state->think_file = 0;
    } else {
        end_address = (u8 *)(((u32)end_address + file_size + 0xF) & ~0xF);
    }
    return (u32)end_address - (u32)state;
}

/*
 * Returns the name of the cfMtnList group that contains id, or the first group's
 * name when none does.
 */
const char *x1_RES_GetMotBaseName(int id) {
    MotionEntry *entry = x1_cfMtnList;
    u16 *slot;

    id &= 0xffff;
    while (entry->name != 0) {
        slot = entry->ids;
        while (*slot != 0) {
            if (*slot == id)
                return entry->name;
            slot++;
        }
        entry++;
    }
    return x1_cfMtnList[0].name;
}

/*
 * Writes the model name for selector into dst: the default name for an id of 0, or
 * the alias name of its group. Returns the converted selector, or 0 when the alias
 * group has no entry.
 */
static int RES_GetMdlFileNameSub(char *dst, int selector) {
    int face_mode = (((u32)selector & RES_ID_FACE_MASK) == RES_ID_FACE);
    int model_index;
    int alias_group;
    int alias_index;
    const char *face_suffix = 0;
    const char *const *names;
    const char *name;
    const ResourceKeyEntry *model_entry;
    const ResourceKeyEntry *alias_entry;
    char *out;

    selector = (u16)selector;
    if (face_mode) {
        face_suffix = x1_faceSuffix;
        selector = convert_face(selector);
    }
    model_index = (selector & 0x7000) >> 12;
    alias_group = (selector & 0xF00) >> 8;
    model_entry = &model[model_index];

    if ((selector & 0xFF) == 0) {
        const char *default_prefix = root_4;

        out = dst;
        while ((*out = *default_prefix) != '\0') {
            out++;
            default_prefix++;
        }
        default_prefix = model_entry->path_prefix;
        while ((*out = *default_prefix) != '\0') {
            out++;
            default_prefix++;
        }
        default_prefix = dummy_5;
        while ((*out = *default_prefix) != '\0') {
            out++;
            default_prefix++;
        }
        if (face_suffix != 0) {
            default_prefix = face_suffix;
            while ((*out = *default_prefix) != '\0') {
                out++;
                default_prefix++;
            }
        }
        return selector;
    }

    /* Select the alias name at index alias_index in this group. */
    alias_entry = model_entry->aliases.children + alias_group;
    names = alias_entry->aliases.names;
    alias_index = selector & 0xff;
    for (; names != 0; names++) {
        if (--alias_index == 0)
            break;
    }
    if (names != 0) {
        out = dst;
        name = root_4;
        while ((*out = *name) != '\0') {
            out++;
            name++;
        }
        name = model_entry->path_prefix;
        while ((*out = *name) != '\0') {
            out++;
            name++;
        }
        name = alias_entry->path_prefix;
        while ((*out = *name) != '\0') {
            out++;
            name++;
        }

        name = *names;
        if (face_suffix != 0) {
            char name_character;

            if (*name == '+')
                name++;
            while ((name_character = *name++) != '\0' && name_character != ',')
                *out++ = name_character;
            name = face_suffix;
            while ((*out = *name) != '\0') {
                out++;
                name++;
            }
        } else {
            u8 name_byte = (u8)*name;

            if (*name == '+') {
                char alias_separator = ',';

                name++;
                for (;;) {
                    name_byte = (u8)*name++;
                    if ((char)name_byte == alias_separator)
                        break;
                }
                name_byte = (u8)*name;
            }
            *out = name_byte;
            if (name_byte != 0) {
                do {
                    out++;
                    name++;
                } while ((*out = *name) != '\0');
            }
        }
        return selector;
    }
    *dst = '\0';
    return 0;
}

/*
 * Writes the model file name for selector into dst. When ModelPath is set, a "test"
 * directory is inserted after the first backslash.
 */
void x1_RES_GetMdlFileName(char *dst, int selector) {
    char name[256];
    char *src;
    char *out;
    int inserted;
    char character;

    if (x1_ModelPath == 0) {
        RES_GetMdlFileNameSub(dst, selector);
    } else {
        RES_GetMdlFileNameSub(name, selector);
        src = name;
        out = dst;
        inserted = 0;
        while ((*out = *src) != 0) {
            character = *src;
            if (character == '\\' && inserted == 0) {
                out[5] = character;
                inserted = 1;
                out[1] = 't';
                out[2] = 'e';
                out[3] = 's';
                out[4] = 't';
                out += 5;
            }
            out++;
            src++;
        }
    }
}

/*
 * Loads one resource of the type in the low 16 bits of callback into address.
 * Returns the number of bytes it occupies, or 0 or less when its file is missing.
 */
static int RES_loadFileSub(int callback, int resource_id, void *address) {
    char single_path[256];
    char model_path[256];
    char motion_path[256];
    char named_path[256];
    char effect_path[256];
    char movie_path[256];
    char texture_path[256];
    char *path;
    char *end;
    const char *source;
    int size = 0;
    int type = callback & 0xffff;
    int quotient;

    switch (type) {
    case RES_TYPE_JOINTS: {
        char *single_end;

        x1_RES_GetMdlFileName(single_path, resource_id);
        single_end = single_path;
        while (*single_end != 0)
            single_end++;
        if (arcfileaddr != 0) {
            size = next_arc_size(address);
            break;
        }
        __builtin_memcpy(single_end, x1_jntSuffix, 5);
        size = x1_xglCdGetFileSize(single_path);
        if (size > 0)
            readreq(single_path, address);
        break;
    }
    /* A model block is its lex file, then its texture file (not for face ids), then its joint file. */
    case RES_TYPE_MODEL:
    case RES_TYPE_MODEL_NO_JOINTS: {
        char *model_end;
        u8 *next;
        ResourceFileSet *files;

        next = (u8 *)address + 16;
        x1_RES_GetMdlFileName(model_path, resource_id);
        model_end = model_path;
        while (*model_end != 0)
            model_end++;
        files = address;
        files->first_file = 0;
        files->second_file = 0;
        files->third_file = 0;
        if (arcfileaddr != 0) {
            size = next_arc_size(next);
            if (size <= 0)
                break;
        } else {
            __builtin_memcpy(model_end, x1_lexSuffix, 5);
            size = x1_xglCdGetFileSize(model_path);
            if (size <= 0)
                break;
            readreq(model_path, next);
        }
        files->first_file = next;
        next += (size + 15) & ~15;
        if ((resource_id & RES_ID_FACE_MASK) == 0) {
            if (arcfileaddr != 0) {
                size = next_arc_size(next);
            } else {
                __builtin_memcpy(model_end, x1_xtxSuffix, 5);
                size = x1_xglCdGetFileSize(model_path);
                if (size > 0)
                    readreq(model_path, next);
            }
            if (size > 0) {
                files->second_file = next;
                next += (size + 15) & ~15;
            }
        }
        if (type == RES_TYPE_MODEL) {
            if (arcfileaddr != 0) {
                size = next_arc_size(next);
            } else {
                __builtin_memcpy(model_end, x1_jntSuffix, 5);
                size = x1_xglCdGetFileSize(model_path);
                if (size > 0)
                    readreq(model_path, next);
            }
            if (size > 0) {
                files->third_file = next;
                next += (size + 15) & ~15;
            }
        }
        size = (u32)next - (u32)address;
        break;
    }
    case RES_TYPE_MAP: size = RES_loadFileSubMap(address, resource_id); break;
    case RES_TYPE_MOTION:
        if (arcfileaddr != 0) {
            size = next_arc_size(address);
            break;
        }
        sprintf(motion_path, x1_motionFpkPathFormat, x1_RES_GetMotBaseName(resource_id));
        size = x1_xglCdGetFileSize(motion_path);
        if (size > 0) {
            size = x1_xglCdGetFileSize(motion_path);
            readreq(motion_path, address);
        }
        break;
    case RES_TYPE_MOTION_NAMED: {
        int append_suffix;
        char *named_end;
        const char *named_source;
        const char *resource_name = (const char *)resource_id;

        if (arcfileaddr != 0) {
            size = next_arc_size(address);
            break;
        }
        named_end = named_path;
        named_source = resource_name + 1;
        if (resource_name[0] != '\\') {
            named_source = base_6;
            while ((*named_end = *named_source) != 0) {
                named_end++;
                named_source++;
            }
            named_source = resource_name;
        }
        *named_end = *named_source;
        append_suffix = 1;
        while (*named_end != 0) {
            if (*named_source == '.')
                append_suffix = 0;
            named_source++;
            named_end++;
            *named_end = *named_source;
        }
        if (append_suffix) {
            named_end[0] = '.';
            named_end[1] = 'f';
            named_end[2] = 'p';
            named_end[3] = 'k';
            named_end[4] = 0;
        }
        size = x1_xglCdGetFileSize(named_path);
        if (size > 0) {
            size = x1_xglCdGetFileSize(named_path);
            readreq(named_path, address);
        }
        break;
    }
    case RES_TYPE_MOVIE:
        if (arcfileaddr != 0) {
            size = next_arc_size(address);
            break;
        }
        path = effect_path;
        end = path;
        source = base_7;
        while ((*end = *source) != 0) {
            end++;
            source++;
        }
        quotient = resource_id;
        end[-5] = (u8)end[-5] + quotient % 10;
        quotient /= 10;
        end[-6] = (u8)end[-6] + quotient % 10;
        quotient /= 10;
        end[-7] = (u8)end[-7] + quotient % 10;
        quotient /= 10;
        end[-8] = (u8)end[-8] + quotient % 10;
        size = x1_xglCdGetFileSize(path);
        if (size > 0)
            readreq(path, address);
        break;
    case RES_TYPE_TEXTURE:
        if (arcfileaddr != 0) {
            size = next_arc_size(address);
            break;
        }
        path = movie_path;
        end = path;
        source = base_8;
        while ((*end = *source) != 0) {
            end++;
            source++;
        }
        quotient = resource_id;
        end[-5] = (u8)end[-5] + quotient % 10;
        quotient /= 10;
        end[-6] = (u8)end[-6] + quotient % 10;
        quotient /= 10;
        end[-7] = (u8)end[-7] + quotient % 10;
        quotient /= 10;
        end[-8] = (u8)end[-8] + quotient % 10;
        size = x1_xglCdGetFileSize(path);
        if (size > 0)
            readreq(path, address);
        break;
    case RES_TYPE_FILE: {
        char *texture_end;
        const char *texture_source;

        texture_end = texture_path;
        texture_source = base_9;
        while ((*texture_end = *texture_source) != 0) {
            texture_end++;
            texture_source++;
        }
        texture_source = (const char *)resource_id;
        while ((*texture_end = *texture_source) != 0) {
            texture_end++;
            texture_source++;
        }
        *texture_end = 0;
        size = x1_xglCdGetFileSize(texture_path);
        if (size > 0) {
            int offset = callback >> 16;

            size += offset;
            readreq(texture_path, (u8 *)address + offset);
        }
        break;
    }
    default: break;
    }

    return size;
}

/*
 * Loads a resource into slot command (or into a free slot for RES_LOAD_ANY_BLOCK),
 * using the loader flags or RES_loadFileSub. Returns the resource address, or 0 on failure.
 */
void *x1_RES_loadFile(int command, int callback, int resource_id, int flags) {
    unsigned char *result = 0;
    int slot;
    int loaded_size;
    int old_span;

    if (command == RES_LOAD_ANY_BLOCK) {
        command = x1_GameResourceSearch(callback, resource_id);
        if (command < 0 && callback == RES_TYPE_MODEL_NO_JOINTS) {
            command = x1_GameResourceSearch(RES_TYPE_MODEL, resource_id);
        } else if (command < 0 && callback == RES_TYPE_MODEL) {
            command = x1_GameResourceSearch(RES_TYPE_MODEL_NO_JOINTS, resource_id);
            if (command >= 0) {
                ResourceFileSet *resource_info = (ResourceFileSet *)x1_GameResource[command].address;

                if (resource_info->third_file == 0) {
                    slot = resource_get_free();
                    resource_info->third_file = x1_GameResource[slot].address;
                    x1_RES_loadFile(slot, RES_TYPE_JOINTS, resource_id, flags);
                }
            }
        }
        if (command >= 0) {
            result = x1_GameResource[command].address;
        } else {
            command = resource_get_free();
            if (command != -1)
                result = x1_RES_loadFile(command, callback, resource_id, flags);
        }
    } else if (command < GAME_RESOURCE_COUNT) {
        result = x1_GameResource[command].address;
        if (flags == 0)
            flags = (int)RES_loadFileSub;
        loaded_size = ((int (*)(int, int, void *))flags)(callback, resource_id, result);
        if (loaded_size < 0)
            return 0;
        {
            loaded_size = (loaded_size + 0x3F) & ~0x3F;
            old_span = x1_GameResource[command].size;
            if (loaded_size > old_span)
                loaded_size = old_span;
            if (command < GAME_RESOURCE_COUNT - 1 && x1_GameResource[command + 1].address == 0) {
                x1_GameResource[command + 1].size = old_span - loaded_size;
                x1_GameResource[command + 1].address = result + loaded_size;
                x1_GameResource[command].size = loaded_size;
            }
            resource_typeid_translate(command, &callback, &resource_id);
            x1_GameResource[command].state = callback;
            x1_GameResource[command].handle = resource_id;
        }
    }
    return result;
}

/* Returns the index of the resource slot at address, or -1 when there is none. */
int x1_GameResourceGetIndex(void *address) {
    int index = 0;
    GameResourceEntry *entry = x1_GameResource;
    unsigned char *resourceAddress;
    int result;

    do {
        if (index >= GAME_RESOURCE_COUNT)
            break;
        resourceAddress = entry->address;
        entry++;
        result = index++;
        if (resourceAddress == address)
            return result;
    } while (resourceAddress != 0);
    return -1;
}

/* When dump is nonzero, prints a page of the resource table with the debug font. */
void x1_GameResourceDump(int dump) {
    GameResourceEntry *entry;
    int index;
    int row;

    if (dump != 0) {
        index = GAME_RESOURCE_COUNT - 1;
        if (x1_GameResource[index].address == 0) {
            entry = &x1_GameResource[index];
            do {
                entry--;
                index--;
                if (entry->address != 0)
                    break;
            } while (index != 0);
        }
        index -= 14;
        index = index < 0 ? 0 : index;
        for (row = 0; row < 16; row++) {
            x1_xglFontDebugPrintf(64, 64 + row * 8, x1_resourceDumpRowFormat, index, x1_GameResource[index].address,
                               x1_GameResource[index].size, x1_GameResource[index].state, (u32)x1_GameResource[index].handle);
            index++;
        }
    }
}

/*
 * Frees slot and every slot after it, merging their space into slot, and clears the
 * enemy sound banks.
 */
void x1_GameResourceReset(int slot) {
    int total;
    int index;

    total = 0;
    index = slot;
    if (index < GAME_RESOURCE_COUNT) {
        for (; index < GAME_RESOURCE_COUNT; index++)
            total += x1_GameResource[index].size;
    }
    x1_GameResource[slot].size = total;
    x1_GameResource[slot].state = GAME_RESOURCE_FREE;
    x1_GameResource[slot].handle = 0;
    for (index = slot + 1; index < GAME_RESOURCE_COUNT; index++) {
        x1_GameResource[index].address = 0;
        x1_GameResource[index].size = 0;
        x1_GameResource[index].handle = 0;
        x1_GameResource[index].state = GAME_RESOURCE_FREE;
    }
    index = 0;
    do {
        EnemySeBank[index].id = 0;
        EnemySeBank[index].type = 0;
        EnemySeBank[index].name[0] = 0;
        x1_xglSoundSendEffect(0, 0, index + SOUND_BANK_ENEMY_BASE);
        index++;
    } while (index < ENEMY_SE_BANK_COUNT);
    x1_GameResourceDump(0);
    arcfilepreload = 0;
}

/*
 * Sets up the resource table over address and size, then clears the first word of
 * each fixed-address resource buffer in EE RAM.
 */
void x1_GameResourceInit(unsigned char *address, int size) {
    u32 *resource_buffer;
    int remaining = GAME_RESOURCE_COUNT - 1;
    int free_state = GAME_RESOURCE_FREE;
    GameResourceEntry *entry = x1_GameResource;

    do {
        remaining--;
        entry->address = 0;
        entry->size = 0;
        entry->handle = 0;
        entry->state = free_state;
        entry++;
    } while (remaining >= 0);

    x1_GameResource[0].address = address;
    x1_GameResource[0].size = size;
    x1_GameResourceReset(0);
    /* Reset the first word of each fixed-address resource buffer in EE RAM.
     * These addresses lie beyond the ELF's allocated data sections. */
    resource_buffer = (void *)0x01000000;
    resource_buffer[0] = 0;
    resource_buffer = (void *)0x01070800;
    resource_buffer[0] = 0;
    x1_GameResourceReadFileCallback = default_callback;
    resource_buffer = (void *)0x010B1000;
    resource_buffer[0] = 0;
    resource_buffer = (void *)0x010B4000;
    resource_buffer[0] = 0;
    resource_buffer = (void *)0x010E6000;
    resource_buffer[0] = 0;
    resource_buffer = (void *)0x010E7000;
    resource_buffer[0] = 0;
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
const char x1_soundSwdPathFormat[24] = "data\\sound\\sed\\%s.SWD";

const char x1_soundSedPathFormat[24] = "data\\sound\\sed\\%s.SED";

const char x1_soundSmdPathFormat[24] = "data\\sound\\smd\\%s.SMD";

const char x1_playerLockCommandName[16] = "player_lock";

const char x1_eventBattleCommandName[16] = "event_btl";

const char x1_mpeg2NoFadeCommandName[16] = "mpeg2_nofade";

const char x1_mpeg2BattleCommandName[16] = "mpeg2_btl";

const char x1_loadEffectCommandName[16] = "loadeffect";

const char x1_loadMovieCommandName[16] = "loadmovie";

const char x1_loadFaceCommandName[16] = "loadface";

const char x1_motionFpkPathFormat[32] = "data\\motion\\%s.fpk";

const char x1_resourceDumpRowFormat[24] = "%2d:%8x,%9d,%2d,%4x";

static GameResourceCommand command[24] = {{x1_ResResetName, command_reset, 0},
                                          {x1_ResLoadmapName, command_loadmap, 0},
                                          {x1_ResLoadactName, (char *(*)(int, char *))command_loadact, 0},
                                          {x1_loadFaceCommandName, (char *(*)(int, char *))command_loadface, 0},
                                          {x1_ResLoadmotName, command_loadmot, 0},
                                          {x1_ResLoadtexName, (char *(*)(int, char *))command_loadtex, 0},
                                          {x1_loadMovieCommandName, (char *(*)(int, char *))command_loadmovie, 0},
                                          {x1_loadEffectCommandName, (char *(*)(int, char *))command_loadeffect, 0},
                                          {x1_ResLoadeneName, (char *(*)(int, char *))command_loadene, 0},
                                          {x1_ResScriptName, (char *(*)(int, char *))command_script, 0},
                                          {x1_ResPlayerName, (char *(*)(int, char *))command_player, 0},
                                          {x1_ResDummyName, (char *(*)(int, char *))command_dummy, 0},
                                          {x1_ResLoadseName, (char *(*)(int, char *))command_loadse, 0},
                                          {x1_ResLoadsmdName, (char *(*)(int, char *))command_loadsmd, 0},
                                          {x1_ResMpeg2Name, command_mpeg2, 0},
                                          {x1_mpeg2BattleCommandName, (char *(*)(int, char *))command_mpeg2battle, 0},
                                          {x1_mpeg2NoFadeCommandName, command_mpeg2nofade, 0},
                                          {x1_ResEneseName, (char *(*)(int, char *))command_enese, 0},
                                          {x1_ResNpcseName, (char *(*)(int, char *))command_npcse, 0},
                                          {x1_eventBattleCommandName, (char *(*)(int, char *))command_event2battle, 0},
                                          {x1_ResDiskName, (char *(*)(int, char *))command_disk, 0},
                                          {x1_ResSaveName, (char *(*)(int, char *))command_save, 0},
                                          {x1_playerLockCommandName, (char *(*)(int, char *))command_player_lock, 0},
                                          {0, 0, 0}};
