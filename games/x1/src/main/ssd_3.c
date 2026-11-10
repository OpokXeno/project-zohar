#include "common.h"
#include "ssd_3.h"
#include "main/ssd_3.h"

enum {
    RSSD_CMD_INIT_PCM_STREAM = 0xa0,
    RSSD_CMD_DISPOSE_PCM_STREAM = 0xa1,
    RSSD_CMD_PLAY_PCM_STREAM = 0xa2,
    RSSD_CMD_STOP_PCM_STREAM = 0xa3,
    RSSD_CMD_GET_PCM_STREAM_STATUS = 0xa5,
    RSSD_CMD_SET_PCM_STREAM_VOLUME = 0xa6,
    RSSD_CMD_CLEAR_STREAM_RING_BUFFER = 0xa8,
    RSSD_CMD_INIT_VAG_STREAM_STEREO = 0xb0,
    RSSD_CMD_INIT_VAG_STREAM_MONO = 0xb1,
    RSSD_CMD_DISPOSE_VAG_STREAM = 0xb2,
    RSSD_CMD_PLAY_VAG_STREAM = 0xb3,
    RSSD_CMD_STOP_VAG_STREAM = 0xb4,
    RSSD_CMD_GET_VAG_STREAM_STATUS_STEREO = 0xb7,
    RSSD_CMD_GET_VAG_STREAM_STATUS_MONO = 0xb8,
    RSSD_CMD_GET_VAG_STREAM_PARAM = 0xb8,
    RSSD_CMD_SET_VAG_STREAM_PITCH = 0xba,
    RSSD_CMD_SET_VAG_STREAM_VOLUME = 0xbb,
    RSSD_CMD_SET_VAG_STREAM_PANPOT = 0xbc,
    RSSD_CMD_GET_VAG_STREAM_STATUS_ALL = 0xbe
};

enum {
    RSSD_CMD_SET_PCM_STREAM_DATA = 0xa4,
    RSSD_CMD_SET_VAG_STREAM_DATA_STEREO = 0xb5,
    RSSD_CMD_SET_VAG_STREAM_DATA_MONO = 0xb6,
    RSSD_CMD_SET_VAG_STREAM_PARAM = 0xbd
};

/*
 * Initialises a PCM stream on `channel` with `volume`. The channel is kept in
 * RssdStrWork.pcm_channel.
 */
void x1_SsdInitPcmStream(int channel, int volume) {
    RssdRequest request;

    request.arg[0].value = channel;
    request.arg[1].value = volume;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_INIT_PCM_STREAM, &request, 0, 0);
    x1_RssdStrWork.pcm_channel = channel;
}

void x1_SsdDisposePcmStream(void) {
    RssdRequest request;

    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_DISPOSE_PCM_STREAM, &request, 0, 0);
}

void x1_SsdPlayPcmStream(int channel, int loop) {
    RssdRequest request;

    request.arg[0].value = channel;
    request.arg[1].value = loop;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_PLAY_PCM_STREAM, &request, 0, 0);
}

void x1_SsdStopPcmStream(int channel) {
    RssdRequest request;

    request.arg[0].value = channel;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_STOP_PCM_STREAM, &request, 0, 0);
}

void x1_SsdSetPcmStreamData(void *data, int size) {
    RssdRequest request;

    request.arg[0].pointer = data;
    request.arg[1].value = size;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_SET_PCM_STREAM_DATA, &request, data, size);
}

int x1_SsdGetPcmStreamStatus(void) {
    RssdRequest request;

    x1_RssdWork.flags |= RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_GET_PCM_STREAM_STATUS, &request, 0, 0);
    return 0;
}

void x1_SsdSetPcmStreamVolume(int channel, int volume) {
    RssdRequest request;

    request.arg[0].value = channel;
    request.arg[1].value = volume;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_SET_PCM_STREAM_VOLUME, &request, 0, 0);
}

/*
 * Initialises a stereo VAG stream on `channel` with `volume`. The channel is
 * kept in RssdStrWork.vag_channel. The mono variant also takes a pan.
 */
void x1_SsdInitVagStreamStereo(int channel, int volume) {
    RssdRequest request;

    request.arg[0].value = channel;
    request.arg[1].value = volume;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_INIT_VAG_STREAM_STEREO, &request, 0, 0);
    x1_RssdStrWork.vag_channel = channel;
}

void x1_SsdInitVagStreamMono(int channel, int volume, int pan) {
    RssdRequest request;

    request.arg[0].value = channel;
    request.arg[1].value = volume;
    request.arg[2].value = pan;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_INIT_VAG_STREAM_MONO, &request, 0, 0);
    x1_RssdStrWork.vag_channel = channel;
}

void x1_SsdDisposeVagStream(void) {
    RssdRequest request;

    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_DISPOSE_VAG_STREAM, &request, 0, 0);
}

void x1_SsdPlayVagStream(int channel, int x1_start, int loop) {
    RssdRequest request;

    request.arg[0].value = channel;
    request.arg[1].value = x1_start;
    request.arg[2].value = loop;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_PLAY_VAG_STREAM, &request, 0, 0);
}

void x1_SsdStopVagStream(int channel) {
    RssdRequest request;

    request.arg[0].value = channel;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_STOP_VAG_STREAM, &request, 0, 0);
}

void x1_SsdSetVagStreamDataStereo(int channel, int address, int size) {
    RssdRequest request;

    request.arg[0].value = channel;
    request.arg[1].value = address;
    request.arg[2].value = size;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_SET_VAG_STREAM_DATA_STEREO, &request, (void *)address, size);
}

void x1_SsdSetVagStreamDataMono(int channel, int address, int size) {
    RssdRequest request;

    request.arg[0].value = channel;
    request.arg[1].value = address;
    request.arg[2].value = size;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_SET_VAG_STREAM_DATA_MONO, &request, (void *)address, size);
}

int x1_SsdGetVagStreamStatusStereo(void) {
    RssdRequest request;

    x1_RssdWork.flags |= RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_GET_VAG_STREAM_STATUS_STEREO, &request, 0, 0);
    return 0;
}

int x1_SsdGetVagStreamStatusMono(int channel) {
    RssdRequest request;

    request.arg[0].value = channel;
    x1_RssdWork.flags |= RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_GET_VAG_STREAM_STATUS_MONO, &request, 0, 0);
    return 0;
}

/* Same command byte (0xb8) and body shape as SsdGetVagStreamStatusMono. */
int x1_SsdGetVagStreamParam(int channel) {
    RssdRequest request;

    request.arg[0].value = channel;
    x1_RssdWork.flags |= RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_GET_VAG_STREAM_PARAM, &request, 0, 0);
    return 0;
}

int x1_SsdGetVagStreamStatusAll(void) {
    RssdRequest request;

    x1_RssdWork.flags |= RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_GET_VAG_STREAM_STATUS_ALL, &request, 0, 0);
    return 0;
}

/* Sets the pitch of a VAG stream. `duration` is the third command argument. */
void x1_SsdSetVagStreamPitch(int channel, int pitch, int duration) {
    RssdRequest request;

    request.arg[0].value = channel;
    request.arg[1].value = pitch;
    request.arg[2].value = duration;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_SET_VAG_STREAM_PITCH, &request, 0, 0);
}

void x1_SsdSetVagStreamVolume(int channel, int volume, int pan) {
    RssdRequest request;

    request.arg[0].value = channel;
    request.arg[1].value = volume;
    request.arg[2].value = pan;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_SET_VAG_STREAM_VOLUME, &request, 0, 0);
}

void x1_SsdSetVagStreamPanpot(int channel, int panpot, int duration) {
    RssdRequest request;

    request.arg[0].value = channel;
    request.arg[1].value = panpot;
    request.arg[2].value = duration;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_SET_VAG_STREAM_PANPOT, &request, 0, 0);
}

void x1_SsdSetVagStreamParam(int channel, int parameter, int value, int duration) {
    RssdRequest request;

    request.arg[0].value = channel;
    request.arg[1].value = parameter;
    request.arg[2].value = value;
    request.arg[3].value = duration;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_SET_VAG_STREAM_PARAM, &request, 0, 0);
}

void x1_SsdClearStreamRingBuffer(int channel) {
    RssdRequest request;

    request.arg[0].value = channel;
    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_CLEAR_STREAM_RING_BUFFER, &request, 0, 0);
}
