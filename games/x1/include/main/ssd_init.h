#ifndef INCLUDE_MAIN_SSD_INIT_H
#define INCLUDE_MAIN_SSD_INIT_H

/*
 * The game's entry points of the sound driver.
 *
 * The original ran the driver on the sound processor. Each Ssd function of the main program
 * packed its arguments into a request, sent it there, waited until the call had completed
 * and kept the reply. Here the driver is part of the program: each of these functions takes
 * the driver mutex, calls the driver's function of the same meaning and keeps the reply
 * record that SsdGetResultValue and SsdGetResultParam read.
 */

/* RssdWork.flags bits. */
#define RSSD_FLAG_READY 0x1    /* the driver is started */
#define RSSD_FLAG_SUCCESS 0x20 /* bit 5: the last call was one that reports a value */
#define RSSD_FLAG_SUCCESS_SHIFT 5

/* A wave bank goes to the driver in pieces of this size. */
#define RSSD_TRANSFER_MAX 0x10000

/* Sound stream channels reported by the stream end callback's mask. */
#define RSSD_STREAM_CHANNELS 4

/*
 * The 32-byte reply record of a call.
 *
 * error_code was the request's command number echoed back, negative while no reply had
 * arrived. A call completes before it returns here, so it is never negative. result is the
 * driver's function error code after the call, 0 for none. value is the call's result for
 * the calls that report one. arguments are the four argument words, which some calls use
 * for more results.
 */
typedef struct RssdRpcResponse {
    short error_code; /* +0x00 */
    short result;     /* +0x02: nonzero -> error status (-1) */
    int _unmodeled_04;
    int value;     /* +0x08: command result value */
    int data_size; /* +0x0c */
    int arguments[4];
} RssdRpcResponse;

typedef void RssdCompleteCallback(int status, RssdRpcResponse *response, void *arg);
typedef void RssdServerCallback(unsigned int command, void *request, void *arg);
typedef void RssdStreamEndCallback(int channel, void *arg);

/* The state of the game's side of the driver calls. */
typedef struct RssdWorkFlags {
    int flags;
    int init_parameter;          /* SsdInit argument: the size of the driver's work area */
    unsigned short sample_rate;  /* driver ticks per second, used by SsdGetTimeCode */
    short request_channel_count; /* output frames per driver tick */
    void *driver_memory;         /* the driver's work area */
    int owns_hardware;           /* SsdInit started the hardware layer and SsdQuit stops it */
    RssdServerCallback *server_callback;
    void *server_callback_arg;
    RssdCompleteCallback *complete_callback; /* one-shot, cleared after use */
    void *callback_arg;
    RssdRpcResponse response; /* the reply of the last call */
    RssdStreamEndCallback *stream_end_callback;
    void *stream_end_callback_arg;
} RssdWorkFlags;

/*
 * Brackets of one driver call. x1_RssdCallBegin takes the driver mutex, clears the driver's
 * function error code and the reply record, and notes whether the call reports a value.
 * It returns the reply record to fill, or null without taking the mutex when the driver is
 * not started. x1_RssdCallEnd stores the driver's function error code in the reply,
 * releases the mutex and runs the one-shot completion callback.
 */
RssdRpcResponse *x1_RssdCallBegin(int has_value);
void x1_RssdCallEnd(void);

/* A driver call without a result, and one whose result is the reply's value. */
#define RSSD_CALL(call)                                                                                                \
    do {                                                                                                               \
        if (x1_RssdCallBegin(0) != 0) {                                                                                \
            call;                                                                                                      \
            x1_RssdCallEnd();                                                                                          \
        }                                                                                                              \
    } while (0)
#define RSSD_CALL_VALUE(call)                                                                                          \
    do {                                                                                                               \
        RssdRpcResponse *rssd_reply = x1_RssdCallBegin(1);                                                             \
        if (rssd_reply != 0) {                                                                                         \
            rssd_reply->value = (call);                                                                                \
            x1_RssdCallEnd();                                                                                          \
        }                                                                                                              \
    } while (0)

/* The value of the last reply, for the functions that return it. */
int x1_RssdResultValue(void);

/* Runs the callbacks for what the driver reported since the last frame: stream channels
 * whose data ran out and the sampling notifications. Called once per frame by the game. */
void x1_RssdDispatchEvents(void);

/* Functions and data used by other translation units. */
void x1_SsdInit(int init_size);
void x1_SsdQuit(void);
int x1_SsdGetResultValue(int *value);
int x1_SsdGetResultParam(RssdRpcResponse *out);
void x1_SsdSetServerCallback(RssdServerCallback *callback, void *arg);
void x1_SsdSetFuncCallback(RssdCompleteCallback *callback, void *arg);
void x1_SsdSetStreamEndCallback(RssdStreamEndCallback *callback, void *arg);
void x1_SsdResume(void);
void x1_SsdSuspend(void);

#endif /* INCLUDE_MAIN_SSD_INIT_H */
