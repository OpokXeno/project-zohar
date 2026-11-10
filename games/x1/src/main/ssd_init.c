#include "common.h"
#include "shared.h"
#include "ssd_init.h"
#include "main/ssd_init.h"

/* Commands the IOP sends to RssdSifRpcServer (the SPU read and next-wave ones echo the client command id). */
enum {
    RSSD_SERVER_STREAM_END = 10,
    RSSD_SERVER_SPU_READ = 27,
    RSSD_SERVER_NEXT_WAVE = 37,
    RSSD_SERVER_SAMPLE_DMA = 218,
    RSSD_SERVER_SAMPLE_KEYOFF = 219,
    RSSD_SERVER_BUSY = 4096
};

/* SIF RPC ids of the IOP sound driver's client and server. */
#define RSSD_RPC_CLIENT_ID 2304
#define RSSD_RPC_SERVER_ID 2305
/* Buffers are aligned to 64 bytes inside their storage. */
#define RSSD_BUFFER_ALIGN 64
#define RSSD_CLIENT_STORAGE_BYTES 65600
#define RSSD_SERVER_STORAGE_BYTES 65568
#define RSSD_THREAD_STACK_BYTES 16384
#define RSSD_THREAD_PRIORITY 6
/* Sound stream channels reported by the stream-end callback bitmask. */
#define RSSD_STREAM_CHANNELS 4

extern const char x1_rssdBindErrorFormat[];
extern const char x1_rssdSifTransferSizeOverMessage[];
extern const char x1_rssdGetResultErrorMessage[32];
extern void *_gp;

extern void sceSifRegisterRpc(void *server, int rpc_number, void *(*function)(), void *buffer, void *(*cfunction)(),
                              void *cbuffer, void *queue);

void x1_RssdBusy(RssdRequest *request);
void x1_RssdSpuRead(RssdRequest *request);

void *x1_RssdSifRpcServer(unsigned int command, void *data, int size);

/* libkernel syscall stub. */
extern int iSignalSema(int sema_id);
extern void SleepThread(void);

/* RssdInitIop sets up the IOP sound RPC client; sceSifRpcLoop is the SCE SDK SIF RPC server loop. */
extern void x1_RssdInitIop(void);
extern void sceSifRpcLoop(void *queue);

/*
 * libkernel syscall stubs.
 */
extern int DeleteSema(int sema_id);
extern int DeleteThread(int thread_id);
extern int TerminateThread(int thread_id);

/* RssdFuncCallCompleted polls the pending RPC call (defined below); sceSifRemoveRpc is the SCE SDK RPC server
 * deregistration call. */
extern int x1_RssdFuncCallCompleted(int status);
extern void *sceSifRemoveRpc(void *sd, void *qd);

/* SIF RPC middleware bulk memory copy. */
extern void x1_SsdCopyMemory(void *dst, void *src, int size);
extern int printf(const char *format, ...);
extern int SignalSema(int sema_id);
extern int CreateSema(SsdSemaCreateInfo *sema);
extern int CreateThread(SsdThreadCreateInfo *thread);
extern int StartThread(int thread_id, void *args);
extern int WaitSema(int sema_id);

extern void x1_RSsdSifRpcThread(void);
extern void x1_RssdBackNextWaveThread(void);

const char x1_rssdSifTransferSizeOverMessage[32] = "Rssd sif transfer size over !!\n";

const char x1_rssdBindErrorFormat[32] = "Rssd(%04x) bind error !\n";

const char x1_rssdGetResultErrorMessage[32] = "Rssd get result error !\n";

static unsigned char MYclientPtr[RSSD_CLIENT_STORAGE_BYTES];

static unsigned char MYserverPtr[RSSD_SERVER_STORAGE_BYTES];

static unsigned char MYthreadStack[RSSD_THREAD_STACK_BYTES];

static unsigned char MYwaveTransThStack[RSSD_THREAD_STACK_BYTES];

/* Initializes the IOP sound RPC state and starts its RPC and next-wave threads. Returns at once when already ready. */
void x1_SsdInit(int init_size) {
    SsdSemaCreateInfo sema;
    SsdThreadCreateInfo thread;
    void *gp_value;

    if (x1_RssdWork.flags & RSSD_FLAG_READY)
        return;

    x1_RssdWork.rpc_buffer_size = RSSD_TRANSFER_MAX;
    sema.init_count = 1;
    sema.max_count = 1;
    x1_RssdWork.client_buffer_base = MYclientPtr;
    x1_RssdWork.server_buffer_base = MYserverPtr;
    x1_RssdWork.init_parameter = init_size;
    sema.option = 0;
    x1_RssdWork.response_source =
        (RssdRpcResponse *)(((unsigned int)MYclientPtr + RSSD_BUFFER_ALIGN - 1) & -RSSD_BUFFER_ALIGN);
    x1_RssdWork.server_buffer = (void *)(((unsigned int)MYserverPtr + RSSD_BUFFER_ALIGN - 1) & -RSSD_BUFFER_ALIGN);
    x1_RssdWork.flags = 0;
    x1_RssdWork.request_parameter = 0;
    x1_RssdWork.sample_rate = 0;
    x1_RssdWork.request_channel_count = 0;
    x1_RssdWork.request_size = 0;
    x1_RssdWork.server_call_count = 0;
    x1_RssdWork.server_callback = 0;
    x1_RssdWork.server_callback_arg = 0;
    x1_RssdWork.complete_callback = 0;
    x1_RssdWork.callback_arg = 0;
    x1_RssdWork.stream_end_callback = 0;
    x1_RssdWork.stream_end_callback_arg = 0;
    x1_RssdWork.sema_id = CreateSema(&sema);

    sema.max_count = 1;
    sema.init_count = 0;
    sema.option = 0;
    x1_RssdWork.busy_sema_id = CreateSema(&sema);

    /* Start the RPC thread, then the next-wave thread. */
    x1_RssdWork.rpc_thread_stack = MYthreadStack;
    thread.func = x1_RSsdSifRpcThread;
    thread.stack = x1_RssdWork.rpc_thread_stack;
    thread.stack_size = RSSD_THREAD_STACK_BYTES;
    thread.initial_priority = RSSD_THREAD_PRIORITY;
    gp_value = &_gp;
    thread.gp_reg = gp_value;
    thread.option = 0;
    x1_RssdWork.rpc_thread_id = CreateThread(&thread);
    StartThread(x1_RssdWork.rpc_thread_id, 0);

    x1_RssdWork.next_wave_thread_stack = MYwaveTransThStack;
    thread.func = x1_RssdBackNextWaveThread;
    thread.stack = x1_RssdWork.next_wave_thread_stack;
    thread.stack_size = RSSD_THREAD_STACK_BYTES;
    thread.initial_priority = RSSD_THREAD_PRIORITY;
    thread.gp_reg = gp_value;
    thread.option = 0;
    x1_RssdWork.next_wave_thread_id = CreateThread(&thread);
    StartThread(x1_RssdWork.next_wave_thread_id, 0);

    /* Wait for the first busy notification, then delete the semaphore. */
    WaitSema(x1_RssdWork.busy_sema_id);
    DeleteSema(x1_RssdWork.busy_sema_id);
}

/* Sends the quit command, removes the RPC server and stops both threads, then clears the driver flags. */
void x1_SsdQuit(void) {
    RssdRequest request;

    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_QUIT, &request, 0, 0);
    x1_RssdFuncCallCompleted(1);
    DeleteSema(x1_RssdWork.sema_id);
    sceSifRemoveRpc(x1_RssdWork.rpc_server, x1_RssdWork.rpc_queue);
    TerminateThread(x1_RssdWork.rpc_thread_id);
    DeleteThread(x1_RssdWork.rpc_thread_id);
    TerminateThread(x1_RssdWork.next_wave_thread_id);
    DeleteThread(x1_RssdWork.next_wave_thread_id);
    x1_RssdWork.flags = 0;
}

/*
 * Initializes the IOP sound RPC client, then runs the SIF RPC receive loop
 * on the queue reserved at RssdWork.rpc_queue. It never returns.
 */
void x1_RSsdSifRpcThread(void) {
    x1_RssdInitIop();
    sceSifRpcLoop(x1_RssdWork.rpc_queue);
}

/* Binds the RPC client, registers the RPC server and sends the init command. Returns early when the bind fails. */
void x1_RssdInitIop(void) {
    RssdRequest request;

    if (sceSifBindRpc(x1_RssdWork.rpc_client, RSSD_RPC_CLIENT_ID, 1) < 0)
        return;
    while (sceSifCheckStatRpc(x1_RssdWork.rpc_client) != 0)
        ;
    if (x1_RssdWork.rpc_client_serve == 0) {
        printf(x1_rssdBindErrorFormat, RSSD_RPC_CLIENT_ID);
        return;
    }
    x1_RssdWork.flags = RSSD_FLAG_READY;
    sceSifSetRpcQueue(x1_RssdWork.rpc_queue, GetThreadId());
    sceSifRegisterRpc(x1_RssdWork.rpc_server, RSSD_RPC_SERVER_ID, x1_RssdSifRpcServer, x1_RssdWork.server_buffer, 0, 0,
                      x1_RssdWork.rpc_queue);
    request.arg[0].value = x1_RssdWork.init_parameter;
    x1_RssdCallFunc(RSSD_CMD_INIT, &request, 0, 0);
}

/* SIF RPC server entry for commands from the IOP. Handles the busy, SPU read, next-wave, sample and stream-end commands
 * and passes other commands to the server callback. */
void *x1_RssdSifRpcServer(unsigned int command, void *data, int size) {
    RssdRpcResponse *packet = data;
    RssdRequest *request = data;
    int channel;

    x1_RssdWork.server_packet = *packet;
    x1_RssdWork.server_packet.error_code = command;
    x1_RssdWork.server_packet.result = 0;
    x1_RssdWork.server_call_count++;
    switch (command) {
    case RSSD_SERVER_BUSY: x1_RssdBusy(data); break;
    case RSSD_SERVER_SPU_READ: x1_RssdSpuRead(data); break;
    case RSSD_SERVER_NEXT_WAVE: x1_RssdBackgroundNextWave(data); break;
    case RSSD_SERVER_SAMPLE_DMA:
        if (x1_RssdWork.sample_dma_callback != 0)
            x1_RssdWork.sample_dma_callback(x1_RssdWork.sample_dma_callback_arg);
        break;
    case RSSD_SERVER_SAMPLE_KEYOFF:
        if (x1_RssdWork.sample_keyoff_callback != 0)
            x1_RssdWork.sample_keyoff_callback(0, x1_RssdWork.sample_keyoff_callback_arg);
        break;
    case RSSD_SERVER_STREAM_END:
        if (x1_RssdWork.stream_end_callback != 0) {
            for (channel = 0; channel < RSSD_STREAM_CHANNELS; channel++) {
                if ((request->arg[0].value >> channel) & 1)
                    x1_RssdWork.stream_end_callback(channel, x1_RssdWork.stream_end_callback_arg);
            }
        }
        break;
    default:
        if (x1_RssdWork.server_callback != 0)
            x1_RssdWork.server_callback(command, data, x1_RssdWork.server_callback_arg);
        break;
    }
    return data;
}

/* Records the busy request's parameters and signals busy_sema_id. */
void x1_RssdBusy(RssdRequest *request) {
    int request_size;
    short request_channel_count;

    x1_RssdWork.flags |= RSSD_FLAG_BUSY;
    x1_RssdWork.request_parameter = request->arg[0].value;
    request_channel_count = request->arg[2].rate_channel.request_channel_count;
    request_size = request->arg[3].value;
    x1_RssdWork.sample_rate = request->arg[2].rate_channel.sample_rate;
    x1_RssdWork.request_channel_count = request_channel_count;
    x1_RssdWork.request_size = request_size;
    SignalSema(x1_RssdWork.busy_sema_id);
}

/* Copies one block of SPU data from the request to the SPU write pointer; the last block clears the DMA flag. */
void x1_RssdSpuRead(RssdRequest *request) {
    int size;
    int more_data;

    size = request->arg[1].value;
    more_data = request->arg[2].value;
    x1_SsdCopyMemory(x1_RssdWork.spu_write_ptr, request + 1, size);
    x1_RssdWork.spu_write_ptr += size;
    if (more_data == 0)
        x1_RssdWork.flags &= ~RSSD_FLAG_SPU_DMA;
}

void x1_RssdBackgroundNextWave(const int *request) {
    x1_RssdWork.flags &= ~RSSD_FLAG_SPU_DMA;
    if (request[4] >= 0)
        WakeupThread(x1_RssdWork.next_wave_thread_id);
}

/* Thread loop that sends the remaining SPU wave data to the IOP in pieces of at most RSSD_TRANSFER_MAX bytes. */
void x1_RssdBackNextWaveThread(void) {
    RssdRequest request;
    RssdWorkFlags *work;
    unsigned char *write_ptr;
    int remaining_size;
    int remaining_after_transfer;
    int maximum_transfer_size;
    int transfer_size;

    work = &x1_RssdWork;
    maximum_transfer_size = RSSD_TRANSFER_MAX;
    for (;;) {
        SleepThread();
        remaining_size = work->spu_bytes_remaining;
        if (remaining_size == 0)
            continue;

        transfer_size = remaining_size <= maximum_transfer_size ? remaining_size : maximum_transfer_size;
        write_ptr = work->spu_write_ptr;
        remaining_after_transfer = remaining_size - transfer_size;
        work->spu_write_ptr = write_ptr + transfer_size;
        request.arg[2].value = remaining_after_transfer == 0;
        work->flags |= RSSD_FLAG_SUCCESS | RSSD_FLAG_SPU_DMA;
        work->spu_bytes_remaining = remaining_after_transfer;
        request.arg[0].pointer = write_ptr;
        request.arg[1].value = transfer_size;
        x1_RssdCallFunc(RSSD_CMD_NEXT_WAVE_DATA, &request, write_ptr, transfer_size);
    }
}

/* Sends one RPC command with optional data to the IOP. Returns the sceSifCallRpc result, or -1 when the packet is too
 * large. */
int x1_RssdCallFunc(int command, RssdRequest *request, void *data, int size) {
    RssdRpcResponse *packet;
    RssdRpcResponse *source;
    void *record;
    int total_size;
    int result;

    WaitSema(x1_RssdWork.sema_id);
    if (data == 0)
        size = 0;
    x1_RssdWork.flags |= RSSD_FLAG_CALL_PENDING;
    x1_RssdWork.response.error_code = -1;
    packet = x1_RssdWork.response_source;
    if (request != 0) {
        record = request;
        source = record;
        *packet = *source;
    }
    packet->error_code = command;
    packet->data_size = size;
    total_size = ((size + 15) & -16) + sizeof(*packet);
    if (total_size > RSSD_PACKET_MAX) {
        printf(x1_rssdSifTransferSizeOverMessage);
        x1_RssdWork.flags &= ~RSSD_FLAG_CALL_PENDING;
        SignalSema(x1_RssdWork.sema_id);
        return -1;
    }
    if (size != 0)
        x1_SsdCopyMemory(packet + 1, data, size);
    FlushCache(0);
    result = sceSifCallRpc(x1_RssdWork.rpc_client, command, 1, packet, total_size, packet, sizeof(*packet),
                           x1_RssdSifRpcCallback, &x1_RssdWork);
    if (result < 0) {
        x1_RssdWork.flags &= ~RSSD_FLAG_CALL_PENDING;
        SignalSema(x1_RssdWork.sema_id);
    } else {
        x1_RssdFuncCallCompleted(1);
    }
    return result;
}

/* RPC completion callback: copies the reply, clears the pending flag, calls the completion callback and signals the
 * call semaphore. */
void x1_RssdSifRpcCallback(void) {
    int status;

    x1_RssdWork.flags &= ~RSSD_FLAG_CALL_PENDING;
    x1_RssdWork.response = *x1_RssdWork.response_source;

    if (x1_RssdWork.response.result != 0)
        status = -1;
    else
        status = (x1_RssdWork.flags >> RSSD_FLAG_SUCCESS_SHIFT) & 1;

    if (x1_RssdWork.complete_callback != 0)
        x1_RssdWork.complete_callback(status, &x1_RssdWork.response, x1_RssdWork.callback_arg);

    x1_RssdWork.complete_callback = 0;
    iSignalSema(x1_RssdWork.sema_id);
    __asm__ __volatile__("sync.l" : : : "memory");
    __asm__ __volatile__("ei" : : : "memory");
    return;
}

/*
 * Polls RssdGetCallCompletedCode until the pending RPC call has completed
 * (code 0) or, with status 0, just once; returns the last code. The return
 * value is real: it stays in $2 while the loop tests a copy in $3.
 */
int x1_RssdFuncCallCompleted(int status) {
    int code;

    do {
        code = x1_RssdGetCallCompletedCode();
    } while (status != 0 && code != 0);
    return code;
}

int x1_RssdGetCallCompletedCode(void) {
    return (x1_RssdWork.flags >> RSSD_FLAG_CALL_PENDING_SHIFT) & 1;
}

/* Returns the status of the last call, negative while it is pending or after an error reply. Stores the reply value in
 * *value when value is given. */
int x1_SsdGetResultValue(int *value) {
    int result;

    if (x1_RssdWork.flags & RSSD_FLAG_CALL_PENDING) {
        result = (x1_RssdWork.flags & RSSD_FLAG_SUCCESS) ? -1 : -2;
    } else if (x1_RssdWork.response.error_code >= 0) {
        result = (x1_RssdWork.flags & RSSD_FLAG_SUCCESS) == 0;
        if (value != 0)
            *value = x1_RssdWork.response.value;
    } else {
        result = -3;
        printf(x1_rssdGetResultErrorMessage);
    }
    return result;
}

/* Like SsdGetResultValue, but copies the whole last reply into *out. */
int x1_SsdGetResultParam(RssdRpcResponse *out) {
    int flags;
    int result;

    flags = x1_RssdWork.flags;
    if (flags & RSSD_FLAG_CALL_PENDING) {
        result = (flags & RSSD_FLAG_SUCCESS) ? -1 : -2;
    } else if (x1_RssdWork.response.error_code >= 0) {
        *out = x1_RssdWork.response;
        result = (flags & RSSD_FLAG_SUCCESS) == 0;
    } else {
        result = -3;
    }
    return result;
}

void x1_SsdSetServerCallback(void *callback, void *arg) {
    x1_RssdWork.server_callback = callback;
    x1_RssdWork.server_callback_arg = arg;
}

void x1_SsdSetFuncCallback(void (*callback)(int status, RssdRpcResponse *response, void *arg), void *arg) {
    x1_RssdWork.complete_callback = callback;
    x1_RssdWork.callback_arg = arg;
}

void x1_SsdSetStreamEndCallback(void *callback, void *arg) {
    x1_RssdWork.stream_end_callback = callback;
    x1_RssdWork.stream_end_callback_arg = arg;
}

void x1_SsdResume(void) {
    RssdRequest request;

    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_RESUME, &request, 0, 0);
}

void x1_SsdSuspend(void) {
    RssdRequest request;

    x1_RssdWork.flags &= ~RSSD_FLAG_SUCCESS;
    x1_RssdCallFunc(RSSD_CMD_SUSPEND, &request, 0, 0);
}
