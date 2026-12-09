#ifndef INCLUDE_MAIN_SAVE_SCREEN_H
#define INCLUDE_MAIN_SAVE_SCREEN_H

/* Functions of src/main/save_screen.c that other files call. */

/* Names of the debug test menu items (EUC-JP text, 0x10 or 0x18 bytes apart). */
extern const char x2_testUiItemNameText[];

/* Six bytes of saved maxima, one per party member that has them. */
typedef struct SaveTextMaximaBytes {
    signed char bytes[6];
} SaveTextMaximaBytes;

/* Runs the save/load screen; entryMode is reduced to a byte that selects the mode (callers pass 0 or 1). */
int x2_MenuFileMain(int entryMode);
/* Pre-captures the clean field thumbnail and sharper picture at main-menu entry for the Save card transition. */
void x2_savePreCaptureFieldThumbnail(void);
/* Discards any pre-captured field thumbnail and sharper picture when leaving the menu without opening Save. */
void x2_saveDiscardPreCapture(void);
/* Marks the next save-mode x2_MenuFileMain(0) call as opened directly from the main menu (already faded to black). */
void x2_saveSetFromMenu(int from_menu);
void x2_configScreenRun(void);
void x2_configScreenStateReset(void);
/* Copies the six saved maxima to dst; returns the byte at configNoticeShown (the caller tests its low two bits). */
signed char x2_oldDataMaximaCopy(SaveTextMaximaBytes *dst);

#endif /* INCLUDE_MAIN_SAVE_SCREEN_H */
