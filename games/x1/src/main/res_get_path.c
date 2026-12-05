#include "common.h"
#include "main/xgl_mc.h"
#include "main/maptbl.h"
#include "main/xgl_font.h"
#include "main/xgl_sound.h"
#include "main/look_at_player.h"
#include "main/res_get_path.h"
#include "main/game_loop_state.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "main/act_1.h"
#include "main/enemy_1.h"
#include "main/game_movie.h"
#include "main/ssd_1.h"
#include "main/ssd_2.h"
#include "main/ssd_init.h"
#include "main/xgl_2.h"
#include "main/xgl_cd.h"
#include "main/game.h"
#include "main/xgl_timer0.h"
#include "res_get_path.h"
#include "x1_nml.h"
#include "x1_resource.h"
#include "x1_original_defect.h"
#include "zohar/zlog.h"

/* Scene resource script. */
#define SCENE_PATH_COUNT 20             /* scene_directories directories */
#define RES_PATH_MAX 0x100              /* path and name buffers */
#define SCENE_TXT_SIZE 0x800            /* scene script buffer */
#define SCENE_TXT_SIGNATURE 0x6E637323  /* "#scn" */
#define SCENE_TXT_EMPTY_FILL 0xCDCDCDCD /* signature value before the script is read */
#define ARX_SIGNATURE 0x00585241        /* "ARX\0" compressed resource */
/* The start of the area that the player's block takes. The original handed out no
 * temporary memory below it. */
#define RES_WORK_OFFSET 0x12A000
#define RES_WORK_MIN 0x10000 /* smallest block for temporary use */
#define RES_BLOCK_MIN 64     /* smallest allocation of a slot: the table's unit of size */
#define RES_SECTOR 2048      /* a read fills whole sectors */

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


typedef struct {
    const char *name;
    char *(*callback)(int, char *);
    void *unmodeled_08;
} GameResourceCommand;

/* A loader of RES_loadFile: (callback with the type, resource id, name). It fills the
 * block that res_block describes and returns the size of the resource. */
typedef int ResLoader(int type, int resource_id, const char *name);

struct SaveDataLeaderSeIndex {
    u8 unmodeled_00[0x100A4];
    u16 leader_se_index;
};

typedef struct {
    u8 unmodeled_00[14];
    u16 sequence_id;
} SoundLoadBuffer;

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
static void readreq(const char *name, void *buffer);
static size_t round_sector(int size);
static unsigned char *work_get(int bytes);
static void arc_release(void);
/* SCRIPT_exec2 of src/main/script.c returns its script record, which this file does not use. */
extern void *x1_SCRIPT_exec2(void);
extern int x1_GameDiskChange(int disk_number);
extern void x1_Intermission(int save_number);
extern void x1_SCRIPT_fade(int time);
static char *command_mpeg2_core(int command, char *x1_cursor, int mode);
static int next_arc_size(void *address, size_t room);
extern int x1_Enemy_LoadPreset(void *address, const char *name);
extern void x1_ACT_init(void);
extern void x1_MapChangeFadeSet(void);
static void *res_load(int command, int callback, int resource_id, const char *resource_name, ResLoader *loader);
static char *search_key(char *x1_cursor, ResourceKeyEntry *table, int *id);
extern int x1_sefLoadEffectCfName(int cf_id, char *effect_name);
extern int x1_sefLoadMemoryEffectCfName(void *data, char *effect_name, int size);
extern void x1_GameCfPlayerLoadResource(int resource_set);
extern void x1_SCRIPT_frameLock2Battle(void);
extern void x1_MapReset(void);
extern void x1_xglSoundLoadEffect(const char *name, void *address, int bank);
extern void x1_xglSoundSendSmd(void *address);
/* MAP_getPath of src/main/map_1.c: the map directory in use. */
extern const char *x1_MAP_getPath(void);
extern char *x1_MapGetName(int scene_id);
/* OV01's dataThinkNameGet: writes the path of a scene's think file. */
extern int x1_dataThinkNameGet(char *path, int scene_id);
static int RES_GetMdlFileNameSub(char *dst, int selector);
static int RES_loadFileSub(int callback, int resource_id, const char *resource_name);
u8 x1_ScenePath = 0;

static ResourceKeyEntry CID[8] = {{x1_ResEmptyName, CID0, x1_ResPcPath},   {x1_ResEmptyName, CID1, x1_ResNpcPath},
                                  {x1_ResEmptyName, CID2, x1_ResPplPath},  {x1_ResEmptyName, CID3, x1_ResPplPath},
                                  {x1_ResEmptyName, CID4, x1_ResPplPath},  {x1_ResEmptyName, CID5, x1_ResPplPath},
                                  {x1_ResEmptyName, CID6, x1_ResCitiPath}, {0, 0, 0}};

static ResourceKeyEntry RID[4] = {{x1_ResVxName, RID0, x1_ResVxVxPath},
                                  {x1_ResAgName, RID1, x1_ResAgAgPath},
                                  {x1_ResEmptyName, RID2, x1_ResEtcPath},
                                  {0, 0, 0}};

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

static ResourceKeyEntry MOBJ[10] = {
    {x1_ResMuName, MU, x1_ResMuobjMUPath},     {x1_ResMuwName, MUW, x1_ResMuwobjMuwPath},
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

static const char *scene_directories[SCENE_PATH_COUNT] = {
    x1_ResDataScenePath,         x1_ResDataSceneTestPath,     x1_ResDataSceneCheckPath,    x1_ResDataSceneCfPath,
    x1_ResDataSceneEventPath,    x1_ResDataSceneGashPath,     x1_ResDataSceneFujiPath,     x1_ResDataSceneKojimaPath,
    x1_ResDataSceneSakisakoPath, x1_ResDataSceneKonishiPath,  x1_ResDataSceneKojiPath,     x1_ResDataSceneNvYonePath,
    x1_ResDataSceneNakaharaPath, x1_ResDataSceneYajimaPath,   x1_ResDataSceneKuramotoPath, x1_ResDataSceneKeiichiPath,
    x1_ResDataSceneSatoPath,     x1_ResDataSceneSugisawaPath, x1_ResDataSceneYagiPath,     x1_ResDataSceneItaiPath};

GameResourceEntry x1_GameResource[GAME_RESOURCE_COUNT] = {0};

/* The first file that each loaded slot was read from, for the debug panels. The table itself
 * keeps only the kind and the id. */
#define RESOURCE_NAME_SIZE 72
static char resource_names[GAME_RESOURCE_COUNT][RESOURCE_NAME_SIZE];
static char resource_load_name[RESOURCE_NAME_SIZE];

const char *x1_GameResourceName(int slot) {
    return slot >= 0 && slot < GAME_RESOURCE_COUNT ? resource_names[slot] : "";
}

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

static const char *WID1[18] = {
    x1_ResRd01Name, x1_ResRd02Name, x1_ResRd03Name, x1_ResRd04Name, x1_ResRd05Name, x1_ResRd06Name,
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

static const char *EID0[56] = {x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name, x1_ResFile004Name,
                               x1_ResFile005Name, x1_ResFile006Name, x1_ResFile007Name, x1_ResFile008Name,
                               x1_ResFile009Name, x1_ResFile010Name, x1_ResFile011Name, x1_ResFile012Name,
                               x1_ResFile013Name, x1_ResFile014Name, x1_ResFile015Name, x1_ResFile016Name,
                               x1_ResFile017Name, x1_ResFile018Name, x1_ResFile019Name, x1_ResFile020Name,
                               x1_ResFile021Name, x1_ResFile022Name, x1_ResFile023Name, x1_ResFile024Name,
                               x1_ResFile025Name, x1_ResFile301Name, x1_ResFile302Name, x1_ResFile303Name,
                               x1_ResFile304Name, x1_ResFile305Name, x1_ResFile306Name, x1_ResFile307Name,
                               x1_ResFile308Name, x1_ResFile309Name, x1_ResFile310Name, x1_ResFile311Name,
                               x1_ResFile312Name, x1_ResFile313Name, x1_ResFile314Name, x1_ResFile315Name,
                               x1_ResFile316Name, x1_ResFile317Name, x1_ResFile318Name, x1_ResFile319Name,
                               x1_ResFile320Name, x1_ResFile321Name, x1_ResFile322Name, x1_ResFile323Name,
                               x1_ResFile324Name, x1_ResFile325Name, x1_ResEmptyName,   x1_ResEmptyName,
                               x1_ResEmptyName,   x1_ResEmptyName,   x1_ResFile114Name, 0};

static const char *EID1[15] = {
    x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name, x1_ResFile004Name, x1_ResFile005Name,
    x1_ResFile006Name, x1_ResFile007Name, x1_ResFile008Name, x1_ResFile009Name, x1_ResFile010Name,
    x1_ResFile011Name, x1_ResFile012Name, x1_ResFile013Name, x1_ResFile014Name, 0};

static const char *EID2[7] = {x1_ResFile001Name,
                              x1_ResFile002Name,
                              x1_ResFile003Name,
                              x1_ResFile004Name,
                              x1_ResFile005Name,
                              x1_ResFile006Name,
                              0};

static const char *EID3[8] = {x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name, x1_ResFile004Name,
                              x1_ResFile005Name, x1_ResFile006Name, x1_ResFile007Name, 0};

static const char *EID4[8] = {x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name, x1_ResFile004Name,
                              x1_ResFile005Name, x1_ResFile006Name, x1_ResFile007Name, 0};

static const char *EID5[7] = {x1_ResFile001Name,
                              x1_ResFile002Name,
                              x1_ResFile003Name,
                              x1_ResFile004Name,
                              x1_ResFile005Name,
                              x1_ResFile006Name,
                              0};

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

static const char *MID0[182] = {x1_ResFile000Name, x1_ResFile001Name,
                                x1_ResFile002Name, x1_ResFile003Name,
                                x1_ResFile004Name, x1_ResFile005Name,
                                x1_ResFile006Name, x1_ResFile007Name,
                                x1_ResFile008Name, x1_ResFile009Name,
                                x1_ResFile010Name, x1_ResFile011Name,
                                x1_ResFile012Name, x1_ResFile013Name,
                                x1_ResFile014Name, x1_ResFile015Name,
                                x1_ResFile016Name, x1_ResFile017Name,
                                x1_ResFile018Name, x1_ResFile019Name,
                                x1_ResFile020Name, x1_ResFile021Name,
                                x1_ResFile022Name, x1_ResFile023Name,
                                x1_ResFile024Name, x1_ResFile025Name,
                                x1_ResFile026Name, x1_ResFile027Name,
                                x1_ResFile028Name, x1_ResFile029Name,
                                x1_ResFile030Name, x1_ResFile031Name,
                                x1_ResFile032Name, x1_ResFile033Name,
                                x1_ResFile034Name, x1_ResFile035Name,
                                x1_ResFile036Name, x1_ResFile037Name,
                                x1_ResFile038Name, x1_ResFile039Name,
                                x1_ResFile040Name, x1_ResFile041Name,
                                x1_ResFile042Name, x1_ResFile043Name,
                                x1_ResFile044Name, x1_ResFile045Name,
                                x1_ResFile046Name, x1_ResFile047Name,
                                x1_ResFile048Name, x1_ResFile049Name,
                                x1_ResFile050Name, x1_ResFile051Name,
                                x1_ResFile052Name, x1_ResFile053Name,
                                x1_ResFile054Name, x1_ResFile055Name,
                                x1_ResFile056Name, x1_ResFile057Name,
                                x1_ResFile058Name, x1_ResFile059Name,
                                x1_ResFile060Name, x1_ResFile061Name,
                                x1_ResFile062Name, x1_ResFile063Name,
                                x1_ResFile064Name, x1_ResFile065Name,
                                x1_ResFile066Name, x1_ResFile067Name,
                                x1_ResFile068Name, x1_ResFile069Name,
                                x1_ResFile070Name, x1_ResFile071Name,
                                x1_ResFile072Name, x1_ResFile073Name,
                                x1_ResFile074Name, x1_ResFile075Name,
                                x1_ResFile076Name, x1_ResFile077Name,
                                x1_ResFile078Name, x1_ResFile079Name,
                                x1_ResFile080Name, x1_ResFile081Name,
                                x1_ResFile082Name, x1_ResFile083Name,
                                x1_ResFile084Name, x1_ResFile085Name,
                                x1_ResFile086Name, x1_ResFile087Name,
                                x1_ResFile088Name, x1_ResFile089Name,
                                x1_ResFile090Name, x1_ResFile091Name,
                                x1_ResFile092Name, x1_ResFile093Name,
                                x1_ResFile094Name, x1_ResFile095Name,
                                x1_ResFile096Name, x1_ResFile097Name,
                                x1_ResFile098Name, x1_ResFile099Name,
                                x1_ResFile100Name, x1_ResFile101Name,
                                x1_ResFile102Name, x1_ResFile103Name,
                                x1_ResFile104Name, x1_ResFile105Name,
                                x1_ResFile106Name, x1_ResFile107Name,
                                x1_ResFile108Name, x1_ResFile109Name,
                                x1_ResFile110Name, x1_ResFile111Name,
                                x1_ResFile112Name, x1_ResFile113Name,
                                x1_ResFile114Name, x1_ResFile115Name,
                                x1_ResFile116Name, x1_ResFile117Name,
                                x1_ResFile118Name, x1_ResFile119Name,
                                x1_ResFile120Name, x1_ResFile121Name,
                                x1_ResFile122Name, x1_ResFile123Name,
                                x1_ResFile124Name, x1_ResFile125Name,
                                x1_ResFile126Name, x1_ResFile127Name,
                                x1_ResFile128Name, x1_ResFile129Name,
                                x1_ResFile130Name, x1_ResFile131Name,
                                x1_ResFile132Name, x1_ResFile133Name,
                                x1_ResFile134Name, x1_ResFile135Name,
                                x1_ResFile136Name, x1_ResFile137Name,
                                x1_ResFile138Name, x1_ResFile139Name,
                                x1_ResFile140Name, x1_ResFile141Name,
                                x1_ResFile142Name, x1_ResFile143Name,
                                x1_ResFile144Name, x1_ResFile145Name,
                                x1_ResFile146Name, x1_ResFile147Name,
                                x1_ResFile148Name, x1_ResFile149Name,
                                x1_ResFile150Name, x1_ResFile151Name,
                                x1_ResFile152Name, x1_ResFile153Name,
                                x1_ResFile154Name, x1_ResFile155Name,
                                x1_ResFile156Name, x1_ResFile157Name,
                                x1_ResFile158Name, x1_ResFile159Name,
                                x1_ResFile160Name, x1_ResFile161Name,
                                x1_ResFile162Name, x1_ResFile163Name,
                                x1_ResFile164Name, x1_ResFile165Name,
                                x1_ResFile166Name, x1_ResFile167Name,
                                x1_ResFile168Name, x1_ResFile169Name,
                                x1_ResFile170Name, x1_ResFile171Name,
                                x1_ResFile172Name, x1_ResFile173Name,
                                x1_ResFile174Name, x1_ResFile175Name,
                                x1_ResFile176Name, x1_ResFile177Name,
                                x1_ResFile178Name, x1_ResFile179Name,
                                x1_ResFile180Name, 0};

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

static const char *MUW[21] = {x1_ResFile001Name, x1_ResFile002Name, x1_ResFile003Name,
                              x1_ResFile004Name, x1_ResFile005Name, x1_ResFile006Name,
                              x1_ResFile007Name, x1_ResFile008Name, x1_ResFile009Name,
                              x1_ResFile010Name, x1_ResFile011Name, x1_ResFile012Name,
                              x1_ResFile013Name, x1_ResFile014Name, x1_ResFile015Name,
                              x1_ResFile016Name, x1_ResFile017Name, x1_ResFile018Name,
                              x1_ResFile019Name, x1_ResFile020Name, 0};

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

static const char *leader_se_prefixes[7];

static char dummy_3[15];

static const char root_4[6];

static const char dummy_5[6];

static char base_6[13];

static char base_7[29];

static char base_8[24];

static const char base_9[6];

static char base_2[18];

static const char *leader_se_prefixes[7] = {x1_ResEmptyName, x1_ResSOName, x1_ResKMName, x1_ResCSName,
                                            x1_ResMOName,    x1_ResJRName, x1_ResZ8Name};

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

/* The entry of the scene archive that the next load takes. */
static int arcno;

/* The scene archive in use, or null when every resource comes from its own file. */
static const u8 *arcfileaddr;

/* Not 0 while the archive of the next scene, read ahead of time, waits for its load. */
static int arcfilepreload;

/* The allocation that holds the scene archive, and the size of the archive file. The
 * original read the archive to the top of memory, below the end by its size. */
static u8 *arc_block;
static int arc_bytes;

/* The path of the scene archive in use, by which the render pack names the twins of its
 * members. */
static char arc_path[RES_PATH_MAX];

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

/* Element 0 is the flag that a borrow of the free area did not fit. The original copied
 * the offset table of a scene archive into a 64-word array in front of this one, and the
 * table of a large archive ran over it (arc_header_overrun). The archive's table is read in
 * place here. */
static u8 GameResourceWorkReloadTable[0x80];

static u8 GameResourceWorkReloadLeader;

/* The size of the area that the table describes, in the original's bytes. */
static int resource_capacity;

/* The block for temporary use that stands for the free part of the area. */
static unsigned char *work_block;
static int work_bytes;

/* The block that RES_loadFileSub fills. While base is null the resource is only measured:
 * no file is read, and real_end collects the number of bytes that the allocation needs. */
static struct {
    u8 *base;
    size_t bytes;
    size_t real_end;
} res_block;

static int log_channel(void) {
    static int channel = -1;

    if (channel < 0)
        channel = zlog_channel("x1");
    return channel;
}

static void default_callback(void) {
    x1_xglSleep();
}

/* The first free entry gets a block that holds no data, so that its address is not null and
 * differs from every other entry's. size is the free rest of the area. */
/*
 * The blocks of the slots that a reset emptied, kept for the next load into the same
 * slot. The original placed every slot at the sum of the sizes before it in one fixed
 * area, so loading the same scene again put each file at the address it had before. The
 * field relies on it after a battle: Game_Data_Pop reloads the scene's resources and then
 * restores the actors saved before the battle, whose model, texture and motion pointers
 * name those addresses. A slot loaded again with a block of the size it had gets its old
 * block back, so the pointers stay valid. The twins registered for the block stay with it
 * while it is kept, and the reads into it register them again. Blocks are kept only by
 * the resets that a scene's resource script makes: a battle loads its own scene between
 * the field's two loads, so a kept block waits until its slot is loaded again, and goes
 * when that load needs another size or a reset outside a script empties the slot.
 */
static void *recycled_block[GAME_RESOURCE_COUNT];
static int recycle_active;

static void recycle_drop(int index) {
    if (recycled_block[index] != 0) {
        x1_resource_free(recycled_block[index]);
        recycled_block[index] = 0;
    }
}

/* Keeps the block of a used slot that a reset in a resource script empties, or frees it. */
static void recycle_put(int index, void *block) {
    recycle_drop(index);
    if (block == 0)
        return;
    if (!recycle_active || x1_GameResource[index].state == GAME_RESOURCE_FREE) {
        x1_resource_free(block);
        return;
    }
    recycled_block[index] = block;
}

/* The kept block of the slot when it was allocated with bytes bytes, or 0 after freeing it. */
static void *recycle_take(int index, size_t bytes) {
    void *block = recycled_block[index];

    if (block == 0)
        return 0;
    recycled_block[index] = 0;
    if (zmem_block_size(block) != bytes) {
        x1_resource_free(block);
        return 0;
    }
    return block;
}

static void tail_place(int index, int size) {
    GameResourceEntry *entry = &x1_GameResource[index];

    entry->address = x1_resource_alloc(RES_BLOCK_MIN, "x1 resource table end");
    entry->size = size;
    entry->handle = 0;
    entry->state = GAME_RESOURCE_FREE;
    if (entry->address == 0)
        zlog_write(log_channel(), ZLOG_ERROR, "no memory for the end of the resource table at slot %d", index);
}

/* The place of an entry in the original's area: the sizes of the entries before it. */
static int entry_offset(int index) {
    int offset = 0;
    int before;

    for (before = 0; before < index; before++)
        offset += x1_GameResource[before].size;
    return offset;
}

/* The work block with at least bytes bytes. It has the size of the whole area, so that it
 * stays where it is for every request the original could serve. */
static unsigned char *work_get(int bytes) {
    if (bytes < resource_capacity)
        bytes = resource_capacity;
    if (bytes < RES_WORK_MIN)
        bytes = RES_WORK_MIN;
    if (work_block == 0 || work_bytes < bytes) {
        if (work_block != 0)
            zlog_write(log_channel(), ZLOG_WARN, "the resource work block grows from %d to %d bytes and moves",
                       work_bytes, bytes);
        x1_resource_free(work_block);
        work_block = x1_resource_alloc((size_t)bytes, "x1 resource work");
        work_bytes = work_block != 0 ? bytes : 0;
    }
    return work_block;
}

/* Frees the scene archive in memory. A read ahead that still runs finishes first. */
static void arc_release(void) {
    if (arc_block != 0) {
        while (x1_xglCdSync() != 0)
            x1_xglSleep();
        x1_resource_free(arc_block);
    }
    arc_block = 0;
    arc_bytes = 0;
    arcfileaddr = 0;
    arcfilepreload = 0;
}

const char *x1_RES_getPath(void) {
    if (x1_ScenePath >= SCENE_PATH_COUNT)
        x1_ScenePath = 0;
    return scene_directories[x1_ScenePath];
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

/*
 * Returns memory for temporary use. The original returned the address of the first free
 * slot, but not below the first RES_WORK_OFFSET bytes of the area, which the player's
 * block takes. Here it is the work block, which no resource shares.
 */
void *x1_GameResourceGetFreeAddr(void) {
    return work_get(0);
}

int x1_GameResourceGetFreeSize(void) {
    return work_block != 0 ? work_bytes : 0;
}

/*
 * Returns memory for a screen that borrows the free part of the area. When the first free
 * slot is not larger than size, it sets the reload flag: the original then handed out the
 * area from RES_WORK_OFFSET on, over the resources loaded there.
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
                return work_get(size);
            break;
        }
        index++;
        entry++;
    } while (index < GAME_RESOURCE_COUNT);
    GameResourceWorkReloadTable[0] = 1;
    x1_resource_limit_note("a borrow of %d bytes does not fit the free part of the area", size);
    return work_get(size);
}

/*
 * Reloads the current scene after GameResourceWorkAlloc could not fit a block.
 * Otherwise sets the map change fade. The borrowed block damaged nothing here, so
 * the reload is an option.
 */
void x1_GameResourceWorkReload(void) {
    if (GameResourceWorkReloadTable[0] != 0 && x1_resource_options.reload_after_borrow != 0) {
        x1_ACT_init();
        x1_GameResourceLoad(x1_GameLoopState.current_event_id);
        return;
    }
    x1_MapChangeFadeSet();
}

/*
 * Takes size bytes (rounded up to 64) from the first free slot, splitting the slot
 * in two. Returns the block, or 0 when no slot is free.
 */
void *x1_GameResourceAlloc(int size) {
    int index;
    int rest;
    unsigned char *block;

    index = resource_get_free();
    if (index == -1)
        return 0;

    size = (size + 63) & ~63;
    rest = x1_GameResource[index].size - size;
    if (rest < 0)
        x1_resource_limit_note("a block of %d bytes for slot %d, %d free", size, index, x1_GameResource[index].size);
    block = recycle_take(index, size > RES_BLOCK_MIN ? (size_t)size : RES_BLOCK_MIN);
    if (block == 0)
        block = x1_resource_alloc(size > RES_BLOCK_MIN ? (size_t)size : RES_BLOCK_MIN, "x1 resource block");
    if (block == 0)
        return 0;
    x1_resource_free(x1_GameResource[index].address);
    x1_GameResource[index].address = block;
    x1_GameResource[index].size = size;
    x1_GameResource[index].state = RES_TYPE_ALLOC;
    x1_GameResource[index].handle = x1_xglSRand();
    resource_names[index][0] = 0;
    /* The original wrote the entry behind the last one when the last slot was taken. */
    if (index + 1 < GAME_RESOURCE_COUNT)
        tail_place(index + 1, rest);
    return block;
}

/*
 * Resizes the block at address to size (rounded up to 64) by taking or giving back
 * space from the following free slot. Returns the block, or 0 when it is not the last
 * used slot. The original's block grew in place into the free area. Here a block that
 * grows is a new allocation with the old contents, and the old one is freed.
 */
void *x1_GameResourceRealloc(void *address, int size) {
    int index;
    int combined_size;
    size_t old_bytes;
    unsigned char *block;

    index = x1_GameResourceGetIndex(address);
    if (index < 0 || index + 1 >= GAME_RESOURCE_COUNT)
        return 0;
    if (x1_GameResource[index + 1].state == GAME_RESOURCE_FREE) {
        combined_size = x1_GameResource[index].size + x1_GameResource[index + 1].size;
        size = (size + 63) & ~63;
        if (size > combined_size)
            x1_resource_limit_note("slot %d grows to %d bytes, %d free", index, size, combined_size);
        old_bytes = zmem_block_size(address);
        if ((size_t)size > old_bytes) {
            block = x1_resource_alloc((size_t)size, "x1 resource block");
            if (block == 0)
                return 0;
            memcpy(block, address, old_bytes);
            x1_resource_free(address);
            x1_GameResource[index].address = block;
            address = block;
        }
        x1_GameResource[index].size = size;
        x1_GameResource[index + 1].size = combined_size - size;
        return address;
    }
    return 0;
}

static u32 arc_word(u32 index) {
    u32 value;

    memcpy(&value, arcfileaddr + (size_t)index * 4, sizeof(value));
    return value;
}

/*
 * Finds entry arcno of the open archive: where its bytes are and how many the archive
 * stores for it. An archive starts with the size of its table in bytes and one end offset
 * for each entry, counted from the first 64-byte boundary behind the table. Returns 0 when
 * the table or the entry does not lie in the file.
 */
static int arc_entry(const u8 **source, int *stored) {
    u32 table_bytes;
    u32 data;
    u32 begin;
    u32 end;

    if (arc_bytes < 8)
        return 0;
    table_bytes = arc_word(0);
    data = (table_bytes + 0x40) & 0xFFFFFFC0u;
    if (table_bytes > (u32)arc_bytes - 4 || data > (u32)arc_bytes || (u32)arcno >= table_bytes >> 2)
        return 0;
    begin = arcno == 0 ? 0 : arc_word((u32)arcno);
    end = arc_word((u32)arcno + 1);
    *source = arcfileaddr + data + begin;
    *stored = (int)(end - begin);
    if (*stored > 0 && (begin > (u32)arc_bytes - data || (u32)*stored > (u32)arc_bytes - data - begin))
        return 0;
    return 1;
}

/* The words of the original's static copy of an archive table (archeader). */
#define ARC_HEADER_WORDS 64

/*
 * The original's first next_arc_size of an archive copied its table, words 0 to N for N
 * entries, into the 64-word array archeader. Fifteen archives of the disc have more than 63
 * entries (cf1800.a 102), and the copy ran on into what follows archeader in the data
 * segment: GameResourceWorkReloadTable (0x80 bytes, words 64 to 95) and the head of the scene
 * movie's record mi (words 96 to 102 of cf1800.a, 28 bytes). Element 0 of the reload table is
 * the flag of GameResourceWorkReload, which takes the low byte of the archive's word 64. Every
 * reader of the flag runs after GameResourceWorkAlloc has set it again, so no scene of the
 * disc shows a difference, but the words land where they landed on the console. The head of
 * mi was the console's disc stream record of a movie opened by path, which xglMovieOpen
 * fills; the port's player streams through the file layer and has no such record, so those
 * words have no place. The later reads of the table come from the same memory and are taken
 * from the archive here.
 */
static void arc_header_overrun(void) {
    u32 count;
    u32 index;
    static int reported;

    if (arc_bytes < 4)
        return;
    count = arc_word(0) >> 2;
    if (count < ARC_HEADER_WORDS)
        return;
    if (!reported) {
        reported = 1;
        X1_ORIGINAL_DEFECT(A9, "next_arc_size: a scene archive table of more than 63 entries runs past archeader");
    }
    for (index = ARC_HEADER_WORDS; index <= count && (size_t)index * 4 + 4 <= (size_t)arc_bytes; index++) {
        u32 word = arc_word(index);
        u32 offset = (index - ARC_HEADER_WORDS) * 4;

        if (offset >= sizeof(GameResourceWorkReloadTable))
            break;
        memcpy(&GameResourceWorkReloadTable[offset], &word, sizeof(word));
    }
}

/* The size that an entry of stored bytes has in memory: its own, or the expanded size of
 * a packed stream. -1 for a packed stream with a header that the expander refuses. */
static int arc_entry_size(const u8 *source, int stored, int *packed) {
    u32 words[4] = {0, 0, 0, 0};

    *packed = 0;
    if (stored <= 0)
        return stored;
    memcpy(words, source, stored < 16 ? (size_t)(stored & ~3) : 16);
    if (words[0] != ARX_SIGNATURE)
        return stored;
    *packed = 1;
    if (stored < 16 || words[3] != 0 || words[1] > (u32)INT32_MAX - 3)
        return -1;
    return (int)words[1];
}

/*
 * Takes the next entry of the scene archive: copies it to address, expanding packed
 * data, and returns its size. With a null address it only returns the size. room is
 * the number of bytes that address has. After the last entry the archive is closed and
 * later loads read their own files again.
 */
static int next_arc_size(void *address, size_t room) {
    const u8 *source = 0;
    int stored = 0;
    int packed = 0;
    int size;
    u32 count;

    if (arcno == 0)
        arc_header_overrun();
    if (!arc_entry(&source, &stored)) {
        zlog_write(log_channel(), ZLOG_ERROR, "entry %d of the scene archive does not lie in its %d bytes", arcno,
                   arc_bytes);
        arcfileaddr = 0;
        return 0;
    }
    count = arc_word(0) >> 2;
    size = arc_entry_size(source, stored, &packed);
    if (size > 0 && address != 0) {
        if ((((size_t)size + 3) & ~(size_t)3) > room) {
            zlog_write(log_channel(), ZLOG_ERROR, "entry %d of the scene archive has %d bytes, the block %zu", arcno,
                       size, room);
        } else if (packed) {
            size = x1_xglArxExtractBounded((u32 *)address, room & ~(size_t)3, (const u32 *)source,
                                           (size_t)stored & ~(size_t)3);
        } else {
            memcpy(address, source, (size_t)size);
        }
    }
    arcno++;
    if (count <= (u32)arcno)
        arcfileaddr = 0;
    return size;
}

/* Returns the start of the next line, skipping blank characters and ";" comment lines. */
static u8 *next_line(u8 *x1_cursor) {
    for (;;) {
        /* The end of the text also ends a line: see GameResourceLoad. */
        while (*x1_cursor != '\n' && *x1_cursor != '\r' && *x1_cursor != 0)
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
 * match. When nothing matches, *id is 0 and cursor is returned.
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
        x1_GameLoopState.map_number = (s16)group_id;
        x1_GameLoopState.map = load_result;
        x1_MapChangeFadeSet();
        x1_MapReset();
    }
    return x1_cursor;
}

/* Parses a model key and loads it as a model resource. */
static char *command_loadact(int command, char *x1_cursor) {
    int resource_id = 0;
    char *next_cursor = search_key(x1_cursor, model, &resource_id);

    x1_RES_loadFile(command, RES_TYPE_MODEL, resource_id, 0);
    return next_cursor;
}

/* Parses a model key and loads its face variant (the key plus RES_ID_FACE). */
static char *command_loadface(int command, char *x1_cursor) {
    int resource_id = 0;
    char *next_cursor = search_key(x1_cursor, model, &resource_id);

    x1_RES_loadFile(command, RES_TYPE_MODEL, resource_id + RES_ID_FACE, 0);
    return next_cursor;
}

/*
 * The motions that early versions of rooms name and the disc does not hold, with the motion the
 * same character takes in the rooms that shipped. cf0350, cf0380 and cf0410 (Ver 1.00 of 5/30)
 * load EID_GUNO_001 with guno_301; every later room loads that character with guno_001. Without
 * the motion the resource script stops placing its slots and the room has no map (B1).
 */
static void cut_motion_name(char *name) {
    static const char *const kRenamed[][2] = {{"guno_301", "guno_001"}};
    size_t i;

    for (i = 0; i < sizeof(kRenamed) / sizeof(kRenamed[0]); i++) {
        if (strcmp(name, kRenamed[i][0]) == 0) {
            X1_ORIGINAL_DEFECT(B1, "a resource script names a motion that is not on the disc");
            zlog_write(log_channel(), ZLOG_INFO, "motion %s is not on the disc: %s is loaded in its place",
                       kRenamed[i][0], kRenamed[i][1]);
            strcpy(name, kRenamed[i][1]);
            return;
        }
    }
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
    cut_motion_name(name);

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
        ActorResource *resource = x1_RES_loadFileName(command, RES_TYPE_MOTION_NAMED, name, 0);

        /* The number goes into byte 6 of the motion pack file, which no pack on the disc
         * uses. The original wrote it also when the pack was missing, to address 6. */
        if (resource != 0)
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
static char *command_loadtex(int command, char *x1_cursor) {
    int resource_id = 0;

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
static char *command_loadmovie(int command, char *x1_cursor) {
    int resource_id = 0;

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

/*
 * Loads the effect named effect_name into the effect library's memory, from the archive
 * when one is open. Nothing stays in the slot. The original expanded the archive entry at
 * the slot's address and the library copied it from there. Here the entry is expanded
 * into a block of its own that lives until the library has its copy.
 */
static int command_loadeffect_sub(int type, int resource_id, const char *effect_name) {
    char name[256];

    strncpy(name, effect_name, sizeof(name) - 1);
    name[sizeof(name) - 1] = 0;
    if (arcfileaddr != 0) {
        const u8 *source = 0;
        int stored = 0;
        int packed = 0;
        int size = 0;
        size_t room = 0;
        void *stage = 0;

        if (arc_entry(&source, &stored))
            size = arc_entry_size(source, stored, &packed);
        if (size > 0) {
            room = ((size_t)size + 15) & ~(size_t)15;
            stage = x1_resource_alloc(room, "x1 effect file of the scene archive");
        }
        size = next_arc_size(stage, room);
        x1_sefLoadMemoryEffectCfName(stage, name, stage != 0 ? size : 0);
        x1_resource_free(stage);
        return 0;
    }
    /* The first argument was the slot's address, which the effect library does not use. */
    x1_sefLoadEffectCfName(0, name);
    return 0;
}

/* Parses an effect name up to the next blank and loads it as an effect resource. */
static char *command_loadeffect(int command, char *x1_cursor) {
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
    res_load(command, RES_TYPE_EFFECT, 0, effect_name, command_loadeffect_sub);
    return x1_cursor;
}

/* Loads the enemy preset into the preset buffer, from the archive when one is open. Nothing
 * stays in the slot. */
static int command_loadene_sub(int type, int resource_id, const char *name) {
    if (arcfileaddr != 0) {
        /* The entry has to fit what is left of the allocation that holds the buffer. */
        const unsigned char *preset = x1_AdrsEnemyPreset;
        const unsigned char *block = zmem_block_base(preset);
        size_t room = block != 0 ? zmem_block_size(preset) - (size_t)(preset - block) : 0;

        if (room == 0)
            zlog_write(log_channel(), ZLOG_ERROR, "the enemy preset buffer is not an allocation of the game's memory");
        next_arc_size(room != 0 ? x1_AdrsEnemyPreset : 0, room);
    } else {
        x1_Enemy_LoadPreset(x1_AdrsEnemyPreset, name);
    }

    return 0;
}

/* Parses an enemy preset name and loads it as an enemy preset resource. */
static char *command_loadene(int command, char *x1_cursor) {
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
    res_load(command, RES_TYPE_ENEMY_PRESET, 0, name, command_loadene_sub);
    return x1_cursor;
}

/*
 * Parses a script name, appends ".evt" to the current scene directory, and loads
 * and runs it unless flag 0x40 is set.
 */
static char *command_script(int command, char *x1_cursor) {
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

static char *command_player(int command, char *x1_cursor) {
    x1_GameCfPlayerLoadResource(0);
    return x1_cursor;
}

/*
 * Takes an empty block as the first free slot when the slot behind resource_id is not in
 * use, otherwise cuts the block of resource_id to no bytes. Returns the cursor.
 */
static char *command_dummy(int resource_id, char *x1_cursor) {
    /* The original read the entry behind the table for the last slot. */
    if (resource_id < 0 || resource_id + 1 >= GAME_RESOURCE_COUNT)
        return x1_cursor;
    if (x1_GameResource[resource_id + 1].address == 0)
        x1_GameResourceAlloc(0);
    else
        x1_GameResourceRealloc(x1_GameResource[resource_id].address, 0);
    return x1_cursor;
}

/*
 * Writes the leader foot-step sound name to dst: the two-letter prefix of the
 * leader bank entry, "_", then foot_name.
 */
void x1_RES_GetLeaderSeName(char *dst) {
    struct SaveDataLeaderSeIndex *save = (struct SaveDataLeaderSeIndex *)x1_SaveData;
    const char *src = leader_se_prefixes[save->leader_se_index];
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
static char *command_loadse(int command, char *script_cursor) {
    u8 *x1_cursor = (u8 *)script_cursor;
    int room;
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
    room = x1_GameResourceGetFreeSize();
    if (address == 0)
        return (char *)x1_cursor;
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
            first_size = next_arc_size((void *)address, (size_t)room);
            second_address = (void *)(address + (first_size > 0 ? first_size : 0));
            second_size = next_arc_size(second_address, (size_t)(room - (first_size > 0 ? first_size : 0)));
        } else {
            sprintf(path, x1_soundSwdPathFormat, env_name);
            first_size = x1_xglCdReadFile(path, address, 0, 0);
            second_address = address + (first_size > 0 ? first_size : 0);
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

    /* A "." sequence name sends no sequence. Any other name loads and sends its SMD. */
    if (sequence_name[0] != 0) {
        if (sequence_name[0] == '.') {
            x1_xglSoundSendSmd(0);
        } else {
            int size;
            if (arcfileaddr != 0) {
                size = next_arc_size(address, (size_t)room);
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
    return (char *)x1_cursor;
}

/*
 * Parses a list of sequence names, one per sequence slot, and sends each loaded
 * sequence to its slot. A "+" prefix sets normal volume. A "-" prefix skips the send
 * when that sequence is already playing in the slot.
 */
static char *command_loadsmd(int command, char *script_cursor) {
    u8 *x1_cursor = (u8 *)script_cursor;
    int room;
    char name[0x40];
    char path[0x100];
    s16 character;
    unsigned char *address;
    int sequence_index;
    int first_character;

    sequence_index = 0;
    address = x1_GameResourceGetFreeAddr();
    room = x1_GameResourceGetFreeSize();
    if (address == 0)
        return (char *)x1_cursor;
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
                file_size = next_arc_size((void *)address, (size_t)room);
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
    return (char *)x1_cursor;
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

static char *command_mpeg2battle(int command, char *x1_cursor) {
    x1_SCRIPT_fade(2);
    return command_mpeg2_core(command, x1_cursor, MPEG2_MODE_BATTLE);
}

static char *command_mpeg2nofade(int command, char *x1_cursor) {
    return command_mpeg2_core(command, x1_cursor, MPEG2_MODE_NOFADE);
}

static char *command_event2battle(int command, char *x1_cursor) {
    x1_SCRIPT_frameLock2Battle();
    return x1_cursor;
}

static char *command_player_lock(int command, char *x1_cursor) {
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
    int room;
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
    room = x1_GameResourceGetFreeSize();
    if (address == 0)
        return next;
    for (slot = 0; slot < ENEMY_SE_BANK_COUNT - 1; slot++) {
        if (EnemySeBank[slot].id == 0)
            break;
    }
    EnemySeBank[slot].id = resource_id;
    EnemySeBank[slot].type = mode;
    EnemySeBank[slot].foot = motion_id;
    /* The record has 16 bytes for the name. The original copied a longer name over the
     * records behind it. */
    strncpy(EnemySeBank[slot].name, name, sizeof(EnemySeBank[slot].name) - 1);
    EnemySeBank[slot].name[sizeof(EnemySeBank[slot].name) - 1] = 0;

    if (arcfileaddr != 0) {
        first_size = next_arc_size(address, (size_t)room);
        second_address = address + (first_size > 0 ? first_size : 0);
        second_size = next_arc_size(second_address, (size_t)(room - (first_size > 0 ? first_size : 0)));
        if (first_size != 0 && second_size != 0)
            x1_xglSoundSendEffect(address, second_address, slot + SOUND_BANK_ENEMY_BASE);
    } else {
        x1_xglSoundLoadEffect(name, address, slot + SOUND_BANK_ENEMY_BASE);
    }
    return next;
}

static char *command_enese(int command, char *x1_cursor) {
    return command_enenpcse(command, x1_cursor, ENEMY_SE_ENEMY);
}

static char *command_npcse(int command, char *x1_cursor) {
    return command_enenpcse(command, x1_cursor, ENEMY_SE_NPC);
}

static char *command_disk(int command, char *x1_cursor) {
    x1_GameDiskChange((unsigned char)x1_cursor[0] - '0');
    return x1_cursor;
}

static char *command_save(int command, char *x1_cursor) {
    int save_number = 0;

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
 * Reads the script of a scene into scene_txt_buffer. A script longer than the buffer is
 * refused: the original read it over the data behind the buffer. Returns 0 when the file
 * is missing or too long.
 */
static int scene_text_read(const char *path, int mode) {
    int size = x1_xglCdGetFileSize(path);

    if (size > SCENE_TXT_SIZE) {
        zlog_write(log_channel(), ZLOG_ERROR, "%s has %d bytes, a resource script has at most %d", path, size,
                   SCENE_TXT_SIZE);
        return 0;
    }
    if (size <= 0)
        return 0;
    x1_xglCdReadFile(path, scene_txt_buffer.text, mode, 1);
    return 1;
}

/*
 * Reads the scene archive at path, of archive_size bytes, into an allocation of its own.
 * The original read it to the top of memory, below the end by its size in whole sectors.
 */
static void scene_archive_read(const char *path, int archive_size, int mode) {
    snprintf(arc_path, sizeof(arc_path), "%s", path);
    arc_block = x1_resource_alloc(round_sector(archive_size), "x1 scene archive");
    arc_bytes = arc_block != 0 ? archive_size : 0;
    if (arc_block != 0)
        x1_xglCdReadFile(path, arc_block, mode, 1);
}

/*
 * The scene archive reader by itself, for tools and tests: opens the archive at path in
 * place of the one in use, and returns the number of its entries, or 0 when there is no
 * such file. While it is open, the loaders take their files from it, as during a scene
 * load.
 */
int x1_RES_arcOpen(const char *path) {
    int size;

    arc_release();
    arcno = 0;
    size = x1_xglCdGetFileSize(path);
    if (size <= 0)
        return 0;
    scene_archive_read(path, size, 0);
    arcfileaddr = arc_block;
    return x1_RES_arcLeft();
}

/* Number of entries that the open archive still has. 0 when none is open. */
int x1_RES_arcLeft(void) {
    u32 count;

    if (arcfileaddr == 0 || arc_bytes < 4)
        return 0;
    count = arc_word(0) >> 2;
    return count > (u32)arcno ? (int)(count - (u32)arcno) : 0;
}

/* Takes the next entry: copies it to address, which has room bytes, and returns its size.
 * A null address only returns the size. -1 when no archive is open. */
int x1_RES_arcNext(void *address, int room) {
    if (arcfileaddr == 0)
        return -1;
    return next_arc_size(address, room > 0 ? (size_t)room : 0);
}

void x1_RES_arcClose(void) {
    arc_release();
}

/*
 * Reads the scene script of scene_number. When its archive (the same name with an
 * "a" extension) exists, reads it ahead of time for GameResourceLoad. Both reads run
 * in the background.
 */
void x1_GameResourcePreLoad(int scene_number) {
    char path[256];
    char *archive_path;
    int archive_size;

    archive_path = RES_getScenePath(path, scene_number);
    arc_release();
    if (x1_xglCdGetFileSize(path) > 0) {
        scene_text_read(path, 1);

        archive_path[0] = 'a';
        archive_path[1] = '\0';
        archive_size = x1_xglCdGetFileSize(path);
        if (archive_size > 0) {
            scene_archive_read(path, archive_size, 1);
            arcfilepreload = arc_block != 0;
        }
    }
}

/*
 * Loads the resources of scene_id: reads its script and archive (or uses the
 * archive that was read ahead), then runs each command line of the script up to #end.
 */
void x1_GameResourceLoad(int scene_id) {
    char path[0x100];
    u8 *x1_cursor;
    char *extension;
    int file_size;

    arcno = 0;
    x1_GameLoopState.current_event_id = scene_id;
    recycle_active = 1;
    if (arcfilepreload != 0) {
        /* The reads that GameResourcePreLoad started have to be complete. The original
         * left that to its caller. */
        while (x1_xglCdSync() != 0)
            x1_xglSleep();
        arcfileaddr = arc_block;
    } else {
        arc_release();
        scene_txt_buffer.header.signature = SCENE_TXT_EMPTY_FILL;
        extension = RES_getScenePath(path, scene_id);
        scene_text_read(path, 0);
        *extension++ = 'a';
        *extension = '\0';
        file_size = x1_xglCdGetFileSize(path);
        if (file_size > 0) {
            scene_archive_read(path, file_size, 0);
            arcfileaddr = arc_block;
        }
    }

    x1_cursor = scene_txt_buffer.text;
    if (scene_txt_buffer.header.signature == SCENE_TXT_SIGNATURE) {
        int resource_id;

        /* Each command line starts with a resource number, then the command name. */
        x1_cursor = next_line(x1_cursor);
        for (;;) {
            GameResourceCommand *entry;

            /* A script whose text ends without #end stops here. The original read on
             * behind its buffer. */
            if (*x1_cursor == 0 || x1_cursor >= scene_txt_buffer.text + SCENE_TXT_SIZE)
                break;
            if (*x1_cursor == '#') {
                if (x1_cursor[1] == 'e' && x1_cursor[2] == 'n' && x1_cursor[3] == 'd')
                    break;
                /* Any other line that starts with # is skipped. The original stayed on
                 * such a line for ever. No script on the disc has one. */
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
    }
    /* The archive is closed and its memory freed. The original closed it only after a
     * script that it could run, and an archive without one stayed open for later loads. */
    arc_release();
    recycle_active = 0;
}

static void readreq(const char *name, void *buffer) {
    x1_xglCdReadFile(name, buffer, 0, 1);
    /* The scene renderer draws a model or a texture set through its twin. */
    x1_nml_twin_register_file(name, buffer);
}

/* The place at offset of the block that is being loaded, or null while it is measured. */
static u8 *res_at(size_t offset) {
    return res_block.base != 0 ? res_block.base + offset : 0;
}

/* Notes that the block needs its bytes up to end. */
static void res_need(size_t end) {
    if (end > res_block.real_end)
        res_block.real_end = end;
}

static size_t round_16(int size) {
    return ((size_t)size + 15) & ~(size_t)15;
}

/* A read writes whole sectors, as the original did. */
static size_t round_sector(int size) {
    return ((size_t)size + RES_SECTOR - 1) & ~(size_t)(RES_SECTOR - 1);
}

/* The next entry of the scene archive, placed at offset of the block. Returns its size.
 * game_path is the file the entry stands for, or only its suffix, and may be null: the
 * scene renderer draws a model or a texture set of the archive through the twin of the
 * entry. */
static int arc_fetch(size_t offset, const char *game_path) {
    int member = arcno;
    int size = next_arc_size(res_at(offset), res_block.base != 0 ? res_block.bytes - offset : 0);

    if (size > 0) {
        res_need(offset + round_16(size));
        if (res_block.base != 0)
            x1_nml_note_member(arc_path, member, res_at(offset), (size_t)size);
        if (res_block.base != 0 && game_path != 0)
            x1_nml_twin_register_member(arc_path, member, game_path, res_at(offset));
    }
    return size;
}

/*
 * One file of a resource, placed at offset of the block: the next entry of the scene
 * archive when one is open, the file at path otherwise. Returns the size, which is 0 or
 * less when there is no such file.
 */
static int res_fetch(const char *path, size_t offset) {
    int size;

    if (resource_load_name[0] == 0 && path != 0)
        snprintf(resource_load_name, sizeof(resource_load_name), "%s", path);

    if (arcfileaddr != 0)
        return arc_fetch(offset, path);
    size = x1_xglCdGetFileSize(path);
    if (size > 0) {
        res_need(offset + round_sector(size));
        if (res_block.base != 0)
            readreq(path, res_at(offset));
    }
    return size;
}

/*
 * Reads the map file name with suffix from the map directory to offset of the block,
 * using the dummy map file when it is missing. Returns the file size.
 */
static int RES_loadFileSubMapSub(char *name, const char *suffix, size_t offset) {
    char path[0x100];
    char *dst = path;
    char *fallback_dst;
    const char *prefix_cursor;
    const char *fallback_cursor;
    int size;

    prefix_cursor = x1_MAP_getPath();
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
    /* The original asked for the read even when neither file existed. */
    if (size > 0) {
        res_need(offset + round_sector(size));
        if (res_block.base != 0)
            readreq(path, res_at(offset));
    }
    return size;
}

/* One file of a map: the next archive entry, or the map's file with this suffix. */
static int map_fetch(char *map_name, const char *suffix, size_t offset) {
    if (arcfileaddr != 0)
        return arc_fetch(offset, suffix);
    return RES_loadFileSubMapSub(map_name, suffix, offset);
}

/*
 * Loads the lex, texture, id and think files of the map scene_id into the block behind
 * its header, each aligned to 16 bytes. Returns the size of the map block as the original
 * counted it, with its header of RES_MAP_HEADER_ORIGINAL_BYTES.
 */
static int RES_loadFileSubMap(int scene_id) {
    char *map_name;
    SubMapLoadState *state = (SubMapLoadState *)res_at(0);
    size_t at = (sizeof(SubMapLoadState) + 15) & ~(size_t)15;
    int logical = RES_MAP_HEADER_ORIGINAL_BYTES;
    int file_size;
    char path[0x100];

    res_need(at);
    if (state != 0) {
        state->matrix = state->matrix_storage;
        x1_xglMatrixUnit(state->matrix);
    }
    map_name = x1_MapGetName(scene_id);

    file_size = map_fetch(map_name, x1_lexSuffix, at);
    /* The original kept the address behind the header when the map had no model file (a map
     * folder of the debug menu without the map), and the readers of the model read whatever lay
     * there. The map has no model here, as it has no texture or id file. */
    if (state != 0)
        state->lex_file = file_size > 0 ? res_at(at) : 0;
    if (file_size > 0) {
        at += round_16(file_size);
        logical += (int)round_16(file_size);
    }

    file_size = map_fetch(map_name, x1_xtxSuffix, at);
    if (state != 0)
        state->texture_file = file_size > 0 ? res_at(at) : 0;
    if (file_size > 0) {
        at += round_16(file_size);
        logical += (int)round_16(file_size);
    }

    file_size = map_fetch(map_name, x1_idSuffix, at);
    if (state != 0)
        state->id_file = file_size > 0 ? res_at(at) : 0;
    if (file_size > 0) {
        at += round_16(file_size);
        logical += (int)round_16(file_size);
    }

    if (X1_OVERLAY_CALL(1, x1_dataThinkNameGet)(path, scene_id) != 0) {
        if (arcfileaddr != 0) {
            file_size = arc_fetch(at, 0);
        } else {
            /* The size of a finished read is the file's size in whole sectors. */
            file_size = x1_xglCdGetFileSize(path);
            if (file_size > 0) {
                file_size = (int)round_sector(file_size);
                res_need(at + (size_t)file_size);
                if (res_block.base != 0)
                    file_size = x1_xglCdReadFile(path, res_at(at), 0, 1);
            } else if (file_size < 0) {
                file_size = -1;
            }
        }
    } else {
        file_size = -1;
    }
    if (state != 0)
        state->think_file = file_size > 0 ? res_at(at) : 0;
    if (file_size > 0) {
        at += round_16(file_size);
        logical += (int)round_16(file_size);
    }
    return logical;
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
 * Loads one resource of the type in the low 16 bits of callback into the block that
 * res_block describes, or measures it while that block has no memory yet. Returns the
 * number of bytes the resource took in the original's area, or 0 or less when its file
 * is missing.
 */
static int RES_loadFileSub(int callback, int resource_id, const char *resource_name) {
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
        __builtin_memcpy(single_end, x1_jntSuffix, 5);
        size = res_fetch(single_path, 0);
        break;
    }
    /* A model block is its header, its lex file, then its texture file (not for face ids), then its joint file. */
    case RES_TYPE_MODEL:
    case RES_TYPE_MODEL_NO_JOINTS: {
        char *model_end;
        size_t at = sizeof(ResourceFileSet);
        int logical = RES_FILE_SET_ORIGINAL_BYTES;
        ResourceFileSet *files = (ResourceFileSet *)res_at(0);

        res_need(at);
        x1_RES_GetMdlFileName(model_path, resource_id);
        model_end = model_path;
        while (*model_end != 0)
            model_end++;
        if (files != 0) {
            files->first_file = 0;
            files->second_file = 0;
            files->third_file = 0;
        }
        __builtin_memcpy(model_end, x1_lexSuffix, 5);
        size = res_fetch(model_path, at);
        if (size <= 0)
            break;
        if (files != 0)
            files->first_file = res_at(at);
        at += round_16(size);
        logical += (int)round_16(size);
        if ((resource_id & RES_ID_FACE_MASK) == 0) {
            __builtin_memcpy(model_end, x1_xtxSuffix, 5);
            size = res_fetch(model_path, at);
            if (size > 0) {
                if (files != 0)
                    files->second_file = res_at(at);
                at += round_16(size);
                logical += (int)round_16(size);
            }
        }
        if (type == RES_TYPE_MODEL) {
            __builtin_memcpy(model_end, x1_jntSuffix, 5);
            size = res_fetch(model_path, at);
            if (size > 0) {
                if (files != 0)
                    files->third_file = res_at(at);
                at += round_16(size);
                logical += (int)round_16(size);
            }
        }
        size = logical;
        break;
    }
    case RES_TYPE_MAP: size = RES_loadFileSubMap(resource_id); break;
    case RES_TYPE_MOTION:
        sprintf(motion_path, x1_motionFpkPathFormat, x1_RES_GetMotBaseName(resource_id));
        size = res_fetch(motion_path, 0);
        break;
    case RES_TYPE_MOTION_NAMED: {
        int append_suffix;
        char *named_end;
        const char *named_source;

        if (arcfileaddr != 0) {
            size = arc_fetch(0, 0);
            break;
        }
        if (resource_name == 0) {
            size = -1;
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
        size = res_fetch(named_path, 0);
        break;
    }
    case RES_TYPE_MOVIE:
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
        size = res_fetch(path, 0);
        break;
    case RES_TYPE_TEXTURE:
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
        size = res_fetch(path, 0);
        break;
    /* A plain file never comes from the scene archive. */
    case RES_TYPE_FILE: {
        char *texture_end;
        const char *texture_source;

        if (resource_name == 0) {
            size = -1;
            break;
        }
        texture_end = texture_path;
        texture_source = base_9;
        while ((*texture_end = *texture_source) != 0) {
            texture_end++;
            texture_source++;
        }
        texture_source = resource_name;
        while ((*texture_end = *texture_source) != 0) {
            texture_end++;
            texture_source++;
        }
        *texture_end = 0;
        size = x1_xglCdGetFileSize(texture_path);
        if (size > 0) {
            int offset = callback >> 16;

            if (offset < 0)
                offset = 0;
            res_need((size_t)offset + round_sector(size));
            if (res_block.base != 0)
                readreq(texture_path, res_at((size_t)offset));
            size += offset;
        }
        break;
    }
    default: break;
    }

    return size;
}

/*
 * Loads a resource into slot command (or into a free slot for RES_LOAD_ANY_BLOCK), with
 * loader or RES_loadFileSub. Returns the resource, or 0 on failure.
 *
 * RES_loadFileSub runs twice: once without memory to learn the size of the resource, and
 * once into the allocation of that size. The original loaded to the first free byte of
 * its area and learned the size from the load. A loader of a script command runs once
 * and leaves nothing in the slot, as its original left nothing there.
 */
static void *res_load(int command, int callback, int resource_id, const char *resource_name, ResLoader *loader) {
    unsigned char *result = 0;
    int slot;
    int loaded_size;
    int old_span;

    if (command == RES_LOAD_ANY_BLOCK) {
        /* The original compared the address of a name with the stored ids, which found
         * nothing. Only a named motion is found, by its type alone. */
        if (resource_name != 0 && (callback & 0xffff) != RES_TYPE_MOTION_NAMED)
            command = -1;
        else
            command = x1_GameResourceSearch(callback, resource_id);
        if (command < 0 && callback == RES_TYPE_MODEL_NO_JOINTS) {
            command = x1_GameResourceSearch(RES_TYPE_MODEL, resource_id);
        } else if (command < 0 && callback == RES_TYPE_MODEL) {
            command = x1_GameResourceSearch(RES_TYPE_MODEL_NO_JOINTS, resource_id);
            if (command >= 0) {
                ResourceFileSet *resource_info = (ResourceFileSet *)x1_GameResource[command].address;

                /* The joints of a model that was loaded without them go to a slot of their
                 * own. The original set the pointer before the load, to the slot's address,
                 * and left it there when the file was missing. */
                if (resource_info->third_file == 0) {
                    slot = resource_get_free();
                    if (slot != -1 && res_load(slot, RES_TYPE_JOINTS, resource_id, 0, loader) != 0 &&
                        x1_GameResource[slot].size > 0)
                        resource_info->third_file = x1_GameResource[slot].address;
                }
            }
        }
        if (command >= 0) {
            result = x1_GameResource[command].address;
        } else {
            command = resource_get_free();
            if (command != -1)
                result = res_load(command, callback, resource_id, resource_name, loader);
        }
    } else if (command >= 0 && command < GAME_RESOURCE_COUNT) {
        GameResourceEntry *entry = &x1_GameResource[command];
        unsigned char *block;

        /* A slot behind the first free one has no place in the area. The resource scripts
         * reach this when an earlier line of the script failed to load: cf0350, cf0380 and
         * cf0410 load the motion guno_301, which is not on the disc, so the slot after it
         * never gets an address and their map is not loaded. The original read the map to
         * address 0, over the console's kernel area (and command_loadmot stored the foot-step
         * number through the null result). Outside their own group these scenes are named
         * only by ST0322.entered(0) and ST0411.entered(2), and the rooms that replaced them
         * (cf0381, cf0382) carry scene archives. */
        if (entry->address == 0) {
            X1_ORIGINAL_DEFECT(B1, "RES_loadFile: a slot behind the first free one is loaded to address 0");
            zlog_write(log_channel(), ZLOG_WARN, "resource slot %d lies behind the first free slot %d: not loaded",
                       command, resource_get_free());
            return 0;
        }
        if (loader == 0)
            loader = RES_loadFileSub;
        if (loader == RES_loadFileSub) {
            int first_entry = arcno;
            const u8 *archive = arcfileaddr;
            size_t bytes;
            int measured;

            res_block.base = 0;
            res_block.bytes = 0;
            res_block.real_end = 0;
            resource_load_name[0] = 0;
            measured = loader(callback, resource_id, resource_name);
            /* A resource that fails has used up its archive entries, as in the original. */
            if (measured < 0)
                return 0;
            bytes = res_block.real_end > RES_BLOCK_MIN ? res_block.real_end : RES_BLOCK_MIN;
            block = recycle_take(command, bytes);
            if (block == 0)
                block = x1_resource_alloc(bytes, "x1 resource");
            if (block == 0)
                return 0;
            arcno = first_entry;
            arcfileaddr = archive;
            res_block.base = block;
            res_block.bytes = bytes;
            res_block.real_end = 0;
            loaded_size = loader(callback, resource_id, resource_name);
            res_block.base = 0;
            if (loaded_size != measured) {
                zlog_write(log_channel(), ZLOG_WARN, "resource slot %d: measured %d bytes, loaded %d", command,
                           measured, loaded_size);
                if (loaded_size < 0) {
                    x1_resource_free(block);
                    return 0;
                }
            }
        } else {
            resource_load_name[0] = 0;
            loaded_size = loader(callback, resource_id, resource_name);
            if (loaded_size < 0)
                return 0;
            block = recycle_take(command, RES_BLOCK_MIN);
            if (block == 0)
                block = x1_resource_alloc(RES_BLOCK_MIN, "x1 resource");
            if (block == 0)
                return 0;
        }
        result = block;
        {
            loaded_size = (loaded_size + 0x3F) & ~0x3F;
            old_span = entry->size;
            /* The original cut the size to the slot's and let the data run past it. */
            if (loaded_size > old_span) {
                x1_resource_limit_note("slot %d takes %d bytes, %d free", command, loaded_size, old_span);
                loaded_size = old_span;
            }
            /* The slot's own block goes: the marker of the first free slot, or the resource
             * that this load replaces, which the original overwrote where it was. */
            x1_resource_free(entry->address);
            entry->address = block;
            if (command < GAME_RESOURCE_COUNT - 1 && x1_GameResource[command + 1].address == 0) {
                tail_place(command + 1, old_span - loaded_size);
                entry->size = loaded_size;
            }
            resource_typeid_translate(command, &callback, &resource_id);
            entry->state = callback;
            entry->handle = resource_id;
            snprintf(resource_names[command], RESOURCE_NAME_SIZE, "%s", resource_load_name);
        }
    }
    return result;
}

void *x1_RES_loadFile(int command, int callback, int resource_id, int flags) {
    if (flags != 0)
        zlog_write(log_channel(), ZLOG_ERROR, "RES_loadFile: a loader cannot be passed as the number %d", flags);
    return res_load(command, callback, resource_id, 0, 0);
}

void *x1_RES_loadFileName(int command, int callback, const char *name, int flags) {
    if (flags != 0)
        zlog_write(log_channel(), ZLOG_ERROR, "RES_loadFileName: a loader cannot be passed as the number %d", flags);
    return res_load(command, callback, 0, name, 0);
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

/*
 * When dump is nonzero, prints a page of the resource table with the debug font. The
 * first number of a row was the slot's address. It is the slot's place in the original's
 * area here, counted from the start of the area.
 */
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
            x1_xglFontDebugPrintf(64, 64 + row * 8, x1_resourceDumpRowFormat, index, (u32)entry_offset(index),
                                  x1_GameResource[index].size, x1_GameResource[index].state,
                                  (u32)x1_GameResource[index].handle);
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

    /* The original wrote outside the table for such a slot. */
    if (slot < 0 || slot >= GAME_RESOURCE_COUNT) {
        zlog_write(log_channel(), ZLOG_ERROR, "reset of resource slot %d, which the table does not have", slot);
        return;
    }
    total = 0;
    for (index = slot; index < GAME_RESOURCE_COUNT; index++)
        total += x1_GameResource[index].size;
    /* A slot behind the first free one has no memory, and the reset leaves it so. */
    if (x1_GameResource[slot].address != 0) {
        recycle_put(slot, x1_GameResource[slot].address);
        tail_place(slot, total);
    }
    x1_GameResource[slot].size = total;
    x1_GameResource[slot].state = GAME_RESOURCE_FREE;
    x1_GameResource[slot].handle = 0;
    for (index = slot + 1; index < GAME_RESOURCE_COUNT; index++) {
        recycle_put(index, x1_GameResource[index].address);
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
    /* An archive that was read ahead is not used any more. Its memory is freed by the
     * next load, because a scene script that resets a slot is reading from it. */
    arcfilepreload = 0;
}

/*
 * Sets up the resource table for an area of size bytes. Everything the table held is
 * freed. The original also cleared the first word of the six buffers that the player's
 * block is made of, at their fixed places at the start of the area. The player's block
 * is a fresh allocation of GameResourceAlloc here, which is zero.
 */
void x1_GameResourceInit(int unused_area, int size) {
    int remaining = GAME_RESOURCE_COUNT - 1;
    int free_state = GAME_RESOURCE_FREE;
    GameResourceEntry *entry = x1_GameResource;

    (void)unused_area;
    arc_release();
    x1_resource_mem_close();
    /* The scope's memory went with it. */
    memset(recycled_block, 0, sizeof(recycled_block));
    work_block = 0;
    work_bytes = 0;
    arcno = 0;
    do {
        remaining--;
        entry->address = 0;
        entry->size = 0;
        entry->handle = 0;
        entry->state = free_state;
        entry++;
    } while (remaining >= 0);

    resource_capacity = size;
    tail_place(0, size);
    x1_GameResourceReset(0);
    x1_GameResourceReadFileCallback = default_callback;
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
                                          {x1_ResLoadactName, command_loadact, 0},
                                          {x1_loadFaceCommandName, command_loadface, 0},
                                          {x1_ResLoadmotName, command_loadmot, 0},
                                          {x1_ResLoadtexName, command_loadtex, 0},
                                          {x1_loadMovieCommandName, command_loadmovie, 0},
                                          {x1_loadEffectCommandName, command_loadeffect, 0},
                                          {x1_ResLoadeneName, command_loadene, 0},
                                          {x1_ResScriptName, command_script, 0},
                                          {x1_ResPlayerName, command_player, 0},
                                          {x1_ResDummyName, command_dummy, 0},
                                          {x1_ResLoadseName, command_loadse, 0},
                                          {x1_ResLoadsmdName, command_loadsmd, 0},
                                          {x1_ResMpeg2Name, command_mpeg2, 0},
                                          {x1_mpeg2BattleCommandName, command_mpeg2battle, 0},
                                          {x1_mpeg2NoFadeCommandName, command_mpeg2nofade, 0},
                                          {x1_ResEneseName, command_enese, 0},
                                          {x1_ResNpcseName, command_npcse, 0},
                                          {x1_eventBattleCommandName, command_event2battle, 0},
                                          {x1_ResDiskName, command_disk, 0},
                                          {x1_ResSaveName, command_save, 0},
                                          {x1_playerLockCommandName, command_player_lock, 0},
                                          {0, 0, 0}};
