/* header_harvest: hand-maintained (owner header of the notice box of databaseScreen.c, also used by the Segment File and
 * the data mode). */
#ifndef INCLUDE_MAIN_NOTICEBOX_H
#define INCLUDE_MAIN_NOTICEBOX_H

#include "shared.h"
#include "main/njPlane.h"
#include "main/njString.h"

/* The notice box: box geometry, two planes (box and title bar) and the body string. Built by noticeBoxInit,
 * noticeBoxSetTitle, noticeBoxLayout and noticeBoxDraw. */
typedef struct NoticeBox {
    s32 boxX;
    s32 boxY;
    s32 boxWidth;
    s32 boxHeight;
    s32 colourWord; /* 0x00FFFF00 stored by noticeBoxInit */
    s32 lineCount;
    NjPlaneWithTail plane0;
    NjPlaneWithTail plane1;
    NjString textRecord;
    const char *title; /* stored by noticeBoxSetTitle when not null */
} NoticeBox;

void x3_noticeBoxInit(NoticeBox *box);
void x3_noticeBoxSetTitle(NoticeBox *box, const char *newTitle);
void x3_noticeBoxLayout(NoticeBox *box, const char *body);
void x3_noticeBoxDraw(NoticeBox *box);

#endif
