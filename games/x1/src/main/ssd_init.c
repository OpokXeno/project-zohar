#include "common.h"
#include "shared.h"
#include "ssd_init.h"
#include "main/ssd_init.h"
#include "main/ssd_1.h"
#include "ssd/ssd_err.h"
#include "ssd/ssd_init.h"
#include "ssd/ssd_strm.h"

/* Defined in the driver's ssd_err.c and ssd_init.c. No driver header declares them. */
int x1_SsdGetFuncErrorCode(void);
void *x1_ssd_SsdQuit(void);

const char x1_rssdBindErrorFormat[32] = "Rssd(%04x) bind error !\n";

static RssdWorkFlags RssdWork;

/*
 * Starts the sound hardware layer and the driver over a work area of init_size bytes.
 * Returns at once when already ready.
 *
 * The original started two threads for the traffic with the sound processor, sent the init
 * request and waited for the driver's first notification, which carried the tick rate. The
 * driver starts inside this call here. Without a voice bank the driver stays off: every
 * later call does nothing and the game runs silent.
 */
void x1_SsdInit(int init_size) {
    void *memory;

    if (RssdWork.flags & RSSD_FLAG_READY)
        return;

    memset(&RssdWork, 0, sizeof(RssdWork));
    RssdWork.init_parameter = init_size;
    /* A bank that is already there was given by the program that renders it itself. */
    if (x1_sound_hw_bank() == 0) {
        if (x1_sound_hw_start() != 0) {
            printf(x1_rssdBindErrorFormat, 0);
            RssdWork.response.result = -1;
            return;
        }
        RssdWork.owns_hardware = 1;
    }
    x1_sound_hw_lock();
    memory = x1_sound_hw_alloc((unsigned int)init_size);
    if (memory != 0 && x1_ssd_SsdInit(memory, (unsigned int)init_size, 0) == 0) {
        x1_sound_hw_free(memory);
        memory = 0;
    }
    x1_sound_hw_unlock();
    if (memory == 0) {
        printf(x1_rssdBindErrorFormat, 1);
        RssdWork.response.result = -1;
        if (RssdWork.owns_hardware)
            x1_sound_hw_stop();
        RssdWork.owns_hardware = 0;
        return;
    }
    RssdWork.driver_memory = memory;
    /* What the driver's first notification reported. */
    RssdWork.sample_rate = X1_SOUND_HW_TICK_RATE;
    RssdWork.request_channel_count = X1_SOUND_HW_TICK_FRAMES;
    RssdWork.flags = RSSD_FLAG_READY;
}

/* Shuts the driver down, frees its work area and clears the driver flags. */
void x1_SsdQuit(void) {
    if (!(RssdWork.flags & RSSD_FLAG_READY))
        return;
    x1_sound_hw_lock();
    x1_SsdDisposeEEPcmStream();
    x1_SsdDisposeEEVagStream();
    x1_ssd_SsdQuit();
    x1_sound_hw_unlock();
    x1_sound_hw_free(RssdWork.driver_memory);
    RssdWork.driver_memory = 0;
    if (RssdWork.owns_hardware)
        x1_sound_hw_stop();
    RssdWork.owns_hardware = 0;
    RssdWork.flags = 0;
}

RssdRpcResponse *x1_RssdCallBegin(int has_value) {
    if (!(RssdWork.flags & RSSD_FLAG_READY))
        return 0;
    x1_sound_hw_lock();
    x1_SsdResetFuncErrorCode();
    if (has_value)
        RssdWork.flags |= RSSD_FLAG_SUCCESS;
    else
        RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    memset(&RssdWork.response, 0, sizeof(RssdWork.response));
    return &RssdWork.response;
}

/*
 * Completes a call: keeps the driver's error code in the reply, then reports a status (-1
 * on an error, else flag bit 5) through the registered one-shot completion callback.
 */
void x1_RssdCallEnd(void) {
    RssdCompleteCallback *callback;
    void *argument;
    int status;

    RssdWork.response.result = (short)x1_SsdGetFuncErrorCode();
    if (RssdWork.response.result != 0)
        status = -1;
    else
        status = (RssdWork.flags >> RSSD_FLAG_SUCCESS_SHIFT) & 1;
    callback = RssdWork.complete_callback;
    argument = RssdWork.callback_arg;
    RssdWork.complete_callback = 0;
    x1_sound_hw_unlock();
    if (callback != 0)
        callback(status, &RssdWork.response, argument);
}

int x1_RssdResultValue(void) {
    return RssdWork.response.value;
}

/*
 * Runs the game's callbacks for the driver's notifications. The original received them as
 * requests from the sound processor, on a thread of their own, some time after the event.
 * Here they wait until the game asks once per frame: the stream end callback once per
 * channel whose data ran out, the sampling callbacks once per notification.
 */
void x1_RssdDispatchEvents(void) {
    int finished;
    int channel;

    if (!(RssdWork.flags & RSSD_FLAG_READY))
        return;
    x1_sound_hw_lock();
    finished = x1_SsdEETakeStreamFinished();
    x1_sound_hw_unlock();

    if (RssdWork.stream_end_callback != 0) {
        for (channel = 0; channel < RSSD_STREAM_CHANNELS; channel++) {
            if ((finished >> channel) & 1)
                RssdWork.stream_end_callback(channel, RssdWork.stream_end_callback_arg);
        }
    }
    x1_RssdDispatchSampleEvents();
}

/*
 * Returns the status of the last call: 0 when it was a call that reports a value, 1 when
 * not. Stores the reply value in *value when value is given. The original returned a
 * negative status while the call was pending. A call is complete when it returns, so the
 * wait loops of the callers end at their first test.
 */
int x1_SsdGetResultValue(int *value) {
    int result;

    result = (RssdWork.flags & RSSD_FLAG_SUCCESS) == 0;
    if (value != 0)
        *value = RssdWork.response.value;
    return result;
}

/* Like SsdGetResultValue, but copies the whole last reply into *out. */
int x1_SsdGetResultParam(RssdRpcResponse *out) {
    *out = RssdWork.response;
    return (RssdWork.flags & RSSD_FLAG_SUCCESS) == 0;
}

/*
 * Keeps a callback for requests of the driver that this file does not handle itself. No
 * such request is left: the callback is stored and never called.
 */
void x1_SsdSetServerCallback(RssdServerCallback *callback, void *arg) {
    RssdWork.server_callback = callback;
    RssdWork.server_callback_arg = arg;
}

void x1_SsdSetFuncCallback(RssdCompleteCallback *callback, void *arg) {
    RssdWork.complete_callback = callback;
    RssdWork.callback_arg = arg;
}

void x1_SsdSetStreamEndCallback(RssdStreamEndCallback *callback, void *arg) {
    RssdWork.stream_end_callback = callback;
    RssdWork.stream_end_callback_arg = arg;
}

void x1_SsdResume(void) {
    RSSD_CALL(x1_ssd_SsdResume());
}

void x1_SsdSuspend(void) {
    RSSD_CALL(x1_ssd_SsdSuspend());
}
