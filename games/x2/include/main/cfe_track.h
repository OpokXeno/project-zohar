#ifndef INCLUDE_MAIN_CFE_TRACK_H
#define INCLUDE_MAIN_CFE_TRACK_H

/* Functions of src/main/cfe_track.c that other files call. */

#include "main/cfe_list.h"

void x2_cfeTrackUpdateDirections(CfeTrackNode *track);
void x2_cfeChainUnwrapAngles(CfeTrackNode *node);
float x2_cfeTrackSample(CfeTrackNode *track, int time);
float x2_cfeTrackSampleStep(CfeTrackNode *track, int time);
/* PORT: the track's value at a time between two ticks, as x2_cfeTrackSample gives it at a tick. */
float x2_cfeTrackSampleAt(CfeTrackNode *track, float time);

#endif /* INCLUDE_MAIN_CFE_TRACK_H */
