#include "common.h"
#include "ssd_3.h"
#include "main/ssd_3.h"
#include "ssd/ssd_pcm.h"
#include "ssd/ssd_strm.h"
#include "ssd/ssd_vag.h"

/*
 * The stream entry points. A stream of the game is a ring of chunks in front of the
 * driver's stream: the game opens it with a chunk size and a slot count, queues chunks
 * while the status reports free slots, and the driver's stream takes one chunk per half
 * buffer it plays (see ssd/ssd_strm.h).
 */

/* Defined in the driver's ssd_vag.c. No driver header declares them. */
void x1_ssd_SsdSetVagStreamPitch(int channel, int pitch);
void x1_ssd_SsdSetVagStreamPanpot(int channel, int pan);

static RssdStreamWork RssdStrWork;

/* Opens the raw sample stream with a ring of `slots` chunks of `chunk_size` bytes. */
void x1_SsdInitPcmStream(int chunk_size, int slots) {
    RSSD_CALL(x1_SsdInitEEPcmStream(chunk_size, slots));
    RssdStrWork.pcm_channel = chunk_size;
}

void x1_SsdDisposePcmStream(void) {
    RSSD_CALL(x1_SsdDisposeEEPcmStream());
}

void x1_SsdPlayPcmStream(int volume, int duration) {
    RSSD_CALL(x1_ssd_SsdPlayPcmStream(volume, duration));
}

void x1_SsdStopPcmStream(int duration) {
    RSSD_CALL(x1_ssd_SsdStopPcmStream(duration));
}

/* Queues the whole chunks of data that the ring has room for. */
void x1_SsdSetPcmStreamData(void *data, int size) {
    RSSD_CALL(x1_SsdSetEEPcmStreamData(data, size));
}

/* Asks for the stream's status word, which the reply holds: bit 0 playing, free ring slots from bit 8 up. */
int x1_SsdGetPcmStreamStatus(void) {
    RSSD_CALL_VALUE(x1_SsdGetEEPcmStreamStatus());
    return 0;
}

void x1_SsdSetPcmStreamVolume(int volume, int duration) {
    RSSD_CALL(x1_ssd_SsdSetPcmStreamVolume(volume, duration));
}

/*
 * Opens a stereo VAG stream with a ring of `slots` chunks of `chunk_size` bytes. A chunk
 * holds 1024-byte blocks, left then right. The mono variant opens `channels` rings.
 */
void x1_SsdInitVagStreamStereo(int chunk_size, int slots) {
    RSSD_CALL(x1_SsdInitEEVagStreamStereo(chunk_size, slots));
    RssdStrWork.vag_channel = chunk_size;
}

void x1_SsdInitVagStreamMono(int chunk_size, int channels, int slots) {
    RSSD_CALL(x1_SsdInitEEVagStreamMono(chunk_size, channels, slots));
    RssdStrWork.vag_channel = chunk_size;
}

void x1_SsdDisposeVagStream(void) {
    RSSD_CALL(x1_SsdDisposeEEVagStream());
}

/* Starts the stream at `pitch` and fades its volume to `volume` over `ticks`. */
void x1_SsdPlayVagStream(int volume, int ticks, int pitch) {
    RSSD_CALL(x1_SsdPlayEEVagStream(volume, ticks, pitch));
}

/* Fades the stream out over `ticks`. With 0 it stops at once and its rings are emptied. */
void x1_SsdStopVagStream(int ticks) {
    RSSD_CALL(x1_SsdStopEEVagStream(ticks));
}

void x1_SsdSetVagStreamDataStereo(int channel, const void *data, int size) {
    RSSD_CALL(x1_SsdSetEEVagStreamDataStereo(channel, data, size));
}

void x1_SsdSetVagStreamDataMono(int channel, const void *data, int size) {
    RSSD_CALL(x1_SsdSetEEVagStreamDataMono(channel, data, size));
}

/*
 * Asks for the stereo stream's status word, which the reply holds as its value and as its
 * first argument word: bit 0 playing, bit 1 data queued, free ring slots from bit 8 up.
 */
int x1_SsdGetVagStreamStatusStereo(void) {
    RssdRpcResponse *reply = x1_RssdCallBegin(1);

    if (reply != 0) {
        reply->value = x1_SsdGetEEVagStreamStatusStereo();
        if (reply->value != -1)
            reply->arguments[0] = reply->value;
        x1_RssdCallEnd();
    }
    return 0;
}

/*
 * Asks for the status word of one channel. The reply holds it as its value, and the
 * channel's pitch, volume and pan in its argument words 1 to 3.
 */
int x1_SsdGetVagStreamStatusMono(int channel) {
    RssdRpcResponse *reply = x1_RssdCallBegin(1);

    if (reply != 0) {
        reply->arguments[0] = channel;
        reply->value =
            x1_SsdGetEEVagStreamStatusMono(channel, &reply->arguments[1], &reply->arguments[2], &reply->arguments[3]);
        x1_RssdCallEnd();
    }
    return 0;
}

/* The same request as SsdGetVagStreamStatusMono. */
int x1_SsdGetVagStreamParam(int channel) {
    return x1_SsdGetVagStreamStatusMono(channel);
}

/* Asks for the status words of all channels, which the reply holds in its argument words. */
int x1_SsdGetVagStreamStatusAll(void) {
    RssdRpcResponse *reply = x1_RssdCallBegin(1);

    if (reply != 0) {
        reply->value = x1_SsdGetEEVagStreamStatusAll(reply->arguments, 4);
        x1_RssdCallEnd();
    }
    return 0;
}

/* Sets the pitch of a VAG stream channel. The driver takes no duration. */
void x1_SsdSetVagStreamPitch(int channel, int pitch, int duration) {
    RSSD_CALL(x1_ssd_SsdSetVagStreamPitch(channel, pitch));
}

void x1_SsdSetVagStreamVolume(int channel, int volume, int ticks) {
    RSSD_CALL(x1_ssd_SsdSetVagStreamVolume(channel, volume, ticks));
}

/* Sets the pan of a VAG stream channel. The driver takes no duration. */
void x1_SsdSetVagStreamPanpot(int channel, int panpot, int duration) {
    RSSD_CALL(x1_ssd_SsdSetVagStreamPanpot(channel, panpot));
}

void x1_SsdSetVagStreamParam(int channel, int pitch, int volume, int pan) {
    RSSD_CALL(x1_ssd_SsdSetVagStreamParam(channel, pitch, volume, pan));
}

/* Empties the ring of one channel, or of all channels when channel is negative. */
void x1_SsdClearStreamRingBuffer(int channel) {
    RSSD_CALL(x1_SsdEEClearRingBuffer(channel));
}
