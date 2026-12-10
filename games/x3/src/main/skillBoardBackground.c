#include "common.h"
#include "main/nml_model_set.h"
#include "main/xgl_matrix_stack.h"
#include "main/fontQueue.h"
#include "main/xc_decode.h"
#include "x3_frame.h"

extern unsigned char x3_gSkillBgFile[];
extern u8 *x3_gOptionalBlocksSource;
extern void *x3_gSkillBgTexture;
extern void *x3_gSkillBgModel;
extern s8 x3_gOptionalBlocksLoadState;

/* Section offsets of the skill board background file (mnu\skillbg.bin) that xcLocatePayload returns for gSkillBgFile.
 */
typedef struct SkillBgSections {
    s32 primaryOffset;   /* +0x00 */
    s32 hasPrimary;      /* +0x04 */
    s32 secondaryOffset; /* +0x08 */
    s32 hasSecondary;    /* +0x0C */
} SkillBgSections;

/* Locates the two sections of the skill board background in gSkillBgFile (through xcLocatePayload): the first (a model)
 * goes to gSkillBgModel, the second (its texture) to gSkillBgTexture; each is 0 when absent. Then sets the load state
 * to 3. */
void x3_skillBgLoadSections(void) {
    SkillBgSections *optionalBlocks;
    u8 *optionalBase;
    u8 *primaryBlock;
    u8 *secondaryBlock;
    s32 hasSecondary;

    x3_gOptionalBlocksSource = x3_gSkillBgFile;
    x3_xcLocatePayload(&optionalBlocks, x3_gSkillBgFile);
    optionalBase = (u8 *)optionalBlocks;
    primaryBlock = 0;
    secondaryBlock = 0;
    if (optionalBlocks->hasPrimary != 0) {
        primaryBlock = optionalBase + optionalBlocks->primaryOffset;
    }
    hasSecondary = optionalBlocks->hasSecondary != 0;
    x3_gSkillBgModel = primaryBlock;
    if (hasSecondary) {
        secondaryBlock = optionalBase + optionalBlocks->secondaryOffset;
    }
    x3_gSkillBgTexture = secondaryBlock;
    x3_gOptionalBlocksLoadState = 3;
}

/* Empty body in the source. */
void x3_skillBgClearEmpty(void) {}

/* Empty body in the source. */
void x3_skillBgFlushEmpty(void) {}

/* Non-zero once the skill board background is loaded: gOptionalBlocksLoadState is 3 or more (set by
 * skillBgLoadSections). */
s32 x3_skillBgIsReady(void) {
    return x3_gOptionalBlocksLoadState >= 3;
}

/* The translation of the background: x 0, y -1, z 16, w 1 (the original keeps it as two 64-bit words). */
static const Vector4 x3_gOptionalBlocksDrawOffset = {0.0f, -1.0f, 16.0f, 1.0f};

void x3_xglMatrixStackUnit(void);
void x3_nmlModelSetDrawMatrix(Matrix4 matrix);
void x3_nmlModelSetStencil(int stencil);
void x3_nmlModelSetTransparency(float transparency);
void x3_nmlModelSetTexture(TxyBlock *block);
int x3_pxySubmitModel(PxyModelHeader *modelHeader);

/* Draws the skill board background when it is loaded: the first section is the model, the second its texture, drawn
 * with a fixed tilt of -0.6283 rad (-36 degrees about the x axis) and a transparency that follows the font fade. Every
 * call then queues a black sprite with fontQueueSpriteBlack. */
void x3_skillBgDraw(void) {
    Matrix4 matrix;

    x3_frame_set_cinema(0);
    if (x3_gOptionalBlocksLoadState == 3) {
        x3_xglMatrixStackUnit();
        x3_xglMatrixStackTrans(&x3_gOptionalBlocksDrawOffset);
        x3_xglMatrixStackRotX(-0.62831855f);
        x3_xglMatrixStackSave(matrix);
        x3_nmlModelSetDrawMatrix(matrix);
        x3_nmlModelSetStencil(1);
        x3_nmlModelSetTransparency(x3_xglFontGetAlphaScale() * 0.0078125f);
        x3_nmlModelSetTexture((TxyBlock *)x3_gSkillBgTexture);
        x3_pxySubmitModel((PxyModelHeader *)x3_gSkillBgModel);
        x3_pxyFlush();
    }
    x3_fontQueueSpriteBlack();
}

_Alignas(16) unsigned char x3_gSkillBgFile[45056] = {0};

u8 *x3_gOptionalBlocksSource = 0;

void *x3_gSkillBgTexture = 0;

void *x3_gSkillBgModel = 0;

s8 x3_gOptionalBlocksLoadState = 0;
