/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_MAIN_TEXTSTEPSTATE_H
#define INCLUDE_MAIN_TEXTSTEPSTATE_H

#include "main/textStep.h"

/* The state machine of a text step runs on the text step record itself (the original read it through a second view). */
void x3_textStepStateUpdate(TextStep *textStep);
void x3_textStepHoldCountdown(TextStep *textStep);
void x3_textStepFlashFrameAdvance(TextStep *textStep);
void x3_textStepOpenTimerAdvance(TextStep *textStep);
void x3_textStepCloseTimerTick(TextStep *textStep);
void x3_textStepChangeProgressAdvance(TextStep *textStep);
void x3_textStepUpdateWaitState(TextStep *textStep);
void x3_textStepPollPadInput(TextStep *textStep);
void x3_textStepSkipAll(TextStep *textStep);
void x3_textStepCompletionCheck(TextStep *textStep);
void x3_textStepTryResolveWait(TextStep *textStep);

#endif /* INCLUDE_MAIN_TEXTSTEPSTATE_H */
