#ifndef INCLUDE_MAIN_CAMERATRACK_H
#define INCLUDE_MAIN_CAMERATRACK_H

typedef int s32;

/* A global fade request: no camera index is involved (cameras.md). */
void x3_globalFadeStart(s32 fadeFrames);

void x3_cameraTracksUpdate(void);

#endif /* INCLUDE_MAIN_CAMERATRACK_H */
