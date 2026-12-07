#include "common.h"

typedef int s32;

static s32 gTalkPartner;

/* Sets gTalkPartner, the current talk partner, to -1 (none). */
void x3_talkPartnerReset(void) {
    gTalkPartner = -1;
}

s32 x3_fieldAiTalkRunning(void);
s32 x3_rgDispModelTalkPartnerKey(void);

/* Refreshes gTalkPartner, the current talk partner: -1 while scene bit 1 is set, otherwise the target key that
 * rgDispModel matched (see rgDispModelTalkPartnerKey). */
void x3_talkPartnerRefresh(void) {
    if (x3_fieldAiTalkRunning() != 0) {
        gTalkPartner = -1;
    } else {
        gTalkPartner = x3_rgDispModelTalkPartnerKey();
    }
}

extern unsigned short gPadDataPressed[];
s32 x3_keywordLabelTextCopy(char *buffer, s32 index);

/* KeyWait helper: takes the current talk partner when the pad bit 0x80 is pressed and the name of its follow slot
 * equals wantedName: stores it in *takenPartner and clears gTalkPartner. Returns 1 when taken, 0 otherwise. */
s32 x3_talkPartnerTakeByName(s32 *takenPartner, const char *wantedName) {
    char partnerName[48];

    if (gTalkPartner == -1) {
        return 0;
    }
    if ((gPadDataPressed[0] & 0x80) == 0) {
        return 0;
    }
    if (x3_keywordLabelTextCopy(partnerName, gTalkPartner) == 0) {
        return 0;
    }
    if (strcmp(wantedName, partnerName) != 0) {
        return 0;
    }
    *takenPartner = gTalkPartner;
    gTalkPartner = -1;
    return 1;
}

/* Returns gTalkPartner: the current talk partner, or -1 when none. */
s32 x3_talkPartnerGet(void) {
    return gTalkPartner;
}

void x3_keywordLabelsClear(void);

/* Clears the follow slots (keywordLabelsClear, the slots that carry the names of the people); gTalkPartner is not
 * changed. */
void x3_followSlotsClearAll(void) {
    x3_keywordLabelsClear();
}

/* .sbss, autobss: the uninitialized data of this file, in address order (gTalkPartner, the talk partner). */
static s32 gTalkPartner;
