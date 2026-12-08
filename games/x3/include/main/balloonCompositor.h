#ifndef INCLUDE_MAIN_BALLOONCOMPOSITOR_H
#define INCLUDE_MAIN_BALLOONCOMPOSITOR_H

void x3_balloonBatchPendingClear(void);
void x3_balloonBatchAppendHeader(void *textStep);
void x3_balloonPrintText(const char *text, const char *highlight);

void x3_balloonBatchFlushIfPending(void);

#endif /* INCLUDE_MAIN_BALLOONCOMPOSITOR_H */
