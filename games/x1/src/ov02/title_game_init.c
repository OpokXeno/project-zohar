/*
 * OV02 original TU 3: 0x00a017a0..0x00a017f0 (1 functions)
 */
#include "common.h"
#include "shared.h"
#include "main/party.h"
#include "main/xgl_flags.h"
#include "ov02/ov02.h"
#include "ov02/title_game_init.h"

/* Clears GameLoopState, then initializes the xgl flags and party data and loads the font and window textures. */
void x1_TitleGameInit(void) {
    memset(&x1_GameLoopState, 0, sizeof(x1_GameLoopState));
    x1_xglFlagsInitial();
    x1_PartyDataInit();
    x1_xglFontLoad(1, 0);
    x1_WindowTexLoad(0, 0);
}
