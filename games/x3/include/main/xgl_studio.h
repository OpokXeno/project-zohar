#ifndef INCLUDE_MAIN_XGL_STUDIO_H
#define INCLUDE_MAIN_XGL_STUDIO_H

typedef int s32;

/* Makes studio record number studio_index (0xD80 bytes each in gStudioRecords) the current studio. */
void x3_setCurrentStudio(s32 studio_index);

void x3_xglStudioMainCameraInit(void);

void x3_xglStudioReset(void);

#endif /* INCLUDE_MAIN_XGL_STUDIO_H */
