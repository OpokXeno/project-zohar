#ifndef SSD_SEC_H
#define SSD_SEC_H

#include "ssd/ssd.h"

/* "seds" effect file signature and "sseq" signature of the effect sequence record (file byte order). */
#define SSD_EFFECT_DATA_SIGNATURE 0x73646573
#define SSD_EFFECT_SEQUENCE_SIGNATURE 0x71657373

/* Sequence id of the effect sequence. */
#define SSD_EFFECT_SEQUENCE_ID 0xf000

/* SsdEffectPlayParam.flags */
#define SSD_EFFECT_FLAG_STOP_ANY_MODE 0x4
#define SSD_EFFECT_FLAG_LOW_TRACKS 0x20

/* Tracks below this index serve the effects played with SSD_EFFECT_FLAG_LOW_TRACKS. */
#define SSD_EFFECT_LOW_TRACK_COUNT 24

/*
 * Header of a "seds" effect file followed by its effect offset table. The driver links the
 * loaded files through the 32-bit word at 0x30 of the header. The original stored the
 * address of the next file there. Here the word holds the next file's offset in the
 * driver's main memory arena (x1_SsdPtrToOffset), 0 for the end of the list, so the header
 * keeps the layout of the file.
 */
struct SsdEffectData {
    unsigned int magic;
    unsigned char unmodeled_04[4];
    unsigned int size;
    unsigned char unmodeled_0c[2];
    unsigned short file_id;
    unsigned char unmodeled_10[10];
    unsigned short effect_count;
    unsigned short bank_id;
    unsigned char unmodeled_1e[18];
    unsigned int next;
    unsigned short effect_offsets[0];
};

typedef struct SsdEffectEntry {
    unsigned char flags;
    unsigned char volume;
    unsigned char priority;
    unsigned char track_count;
    unsigned char unmodeled_04[4];
    unsigned short track_offsets[0];
} SsdEffectEntry;

typedef struct SsdEffectPlayParam {
    unsigned int effect_id;
    int mode;
    unsigned short bank_id;
    unsigned char start_track;
    unsigned char track_count;
    unsigned char first_track;
    unsigned char priority;
    unsigned char volume;
    unsigned char pan;
    unsigned char flags;
    SsdEffectEntry *effect_data;
} SsdEffectPlayParam;

/* Functions and data used by other translation units. */
SsdSequence *x1_SsdMakeEffectSequenceRec(int track_count, int first_voice);
int x1_SsdPlaySeqEffectNormal(SsdEffectPlayParam *play);
int x1_SsdSaechSeqFreeTrack(SsdEffectPlayParam *play);
void x1_ssd_SsdStopEffect(int effect, int mode);
int x1_ssd_SsdAddEffectData(SsdEffectData *effect);
void x1_ssd_SsdDisposeEffectData(int file_id);
int x1_ssd_SsdCheckEffectData(int file_id);
void x1_ssd_SsdPlayEffectNormal(unsigned int effect, int mode);
void x1_ssd_SsdPlayEffectParam(unsigned int effect_id, int volume, int pan, int mode);
int x1_ssd_SsdSetEffectParam(unsigned int effect_id, int volume, int pan, int mode);
void x1_ssd_SsdSetPlayEffectParam(unsigned int effect, int volume, int pan, int mode);
void x1_ssd_SsdStopAllEffect(void);
void x1_ssd_SsdFadeoutEffect(unsigned int effect_id, int duration, int mode);
void x1_ssd_SsdFadeoutEffectFileID(int file_id, int duration);
void x1_ssd_SsdContinueOneEffect(unsigned int effect_id, int duration, int mode);
int x1_ssd_SsdCheckPlayEffectAll(void);
int x1_ssd_SsdCheckPlayEffect(unsigned int effect_id, int mode);
int x1_ssd_SsdCheckPlayEffectFileID(int file_id);
void x1_ssd_SsdPlayWaveNormal(unsigned int wave, int mode);
void x1_ssd_SsdPlayWaveParam(unsigned int wave, int volume, int pan, int mode);
void x1_ssd_SsdStopWave(int effect, int mode);

#endif
