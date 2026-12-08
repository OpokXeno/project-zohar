#ifndef INCLUDE_MAIN_MESSAGECONTROL_H
#define INCLUDE_MAIN_MESSAGECONTROL_H

#include "shared.h"

typedef struct XglPacket XglPacket;

/* Origin of the window being drawn and its display mode: the record the text drawing reads (gWindowParams). */
typedef struct WindowParams {
    f32 originX;
    f32 originY;
    s32 displayMode;
} WindowParams;

extern WindowParams x3_gWindowParams[1];

/* A call deferred to the end of the window being drawn. The original queued a function and one argument word for the
 * scratch packet batch of the window, and the function wrote its packets into that batch. Here the function draws at
 * once when the queue runs, in queue order, and arg is the pointer the original passed as its word. */
typedef void (*X3DeferredCall)(void *arg);

/* Queues callback with its arg for scratchBatchRunCallbacks. A full queue (7 entries) drops it. */
void x3_scratchBatchQueueCallback(X3DeferredCall callback, void *arg);
void x3_scratchBatchRunCallbacks(void);
void x3_scratchBatchQueueClear(void);

void x3_messageParamsSet(s32 displayMode, f32 originX, f32 originY);
void x3_messageSystemInit(void);
void x3_messageSystemBegin(void);
void x3_messageSystemStep(void);
void x3_messageSystemShutdown(void);
void x3_messageFrameDraw(XglPacket *packet);
void x3_messageFrameDimSet(f32 alpha);

/* Puts an active draw list entry (a text step or a selection box) into the first free slot of the draw list. */
void x3_drawListInsert(void *drawObject);

void x3_itemNotice(const char *label, const char *itemName, s32 amount);
void x3_moneyNotice(const char *label, s32 amount);

#endif /* INCLUDE_MAIN_MESSAGECONTROL_H */
