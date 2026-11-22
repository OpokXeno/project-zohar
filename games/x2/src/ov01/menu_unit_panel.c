#include "common.h"
#include "shared.h"
#include "ov01/obj_slot.h"
#include "ov01/gr_gp_init.h"
#include "ov01/unit_cmd.h"
#include "ov01/menu_unit_panel.h"
#include "ov01/menu_tex_state.h"
#include "ov01/menu_panel.h"
#include "ov01/obj.h"
#include "x2_frame.h"

UnitPanel *x2_menuUnitPanel;
void x2_menuUnitPanelStep(UnitPanel *panel);
void x2_menuUnitPanelDraw(UnitPanel *panel);

/*
 * menuUnitPanelNew: constructor of the unit status panel. It allocates the panel
 * with objSlotAlloc, sets its step menuUnitPanelStep and its draw menuUnitPanelDraw,
 * keeps it in menuUnitPanel and zeroes the owner, the state, the kind and the timer
 * fields. Called from the battle setup ov01StepNextEnemy.
 */
void x2_menuUnitPanelNew(void) {
    UnitPanel *panel;

    panel = x2_objSlotAlloc();
    if (panel != 0) {
        panel->update = x2_menuUnitPanelStep;
        panel->draw = x2_menuUnitPanelDraw;
        x2_menuUnitPanel = panel;
        x2_objStdInit(&panel->slide);
        panel->state = UNIT_PANEL_IDLE;
        panel->owner = 0;
        panel->kind = 0;
        panel->timers = 0;
    }
}

/*
 * menuUnitPanelStep: with an owner, state 1 slides the panel with objHatoVec
 * until objStdMove reports arrival, then state goes to 0. In state 0 an armed
 * timer counts up, and at 16 the panel releases its owner, kind and state.
 */
void x2_menuUnitPanelStep(UnitPanel *panel) {
    if (panel->owner != 0) {
        switch (panel->state) {
        case UNIT_PANEL_SLIDING_IN:
            x2_objHatoVec(&panel->slide, 2);
            if (x2_objStdMove(&panel->slide) != 0) {
                panel->state = UNIT_PANEL_IDLE;
            }
            break;
        case UNIT_PANEL_IDLE:
        default:
            if (panel->timerArmed == 1) {
                panel->timer = panel->timer + 1;
                if (panel->timer >= UNIT_PANEL_CLOSE_TIME) {
                    panel->owner = 0;
                    panel->kind = 0;
                    panel->state = UNIT_PANEL_IDLE;
                }
            }
            break;
        }
    }
}

/*
 * menuUnitPanelDraw: while the panel has an owner it reads the owner's unit body
 * (+0x144), takes the kind byte at +0x70 (1 to 3; other values draw nothing) and
 * draws the panel's two sprites at the panel's origin: a bar of the kind's width
 * with a source row that depends on the kind, and a strip from x = 0 to the bar's end.
 */
void x2_menuUnitPanelDraw(UnitPanel *panel) {
    /* The packet, used through its address. */
    GrPacket packet[1];
    BattleUnit *owner;
    int originX;
    int originY;
    int width;
    int srcY;
    signed char kind;

    if (panel->owner != 0) {
        owner = panel->owner;
        kind = owner->stats->breakState;
        switch (kind) {
        case 1:
            srcY = 0;
            width = 62;
            break;
        case 2:
            srcY = 36;
            width = 56;
            break;
        case 3:
            srcY = 18;
            width = 34;
            break;
        default: return;
        }
        originX = panel->slide.position.x;
        originY = panel->slide.position.y;
        x2_menuTexFlush();
        /* PORT: the panel slides in from the left edge with its bar: at the left edge of a wider picture. */
        x2_frame_anchor_set(ZR_ANCHOR_LEFT);
        x2_grGpInit(packet);
        x2_menuPanelTexState(packet);
        x2_grOpenSpr(packet);
        x2_menuStatSprite(packet, 0, originY + 10, originX + width + 10, 10, 431 - (originX + width), 74);
        x2_menuStatSprite(packet, originX, originY, width, 18, 256, srcY);
        x2_grCloseSpr();
        x2_grPacketSend(packet);
        x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
    }
}
