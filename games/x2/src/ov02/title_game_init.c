#include "common.h"
#include "shared.h"
#include "main/menu_scene.h"
#include "main/ysegf.h"
#include "main/msg_balance.h"
#include "main/xgl_flags.h"
#include "gs.h"
#include "main/game_data.h"
#include "ov02/title_game_init.h"


void x2_TitleGameInit(void) {
    memset(&x2_gameWork, 0, sizeof(x2_gameWork));
    x2_xglFlagsInitial();
    x2_menuSceneReset();
    x2_yg2PathResetAll();
    x2_msgBalanceReset();
}
