#include "main/xgl_thread.h"
#include "common.h"
#include "shared.h"
#include "main/maptbl.h"
#include "main/res_get_path.h"
#include "main/xgl_studio.h"
#include "main/map_1.h"
#include "main/game_loop_state.h"
#include "main/Undulate.h"
#include "main/game.h"
#include "main/nml_model_set.h"
#include "main/xgl_light.h"
#include "main/xgl_packet.h"
#include "main/xgl_render.h"
#include "main/act_1.h"
#include "x1_frame.h"
#include "x1_item_key.h"

/*
 * The resource of a map is the header of its block, SubMapLoadState of
 * main/res_get_path.h: the placement matrix, the scenery model (.lex), its
 * texture set (.xtx), the collision file (.id) and the think file. MapReset
 * hands the collision file to UnduInit, the model to xglCullingMapSet and the
 * think file to dataThinkDataSet. The files keep the bytes they have on disc.
 */

/* Map change fade (taskMapChange): fade level 0x80 counts down by 4 per frame. */
#define MAP_FADE_START 0x80
#define MAP_FADE_STEP 4
/* The entry of the renderer's final callbacks that the fade takes. */
#define MAP_FADE_CALLBACK_SLOT 3

/* Locator data of the map entrances (UnduDataGetHeader). */
#define MAP_ENTRANCE_DATA_KIND 0x201
#define MAP_ENTRANCE_ID_BASE 0x8000

typedef struct {
    u8 unmodeled_00[0x10];
    u8 state;
    u8 unmodeled_11[3];
} MapTaskState;

extern MapTaskState x1_tsk;

static void taskMapChange(XglPacket *packet);
/* OV01's dataThinkDataSet: copies a map's think data into its think buffer. */
extern int x1_dataThinkDataSet(int think_no, const void *data);
extern void x1_xglCullingMapSet(const void *culling_map);
extern GameResourceEntry x1_GameResource[];
extern void *x1_RES_loadFile(int command, int callback, int resource_id, int flags);
extern StudioLight *x1_xglStudioGetLight2(void);
/* The entry functions of the model library (main/nml_model_set.c). */
extern void x1_nmlModelEntry(NmlModel *model);
extern void x1_nmlModelSetMapEntry(void);
extern void x1_nmlModelSetMulColor(const Vector4 *color);
extern void x1_nmlModelSendBackBufferSignal(void);

const char x1_mapDefaultPath[16] = "data\\map\\";

const char x1_mapTestPath[16] = "data\\map\\test\\";

const char x1_mapCheckPath[16] = "data\\map\\check\\";

const char x1_MapFileNameMcVok12b[16] = "MC_VOK12B";

const char x1_MapFileNameMcVok14b[16] = "MC_VOK14B";

const char x1_MapFileNameMcVok13b[16] = "MC_VOK13B";

const char x1_MapFileNameMcVok10b[16] = "MC_VOK10B";

const char x1_MapFileNameMcVok09b[16] = "MC_VOK09B";

const char x1_MapFileNameMcVok08b[16] = "MC_VOK08B";

const char x1_MapFileNameMcVok07b[16] = "MC_VOK07B";

const char x1_MapFileNameMcVok06b[16] = "MC_VOK06B";

const char x1_MapFileNameMcVok05b[16] = "MC_VOK05B";

const char x1_MapFileNameMcVok04b[16] = "MC_VOK04B";

const char x1_MapFileNameMcVok03b[16] = "MC_VOK03B";

const char x1_MapFileNameMcEls01[16] = "MC_ELS01";

const char x1_MapFileNameMcVok26[16] = "MC_VOK26";

const char x1_MapFileNameMcVok25[16] = "MC_VOK25";

const char x1_MapFileNameMcVok24[16] = "MC_VOK24";

const char x1_MapFileNameMcVok23[16] = "MC_VOK23";

const char x1_MapFileNameMcVok22[16] = "MC_VOK22";

const char x1_MapFileNameMcVok21[16] = "MC_VOK21";

const char x1_MapFileNameMcVok20[16] = "MC_VOK20";

const char x1_MapFileNameMcVok19[16] = "MC_VOK19";

const char x1_MapFileNameMcVok18[16] = "MC_VOK18";

const char x1_MapFileNameMcVok16[16] = "MC_VOK16";

const char x1_MapFileNameMcVok15[16] = "MC_VOK15";

const char x1_MapFileNameMcVok14[16] = "MC_VOK14";

const char x1_MapFileNameMcVok13[16] = "MC_VOK13";

const char x1_MapFileNameMcVok12[16] = "MC_VOK12";

const char x1_MapFileNameMcVok11[16] = "MC_VOK11";

const char x1_MapFileNameMcVok10[16] = "MC_VOK10";

const char x1_MapFileNameMcVok09[16] = "MC_VOK09";

const char x1_MapFileNameMcVok08[16] = "MC_VOK08";

const char x1_MapFileNameMcVok07[16] = "MC_VOK07";

const char x1_MapFileNameMcVok06[16] = "MC_VOK06";

const char x1_MapFileNameMcVok05[16] = "MC_VOK05";

const char x1_MapFileNameMcVok04[16] = "MC_VOK04";

const char x1_MapFileNameMcVok03[16] = "MC_VOK03";

const char x1_MapFileNameMcVok02[16] = "MC_VOK02";

const char x1_MapFileNameMcVok01[16] = "MC_VOK01";

const char x1_MapFileNameMcBtl01[16] = "MC_BTL01";

const char x1_MapFileNameMcTst13[16] = "MC_TST13";

const char x1_MapFileNameMcTst12[16] = "MC_TST12";

const char x1_MapFileNameMcTst11[16] = "MC_TST11";

const char x1_MapFileNameMcTst10[16] = "MC_TST10";

const char x1_MapFileNameMcTst09[16] = "MC_TST09";

const char x1_MapFileNameMcTst08[16] = "MC_TST08";

const char x1_MapFileNameMcTst07[16] = "MC_TST07";

const char x1_MapFileNameMcTst06[16] = "MC_TST06";

const char x1_MapFileNameMcTst05[16] = "MC_TST05";

const char x1_MapFileNameMcTst04[16] = "MC_TST04";

const char x1_MapFileNameMcTst03[16] = "MC_TST03";

const char x1_MapFileNameMcTst02[16] = "MC_TST02";

const char x1_MapFileNameMcTst01[16] = "MC_TST01";

const char x1_MapFileNameAraikabe[16] = "araikabe";

const char x1_MapFileNameMcEls06h[16] = "MC_ELS06H";

const char x1_MapFileNameMcEls01h[16] = "MC_ELS01H";

const char x1_MapFileNameMcEls13b[16] = "MC_ELS13B";

const char x1_MapFileNameMcEls12b[16] = "MC_ELS12B";

const char x1_MapFileNameMcEls08b[16] = "MC_ELS08B";

const char x1_MapFileNameMcEls07b[16] = "MC_ELS07B";

const char x1_MapFileNameMcEls06b[16] = "MC_ELS06B";

const char x1_MapFileNameMcEls05b[16] = "MC_ELS05B";

const char x1_MapFileNameMcEls04b[16] = "MC_ELS04B";

const char x1_MapFileNameMcEls02b[16] = "MC_ELS02B";

const char x1_MapFileNameMcEls16[16] = "MC_ELS16";

const char x1_MapFileNameMcEls15[16] = "MC_ELS15";

const char x1_MapFileNameMcEls13[16] = "MC_ELS13";

const char x1_MapFileNameMcEls12[16] = "MC_ELS12";

const char x1_MapFileNameMcEls11[16] = "MC_ELS11";

const char x1_MapFileNameMcEls10[16] = "MC_ELS10";

const char x1_MapFileNameMcEls09[16] = "MC_ELS09";

const char x1_MapFileNameMcEls08[16] = "MC_ELS08";

const char x1_MapFileNameMcEls07[16] = "MC_ELS07";

const char x1_MapFileNameMcEls06[16] = "MC_ELS06";

const char x1_MapFileNameMcEls05[16] = "MC_ELS05";

const char x1_MapFileNameMcEls04[16] = "MC_ELS04";

const char x1_MapFileNameMcEls03[16] = "MC_ELS03";

const char x1_MapFileNameMcEls02[16] = "MC_ELS02";

const char x1_MapFileNameMcSyu01[16] = "MC_SYU01";

const char x1_MapFileNameMcUmn02[16] = "MC_UMN02";

const char x1_MapFileNameMcUmn01[16] = "MC_UMN01";

const char x1_MapFileNameMcUzu08[16] = "MC_UZU08";

const char x1_MapFileNameMcUzu07[16] = "MC_UZU07";

const char x1_MapFileNameMcUzu06[16] = "MC_UZU06";

const char x1_MapFileNameMcUzu05[16] = "MC_UZU05";

const char x1_MapFileNameMcUzu04[16] = "MC_UZU04";

const char x1_MapFileNameMcUzu03[16] = "MC_UZU03";

const char x1_MapFileNameMcUzu02[16] = "MC_UZU02";

const char x1_MapFileNameMcUzu01[16] = "MC_UZU01";

const char x1_MapFileNameMcMil02[16] = "MC_MIL02";

const char x1_MapFileNameMcMil01[16] = "MC_MIL01";

const char x1_MapFileNameMcEve49[16] = "MC_EVE49";

const char x1_MapFileNameMcEve48[16] = "MC_EVE48";

const char x1_MapFileNameMcEve47[16] = "MC_EVE47";

const char x1_MapFileNameMcEve46[16] = "MC_EVE46";

const char x1_MapFileNameMcEve45[16] = "MC_EVE45";

const char x1_MapFileNameMcEve44[16] = "MC_EVE44";

const char x1_MapFileNameMcEve43[16] = "MC_EVE43";

const char x1_MapFileNameMcEve42[16] = "MC_EVE42";

const char x1_MapFileNameMcEve41[16] = "MC_EVE41";

const char x1_MapFileNameMcEve40[16] = "MC_EVE40";

const char x1_MapFileNameMcEve39[16] = "MC_EVE39";

const char x1_MapFileNameMcEve38[16] = "MC_EVE38";

const char x1_MapFileNameMcEve37[16] = "MC_EVE37";

const char x1_MapFileNameMcEve36[16] = "MC_EVE36";

const char x1_MapFileNameMcEve35[16] = "MC_EVE35";

const char x1_MapFileNameMcEve33[16] = "MC_EVE33";

const char x1_MapFileNameMcEve32[16] = "MC_EVE32";

const char x1_MapFileNameMcEve31[16] = "MC_EVE31";

const char x1_MapFileNameMcEve30[16] = "MC_EVE30";

const char x1_MapFileNameMcEve29[16] = "MC_EVE29";

const char x1_MapFileNameMcEve28[16] = "MC_EVE28";

const char x1_MapFileNameMcEve27[16] = "MC_EVE27";

const char x1_MapFileNameMcEve26[16] = "MC_EVE26";

const char x1_MapFileNameMcEve25[16] = "MC_EVE25";

const char x1_MapFileNameMcEve24[16] = "MC_EVE24";

const char x1_MapFileNameMcEve23[16] = "MC_EVE23";

const char x1_MapFileNameMcEve22[16] = "MC_EVE22";

const char x1_MapFileNameMcEve21[16] = "MC_EVE21";

const char x1_MapFileNameMcEve20[16] = "MC_EVE20";

const char x1_MapFileNameMcEve19[16] = "MC_EVE19";

const char x1_MapFileNameMcEve18[16] = "MC_EVE18";

const char x1_MapFileNameMcEve17[16] = "MC_EVE17";

const char x1_MapFileNameMcEve16[16] = "MC_EVE16";

const char x1_MapFileNameMcEve15[16] = "MC_EVE15";

const char x1_MapFileNameMcEve14[16] = "MC_EVE14";

const char x1_MapFileNameMcEve13[16] = "MC_EVE13";

const char x1_MapFileNameMcEve12[16] = "MC_EVE12";

const char x1_MapFileNameMcEve11[16] = "MC_EVE11";

const char x1_MapMcEve10Name[16] = "MC_EVE10";

const char x1_MapMcEve09Name[16] = "MC_EVE09";

const char x1_MapMcEve08Name[16] = "MC_EVE08";

const char x1_MapMcEve07Name[16] = "MC_EVE07";

const char x1_MapMcEve06Name[16] = "MC_EVE06";

const char x1_MapMcEve05Name[16] = "MC_EVE05";

const char x1_MapMcEve04Name[16] = "MC_EVE04";

const char x1_MapMcEve03Name[16] = "MC_EVE03";

const char x1_MapMcEve02Name[16] = "MC_EVE02";

const char x1_MapMcEve01Name[16] = "MC_EVE01";

const char x1_MapMcDyu04bName[16] = "MC_DYU04B";

const char x1_MapMcDyu18Name[16] = "MC_DYU18";

const char x1_MapMcDyu17Name[16] = "MC_DYU17";

const char x1_MapMcDyu16Name[16] = "MC_DYU16";

const char x1_MapMcDyu15Name[16] = "MC_DYU15";

const char x1_MapMcDyu14Name[16] = "MC_DYU14";

const char x1_MapMcDyu13Name[16] = "MC_DYU13";

const char x1_MapMcDyu12Name[16] = "MC_DYU12";

const char x1_MapMcDyu10Name[16] = "MC_DYU10";

const char x1_MapMcDyu08Name[16] = "MC_DYU08";

const char x1_MapMcDyu07Name[16] = "MC_DYU07";

const char x1_MapMcDyu06Name[16] = "MC_DYU06";

const char x1_MapMcDyu05Name[16] = "MC_DYU05";

const char x1_MapMcDyu04Name[16] = "MC_DYU04";

const char x1_MapMcDyu03Name[16] = "MC_DYU03";

const char x1_MapMcDyu02Name[16] = "MC_DYU02";

const char x1_MapMcDyu01Name[16] = "MC_DYU01";

const char x1_MapMcUta19Name[16] = "MC_UTA19";

const char x1_MapMcUta18Name[16] = "MC_UTA18";

const char x1_MapMcUta17Name[16] = "MC_UTA17";

const char x1_MapMcUta16Name[16] = "MC_UTA16";

const char x1_MapMcUta15Name[16] = "MC_UTA15";

const char x1_MapMcUta14Name[16] = "MC_UTA14";

const char x1_MapMcUta13Name[16] = "MC_UTA13";

const char x1_MapMcUta12Name[16] = "MC_UTA12";

const char x1_MapMcUta11Name[16] = "MC_UTA11";

const char x1_MapMcUta10Name[16] = "MC_UTA10";

const char x1_MapMcUta09Name[16] = "MC_UTA09";

const char x1_MapMcUta08Name[16] = "MC_UTA08";

const char x1_MapMcUta07Name[16] = "MC_UTA07";

const char x1_MapMcUta06Name[16] = "MC_UTA06";

const char x1_MapMcUta05Name[16] = "MC_UTA05";

const char x1_MapMcUta04Name[16] = "MC_UTA04";

const char x1_MapMcUta03Name[16] = "MC_UTA03";

const char x1_MapMcUta02Name[16] = "MC_UTA02";

const char x1_MapMcUta01Name[16] = "MC_UTA01";

const char x1_MapMcSyo01Name[16] = "MC_SYO01";

const char x1_MapMcPro09Name[16] = "MC_PRO09";

const char x1_MapMcPro08Name[16] = "MC_PRO08";

const char x1_MapMcPro07Name[16] = "MC_PRO07";

const char x1_MapMcPro06Name[16] = "MC_PRO06";

const char x1_MapMcPro05Name[16] = "MC_PRO05";

const char x1_MapMcPro04Name[16] = "MC_PRO04";

const char x1_MapMcPro03Name[16] = "MC_PRO03";

const char x1_MapMcPro02Name[16] = "MC_PRO02";

const char x1_MapMcPro01Name[16] = "MC_PRO01";

const char x1_MapMcKas41Name[16] = "MC_KAS41";

const char x1_MapMcKas40Name[16] = "MC_KAS40";

const char x1_MapMcKas39Name[16] = "MC_KAS39";

const char x1_MapMcKas38Name[16] = "MC_KAS38";

const char x1_MapMcKas37Name[16] = "MC_KAS37";

const char x1_MapMcKas36Name[16] = "MC_KAS36";

const char x1_MapMcKas35Name[16] = "MC_KAS35";

const char x1_MapMcKas34Name[16] = "MC_KAS34";

const char x1_MapMcKas33Name[16] = "MC_KAS33";

const char x1_MapMcKas32Name[16] = "MC_KAS32";

const char x1_MapMcKas31Name[16] = "MC_KAS31";

const char x1_MapMcKas30Name[16] = "MC_KAS30";

const char x1_MapMcKas29Name[16] = "MC_KAS29";

const char x1_MapMcKas28Name[16] = "MC_KAS28";

const char x1_MapMcKas27Name[16] = "MC_KAS27";

const char x1_MapMcKas26Name[16] = "MC_KAS26";

const char x1_MapMcKas25Name[16] = "MC_KAS25";

const char x1_MapMcKas24Name[16] = "MC_KAS24";

const char x1_MapMcKas23Name[16] = "MC_KAS23";

const char x1_MapMcKas22Name[16] = "MC_KAS22";

const char x1_MapMcKas21Name[16] = "MC_KAS21";

const char x1_MapMcKas20Name[16] = "MC_KAS20";

const char x1_MapMcKas19Name[16] = "MC_KAS19";

const char x1_MapMcKas18Name[16] = "MC_KAS18";

const char x1_MapMcKas17Name[16] = "MC_KAS17";

const char x1_MapMcKas16Name[16] = "MC_KAS16";

const char x1_MapMcKas15Name[16] = "MC_KAS15";

const char x1_MapMcKas14Name[16] = "MC_KAS14";

const char x1_MapMcKas13Name[16] = "MC_KAS13";

const char x1_MapMcKas12Name[16] = "MC_KAS12";

const char x1_MapMcKas11Name[16] = "MC_KAS11";

const char x1_MapMcKas10Name[16] = "MC_KAS10";

const char x1_MapMcKas09Name[16] = "MC_KAS09";

const char x1_MapMcKas08Name[16] = "MC_KAS08";

const char x1_MapMcKas07Name[16] = "MC_KAS07";

const char x1_MapMcKas06Name[16] = "MC_KAS06";

const char x1_MapMcKas05Name[16] = "MC_KAS05";

const char x1_MapMcKas04Name[16] = "MC_KAS04";

const char x1_MapMcKas03Name[16] = "MC_KAS03";

const char x1_MapMcKas02Name[16] = "MC_KAS02";

const char x1_MapMcKas01Name[16] = "MC_KAS01";

const char x1_MapMcKuk16Name[16] = "MC_KUK16";

const char x1_MapMcKuk10bName[16] = "MC_KUK10B";

const char x1_MapMcKuk09bName[16] = "MC_KUK09B";

const char x1_MapMcKuk08bName[16] = "MC_KUK08B";

const char x1_MapMcKuk07bName[16] = "MC_KUK07B";

const char x1_MapMcKuk06bName[16] = "MC_KUK06B";

const char x1_MapMcKuk05bName[16] = "MC_KUK05B";

const char x1_MapMcKuk04bName[16] = "MC_KUK04B";

const char x1_MapMcKuk03bName[16] = "MC_KUK03B";

const char x1_MapMcKuk15Name[16] = "MC_KUK15";

const char x1_MapMcKuk14Name[16] = "MC_KUK14";

const char x1_MapMcKuk13Name[16] = "MC_KUK13";

const char x1_MapMcKuk12Name[16] = "MC_KUK12";

const char x1_MapMcKuk11Name[16] = "MC_KUK11";

const char x1_MapMcKuk10Name[16] = "MC_KUK10";

const char x1_MapMcKuk09Name[16] = "MC_KUK09";

const char x1_MapMcKuk08Name[16] = "MC_KUK08";

const char x1_MapMcKuk07Name[16] = "MC_KUK07";

const char x1_MapMcKuk06Name[16] = "MC_KUK06";

const char x1_MapMcKuk05Name[16] = "MC_KUK05";

const char x1_MapMcKuk04Name[16] = "MC_KUK04";

const char x1_MapMcKuk03Name[16] = "MC_KUK03";

const char x1_MapMcKuk02Name[16] = "MC_KUK02";

const char x1_MapMcKuk01Name[16] = "MC_KUK01";

const char x1_MapMcGnk25Name[16] = "MC_GNK25";

const char x1_MapMcGnk24Name[16] = "MC_GNK24";

const char x1_MapMcGnk23Name[16] = "MC_GNK23";

const char x1_MapMcGnk22Name[16] = "MC_GNK22";

const char x1_MapMcGnk21Name[16] = "MC_GNK21";

const char x1_MapMcGnk20Name[16] = "MC_GNK20";

const char x1_MapMcGnk19Name[16] = "MC_GNK19";

const char x1_MapMcGnk18Name[16] = "MC_GNK18";

const char x1_MapMcGnk17Name[16] = "MC_GNK17";

const char x1_MapModelGnk16Name[16] = "MC_GNK16";

const char x1_MapModelGnk15Name[16] = "MC_GNK15";

const char x1_MapModelGnk14Name[16] = "MC_GNK14";

const char x1_MapModelGnk13Name[16] = "MC_GNK13";

const char x1_MapModelGnk12Name[16] = "MC_GNK12";

const char x1_MapModelGnk11Name[16] = "MC_GNK11";

const char x1_MapModelGnk10Name[16] = "MC_GNK10";

const char x1_MapModelGnk09Name[16] = "MC_GNK09";

const char x1_MapModelGnk08Name[16] = "MC_GNK08";

const char x1_MapModelGnk07Name[16] = "MC_GNK07";

const char x1_MapModelGnk06Name[16] = "MC_GNK06";

const char x1_MapModelGnk05Name[16] = "MC_GNK05";

const char x1_MapModelGnk04Name[16] = "MC_GNK04";

const char x1_MapModelGnk03Name[16] = "MC_GNK03";

const char x1_MapModelGnk02Name[16] = "MC_GNK02";

const char x1_MapModelGnk01Name[16] = "MC_GNK01";

const char x1_MapModelUtk03BName[16] = "MC_UTK03B";

const char x1_MapModelUtk11Name[16] = "MC_UTK11";

const char x1_MapModelUtk10Name[16] = "MC_UTK10";

const char x1_MapModelUtk09Name[16] = "MC_UTK09";

const char x1_MapModelUtk08Name[16] = "MC_UTK08";

const char x1_MapModelUtk07Name[16] = "MC_UTK07";

const char x1_MapModelUtk06Name[16] = "MC_UTK06";

const char x1_MapModelUtk05Name[16] = "MC_UTK05";

const char x1_MapModelUtk04Name[16] = "MC_UTK04";

const char x1_MapModelUtk03Name[16] = "MC_UTK03";

const char x1_MapModelUtk02Name[16] = "MC_UTK02";

const char x1_MapModelUtk01Name[16] = "MC_UTK01";

const char x1_MapModelKou07Name[16] = "MC_KOU07";

const char x1_MapModelKou05Name[16] = "MC_KOU05";

const char x1_MapModelKou04Name[16] = "MC_KOU04";

const char x1_MapModelKou02Name[16] = "MC_KOU02";

const char x1_MapModelKou01Name[16] = "MC_KOU01";

const char x1_MapModelGnu14Name[16] = "MC_GNU14";

const char x1_MapModelGnu13Name[16] = "MC_GNU13";

const char x1_MapModelGnu12Name[16] = "MC_GNU12";

const char x1_MapModelGnu11Name[16] = "MC_GNU11";

const char x1_MapModelGnu10Name[16] = "MC_GNU10";

const char x1_MapModelGnu09Name[16] = "MC_GNU09";

const char x1_MapModelGnu08Name[16] = "MC_GNU08";

const char x1_MapModelGnu07Name[16] = "MC_GNU07";

const char x1_MapModelGnu06Name[16] = "MC_GNU06";

const char x1_MapModelGnu05Name[16] = "MC_GNU05";

const char x1_MapModelGnu04Name[16] = "MC_GNU04";

const char x1_MapModelGnu03Name[16] = "MC_GNU03";

const char x1_MapModelGnu02Name[16] = "MC_GNU02";

const char x1_MapModelGnu01Name[16] = "MC_GNU01";

const char x1_MapModelUdo22Name[16] = "MC_UDO22";

const char x1_MapModelUdo21Name[16] = "MC_UDO21";

const char x1_MapModelUdo15Name[16] = "MC_UDO15";

const char x1_MapModelUdo14Name[16] = "MC_UDO14";

const char x1_MapModelUdo13Name[16] = "MC_UDO13";

const char x1_MapModelUdo12Name[16] = "MC_UDO12";

const char x1_MapModelUdo11Name[16] = "MC_UDO11";

const char x1_MapModelUdo10Name[16] = "MC_UDO10";

const char x1_MapModelUdo09Name[16] = "MC_UDO09";

const char x1_MapModelUdo08Name[16] = "MC_UDO08";

const char x1_MapModelUdo07Name[16] = "MC_UDO07";

const char x1_MapModelUdo06Name[16] = "MC_UDO06";

const char x1_MapModelUdo05Name[16] = "MC_UDO05";

const char x1_MapModelUdo04Name[16] = "MC_UDO04";

const char x1_MapModelUdo03Name[16] = "MC_UDO03";

const char x1_MapModelUdo02Name[16] = "MC_UDO02";

const char x1_MapModelUdo01Name[24] = "MC_UDO01";

/* Returns the map file directory: the test, check or default path, chosen by UseTestPath. */
const char *x1_MAP_getPath(void) {
    int test_path = x1_UseTestPath;

    if (test_path != MAP_PATH_TEST) {
        if (test_path < MAP_PATH_CHECK) {
            return x1_mapDefaultPath;
        }
        if (test_path != MAP_PATH_CHECK) {
            return x1_mapDefaultPath;
        }
        return x1_mapCheckPath;
    }
    return x1_mapTestPath;
}

/*
 * Fade task: draws the picture kept at the map change over the new picture, steps tsk.state down, and clears the
 * callback when the fade ends.
 *
 * The original added one sprite to the packet: the flip buffer as a 512 by 448 texture over the whole screen, color
 * and alpha 128, blended as (Cs - Cd) * FIX + Cd with tsk.state as FIX, clamped, with an alpha test that never
 * passes and writes red, green and blue only, and a depth test that its nearest depth passes. Here that is a draw of
 * the capture slot that stands for the flip buffer, with the same blend, writing color only.
 */
/* The map change fade's count has run out and its last level is still being shown. */
static int sMapFadeEnded;

static void taskMapChangePass(XglPacket *packet) {
    static int drawn_state; /* the level that the last logic frame drew */
    float level;

    (void)packet;
    /* The count steps once per logic frame. A frame drawn before the end of its logic frame
     * shows the kept picture that much stronger, and a frame that starts no logic frame shows
     * what the logic frame's end shows. */
    if (x1_StepDrawTick) {
        if (sMapFadeEnded) {
            sMapFadeEnded = 0;
            x1_sRender.final_packet_callback[MAP_FADE_CALLBACK_SLOT] = 0;
            return;
        }
        drawn_state = x1_tsk.state;
    }
    level = (float)drawn_state;
    if (x1_StepPhase > 0.0f && x1_StepPhase < 1.0f) {
        level += (float)MAP_FADE_STEP * (1.0f - x1_StepPhase);
        if (level > (float)MAP_FADE_START) {
            level = (float)MAP_FADE_START;
        }
    }
    if (x1_frame_session() != 0) {
        ZrState state;

        zr_state_default(&state);
        state.blend = ZR_BLEND_FIXED;
        state.fixed_alpha = (int)level;
        state.depth_test = ZR_DEPTH_ALWAYS;
        state.depth_write = 0;
        state.color_mask = ZR_WRITE_RGB;
        state.texture_function = ZR_TFX_MODULATE;
        state.texture_alpha = 1;
        state.clamp_u = 1;
        state.clamp_v = 1;
        zr_fx_draw_capture(x1_frame_current(), X1_FRAME_CAPTURE_FLIP, &state, 0, 0x80808080u);
    }
    x1_nmlModelSendBackBufferSignal();
    if (!x1_StepDrawTick) {
        return;
    }
    x1_tsk.state -= MAP_FADE_STEP;
    if (x1_tsk.state == 0) {
        /* With frames between logic frames the last level is still shown on the frames up to
         * the next logic frame, which then ends the fade. */
        if (x1_StepFrameDt < 1.0f) {
            sMapFadeEnded = 1;
        } else {
            x1_sRender.final_packet_callback[MAP_FADE_CALLBACK_SLOT] = 0;
        }
    }
}

/* The pass covers the screen and has no shape of its own: it is drawn over the whole width of a
 * picture wider than the original's. */
static void taskMapChange(XglPacket *packet) {
    x1_frame_anchor_apply(ZR_ANCHOR_FILL);
    taskMapChangePass(packet);
    x1_frame_anchor_apply(x1_frame_anchor());
}

/* Starts the map change fade, unless the fade countdown is still running. */
void x1_MapChangeFadeSet(void) {
    if (x1_GameLoopState.frame_countdown <= 0) {
        x1_xglRenderDrawFlipPk(0);
        x1_tsk.state = MAP_FADE_START;
        sMapFadeEnded = 0;
        x1_sRender.final_packet_callback[MAP_FADE_CALLBACK_SLOT] = taskMapChange;
        x1_nmlModelSetFadeInCancel(5);
        x1_nmlModelSetFadeOutCancel(5);
    }
}

/* The resource of the current map, or null when no map is loaded. */
SubMapLoadState *x1_MapGetResource(void) {
    return x1_GameLoopState.map;
}

/*
 * Resets the current map: initializes its Undu state and think data, sets its culling map, and makes the render colour
 * white.
 *
 * The original read the resource without a check. A map change whose load found no map (an id without a name)
 * therefore read low memory. Here such a map installs no collision data and no culling data and leaves the think
 * buffer as it is.
 */
void x1_MapReset(void) {
    SubMapLoadState *resource = x1_GameLoopState.map;

    /* The map and its units are new: their models get keys of their own, and the cameras show
     * another place. */
    x1_key_born(X1_KEY_MAP, 0);
    x1_frame_camera_cut();
    x1_UnduInit(resource != 0 ? resource->id_file : 0);
    x1_GameLoopState.camera_flags |= 0x80;
    x1_GameLoopState.flags |= 0x30;
    if (resource != 0) {
        X1_OVERLAY_CALL(1, x1_dataThinkDataSet)(x1_GameLoopState.map_number, resource->think_file);
    }
    x1_nmlModelSetMapLastInit();
    if (resource != 0) {
        x1_xglCullingMapSet(resource->lex_file);
    }
    x1_GameLoopState.render_level = 0;
    x1_GameLoopState.bg_clip = 0;
    x1_GameLoopState.map_color.w = 1.0f;
    x1_GameLoopState.map_color.z = 1.0f;
    x1_GameLoopState.map_color.y = 1.0f;
    x1_GameLoopState.map_color.x = 1.0f;
}

/*
 * Switches to the loaded map resource map_id and places the player at the
 * locator of entrance_id. Ids below 1000 start the change fade first.
 */
void x1_MapChangeResource(int map_id, int entrance_id) {
    if (x1_GameResource[map_id].state == RES_TYPE_MAP) {
        x1_GameLoopState.map_number = x1_GameResource[map_id].handle;
        x1_GameLoopState.map = (SubMapLoadState *)x1_GameResource[map_id].address;
        if (map_id < 1000) {
            x1_MapChangeFadeSet();
        }
        x1_MapReset();
        x1_GameLoopState.entrance = (short)entrance_id;
        {
            LayoutHeader *header = x1_UnduDataGetHeader(MAP_ENTRANCE_DATA_KIND, entrance_id + MAP_ENTRANCE_ID_BASE);

            if (header != 0) {
                Actor *player = x1_GameLoopState.controlled_actor;
                float last_component;

                player->position.x = header->locator.x;
                player->position.y = header->locator.y;
                player->position.z = header->locator.z;
                last_component = header->locator.w;
                player->rotation.y = last_component;
                player->target_angle = last_component;
            }
        }
    }
}

/* Starts the change fade, then loads map_id. */
void x1_MapChange(int map_id) {
    x1_MapChangeFadeSet();
    x1_MapChange2(map_id);
}

/* Loads map_id through the resource table and resets the map. Ids at or above MAP_ID_LIMIT are ignored. */
void x1_MapChange2(int map_id) {
    if ((unsigned int)map_id < MAP_ID_LIMIT) {
        x1_GameLoopState.map = x1_RES_loadFile(RES_LOAD_ANY_BLOCK, RES_TYPE_MAP, map_id, 0);
        x1_GameLoopState.map_number = map_id;
        x1_MapReset();
    }
}

/* Returns the name of map_no, or of the current map when map_no is negative. Returns null when the table has no entry.
 */
char *x1_MapGetName(int map_no) {
    int table_index;
    int entry_count;
    char *map_name;

    if (map_no < 0) {
        map_no = x1_GameLoopState.map_number;
    }
    map_name = 0;
    if (map_no < 0x71F) {
        table_index = map_no / MAP_GROUP_SIZE;
        entry_count = x1_maptbl[table_index].count;
        if ((map_no % MAP_GROUP_SIZE) < entry_count) {
            map_name = x1_maptbl[table_index].names[map_no % MAP_GROUP_SIZE];
        }
    }
    return map_name;
}

/* Draws the current map: in draw mode 2 clears one render flag, then sets light, colour and texture and submits its
 * culling model. */
void x1_MapDraw(void) {
    SubMapLoadState *resource = x1_GameLoopState.map;

    /* The flags count the pictures of logic frames since the map was reset, and the logic reads
     * them: they step when the frame being drawn holds the start of a logic frame. */
    if (x1_StepDrawTick && x1_GameLoopState.kind == 2 && (x1_GameLoopState.flags & 0x20) != 0) {
        if ((x1_GameLoopState.flags & 0x10) != 0) {
            x1_GameLoopState.flags &= ~0x10;
        } else {
            x1_GameLoopState.flags &= ~0x20;
        }
    }

    if (resource != 0 && resource->lex_file != 0) {
        StudioLight *light = x1_xglStudioGetLight2();

        x1_xglLightCalcMatrix(light);
        x1_nmlModelSetLight(&light->color_modifier_matrix, &light->normal_matrix);
        if (resource->texture_file != 0) {
            x1_nmlModelSetTexture(resource->texture_file);
        }
        x1_nmlModelSetMapEntry();
        x1_nmlModelSetMulColor(&x1_GameLoopState.map_color);
        x1_nmlModelSetRenderLevel(x1_GameLoopState.render_level);
        x1_nmlModelSetPlace((Matrix4 *)resource->matrix);
        if (x1_GameLoopState.bg_clip != 0) {
            x1_nmlModelSetClip(1);
        } else {
            x1_nmlModelSetClip(2);
        }
        X1_KEY_OWNER(X1_KEY_MAP, 0);
        x1_nmlModelEntry(resource->lex_file);
        X1_KEY_OWNER_END();
    }
}

int x1_MapGetNo(void) {
    return x1_GameLoopState.map_number;
}

void x1_MapInit(void) {
    x1_UseTestPath = 0;
}

/* The state of the map change fade: its level, 0 when no fade runs. */
MapTaskState x1_tsk = {{0}, 0, {0, 0, 0}};
