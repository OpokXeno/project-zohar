/* header_harvest: hand-maintained (ov01 logo.c, shared with title.c). */
#ifndef INCLUDE_OV01_LOGO_H
#define INCLUDE_OV01_LOGO_H

#include "shared.h"

/* The card states of xglMcMain (one value per slot). */
#define LOGO_MC_STATUS_READY 1
#define LOGO_MC_STATUS_UNFORMATTED 2
#define LOGO_MC_STATUS_ERROR 0x80
#define LOGO_MC_STATUS_BUSY 0xFF

/* The word xglMcMain returns, read as the states of the two slots. */
typedef union McSlotState {
    int value;
    struct {
        short slot0;
        short slot1;
    } pair;
} McSlotState;

/* The buffer the list and exist requests of the card checks of the logo and the title answer into. */
extern unsigned char x3_gMcDirectoryBuffer[0x2000];

/* The device check of a frame: runs the card service, ends the frame and returns the card state word. */
int x3_device_check_sync(void);
/* Waits for the pad layer, runs the memory card check and the credit pictures: the first screens after boot. */
void x3_LogoFirst(void);
/* The credit pictures of mnu\credit.bin. */
void x3_logoShowSlides(void);
void x3_logoRequestResidentFiles(void);

#endif /* INCLUDE_OV01_LOGO_H */
