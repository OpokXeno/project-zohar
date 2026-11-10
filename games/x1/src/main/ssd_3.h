/*
 * TU-local declarations of main/tu114 (src/main/ssd_3.c).
 */

#ifndef SRC_MAIN_SSD_3_H
#define SRC_MAIN_SSD_3_H

#include "main/ssd_init.h"

/*
 * RssdStrWork keeps the chunk size the game opened its streams with: SsdInitPcmStream
 * stores its first argument in pcm_channel, SsdInitVagStreamStereo and SsdInitVagStreamMono
 * store theirs in vag_channel. Nothing reads either field back.
 */
typedef struct RssdStreamWork {
    int pcm_channel;
    int vag_channel;
} RssdStreamWork;

#endif /* SRC_MAIN_SSD_3_H */
