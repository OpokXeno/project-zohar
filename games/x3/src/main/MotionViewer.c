#include "common.h"

#include "main/xenoActor.h"
#include "main/xeno_actor_motion.h"
#include "main/heap_test.h"

#include <stdio.h>
#include <string.h>

typedef unsigned char u8;

typedef int s32;

/* The motion viewer shows its actors through XenoActor: the four files are rsrc MDL, TEX, XHR and XAP. */
typedef XenoActor MotionViewerView;

/* Empty callback: the action of the MODEL VIEWER row of the debug launcher (debugTestMenuMain); that row runs nothing.
 */
void x3_motionViewerNoOp(void) {}

extern char x3_motionViewerMessageBuffer[];
extern s32 x3_gMotionViewerMessageFrames;

/* Shows text as the on-screen message: the frame counter is set to 0x3C and the text is copied into
 * motionViewerMessageBuffer. */
void x3_motionViewerSetMessage(const char *text) {
    x3_gMotionViewerMessageFrames = 0x3C;
    snprintf(x3_motionViewerMessageBuffer, 64, "%s", text);
}

void x3_xglFontPrintDirect(const char *text);
void x3_xglFontPrint(int x, int y, unsigned int color, const char *text);

/* Counts gMotionViewerMessageFrames down once per call. While frames remain, draws the fixed font-control line at (10,
 * 400) in white and then the message buffer; called once per frame by the motion viewer loop in motionViewerMenu.c. */
void x3_motionViewerDrawMessage(void) {
    s32 remaining;
    remaining = x3_gMotionViewerMessageFrames - 1;
    if (remaining < 0) {
        x3_gMotionViewerMessageFrames = 0;
        return;
    }
    x3_gMotionViewerMessageFrames = remaining;
    if (remaining <= 0) {
        return;
    }
    {
        x3_xglFontPrint(0xA, 0x190, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col1060f0;");
        x3_xglFontPrintDirect(x3_motionViewerMessageBuffer);
    }
}

void x3_assertFailed(const char *message, const char *file, int line);
int x3_xglDebFileRead(const char *name, void *fileBytes);
int x3_xglDebFileSize(const char *name);

/* Reads file fileName into a new block of heapId (its size plus 0x10 bytes) and returns the block, or 0 for an empty
 * file. A failed allocation asserts. */
void *x3_motionViewerLoadFile(s32 heapId, const char *fileName) {
    s32 fileSize;
    void *fileBuffer;

    fileBuffer = 0;
    fileSize = x3_xglDebFileSize(fileName);
    if (fileSize > 0) {
        fileBuffer = x3_RgHeapAllocById(heapId, fileSize + 0x10, "MotionViewer.euc.c", 0x86);
        if (fileBuffer == 0) {
            x3_assertFailed("pData", "MotionViewer.euc.c", 0x87);
        }
        x3_xglDebFileRead(fileName, fileBuffer);
    }
    return fileBuffer;
}

/* Frees the four data blocks of a view (pxy model, txy texture, xhr, xap motion) that are set and clears their fields.
 * A null view does nothing. */
void x3_motionViewerFreeBuffers(MotionViewerView *viewer) {
    static const s32 fileSlots[4] = {XAct_Rsrc_MDL, XAct_Rsrc_TEX, XAct_Rsrc_XHR, XAct_Rsrc_XAP};
    static const s32 freeLines[4] = {0x98, 0x9C, 0xA0, 0xA4};
    s32 i;

    if (viewer != 0) {
        for (i = 0; i < 4; i++) {
            if (viewer->rsrc[fileSlots[i]] != 0) {
                x3_RgHeapFree(viewer->rsrc[fileSlots[i]], "MotionViewer.euc.c", freeLines[i]);
                viewer->rsrc[fileSlots[i]] = 0;
            }
        }
    }
}

XenoActor *x3_XenoActorAlloc(void);
void x3_XenoActorRelease(XenoActor *actor);

/* Opens the .pxy model and .txy texture of fileName into *viewerSlot (a new view from XenoActorAlloc).
 * A missing extension or a failed load shows a message; a failed load also releases the slot. */
void x3_motionViewerOpenPxyTxy(MotionViewerView **viewerSlot, char *fileName) {
    char *extension;

    extension = strstr(fileName, ".pxy");
    if (extension == 0) {
        /* JP: PXYを選択してください
         * EN: Please select a PXY file. */
        x3_motionViewerSetMessage("PXY\244\362\301\252\302\362\244\267\244\306\244\257\244\300\244\265\244\244");
        return;
    }
    if (*viewerSlot != 0) {
        x3_motionViewerFreeBuffers(*viewerSlot);
        x3_XenoActorRelease(*viewerSlot);
        *viewerSlot = 0;
    }
    *viewerSlot = x3_XenoActorAlloc();
    extension[1] = 'p';
    extension[2] = 'x';
    extension[3] = 'y';
    (*viewerSlot)->rsrc[XAct_Rsrc_MDL] = x3_motionViewerLoadFile(1, fileName);
    if ((*viewerSlot)->rsrc[XAct_Rsrc_MDL] == 0) {
        /* JP: PXYがありません
         * EN: No PXY file. */
        x3_motionViewerSetMessage("PXY\244\254\244\242\244\352\244\336\244\273\244\363");
        x3_motionViewerFreeBuffers(*viewerSlot);
        x3_XenoActorRelease(*viewerSlot);
        *viewerSlot = 0;
        return;
    }
    extension[1] = 't';
    extension[2] = 'x';
    extension[3] = 'y';
    (*viewerSlot)->rsrc[XAct_Rsrc_TEX] = x3_motionViewerLoadFile(1, fileName);
    if ((*viewerSlot)->rsrc[XAct_Rsrc_TEX] == 0) {
        /* JP: TEXがありません
         * EN: No TEX file. */
        x3_motionViewerSetMessage("TEX\244\254\244\242\244\352\244\336\244\273\244\363");
        x3_motionViewerFreeBuffers(*viewerSlot);
        x3_XenoActorRelease(*viewerSlot);
        *viewerSlot = 0;
    }
}

extern u8 x3_motionViewerEmptyName[];

/* Opens the .pxy, .txy, .xhr and .xap files of fileName into *viewerSlot, the same way as motionViewerOpenPxyTxy.
 * Also copies the file name after the last '/' to baseName and calls XenoActorRebuildBuffers on the view. */
void x3_motionViewerOpenSet(MotionViewerView **viewerSlot, char *fileName, char *baseName) {
    char *extension;

    extension = strstr(fileName, ".pxy");
    if (extension == 0) {
        /* JP: PXYを選択してください
         * EN: Please select a PXY file. */
        x3_motionViewerSetMessage("PXY\244\362\301\252\302\362\244\267\244\306\244\257\244\300\244\265\244\244");
        return;
    }
    *baseName = x3_motionViewerEmptyName[0];
    if (*viewerSlot != 0) {
        x3_motionViewerFreeBuffers(*viewerSlot);
        x3_XenoActorRelease(*viewerSlot);
        *viewerSlot = 0;
    }
    *viewerSlot = x3_XenoActorAlloc();
    extension[1] = 'p';
    extension[2] = 'x';
    extension[3] = 'y';
    (*viewerSlot)->rsrc[XAct_Rsrc_MDL] = x3_motionViewerLoadFile(1, fileName);
    if ((*viewerSlot)->rsrc[XAct_Rsrc_MDL] == 0) {
        /* JP: PXYがありません
         * EN: No PXY file. */
        x3_motionViewerSetMessage("PXY\244\254\244\242\244\352\244\336\244\273\244\363");
        x3_motionViewerFreeBuffers(*viewerSlot);
        x3_XenoActorRelease(*viewerSlot);
        *viewerSlot = 0;
        return;
    }
    extension[1] = 't';
    extension[2] = 'x';
    extension[3] = 'y';
    (*viewerSlot)->rsrc[XAct_Rsrc_TEX] = x3_motionViewerLoadFile(1, fileName);
    if ((*viewerSlot)->rsrc[XAct_Rsrc_TEX] == 0) {
        /* JP: TEXがありません
         * EN: No TEX file. */
        x3_motionViewerSetMessage("TEX\244\254\244\242\244\352\244\336\244\273\244\363");
        x3_motionViewerFreeBuffers(*viewerSlot);
        x3_XenoActorRelease(*viewerSlot);
        *viewerSlot = 0;
        return;
    }
    extension[1] = 'x';
    extension[2] = 'h';
    extension[3] = 'r';
    (*viewerSlot)->rsrc[XAct_Rsrc_XHR] = x3_motionViewerLoadFile(1, fileName);
    if ((*viewerSlot)->rsrc[XAct_Rsrc_XHR] == 0) {
        /* JP: XHRがありません
         * EN: No XHR file. */
        x3_motionViewerSetMessage("XHR\244\254\244\242\244\352\244\336\244\273\244\363");
        x3_motionViewerFreeBuffers(*viewerSlot);
        x3_XenoActorRelease(*viewerSlot);
        *viewerSlot = 0;
        return;
    }
    extension[1] = 'x';
    extension[2] = 'a';
    extension[3] = 'p';
    (*viewerSlot)->rsrc[XAct_Rsrc_XAP] = x3_motionViewerLoadFile(2, fileName);
    extension[0] = 0;
    /* kept: the do-while (not while) decides the emitted loop shape */
    do {
        extension--;
    } while (*extension != '/');
    strcpy(baseName, extension + 1);
    x3_XenoActorRebuildBuffers(*viewerSlot);
}

/* Replaces the .xap motion of the open view with fileName, then sets the view's mode to 0. */
void x3_motionViewerLoadMotion(MotionViewerView **viewerSlot, char *fileName) {
    char messageText[64];
    char *extension;
    MotionViewerView *viewer;

    extension = strstr(fileName, ".xap");
    if (extension == 0) {
        /* JP: .xapではありません
         * EN: Not a .xap file. */
        sprintf(messageText, ".xap\244\307\244\317\244\242\244\352\244\336\244\273\244\363");
        x3_motionViewerSetMessage(messageText);
        return;
    }
    viewer = *viewerSlot;
    if (viewer == 0) {
        /* JP: モデルを読み込んでください
         * EN: Please load a model. */
        x3_motionViewerSetMessage(
            "\245\342\245\307\245\353\244\362\306\311\244\337\271\376\244\363\244\307\244\257\244\300\244\265\244\244");
        return;
    }
    if (viewer->rsrc[XAct_Rsrc_XAP] != 0) {
        x3_RgHeapFree(viewer->rsrc[XAct_Rsrc_XAP], "MotionViewer.euc.c", 0x136);
        (*viewerSlot)->rsrc[XAct_Rsrc_XAP] = 0;
    }
    extension[1] = 'x';
    extension[2] = 'a';
    extension[3] = 'p';
    (*viewerSlot)->rsrc[XAct_Rsrc_XAP] = x3_motionViewerLoadFile(2, fileName);
    x3_XenoActorRebuildBuffers(*viewerSlot);
    x3_XenoActorSetMode(*viewerSlot, 0);
}

char x3_motionViewerMessageBuffer[64] = {0};
s32 x3_gMotionViewerMessageFrames = 0;
u8 x3_motionViewerEmptyName[] = {0, 0, 0, 0, 0, 0, 0, 0};