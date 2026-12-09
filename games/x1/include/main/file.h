#ifndef INCLUDE_MAIN_FILE_H
#define INCLUDE_MAIN_FILE_H

extern int x1_MenuFileMain(int mode);
void x1_endBackTexDraw(unsigned char *color);
/* PORT: pre-captures the clean field framebuffer before the main menu draws over it so that
 * opening the save screen directly from the menu's Save row reuses the field snapshot without
 * rendering intermediate field frames. */
void x1_FilePreCaptureFieldSnapshot(void);
void x1_FileDiscardPreCapture(void);
void x1_FileSetFromMenu(int from_menu);

#endif /* INCLUDE_MAIN_FILE_H */
