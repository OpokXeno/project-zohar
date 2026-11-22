#include "common.h"
#include "ov01/obj_slot.h"
#include "ov01/obj.h"
#include "ov01/act_step_icon.h"
#include "ov01/menu_panel.h"
#include "ov01/menu_tex_state.h"
#include "ov01/calc.h"
#include "x2_frame.h"

/* The step icon sprite: 24 by 42 pixels. */
#define ACT_STEP_ICON_WIDTH 24
#define ACT_STEP_ICON_HEIGHT 42

void x2_actStepIconUpdate(ActStepIcon *object);
/* Draw callback of the object (its +0x08 slot): draws a 24 by 42 stat sprite at the object's position, with the texture
 * entry chosen by actStepCounterValue. */
void x2_actStepIconDraw(ActStepIcon *object);

void x2_actStepIconCreate(void) {
    ActStepIcon *object;

    object = x2_objSlotAlloc();
    if (object != 0) {
        object->update = x2_actStepIconUpdate;
        object->draw = x2_actStepIconDraw;
        x2_actStepIconObj = object;
        x2_objStdInit(&object->slide);
        object->slide.position.x = 348.0f;
        object->slide.position.y = 386.0f;
        do {
            object->busy = 0;
            object->slide.position.z = (object->counter = 0);
        } while (0);
    }
}

void x2_actStepIconUpdate(ActStepIcon *object) {}

/* Texture table at 0x00ab6548: two words per entry, the u and v of a sprite. */
extern int x2_actStepIconTexTable[];

/* Draw callback of the object (its +0x08 slot): draws a 24 by 42 stat sprite at
 * the object's position, with the texture entry chosen by actStepCounterValue. */
void x2_actStepIconDraw(ActStepIcon *object) {
    GrPacket packet;
    unsigned int entry;
    int y;
    int x;
    int texU;
    int texV;

    entry = x2_actStepCounterValue();
    x = object->slide.position.x;
    y = object->slide.position.y;
    texU = x2_actStepIconTexTable[entry * 2];
    texV = *(entry * 2 + 1 + x2_actStepIconTexTable);
    /* PORT: the icon of the next step heads the event slot at the right edge of a wider picture. */
    x2_frame_anchor_set(ZR_ANCHOR_RIGHT);
    x2_grGpInit(&packet);
    x2_menuStepIconTexState(&packet);
    x2_grOpenSpr(&packet);
    x2_menuStatSprite(&packet, x, y, ACT_STEP_ICON_WIDTH, ACT_STEP_ICON_HEIGHT, texU, texV);
    x2_grCloseSpr();
    x2_grPacketSend(&packet);
    x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
}

/* The step icon object, a common global: deco_flags.c names it too (as unsigned int *). */
ActStepIcon *x2_actStepIconObj;

/* Texture table of actStepIconDraw: the u and v of each of the eight sprite entries. */
int x2_actStepIconTexTable[16] = {440, 130, 464, 130, 488, 130, 488, 172, 440, 172, 464, 172, 488, 172, 440, 214};
