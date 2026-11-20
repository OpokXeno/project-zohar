#ifndef INCLUDE_OV01_MENU_TEX_STATE_H
#define INCLUDE_OV01_MENU_TEX_STATE_H

#include "ov01/gr_gp_init.h"

/* Functions of src/ov01/menu_tex_state.c that other files call. */

/* Texture flush for the menu (waits on dataStatBufGet, then one GS_TEXFLUSH write). */
void x2_menuTexFlush(void);
/* The cell index (0 to 12) of a unit key in the menu cell texture tables. */
int x2_menuTexCellIndex(int key);
/* Emits one 16-byte texture state record into the packet. */
void x2_grPacketTexState(GrPacket *packet, void *record);
void x2_menuTexStateByKey(GrPacket *packet, int key);
/* The same record chosen by key from the alternate table. */
void x2_menuTexStateAltByKey(GrPacket *packet, int key);
void x2_menuSmallCellTexState(GrPacket *packet);
void x2_menuNumTexState(GrPacket *packet);
void x2_menuIconTexState(GrPacket *packet);
void x2_dataObjSpriteTexState(GrPacket *packet);
void x2_menuUnitSlotTexState(GrPacket *packet);
void x2_menuHighlightTexState(GrPacket *packet);
void x2_menuRowCursorTexState(GrPacket *packet);
void x2_menuNumStyle1TexState(GrPacket *packet);
void x2_menuPanelTexState(GrPacket *packet);
void x2_menuStatusIconsTexState(GrPacket *packet);
void x2_menuGaugeTexState(GrPacket *packet);
/* Texture state of a function of the number at 0xAB6A88 (called from src/ov01/menu.c and act_step_icon.c). */
void x2_menuStepIconTexState(GrPacket *packet);

#endif /* INCLUDE_OV01_MENU_TEX_STATE_H */
