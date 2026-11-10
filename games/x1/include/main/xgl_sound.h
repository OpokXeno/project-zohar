#ifndef INCLUDE_MAIN_XGL_SOUND_H
#define INCLUDE_MAIN_XGL_SOUND_H

#include "main/xgl_cd.h"

/* Sequence (SMD) channels and sound effect (SED) banks held by SoundWork. */
#define SOUND_SEQUENCE_CHANNELS 8
#define SOUND_EFFECT_BANKS 16
/* The SE queue is 0x800 bytes of 32-byte packets. */
#define SOUND_SE_PACKET_COUNT 64
#define SOUND_SE_QUEUE_BYTES 0x800U
/* A bank, sequence or effect handle that holds no data. */
#define SOUND_HANDLE_NONE 0xFFFF
/* MIDI-style volume 0..127. */
#define SOUND_VOLUME_RANGE 0x80
#define SOUND_VOLUME_MAX 0x7F
/* SoundStream.playback.type. */
#define SOUND_STREAM_NONE 0
#define SOUND_STREAM_PCM 1
#define SOUND_STREAM_VAG_STEREO 2
#define SOUND_STREAM_VAG_MULTI 3

typedef struct SoundChannelEntry {
    unsigned short _unmodeled_00;
    unsigned short sequence;
} SoundChannelEntry;

typedef struct SoundEffectBankEntry {
    unsigned short handle;
    unsigned short file_handle;
} SoundEffectBankEntry;

typedef struct SePacket {
    short command;
    unsigned char unmodeled_02[14];
    int arguments[4];
} SePacket;

/*
 * Sound stream 0: its CD stream, which the CD layer opens, reads and closes, and its
 * playback state. The original kept the playback state in the slot of the CD stream's
 * alternate ring, which a sound stream does not use.
 */
typedef struct SoundStream {
    CdStreamParam cd;
    struct {
        unsigned char type; /* 0 none, 1 pcm, 2 vag stereo, 3 vag multi */
        unsigned char segment_index;
        unsigned char *playback_buffer;
    } playback;
} SoundStream;

struct x1_SoundWork {
    SoundChannelEntry channels[SOUND_SEQUENCE_CHANNELS];
    /* xglSoundInitial resets exactly these banks. */
    SoundEffectBankEntry effect_banks[SOUND_EFFECT_BANKS];
    SoundStream stream;
    int packet_count;
    /*
     * The SE queue: 64 fixed-size packets, 0x800 bytes. xglMakeSePacket accepts one packet
     * more than that, which the original wrote past the end of the queue and sent with the
     * others. The queue has room for it here.
     */
    SePacket packets[SOUND_SE_PACKET_COUNT + 1];
};

extern int x1_xglSoundStreamMain(void);
extern void x1_xglSoundEffectNormalID(int sound_id, int variant);
void x1_xglSoundEffectStopID(int soundEffectId, int source);
void x1_xglSoundSendEffect(void *swd, void *sed, int bank);

/* Functions and data used by other translation units. */
extern struct x1_SoundWork x1_SoundWork;
void x1_xglSoundEffectPosID(int soundEffectId, const float *position, int use_update_packet, int source);
void x1_xglSoundEffectNormalDirect(int effect_id);
void x1_xglSoundEffectStopBank(int bank);
void x1_xglSoundEffectParamID(int soundEffectId, int volume, int pan, int pitch);
void x1_xglSoundStreamStop(int stream);
extern int x1_xglSoundSendSwd(void *swd, int bank);
/* The original leaves the sequence result word in v0, including 0xffff
 * when no sequence data is supplied. */
int x1_xglSoundSendSmd2(void *smd, int bank);
extern void x1_xglSoundSequenceStop2(int channel);
void x1_xglSoundSequenceNormal2(int channel, int volume);
void x1_xglSoundStreamMute(void);
void x1_xglSoundStreamOpenVagStereoParam(int stream, const char *source, int pitch, int volume);
int x1_xglSoundEffectCheckID(int soundEffectId);
void x1_xglSoundSequenceNormal(int volume);
extern void x1_xglSoundSequenceFadeOut2(int channel, int time);
void x1_xglSoundStreamOpenVagMultiParam(int stream, const char *source, int pitch, int volume, int pan);

#endif /* INCLUDE_MAIN_XGL_SOUND_H */
