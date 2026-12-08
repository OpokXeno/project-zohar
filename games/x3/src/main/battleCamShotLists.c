#include "common.h"
#include "main/battleCamShotShared.h"

extern CamShotEntry *x3_gCamShotActorLists[];

/* Submits the shot list gCamShotActorLists for the two actor slots of gBattleModeActors. */
void x3_camShotSubmitSelectedActors(void) {
    x3_camShotSubmitRandom(x3_gCamShotActorLists, x3_gBattleModeActors.firstActorSlot, x3_gBattleModeActors.secondActorSlot);
}

extern CamShotEntry *x3_gCamShotModeLists[];

/* Submits the shot list gCamShotModeLists for the actor slot (second slot 0 when it is 3 or more, else 3), then sets
 * shotFlags bit 0x1, the bit that the submitters of battleText set and clear. */
void x3_camShotSubmitModeAndMark(s32 actorSlot) {
    x3_camShotSubmitRandom(x3_gCamShotModeLists, actorSlot, (actorSlot >= 3) ? 0 : 3);
    x3_gBattleCamShotControl.shotFlags |= 1;
}

extern CamShotEntry *x3_gCamShotValueLists[];

/* Submits the shot list gCamShotValueLists with the actor slot in both slots. */
void x3_camShotSubmitValueList(s32 actorSlot) {
    x3_camShotSubmitRandom(x3_gCamShotValueLists, actorSlot, actorSlot);
}

extern CamShotEntry *x3_gCamShotDefaultLists[];

/* Submits the shot list gCamShotDefaultLists with actor slots 3 and 3. */
void x3_camShotSubmitDefault(void) {
    x3_camShotSubmitRandom(x3_gCamShotDefaultLists, 3, 3);
}

extern CamShotEntry *x3_gCamShotTableSizeALists[];

/* Submits the shot list gCamShotTableSizeALists with the actor slot in both slots. */
void x3_camShotSubmitListA(s32 actorSlot) {
    x3_camShotSubmitRandom(x3_gCamShotTableSizeALists, actorSlot, actorSlot);
}

extern CamShotEntry *x3_gCamShotTableSizeBLists[];

/* Submits the shot list gCamShotTableSizeBLists with the actor slot in both slots. */
void x3_camShotSubmitListB(s32 actorSlot) {
    x3_camShotSubmitRandom(x3_gCamShotTableSizeBLists, actorSlot, actorSlot);
}

extern CamShotEntry *x3_gCamShotTableSizeCLists[];

/* Submits the shot list gCamShotTableSizeCLists with the actor slot in both slots. */
void x3_camShotSubmitListC(s32 actorSlot) {
    x3_camShotSubmitRandom(x3_gCamShotTableSizeCLists, actorSlot, actorSlot);
}

extern CamShotEntry *x3_gCamShotTableSizeDLists[];

/* Submits the shot list gCamShotTableSizeDLists with the actor slot in both slots. */
void x3_camShotSubmitListD(s32 actorSlot) {
    x3_camShotSubmitRandom(x3_gCamShotTableSizeDLists, actorSlot, actorSlot);
}

extern CamShotEntry *x3_gCamShotTableSizeELists[];

/* Submits the shot list gCamShotTableSizeELists with the actor slot in both slots. */
void x3_camShotSubmitListE(s32 actorSlot) {
    x3_camShotSubmitRandom(x3_gCamShotTableSizeELists, actorSlot, actorSlot);
}

extern CamShotEntry *x3_gCamShotTableSizeFLists[];

/* Submits the shot list gCamShotTableSizeFLists with the actor slot in both slots. */
void x3_camShotSubmitListF(s32 actorSlot) {
    x3_camShotSubmitRandom(x3_gCamShotTableSizeFLists, actorSlot, actorSlot);
}


/* Sets the camera phase back to 0 (idle). */
void x3_camShotIdle(void) {
    x3_battleCameraSetPhase(0);
}

extern CamShotEntry x3_gBattleCamShotSpecialLine;

/* Shot list of camShotSubmitSelectedActors: the special shot of battleText, then the end marker. */
CamShotEntry *x3_gCamShotActorLists[2] = {&x3_gBattleCamShotSpecialLine, 0};
f32 x3_gCamShotStreamR50[2][13] = {
    {2.0f, 1536.0f, 3.0f, 0.0f, 0.0f, -2.79999995f, 0.0f, 4.0f, 0.0f, 7.0f, 0.0f, -30.0f, 5.0f},
    {4.0f, 60.0f, 3.0f, 0.899999976f, 0.0f, -4.0f, 0.0f, 4.0f, 1.0f, 20.0f, 11.0f, -55.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR50 = {&x3_gCamShotStreamR50[0][0], "r50"};
f32 x3_gCamShotStreamR51[2][13] = {
    {2.0f, 9728.0f, 3.0f, 0.400000006f, 0.0f, -3.0f, 0.0f, 4.0f, 0.349999994f, 30.0f, 7.0f, 70.0f, 5.0f},
    {1.0f, 90.0f, 3.0f, 0.899999976f, 0.0f, -3.0f, 0.0f, 4.0f, 1.0f, -50.0f, 8.0f, 65.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR51 = {&x3_gCamShotStreamR51[0][0], "r51"};
f32 x3_gCamShotStreamR52[2][15] = {
    {2.0f, 9728.0f, 3.0f, 1.0f, 0.0f, -2.0f, 0.0f, 4.0f, 1.0f, 30.0f, 2.0f, -30.0f, 6.0f, 0.0f, 5.0f},
    {4.0f, 60.0f, 3.0f, 1.0f, 0.0f, -1.0f, 0.0f, 4.0f, 1.0f, -15.0f, 1.5f, -57.0f, 6.0f, 0.122172952f, 0.0f}};
CamShotEntry x3_gCamShotEntryR52 = {&x3_gCamShotStreamR52[0][0], "r52"};
f32 x3_gCamShotStreamR53[2][13] = {{2.0f, 3584.0f, 3.0f, 1.0f, 0.0f, 1.0f, 0.0f, 4.0f, 0.0f, 8.0f, -4.0f, 25.0f, 5.0f},
                                {1.0f, 80.0f, 3.0f, 1.0f, 0.0f, 1.0f, 0.0f, 4.0f, 0.0f, -9.5f, -4.0f, 25.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR53 = {&x3_gCamShotStreamR53[0][0], "r53"};
CamShotEntry *x3_gCamShotModeLists[6] = {&x3_gCamShotEntryR50, &x3_gCamShotEntryR51, &x3_gCamShotEntryR52, &x3_gCamShotEntryR53, 0, 0};
f32 x3_gCamShotStreamR45[2][7] = {{2.0f, 17408.0f, 3.0f, 0.0f, 0.0f, -4.0f, -5.0f},
                               {4.0f, 0.0f, 20.0f, 0.0f, 30.0f, 0.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR45 = {&x3_gCamShotStreamR45[0][0], "r45"};
CamShotEntry *x3_gCamShotValueLists[2] = {&x3_gCamShotEntryR45, 0};
f32 x3_gCamShotStreamR46[2][7] = {{2.0f, 17408.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f},
                               {4.0f, 0.0f, 0.0f, 12.0f, -50.0f, 0.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR46 = {&x3_gCamShotStreamR46[0][0], "r46"};
CamShotEntry *x3_gCamShotDefaultLists[2] = {&x3_gCamShotEntryR46, 0};
f32 x3_gCamShotStreamR40[2][13] = {
    {2.0f, 0.0f, 3.0f, 0.0f, 0.0f, -1.79999995f, 0.0f, 4.0f, 0.0f, 10.0f, -9.0f, -20.0f, 5.0f},
    {3.0f, 18.0f, 3.0f, 0.0f, 0.0f, -1.0f, 0.0f, 4.0f, 0.0f, 5.0f, -1.79999995f, -10.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR40 = {&x3_gCamShotStreamR40[0][0], "r40"};
CamShotEntry *x3_gCamShotTableSizeALists[2] = {&x3_gCamShotEntryR40, 0};
f32 x3_gCamShotStreamR47[2][13] = {{2.0f, 512.0f, 3.0f, 0.0f, 0.0f, -2.5f, 0.0f, 4.0f, 0.0f, 1.5f, 2.0f, -15.0f, 5.0f},
                                {4.0f, 35.0f, 3.0f, 0.0f, 0.0f, -2.5f, 0.0f, 4.0f, 0.0f, 5.0f, -6.0f, -25.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR47 = {&x3_gCamShotStreamR47[0][0], "r47"};
f32 x3_gCamShotStreamR48[2][13] = {{2.0f, 512.0f, 3.0f, 0.0f, 0.0f, -3.0f, 0.0f, 4.0f, 0.0f, 3.0f, 5.5f, -17.0f, 5.0f},
                                {3.0f, 50.0f, 3.0f, 0.0f, 0.0f, -3.0f, 0.0f, 4.0f, 0.0f, -6.0f, -3.0f, -25.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR48 = {&x3_gCamShotStreamR48[0][0], "r48"};
CamShotEntry *x3_gCamShotTableSizeBLists[4] = {&x3_gCamShotEntryR47, &x3_gCamShotEntryR48, 0, 0};
f32 x3_gCamShotStreamR49[2][13] = {{2.0f, 75264.0f, 3.0f, 0.0f, 0.0f, -4.0f, 0.0f, 4.0f, 0.0f, 25.0f, 30.0f, -50.0f, 5.0f},
                                {4.0f, 110.0f, 3.0f, 0.0f, 0.0f, -4.0f, 0.0f, 4.0f, 0.0f, -30.0f, -7.0f, -50.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR49 = {&x3_gCamShotStreamR49[0][0], "r49"};
f32 x3_gCamShotStreamR492[2][13] = {
    {2.0f, 75264.0f, 3.0f, 1.0f, 0.0f, -3.0f, 0.0f, 4.0f, 1.0f, 50.0f, 15.0f, -40.0f, 5.0f},
    {4.0f, 100.0f, 3.0f, 1.0f, 0.0f, -3.0f, 0.0f, 4.0f, 1.0f, -50.0f, 15.0f, -40.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR492 = {&x3_gCamShotStreamR492[0][0], "r492"};
f32 x3_gCamShotStreamR493[2][13] = {
    {2.0f, 75264.0f, 3.0f, 0.0f, 0.0f, -3.0f, 0.0f, 4.0f, 0.0f, 30.0f, -3.0f, -30.0f, 5.0f},
    {4.0f, 100.0f, 3.0f, 0.0f, 0.0f, -3.0f, 0.0f, 4.0f, 0.0f, -20.0f, 20.0f, -65.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR493 = {&x3_gCamShotStreamR493[0][0], "r493"};
CamShotEntry *x3_gCamShotTableSizeCLists[4] = {&x3_gCamShotEntryR49, &x3_gCamShotEntryR492, &x3_gCamShotEntryR493, 0};
f32 x3_gCamShotStreamR90[2][13] = {{2.0f, 1536.0f, 3.0f, 1.0f, 0.0f, -2.5f, 0.0f, 4.0f, 1.0f, 40.0f, -6.5f, -24.0f, 5.0f},
                                {4.0f, 120.0f, 3.0f, 1.0f, 0.0f, -2.0f, 0.0f, 4.0f, 1.0f, -25.0f, -9.0f, -40.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR90 = {&x3_gCamShotStreamR90[0][0], "r90"};
f32 x3_gCamShotStreamR91[2][13] = {{2.0f, 1536.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 4.0f, 0.0f, 37.0f, 6.0f, -33.0f, 5.0f},
                                {4.0f, 180.0f, 3.0f, 0.0f, 0.0f, -3.0f, 0.0f, 4.0f, 0.0f, -35.0f, 45.0f, -70.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR91 = {&x3_gCamShotStreamR91[0][0], "r91"};
f32 x3_gCamShotStreamR92[2][13] = {
    {2.0f, 512.0f, 3.0f, 0.0f, 0.0f, -5.0f, 0.0f, 4.0f, 0.0f, 6.0f, 2.0f, -40.0f, 5.0f},
    {4.0f, 50.0f, 3.0f, 0.0f, 0.0f, -2.79999995f, -0.5f, 4.0f, 1.0f, 6.5f, -6.5f, -12.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR92 = {&x3_gCamShotStreamR92[0][0], "r92"};
CamShotEntry *x3_gCamShotTableSizeDLists[4] = {&x3_gCamShotEntryR90, &x3_gCamShotEntryR91, &x3_gCamShotEntryR92, 0};
f32 x3_gCamShotStreamR95[2][13] = {
    {2.0f, 9728.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 4.0f, 0.0f, 30.0f, 30.0f, -30.0f, 5.0f},
    {4.0f, 255.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 4.0f, 0.0f, -100.0f, 160.0f, -45.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR95 = {&x3_gCamShotStreamR95[0][0], "r95"};
CamShotEntry *x3_gCamShotTableSizeELists[2] = {&x3_gCamShotEntryR95, 0};
f32 x3_gCamShotStreamR100[2][7] = {{2.0f, 9216.0f, 3.0f, 0.0f, 0.0f, -1.0f, 0.0f},
                                {4.0f, 0.0f, 6.0f, -3.0f, 18.0f, 0.0f, 0.0f}};
CamShotEntry x3_gCamShotEntryR100 = {&x3_gCamShotStreamR100[0][0], "r100"};
CamShotEntry *x3_gCamShotTableSizeFLists[2] = {&x3_gCamShotEntryR100, 0};
