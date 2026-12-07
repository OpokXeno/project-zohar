#include "common.h"
#include "main/xgl_render.h"

#include "main/xgl_2.h"
#include "main/xgl_pad.h"
#include "main/cyclicValue.h"

typedef int s32;

typedef unsigned char u8;

typedef unsigned short u16;

typedef float f32;

/* Record returned by channelTableSelectedRecordGet / channelTableDrawnRecordGet; value is the word at +4 (the value of
 * the row). */
typedef struct EffectTestRecord {
    u8 unk00[4];
    s32 value;
} EffectTestRecord;

/* gEffectTestTableSetView holds the address of the table set storage (gChannelTableSetStorage); the buffer at its +0x30
 * receives the text that sprintf formats. Only the address of textBuffer is used; its size is not confirmed. */
typedef struct EffectTestTableSetView {
    u8 unk00[0x30];
    u8 textBuffer[1];
} EffectTestTableSetView;

/* Records of 0xA0 bytes; the parameter word sits at offset 4 of each record. */
typedef struct ChannelParams {
    const char *name;
    s32 channelSetting;
    u8 unk08[0x7C];
    s32 unk84;
    s32 unk88;
    void *unk8C;
    void *unk90;
    void *unk94;
    void *unk98;
    s32 unk9C;
} ChannelParams;

/* Three f32 slots of the scale vector at +0x80 of an actor record (the float writes of effectTestInit use the union
 * view). */
typedef union EffectTestFloatWord {
    f32 f;
    s32 i;
} EffectTestFloatWord;

/* An actor record of the test scene: gEffectTestCharacterActors/02 entries (characters and maps) point at one. The load
 * results are the file words effectTestInit stores from testLoadFile (+0x504 model, +0x508 texture, +0x50C skeleton,
 * +0x514 motion, +0x530 epf); the gaps are not modelled. */
typedef struct EffectTestActorRecord {
    u8 unk00[0x80];
    EffectTestFloatWord scale[3];
    u8 unk8C[0x504 - 0x8C];
    s32 modelFile;
    s32 textureFile;
    s32 skeletonFile;
    u8 unk510[0x514 - 0x510];
    s32 motionFile;
    u8 unk518[0x530 - 0x518];
    s32 epfFile;
} EffectTestActorRecord;

extern s32 x3_gEffectTestBlendOpLabels[];
static s32 gEffectTestCharacterActors[6];
static s32 gEffectTestMapActors[6];
extern s32 gEffectTestBankOneSelector[];
extern s32 x3_gEffectTestBankOneItems[];
extern s32 gEffectTestBankTwoSelector[];
extern s32 x3_gEffectTestBankTwoItems[];
extern s32 gEffectTestMosaicMaskSelector[];
extern s32 x3_gEffectTestMosaicMasks[];
extern s32 gEffectTestBankFourSelector[];
extern s32 x3_gEffectTestBankFourItems[];
extern s32 gEffectTestCharacterSelector[];
extern s32 x3_gEffectTestCharacterNames[];
extern s32 gEffectTestMapSelector[];
extern s32 x3_gEffectTestMapNames[];
extern s32 gEffectTestFloatBankASelector[];
extern f32 x3_gEffectTestFloatBankAValues[];
extern s32 gEffectTestFloatBankBSelector[];
extern f32 x3_gEffectTestFloatBankBValues[];
extern PadRecord x3_PadData[2];
extern ChannelParams x3_gEffectTestChannelsResetA[];
extern ChannelParams x3_gEffectTestChannelsResetB[];
extern ChannelParams x3_gEffectTestChannelParams10[];
extern ChannelParams x3_gEffectTestChannelsResetC[];
extern ChannelParams x3_gEffectTestChannelsResetD[];
extern ChannelParams x3_gEffectTestChannelsResetE[];
EffectTestRecord *x3_channelTableDrawnRecordGet();
s32 x3_channelTableSelectedRecordGet();

#define effectTestSelectedRecord() ((EffectTestRecord *)x3_channelTableSelectedRecordGet())

s32 x3_cycleStepARange255();
s32 x3_cycleStepBRange255();
s32 x3_cycleStepARange512();
s32 x3_cycleStepBRange512();
s32 x3_xglCameraSetWindow();
s32 x3_xglStudioSelectGetActiveCamera();
s32 fptodp(f32);
void x3_envCameraSetFullWindow(void);
s32 x3_XenoActorReleaseAll();
s32 x3_slotReleaseAllPools();
extern char x3_gEffectTestBlankText[];
extern const char x3_gEffectTestLabelBlue[];
extern const char x3_gEffectTestLabelGreen[];
extern const char x3_gEffectTestLabelRed[];
extern const char x3_gEffectTestLabelClearColour[];
extern const char x3_gEffectTestLabelScissorEndY[];
extern const char x3_gEffectTestLabelScissorEndX[];
extern const char x3_gEffectTestLabelScissorStartY[];
extern const char x3_gEffectTestLabelScissorStartX[];
extern const char x3_gEffectTestLabelScissoring[];
extern const char x3_gEffectTestLabelOutput[];
extern const char x3_gEffectTestLabelReset[];
extern const char x3_gEffectTestLabelYDirection[];
extern const char x3_gEffectTestLabelXDirection[];
extern const char x3_gEffectTestLabelZoomDown[];
extern const char x3_gEffectTestLabelZoomUp[];
extern const char x3_gEffectTestLabelZoomRight[];
extern const char x3_gEffectTestLabelZoomLeft[];
extern const char x3_gEffectTestLabelBlend[];
extern const char x3_gEffectTestLabelAlpha[];
extern const char x3_gEffectTestLabelBlurHeading[];
extern const char x3_gEffectTestLabelBlurAmount[];
extern const char x3_gEffectTestLabelInterval[];
extern const char x3_gEffectTestLabelYPosition[];
extern const char x3_gEffectTestLabelXPosition[];
extern const char x3_gEffectTestLabelZ[];
extern const char x3_gEffectTestLabelWaveBlur[];
extern const char x3_gEffectTestLabelShiftWidth[];
extern const char x3_gEffectTestLabelSplitCount[];
extern const char x3_gEffectTestLabelSize[];
extern const char x3_gEffectTestLabelWaveBlurSecond[];
extern const char x3_gEffectTestLabelYSpeed[];
extern const char x3_gEffectTestLabelXSpeed[];
extern const char x3_gEffectTestLabelWavelength[];
extern const char x3_gEffectTestLabelDistortion[];
extern const char x3_gEffectTestLabelAmplitude[];
extern const char x3_gEffectTestLabelUndulation[];
extern const char x3_gEffectTestLabelYWavelength[];
extern const char x3_gEffectTestLabelYAmplitude[];
extern const char x3_gEffectTestLabelXWavelength[];
extern const char x3_gEffectTestLabelXAmplitude[];
extern const char x3_gEffectTestLabelUndulationSecond[];
extern const char x3_gEffectTestLabelSpeed[];
extern const char x3_gEffectTestLabelYSize[];
extern const char x3_gEffectTestLabelXSize[];
extern const char x3_gEffectTestLabelRipple[];
extern const char x3_gEffectTestLabelRippleSecondSpecText[];
extern const char x3_gEffectTestLabelFrontText[];
extern const char x3_gEffectTestLabelCountText[];
extern const char x3_gEffectTestLabelDepthOfFieldText[];
extern const char x3_gEffectTestLabelDepthOfFieldSecondText[];
extern const char x3_gEffectTestLabelDimColorAllText[];
extern const char x3_gEffectTestLabelDimColorBText[];
extern const char x3_gEffectTestLabelDimColorGText[];
extern const char x3_gEffectTestLabelDimColorRText[];
extern const char x3_gEffectTestLabelSpecularText[];
extern const char x3_gEffectTestLabelBlendText[];
extern const char x3_gEffectTestLabelAlphaText[];
extern const char x3_gEffectTestLabelBlueText[];
extern const char x3_gEffectTestLabelGreenText[];
extern const char x3_gEffectTestLabelRedText[];
extern const char x3_gEffectTestLabelQuantityText[];
extern const char x3_gEffectTestLabelYSizeText[];
extern const char x3_gEffectTestLabelXSizeText[];
extern const char x3_gEffectTestLabelTypeText[];
extern const char x3_gEffectTestLabelYPositionText[];
extern const char x3_gEffectTestLabelXPositionText[];
extern const char x3_gEffectTestLabelZText[];
extern const char x3_gEffectTestLabelNoiseSpecText[];
extern const char x3_gEffectTestLabelSquareText[];
extern const char x3_gEffectTestLabelWholeText[];
extern const char x3_gEffectTestLabelOccurrenceRateText[];
extern const char x3_gEffectTestLabelWidthText[];
extern const char x3_gEffectTestLabelNoiseTypeText[];
extern const char x3_gEffectTestLabelNoiseSecondText[];
extern const char x3_gEffectTestLabelVerticalShiftText[];
extern const char x3_gEffectTestLabelHorizontalShiftText[];
extern const char x3_gEffectTestLabelShiftRateText[];
extern const char x3_gEffectTestLabelDistortionRateText[];
extern const char x3_gEffectTestLabelTorusSpecText[];
extern const char x3_gEffectTestLabelExpandText[];
extern const char x3_gEffectTestLabelBlurText[];
extern const char x3_gEffectTestLabelBendRateText[];
extern const char x3_gEffectTestLabelBendText[];
extern const char x3_gEffectTestLabelLifeText[];
extern const char x3_gEffectTestLabelRangeText[];
extern const char x3_gEffectTestLabelParticleCountText[];
extern const char x3_gEffectTestLabelSpeedRangeText[];
extern const char x3_gEffectTestLabelHeatHazeSpecText[];
extern const char x3_gEffectTestLabelSizeText[];
extern const char x3_gEffectTestLabelMosaicText[];
extern const char x3_gEffectTestLabelHeight[];
extern const char x3_gEffectTestLabelNegaPosi[];
extern const char x3_gEffectTestLabelV[];
extern const char x3_gEffectTestLabelS[];
extern const char x3_gEffectTestLabelH[];
extern const char x3_gEffectTestLabelMonochrome[];
extern const char x3_gEffectTestLabelContrast[];
extern const char x3_gEffectTestLabelBrightness[];
extern const char x3_gEffectTestLabelImageCorrect[];
extern const char x3_gEffectTestLabelBlurValue[];
extern const char x3_gEffectTestLabelSoftFocus[];
extern const char x3_gEffectTestLabelColumn[];
extern const char x3_gEffectTestLabelLine[];
extern const char x3_gEffectTestLabelCross[];
extern const char x3_gEffectTestLabelNormal[];
extern const char x3_gEffectTestLabelLoad[];
extern const char x3_gEffectTestLabelEx14[];
extern const char x3_gEffectTestLabelEx13[];
extern const char x3_gEffectTestLabelEx12[];
extern const char x3_gEffectTestLabelEx11[];
extern const char x3_gEffectTestLabelEx10[];
extern const char x3_gEffectTestLabelExNine[];
extern const char x3_gEffectTestLabelExEight[];
extern const char x3_gEffectTestLabelExSeven[];
extern const char x3_gEffectTestLabelExSix[];
extern const char x3_gEffectTestLabelExFive[];
extern const char x3_gEffectTestLabelExFour[];
extern const char x3_gEffectTestLabelExThree[];
extern const char x3_gEffectTestLabelExTwo[];
extern const char x3_gEffectTestLabelExOne[];
extern const char x3_gEffectTestLabelExZero[];
extern const char x3_gEffectTestLabelIndex13[];
extern const char x3_gEffectTestLabelIndex12[];
extern const char x3_gEffectTestLabelIndex11[];
extern const char x3_gEffectTestLabelIndex10[];
extern const char x3_gEffectTestLabelIndexNine[];
extern const char x3_gEffectTestLabelIndexEight[];
extern const char x3_gEffectTestLabelIndexSeven[];
extern const char x3_gEffectTestLabelIndexSix[];
extern const char x3_gEffectTestLabelIndexFive[];
extern const char x3_gEffectTestLabelIndexFour[];
extern const char x3_gEffectTestLabelIndexThree[];
extern const char x3_gEffectTestLabelIndexTwo[];
extern const char x3_gEffectTestLabelIndexOne[];
extern const char x3_gEffectTestLabelIndexZero[];
extern const char x3_gEffectTestLabelExperimentRoomFirst[];
extern const char x3_gEffectTestLabelExperimentRoomSecond[];
extern const char x3_gEffectTestLabelExperimentRoomThird[];
extern const char x3_gEffectTestLabelExperimentRoomFourth[];
extern const char x3_gEffectTestLaboratoryFiveText[];
extern const char x3_gEffectTestLaboratorySixText[];
extern const char x3_gEffectTestLaboratorySevenText[];
extern const char x3_gEffectTestScissoringLabelText[];
extern const char x3_gEffectTestClearColorLabelText[];
extern const char x3_gEffectTestGridLabelText[];
extern const char x3_gEffectTestRotationSpeedLabelText[];
extern const char x3_gEffectTestMovementSpeedLabelText[];
extern const char x3_gEffectTestGlowDrawingLabelText[];
extern const char x3_gEffectTestOptionsTitleText[];
extern const char x3_gEffectTestExitLabelText[];
extern const char x3_gEffectTestEncounterLabelText[];
extern const char x3_gEffectTestSpEnumerationLabelText[];
extern const char x3_gEffectTestOptionsLabelText[];
extern const char x3_gEffectTestMapLabelText[];
extern const char x3_gEffectTestCharacterLabelText[];
extern const char x3_gEffectTestLaboratorySevenLabelText[];
extern const char x3_gEffectTestLaboratorySixLabelText[];
extern const char x3_gEffectTestLaboratoryFiveLabelText[];
extern const char x3_gEffectTestLaboratoryFourLabelText[];
extern const char x3_gEffectTestLaboratoryThreeLabelText[];
extern const char x3_gEffectTestLaboratoryTwoLabelText[];
extern const char x3_gEffectTestLaboratoryLabelText[];
extern const char x3_gEffectTestSoftLabelText[];
extern const char x3_gEffectTestImageCorrectionLabelText[];
extern const char x3_gEffectTestMonochromeLabelText[];
extern const char x3_gEffectTestNegativePositiveLabelText[];
extern const char x3_gEffectTestMosaicLabelText[];
extern const char x3_gEffectTestHeatHazeLabelText[];
extern const char x3_gEffectTestBendLabelText[];
extern const char x3_gEffectTestTorusLabelText[];
extern const char x3_gEffectTestNoiseSecondLabelText[];
extern const char x3_gEffectTestNoiseLabelText[];
extern const char x3_gEffectTestSpecularLabelText[];
extern const char x3_gEffectTestDepthOfFieldSecondLabelText[];
extern const char x3_gEffectTestDepthOfFieldLabelText[];
extern const char x3_gEffectTestRippleSecondLabelText[];
extern const char x3_gEffectTestRippleLabelText[];
extern const char x3_gEffectTestUndulationSecondLabelText[];
extern const char x3_gEffectTestUndulationLabelText[];
extern const char x3_gEffectTestDistortionLabelText[];
extern const char x3_gEffectTestWaveBlurSecondLabelText[];
extern const char x3_gEffectTestWaveBlurLabelText[];
extern const char x3_gEffectTestSettingsTitleText[];
extern const char x3_gEffectTestCastNameZiggy[];
extern const char x3_gEffectTestCastNameNephilim[];
extern const char x3_gEffectTestCastNameZohar[];
extern const char x3_gEffectTestCastNameRobo[];
extern const char x3_gEffectTestCastNameKosmos[];
extern const char x3_gEffectTestAssetNameOmg19[];
extern const char x3_gEffectTestAssetNameMom28[];
extern const char x3_gEffectTestAssetNameMom24[];
extern const char x3_gEffectTestAssetNameMom14[];
extern const char x3_gEffectTestFilePathKosmosPxy[];
extern const char x3_gEffectTestFilePathKosmosTxy[];
extern const char x3_gEffectTestFilePathPcr02aPxy[];
extern const char x3_gEffectTestFilePathPcr02aTxy[];
extern const char x3_gEffectTestFilePathPxyMobj163[];
extern const char x3_gEffectTestFilePathTxyMobj163[];
extern const char x3_gEffectTestFilePathPxyNephilim01[];
extern const char x3_gEffectTestFilePathTxyNephilim01[];
extern const char x3_gEffectTestFilePathZiggyPxy[];
extern const char x3_gEffectTestFilePathZiggyTxy[];
extern const char x3_gEffectTestFilePathZiggyXap[];
extern const char x3_gEffectTestFilePathZiggyXhr[];
extern const char x3_gEffectTestFilePathZiggyEpf[];
extern const char x3_gEffectTestFilePathPxyE2Mom14[];
extern const char x3_gEffectTestFilePathTxyE2Mom14[];
extern const char x3_gEffectTestFilePathPxyE2Mom24[];
extern const char x3_gEffectTestFilePathTxyE2Mom24[];
extern unsigned char x3_gChannelTableSetStorage[];
extern unsigned char x3_gEffectTestFormatInt[];

/* .sdata: the small values and texts of the screen effect test, in address order. */
XglCamera *x3_gEffectTestCamera = 0;

s32 x3_gEffectTestCharacterActor = 0;

s32 x3_gEffectTestMapActor = 0;

EffectTestTableSetView *x3_gEffectTestTableSetView = (EffectTestTableSetView *)x3_gChannelTableSetStorage;

char x3_gEffectTestOpLabelSub[] = "SUB";

char x3_gEffectTestOpLabelAdd[] = "ADD";

char x3_gEffectTestOpLabelMod[] = "MOD";

/* Writes the format argument of the drawn record into the text buffer of the table set. */
void x3_effectTestTextFromArgTable(void) {
    unsigned char *formatString;
    s32 *formatArgTable;
    unsigned char *textBuffer;
    EffectTestRecord *drawnRecord;

    formatString = "%s";
    formatArgTable = x3_gEffectTestBlendOpLabels;
    textBuffer = x3_gEffectTestTableSetView->textBuffer;
    drawnRecord = x3_channelTableDrawnRecordGet();
    sprintf(textBuffer, formatString, formatArgTable[drawnRecord->value]);
}

/* Steps the selected channel table entry down by 1 over 0..2. */
void x3_effectTestStepDownMaxTwo(void) {
    x3_cyclicValueStepDown(x3_channelTableSelectedRecordGet() + 4, 1, 0, 2);
}

/* Steps the selected channel table entry up by 1 over 0..2. */
void x3_effectTestStepUpMaxTwo(void) {
    x3_cyclicValueStepUp(x3_channelTableSelectedRecordGet() + 4, 1, 0, 2);
}

/* Writes the drawn record's value as 0xNNNNh into the text buffer of the table set. */
void x3_effectTestTextRecordValueHex(void) {
    unsigned char *formatString;
    unsigned char *textBuffer;
    EffectTestRecord *drawnRecord;

    formatString = "0%04xh";
    textBuffer = x3_gEffectTestTableSetView->textBuffer;
    drawnRecord = x3_channelTableDrawnRecordGet();
    sprintf(textBuffer, formatString, drawnRecord->value);
}

/* Three colour channels (red, green, blue); the low byte of each channelSetting is the component. */
extern ChannelParams x3_gEnvParams[];

/* Copies the red, green and blue channel settings of gEnvParams into gEnvFlags.color. */
void x3_envFlagsCopyFromParams(void) {
    x3_gEnvFlags.color.red = x3_gEnvParams[0].channelSetting;
    x3_gEnvFlags.color.green = x3_gEnvParams[1].channelSetting;
    x3_gEnvFlags.color.blue = x3_gEnvParams[2].channelSetting;
}

/* Steps cycle A over 0..255, then copies the colour channels into gEnvFlags. */
void x3_envFlagsRefreshA(void) {
    x3_cycleStepARange255();
    x3_envFlagsCopyFromParams();
}

/* Steps cycle B over 0..255, then copies the colour channels into gEnvFlags. */
void x3_envFlagsRefreshB(void) {
    x3_cycleStepBRange255();
    x3_envFlagsCopyFromParams();
}

/* Sets the three gEnvParams channel settings to 0x30 and copies them into gEnvFlags. */
void x3_envParamsResetAndCopy(void) {
    x3_gEnvParams[0].channelSetting = 0x30;
    x3_gEnvParams[1].channelSetting = 0x30;
    x3_gEnvParams[2].channelSetting = 0x30;
    x3_envFlagsCopyFromParams();
}

extern ChannelParams x3_gEnvCameraParams[];

/* Applies the four window settings of gEnvCameraParams to the active studio camera through xglCameraSetWindow. */
void x3_envApplyActiveCameraParams(void) {
    ChannelParams *channelParams;
    s32 activeCamera;

    activeCamera = x3_xglStudioSelectGetActiveCamera(0);
    channelParams = x3_gEnvCameraParams;
    x3_xglCameraSetWindow(activeCamera, channelParams[0].channelSetting, channelParams[1].channelSetting,
                       channelParams[2].channelSetting, channelParams[3].channelSetting);
}

/* Steps cycle A over 0..511 for the camera, then reapplies the camera parameters. */
void x3_envCameraRefreshA(void) {
    x3_cycleStepARange512();
    x3_envApplyActiveCameraParams();
}

/* Steps cycle B over 0..511 for the camera, then reapplies the camera parameters. */
void x3_envCameraRefreshB(void) {
    x3_cycleStepBRange512();
    x3_envApplyActiveCameraParams();
}

/* Environment camera window: gEnvCameraParams 0..3 get the window 0, 0, 512, 448
 * and the active camera applies it. */
void x3_envCameraSetFullWindow(void) {
    s32 windowWidth = 512;

    x3_gEnvCameraParams[3].channelSetting = 448;
    x3_gEnvCameraParams[2].channelSetting = windowWidth;
    x3_gEnvCameraParams[1].channelSetting = 0;
    x3_gEnvCameraParams[0].channelSetting = 0;
    x3_envApplyActiveCameraParams();
}

extern ChannelParams x3_gEffectTestChannelParams00[];
void x3_effectTestSeedPage00(void);

/* Seeds channel table gEffectTestChannelParams00 (gEffectTestChannelEnable[0] of effectTestRequestFilters); called by
 * effectTestChannelsInit. */
void x3_effectTestSeedPage00(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams00;
    channelParams[0].channelSetting = 0x40;
    channelParams[1].channelSetting = 0;
    channelParams[2].channelSetting = 0;
    channelParams[3].channelSetting = 0;
    channelParams[4].channelSetting = 0;
    channelParams[5].channelSetting = 0;
    channelParams[6].channelSetting = 0;
    channelParams[7].channelSetting = 0;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp01(void) {}

/* Steps the selected entry down by 10 while PAD_SQUARE is held, otherwise by 1, over 4..0x200. */
void x3_effectTestStepDownAutoMinFour(void) {
    x3_cyclicValueStepDown(x3_channelTableSelectedRecordGet() + 4, (x3_PadData[0].held & PAD_SQUARE) ? 0xA : 1, 4, 0x200);
}

/* Steps the selected entry up by 10 while PAD_SQUARE is held, otherwise by 1, over 4..0x200. */
void x3_effectTestStepUpAutoMinFour(void) {
    x3_cyclicValueStepUp(x3_channelTableSelectedRecordGet() + 4, (x3_PadData[0].held & PAD_SQUARE) ? 0xA : 1, 4, 0x200);
}

extern ChannelParams x3_gEffectTestChannelParams01[];
void x3_effectTestSeedPage01(void);

/* Seeds channel table gEffectTestChannelParams01 (gEffectTestChannelEnable[1]); called by
 * effectTestChannelsInit. */
void x3_effectTestSeedPage01(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams01;
    channelParams[0].channelSetting = 0xFFFF;
    channelParams[3].channelSetting = 4;
    channelParams[4].channelSetting = 0x40;
    channelParams[1].channelSetting = 0;
    channelParams[2].channelSetting = 0;
    channelParams[5].channelSetting = 0;
    channelParams[6].channelSetting = 1;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp02(void) {}

/* Steps the selected entry down by 10 while PAD_SQUARE is held, otherwise by 1, over 3..0x200. */
void x3_effectTestStepDownAutoMinThree(void) {
    x3_cyclicValueStepDown(x3_channelTableSelectedRecordGet() + 4, (x3_PadData[0].held & PAD_SQUARE) ? 0xA : 1, 3, 0x200);
}

/* Steps the selected entry up by 10 while PAD_SQUARE is held, otherwise by 1, over 3..0x200. */
void x3_effectTestStepUpAutoMinThree(void) {
    x3_cyclicValueStepUp(x3_channelTableSelectedRecordGet() + 4, (x3_PadData[0].held & PAD_SQUARE) ? 0xA : 1, 3, 0x200);
}

extern ChannelParams x3_gEffectTestChannelParams02[];
void x3_effectTestSeedPage02(void);

/* Seeds channel table gEffectTestChannelParams02 (gEffectTestChannelEnable[2]); called by
 * effectTestChannelsInit. */
void x3_effectTestSeedPage02(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams02;

    channelParams[0].channelSetting = 0xFFFF;
    channelParams[1].channelSetting = 0;
    channelParams[2].channelSetting = 0;
    channelParams[3].channelSetting = 512;
    channelParams[4].channelSetting = 512;
    channelParams[5].channelSetting = 42;
    channelParams[6].channelSetting = 128;
    channelParams[7].channelSetting = 128;
    channelParams[8].channelSetting = 128;
    channelParams[9].channelSetting = 64;
    channelParams[10].channelSetting = 0;
    channelParams[11].channelSetting = 1;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp03(void) {}

extern ChannelParams x3_gEffectTestChannelParams03[];
void x3_effectTestSeedPage03(void);

/* Seeds channel table gEffectTestChannelParams03 (gEffectTestChannelEnable[3]); called by
 * effectTestChannelsInit. */
void x3_effectTestSeedPage03(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams03;
    channelParams[0].channelSetting = 0xFFFF;
    channelParams[1].channelSetting = 7;
    channelParams[2].channelSetting = 8;
    channelParams[3].channelSetting = 8;
    channelParams[4].channelSetting = 0x40;
    channelParams[5].channelSetting = 0;
    channelParams[6].channelSetting = 0;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp04(void) {}

extern ChannelParams x3_gEffectTestChannelParams04[];
void x3_effectTestSeedPage04(void);

/* Seeds channel table gEffectTestChannelParams04 (gEffectTestChannelEnable[4]); called by
 * effectTestChannelsInit. */
void x3_effectTestSeedPage04(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams04;
    channelParams[0].channelSetting = 0xFFFF;
    channelParams[1].channelSetting = 0x40;
    channelParams[2].channelSetting = 0x10;
    channelParams[3].channelSetting = 0x20;
    channelParams[4].channelSetting = 0x20;
    channelParams[5].channelSetting = 0x80;
    channelParams[6].channelSetting = 0;
    channelParams[7].channelSetting = 0;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp05(void) {}

extern ChannelParams x3_gEffectTestChannelParams05[];
void x3_effectTestSeedPage05(void);

/* Seeds channel table gEffectTestChannelParams05 (gEffectTestChannelEnable[5]); called by
 * effectTestChannelsInit. */
void x3_effectTestSeedPage05(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams05;
    channelParams[0].channelSetting = 0xFFFF;
    channelParams[1].channelSetting = 0x20;
    channelParams[2].channelSetting = 0xC0;
    channelParams[3].channelSetting = 0x20;
    channelParams[4].channelSetting = 0x20;
    channelParams[5].channelSetting = 0xC0;
    channelParams[6].channelSetting = 0x20;
    channelParams[7].channelSetting = 0x80;
    channelParams[8].channelSetting = 0;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp06(void) {}

extern ChannelParams x3_gEffectTestChannelParams06[];
void x3_effectTestSeedPage06(void);

/* Seeds channel table gEffectTestChannelParams06 (gEffectTestChannelEnable[6]); called by
 * effectTestChannelsInit. */
void x3_effectTestSeedPage06(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams06;
    channelParams[0].channelSetting = 0xFFFF;
    channelParams[1].channelSetting = 0;
    channelParams[2].channelSetting = 0;
    channelParams[3].channelSetting = 0x40;
    channelParams[4].channelSetting = 0x20;
    channelParams[5].channelSetting = 0x80;
    channelParams[6].channelSetting = 0x80;
    channelParams[7].channelSetting = 0x20;
    channelParams[8].channelSetting = 0x80;
    channelParams[9].channelSetting = 0;
    channelParams[10].channelSetting = 0;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp07(void) {}

extern ChannelParams x3_gEffectTestChannelParams07[];
void x3_effectTestSeedPage07(void);

/* Seeds channel table gEffectTestChannelParams07 (gEffectTestChannelEnable[7]); called by
 * effectTestChannelsInit. */
void x3_effectTestSeedPage07(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams07;
    channelParams[0].channelSetting = 0xFFFF;
    channelParams[1].channelSetting = 0;
    channelParams[2].channelSetting = 0;
    channelParams[3].channelSetting = 0x40;
    channelParams[4].channelSetting = 0x10;
    channelParams[5].channelSetting = 0x80;
    channelParams[6].channelSetting = 0x80;
    channelParams[7].channelSetting = 0x20;
    channelParams[8].channelSetting = 0x80;
    channelParams[9].channelSetting = 0;
    channelParams[10].channelSetting = 0;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp08(void) {}

/* Sets the four settings of gEffectTestChannelsResetA to their defaults. */
void x3_effectTestResetPageA(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelsResetA;
    channelParams[0].channelSetting = 0xE0;
    channelParams[1].channelSetting = 3;
    channelParams[2].channelSetting = 0xC0;
    channelParams[3].channelSetting = 0;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp09(void) {}

/* Sets the three settings of gEffectTestChannelsResetB to their defaults. */
void x3_effectTestResetPageB(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelsResetB;
    channelParams[0].channelSetting = 0xE0;
    channelParams[1].channelSetting = 0xFF;
    channelParams[2].channelSetting = 0;
}

/* Steps cycle A over 0..255, then copies the new value into the three colour rows (channels 3..5) of the Specular page
 * (the "Dimming colour, all" row). */
void x3_effectTestDimAllColourA(void) {
    ChannelParams *latchChannels;
    s32 selectedSlotA;
    s32 selectedSlotB;
    s32 selectedSlotC;

    latchChannels = x3_gEffectTestChannelParams10;
    x3_cycleStepARange255();
    latchChannels = x3_gEffectTestChannelParams10;
    selectedSlotA = effectTestSelectedRecord()->value;
    latchChannels[3].channelSetting = selectedSlotA;
    selectedSlotB = effectTestSelectedRecord()->value;
    latchChannels[4].channelSetting = selectedSlotB;
    selectedSlotC = effectTestSelectedRecord()->value;
    latchChannels[5].channelSetting = selectedSlotC;
}

/* Steps cycle B over 0..255, then copies the new value into the three colour rows (channels 3..5) of the Specular page
 * (the "Dimming colour, all" row). */
void x3_effectTestDimAllColourB(void) {
    ChannelParams *latchChannels;
    s32 selectedSlotA;
    s32 selectedSlotB;
    s32 selectedSlotC;

    latchChannels = x3_gEffectTestChannelParams10;
    x3_cycleStepBRange255();
    latchChannels = x3_gEffectTestChannelParams10;
    selectedSlotA = effectTestSelectedRecord()->value;
    latchChannels[3].channelSetting = selectedSlotA;
    selectedSlotB = effectTestSelectedRecord()->value;
    latchChannels[4].channelSetting = selectedSlotB;
    selectedSlotC = effectTestSelectedRecord()->value;
    latchChannels[5].channelSetting = selectedSlotC;
}

void x3_effectTestSeedPage10(void);

/* Seeds the channel table of the Specular page, gEffectTestChannelParams10 (gEffectTestChannelEnable[10]); called by
 * effectTestChannelsInit. */
void x3_effectTestSeedPage10(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams10;
    channelParams[0].channelSetting = 0xFFFF;
    channelParams[1].channelSetting = 1;
    channelParams[2].channelSetting = 0;
    channelParams[3].channelSetting = 0x80;
    channelParams[4].channelSetting = 0x80;
    channelParams[5].channelSetting = 0x80;
    channelParams[6].channelSetting = 0x80;
    channelParams[7].channelSetting = 0x80;
    channelParams[8].channelSetting = 1;
    channelParams[9].channelSetting = 0;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp10(void) {}

/* Same body as effectTestStepDownMaxTwo. */
void x3_effectTestStepDownMaxTwoSecond(void) {
    x3_cyclicValueStepDown(x3_channelTableSelectedRecordGet() + 4, 1, 0, 2);
}

/* Same body as effectTestStepUpMaxTwo. */
void x3_effectTestStepUpMaxTwoSecond(void) {
    x3_cyclicValueStepUp(x3_channelTableSelectedRecordGet() + 4, 1, 0, 2);
}

/* Formats the bank 1 offset string picked by gEffectTestBankOneSelector into the text buffer of the table set. */
void x3_effectTestBankOneText(void) {
    sprintf(x3_gEffectTestTableSetView->textBuffer, "%s", x3_gEffectTestBankOneItems[gEffectTestBankOneSelector[0]]);
}

extern ChannelParams x3_gEffectTestChannelParams11[];
void x3_effectTestSeedPage11(void);

/* Seeds channel table gEffectTestChannelParams11 (gEffectTestChannelEnable[11]); called by
 * effectTestChannelsInit. */
void x3_effectTestSeedPage11(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams11;
    channelParams[0].channelSetting = 0xFFFF;
    channelParams[1].channelSetting = 1024;
    channelParams[2].channelSetting = 255;
    channelParams[3].channelSetting = 255;
    channelParams[4].channelSetting = 255;
    channelParams[8].channelSetting = 256;
    channelParams[9].channelSetting = 224;
    channelParams[5].channelSetting = 128;
    channelParams[6].channelSetting = 0;
    channelParams[7].channelSetting = 0;
    channelParams[10].channelSetting = 128;
    channelParams[11].channelSetting = 128;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp11(void) {}

/* Steps the selected channel table entry down by 1 over 0..1. */
void x3_effectTestStepDownMaxOne(void) {
    x3_cyclicValueStepDown(x3_channelTableSelectedRecordGet() + 4, 1, 0, 1);
}

/* Steps the selected channel table entry up by 1 over 0..1. */
void x3_effectTestStepUpMaxOne(void) {
    x3_cyclicValueStepUp(x3_channelTableSelectedRecordGet() + 4, 1, 0, 1);
}

/* Formats the bank 2 offset string picked by gEffectTestBankTwoSelector into the text buffer of the table set. */
void x3_effectTestBankTwoText(void) {
    sprintf(x3_gEffectTestTableSetView->textBuffer, "%s", x3_gEffectTestBankTwoItems[gEffectTestBankTwoSelector[0]]);
}

/* Sets the seven settings of gEffectTestChannelsResetC to their defaults. */
void x3_effectTestResetPageC(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelsResetC;
    channelParams[0].channelSetting = 0xFFFF;
    channelParams[2].channelSetting = 0x14;
    channelParams[3].channelSetting = 5;
    channelParams[4].channelSetting = 0x80;
    channelParams[1].channelSetting = 0;
    channelParams[5].channelSetting = 0;
    channelParams[6].channelSetting = 0;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp12(void) {}

extern ChannelParams x3_gEffectTestChannelParams13[];
void x3_effectTestSeedPage13(void);

/* Seeds channel table gEffectTestChannelParams13 (gEffectTestChannelEnable[13]); called by
 * effectTestChannelsInit. */
void x3_effectTestSeedPage13(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams13;
    channelParams[1].channelSetting = 0;
    channelParams[2].channelSetting = 0;
    channelParams[3].channelSetting = 192;
    channelParams[5].channelSetting = 128;
    channelParams[6].channelSetting = 0;
    channelParams[7].channelSetting = 0;
    channelParams[8].channelSetting = 128;
    channelParams[9].channelSetting = 128;
    channelParams[10].channelSetting = 128;
    channelParams[12].channelSetting = 0;
    channelParams[4].channelSetting = 192;
    channelParams[0].channelSetting = 0xFFFF;
    channelParams[11].channelSetting = 128;
    channelParams[13].channelSetting = 0;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp13(void) {}

extern ChannelParams x3_gEffectTestChannelParams14[];
void x3_effectTestSeedPage14(void);

/* Seeds channel table gEffectTestChannelParams14 (gEffectTestChannelEnable[14]); called by
 * effectTestChannelsInit. */
void x3_effectTestSeedPage14(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams14;
    channelParams[1].channelSetting = 0;
    channelParams[2].channelSetting = 0;
    channelParams[3].channelSetting = 128;
    channelParams[4].channelSetting = 128;
    channelParams[7].channelSetting = 0;
    channelParams[0].channelSetting = 0xFFFF;
    channelParams[5].channelSetting = 192;
    channelParams[6].channelSetting = 128;
    channelParams[8].channelSetting = 0;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp14(void) {}

extern ChannelParams x3_gEffectTestChannelParams15[];
void x3_effectTestSeedPage15(void);

/* Seeds channel table gEffectTestChannelParams15 (gEffectTestChannelEnable[15]); called by
 * effectTestChannelsInit. */
void x3_effectTestSeedPage15(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams15;
    channelParams[0].channelSetting = 0;
    channelParams[4].channelSetting = 16;
    channelParams[6].channelSetting = 128;
    channelParams[10].channelSetting = 128;
    channelParams[11].channelSetting = 128;
    channelParams[12].channelSetting = 128;
    channelParams[1].channelSetting = 224;
    channelParams[2].channelSetting = 0xFFFF;
    channelParams[3].channelSetting = -46;
    channelParams[5].channelSetting = 48;
    channelParams[7].channelSetting = 256;
    channelParams[8].channelSetting = 16;
    channelParams[9].channelSetting = 100;
    channelParams[13].channelSetting = 128;
    channelParams[14].channelSetting = 0;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp15(void) {}

/* Steps the selected channel table entry down by 1 over 0..8. */
void x3_effectTestStepDownMaxEight(void) {
    x3_cyclicValueStepDown(x3_channelTableSelectedRecordGet() + 4, 1, 0, 8);
}

/* Steps the selected channel table entry up by 1 over 0..8. */
void x3_effectTestStepUpMaxEight(void) {
    x3_cyclicValueStepUp(x3_channelTableSelectedRecordGet() + 4, 1, 0, 8);
}

/* Formats the bank 3 offset with gEffectTestFormatInt into the text buffer of the table set. */
void x3_effectTestMosaicMaskText(void) {
    sprintf(x3_gEffectTestTableSetView->textBuffer, x3_gEffectTestFormatInt,
            x3_gEffectTestMosaicMasks[gEffectTestMosaicMaskSelector[0]]);
}

extern ChannelParams x3_gEffectTestChannelParams16[];
void x3_effectTestSeedPage16(void);

/* Seeds channel table gEffectTestChannelParams16 (gEffectTestChannelEnable[16]); called by
 * effectTestChannelsInit. */
void x3_effectTestSeedPage16(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams16;
    channelParams[1].channelSetting = 0;
    channelParams[2].channelSetting = 0;
    channelParams[6].channelSetting = 128;
    channelParams[7].channelSetting = 128;
    channelParams[8].channelSetting = 128;
    channelParams[0].channelSetting = 0xFFFF;
    channelParams[3].channelSetting = 256;
    channelParams[4].channelSetting = 224;
    channelParams[5].channelSetting = 2;
    channelParams[9].channelSetting = 128;
    channelParams[10].channelSetting = 0;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp16(void) {}

extern ChannelParams x3_gEffectTestChannelParams17[];
void x3_effectTestSeedPage17(void);

/* Seeds channel table gEffectTestChannelParams17 (gEffectTestChannelEnable[17]);
 * called by effectTestChannelsInit. */
void x3_effectTestSeedPage17(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams17;
    channelParams[0].channelSetting = 0xFFFF;
    channelParams[3].channelSetting = 512;
    channelParams[4].channelSetting = 448;
    channelParams[1].channelSetting = 0;
    channelParams[2].channelSetting = 0;
    channelParams[5].channelSetting = 255;
    channelParams[6].channelSetting = 255;
    channelParams[7].channelSetting = 255;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp17(void) {}

/* Clears the settings of gEffectTestChannelsResetD; entry 2 gets 0x80 instead. */
void x3_effectTestResetPageD(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelsResetD;
    s32 clearedSetting;
    clearedSetting = 0;
    channelParams[2].channelSetting = 0x80;
    channelParams[4].channelSetting = clearedSetting;
    do {
        channelParams[0].channelSetting = clearedSetting;
        channelParams[1].channelSetting = clearedSetting;
    } while (0);
    channelParams[3].channelSetting = clearedSetting;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp18(void) {}

extern ChannelParams x3_gEffectTestChannelParams19[];
void x3_effectTestSeedPage19(void);

/* Seeds channel table gEffectTestChannelParams19 (gEffectTestChannelEnable[19]);
 * called by effectTestChannelsInit. */
void x3_effectTestSeedPage19(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams19;
    channelParams[0].channelSetting = 0;
    channelParams[1].channelSetting = 0x40;
    channelParams[2].channelSetting = 0;
    channelParams[3].channelSetting = 0;
    channelParams[4].channelSetting = 0;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp19(void) {}

/* Steps the selected channel table entry down by 1 over 0..3. */
void x3_effectTestStepDownMaxThree(void) {
    x3_cyclicValueStepDown(x3_channelTableSelectedRecordGet() + 4, 1, 0, 3);
}

/* Steps the selected channel table entry up by 1 over 0..3. */
void x3_effectTestStepUpMaxThree(void) {
    x3_cyclicValueStepUp(x3_channelTableSelectedRecordGet() + 4, 1, 0, 3);
}

/* Formats the bank 4 offset string picked by gEffectTestBankFourSelector into the text buffer of the table set. */
void x3_effectTestBankFourText(void) {
    sprintf(x3_gEffectTestTableSetView->textBuffer, "%s", x3_gEffectTestBankFourItems[gEffectTestBankFourSelector[0]]);
}

/* Clears the first three settings of gEffectTestChannelsResetE. */
void x3_effectTestResetPageE(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelsResetE;
    channelParams[0].channelSetting = 0;
    channelParams[1].channelSetting = 0;
    channelParams[2].channelSetting = 0;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp20(void) {}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp21(void) {}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp22(void) {}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp23(void) {}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp24(void) {}

extern ChannelParams x3_gEffectTestChannelParams23[];
extern s32 x3_gEffectTestChannelExtra23[];
void x3_effectTestSeedPage23(void);

/* Seeds channel table gEffectTestChannelParams23 (gEffectTestChannelEnable[23]); index 14
 * holds the table address gEffectTestChannelExtra23; called by effectTestChannelsInit. */
void x3_effectTestSeedPage23(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams23;
    channelParams[30].channelSetting = 44;
    channelParams[0].channelSetting = 0;
    channelParams[1].channelSetting = 0;
    channelParams[2].channelSetting = 0;
    channelParams[3].channelSetting = 0;
    channelParams[4].channelSetting = 0;
    channelParams[5].channelSetting = 0;
    channelParams[6].channelSetting = 0;
    channelParams[7].channelSetting = 0;
    channelParams[8].channelSetting = 0;
    channelParams[9].channelSetting = 0;
    channelParams[10].channelSetting = 0;
    channelParams[11].channelSetting = 0;
    channelParams[12].channelSetting = 0;
    channelParams[13].channelSetting = 0;
    channelParams[15].channelSetting = 0;
    channelParams[16].channelSetting = 0;
    channelParams[17].channelSetting = 0;
    channelParams[18].channelSetting = 0;
    channelParams[19].channelSetting = 0;
    channelParams[20].channelSetting = 0;
    channelParams[21].channelSetting = 0;
    channelParams[22].channelSetting = 0;
    channelParams[23].channelSetting = 0;
    channelParams[24].channelSetting = 0;
    channelParams[25].channelSetting = 0;
    channelParams[26].channelSetting = 0;
    channelParams[27].channelSetting = 0;
    channelParams[28].channelSetting = 0;
    channelParams[29].channelSetting = 0;
    channelParams[14].channelSetting = x3_gEffectTestChannelExtra23;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp25(void) {}

extern ChannelParams x3_gEffectTestChannelParams24[];
extern s32 x3_gEffectTestChannelExtra24[];
void x3_effectTestSeedPage24(void);

/* Seeds channel table gEffectTestChannelParams24 (gEffectTestChannelEnable[24]); index 14
 * holds the address of gEffectTestChannelExtra24; called by effectTestChannelsInit. */
void x3_effectTestSeedPage24(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams24;
    channelParams[30].channelSetting = 45;
    channelParams[0].channelSetting = 0;
    channelParams[1].channelSetting = 0;
    channelParams[2].channelSetting = 0;
    channelParams[3].channelSetting = 0;
    channelParams[4].channelSetting = 0;
    channelParams[5].channelSetting = 0;
    channelParams[6].channelSetting = 0;
    channelParams[7].channelSetting = 0;
    channelParams[8].channelSetting = 0;
    channelParams[9].channelSetting = 0;
    channelParams[10].channelSetting = 0;
    channelParams[11].channelSetting = 0;
    channelParams[12].channelSetting = 0;
    channelParams[13].channelSetting = 0;
    channelParams[15].channelSetting = 0;
    channelParams[16].channelSetting = 0;
    channelParams[17].channelSetting = 0;
    channelParams[18].channelSetting = 0;
    channelParams[19].channelSetting = 0;
    channelParams[20].channelSetting = 0;
    channelParams[21].channelSetting = 0;
    channelParams[22].channelSetting = 0;
    channelParams[23].channelSetting = 0;
    channelParams[24].channelSetting = 0;
    channelParams[25].channelSetting = 0;
    channelParams[26].channelSetting = 0;
    channelParams[27].channelSetting = 0;
    channelParams[28].channelSetting = 0;
    channelParams[29].channelSetting = 0;
    channelParams[14].channelSetting = x3_gEffectTestChannelExtra24;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp26(void) {}

extern ChannelParams x3_gEffectTestChannelParams25[];
extern s32 x3_gEffectTestChannelExtra25[];
void x3_effectTestSeedPage25(void);

/* Seeds channel table gEffectTestChannelParams25 (gEffectTestChannelEnable[25]); index 14
 * holds the address of gEffectTestChannelExtra25; called by effectTestChannelsInit. */
void x3_effectTestSeedPage25(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams25;
    channelParams[30].channelSetting = 46;
    channelParams[0].channelSetting = 0;
    channelParams[1].channelSetting = 0;
    channelParams[2].channelSetting = 0;
    channelParams[3].channelSetting = 0;
    channelParams[4].channelSetting = 0;
    channelParams[5].channelSetting = 0;
    channelParams[6].channelSetting = 0;
    channelParams[7].channelSetting = 0;
    channelParams[8].channelSetting = 0;
    channelParams[9].channelSetting = 0;
    channelParams[10].channelSetting = 0;
    channelParams[11].channelSetting = 0;
    channelParams[12].channelSetting = 0;
    channelParams[13].channelSetting = 0;
    channelParams[15].channelSetting = 0;
    channelParams[16].channelSetting = 0;
    channelParams[17].channelSetting = 0;
    channelParams[18].channelSetting = 0;
    channelParams[19].channelSetting = 0;
    channelParams[20].channelSetting = 0;
    channelParams[21].channelSetting = 0;
    channelParams[22].channelSetting = 0;
    channelParams[23].channelSetting = 0;
    channelParams[24].channelSetting = 0;
    channelParams[25].channelSetting = 0;
    channelParams[26].channelSetting = 0;
    channelParams[27].channelSetting = 0;
    channelParams[28].channelSetting = 0;
    channelParams[29].channelSetting = 0;
    channelParams[14].channelSetting = x3_gEffectTestChannelExtra25;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp27(void) {}

extern ChannelParams x3_gEffectTestChannelParams26[];
extern s32 x3_gEffectTestChannelExtra26[];
void x3_effectTestSeedPage26(void);

/* Seeds channel table gEffectTestChannelParams26 (gEffectTestChannelEnable[26]); index 14
 * holds the address of gEffectTestChannelExtra26; called by effectTestChannelsInit. */
void x3_effectTestSeedPage26(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams26;
    channelParams[14].channelSetting = x3_gEffectTestChannelExtra26;
    channelParams[0].channelSetting = 0;
    channelParams[1].channelSetting = 0;
    channelParams[2].channelSetting = 0;
    channelParams[3].channelSetting = 0;
    channelParams[4].channelSetting = 0;
    channelParams[5].channelSetting = 0;
    channelParams[6].channelSetting = 0;
    channelParams[7].channelSetting = 0;
    channelParams[8].channelSetting = 0;
    channelParams[9].channelSetting = 0;
    channelParams[10].channelSetting = 0;
    channelParams[11].channelSetting = 0;
    channelParams[12].channelSetting = 0;
    channelParams[13].channelSetting = 0;
    channelParams[15].channelSetting = 0;
    channelParams[16].channelSetting = 0;
    channelParams[17].channelSetting = 0;
    channelParams[18].channelSetting = 0;
    channelParams[19].channelSetting = 0;
    channelParams[20].channelSetting = 0;
    channelParams[21].channelSetting = 0;
    channelParams[22].channelSetting = 0;
    channelParams[23].channelSetting = 0;
    channelParams[24].channelSetting = 0;
    channelParams[25].channelSetting = 0;
    channelParams[26].channelSetting = 0;
    channelParams[27].channelSetting = 0;
    channelParams[28].channelSetting = 0;
    channelParams[29].channelSetting = 0;
    channelParams[30].channelSetting = 47;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp28(void) {}

extern ChannelParams x3_gEffectTestChannelParams27[];
extern s32 x3_gEffectTestChannelExtra27[];
void x3_effectTestSeedPage27(void);

/* Seeds channel table gEffectTestChannelParams27 (gEffectTestChannelEnable[27]); index 14
 * holds the address of gEffectTestChannelExtra27; called by effectTestChannelsInit. */
void x3_effectTestSeedPage27(void) {
    ChannelParams *channelParams = x3_gEffectTestChannelParams27;
    channelParams[14].channelSetting = x3_gEffectTestChannelExtra27;
    channelParams[0].channelSetting = 0;
    channelParams[1].channelSetting = 0;
    channelParams[2].channelSetting = 0;
    channelParams[3].channelSetting = 0;
    channelParams[4].channelSetting = 0;
    channelParams[5].channelSetting = 0;
    channelParams[6].channelSetting = 0;
    channelParams[7].channelSetting = 0;
    channelParams[8].channelSetting = 0;
    channelParams[9].channelSetting = 0;
    channelParams[10].channelSetting = 0;
    channelParams[11].channelSetting = 0;
    channelParams[12].channelSetting = 0;
    channelParams[13].channelSetting = 0;
    channelParams[15].channelSetting = 0;
    channelParams[16].channelSetting = 0;
    channelParams[17].channelSetting = 0;
    channelParams[18].channelSetting = 0;
    channelParams[19].channelSetting = 0;
    channelParams[20].channelSetting = 0;
    channelParams[21].channelSetting = 0;
    channelParams[22].channelSetting = 0;
    channelParams[23].channelSetting = 0;
    channelParams[24].channelSetting = 0;
    channelParams[25].channelSetting = 0;
    channelParams[26].channelSetting = 0;
    channelParams[27].channelSetting = 0;
    channelParams[28].channelSetting = 0;
    channelParams[29].channelSetting = 0;
    channelParams[30].channelSetting = 48;
}

/* Empty callback; intentionally does nothing. */
void x3_effectTestNoOp29(void) {}

/* Steps the selected channel table entry down by 1 over 0..12. */
void x3_effectTestStepDownMaxTwelve(void) {
    x3_cyclicValueStepDown(x3_channelTableSelectedRecordGet() + 4, 1, 0, 0xC);
}

/* Steps the selected channel table entry up by 1 over 0..12. */
void x3_effectTestStepUpMaxTwelve(void) {
    x3_cyclicValueStepUp(x3_channelTableSelectedRecordGet() + 4, 1, 0, 0xC);
}

/* Debug menu texts read by no code of this file, in address order. */
/* JP: Ｂ　　　　　：
 * EN: B: */
const char x3_gEffectTestLabelBlue[16] = "\xa3"
                                      "\xc2"
                                      "\xa1"
                                      "\xa1"
                                      "\xa1"
                                      "\xa1"
                                      "\xa1"
                                      "\xa1"
                                      "\xa1"
                                      "\xa1"
                                      "\xa1"
                                      "\xa1"
                                      "\xa1"
                                      "\xa7"
                                      "";

/* JP: Ｇ　　　　　：
 * EN: G: */
const char x3_gEffectTestLabelGreen[16] = "\xa3"
                                       "\xc7"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa7"
                                       "";

/* JP: Ｒ　　　　　：
 * EN: R: */
const char x3_gEffectTestLabelRed[16] = "\xa3"
                                     "\xd2"
                                     "\xa1"
                                     "\xa1"
                                     "\xa1"
                                     "\xa1"
                                     "\xa1"
                                     "\xa1"
                                     "\xa1"
                                     "\xa1"
                                     "\xa1"
                                     "\xa1"
                                     "\xa1"
                                     "\xa7"
                                     "";

/* JP: クリアカラー
 * EN: Clear colour */
const char x3_gEffectTestLabelClearColour[16] = "\xa5"
                                             "\xaf"
                                             "\xa5"
                                             "\xea"
                                             "\xa5"
                                             "\xa2"
                                             "\xa5"
                                             "\xab"
                                             "\xa5"
                                             "\xe9"
                                             "\xa1"
                                             "\xbc"
                                             "";

/* JP: Ｙ１　　　　：
 * EN: Y1: */
const char x3_gEffectTestLabelScissorEndY[16] = "\xa3"
                                             "\xd9"
                                             "\xa3"
                                             "\xb1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa7"
                                             "";

/* JP: Ｘ１　　　　：
 * EN: X1: */
const char x3_gEffectTestLabelScissorEndX[16] = "\xa3"
                                             "\xd8"
                                             "\xa3"
                                             "\xb1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa7"
                                             "";

/* JP: Ｙ０　　　　：
 * EN: Y0: */
const char x3_gEffectTestLabelScissorStartY[16] = "\xa3"
                                               "\xd9"
                                               "\xa3"
                                               "\xb0"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa7"
                                               "";

/* JP: Ｘ０　　　　：
 * EN: X0: */
const char x3_gEffectTestLabelScissorStartX[16] = "\xa3"
                                               "\xd8"
                                               "\xa3"
                                               "\xb0"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa7"
                                               "";

/* JP: シザリング
 * EN: Scissoring */
const char x3_gEffectTestLabelScissoring[16] = "\xa5"
                                            "\xb7"
                                            "\xa5"
                                            "\xb6"
                                            "\xa5"
                                            "\xea"
                                            "\xa5"
                                            "\xf3"
                                            "\xa5"
                                            "\xb0"
                                            "";

/* JP: 出力
 * EN: Output */
const char x3_gEffectTestLabelOutput[8] = "\xbd"
                                       "\xd0"
                                       "\xce"
                                       "\xcf"
                                       "";

/* JP: リセット
 * EN: Reset */
const char x3_gEffectTestLabelReset[16] = "\xa5"
                                       "\xea"
                                       "\xa5"
                                       "\xbb"
                                       "\xa5"
                                       "\xc3"
                                       "\xa5"
                                       "\xc8"
                                       "";

/* JP: Ｙ方向　　　：
 * EN: Y direction: */
const char x3_gEffectTestLabelYDirection[16] = "\xa3"
                                            "\xd9"
                                            "\xca"
                                            "\xfd"
                                            "\xb8"
                                            "\xfe"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa7"
                                            "";

/* JP: Ｘ方向　　　：
 * EN: X direction: */
const char x3_gEffectTestLabelXDirection[16] = "\xa3"
                                            "\xd8"
                                            "\xca"
                                            "\xfd"
                                            "\xb8"
                                            "\xfe"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa7"
                                            "";

/* JP: 拡大率　↓　：
 * EN: Zoom rate down: */
const char x3_gEffectTestLabelZoomDown[16] = "\xb3"
                                          "\xc8"
                                          "\xc2"
                                          "\xe7"
                                          "\xce"
                                          "\xa8"
                                          "\xa1"
                                          "\xa1"
                                          "\xa2"
                                          "\xad"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa7"
                                          "";

/* JP: 拡大率　↑　：
 * EN: Zoom rate up: */
const char x3_gEffectTestLabelZoomUp[16] = "\xb3"
                                        "\xc8"
                                        "\xc2"
                                        "\xe7"
                                        "\xce"
                                        "\xa8"
                                        "\xa1"
                                        "\xa1"
                                        "\xa2"
                                        "\xac"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa7"
                                        "";

/* JP: 拡大率　→　：
 * EN: Zoom rate right: */
const char x3_gEffectTestLabelZoomRight[16] = "\xb3"
                                           "\xc8"
                                           "\xc2"
                                           "\xe7"
                                           "\xce"
                                           "\xa8"
                                           "\xa1"
                                           "\xa1"
                                           "\xa2"
                                           "\xaa"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: 拡大率　←　：
 * EN: Zoom rate left: */
const char x3_gEffectTestLabelZoomLeft[16] = "\xb3"
                                          "\xc8"
                                          "\xc2"
                                          "\xe7"
                                          "\xce"
                                          "\xa8"
                                          "\xa1"
                                          "\xa1"
                                          "\xa2"
                                          "\xab"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa7"
                                          "";

/* JP: ブレンド　　：
 * EN: Blend: */
const char x3_gEffectTestLabelBlend[16] = "\xa5"
                                       "\xd6"
                                       "\xa5"
                                       "\xec"
                                       "\xa5"
                                       "\xf3"
                                       "\xa5"
                                       "\xc9"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa7"
                                       "";

/* JP: α　　　　　：
 * EN: Alpha: */
const char x3_gEffectTestLabelAlpha[16] = "\xa6"
                                       "\xc1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa7"
                                       "";

/* JP: ブラー
 * EN: Blur */
const char x3_gEffectTestLabelBlurHeading[8] = "\xa5"
                                            "\xd6"
                                            "\xa5"
                                            "\xe9"
                                            "\xa1"
                                            "\xbc"
                                            "";

/* JP: ブラー　　　：
 * EN: Blur: */
const char x3_gEffectTestLabelBlurAmount[16] = "\xa5"
                                            "\xd6"
                                            "\xa5"
                                            "\xe9"
                                            "\xa1"
                                            "\xbc"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa7"
                                            "";

/* JP: 間隔　　　　：
 * EN: Interval: */
const char x3_gEffectTestLabelInterval[16] = "\xb4"
                                          "\xd6"
                                          "\xb3"
                                          "\xd6"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa7"
                                          "";

/* JP: Ｙ位置　　　：
 * EN: Y position: */
const char x3_gEffectTestLabelYPosition[16] = "\xa3"
                                           "\xd9"
                                           "\xb0"
                                           "\xcc"
                                           "\xc3"
                                           "\xd6"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: Ｘ位置　　　：
 * EN: X position: */
const char x3_gEffectTestLabelXPosition[16] = "\xa3"
                                           "\xd8"
                                           "\xb0"
                                           "\xcc"
                                           "\xc3"
                                           "\xd6"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: Ｚ　　　　　：
 * EN: Z: */
const char x3_gEffectTestLabelZ[16] = "\xa3"
                                   "\xda"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa7"
                                   "";

/* JP: 波状ブラー
 * EN: Wave blur */
const char x3_gEffectTestLabelWaveBlur[16] = "\xc7"
                                          "\xc8"
                                          "\xbe"
                                          "\xf5"
                                          "\xa5"
                                          "\xd6"
                                          "\xa5"
                                          "\xe9"
                                          "\xa1"
                                          "\xbc"
                                          "";

/* JP: ずらし幅　　：
 * EN: Shift width: */
const char x3_gEffectTestLabelShiftWidth[16] = "\xa4"
                                            "\xba"
                                            "\xa4"
                                            "\xe9"
                                            "\xa4"
                                            "\xb7"
                                            "\xc9"
                                            "\xfd"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa7"
                                            "";

/* JP: 分割数　　　：
 * EN: Split count: */
const char x3_gEffectTestLabelSplitCount[16] = "\xca"
                                            "\xac"
                                            "\xb3"
                                            "\xe4"
                                            "\xbf"
                                            "\xf4"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa7"
                                            "";

/* JP: サイズ　　　：
 * EN: Size: */
const char x3_gEffectTestLabelSize[16] = "\xa5"
                                      "\xb5"
                                      "\xa5"
                                      "\xa4"
                                      "\xa5"
                                      "\xba"
                                      "\xa1"
                                      "\xa1"
                                      "\xa1"
                                      "\xa1"
                                      "\xa1"
                                      "\xa1"
                                      "\xa1"
                                      "\xa7"
                                      "";

/* JP: 波状ブラー２
 * EN: Wave blur 2 */
const char x3_gEffectTestLabelWaveBlurSecond[16] = "\xc7"
                                                "\xc8"
                                                "\xbe"
                                                "\xf5"
                                                "\xa5"
                                                "\xd6"
                                                "\xa5"
                                                "\xe9"
                                                "\xa1"
                                                "\xbc"
                                                "\xa3"
                                                "\xb2"
                                                "";

/* JP: Ｙ速度　　　：
 * EN: Y speed: */
const char x3_gEffectTestLabelYSpeed[16] = "\xa3"
                                        "\xd9"
                                        "\xc2"
                                        "\xae"
                                        "\xc5"
                                        "\xd9"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa7"
                                        "";

/* JP: Ｘ速度　　　：
 * EN: X speed: */
const char x3_gEffectTestLabelXSpeed[16] = "\xa3"
                                        "\xd8"
                                        "\xc2"
                                        "\xae"
                                        "\xc5"
                                        "\xd9"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa7"
                                        "";

/* JP: 波長　　　　：
 * EN: Wavelength: */
const char x3_gEffectTestLabelWavelength[16] = "\xc7"
                                            "\xc8"
                                            "\xc4"
                                            "\xb9"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa7"
                                            "";

/* JP: 歪曲
 * EN: Distortion */
const char x3_gEffectTestLabelDistortion[8] = "\xcf"
                                           "\xc4"
                                           "\xb6"
                                           "\xca"
                                           "";

/* JP: 振幅　　　　：
 * EN: Amplitude: */
const char x3_gEffectTestLabelAmplitude[16] = "\xbf"
                                           "\xb6"
                                           "\xc9"
                                           "\xfd"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: うねり
 * EN: Undulation */
const char x3_gEffectTestLabelUndulation[8] = "\xa4"
                                           "\xa6"
                                           "\xa4"
                                           "\xcd"
                                           "\xa4"
                                           "\xea"
                                           "";

/* JP: Ｙ波長　　　：
 * EN: Y wavelength: */
const char x3_gEffectTestLabelYWavelength[16] = "\xa3"
                                             "\xd9"
                                             "\xc7"
                                             "\xc8"
                                             "\xc4"
                                             "\xb9"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa7"
                                             "";

/* JP: Ｙ振幅　　　：
 * EN: Y amplitude: */
const char x3_gEffectTestLabelYAmplitude[16] = "\xa3"
                                            "\xd9"
                                            "\xbf"
                                            "\xb6"
                                            "\xc9"
                                            "\xfd"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa7"
                                            "";

/* JP: Ｘ波長　　　：
 * EN: X wavelength: */
const char x3_gEffectTestLabelXWavelength[16] = "\xa3"
                                             "\xd8"
                                             "\xc7"
                                             "\xc8"
                                             "\xc4"
                                             "\xb9"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa7"
                                             "";

/* JP: Ｘ振幅　　　：
 * EN: X amplitude: */
const char x3_gEffectTestLabelXAmplitude[16] = "\xa3"
                                            "\xd8"
                                            "\xbf"
                                            "\xb6"
                                            "\xc9"
                                            "\xfd"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa7"
                                            "";

/* JP: うねり２
 * EN: Undulation 2 */
const char x3_gEffectTestLabelUndulationSecond[16] = "\xa4"
                                                  "\xa6"
                                                  "\xa4"
                                                  "\xcd"
                                                  "\xa4"
                                                  "\xea"
                                                  "\xa3"
                                                  "\xb2"
                                                  "";

/* JP: 速度　　　　：
 * EN: Speed: */
const char x3_gEffectTestLabelSpeed[16] = "\xc2"
                                       "\xae"
                                       "\xc5"
                                       "\xd9"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa7"
                                       "";

/* JP: Ｙサイズ　　：
 * EN: Y size: */
const char x3_gEffectTestLabelYSize[16] = "\xa3"
                                       "\xd9"
                                       "\xa5"
                                       "\xb5"
                                       "\xa5"
                                       "\xa4"
                                       "\xa5"
                                       "\xba"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa7"
                                       "";

/* JP: Ｘサイズ　　：
 * EN: X size: */
const char x3_gEffectTestLabelXSize[16] = "\xa3"
                                       "\xd8"
                                       "\xa5"
                                       "\xb5"
                                       "\xa5"
                                       "\xa4"
                                       "\xa5"
                                       "\xba"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa7"
                                       "";

/* JP: 波紋 (SCR指定)
 * EN: Ripple (set by the SCR script) */
const char x3_gEffectTestLabelRipple[16] = "\xc7"
                                        "\xc8"
                                        "\xcc"
                                        "\xe6"
                                        " (SCR\xbb"
                                        "\xd8"
                                        "\xc4"
                                        "\xea"
                                        ")";

/* JP: 波紋２ (SCR指定)
 * EN: Ripple 2 (set by the SCR script) */
const char x3_gEffectTestLabelRippleSecondSpecText[24] = "\xc7"
                                                      "\xc8"
                                                      "\xcc"
                                                      "\xe6"
                                                      "\xa3"
                                                      "\xb2"
                                                      " (SCR\xbb"
                                                      "\xd8"
                                                      "\xc4"
                                                      "\xea"
                                                      ")";

/* JP: フロント　　：
 * EN: Front: */
const char x3_gEffectTestLabelFrontText[16] = "\xa5"
                                           "\xd5"
                                           "\xa5"
                                           "\xed"
                                           "\xa5"
                                           "\xf3"
                                           "\xa5"
                                           "\xc8"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: 回数　　　　：
 * EN: Count: */
const char x3_gEffectTestLabelCountText[16] = "\xb2"
                                           "\xf3"
                                           "\xbf"
                                           "\xf4"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: 被写界深度
 * EN: Depth of field */
const char x3_gEffectTestLabelDepthOfFieldText[16] = "\xc8"
                                                  "\xef"
                                                  "\xbc"
                                                  "\xcc"
                                                  "\xb3"
                                                  "\xa6"
                                                  "\xbf"
                                                  "\xbc"
                                                  "\xc5"
                                                  "\xd9"
                                                  "";

/* JP: 被写界深度２
 * EN: Depth of field 2 */
const char x3_gEffectTestLabelDepthOfFieldSecondText[16] = "\xc8"
                                                        "\xef"
                                                        "\xbc"
                                                        "\xcc"
                                                        "\xb3"
                                                        "\xa6"
                                                        "\xbf"
                                                        "\xbc"
                                                        "\xc5"
                                                        "\xd9"
                                                        "\xa3"
                                                        "\xb2"
                                                        "";

/* JP: 減光色　一括：
 * EN: Dimming colour, all: */
const char x3_gEffectTestLabelDimColorAllText[16] = "\xb8"
                                                 "\xba"
                                                 "\xb8"
                                                 "\xf7"
                                                 "\xbf"
                                                 "\xa7"
                                                 "\xa1"
                                                 "\xa1"
                                                 "\xb0"
                                                 "\xec"
                                                 "\xb3"
                                                 "\xe7"
                                                 "\xa1"
                                                 "\xa7"
                                                 "";

/* JP: 減光色　Ｂ　：
 * EN: Dimming colour B: */
const char x3_gEffectTestLabelDimColorBText[16] = "\xb8"
                                               "\xba"
                                               "\xb8"
                                               "\xf7"
                                               "\xbf"
                                               "\xa7"
                                               "\xa1"
                                               "\xa1"
                                               "\xa3"
                                               "\xc2"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa7"
                                               "";

/* JP: 減光色　Ｇ　：
 * EN: Dimming colour G: */
const char x3_gEffectTestLabelDimColorGText[16] = "\xb8"
                                               "\xba"
                                               "\xb8"
                                               "\xf7"
                                               "\xbf"
                                               "\xa7"
                                               "\xa1"
                                               "\xa1"
                                               "\xa3"
                                               "\xc7"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa7"
                                               "";

/* JP: 減光色　Ｒ　：
 * EN: Dimming colour R: */
const char x3_gEffectTestLabelDimColorRText[16] = "\xb8"
                                               "\xba"
                                               "\xb8"
                                               "\xf7"
                                               "\xbf"
                                               "\xa7"
                                               "\xa1"
                                               "\xa1"
                                               "\xa3"
                                               "\xd2"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa7"
                                               "";

/* JP: スペキュラー
 * EN: Specular */
const char x3_gEffectTestLabelSpecularText[16] = "\xa5"
                                              "\xb9"
                                              "\xa5"
                                              "\xda"
                                              "\xa5"
                                              "\xad"
                                              "\xa5"
                                              "\xe5"
                                              "\xa5"
                                              "\xe9"
                                              "\xa1"
                                              "\xbc"
                                              "";

/* JP: ブレンド　：
 * EN: Blend: */
const char x3_gEffectTestLabelBlendText[16] = "\xa5"
                                           "\xd6"
                                           "\xa5"
                                           "\xec"
                                           "\xa5"
                                           "\xf3"
                                           "\xa5"
                                           "\xc9"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: α　　　　：
 * EN: Alpha: */
const char x3_gEffectTestLabelAlphaText[16] = "\xa6"
                                           "\xc1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: Ｂ　　　　：
 * EN: B: */
const char x3_gEffectTestLabelBlueText[16] = "\xa3"
                                          "\xc2"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa7"
                                          "";

/* JP: Ｇ　　　　：
 * EN: G: */
const char x3_gEffectTestLabelGreenText[16] = "\xa3"
                                           "\xc7"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: Ｒ　　　　：
 * EN: R: */
const char x3_gEffectTestLabelRedText[16] = "\xa3"
                                         "\xd2"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa7"
                                         "";

/* JP: 個数　　　：
 * EN: Count: */
const char x3_gEffectTestLabelQuantityText[16] = "\xb8"
                                              "\xc4"
                                              "\xbf"
                                              "\xf4"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa7"
                                              "";

/* JP: Ｙサイズ　：
 * EN: Y size: */
const char x3_gEffectTestLabelYSizeText[16] = "\xa3"
                                           "\xd9"
                                           "\xa5"
                                           "\xb5"
                                           "\xa5"
                                           "\xa4"
                                           "\xa5"
                                           "\xba"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: Ｘサイズ　：
 * EN: X size: */
const char x3_gEffectTestLabelXSizeText[16] = "\xa3"
                                           "\xd8"
                                           "\xa5"
                                           "\xb5"
                                           "\xa5"
                                           "\xa4"
                                           "\xa5"
                                           "\xba"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: タイプ　　：
 * EN: Type: */
const char x3_gEffectTestLabelTypeText[16] = "\xa5"
                                          "\xbf"
                                          "\xa5"
                                          "\xa4"
                                          "\xa5"
                                          "\xd7"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa7"
                                          "";

/* JP: Ｙ位置　　：
 * EN: Y position: */
const char x3_gEffectTestLabelYPositionText[16] = "\xa3"
                                               "\xd9"
                                               "\xb0"
                                               "\xcc"
                                               "\xc3"
                                               "\xd6"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa7"
                                               "";

/* JP: Ｘ位置　　：
 * EN: X position: */
const char x3_gEffectTestLabelXPositionText[16] = "\xa3"
                                               "\xd8"
                                               "\xb0"
                                               "\xcc"
                                               "\xc3"
                                               "\xd6"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa7"
                                               "";

/* JP: Ｚ　　　　：
 * EN: Z: */
const char x3_gEffectTestLabelZText[16] = "\xa3"
                                       "\xda"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa7"
                                       "";

/* JP: ノイズ (SCR指定)
 * EN: Noise (set by the SCR script) */
const char x3_gEffectTestLabelNoiseSpecText[24] = "\xa5"
                                               "\xce"
                                               "\xa5"
                                               "\xa4"
                                               "\xa5"
                                               "\xba"
                                               " (SCR\xbb"
                                               "\xd8"
                                               "\xc4"
                                               "\xea"
                                               ")";

/* JP: 四角
 * EN: Square */
const char x3_gEffectTestLabelSquareText[8] = "\xbb"
                                           "\xcd"
                                           "\xb3"
                                           "\xd1"
                                           "";

/* JP: 全体
 * EN: Whole */
const char x3_gEffectTestLabelWholeText[8] = "\xc1"
                                          "\xb4"
                                          "\xc2"
                                          "\xce"
                                          "";

/* JP: 発生率（％）：
 * EN: Occurrence rate (%): */
const char x3_gEffectTestLabelOccurrenceRateText[16] = "\xc8"
                                                    "\xaf"
                                                    "\xc0"
                                                    "\xb8"
                                                    "\xce"
                                                    "\xa8"
                                                    "\xa1"
                                                    "\xca"
                                                    "\xa1"
                                                    "\xf3"
                                                    "\xa1"
                                                    "\xcb"
                                                    "\xa1"
                                                    "\xa7"
                                                    "";

/* JP: 幅　　　　　：
 * EN: Width: */
const char x3_gEffectTestLabelWidthText[16] = "\xc9"
                                           "\xfd"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: タイプ　　　：
 * EN: Type: */
const char x3_gEffectTestLabelNoiseTypeText[16] = "\xa5"
                                               "\xbf"
                                               "\xa5"
                                               "\xa4"
                                               "\xa5"
                                               "\xd7"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa7"
                                               "";

/* JP: ノイズ２
 * EN: Noise 2 */
const char x3_gEffectTestLabelNoiseSecondText[16] = "\xa5"
                                                 "\xce"
                                                 "\xa5"
                                                 "\xa4"
                                                 "\xa5"
                                                 "\xba"
                                                 "\xa3"
                                                 "\xb2"
                                                 "";

/* JP: 縦ずれ
 * EN: Vertical shift */
const char x3_gEffectTestLabelVerticalShiftText[8] = "\xbd"
                                                  "\xc4"
                                                  "\xa4"
                                                  "\xba"
                                                  "\xa4"
                                                  "\xec"
                                                  "";

/* JP: 横ずれ
 * EN: Horizontal shift */
const char x3_gEffectTestLabelHorizontalShiftText[8] = "\xb2"
                                                    "\xa3"
                                                    "\xa4"
                                                    "\xba"
                                                    "\xa4"
                                                    "\xec"
                                                    "";

/* JP: ずらし率　　：
 * EN: Shift rate: */
const char x3_gEffectTestLabelShiftRateText[16] = "\xa4"
                                               "\xba"
                                               "\xa4"
                                               "\xe9"
                                               "\xa4"
                                               "\xb7"
                                               "\xce"
                                               "\xa8"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa7"
                                               "";

/* JP: 歪み率　　　：
 * EN: Distortion rate: */
const char x3_gEffectTestLabelDistortionRateText[16] = "\xcf"
                                                    "\xc4"
                                                    "\xa4"
                                                    "\xdf"
                                                    "\xce"
                                                    "\xa8"
                                                    "\xa1"
                                                    "\xa1"
                                                    "\xa1"
                                                    "\xa1"
                                                    "\xa1"
                                                    "\xa1"
                                                    "\xa1"
                                                    "\xa7"
                                                    "";

/* JP: トーラス (SCR指定)
 * EN: Torus (set by the SCR script) */
const char x3_gEffectTestLabelTorusSpecText[24] = "\xa5"
                                               "\xc8"
                                               "\xa1"
                                               "\xbc"
                                               "\xa5"
                                               "\xe9"
                                               "\xa5"
                                               "\xb9"
                                               " (SCR\xbb"
                                               "\xd8"
                                               "\xc4"
                                               "\xea"
                                               ")";

/* JP: 拡張　　　：
 * EN: Expansion: */
const char x3_gEffectTestLabelExpandText[16] = "\xb3"
                                            "\xc8"
                                            "\xc4"
                                            "\xa5"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa7"
                                            "";

/* JP: ブラー　　：
 * EN: Blur: */
const char x3_gEffectTestLabelBlurText[16] = "\xa5"
                                          "\xd6"
                                          "\xa5"
                                          "\xe9"
                                          "\xa1"
                                          "\xbc"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa7"
                                          "";

/* JP: 屈曲率　　：
 * EN: Bend rate: */
const char x3_gEffectTestLabelBendRateText[16] = "\xb6"
                                              "\xfe"
                                              "\xb6"
                                              "\xca"
                                              "\xce"
                                              "\xa8"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa7"
                                              "";

/* JP: 屈曲
 * EN: Bend */
const char x3_gEffectTestLabelBendText[8] = "\xb6"
                                         "\xfe"
                                         "\xb6"
                                         "\xca"
                                         "";

/* JP: 寿命　　　　：
 * EN: Lifetime: */
const char x3_gEffectTestLabelLifeText[16] = "\xbc"
                                          "\xf7"
                                          "\xcc"
                                          "\xbf"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa7"
                                          "";

/* JP: 範囲　　　　：
 * EN: Range: */
const char x3_gEffectTestLabelRangeText[16] = "\xc8"
                                           "\xcf"
                                           "\xb0"
                                           "\xcf"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: 個数　　　　：
 * EN: Count: */
const char x3_gEffectTestLabelParticleCountText[16] = "\xb8"
                                                   "\xc4"
                                                   "\xbf"
                                                   "\xf4"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa7"
                                                   "";

/* JP: 速度範囲　　：
 * EN: Speed range: */
const char x3_gEffectTestLabelSpeedRangeText[16] = "\xc2"
                                                "\xae"
                                                "\xc5"
                                                "\xd9"
                                                "\xc8"
                                                "\xcf"
                                                "\xb0"
                                                "\xcf"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa7"
                                                "";

/* JP: 陽炎 (SCR指定)
 * EN: Heat haze (set by the SCR script) */
const char x3_gEffectTestLabelHeatHazeSpecText[16] = "\xcd"
                                                  "\xdb"
                                                  "\xb1"
                                                  "\xea"
                                                  " (SCR\xbb"
                                                  "\xd8"
                                                  "\xc4"
                                                  "\xea"
                                                  ")";

/* JP: サイズ　　：
 * EN: Size: */
const char x3_gEffectTestLabelSizeText[16] = "\xa5"
                                          "\xb5"
                                          "\xa5"
                                          "\xa4"
                                          "\xa5"
                                          "\xba"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa7"
                                          "";

/* JP: モザイク
 * EN: Mosaic */
const char x3_gEffectTestLabelMosaicText[16] = "\xa5"
                                            "\xe2"
                                            "\xa5"
                                            "\xb6"
                                            "\xa5"
                                            "\xa4"
                                            "\xa5"
                                            "\xaf"
                                            "";

/* JP: 高さ　　　　：
 * EN: Height: */
const char x3_gEffectTestLabelHeight[16] = "\xb9"
                                        "\xe2"
                                        "\xa4"
                                        "\xb5"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa7"
                                        "";

/* JP: ネガポジ
 * EN: Negative/positive */
const char x3_gEffectTestLabelNegaPosi[16] = "\xa5"
                                          "\xcd"
                                          "\xa5"
                                          "\xac"
                                          "\xa5"
                                          "\xdd"
                                          "\xa5"
                                          "\xb8"
                                          "";

/* JP: Ｖ　　　　　：
 * EN: V: */
const char x3_gEffectTestLabelV[16] = "\xa3"
                                   "\xd6"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa7"
                                   "";

/* JP: Ｓ　　　　　：
 * EN: S: */
const char x3_gEffectTestLabelS[16] = "\xa3"
                                   "\xd3"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa7"
                                   "";

/* JP: Ｈ　　　　　：
 * EN: H: */
const char x3_gEffectTestLabelH[16] = "\xa3"
                                   "\xc8"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa1"
                                   "\xa7"
                                   "";

/* JP: モノクロ
 * EN: Monochrome */
const char x3_gEffectTestLabelMonochrome[16] = "\xa5"
                                            "\xe2"
                                            "\xa5"
                                            "\xce"
                                            "\xa5"
                                            "\xaf"
                                            "\xa5"
                                            "\xed"
                                            "";

/* JP: コントラスト：
 * EN: Contrast: */
const char x3_gEffectTestLabelContrast[16] = "\xa5"
                                          "\xb3"
                                          "\xa5"
                                          "\xf3"
                                          "\xa5"
                                          "\xc8"
                                          "\xa5"
                                          "\xe9"
                                          "\xa5"
                                          "\xb9"
                                          "\xa5"
                                          "\xc8"
                                          "\xa1"
                                          "\xa7"
                                          "";

/* JP: 明度　　　　：
 * EN: Brightness: */
const char x3_gEffectTestLabelBrightness[16] = "\xcc"
                                            "\xc0"
                                            "\xc5"
                                            "\xd9"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa7"
                                            "";

/* JP: 画像補正
 * EN: Image correction */
const char x3_gEffectTestLabelImageCorrect[16] = "\xb2"
                                              "\xe8"
                                              "\xc1"
                                              "\xfc"
                                              "\xca"
                                              "\xe4"
                                              "\xc0"
                                              "\xb5"
                                              "";

/* JP: ブラー値　　：
 * EN: Blur value: */
const char x3_gEffectTestLabelBlurValue[16] = "\xa5"
                                           "\xd6"
                                           "\xa5"
                                           "\xe9"
                                           "\xa1"
                                           "\xbc"
                                           "\xc3"
                                           "\xcd"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: ソフトフォーカス
 * EN: Soft focus */
const char x3_gEffectTestLabelSoftFocus[24] = "\xa5"
                                           "\xbd"
                                           "\xa5"
                                           "\xd5"
                                           "\xa5"
                                           "\xc8"
                                           "\xa5"
                                           "\xd5"
                                           "\xa5"
                                           "\xa9"
                                           "\xa1"
                                           "\xbc"
                                           "\xa5"
                                           "\xab"
                                           "\xa5"
                                           "\xb9"
                                           "";

const char x3_gEffectTestLabelColumn[8] = "Column";

const char x3_gEffectTestLabelLine[8] = "line";

const char x3_gEffectTestLabelCross[8] = "Cross";

const char x3_gEffectTestLabelNormal[8] = "Normal";

/* JP: ロード
 * EN: Load */
const char x3_gEffectTestLabelLoad[8] = "\xa5"
                                     "\xed"
                                     "\xa1"
                                     "\xbc"
                                     "\xa5"
                                     "\xc9"
                                     "";

/* JP: ＥＸ１４：
 * EN: EX14: */
const char x3_gEffectTestLabelEx14[16] = "\xa3"
                                      "\xc5"
                                      "\xa3"
                                      "\xd8"
                                      "\xa3"
                                      "\xb1"
                                      "\xa3"
                                      "\xb4"
                                      "\xa1"
                                      "\xa7"
                                      "";

/* JP: ＥＸ１３：
 * EN: EX13: */
const char x3_gEffectTestLabelEx13[16] = "\xa3"
                                      "\xc5"
                                      "\xa3"
                                      "\xd8"
                                      "\xa3"
                                      "\xb1"
                                      "\xa3"
                                      "\xb3"
                                      "\xa1"
                                      "\xa7"
                                      "";

/* JP: ＥＸ１２：
 * EN: EX12: */
const char x3_gEffectTestLabelEx12[16] = "\xa3"
                                      "\xc5"
                                      "\xa3"
                                      "\xd8"
                                      "\xa3"
                                      "\xb1"
                                      "\xa3"
                                      "\xb2"
                                      "\xa1"
                                      "\xa7"
                                      "";

/* JP: ＥＸ１１：
 * EN: EX11: */
const char x3_gEffectTestLabelEx11[16] = "\xa3"
                                      "\xc5"
                                      "\xa3"
                                      "\xd8"
                                      "\xa3"
                                      "\xb1"
                                      "\xa3"
                                      "\xb1"
                                      "\xa1"
                                      "\xa7"
                                      "";

/* JP: ＥＸ１０：
 * EN: EX10: */
const char x3_gEffectTestLabelEx10[16] = "\xa3"
                                      "\xc5"
                                      "\xa3"
                                      "\xd8"
                                      "\xa3"
                                      "\xb1"
                                      "\xa3"
                                      "\xb0"
                                      "\xa1"
                                      "\xa7"
                                      "";

/* JP: ＥＸ９　：
 * EN: EX9: */
const char x3_gEffectTestLabelExNine[16] = "\xa3"
                                        "\xc5"
                                        "\xa3"
                                        "\xd8"
                                        "\xa3"
                                        "\xb9"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa7"
                                        "";

/* JP: ＥＸ８　：
 * EN: EX8: */
const char x3_gEffectTestLabelExEight[16] = "\xa3"
                                         "\xc5"
                                         "\xa3"
                                         "\xd8"
                                         "\xa3"
                                         "\xb8"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa7"
                                         "";

/* JP: ＥＸ７　：
 * EN: EX7: */
const char x3_gEffectTestLabelExSeven[16] = "\xa3"
                                         "\xc5"
                                         "\xa3"
                                         "\xd8"
                                         "\xa3"
                                         "\xb7"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa7"
                                         "";

/* JP: ＥＸ６　：
 * EN: EX6: */
const char x3_gEffectTestLabelExSix[16] = "\xa3"
                                       "\xc5"
                                       "\xa3"
                                       "\xd8"
                                       "\xa3"
                                       "\xb6"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa7"
                                       "";

/* JP: ＥＸ５　：
 * EN: EX5: */
const char x3_gEffectTestLabelExFive[16] = "\xa3"
                                        "\xc5"
                                        "\xa3"
                                        "\xd8"
                                        "\xa3"
                                        "\xb5"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa7"
                                        "";

/* JP: ＥＸ４　：
 * EN: EX4: */
const char x3_gEffectTestLabelExFour[16] = "\xa3"
                                        "\xc5"
                                        "\xa3"
                                        "\xd8"
                                        "\xa3"
                                        "\xb4"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa7"
                                        "";

/* JP: ＥＸ３　：
 * EN: EX3: */
const char x3_gEffectTestLabelExThree[16] = "\xa3"
                                         "\xc5"
                                         "\xa3"
                                         "\xd8"
                                         "\xa3"
                                         "\xb3"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa7"
                                         "";

/* JP: ＥＸ２　：
 * EN: EX2: */
const char x3_gEffectTestLabelExTwo[16] = "\xa3"
                                       "\xc5"
                                       "\xa3"
                                       "\xd8"
                                       "\xa3"
                                       "\xb2"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa7"
                                       "";

/* JP: ＥＸ１　：
 * EN: EX1: */
const char x3_gEffectTestLabelExOne[16] = "\xa3"
                                       "\xc5"
                                       "\xa3"
                                       "\xd8"
                                       "\xa3"
                                       "\xb1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa1"
                                       "\xa7"
                                       "";

/* JP: ＥＸ０　：
 * EN: EX0: */
const char x3_gEffectTestLabelExZero[16] = "\xa3"
                                        "\xc5"
                                        "\xa3"
                                        "\xd8"
                                        "\xa3"
                                        "\xb0"
                                        "\xa1"
                                        "\xa1"
                                        "\xa1"
                                        "\xa7"
                                        "";

/* JP: １３　　：
 * EN: 13: */
const char x3_gEffectTestLabelIndex13[16] = "\xa3"
                                         "\xb1"
                                         "\xa3"
                                         "\xb3"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa7"
                                         "";

/* JP: １２　　：
 * EN: 12: */
const char x3_gEffectTestLabelIndex12[16] = "\xa3"
                                         "\xb1"
                                         "\xa3"
                                         "\xb2"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa7"
                                         "";

/* JP: １１　　：
 * EN: 11: */
const char x3_gEffectTestLabelIndex11[16] = "\xa3"
                                         "\xb1"
                                         "\xa3"
                                         "\xb1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa7"
                                         "";

/* JP: １０　　：
 * EN: 10: */
const char x3_gEffectTestLabelIndex10[16] = "\xa3"
                                         "\xb1"
                                         "\xa3"
                                         "\xb0"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa7"
                                         "";

/* JP: ９　　　：
 * EN: 9: */
const char x3_gEffectTestLabelIndexNine[16] = "\xa3"
                                           "\xb9"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: ８　　　：
 * EN: 8: */
const char x3_gEffectTestLabelIndexEight[16] = "\xa3"
                                            "\xb8"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa7"
                                            "";

/* JP: ７　　　：
 * EN: 7: */
const char x3_gEffectTestLabelIndexSeven[16] = "\xa3"
                                            "\xb7"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa7"
                                            "";

/* JP: ６　　　：
 * EN: 6: */
const char x3_gEffectTestLabelIndexSix[16] = "\xa3"
                                          "\xb6"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa7"
                                          "";

/* JP: ５　　　：
 * EN: 5: */
const char x3_gEffectTestLabelIndexFive[16] = "\xa3"
                                           "\xb5"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: ４　　　：
 * EN: 4: */
const char x3_gEffectTestLabelIndexFour[16] = "\xa3"
                                           "\xb4"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: ３　　　：
 * EN: 3: */
const char x3_gEffectTestLabelIndexThree[16] = "\xa3"
                                            "\xb3"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa7"
                                            "";

/* JP: ２　　　：
 * EN: 2: */
const char x3_gEffectTestLabelIndexTwo[16] = "\xa3"
                                          "\xb2"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa7"
                                          "";

/* JP: １　　　：
 * EN: 1: */
const char x3_gEffectTestLabelIndexOne[16] = "\xa3"
                                          "\xb1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa7"
                                          "";

/* JP: ０　　　：
 * EN: 0: */
const char x3_gEffectTestLabelIndexZero[16] = "\xa3"
                                           "\xb0"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: 第１実験室
 * EN: Laboratory 1 */
const char x3_gEffectTestLabelExperimentRoomFirst[16] = "\xc2"
                                                     "\xe8"
                                                     "\xa3"
                                                     "\xb1"
                                                     "\xbc"
                                                     "\xc2"
                                                     "\xb8"
                                                     "\xb3"
                                                     "\xbc"
                                                     "\xbc"
                                                     "";

/* JP: 第２実験室
 * EN: Laboratory 2 */
const char x3_gEffectTestLabelExperimentRoomSecond[16] = "\xc2"
                                                      "\xe8"
                                                      "\xa3"
                                                      "\xb2"
                                                      "\xbc"
                                                      "\xc2"
                                                      "\xb8"
                                                      "\xb3"
                                                      "\xbc"
                                                      "\xbc"
                                                      "";

/* JP: 第３実験室
 * EN: Laboratory 3 */
const char x3_gEffectTestLabelExperimentRoomThird[16] = "\xc2"
                                                     "\xe8"
                                                     "\xa3"
                                                     "\xb3"
                                                     "\xbc"
                                                     "\xc2"
                                                     "\xb8"
                                                     "\xb3"
                                                     "\xbc"
                                                     "\xbc"
                                                     "";

/* JP: 第４実験室
 * EN: Laboratory 4 */
const char x3_gEffectTestLabelExperimentRoomFourth[16] = "\xc2"
                                                      "\xe8"
                                                      "\xa3"
                                                      "\xb4"
                                                      "\xbc"
                                                      "\xc2"
                                                      "\xb8"
                                                      "\xb3"
                                                      "\xbc"
                                                      "\xbc"
                                                      "";

/* JP: 第５実験室
 * EN: Laboratory 5 */
const char x3_gEffectTestLaboratoryFiveText[16] = "\xc2"
                                               "\xe8"
                                               "\xa3"
                                               "\xb5"
                                               "\xbc"
                                               "\xc2"
                                               "\xb8"
                                               "\xb3"
                                               "\xbc"
                                               "\xbc"
                                               "";

/* JP: 第６実験室
 * EN: Laboratory 6 */
const char x3_gEffectTestLaboratorySixText[16] = "\xc2"
                                              "\xe8"
                                              "\xa3"
                                              "\xb6"
                                              "\xbc"
                                              "\xc2"
                                              "\xb8"
                                              "\xb3"
                                              "\xbc"
                                              "\xbc"
                                              "";

/* JP: 第７実験室
 * EN: Laboratory 7 */
const char x3_gEffectTestLaboratorySevenText[16] = "\xc2"
                                                "\xe8"
                                                "\xa3"
                                                "\xb7"
                                                "\xbc"
                                                "\xc2"
                                                "\xb8"
                                                "\xb3"
                                                "\xbc"
                                                "\xbc"
                                                "";

/* JP: シザリング　　　
 * EN: Scissoring */
const char x3_gEffectTestScissoringLabelText[24] = "\xa5"
                                                "\xb7"
                                                "\xa5"
                                                "\xb6"
                                                "\xa5"
                                                "\xea"
                                                "\xa5"
                                                "\xf3"
                                                "\xa5"
                                                "\xb0"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "";

/* JP: クリアカラー　　
 * EN: Clear colour */
const char x3_gEffectTestClearColorLabelText[24] = "\xa5"
                                                "\xaf"
                                                "\xa5"
                                                "\xea"
                                                "\xa5"
                                                "\xa2"
                                                "\xa5"
                                                "\xab"
                                                "\xa5"
                                                "\xe9"
                                                "\xa1"
                                                "\xbc"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "";

/* JP: グリッド　　　：
 * EN: Grid: */
const char x3_gEffectTestGridLabelText[24] = "\xa5"
                                          "\xb0"
                                          "\xa5"
                                          "\xea"
                                          "\xa5"
                                          "\xc3"
                                          "\xa5"
                                          "\xc9"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa7"
                                          "";

/* JP: 回転速度　　　：
 * EN: Rotation speed: */
const char x3_gEffectTestRotationSpeedLabelText[24] = "\xb2"
                                                   "\xf3"
                                                   "\xc5"
                                                   "\xbe"
                                                   "\xc2"
                                                   "\xae"
                                                   "\xc5"
                                                   "\xd9"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa7"
                                                   "";

/* JP: 移動速度　　　：
 * EN: Movement speed: */
const char x3_gEffectTestMovementSpeedLabelText[24] = "\xb0"
                                                   "\xdc"
                                                   "\xc6"
                                                   "\xb0"
                                                   "\xc2"
                                                   "\xae"
                                                   "\xc5"
                                                   "\xd9"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa7"
                                                   "";

/* JP: グロー描画　　：
 * EN: Glow drawing: */
const char x3_gEffectTestGlowDrawingLabelText[24] = "\xa5"
                                                 "\xb0"
                                                 "\xa5"
                                                 "\xed"
                                                 "\xa1"
                                                 "\xbc"
                                                 "\xc9"
                                                 "\xc1"
                                                 "\xb2"
                                                 "\xe8"
                                                 "\xa1"
                                                 "\xa1"
                                                 "\xa1"
                                                 "\xa1"
                                                 "\xa1"
                                                 "\xa7"
                                                 "";

/* JP: オプション
 * EN: Options */
const char x3_gEffectTestOptionsTitleText[16] = "\xa5"
                                             "\xaa"
                                             "\xa5"
                                             "\xd7"
                                             "\xa5"
                                             "\xb7"
                                             "\xa5"
                                             "\xe7"
                                             "\xa5"
                                             "\xf3"
                                             "";

/* Formats the float picked from bank A as %.3f into the text buffer of the table set. */
void x3_effectTestFloatBankAText(void) {
    sprintf(x3_gEffectTestTableSetView->textBuffer, "%.3f",
            fptodp(x3_gEffectTestFloatBankAValues[gEffectTestFloatBankASelector[0]]));
}

/* Steps the selected channel table entry down by 1 over 0..9. */
void x3_effectTestStepDownMaxNine(void) {
    x3_cyclicValueStepDown(x3_channelTableSelectedRecordGet() + 4, 1, 0, 9);
}

/* Steps the selected channel table entry up by 1 over 0..9. */
void x3_effectTestStepUpMaxNine(void) {
    x3_cyclicValueStepUp(x3_channelTableSelectedRecordGet() + 4, 1, 0, 9);
}

/* Formats the float picked from bank B as %.3f into the text buffer of the table set. */
void x3_effectTestFloatBankBText(void) {
    sprintf(x3_gEffectTestTableSetView->textBuffer, "%.3f",
            fptodp(x3_gEffectTestFloatBankBValues[gEffectTestFloatBankBSelector[0]]));
}

extern ChannelParams x3_gEffectTestSetupChannels[];

/* Sets the four setup channel settings, then resets the env parameters and the full-window camera. */
void x3_effectTestSetupChannels(void) {
    ChannelParams *channelParams = x3_gEffectTestSetupChannels;
    channelParams[0].channelSetting = 1;
    channelParams[1].channelSetting = 6;
    channelParams[2].channelSetting = 4;
    channelParams[3].channelSetting = 0;
    x3_envParamsResetAndCopy();
    x3_envCameraSetFullWindow();
}

/* Steps the Character row down over 0..5, then stores the chosen actor (gEffectTestCharacterActors entry) in
 * gEffectTestCharacterActor. */
void x3_effectTestCharacterStepDown(void) {
    s32 selectedTableEnd;
    s32 chosenActor;

    selectedTableEnd = x3_channelTableSelectedRecordGet();
    x3_cyclicValueStepDown(selectedTableEnd + 4, 1, 0, 5);
    chosenActor = gEffectTestCharacterActors[effectTestSelectedRecord()->value];
    x3_gEffectTestCharacterActor = chosenActor;
}

/* Steps the Character row up over 0..5, then stores the chosen actor (gEffectTestCharacterActors entry) in
 * gEffectTestCharacterActor. */
void x3_effectTestCharacterStepUp(void) {
    s32 selectedTableEnd;
    s32 chosenActor;

    selectedTableEnd = x3_channelTableSelectedRecordGet();
    x3_cyclicValueStepUp(selectedTableEnd + 4, 1, 0, 5);
    chosenActor = gEffectTestCharacterActors[effectTestSelectedRecord()->value];
    x3_gEffectTestCharacterActor = chosenActor;
}

/* Formats the bank 5 offset string picked by gEffectTestCharacterSelector into the text buffer of the table set. */
void x3_effectTestCharacterText(void) {
    sprintf(x3_gEffectTestTableSetView->textBuffer, "%s", x3_gEffectTestCharacterNames[gEffectTestCharacterSelector[0]]);
}

/* Steps the Map row down over 0..2, then stores the chosen actor (gEffectTestMapActors entry) in gEffectTestMapActor.
 */
void x3_effectTestMapStepDown(void) {
    s32 selectedTableEnd;
    s32 chosenActor;

    selectedTableEnd = x3_channelTableSelectedRecordGet();
    x3_cyclicValueStepDown(selectedTableEnd + 4, 1, 0, 2);
    chosenActor = gEffectTestMapActors[effectTestSelectedRecord()->value];
    x3_gEffectTestMapActor = chosenActor;
}

/* Steps the Map row up over 0..2, then stores the chosen actor (gEffectTestMapActors entry) in gEffectTestMapActor. */
void x3_effectTestMapStepUp(void) {
    s32 selectedTableEnd;
    s32 chosenActor;

    selectedTableEnd = x3_channelTableSelectedRecordGet();
    x3_cyclicValueStepUp(selectedTableEnd + 4, 1, 0, 2);
    chosenActor = gEffectTestMapActors[effectTestSelectedRecord()->value];
    x3_gEffectTestMapActor = chosenActor;
}

/* Formats the bank 6 offset string picked by gEffectTestMapSelector into the text buffer of the table set. */
void x3_effectTestMapText(void) {
    sprintf(x3_gEffectTestTableSetView->textBuffer, "%s", x3_gEffectTestMapNames[gEffectTestMapSelector[0]]);
}

/* Sets the selected record's value to 1. */
void x3_effectTestRecordSetOn(void) {
    effectTestSelectedRecord()->value = 1;
}

/* Writes the default format gEffectTestBlankText into the text buffer of the table set. */
void x3_effectTestTextBlank(void) {
    sprintf(x3_gEffectTestTableSetView->textBuffer, x3_gEffectTestBlankText);
}

/* The blank text of the effect test menu, also the name of the empty channel rows. */
char x3_gEffectTestBlankText[4] = " ";

/* JP: 円
 * EN: Circle */
char x3_gEffectTestCircleText[] = "\xb1\xdf";

unsigned char x3_gEffectTestFormatInt[] = "%d";

char x3_gEffectTestOpLabelOff[] = "OFF";

extern ChannelParams x3_gEffectTestChannelEnable[];

/* Channel setup of the effect test: clears gEffectTestChannelEnable 0..34, enables entries 29 and 30,
 * seeds every channel table through the func_002879xx/func_002882xx helpers and the reset functions, then calls
 * effectTestSetupChannels and envParamsResetAndCopy. Called by effectTestInit. */
void x3_effectTestChannelsInit(void) {
    s32 i;

    for (i = 0; i < 35; i++) {
        x3_gEffectTestChannelEnable[i].channelSetting = 0;
    }
    x3_gEffectTestChannelEnable[30].channelSetting = 1;
    x3_gEffectTestChannelEnable[34].channelSetting = 0;
    /* kept: the empty do/while orders the entry 29 store after entry 34. */
    do {
    } while (0);
    x3_gEffectTestChannelEnable[29].channelSetting = 1;
    x3_effectTestSetupChannels();
    x3_envParamsResetAndCopy();
    x3_effectTestSeedPage00();
    x3_effectTestSeedPage01();
    x3_effectTestSeedPage02();
    x3_effectTestSeedPage03();
    x3_effectTestSeedPage04();
    x3_effectTestSeedPage05();
    x3_effectTestSeedPage06();
    x3_effectTestSeedPage07();
    x3_effectTestResetPageA();
    x3_effectTestResetPageB();
    x3_effectTestSeedPage10();
    x3_effectTestSeedPage11();
    x3_effectTestResetPageC();
    x3_effectTestSeedPage13();
    x3_effectTestSeedPage14();
    x3_effectTestSeedPage15();
    x3_effectTestSeedPage16();
    x3_effectTestSeedPage17();
    x3_effectTestResetPageD();
    x3_effectTestSeedPage19();
    x3_effectTestResetPageE();
    x3_effectTestNoOp21();
    x3_effectTestNoOp23();
    x3_effectTestSeedPage23();
    x3_effectTestSeedPage24();
    x3_effectTestSeedPage25();
    x3_effectTestSeedPage26();
    x3_effectTestSeedPage27();
}

void x3_xglSetPacketBudgetMargin(f32 value);
void x3_channelTableBegin(void *table);
void x3_XenoActorPoolInitDefault(void);
s32 x3_XenoActorAlloc();
s32 x3_testLoadFile(s32 *buf, const char *name);
void x3_xglStudioReset(void);
void x3_setCurrentStudio(s32 studio);
void x3_xglStudioMainCameraInit(void);
void x3_xglRenderIoBegin();
void x3_sefResetEffectSystem();
void x3_slotSystemInit();
extern s32 x3_gEffectTestChannelTable[8];

/* Start function of the screen effect test: resets the effect system, seeds the channel tables through
 * effectTestChannelsInit, loads the five character and two map actor records with testLoadFile and points
 * gEffectTestCamera at the active camera. */
s32 x3_effectTestInit(void) {
    s32 loadCursor[4];
    s32 loadedFile;
    f32 actorScale;
    EffectTestActorRecord *lastActorRecord;
    EffectTestActorRecord *scaledActorRecord;
    EffectTestActorRecord *actorRecord;

    x3_sefResetEffectSystem();
    x3_slotSystemInit();
    x3_xglSetPacketBudgetMargin(30.0f);
    x3_channelTableBegin(x3_gEffectTestChannelTable);
    x3_effectTestChannelsInit();
    loadCursor[0] = 0x00E00000;
    x3_XenoActorPoolInitDefault();
    gEffectTestCharacterActors[0] = 0;
    gEffectTestCharacterActors[1] = x3_XenoActorAlloc();
    gEffectTestCharacterActors[2] = x3_XenoActorAlloc();
    gEffectTestCharacterActors[3] = x3_XenoActorAlloc();
    gEffectTestCharacterActors[4] = x3_XenoActorAlloc();
    gEffectTestCharacterActors[5] = x3_XenoActorAlloc();
    gEffectTestMapActors[0] = 0;
    gEffectTestMapActors[1] = x3_XenoActorAlloc();
    gEffectTestMapActors[2] = x3_XenoActorAlloc();
    x3_gEffectTestCharacterActor = gEffectTestCharacterActors[1];
    x3_gEffectTestMapActor = gEffectTestMapActors[1];

    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathKosmosPxy);
    actorRecord = (EffectTestActorRecord *)gEffectTestCharacterActors[1];
    actorRecord->modelFile = loadedFile;
    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathKosmosTxy);
    actorRecord = (EffectTestActorRecord *)gEffectTestCharacterActors[1];
    actorRecord->textureFile = loadedFile;
    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathPcr02aPxy);
    actorRecord = (EffectTestActorRecord *)gEffectTestCharacterActors[2];
    actorRecord->modelFile = loadedFile;
    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathPcr02aTxy);
    actorRecord = (EffectTestActorRecord *)gEffectTestCharacterActors[2];
    actorRecord->textureFile = loadedFile;
    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathPxyMobj163);
    actorRecord = (EffectTestActorRecord *)gEffectTestCharacterActors[3];
    actorRecord->modelFile = loadedFile;
    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathTxyMobj163);
    actorRecord = (EffectTestActorRecord *)gEffectTestCharacterActors[3];
    actorRecord->textureFile = loadedFile;
    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathPxyNephilim01);
    actorRecord = (EffectTestActorRecord *)gEffectTestCharacterActors[4];
    actorRecord->modelFile = loadedFile;
    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathTxyNephilim01);
    actorRecord = (EffectTestActorRecord *)gEffectTestCharacterActors[4];
    actorRecord->textureFile = loadedFile;
    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathZiggyPxy);
    actorRecord = (EffectTestActorRecord *)gEffectTestCharacterActors[5];
    actorRecord->modelFile = loadedFile;
    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathZiggyTxy);
    actorRecord = (EffectTestActorRecord *)gEffectTestCharacterActors[5];
    actorRecord->textureFile = loadedFile;
    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathZiggyXap);
    actorRecord = (EffectTestActorRecord *)gEffectTestCharacterActors[5];
    actorRecord->motionFile = loadedFile;
    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathZiggyXhr);
    actorRecord = (EffectTestActorRecord *)gEffectTestCharacterActors[5];
    actorRecord->skeletonFile = loadedFile;
    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathZiggyEpf);
    lastActorRecord = (EffectTestActorRecord *)gEffectTestCharacterActors[5];
    scaledActorRecord = (EffectTestActorRecord *)gEffectTestCharacterActors[2];
    actorScale = 0.3f;
    lastActorRecord->epfFile = loadedFile;
    scaledActorRecord->scale[0].f = actorScale;
    ((EffectTestActorRecord *)gEffectTestCharacterActors[2])->scale[1].f = actorScale;
    ((EffectTestActorRecord *)gEffectTestCharacterActors[2])->scale[2].f = actorScale;
    ((EffectTestActorRecord *)gEffectTestCharacterActors[3])->scale[0].f = actorScale;
    ((EffectTestActorRecord *)gEffectTestCharacterActors[3])->scale[1].f = actorScale;
    ((EffectTestActorRecord *)gEffectTestCharacterActors[3])->scale[2].f = actorScale;

    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathPxyE2Mom14);
    actorRecord = (EffectTestActorRecord *)gEffectTestMapActors[1];
    actorRecord->modelFile = loadedFile;
    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathTxyE2Mom14);
    actorRecord = (EffectTestActorRecord *)gEffectTestMapActors[1];
    actorRecord->textureFile = loadedFile;
    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathPxyE2Mom24);
    actorRecord = (EffectTestActorRecord *)gEffectTestMapActors[2];
    actorRecord->modelFile = loadedFile;
    loadedFile = x3_testLoadFile(loadCursor, x3_gEffectTestFilePathTxyE2Mom24);
    actorRecord = (EffectTestActorRecord *)gEffectTestMapActors[2];
    actorRecord->textureFile = loadedFile;

    x3_xglStudioReset();
    x3_setCurrentStudio(0);
    x3_xglStudioMainCameraInit();
    x3_gEffectTestCamera = x3_xglStudioSelectGetActiveCamera(0);
    x3_xglRenderIoBegin();
    ((s32 *)x3_gEffectTestCamera)[1] = 2;
    return 1;
}

void x3_pxyEnableFlag8(void);
void x3_xglRenderClearFrame(void);
void x3_channelTableMenuUpdate(void);
void x3_XenoActorDrawMotion(s32 value);
s32 x3_shatterTransitionStart();
void x3_effectTestCameraMove(void);
extern s32 gEffectTestResetFlags[8];
void x3_effectTestRequestFilters(void);

/* Per-frame update of the screen effect test entry (handler 2 of gEffectTestMenuRows): runs the
 * filter requests, the channel table menu, the pad camera move (effectTestCameraMove) and draws the character and map
 * actors. Returns 0 after resetting the scene callback when gEffectTestResetFlags[0] is set, otherwise 1. */
s32 x3_effectTestUpdate(void) {
    ((void (*)(s32 unused))x3_effectTestRequestFilters)(0);
    if (x3_gEffectTestSetupChannels[0].channelSetting != 0) {
        x3_pxyEnableFlag8();
    }
    x3_xglRenderClearFrame();
    x3_channelTableMenuUpdate();
    x3_effectTestCameraMove();
    if (x3_gEffectTestCharacterActor != 0) {
        x3_XenoActorDrawMotion(x3_gEffectTestCharacterActor);
    }
    if (x3_gEffectTestMapActor != 0) {
        x3_XenoActorDrawMotion(x3_gEffectTestMapActor);
    }
    if (gEffectTestResetFlags[0] != 0) {
        x3_shatterTransitionStart();
        return 0;
    }
    return 1;
}

/* Releases all XenoActors and slot pools, then returns 1. */
s32 x3_effectTestReleaseActors(void) {
    x3_XenoActorReleaseAll();
    x3_slotReleaseAllPools();
    return 1;
}


/* Pad 0 free camera of the effect test (called by effectTestUpdate): packets 4 and 5
 * turn the camera yaw and pitch of gEffectTestCamera, packets 6 and 7 walk it on the ground plane and packets 0x11 and
 * 0x13 raise or lower it. Packet offsets are as read; the stick names are proposals. */
void x3_effectTestCameraMove(void) {
    f32 moveBankValue;
    f32 turnBankValue;
    f32 turnRate;
    f32 moveRate;
    f32 heightRate;
    f32 turnStick;
    s32 turnStickMagnitude;
    s32 pitchStickMagnitude;
    s32 walkForwardInt;
    s32 walkSideInt;
    f32 walkStick;
    f32 velocityX;
    f32 velocityZ;
    f32 walkScale;
    f32 walkSpeed;
    Vector4 *position;

    turnBankValue = x3_gEffectTestFloatBankBValues[x3_gEffectTestSetupChannels[2].channelSetting];
    moveBankValue = x3_gEffectTestFloatBankAValues[x3_gEffectTestSetupChannels[1].channelSetting];
    turnRate = turnBankValue / 127.0f;
    moveRate = moveBankValue / 127.0f;
    heightRate = moveBankValue * 0.00390625f;

    turnStick = (f32)(x3_PadData[0].packet[4] - 0x7F);
    turnStickMagnitude = (s32)turnStick;
    turnStickMagnitude = turnStickMagnitude < 0 ? -turnStickMagnitude : turnStickMagnitude;
    if ((f32)turnStickMagnitude > 30.0f) {
        x3_gEffectTestCamera->travel.rotation.y -= turnRate * turnStick;
    }

    turnStick = (f32)(x3_PadData[0].packet[5] - 0x7F);
    pitchStickMagnitude = (s32)turnStick;
    pitchStickMagnitude = pitchStickMagnitude < 0 ? -pitchStickMagnitude : pitchStickMagnitude;
    if ((f32)pitchStickMagnitude > 30.0f) {
        x3_gEffectTestCamera->travel.rotation.x -= turnRate * turnStick;
    }

    velocityX = 0.0f;
    velocityZ = 0.0f;
    walkScale = 1.0f;

    walkForwardInt = x3_PadData[0].packet[7] - 0x7F;
    if ((f32)(walkForwardInt < 0 ? -walkForwardInt : walkForwardInt) > 30.0f) {
        walkStick = (f32)(x3_PadData[0].packet[7] - 0x7F);
        velocityX += walkStick * sinf(x3_gEffectTestCamera->travel.rotation.y);
        velocityZ += walkStick * cosf(x3_gEffectTestCamera->travel.rotation.y);
    }

    walkSideInt = x3_PadData[0].packet[6] - 0x7F;
    if ((f32)(walkSideInt < 0 ? -walkSideInt : walkSideInt) > 30.0f) {
        walkStick = (f32)(x3_PadData[0].packet[6] - 0x7F);
        velocityX += walkStick * cosf(x3_gEffectTestCamera->travel.rotation.y);
        velocityZ -= walkStick * sinf(x3_gEffectTestCamera->travel.rotation.y);
    }

    walkSpeed = (f32)(sqrt((double)(velocityX * velocityX + velocityZ * velocityZ)) / 127.0);
    if (walkSpeed <= 1.0) {
        walkScale = walkSpeed;
    }

    position = &x3_gEffectTestCamera->travel.position;
    position->x += moveRate * velocityX * walkScale;
    position->z += moveRate * velocityZ * walkScale;

    walkStick = (f32)x3_PadData[0].packet[0x11];
    if (walkStick != 0.0f) {
        position->y += heightRate * walkStick;
    }
    walkStick = (f32)x3_PadData[0].packet[0x13];
    if (walkStick != 0.0f) {
        position->y -= heightRate * walkStick;
    }
}

s32 x3_slotSetupMode0(s32 slotIndex, s32 setupValue, s32 *values);
void x3_slotReleaseChecked(s32 slotIndex, s32 forceRelease);
extern ChannelParams x3_gEffectTestChannelParamsA[];
extern s32 x3_gEffectTestChannelExtraA[];
extern ChannelParams x3_gEffectTestChannelParamsB[];
extern s32 x3_gEffectTestChannelExtraB[];

/* Per-frame request loop of the effect test: for each of 28 channels, when its enable word in gEffectTestChannelEnable
 * is set, gather the channel's parameter words into setupArgs (some copied through to second tables) and start the slot
 * with slotSetupMode0; START on pad 0 calls the channel's no-op stub; a disabled channel releases its slot. */
/* A channel whose setting is a long value: read through its long view, which does not
 * alias the s32 argument block. */
#define CHANNEL_LONG_SETTING(table, index) (*(x3_s64 *)&(table)[index].channelSetting)

/* For each filter channel block: when its gEffectTestChannelEnable flag is set, sends the setup arguments to
 * slotSetupMode0; otherwise releases the slot with slotReleaseChecked. */
void x3_effectTestRequestFilters(void) {
    s32 setupArgs[15];

    memset(setupArgs, 0, sizeof(setupArgs));
    if (x3_gEffectTestChannelEnable[0].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams00[0].channelSetting;
        setupArgs[1] = x3_gEffectTestChannelParams00[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelParams00[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelParams00[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams00[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams00[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams00[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParams00[7].channelSetting;
        x3_slotSetupMode0(204, 4, setupArgs);
    } else {
        x3_slotReleaseChecked(4, 0);
    }
    if (x3_gEffectTestChannelEnable[1].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams01[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelParams01[1].channelSetting + 256;
        setupArgs[2] = x3_gEffectTestChannelParams01[2].channelSetting + 224;
        setupArgs[3] = x3_gEffectTestChannelParams01[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams01[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams01[5].channelSetting;
        setupArgs[6] = CHANNEL_LONG_SETTING(x3_gEffectTestChannelParams01, 6);
        x3_slotSetupMode0(212, 12, setupArgs);
    } else {
        x3_slotReleaseChecked(12, 0);
    }
    if (x3_gEffectTestChannelEnable[2].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams02[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelParams02[1].channelSetting + 256;
        setupArgs[2] = x3_gEffectTestChannelParams02[2].channelSetting + 224;
        setupArgs[3] = x3_gEffectTestChannelParams02[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams02[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams02[5].channelSetting;
        setupArgs[6] = CHANNEL_LONG_SETTING(x3_gEffectTestChannelParams02, 6);
        setupArgs[7] = CHANNEL_LONG_SETTING(x3_gEffectTestChannelParams02, 7);
        setupArgs[8] = CHANNEL_LONG_SETTING(x3_gEffectTestChannelParams02, 8);
        setupArgs[9] = CHANNEL_LONG_SETTING(x3_gEffectTestChannelParams02, 9);
        setupArgs[10] = CHANNEL_LONG_SETTING(x3_gEffectTestChannelParams02, 10);
        setupArgs[11] = CHANNEL_LONG_SETTING(x3_gEffectTestChannelParams02, 11);
        x3_slotSetupMode0(238, 38, setupArgs);
    } else {
        x3_slotReleaseChecked(38, 0);
    }
    if (x3_gEffectTestChannelEnable[3].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams03[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelParams03[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelParams03[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelParams03[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams03[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams03[5].channelSetting;
        setupArgs[6] = CHANNEL_LONG_SETTING(x3_gEffectTestChannelParams03, 6);
        x3_slotSetupMode0(219, 19, setupArgs);
    } else {
        x3_slotReleaseChecked(19, 0);
    }
    if (x3_gEffectTestChannelEnable[4].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams04[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelParams04[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelParams04[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelParams04[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams04[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams04[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams04[6].channelSetting;
        setupArgs[7] = CHANNEL_LONG_SETTING(x3_gEffectTestChannelParams04, 7);
        x3_slotSetupMode0(220, 20, setupArgs);
    } else {
        x3_slotReleaseChecked(20, 0);
    }
    if (x3_gEffectTestChannelEnable[5].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams05[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelParams05[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelParams05[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelParams05[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams05[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams05[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams05[6].channelSetting;
        setupArgs[7] = CHANNEL_LONG_SETTING(x3_gEffectTestChannelParams05, 7);
        setupArgs[8] = CHANNEL_LONG_SETTING(x3_gEffectTestChannelParams05, 8);
        x3_slotSetupMode0(211, 11, setupArgs);
    } else {
        x3_slotReleaseChecked(11, 0);
    }
    if (x3_gEffectTestChannelEnable[6].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams06[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelParams06[1].channelSetting + 256;
        setupArgs[2] = x3_gEffectTestChannelParams06[2].channelSetting + 224;
        setupArgs[3] = x3_gEffectTestChannelParams06[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams06[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams06[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams06[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParams06[7].channelSetting;
        setupArgs[8] = x3_gEffectTestChannelParams06[8].channelSetting;
        setupArgs[9] = x3_gEffectTestChannelParams06[9].channelSetting;
        setupArgs[10] = CHANNEL_LONG_SETTING(x3_gEffectTestChannelParams06, 10);
        x3_slotSetupMode0(217, 17, setupArgs);
    } else {
        x3_slotReleaseChecked(17, 0);
    }
    if (x3_gEffectTestChannelEnable[7].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams07[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelParams07[1].channelSetting + 256;
        setupArgs[2] = x3_gEffectTestChannelParams07[2].channelSetting + 224;
        setupArgs[3] = x3_gEffectTestChannelParams07[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams07[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams07[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams07[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParams07[7].channelSetting;
        setupArgs[8] = x3_gEffectTestChannelParams07[8].channelSetting;
        setupArgs[9] = x3_gEffectTestChannelParams07[9].channelSetting;
        setupArgs[10] = CHANNEL_LONG_SETTING(x3_gEffectTestChannelParams07, 10);
        x3_slotSetupMode0(218, 18, setupArgs);
    } else {
        x3_slotReleaseChecked(18, 0);
    }
    if (x3_gEffectTestChannelEnable[8].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelsResetA[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelsResetA[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelsResetA[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelsResetA[3].channelSetting;
        x3_slotSetupMode0(221, 21, setupArgs);
    } else {
        x3_slotReleaseChecked(21, 0);
    }
    if (x3_gEffectTestChannelEnable[9].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelsResetB[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelsResetB[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelsResetB[2].channelSetting;
        x3_slotSetupMode0(237, 37, setupArgs);
    } else {
        x3_slotReleaseChecked(37, 0);
    }
    if (x3_gEffectTestChannelEnable[10].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams10[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelParams10[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelParams10[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelParams10[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams10[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams10[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams10[7].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParams10[8].channelSetting;
        setupArgs[8] = x3_gEffectTestChannelParams10[9].channelSetting;
        x3_slotSetupMode0(224, 24, setupArgs);
    } else {
        x3_slotReleaseChecked(24, 0);
    }
    if (x3_gEffectTestChannelEnable[11].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams11[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelParams11[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelParams11[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelParams11[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams11[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams11[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams11[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParams11[7].channelSetting;
        setupArgs[8] = x3_gEffectTestChannelParams11[8].channelSetting;
        setupArgs[9] = x3_gEffectTestChannelParams11[9].channelSetting;
        setupArgs[10] = x3_gEffectTestChannelParams11[10].channelSetting;
        setupArgs[11] = x3_gEffectTestChannelParams11[11].channelSetting;
        x3_slotSetupMode0(222, 22, setupArgs);
    } else {
        x3_slotReleaseChecked(22, 0);
    }
    if (x3_gEffectTestChannelEnable[12].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelsResetC[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelsResetC[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelsResetC[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelsResetC[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelsResetC[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelsResetC[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelsResetC[6].channelSetting;
        x3_slotSetupMode0(223, 23, setupArgs);
    } else {
        x3_slotReleaseChecked(23, 0);
    }
    if (x3_gEffectTestChannelEnable[13].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams13[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelParams13[1].channelSetting + 256;
        setupArgs[2] = x3_gEffectTestChannelParams13[2].channelSetting + 224;
        setupArgs[3] = x3_gEffectTestChannelParams13[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams13[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams13[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams13[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParams13[7].channelSetting;
        setupArgs[8] = x3_gEffectTestChannelParams13[8].channelSetting;
        setupArgs[9] = x3_gEffectTestChannelParams13[9].channelSetting;
        setupArgs[10] = x3_gEffectTestChannelParams13[10].channelSetting;
        setupArgs[11] = x3_gEffectTestChannelParams13[11].channelSetting;
        setupArgs[12] = x3_gEffectTestChannelParams13[12].channelSetting;
        setupArgs[13] = x3_gEffectTestChannelParams13[13].channelSetting;
        x3_slotSetupMode0(213, 13, setupArgs);
    } else {
        x3_slotReleaseChecked(13, 0);
    }
    if (x3_gEffectTestChannelEnable[14].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams14[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelParams14[1].channelSetting + 256;
        setupArgs[2] = x3_gEffectTestChannelParams14[2].channelSetting + 224;
        setupArgs[3] = x3_gEffectTestChannelParams14[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams14[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams14[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams14[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParams14[7].channelSetting;
        setupArgs[8] = x3_gEffectTestChannelParams14[8].channelSetting;
        setupArgs[9] = x3_gEffectTestChannelParams14[9].channelSetting;
        x3_slotSetupMode0(226, 26, setupArgs);
    } else {
        x3_slotReleaseChecked(26, 0);
    }
    if (x3_gEffectTestChannelEnable[15].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams15[0].channelSetting;
        setupArgs[1] = x3_gEffectTestChannelParams15[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelParams15[2].channelSetting << 8;
        setupArgs[3] = x3_gEffectTestChannelParams15[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams15[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams15[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams15[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParams15[7].channelSetting;
        setupArgs[8] = x3_gEffectTestChannelParams15[8].channelSetting;
        setupArgs[9] = x3_gEffectTestChannelParams15[9].channelSetting;
        setupArgs[10] = x3_gEffectTestChannelParams15[10].channelSetting |
                        (x3_gEffectTestChannelParams15[11].channelSetting << 8) |
                        (x3_gEffectTestChannelParams15[12].channelSetting << 16) |
                        (x3_gEffectTestChannelParams15[13].channelSetting << 24);
        setupArgs[11] = 8;
        setupArgs[14] = x3_gEffectTestChannelParams15[14].channelSetting;
        x3_slotSetupMode0(225, 25, setupArgs);
    } else {
        x3_slotReleaseChecked(25, 0);
    }
    if (x3_gEffectTestChannelEnable[16].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams16[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelParams16[1].channelSetting + 256;
        setupArgs[2] = x3_gEffectTestChannelParams16[2].channelSetting + 224;
        setupArgs[3] = x3_gEffectTestChannelParams16[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams16[4].channelSetting;
        setupArgs[5] = x3_gEffectTestMosaicMasks[x3_gEffectTestChannelParams16[5].channelSetting];
        setupArgs[6] = x3_gEffectTestChannelParams16[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParams16[7].channelSetting;
        setupArgs[8] = x3_gEffectTestChannelParams16[8].channelSetting;
        setupArgs[9] = x3_gEffectTestChannelParams16[9].channelSetting;
        setupArgs[10] = x3_gEffectTestChannelParams16[10].channelSetting;
        x3_slotSetupMode0(205, 5, setupArgs);
    } else {
        x3_slotReleaseChecked(5, 0);
    }
    if (x3_gEffectTestChannelEnable[17].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams17[0].channelSetting << 8;
        setupArgs[1] = x3_gEffectTestChannelParams17[1].channelSetting + 256;
        setupArgs[2] = x3_gEffectTestChannelParams17[2].channelSetting + 224;
        setupArgs[3] = x3_gEffectTestChannelParams17[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams17[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams17[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams17[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParams17[7].channelSetting;
        x3_slotSetupMode0(206, 6, setupArgs);
    } else {
        x3_slotReleaseChecked(6, 0);
    }
    if (x3_gEffectTestChannelEnable[18].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelsResetD[0].channelSetting;
        setupArgs[1] = x3_gEffectTestChannelsResetD[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelsResetD[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelsResetD[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelsResetD[4].channelSetting;
        x3_slotSetupMode0(209, 9, setupArgs);
    } else {
        x3_slotReleaseChecked(9, 0);
    }
    if (x3_gEffectTestChannelEnable[19].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams19[0].channelSetting;
        setupArgs[1] = x3_gEffectTestChannelParams19[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelParams19[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelParams19[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams19[4].channelSetting;
        setupArgs[5] = 0;
        setupArgs[6] = x3_gEffectTestChannelParams19[5].channelSetting;
        x3_slotSetupMode0(229, 29, setupArgs);
    } else {
        x3_slotReleaseChecked(29, 0);
    }
    if (x3_gEffectTestChannelEnable[20].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelsResetE[0].channelSetting;
        setupArgs[1] = x3_gEffectTestChannelsResetE[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelsResetE[2].channelSetting;
        x3_slotSetupMode0(230, 30, setupArgs);
    } else {
        x3_slotReleaseChecked(30, 0);
    }
    if (x3_gEffectTestChannelEnable[21].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParamsA[0].channelSetting;
        setupArgs[1] = x3_gEffectTestChannelParamsA[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelParamsA[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelParamsA[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParamsA[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParamsA[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParamsA[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParamsA[7].channelSetting;
        setupArgs[8] = x3_gEffectTestChannelParamsA[8].channelSetting;
        setupArgs[9] = x3_gEffectTestChannelParamsA[9].channelSetting;
        setupArgs[10] = x3_gEffectTestChannelParamsA[10].channelSetting;
        setupArgs[11] = x3_gEffectTestChannelParamsA[11].channelSetting;
        setupArgs[12] = x3_gEffectTestChannelParamsA[12].channelSetting;
        setupArgs[13] = x3_gEffectTestChannelParamsA[13].channelSetting;
        setupArgs[14] = x3_gEffectTestChannelParamsA[14].channelSetting;
        x3_gEffectTestChannelExtraA[0] = x3_gEffectTestChannelParamsA[15].channelSetting;
        x3_gEffectTestChannelExtraA[1] = x3_gEffectTestChannelParamsA[16].channelSetting;
        x3_gEffectTestChannelExtraA[2] = x3_gEffectTestChannelParamsA[17].channelSetting;
        x3_gEffectTestChannelExtraA[3] = x3_gEffectTestChannelParamsA[18].channelSetting;
        x3_gEffectTestChannelExtraA[4] = x3_gEffectTestChannelParamsA[19].channelSetting;
        x3_gEffectTestChannelExtraA[5] = x3_gEffectTestChannelParamsA[20].channelSetting;
        x3_gEffectTestChannelExtraA[6] = x3_gEffectTestChannelParamsA[21].channelSetting;
        x3_gEffectTestChannelExtraA[7] = x3_gEffectTestChannelParamsA[22].channelSetting;
        x3_gEffectTestChannelExtraA[8] = x3_gEffectTestChannelParamsA[23].channelSetting;
        x3_gEffectTestChannelExtraA[9] = x3_gEffectTestChannelParamsA[24].channelSetting;
        x3_gEffectTestChannelExtraA[10] = x3_gEffectTestChannelParamsA[25].channelSetting;
        x3_gEffectTestChannelExtraA[11] = x3_gEffectTestChannelParamsA[26].channelSetting;
        x3_gEffectTestChannelExtraA[12] = x3_gEffectTestChannelParamsA[27].channelSetting;
        x3_gEffectTestChannelExtraA[13] = x3_gEffectTestChannelParamsA[28].channelSetting;
        x3_gEffectTestChannelExtraA[14] = x3_gEffectTestChannelParamsA[29].channelSetting;
        x3_slotSetupMode0(242, x3_gEffectTestChannelParamsA[30].channelSetting, setupArgs);
    } else {
        x3_slotReleaseChecked(42, 0);
    }
    if (x3_gEffectTestChannelEnable[22].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParamsB[0].channelSetting;
        setupArgs[1] = x3_gEffectTestChannelParamsB[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelParamsB[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelParamsB[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParamsB[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParamsB[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParamsB[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParamsB[7].channelSetting;
        setupArgs[8] = x3_gEffectTestChannelParamsB[8].channelSetting;
        setupArgs[9] = x3_gEffectTestChannelParamsB[9].channelSetting;
        setupArgs[10] = x3_gEffectTestChannelParamsB[10].channelSetting;
        setupArgs[11] = x3_gEffectTestChannelParamsB[11].channelSetting;
        setupArgs[12] = x3_gEffectTestChannelParamsB[12].channelSetting;
        setupArgs[13] = x3_gEffectTestChannelParamsB[13].channelSetting;
        setupArgs[14] = x3_gEffectTestChannelParamsB[14].channelSetting;
        x3_gEffectTestChannelExtraB[0] = x3_gEffectTestChannelParamsB[15].channelSetting;
        x3_gEffectTestChannelExtraB[1] = x3_gEffectTestChannelParamsB[16].channelSetting;
        x3_gEffectTestChannelExtraB[2] = x3_gEffectTestChannelParamsB[17].channelSetting;
        x3_gEffectTestChannelExtraB[3] = x3_gEffectTestChannelParamsB[18].channelSetting;
        x3_gEffectTestChannelExtraB[4] = x3_gEffectTestChannelParamsB[19].channelSetting;
        x3_gEffectTestChannelExtraB[5] = x3_gEffectTestChannelParamsB[20].channelSetting;
        x3_gEffectTestChannelExtraB[6] = x3_gEffectTestChannelParamsB[21].channelSetting;
        x3_gEffectTestChannelExtraB[7] = x3_gEffectTestChannelParamsB[22].channelSetting;
        x3_gEffectTestChannelExtraB[8] = x3_gEffectTestChannelParamsB[23].channelSetting;
        x3_gEffectTestChannelExtraB[9] = x3_gEffectTestChannelParamsB[24].channelSetting;
        x3_gEffectTestChannelExtraB[10] = x3_gEffectTestChannelParamsB[25].channelSetting;
        x3_gEffectTestChannelExtraB[11] = x3_gEffectTestChannelParamsB[26].channelSetting;
        x3_gEffectTestChannelExtraB[12] = x3_gEffectTestChannelParamsB[27].channelSetting;
        x3_gEffectTestChannelExtraB[13] = x3_gEffectTestChannelParamsB[28].channelSetting;
        x3_gEffectTestChannelExtraB[14] = x3_gEffectTestChannelParamsB[29].channelSetting;
        x3_slotSetupMode0(243, x3_gEffectTestChannelParamsB[30].channelSetting, setupArgs);
        if (x3_PadData[0].pressed & PAD_START) {
            x3_effectTestNoOp24();
        }
    } else {
        x3_slotReleaseChecked(43, 0);
    }
    if (x3_gEffectTestChannelEnable[23].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams23[0].channelSetting;
        setupArgs[1] = x3_gEffectTestChannelParams23[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelParams23[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelParams23[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams23[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams23[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams23[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParams23[7].channelSetting;
        setupArgs[8] = x3_gEffectTestChannelParams23[8].channelSetting;
        setupArgs[9] = x3_gEffectTestChannelParams23[9].channelSetting;
        setupArgs[10] = x3_gEffectTestChannelParams23[10].channelSetting;
        setupArgs[11] = x3_gEffectTestChannelParams23[11].channelSetting;
        setupArgs[12] = x3_gEffectTestChannelParams23[12].channelSetting;
        setupArgs[13] = x3_gEffectTestChannelParams23[13].channelSetting;
        setupArgs[14] = x3_gEffectTestChannelParams23[14].channelSetting;
        x3_gEffectTestChannelExtra23[0] = x3_gEffectTestChannelParams23[15].channelSetting;
        x3_gEffectTestChannelExtra23[1] = x3_gEffectTestChannelParams23[16].channelSetting;
        x3_gEffectTestChannelExtra23[2] = x3_gEffectTestChannelParams23[17].channelSetting;
        x3_gEffectTestChannelExtra23[3] = x3_gEffectTestChannelParams23[18].channelSetting;
        x3_gEffectTestChannelExtra23[4] = x3_gEffectTestChannelParams23[19].channelSetting;
        x3_gEffectTestChannelExtra23[5] = x3_gEffectTestChannelParams23[20].channelSetting;
        x3_gEffectTestChannelExtra23[6] = x3_gEffectTestChannelParams23[21].channelSetting;
        x3_gEffectTestChannelExtra23[7] = x3_gEffectTestChannelParams23[22].channelSetting;
        x3_gEffectTestChannelExtra23[8] = x3_gEffectTestChannelParams23[23].channelSetting;
        x3_gEffectTestChannelExtra23[9] = x3_gEffectTestChannelParams23[24].channelSetting;
        x3_gEffectTestChannelExtra23[10] = x3_gEffectTestChannelParams23[25].channelSetting;
        x3_gEffectTestChannelExtra23[11] = x3_gEffectTestChannelParams23[26].channelSetting;
        x3_gEffectTestChannelExtra23[12] = x3_gEffectTestChannelParams23[27].channelSetting;
        x3_gEffectTestChannelExtra23[13] = x3_gEffectTestChannelParams23[28].channelSetting;
        x3_gEffectTestChannelExtra23[14] = x3_gEffectTestChannelParams23[29].channelSetting;
        x3_slotSetupMode0(244, x3_gEffectTestChannelParams23[30].channelSetting, setupArgs);
        if (x3_PadData[0].pressed & PAD_START) {
            x3_effectTestNoOp25();
        }
    } else {
        x3_slotReleaseChecked(44, 0);
    }
    if (x3_gEffectTestChannelEnable[24].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams24[0].channelSetting;
        setupArgs[1] = x3_gEffectTestChannelParams24[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelParams24[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelParams24[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams24[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams24[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams24[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParams24[7].channelSetting;
        setupArgs[8] = x3_gEffectTestChannelParams24[8].channelSetting;
        setupArgs[9] = x3_gEffectTestChannelParams24[9].channelSetting;
        setupArgs[10] = x3_gEffectTestChannelParams24[10].channelSetting;
        setupArgs[11] = x3_gEffectTestChannelParams24[11].channelSetting;
        setupArgs[12] = x3_gEffectTestChannelParams24[12].channelSetting;
        setupArgs[13] = x3_gEffectTestChannelParams24[13].channelSetting;
        setupArgs[14] = x3_gEffectTestChannelParams24[14].channelSetting;
        x3_gEffectTestChannelExtra24[0] = x3_gEffectTestChannelParams24[15].channelSetting;
        x3_gEffectTestChannelExtra24[1] = x3_gEffectTestChannelParams24[16].channelSetting;
        x3_gEffectTestChannelExtra24[2] = x3_gEffectTestChannelParams24[17].channelSetting;
        x3_gEffectTestChannelExtra24[3] = x3_gEffectTestChannelParams24[18].channelSetting;
        x3_gEffectTestChannelExtra24[4] = x3_gEffectTestChannelParams24[19].channelSetting;
        x3_gEffectTestChannelExtra24[5] = x3_gEffectTestChannelParams24[20].channelSetting;
        x3_gEffectTestChannelExtra24[6] = x3_gEffectTestChannelParams24[21].channelSetting;
        x3_gEffectTestChannelExtra24[7] = x3_gEffectTestChannelParams24[22].channelSetting;
        x3_gEffectTestChannelExtra24[8] = x3_gEffectTestChannelParams24[23].channelSetting;
        x3_gEffectTestChannelExtra24[9] = x3_gEffectTestChannelParams24[24].channelSetting;
        x3_gEffectTestChannelExtra24[10] = x3_gEffectTestChannelParams24[25].channelSetting;
        x3_gEffectTestChannelExtra24[11] = x3_gEffectTestChannelParams24[26].channelSetting;
        x3_gEffectTestChannelExtra24[12] = x3_gEffectTestChannelParams24[27].channelSetting;
        x3_gEffectTestChannelExtra24[13] = x3_gEffectTestChannelParams24[28].channelSetting;
        x3_gEffectTestChannelExtra24[14] = x3_gEffectTestChannelParams24[29].channelSetting;
        x3_slotSetupMode0(245, x3_gEffectTestChannelParams24[30].channelSetting, setupArgs);
        if (x3_PadData[0].pressed & PAD_START) {
            x3_effectTestNoOp26();
        }
    } else {
        x3_slotReleaseChecked(45, 0);
    }
    if (x3_gEffectTestChannelEnable[25].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams25[0].channelSetting;
        setupArgs[1] = x3_gEffectTestChannelParams25[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelParams25[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelParams25[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams25[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams25[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams25[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParams25[7].channelSetting;
        setupArgs[8] = x3_gEffectTestChannelParams25[8].channelSetting;
        setupArgs[9] = x3_gEffectTestChannelParams25[9].channelSetting;
        setupArgs[10] = x3_gEffectTestChannelParams25[10].channelSetting;
        setupArgs[11] = x3_gEffectTestChannelParams25[11].channelSetting;
        setupArgs[12] = x3_gEffectTestChannelParams25[12].channelSetting;
        setupArgs[13] = x3_gEffectTestChannelParams25[13].channelSetting;
        setupArgs[14] = x3_gEffectTestChannelParams25[14].channelSetting;
        x3_gEffectTestChannelExtra25[0] = x3_gEffectTestChannelParams25[15].channelSetting;
        x3_gEffectTestChannelExtra25[1] = x3_gEffectTestChannelParams25[16].channelSetting;
        x3_gEffectTestChannelExtra25[2] = x3_gEffectTestChannelParams25[17].channelSetting;
        x3_gEffectTestChannelExtra25[3] = x3_gEffectTestChannelParams25[18].channelSetting;
        x3_gEffectTestChannelExtra25[4] = x3_gEffectTestChannelParams25[19].channelSetting;
        x3_gEffectTestChannelExtra25[5] = x3_gEffectTestChannelParams25[20].channelSetting;
        x3_gEffectTestChannelExtra25[6] = x3_gEffectTestChannelParams25[21].channelSetting;
        x3_gEffectTestChannelExtra25[7] = x3_gEffectTestChannelParams25[22].channelSetting;
        x3_gEffectTestChannelExtra25[8] = x3_gEffectTestChannelParams25[23].channelSetting;
        x3_gEffectTestChannelExtra25[9] = x3_gEffectTestChannelParams25[24].channelSetting;
        x3_gEffectTestChannelExtra25[10] = x3_gEffectTestChannelParams25[25].channelSetting;
        x3_gEffectTestChannelExtra25[11] = x3_gEffectTestChannelParams25[26].channelSetting;
        x3_gEffectTestChannelExtra25[12] = x3_gEffectTestChannelParams25[27].channelSetting;
        x3_gEffectTestChannelExtra25[13] = x3_gEffectTestChannelParams25[28].channelSetting;
        x3_gEffectTestChannelExtra25[14] = x3_gEffectTestChannelParams25[29].channelSetting;
        x3_slotSetupMode0(246, x3_gEffectTestChannelParams25[30].channelSetting, setupArgs);
        if (x3_PadData[0].pressed & PAD_START) {
            x3_effectTestNoOp27();
        }
    } else {
        x3_slotReleaseChecked(46, 0);
    }
    if (x3_gEffectTestChannelEnable[26].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams26[0].channelSetting;
        setupArgs[1] = x3_gEffectTestChannelParams26[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelParams26[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelParams26[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams26[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams26[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams26[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParams26[7].channelSetting;
        setupArgs[8] = x3_gEffectTestChannelParams26[8].channelSetting;
        setupArgs[9] = x3_gEffectTestChannelParams26[9].channelSetting;
        setupArgs[10] = x3_gEffectTestChannelParams26[10].channelSetting;
        setupArgs[11] = x3_gEffectTestChannelParams26[11].channelSetting;
        setupArgs[12] = x3_gEffectTestChannelParams26[12].channelSetting;
        setupArgs[13] = x3_gEffectTestChannelParams26[13].channelSetting;
        setupArgs[14] = x3_gEffectTestChannelParams26[14].channelSetting;
        x3_gEffectTestChannelExtra26[0] = x3_gEffectTestChannelParams26[15].channelSetting;
        x3_gEffectTestChannelExtra26[1] = x3_gEffectTestChannelParams26[16].channelSetting;
        x3_gEffectTestChannelExtra26[2] = x3_gEffectTestChannelParams26[17].channelSetting;
        x3_gEffectTestChannelExtra26[3] = x3_gEffectTestChannelParams26[18].channelSetting;
        x3_gEffectTestChannelExtra26[4] = x3_gEffectTestChannelParams26[19].channelSetting;
        x3_gEffectTestChannelExtra26[5] = x3_gEffectTestChannelParams26[20].channelSetting;
        x3_gEffectTestChannelExtra26[6] = x3_gEffectTestChannelParams26[21].channelSetting;
        x3_gEffectTestChannelExtra26[7] = x3_gEffectTestChannelParams26[22].channelSetting;
        x3_gEffectTestChannelExtra26[8] = x3_gEffectTestChannelParams26[23].channelSetting;
        x3_gEffectTestChannelExtra26[9] = x3_gEffectTestChannelParams26[24].channelSetting;
        x3_gEffectTestChannelExtra26[10] = x3_gEffectTestChannelParams26[25].channelSetting;
        x3_gEffectTestChannelExtra26[11] = x3_gEffectTestChannelParams26[26].channelSetting;
        x3_gEffectTestChannelExtra26[12] = x3_gEffectTestChannelParams26[27].channelSetting;
        x3_gEffectTestChannelExtra26[13] = x3_gEffectTestChannelParams26[28].channelSetting;
        x3_gEffectTestChannelExtra26[14] = x3_gEffectTestChannelParams26[29].channelSetting;
        x3_slotSetupMode0(247, x3_gEffectTestChannelParams26[30].channelSetting, setupArgs);
        if (x3_PadData[0].pressed & PAD_START) {
            x3_effectTestNoOp28();
        }
    } else {
        x3_slotReleaseChecked(47, 0);
    }
    if (x3_gEffectTestChannelEnable[27].channelSetting != 0) {
        setupArgs[0] = x3_gEffectTestChannelParams27[0].channelSetting;
        setupArgs[1] = x3_gEffectTestChannelParams27[1].channelSetting;
        setupArgs[2] = x3_gEffectTestChannelParams27[2].channelSetting;
        setupArgs[3] = x3_gEffectTestChannelParams27[3].channelSetting;
        setupArgs[4] = x3_gEffectTestChannelParams27[4].channelSetting;
        setupArgs[5] = x3_gEffectTestChannelParams27[5].channelSetting;
        setupArgs[6] = x3_gEffectTestChannelParams27[6].channelSetting;
        setupArgs[7] = x3_gEffectTestChannelParams27[7].channelSetting;
        setupArgs[8] = x3_gEffectTestChannelParams27[8].channelSetting;
        setupArgs[9] = x3_gEffectTestChannelParams27[9].channelSetting;
        setupArgs[10] = x3_gEffectTestChannelParams27[10].channelSetting;
        setupArgs[11] = x3_gEffectTestChannelParams27[11].channelSetting;
        setupArgs[12] = x3_gEffectTestChannelParams27[12].channelSetting;
        setupArgs[13] = x3_gEffectTestChannelParams27[13].channelSetting;
        setupArgs[14] = x3_gEffectTestChannelParams27[14].channelSetting;
        x3_gEffectTestChannelExtra27[0] = x3_gEffectTestChannelParams27[15].channelSetting;
        x3_gEffectTestChannelExtra27[1] = x3_gEffectTestChannelParams27[16].channelSetting;
        x3_gEffectTestChannelExtra27[2] = x3_gEffectTestChannelParams27[17].channelSetting;
        x3_gEffectTestChannelExtra27[3] = x3_gEffectTestChannelParams27[18].channelSetting;
        x3_gEffectTestChannelExtra27[4] = x3_gEffectTestChannelParams27[19].channelSetting;
        x3_gEffectTestChannelExtra27[5] = x3_gEffectTestChannelParams27[20].channelSetting;
        x3_gEffectTestChannelExtra27[6] = x3_gEffectTestChannelParams27[21].channelSetting;
        x3_gEffectTestChannelExtra27[7] = x3_gEffectTestChannelParams27[22].channelSetting;
        x3_gEffectTestChannelExtra27[8] = x3_gEffectTestChannelParams27[23].channelSetting;
        x3_gEffectTestChannelExtra27[9] = x3_gEffectTestChannelParams27[24].channelSetting;
        x3_gEffectTestChannelExtra27[10] = x3_gEffectTestChannelParams27[25].channelSetting;
        x3_gEffectTestChannelExtra27[11] = x3_gEffectTestChannelParams27[26].channelSetting;
        x3_gEffectTestChannelExtra27[12] = x3_gEffectTestChannelParams27[27].channelSetting;
        x3_gEffectTestChannelExtra27[13] = x3_gEffectTestChannelParams27[28].channelSetting;
        x3_gEffectTestChannelExtra27[14] = x3_gEffectTestChannelParams27[29].channelSetting;
        x3_slotSetupMode0(248, x3_gEffectTestChannelParams27[30].channelSetting, setupArgs);
        if (x3_PadData[0].pressed & PAD_START) {
            x3_effectTestNoOp29();
        }
    } else {
        x3_slotReleaseChecked(48, 0);
    }
}

s32 x3_cycleStepARange100();
s32 x3_cycleStepARange128();
s32 x3_cycleStepARange360();
s32 x3_cycleStepARange448();
s32 x3_cycleStepARange65535();
s32 x3_cycleStepASymRange128();
s32 x3_cycleStepASymRange256();
s32 x3_cycleStepASymRange4095();
s32 x3_cycleStepASymRange512();
s32 x3_cycleStepBRange100();
s32 x3_cycleStepBRange128();
s32 x3_cycleStepBRange360();
s32 x3_cycleStepBRange448();
s32 x3_cycleStepBRange65535();
s32 x3_cycleStepBSymRange128();
s32 x3_cycleStepBSymRange256();
s32 x3_cycleStepBSymRange4095();
s32 x3_cycleStepBSymRange512();
s32 x3_channelTableEnterChild();
s32 x3_channelTableToggleTerminator();
s32 x3_slotHookNoop();
s32 x3_debugMenuNoopHead();
s32 x3_debugMenuNoopTail();
extern char x3_gEffectTestOpLabelSub[];
extern char x3_gEffectTestOpLabelAdd[];
extern char x3_gEffectTestOpLabelMod[];
extern char x3_gEffectTestCircleText[];
extern char x3_gEffectTestOpLabelOff[];

s32 x3_gEffectTestBlendOpLabels[4] = {x3_gEffectTestOpLabelMod, x3_gEffectTestOpLabelAdd, x3_gEffectTestOpLabelSub, 0};

ChannelParams x3_gEnvParams[4] = {{x3_gEffectTestLabelRed, 0, {0}, 0, 1, 0, 0, x3_envFlagsRefreshA, x3_envFlagsRefreshB, 0},
                               {x3_gEffectTestLabelGreen, 0, {0}, 0, 1, 0, 0, x3_envFlagsRefreshA, x3_envFlagsRefreshB, 0},
                               {x3_gEffectTestLabelBlue, 0, {0}, 0, 1, 0, 0, x3_envFlagsRefreshA, x3_envFlagsRefreshB, 0},
                               {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEnvChannelTable[8] = {x3_gEffectTestLabelClearColour, x3_gEnvParams, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEnvCameraParams[5] = {
    {x3_gEffectTestLabelScissorStartX, 0, {0}, 0, 1, 0, 0, x3_envCameraRefreshA, x3_envCameraRefreshB, 0},
    {x3_gEffectTestLabelScissorStartY, 0, {0}, 0, 1, 0, 0, x3_envCameraRefreshA, x3_envCameraRefreshB, 0},
    {x3_gEffectTestLabelScissorEndX, 0, {0}, 0, 1, 0, 0, x3_envCameraRefreshA, x3_envCameraRefreshB, 0},
    {x3_gEffectTestLabelScissorEndY, 0, {0}, 0, 1, 0, 0, x3_envCameraRefreshA, x3_envCameraRefreshB, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEnvCameraChannelTable[8] = {x3_gEffectTestLabelScissoring, x3_gEnvCameraParams, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams00[12] = {
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlend,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestLabelZoomLeft, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelZoomRight, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelZoomUp, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelZoomDown, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelXDirection, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelYDirection, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage00, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp01, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable00[8] = {x3_gEffectTestLabelBlurHeading, x3_gEffectTestChannelParams00, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams01[11] = {
    {x3_gEffectTestLabelZ, 0, {0}, 1, 1, x3_effectTestTextRecordValueHex, 0, x3_cycleStepARange65535, x3_cycleStepBRange65535, 0},
    {x3_gEffectTestLabelXPosition, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelYPosition, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelInterval, 0, {0}, 0, 1, 0, 0, x3_effectTestStepDownAutoMinFour, x3_effectTestStepUpAutoMinFour, 0},
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlend,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestLabelBlurAmount, 0, {0}, 3, 1, 0, 0, x3_channelTableToggleTerminator, x3_channelTableToggleTerminator, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage01, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp02, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable01[8] = {x3_gEffectTestLabelWaveBlur, x3_gEffectTestChannelParams01, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams02[16] = {
    {x3_gEffectTestLabelZ, 0, {0}, 1, 1, x3_effectTestTextRecordValueHex, 0, x3_cycleStepARange65535, x3_cycleStepBRange65535, 0},
    {x3_gEffectTestLabelXPosition, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelYPosition, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelSize, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelSplitCount, 0, {0}, 0, 1, 0, 0, x3_effectTestStepDownAutoMinThree, x3_effectTestStepUpAutoMinThree, 0},
    {x3_gEffectTestLabelShiftWidth, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelRed, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelGreen, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlue, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlend,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestLabelBlurAmount, 0, {0}, 3, 1, 0, 0, x3_channelTableToggleTerminator, x3_channelTableToggleTerminator, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage02, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp03, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable02[8] = {x3_gEffectTestLabelWaveBlurSecond, x3_gEffectTestChannelParams02, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams03[11] = {
    {x3_gEffectTestLabelZ, 0, {0}, 1, 1, x3_effectTestTextRecordValueHex, 0, x3_cycleStepARange65535, x3_cycleStepBRange65535, 0},
    {x3_gEffectTestLabelWavelength, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelXSpeed, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelYSpeed, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlend,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestLabelBlurAmount, 0, {0}, 3, 1, 0, 0, x3_channelTableToggleTerminator, x3_channelTableToggleTerminator, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage03, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp04, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable03[8] = {x3_gEffectTestLabelDistortion, x3_gEffectTestChannelParams03, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams04[12] = {
    {x3_gEffectTestLabelZ, 0, {0}, 1, 1, x3_effectTestTextRecordValueHex, 0, x3_cycleStepARange65535, x3_cycleStepBRange65535, 0},
    {x3_gEffectTestLabelWavelength, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelAmplitude, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelXSpeed, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelYSpeed, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlend,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestLabelBlurAmount, 0, {0}, 3, 1, 0, 0, x3_channelTableToggleTerminator, x3_channelTableToggleTerminator, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage04, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp05, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable04[8] = {x3_gEffectTestLabelUndulation, x3_gEffectTestChannelParams04, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams05[13] = {
    {x3_gEffectTestLabelZ, 0, {0}, 1, 1, x3_effectTestTextRecordValueHex, 0, x3_cycleStepARange65535, x3_cycleStepBRange65535, 0},
    {x3_gEffectTestLabelXAmplitude, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelXWavelength, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelXSpeed, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelYAmplitude, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelYWavelength, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelYSpeed, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlend,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage05, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp06, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable05[8] = {x3_gEffectTestLabelUndulationSecond, x3_gEffectTestChannelParams05, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams06[15] = {
    {x3_gEffectTestLabelZ, 0, {0}, 1, 1, x3_effectTestTextRecordValueHex, 0, x3_cycleStepARange65535, x3_cycleStepBRange65535, 0},
    {x3_gEffectTestLabelXPosition, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelYPosition, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelWavelength, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelAmplitude, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelXSize, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelYSize, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelSpeed, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlend,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestLabelBlurAmount, 0, {0}, 3, 1, 0, 0, x3_channelTableToggleTerminator, x3_channelTableToggleTerminator, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage06, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp07, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable06[8] = {x3_gEffectTestLabelRipple, x3_gEffectTestChannelParams06, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams07[15] = {
    {x3_gEffectTestLabelZ, 0, {0}, 1, 1, x3_effectTestTextRecordValueHex, 0, x3_cycleStepARange65535, x3_cycleStepBRange65535, 0},
    {x3_gEffectTestLabelXPosition, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelYPosition, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelWavelength, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelAmplitude, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelXSize, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelYSize, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelSpeed, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlend,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestLabelBlurAmount, 0, {0}, 3, 1, 0, 0, x3_channelTableToggleTerminator, x3_channelTableToggleTerminator, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage07, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp08, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable07[8] = {x3_gEffectTestLabelRippleSecondSpecText, x3_gEffectTestChannelParams07, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelsResetA[8] = {
    {x3_gEffectTestLabelZ, 0, {0}, 1, 1, x3_effectTestTextRecordValueHex, 0, x3_cycleStepARange65535, x3_cycleStepBRange65535, 0},
    {x3_gEffectTestLabelCountText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelFrontText, 0, {0}, 3, 1, 0, 0, x3_channelTableToggleTerminator, x3_channelTableToggleTerminator, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestResetPageA, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp09, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelResetATable[8] = {x3_gEffectTestLabelDepthOfFieldText, x3_gEffectTestChannelsResetA, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelsResetB[6] = {
    {x3_gEffectTestLabelZ, 0, {0}, 1, 1, x3_effectTestTextRecordValueHex, 0, x3_cycleStepARange65535, x3_cycleStepBRange65535, 0},
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelFrontText, 0, {0}, 3, 1, 0, 0, x3_channelTableToggleTerminator, x3_channelTableToggleTerminator, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestResetPageB, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelResetBTable[8] = {
    x3_gEffectTestLabelDepthOfFieldSecondText, x3_gEffectTestChannelsResetB, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams10[14] = {
    {x3_gEffectTestLabelZ, 0, {0}, 1, 1, x3_effectTestTextRecordValueHex, 0, x3_cycleStepARange65535, x3_cycleStepBRange65535, 0},
    {x3_gEffectTestLabelCountText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelFrontText, 0, {0}, 3, 1, 0, 0, x3_channelTableToggleTerminator, x3_channelTableToggleTerminator, 0},
    {x3_gEffectTestLabelDimColorRText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelDimColorGText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelDimColorBText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelDimColorAllText, 0, {0}, 0, 1, 0, 0, x3_effectTestDimAllColourA, x3_effectTestDimAllColourB, 0},
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlend,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestLabelBlurAmount, 0, {0}, 3, 1, 0, 0, x3_channelTableToggleTerminator, x3_channelTableToggleTerminator, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage10, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp10, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable10[8] = {x3_gEffectTestLabelSpecularText, x3_gEffectTestChannelParams10, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams11[16] = {
    {x3_gEffectTestLabelZText,
     0,
     {0},
     1,
     1,
     x3_effectTestTextRecordValueHex,
     0,
     x3_cycleStepARange65535,
     x3_cycleStepBRange65535,
     0},
    {x3_gEffectTestLabelXPositionText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelYPositionText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange448, x3_cycleStepBRange448, 0},
    {x3_gEffectTestLabelTypeText,
     0,
     {0},
     1,
     1,
     x3_effectTestBankOneText,
     0,
     x3_effectTestStepDownMaxTwoSecond,
     x3_effectTestStepUpMaxTwoSecond,
     0},
    {x3_gEffectTestLabelXSizeText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelYSizeText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange448, x3_cycleStepBRange448, 0},
    {x3_gEffectTestLabelQuantityText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange65535, x3_cycleStepBRange65535, 0},
    {x3_gEffectTestLabelRedText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelGreenText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlueText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelAlphaText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlendText,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage11, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp11, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable11[8] = {x3_gEffectTestLabelNoiseSpecText, x3_gEffectTestChannelParams11, 0, 0, 0, 0, 0, 0};

s32 x3_gEffectTestBankOneItems[4] = {x3_gEffectTestLabelWholeText, x3_gEffectTestLabelSquareText, x3_gEffectTestCircleText, 0};

ChannelParams x3_gEffectTestChannelsResetC[11] = {
    {x3_gEffectTestLabelZ, 0, {0}, 1, 1, x3_effectTestTextRecordValueHex, 0, x3_cycleStepARange65535, x3_cycleStepBRange65535, 0},
    {x3_gEffectTestLabelNoiseTypeText,
     0,
     {0},
     4,
     1,
     x3_effectTestBankTwoText,
     0,
     x3_effectTestStepDownMaxOne,
     x3_effectTestStepUpMaxOne,
     0},
    {x3_gEffectTestLabelWidthText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelOccurrenceRateText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange100, x3_cycleStepBRange100, 0},
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlend,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestLabelBlurAmount, 0, {0}, 3, 1, 0, 0, x3_channelTableToggleTerminator, x3_channelTableToggleTerminator, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestResetPageC, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp12, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelResetCTable[8] = {x3_gEffectTestLabelNoiseSecondText, x3_gEffectTestChannelsResetC, 0, 0, 0, 0, 0, 0};

s32 x3_gEffectTestBankTwoItems[2] = {x3_gEffectTestLabelHorizontalShiftText, x3_gEffectTestLabelVerticalShiftText};

ChannelParams x3_gEffectTestChannelParams13[18] = {
    {x3_gEffectTestLabelZ, 0, {0}, 1, 1, x3_effectTestTextRecordValueHex, 0, x3_cycleStepARange65535, x3_cycleStepBRange65535, 0},
    {x3_gEffectTestLabelXPosition, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelYPosition, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange512, x3_cycleStepBSymRange512, 0},
    {x3_gEffectTestLabelXSize, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelYSize, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange448, x3_cycleStepBRange448, 0},
    {x3_gEffectTestLabelWidthText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelDistortionRateText, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelShiftRateText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelRed, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelGreen, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlue, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlend,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestLabelBlurAmount, 0, {0}, 3, 1, 0, 0, x3_channelTableToggleTerminator, x3_channelTableToggleTerminator, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage13, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp13, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable13[8] = {x3_gEffectTestLabelTorusSpecText, x3_gEffectTestChannelParams13, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams14[14] = {
    {x3_gEffectTestLabelZText,
     0,
     {0},
     1,
     1,
     x3_effectTestTextRecordValueHex,
     0,
     x3_cycleStepARange65535,
     x3_cycleStepBRange65535,
     0},
    {x3_gEffectTestLabelXPositionText, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelYPositionText, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelXSizeText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelYSizeText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange448, x3_cycleStepBRange448, 0},
    {x3_gEffectTestLabelBendRateText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelAlphaText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlendText,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestLabelBlurText, 0, {0}, 3, 1, 0, 0, x3_channelTableToggleTerminator, x3_channelTableToggleTerminator, 0},
    {x3_gEffectTestLabelExpandText, 0, {0}, 3, 1, 0, 0, x3_channelTableToggleTerminator, x3_channelTableToggleTerminator, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage14, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp14, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable14[8] = {x3_gEffectTestLabelBendText, x3_gEffectTestChannelParams14, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams15[19] = {
    {x3_gEffectTestLabelXPosition, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelYPosition, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelZ, 0, {0}, 1, 1, x3_effectTestTextRecordValueHex, 0, x3_cycleStepARange65535, x3_cycleStepBRange65535, 0},
    {x3_gEffectTestLabelYDirection, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelSpeedRangeText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelSize, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelParticleCountText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange128, x3_cycleStepBRange128, 0},
    {x3_gEffectTestLabelRangeText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelDistortionRateText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelLifeText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange128, x3_cycleStepBRange128, 0},
    {x3_gEffectTestLabelRed, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelGreen, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlue, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlend,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage15, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp15, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable15[8] = {x3_gEffectTestLabelHeatHazeSpecText, x3_gEffectTestChannelParams15, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams16[15] = {
    {x3_gEffectTestLabelZText,
     0,
     {0},
     1,
     1,
     x3_effectTestTextRecordValueHex,
     0,
     x3_cycleStepARange65535,
     x3_cycleStepBRange65535,
     0},
    {x3_gEffectTestLabelXPositionText, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelYPositionText, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelXSizeText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelYSizeText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange448, x3_cycleStepBRange448, 0},
    {x3_gEffectTestLabelSizeText,
     0,
     {0},
     0,
     1,
     x3_effectTestMosaicMaskText,
     0,
     x3_effectTestStepDownMaxEight,
     x3_effectTestStepUpMaxEight,
     0},
    {x3_gEffectTestLabelRedText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelGreenText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlueText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelAlphaText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlendText,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage16, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp16, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable16[8] = {x3_gEffectTestLabelMosaicText, x3_gEffectTestChannelParams16, 0, 0, 0, 0, 0, 0};

s32 x3_gEffectTestMosaicMasks[10] = {1, 3, 7, 15, 31, 63, 127, 255, 511, 0};

ChannelParams x3_gEffectTestChannelParams17[12] = {
    {x3_gEffectTestLabelZ, 0, {0}, 1, 1, x3_effectTestTextRecordValueHex, 0, x3_cycleStepARange65535, x3_cycleStepBRange65535, 0},
    {x3_gEffectTestLabelXPosition, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelYPosition, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange256, x3_cycleStepBSymRange256, 0},
    {x3_gEffectTestLabelWidthText, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange512, x3_cycleStepBRange512, 0},
    {x3_gEffectTestLabelHeight, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange448, x3_cycleStepBRange448, 0},
    {x3_gEffectTestLabelRed, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelGreen, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlue, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage17, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp17, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable17[8] = {x3_gEffectTestLabelNegaPosi, x3_gEffectTestChannelParams17, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelsResetD[9] = {
    {x3_gEffectTestLabelH, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange360, x3_cycleStepBRange360, 0},
    {x3_gEffectTestLabelS, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelV, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelBlend,
     0,
     {0},
     0,
     1,
     x3_effectTestTextFromArgTable,
     0,
     x3_effectTestStepDownMaxTwo,
     x3_effectTestStepUpMaxTwo,
     0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestResetPageD, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp18, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelResetDTable[8] = {x3_gEffectTestLabelMonochrome, x3_gEffectTestChannelsResetD, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams19[9] = {
    {x3_gEffectTestLabelBrightness, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange128, x3_cycleStepBSymRange128, 0},
    {x3_gEffectTestLabelContrast, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange128, x3_cycleStepBSymRange128, 0},
    {x3_gEffectTestLabelH, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange360, x3_cycleStepBRange360, 0},
    {x3_gEffectTestLabelS, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelV, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange128, x3_cycleStepBSymRange128, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage19, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp19, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable19[8] = {x3_gEffectTestLabelImageCorrect, x3_gEffectTestChannelParams19, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelsResetE[7] = {
    {x3_gEffectTestLabelAlpha, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelNoiseTypeText,
     0,
     {0},
     4,
     1,
     x3_effectTestBankFourText,
     0,
     x3_effectTestStepDownMaxThree,
     x3_effectTestStepUpMaxThree,
     0},
    {x3_gEffectTestLabelBlurValue, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestResetPageE, 0, 0, 0},
    {x3_gEffectTestLabelOutput, 0, {0}, 5, 1, 0, x3_effectTestNoOp20, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelResetETable[8] = {x3_gEffectTestLabelSoftFocus, x3_gEffectTestChannelsResetE, 0, 0, 0, 0, 0, 0};

s32 x3_gEffectTestBankFourItems[4] = {x3_gEffectTestLabelNormal, x3_gEffectTestLabelCross, x3_gEffectTestLabelLine,
                                   x3_gEffectTestLabelColumn};

ChannelParams x3_gEffectTestChannelParamsA[34] = {
    {x3_gEffectTestLabelIndexZero, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelIndexOne, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelIndexTwo, 0, {0}, 0, 1, 0, 0, x3_cycleStepARange255, x3_cycleStepBRange255, 0},
    {x3_gEffectTestLabelIndexThree, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexFour, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexFive, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexSix, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexSeven, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexEight, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexNine, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex10, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex11, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex12, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex13, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelExZero, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExOne, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExTwo, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExThree, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExFour, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExFive, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExSix, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExSeven, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExEight, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExNine, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx10, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx11, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx12, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx13, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx14, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelLoad, 0, {0}, 5, 1, 0, x3_effectTestNoOp22, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestNoOp21, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTableA[8] = {x3_gEffectTestLabelExperimentRoomFirst, x3_gEffectTestChannelParamsA, 0, 0, 0, 0, 0, 0};

s32 x3_gEffectTestChannelExtraA[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParamsB[34] = {
    {x3_gEffectTestLabelIndexZero, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexOne, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexTwo, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexThree, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexFour, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexFive, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexSix, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexSeven, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexEight, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexNine, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex10, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex11, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex12, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex13, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelExZero, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExOne, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExTwo, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExThree, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExFour, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExFive, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExSix, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExSeven, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExEight, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExNine, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx10, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx11, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx12, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx13, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx14, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelLoad, 0, {0}, 5, 1, 0, x3_effectTestNoOp24, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestNoOp23, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelSetMainEntry[8] = {
    x3_gEffectTestLabelExperimentRoomSecond, x3_gEffectTestChannelParamsB, 0, 0, 0, 0, 0, 0};

s32 x3_gEffectTestChannelExtraB[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams23[34] = {
    {x3_gEffectTestLabelIndexZero, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexOne, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexTwo, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexThree, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexFour, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexFive, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexSix, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexSeven, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexEight, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexNine, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex10, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex11, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex12, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex13, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelExZero, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExOne, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExTwo, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExThree, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExFour, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExFive, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExSix, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExSeven, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExEight, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExNine, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx10, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx11, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx12, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx13, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx14, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelLoad, 0, {0}, 5, 1, 0, x3_effectTestNoOp25, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage23, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelSetTwentyThreeEntry[8] = {
    x3_gEffectTestLabelExperimentRoomThird, x3_gEffectTestChannelParams23, 0, 0, 0, 0, 0, 0};

s32 x3_gEffectTestChannelExtra23[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams24[34] = {
    {x3_gEffectTestLabelIndexZero, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexOne, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexTwo, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexThree, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexFour, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexFive, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexSix, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexSeven, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexEight, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexNine, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex10, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex11, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex12, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex13, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelExZero, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExOne, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExTwo, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExThree, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExFour, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExFive, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExSix, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExSeven, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExEight, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExNine, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx10, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx11, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx12, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx13, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx14, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelLoad, 0, {0}, 5, 1, 0, x3_effectTestNoOp26, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage24, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelSetTwentyFourEntry[8] = {
    x3_gEffectTestLabelExperimentRoomFourth, x3_gEffectTestChannelParams24, 0, 0, 0, 0, 0, 0};

s32 x3_gEffectTestChannelExtra24[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams25[34] = {
    {x3_gEffectTestLabelIndexZero, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexOne, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexTwo, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexThree, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexFour, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexFive, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexSix, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexSeven, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexEight, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexNine, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex10, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex11, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex12, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex13, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelExZero, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExOne, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExTwo, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExThree, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExFour, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExFive, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExSix, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExSeven, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExEight, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExNine, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx10, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx11, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx12, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx13, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx14, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelLoad, 0, {0}, 5, 1, 0, x3_effectTestNoOp27, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage25, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelSetTwentyFiveEntry[8] = {
    x3_gEffectTestLaboratoryFiveText, x3_gEffectTestChannelParams25, 0, 0, 0, 0, 0, 0};

s32 x3_gEffectTestChannelExtra25[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams26[34] = {
    {x3_gEffectTestLabelIndexZero, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexOne, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexTwo, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexThree, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexFour, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexFive, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexSix, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexSeven, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexEight, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexNine, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex10, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex11, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex12, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex13, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelExZero, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExOne, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExTwo, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExThree, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExFour, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExFive, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExSix, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExSeven, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExEight, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExNine, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx10, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx11, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx12, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx13, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx14, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelLoad, 0, {0}, 5, 1, 0, x3_effectTestNoOp28, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage26, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelSetTwentySixEntry[8] = {
    x3_gEffectTestLaboratorySixText, x3_gEffectTestChannelParams26, 0, 0, 0, 0, 0, 0};

s32 x3_gEffectTestChannelExtra26[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestChannelParams27[34] = {
    {x3_gEffectTestLabelIndexZero, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexOne, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexTwo, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexThree, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexFour, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexFive, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexSix, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexSeven, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexEight, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndexNine, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex10, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex11, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex12, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelIndex13, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelExZero, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExOne, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExTwo, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExThree, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExFour, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExFive, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExSix, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExSeven, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExEight, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelExNine, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx10, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx11, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx12, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx13, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestLabelEx14, 0, {0}, 0, 1, 0, 0, x3_cycleStepASymRange4095, x3_cycleStepBSymRange4095, 0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelLoad, 0, {0}, 5, 1, 0, x3_effectTestNoOp29, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSeedPage27, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelSetTwentySevenEntry[8] = {
    x3_gEffectTestLaboratorySevenText, x3_gEffectTestChannelParams27, 0, 0, 0, 0, 0, 0};

s32 x3_gEffectTestChannelExtra27[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

ChannelParams x3_gEffectTestSetupChannels[9] = {
    {x3_gEffectTestGlowDrawingLabelText,
     0,
     {0},
     3,
     1,
     0,
     0,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0},
    {x3_gEffectTestMovementSpeedLabelText,
     0,
     {0},
     0,
     1,
     x3_effectTestFloatBankAText,
     0,
     x3_effectTestStepDownMaxTwelve,
     x3_effectTestStepUpMaxTwelve,
     0},
    {x3_gEffectTestRotationSpeedLabelText,
     0,
     {0},
     0,
     1,
     x3_effectTestFloatBankBText,
     0,
     x3_effectTestStepDownMaxNine,
     x3_effectTestStepUpMaxNine,
     0},
    {x3_gEffectTestGridLabelText, 0, {0}, 3, 1, 0, 0, x3_channelTableToggleTerminator, x3_channelTableToggleTerminator, 0},
    {x3_gEffectTestClearColorLabelText, 0, {0}, 5, 1, 0, x3_channelTableEnterChild, 0, 0, 0x3EC660},
    {x3_gEffectTestScissoringLabelText, 0, {0}, 5, 1, 0, x3_channelTableEnterChild, 0, 0, 0x3EC9A0},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestLabelReset, 0, {0}, 5, 1, 0, x3_effectTestSetupChannels, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelSetSetupEntry[8] = {x3_gEffectTestOptionsTitleText, x3_gEffectTestSetupChannels, 0, 0, 0, 0, 0, 0};

f32 x3_gEffectTestFloatBankAValues[14] = {
    0.00100000005f, 0.00200000009f, 0.00499999989f, 0.00999999978f, 0.0199999996f, 0.0500000007f, 0.100000001f,
    0.200000003f,   0.5f,           1.0f,           2.0f,           5.0f,          10.0f,         0.0f};

f32 x3_gEffectTestFloatBankBValues[12] = {0.00100000005f, 0.00200000009f, 0.00499999989f, 0.00999999978f,
                                       0.0199999996f,  0.0500000007f,  0.100000001f,   0.200000003f,
                                       0.5f,           1.0f,           0.0f,           0.0f};

ChannelParams x3_gEffectTestChannelEnable[36] = {
    {x3_gEffectTestLabelBlurAmount,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3ED140},
    {x3_gEffectTestWaveBlurLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3ED840},
    {x3_gEffectTestWaveBlurSecondLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3EE260},
    {x3_gEffectTestDistortionLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3EE960},
    {x3_gEffectTestUndulationLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3EF100},
    {x3_gEffectTestUndulationSecondLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3EF940},
    {x3_gEffectTestRippleLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F02C0},
    {x3_gEffectTestRippleSecondLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F0C40},
    {x3_gEffectTestDepthOfFieldLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F1160},
    {x3_gEffectTestDepthOfFieldSecondLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F1540},
    {x3_gEffectTestSpecularLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F1E20},
    {x3_gEffectTestNoiseLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F2840},
    {x3_gEffectTestNoiseSecondLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F2F50},
    {x3_gEffectTestTorusLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F3AB8},
    {x3_gEffectTestBendLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F4398},
    {x3_gEffectTestHeatHazeLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F4F98},
    {x3_gEffectTestMosaicLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F5918},
    {x3_gEffectTestNegativePositiveLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F60E0},
    {x3_gEffectTestMonochromeLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F66A0},
    {x3_gEffectTestImageCorrectionLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F6C60},
    {x3_gEffectTestSoftLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F70E0},
    {x3_gEffectTestLaboratoryLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F8650},
    {x3_gEffectTestLaboratoryTwoLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3F9BF0},
    {x3_gEffectTestLaboratoryThreeLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3FB190},
    {x3_gEffectTestLaboratoryFourLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3FC730},
    {x3_gEffectTestLaboratoryFiveLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3FDCD0},
    {x3_gEffectTestLaboratorySixLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x3FF270},
    {x3_gEffectTestLaboratorySevenLabelText,
     0,
     {0},
     3,
     1,
     0,
     x3_channelTableEnterChild,
     x3_channelTableToggleTerminator,
     x3_channelTableToggleTerminator,
     0x400810},
    {x3_gEffectTestBlankText, 0, {0}, 5, 0, 0, 0, 0, 0, 0},
    {x3_gEffectTestCharacterLabelText,
     0,
     {0},
     0,
     1,
     x3_effectTestCharacterText,
     0,
     x3_effectTestCharacterStepDown,
     x3_effectTestCharacterStepUp,
     0},
    {x3_gEffectTestMapLabelText, 0, {0}, 0, 1, x3_effectTestMapText, 0, x3_effectTestMapStepDown, x3_effectTestMapStepUp, 0},
    {x3_gEffectTestOptionsLabelText, 0, {0}, 5, 1, 0, x3_channelTableEnterChild, 0, 0, 0x400E10},
    {x3_gEffectTestSpEnumerationLabelText, 0, {0}, 5, 1, 0, x3_slotHookNoop, 0, 0, 0},
    {x3_gEffectTestEncounterLabelText, 0, {0}, 5, 1, 0, x3_shatterTransitionStart, 0, 0, 0},
    {x3_gEffectTestExitLabelText, 0, {0}, 3, 1, x3_effectTestTextBlank, x3_effectTestRecordSetOn, 0, 0, 0},
    {0, 0, {0}, 5, 0, 0, 0, 0, 0, 0}};

s32 x3_gEffectTestChannelTable[8] = {x3_gEffectTestSettingsTitleText, x3_gEffectTestChannelEnable, 0, 0, 0, 0, 0, 0};

s32 x3_gEffectTestCharacterNames[6] = {x3_gEffectTestOpLabelOff,    x3_gEffectTestCastNameKosmos,   x3_gEffectTestCastNameRobo,
                                    x3_gEffectTestCastNameZohar, x3_gEffectTestCastNameNephilim, x3_gEffectTestCastNameZiggy};

s32 x3_gEffectTestMapNames[20] = {x3_gEffectTestOpLabelOff,
                               x3_gEffectTestAssetNameMom14,
                               x3_gEffectTestAssetNameMom24,
                               x3_gEffectTestAssetNameMom28,
                               x3_gEffectTestAssetNameOmg19,
                               0,
                               0,
                               0x53D358,
                               0,
                               0,
                               x3_debugMenuNoopHead,
                               x3_debugMenuNoopTail,
                               0,
                               0x53D368,
                               0,
                               0,
                               x3_debugMenuNoopHead,
                               0,
                               0,
                               0};

/* Not part of the effect test: these limits belong to the HUD of hudPanels.c; they sit here only because of the data
 * address order. */
s32 x3_gHudOffsetLimits[8] = {18, 0, 21, 19, 21, 44, 21, 69};

/* Menu texts and host file paths after the float format, in address order (effectTestInit reads the file paths). */
/* JP: ＥＸＩＴ　　　
 * EN: EXIT */
const char x3_gEffectTestExitLabelText[16] = "\xa3"
                                          "\xc5"
                                          "\xa3"
                                          "\xd8"
                                          "\xa3"
                                          "\xc9"
                                          "\xa3"
                                          "\xd4"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "";

/* JP: エンカウント　
 * EN: Encounter */
const char x3_gEffectTestEncounterLabelText[16] = "\xa5"
                                               "\xa8"
                                               "\xa5"
                                               "\xf3"
                                               "\xa5"
                                               "\xab"
                                               "\xa5"
                                               "\xa6"
                                               "\xa5"
                                               "\xf3"
                                               "\xa5"
                                               "\xc8"
                                               "\xa1"
                                               "\xa1"
                                               "";

/* JP: ＳＰ列挙　　　
 * EN: SP enumeration */
const char x3_gEffectTestSpEnumerationLabelText[16] = "\xa3"
                                                   "\xd3"
                                                   "\xa3"
                                                   "\xd0"
                                                   "\xce"
                                                   "\xf3"
                                                   "\xb5"
                                                   "\xf3"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "";

/* JP: オプション　　
 * EN: Options */
const char x3_gEffectTestOptionsLabelText[16] = "\xa5"
                                             "\xaa"
                                             "\xa5"
                                             "\xd7"
                                             "\xa5"
                                             "\xb7"
                                             "\xa5"
                                             "\xe7"
                                             "\xa5"
                                             "\xf3"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "\xa1"
                                             "";

/* JP: マップ　　　：
 * EN: Map: */
const char x3_gEffectTestMapLabelText[16] = "\xa5"
                                         "\xde"
                                         "\xa5"
                                         "\xc3"
                                         "\xa5"
                                         "\xd7"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa1"
                                         "\xa7"
                                         "";

/* JP: キャラ　　　：
 * EN: Character: */
const char x3_gEffectTestCharacterLabelText[16] = "\xa5"
                                               "\xad"
                                               "\xa5"
                                               "\xe3"
                                               "\xa5"
                                               "\xe9"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa1"
                                               "\xa7"
                                               "";

/* JP: 実験室７　　：
 * EN: Laboratory 7: */
const char x3_gEffectTestLaboratorySevenLabelText[16] = "\xbc"
                                                     "\xc2"
                                                     "\xb8"
                                                     "\xb3"
                                                     "\xbc"
                                                     "\xbc"
                                                     "\xa3"
                                                     "\xb7"
                                                     "\xa1"
                                                     "\xa1"
                                                     "\xa1"
                                                     "\xa1"
                                                     "\xa1"
                                                     "\xa7"
                                                     "";

/* JP: 実験室６　　：
 * EN: Laboratory 6: */
const char x3_gEffectTestLaboratorySixLabelText[16] = "\xbc"
                                                   "\xc2"
                                                   "\xb8"
                                                   "\xb3"
                                                   "\xbc"
                                                   "\xbc"
                                                   "\xa3"
                                                   "\xb6"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa7"
                                                   "";

/* JP: 実験室５　　：
 * EN: Laboratory 5: */
const char x3_gEffectTestLaboratoryFiveLabelText[16] = "\xbc"
                                                    "\xc2"
                                                    "\xb8"
                                                    "\xb3"
                                                    "\xbc"
                                                    "\xbc"
                                                    "\xa3"
                                                    "\xb5"
                                                    "\xa1"
                                                    "\xa1"
                                                    "\xa1"
                                                    "\xa1"
                                                    "\xa1"
                                                    "\xa7"
                                                    "";

/* JP: 実験室４　　：
 * EN: Laboratory 4: */
const char x3_gEffectTestLaboratoryFourLabelText[16] = "\xbc"
                                                    "\xc2"
                                                    "\xb8"
                                                    "\xb3"
                                                    "\xbc"
                                                    "\xbc"
                                                    "\xa3"
                                                    "\xb4"
                                                    "\xa1"
                                                    "\xa1"
                                                    "\xa1"
                                                    "\xa1"
                                                    "\xa1"
                                                    "\xa7"
                                                    "";

/* JP: 実験室３　　：
 * EN: Laboratory 3: */
const char x3_gEffectTestLaboratoryThreeLabelText[16] = "\xbc"
                                                     "\xc2"
                                                     "\xb8"
                                                     "\xb3"
                                                     "\xbc"
                                                     "\xbc"
                                                     "\xa3"
                                                     "\xb3"
                                                     "\xa1"
                                                     "\xa1"
                                                     "\xa1"
                                                     "\xa1"
                                                     "\xa1"
                                                     "\xa7"
                                                     "";

/* JP: 実験室２　　：
 * EN: Laboratory 2: */
const char x3_gEffectTestLaboratoryTwoLabelText[16] = "\xbc"
                                                   "\xc2"
                                                   "\xb8"
                                                   "\xb3"
                                                   "\xbc"
                                                   "\xbc"
                                                   "\xa3"
                                                   "\xb2"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa1"
                                                   "\xa7"
                                                   "";

/* JP: 実験室　　　：
 * EN: Laboratory: */
const char x3_gEffectTestLaboratoryLabelText[16] = "\xbc"
                                                "\xc2"
                                                "\xb8"
                                                "\xb3"
                                                "\xbc"
                                                "\xbc"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa7"
                                                "";

/* JP: ソフト　　　：
 * EN: Soft: */
const char x3_gEffectTestSoftLabelText[16] = "\xa5"
                                          "\xbd"
                                          "\xa5"
                                          "\xd5"
                                          "\xa5"
                                          "\xc8"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa7"
                                          "";

/* JP: 画像補正　　：
 * EN: Image correction: */
const char x3_gEffectTestImageCorrectionLabelText[16] = "\xb2"
                                                     "\xe8"
                                                     "\xc1"
                                                     "\xfc"
                                                     "\xca"
                                                     "\xe4"
                                                     "\xc0"
                                                     "\xb5"
                                                     "\xa1"
                                                     "\xa1"
                                                     "\xa1"
                                                     "\xa1"
                                                     "\xa1"
                                                     "\xa7"
                                                     "";

/* JP: モノクロ　　：
 * EN: Monochrome: */
const char x3_gEffectTestMonochromeLabelText[16] = "\xa5"
                                                "\xe2"
                                                "\xa5"
                                                "\xce"
                                                "\xa5"
                                                "\xaf"
                                                "\xa5"
                                                "\xed"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa7"
                                                "";

/* JP: ネガポジ　　：
 * EN: Negative/positive: */
const char x3_gEffectTestNegativePositiveLabelText[16] = "\xa5"
                                                      "\xcd"
                                                      "\xa5"
                                                      "\xac"
                                                      "\xa5"
                                                      "\xdd"
                                                      "\xa5"
                                                      "\xb8"
                                                      "\xa1"
                                                      "\xa1"
                                                      "\xa1"
                                                      "\xa1"
                                                      "\xa1"
                                                      "\xa7"
                                                      "";

/* JP: モザイク　　：
 * EN: Mosaic: */
const char x3_gEffectTestMosaicLabelText[16] = "\xa5"
                                            "\xe2"
                                            "\xa5"
                                            "\xb6"
                                            "\xa5"
                                            "\xa4"
                                            "\xa5"
                                            "\xaf"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa7"
                                            "";

/* JP: 陽炎　　　　：
 * EN: Heat haze: */
const char x3_gEffectTestHeatHazeLabelText[16] = "\xcd"
                                              "\xdb"
                                              "\xb1"
                                              "\xea"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa7"
                                              "";

/* JP: 屈曲　　　　：
 * EN: Bend: */
const char x3_gEffectTestBendLabelText[16] = "\xb6"
                                          "\xfe"
                                          "\xb6"
                                          "\xca"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa1"
                                          "\xa7"
                                          "";

/* JP: トーラス　　：
 * EN: Torus: */
const char x3_gEffectTestTorusLabelText[16] = "\xa5"
                                           "\xc8"
                                           "\xa1"
                                           "\xbc"
                                           "\xa5"
                                           "\xe9"
                                           "\xa5"
                                           "\xb9"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: ノイズ２　　：
 * EN: Noise 2: */
const char x3_gEffectTestNoiseSecondLabelText[16] = "\xa5"
                                                 "\xce"
                                                 "\xa5"
                                                 "\xa4"
                                                 "\xa5"
                                                 "\xba"
                                                 "\xa3"
                                                 "\xb2"
                                                 "\xa1"
                                                 "\xa1"
                                                 "\xa1"
                                                 "\xa1"
                                                 "\xa1"
                                                 "\xa7"
                                                 "";

/* JP: ノイズ　　　：
 * EN: Noise: */
const char x3_gEffectTestNoiseLabelText[16] = "\xa5"
                                           "\xce"
                                           "\xa5"
                                           "\xa4"
                                           "\xa5"
                                           "\xba"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa1"
                                           "\xa7"
                                           "";

/* JP: スペキュラー：
 * EN: Specular: */
const char x3_gEffectTestSpecularLabelText[16] = "\xa5"
                                              "\xb9"
                                              "\xa5"
                                              "\xda"
                                              "\xa5"
                                              "\xad"
                                              "\xa5"
                                              "\xe5"
                                              "\xa5"
                                              "\xe9"
                                              "\xa1"
                                              "\xbc"
                                              "\xa1"
                                              "\xa7"
                                              "";

/* JP: 被写界深度２：
 * EN: Depth of field 2: */
const char x3_gEffectTestDepthOfFieldSecondLabelText[16] = "\xc8"
                                                        "\xef"
                                                        "\xbc"
                                                        "\xcc"
                                                        "\xb3"
                                                        "\xa6"
                                                        "\xbf"
                                                        "\xbc"
                                                        "\xc5"
                                                        "\xd9"
                                                        "\xa3"
                                                        "\xb2"
                                                        "\xa1"
                                                        "\xa7"
                                                        "";

/* JP: 被写界深度　：
 * EN: Depth of field: */
const char x3_gEffectTestDepthOfFieldLabelText[16] = "\xc8"
                                                  "\xef"
                                                  "\xbc"
                                                  "\xcc"
                                                  "\xb3"
                                                  "\xa6"
                                                  "\xbf"
                                                  "\xbc"
                                                  "\xc5"
                                                  "\xd9"
                                                  "\xa1"
                                                  "\xa1"
                                                  "\xa1"
                                                  "\xa7"
                                                  "";

/* JP: 波紋２　　　：
 * EN: Ripple 2: */
const char x3_gEffectTestRippleSecondLabelText[16] = "\xc7"
                                                  "\xc8"
                                                  "\xcc"
                                                  "\xe6"
                                                  "\xa3"
                                                  "\xb2"
                                                  "\xa1"
                                                  "\xa1"
                                                  "\xa1"
                                                  "\xa1"
                                                  "\xa1"
                                                  "\xa1"
                                                  "\xa1"
                                                  "\xa7"
                                                  "";

/* JP: 波紋　　　　：
 * EN: Ripple: */
const char x3_gEffectTestRippleLabelText[16] = "\xc7"
                                            "\xc8"
                                            "\xcc"
                                            "\xe6"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa1"
                                            "\xa7"
                                            "";

/* JP: うねり２　　：
 * EN: Undulation 2: */
const char x3_gEffectTestUndulationSecondLabelText[16] = "\xa4"
                                                      "\xa6"
                                                      "\xa4"
                                                      "\xcd"
                                                      "\xa4"
                                                      "\xea"
                                                      "\xa3"
                                                      "\xb2"
                                                      "\xa1"
                                                      "\xa1"
                                                      "\xa1"
                                                      "\xa1"
                                                      "\xa1"
                                                      "\xa7"
                                                      "";

/* JP: うねり　　　：
 * EN: Undulation: */
const char x3_gEffectTestUndulationLabelText[16] = "\xa4"
                                                "\xa6"
                                                "\xa4"
                                                "\xcd"
                                                "\xa4"
                                                "\xea"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa7"
                                                "";

/* JP: 歪曲　　　　：
 * EN: Distortion: */
const char x3_gEffectTestDistortionLabelText[16] = "\xcf"
                                                "\xc4"
                                                "\xb6"
                                                "\xca"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa1"
                                                "\xa7"
                                                "";

/* JP: 波状ブラー２：
 * EN: Wave blur 2: */
const char x3_gEffectTestWaveBlurSecondLabelText[16] = "\xc7"
                                                    "\xc8"
                                                    "\xbe"
                                                    "\xf5"
                                                    "\xa5"
                                                    "\xd6"
                                                    "\xa5"
                                                    "\xe9"
                                                    "\xa1"
                                                    "\xbc"
                                                    "\xa3"
                                                    "\xb2"
                                                    "\xa1"
                                                    "\xa7"
                                                    "";

/* JP: 波状ブラー　：
 * EN: Wave blur: */
const char x3_gEffectTestWaveBlurLabelText[16] = "\xc7"
                                              "\xc8"
                                              "\xbe"
                                              "\xf5"
                                              "\xa5"
                                              "\xd6"
                                              "\xa5"
                                              "\xe9"
                                              "\xa1"
                                              "\xbc"
                                              "\xa1"
                                              "\xa1"
                                              "\xa1"
                                              "\xa7"
                                              "";

/* JP: 設定
 * EN: Settings */
const char x3_gEffectTestSettingsTitleText[8] = "\xc0"
                                             "\xdf"
                                             "\xc4"
                                             "\xea"
                                             "";

const char x3_gEffectTestCastNameZiggy[8] = "ZIGGY";

/* JP: ネピリム
 * EN: Nephilim */
const char x3_gEffectTestCastNameNephilim[16] = "\xa5"
                                             "\xcd"
                                             "\xa5"
                                             "\xd4"
                                             "\xa5"
                                             "\xea"
                                             "\xa5"
                                             "\xe0"
                                             "";

/* JP: ゾハル
 * EN: Zohar */
const char x3_gEffectTestCastNameZohar[8] = "\xa5"
                                         "\xbe"
                                         "\xa5"
                                         "\xcf"
                                         "\xa5"
                                         "\xeb"
                                         "";

/* JP: ロボ
 * EN: Robo */
const char x3_gEffectTestCastNameRobo[8] = "\xa5"
                                        "\xed"
                                        "\xa5"
                                        "\xdc"
                                        "";

const char x3_gEffectTestCastNameKosmos[8] = "KOS-MOS";

const char x3_gEffectTestAssetNameOmg19[8] = "OMG19";

const char x3_gEffectTestAssetNameMom28[8] = "MOM28";

const char x3_gEffectTestAssetNameMom24[8] = "MOM24";

const char x3_gEffectTestAssetNameMom14[8] = "MOM14";

const char x3_gEffectTestFilePathKosmosPxy[56] = "host0:/home/xeno/work/tetsuya/chara/C3kosmos01.pxy";

const char x3_gEffectTestFilePathKosmosTxy[56] = "host0:/home/xeno/work/tetsuya/chara/C3kosmos01.txy";

const char x3_gEffectTestFilePathPcr02aPxy[48] = "host0:/home/xeno/work/tetsuya/chara/pcr02a.pxy";

const char x3_gEffectTestFilePathPcr02aTxy[48] = "host0:/home/xeno/work/tetsuya/chara/pcr02a.txy";

const char x3_gEffectTestFilePathPxyMobj163[48] = "host0:/home/xeno/work/tetsuya/chara/mobj163.pxy";

const char x3_gEffectTestFilePathTxyMobj163[48] = "host0:/home/xeno/work/tetsuya/chara/mobj163.txy";

const char x3_gEffectTestFilePathPxyNephilim01[56] = "host0:/home/xeno/work/tetsuya/chara/nephilim01.pxy";

const char x3_gEffectTestFilePathTxyNephilim01[56] = "host0:/home/xeno/work/tetsuya/chara/nephilim01.txy";

const char x3_gEffectTestFilePathZiggyPxy[64] = "host0:/home/xeno/work/tetsuya/chara/fe_test/ziggy/ziggy.pxy";

const char x3_gEffectTestFilePathZiggyTxy[64] = "host0:/home/xeno/work/tetsuya/chara/fe_test/ziggy/ziggy.txy";

const char x3_gEffectTestFilePathZiggyXap[64] = "host0:/home/xeno/work/tetsuya/chara/fe_test/ziggy/ziggy.xap";

const char x3_gEffectTestFilePathZiggyXhr[64] = "host0:/home/xeno/work/tetsuya/chara/fe_test/ziggy/ziggy.xhr";

const char x3_gEffectTestFilePathZiggyEpf[64] = "host0:/home/xeno/work/tetsuya/chara/fe_test/ziggy/ziggy.epf";

const char x3_gEffectTestFilePathPxyE2Mom14[48] = "host0:/home/xeno/work/tetsuya/map/E2_MOM14.pxy";

const char x3_gEffectTestFilePathTxyE2Mom14[48] = "host0:/home/xeno/work/tetsuya/map/E2_MOM14.txy";

const char x3_gEffectTestFilePathPxyE2Mom24[48] = "host0:/home/xeno/work/tetsuya/map/E2_MOM24.pxy";

/* JP: host0:/home/xeno/work/tetsuya/map/E2_MOM24.txy\000\000  ある\n
 * EN: Map file path on the host, with a trailing 'aru' (is present) note. */
const char x3_gEffectTestFilePathTxyE2Mom24[56] = "host0:/home/xeno/work/tetsuya/map/E2_MOM24.txy\x00"
                                               "\x00"
                                               "  \xa4"
                                               "\xa2"
                                               "\xa4"
                                               "\xeb"
                                               "\n";
