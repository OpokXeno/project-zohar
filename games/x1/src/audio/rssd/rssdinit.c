#include "rssd/rssd.h"
#include "rssd/rssdfunc.h"
#include "rssd/rssdstrm.h"
#include "ssd/ssd_dbg.h"
#include "ssd/ssd_err.h"
#include "ssd/ssd_init.h"
#include "ssd/ssd_mem.h"
#include "ssd/ssd_musc.h"
#include "ssd/ssd_out.h"
#include "ssd/ssd_pcm.h"
#include "ssd/ssd_sec.h"
#include "ssd/ssd_seq.h"
#include "ssd/ssd_smpl.h"
#include "ssd/ssd_vag.h"
#include "ssd/ssd_voic.h"
#include "ssd/ssd_wave.h"

/* IRX module identity read by the loader: name and version 2.5. */
typedef struct ModuleInfo {
    const char *name;
    unsigned short version;
} ModuleInfo;

/* RssdSifServerThread / RssdSifClientThread creation parameters. */
#define RSSD_THREAD_ATTRIBUTES 0x02000000 /* TH_C */
#define RSSD_THREAD_STACK_SIZE 4096
#define RSSD_SERVER_THREAD_PRIORITY 10
#define RSSD_CLIENT_THREAD_PRIORITY 9

/* Polls of RssdGetVoiceEnvX that reuse one cached SSD interval measurement. */
#define RSSD_ENVELOPE_CACHE_FRAMES 20

/* Bytes of timing fields (measure, beat, ticks, time signature) sent by RssdGetSeqPlayInfo. */
#define RSSD_SEQ_PLAY_INFO_SIZE 16

ModuleInfo x1_rssd_Module = {"PS2_SSDRemote", 0x0205};

/* The SSD definitions in src/audio/ssd declare fewer or narrower parameters than the
 * original RSSD call sites use (an extra argument, or int / unsigned char / unsigned
 * short loads, or a signed char result), so the SSD headers cannot declare these without changing the calls. */
extern signed char x1_SsdGetFuncErrorCode(void);
extern void x1_SsdSetVagStreamPitch(int, int, int);
extern void x1_SsdSetVagStreamPanpot(int, int, int);
extern void x1_SsdSetSeqNoteFader(int, int, int);
extern void x1_SsdSetSeqPanpotFader(int, int, int);
extern void x1_SsdMidiDevSetMidiEvent(int, int);
extern void x1_SsdMidiDevSetHWEffect(int, unsigned char);
extern void x1_SsdDebAddEffect(void *, int, int, unsigned short);

RssdGlobalWork x1_rssd_RssdWork;
void x1_RssdExecFunc(RssdRpcPacket *packet);
void *x1_rssd_RssdSifRpcServer(int command, void *buffer, int size);
int x1_RssdSifServerThread(void *argument);
int x1_RssdSifClientThread(void *argument);
void x1_rssd_RssdSifRpcCallback(void *argument);
void x1_RssdGetVoiceEnvX(void);
void x1_RssdGetSeqPlayInfo(RssdRpcPacket *packet);

/* Creates the RPC buffers, the completion semaphore and the server and client threads, then starts them. */
int x1_start(void) {
    IopThreadParameter thread;
    IopSemaphoreParameter semaphore;
    CpuDisableIntr();
    x1_rssd_RssdWork.allocation = AllocSysMemory(SMEM_Low, RSSD_RPC_BUFFER_SIZE, 0);
    x1_rssd_RssdWork.serverBuffer = AllocSysMemory(SMEM_Low, RSSD_RPC_BUFFER_SIZE, 0);
    CpuEnableIntr();
    x1_rssd_RssdWork.clientBuffer = x1_rssd_RssdWork.allocation;
    x1_rssd_RssdWork.clientData = x1_rssd_RssdWork.allocation + sizeof(RssdRpcPacket);
    semaphore.initialCount = 1;
    semaphore.maximumCount = 1;
    semaphore.attributes = 0;
    x1_rssd_RssdWork.completionSemaphore = CreateSema(&semaphore);
    thread.attributes = RSSD_THREAD_ATTRIBUTES;
    thread.entry = x1_RssdSifServerThread;
    thread.stackSize = RSSD_THREAD_STACK_SIZE;
    thread.priority = RSSD_SERVER_THREAD_PRIORITY;
    thread.option = 0;
    x1_rssd_RssdWork.serverThread = CreateThread(&thread);
    StartThread(x1_rssd_RssdWork.serverThread, 0);
    thread.attributes = RSSD_THREAD_ATTRIBUTES;
    thread.entry = x1_RssdSifClientThread;
    thread.stackSize = RSSD_THREAD_STACK_SIZE;
    thread.priority = RSSD_CLIENT_THREAD_PRIORITY;
    thread.option = 0;
    x1_rssd_RssdWork.clientThread = CreateThread(&thread);
    StartThread(x1_rssd_RssdWork.clientThread, 0);
    return 0;
}

/* Initializes SIF RPC, registers the RSSD RPC server and runs its RPC loop. */
int x1_RssdSifServerThread(void *argument) {
    SifRpcQueueData queue;
    SifRpcServerData server;
    if (!sceSifCheckInit())
        sceSifInit();
    sceSifInitRpc(0);
    sceSifSetRpcQueue(&queue, GetThreadId());
    sceSifRegisterRpc(&server, RSSD_RPC_SERVER_ID, x1_rssd_RssdSifRpcServer, x1_rssd_RssdWork.serverBuffer, 0, 0, &queue);
    sceSifRpcLoop(&queue);
    return 0;
}

/* RPC handler: runs one RSSD packet, or each packet of a batch, and returns the buffer. */
void *x1_rssd_RssdSifRpcServer(int command, void *bufferData, int size) {
    RssdRpcPacket *buffer = bufferData;
    if (command == RSSD_RPC_BATCH) {
        int remaining = buffer->arguments[1];
        RssdRpcPacket *record = buffer + 1;
        if (remaining) {
            do {
                x1_RssdExecFunc(record);
                --remaining;
                ++record;
            } while (remaining);
        }
    } else {
        x1_RssdExecFunc(buffer);
        ++x1_rssd_RssdWork.serverCallCount;
    }
    return buffer;
}

/* Dispatches one RSSD RPC packet to the SSD function for its command and stores the error code in it. */
void x1_RssdExecFunc(RssdRpcPacket *packet) {
    x1_SsdResetFuncErrorCode();
    switch (packet->command) {
    case RSSD_CMD_INIT: x1_RssdInit(packet); break;
    case RSSD_CMD_RESUME: x1_SsdResume(); break;
    case RSSD_CMD_SUSPEND: x1_SsdSuspend(); break;
    case RSSD_CMD_SET_OUTPUT_MODE: x1_SsdSetOutputMode(packet->arguments[0]); break;
    case RSSD_CMD_SET_SPU_VOLUME: x1_SsdSetSpuVolume(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_SET_CD_VOLUME: x1_SsdSetCDVolume(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_SET_REVERB_PARAMETER:
        x1_SsdSetReverbParameter(packet->arguments[0], packet->arguments[1], packet->arguments[2], packet->arguments[3]);
        x1_SsdReverbClearCompleted(packet->arguments[0] >> 8, 1);
        x1_SsdEnableReverbParam(packet->arguments[0] >> 8);
        break;
    case RSSD_CMD_SPU_DIRECT_READ: x1_RssdSpuDirectRead(packet); break;
    case RSSD_CMD_ADD_WAVE_DATA: x1_RssdAddWaveData(packet); break;
    case RSSD_CMD_NEXT_WAVE_DATA: x1_RssdNextWaveData(packet); break;
    case RSSD_CMD_DISPOSE_WAVE_BANK: x1_SsdDisposeWaveBank(packet->arguments[0]); break;
    case RSSD_CMD_CHECK_WAVE_DATA: packet->value = x1_SsdCheckWaveData(packet->arguments[0]); break;
    case RSSD_CMD_SET_SEGMENT_ALLOC_MODE: x1_SsdSetSegmentAllocMode(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_RESET_SEGMENT_ALLOC_MODE: x1_SsdResetSegmentAllocMode(packet->arguments[0]); break;
    case RSSD_CMD_PLAY_SEQUENCE_DATA: x1_RssdPlaySequenceData(packet); break;
    case RSSD_CMD_ADD_SEQUENCE_DATA: x1_RssdAddSequenceData(packet); break;
    case RSSD_CMD_ADD_SEQ_EFFECT_DATA: x1_RssdAddSeqEffectData(packet); break;
    case RSSD_CMD_DISPOSE_SEQUENCE: x1_SsdDisposeSequence(packet->arguments[0]); break;
    case RSSD_CMD_CHECK_SEQUENCE: packet->value = x1_SsdCheckSequence(packet->arguments[0]); break;
    case RSSD_CMD_START_SEQUENCE:
        x1_SsdStartSequence(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_RESUME_SEQUENCE:
        x1_SsdResumeSequence(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_STOP_SEQUENCE: x1_SsdStopSequence(packet->arguments[0]); break;
    case RSSD_CMD_PAUSE_SEQUENCE: x1_SsdPauseSequence(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_GET_SEQ_PLAY_STATUS: packet->value = x1_SsdGetSeqPlayStatus(packet->arguments[0]); break;
    case RSSD_CMD_SET_SEQ_MASTER_TEMPO:
        x1_SsdSetSeqMasterTempo(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_SET_SEQ_MASTER_VOLUME:
        x1_SsdSetSeqMasterVolume(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_SET_SEQ_MASTER_NOTE:
        x1_SsdSetSeqMasterNote(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_SET_SEQ_MASTER_PANPOT:
        x1_SsdSetSeqMasterPanpot(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_SET_SEQ_MUTE: x1_SsdSetSeqMute(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_SET_SEQ_NOTE_FADER:
        x1_SsdSetSeqNoteFader(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_SET_SEQ_VOLUME_FADER:
        x1_SsdSetSeqVolumeFader(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_SET_SEQ_PANPOT_FADER:
        x1_SsdSetSeqPanpotFader(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_SET_SEQUENCE_OUTPUT_VOLUME:
        x1_SsdSetSequenceOutputVolume(packet->arguments[0], packet->arguments[1]);
        break;
    case RSSD_CMD_SET_EFFECT_OUTPUT_VOLUME: x1_SsdSetEffectOutputVolume(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_SET_SEQ_PATCH_NUMBER: x1_SsdSetSeqPatchNumber(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_SET_TRACK_PATCH_SET:
        x1_SsdSetTrackPatchSet(packet->arguments[0], (SsdTrackPatchSet *)packet->data);
        break;
    case RSSD_CMD_SET_SEQ_SIGNAL: x1_SsdSetSeqSignal(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_ADD_EFFECT_DATA: x1_RssdAddEffectData(packet); break;
    case RSSD_CMD_DISPOSE_EFFECT_DATA: x1_SsdDisposeEffectData(packet->arguments[0]); break;
    case RSSD_CMD_CHECK_EFFECT_DATA: packet->value = x1_SsdCheckEffectData(packet->arguments[0]); break;
    case RSSD_CMD_PLAY_EFFECT_NORMAL: x1_SsdPlayEffectNormal(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_PLAY_EFFECT_PARAM:
        x1_SsdPlayEffectParam(packet->arguments[0], packet->arguments[1], packet->arguments[2], packet->arguments[3]);
        break;
    case RSSD_CMD_SET_EFFECT_PARAM:
        x1_SsdSetEffectParam(packet->arguments[0], packet->arguments[1], packet->arguments[2], packet->arguments[3]);
        break;
    case RSSD_CMD_SET_PLAY_EFFECT_PARAM:
        x1_SsdSetPlayEffectParam(packet->arguments[0], packet->arguments[1], packet->arguments[2], packet->arguments[3]);
        break;
    case RSSD_CMD_STOP_ALL_EFFECT: x1_SsdStopAllEffect(); break;
    case RSSD_CMD_FADEOUT_EFFECT: x1_SsdFadeoutEffect(packet->arguments[0], 0, packet->arguments[1]); break;
    case RSSD_CMD_FADEOUT_EFFECT_FILE_ID: x1_SsdFadeoutEffectFileID(packet->arguments[0], 0); break;
    case RSSD_CMD_CONTINUE_ONE_EFFECT:
        x1_SsdContinueOneEffect(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_FADEOUT_EFFECT_FROM:
        x1_SsdFadeoutEffect(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_FADEOUT_EFFECT_FILE_ID_FROM:
        x1_SsdFadeoutEffectFileID(packet->arguments[0], packet->arguments[1]);
        break;
    case RSSD_CMD_CHECK_PLAY_EFFECT_ALL: packet->value = x1_SsdCheckPlayEffectAll(); break;
    case RSSD_CMD_CHECK_PLAY_EFFECT:
        packet->value = x1_SsdCheckPlayEffect(packet->arguments[0], packet->arguments[1]);
        break;
    case RSSD_CMD_CHECK_PLAY_EFFECT_FILE_ID: packet->value = x1_SsdCheckPlayEffectFileID(packet->arguments[0]); break;
    case RSSD_CMD_PLAY_WAVE_NORMAL: x1_SsdPlayWaveNormal(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_PLAY_WAVE_PARAM:
        x1_SsdPlayWaveParam(packet->arguments[0], packet->arguments[1], packet->arguments[2], packet->arguments[3]);
        break;
    case RSSD_CMD_STOP_WAVE: x1_SsdStopWave(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_INIT_PCM_STREAM: x1_SsdInitEEPcmStream(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_DISPOSE_PCM_STREAM: x1_SsdDisposeEEPcmStream(); break;
    case RSSD_CMD_PLAY_PCM_STREAM: x1_SsdPlayPcmStream(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_STOP_PCM_STREAM: x1_SsdStopPcmStream(packet->arguments[0]); break;
    case RSSD_CMD_SET_PCM_STREAM_DATA: x1_SsdSetEEPcmStreamData(packet); break;
    case RSSD_CMD_GET_PCM_STREAM_STATUS: packet->value = x1_SsdGetEEPcmStreamStatus(); break;
    case RSSD_CMD_SET_PCM_STREAM_VOLUME: x1_SsdSetPcmStreamVolume(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_CLEAR_RING_BUFFER: x1_SsdEEClearRingBuffer(packet->arguments[0]); break;
    case RSSD_CMD_INIT_VAG_STREAM_STEREO: x1_SsdInitEEVagStreamStereo(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_INIT_VAG_STREAM_MONO:
        x1_SsdInitEEVagStreamMono(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_DISPOSE_VAG_STREAM: x1_SsdDisposeEEVagStream(); break;
    case RSSD_CMD_PLAY_VAG_STREAM: x1_SsdPlayEEVagStream(packet); break;
    case RSSD_CMD_STOP_VAG_STREAM: x1_SsdStopEEVagStream(packet); break;
    case RSSD_CMD_SET_VAG_STREAM_DATA_STEREO: x1_SsdSetEEVagStreamDataStereo(packet); break;
    case RSSD_CMD_SET_VAG_STREAM_DATA_MONO: x1_SsdSetEEVagStreamDataMono(packet); break;
    case RSSD_CMD_GET_VAG_STREAM_STATUS_STEREO: packet->value = x1_SsdGetEEVagStreamStatusStereo(packet); break;
    case RSSD_CMD_GET_VAG_STREAM_STATUS_MONO: packet->value = x1_SsdGetEEVagStreamStatusMono(packet); break;
    case RSSD_CMD_GET_VAG_STREAM_STATUS_ALL: packet->value = x1_SsdGetEEVagStreamStatusAll(packet); break;
    case RSSD_CMD_SET_VAG_STREAM_PITCH:
        x1_SsdSetVagStreamPitch(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_SET_VAG_STREAM_VOLUME:
        x1_SsdSetVagStreamVolume(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_SET_VAG_STREAM_PANPOT:
        x1_SsdSetVagStreamPanpot(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_SET_VAG_STREAM_PARAM:
        x1_SsdSetVagStreamParam(packet->arguments[0], packet->arguments[1], packet->arguments[2], packet->arguments[3]);
        break;
    case RSSD_CMD_INIT_SAMPLING: x1_RssdInitSampling(packet); break;
    case RSSD_CMD_DISPOSE_SAMPLING: x1_SsdDisposeSampling(); break;
    case RSSD_CMD_TRANSFER_SAMPLING: x1_RssdTransferSampling(packet); break;
    case RSSD_CMD_TRANSFER_SAMPLING_NEXT: x1_RssdTransferSamplingNext(packet); break;
    case RSSD_CMD_PLAY_SAMPLING:
        x1_SsdPlaySampling(packet->arguments[0], packet->arguments[1], packet->arguments[2], packet->arguments[3]);
        break;
    case RSSD_CMD_STOP_SAMPLING: x1_SsdStopSampling(packet->arguments[0]); break;
    case RSSD_CMD_SET_SAMPLING_PARAM:
        x1_SsdSetSamplingParam(packet->arguments[0], packet->arguments[1], packet->arguments[2], packet->arguments[3]);
        break;
    case RSSD_CMD_SET_SAMPLING_EFFECT:
        x1_SsdSetSamplingEffect(packet->arguments[0], packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_CHECK_SPU_MEMORY: packet->value = x1_SsdCheckSpuMemory(packet->arguments[0]); break;
    case RSSD_CMD_GET_VOICE_ENV: x1_RssdGetVoiceEnvX(); break;
    case RSSD_CMD_GET_SEQ_PLAY_INFO: x1_RssdGetSeqPlayInfo(packet); break;
    case RSSD_CMD_DEB_OPEN_DEVICE: x1_SsdDebOpenDevice(); break;
    case RSSD_CMD_DEB_CLOSE_DEVICE: x1_SsdDebCloseDevice(); break;
    case RSSD_CMD_DEB_WAVE_KEYON:
        x1_SsdDebWaveKeyon((struct SsdWavePatch *)packet->data, packet->arguments[1], packet->arguments[2]);
        break;
    case RSSD_CMD_DEB_WAVE_KEYOFF: x1_SsdDebWaveKeyoff(packet->arguments[0]); break;
    case RSSD_CMD_MIDI_DEV_SET_MIDI_EVENT: x1_SsdMidiDevSetMidiEvent(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_MIDI_DEV_SET_HW_EFFECT: x1_SsdMidiDevSetHWEffect(packet->arguments[0], packet->arguments[1]); break;
    case RSSD_CMD_DEB_ADD_EFFECT:
        x1_SsdDebAddEffect(packet->data, packet->arguments[1], packet->arguments[2], packet->arguments[3]);
        break;
    case RSSD_CMD_DEB_PLAY_EFFECT: x1_SsdDebPlayEffect(); break;
    case RSSD_CMD_COMPELLING_KEYOFF: x1_SsdCompellingKeyoff(); break;
    default:
        printf("Rssd illegal function No.0x%04x\n", packet->command);
        packet->error = -1;
        break;
    }
    /* Store the executed packet, then report the SSD function error code in it. */
    x1_rssd_RssdWork.lastPacket = *packet;
    packet->error = x1_SsdGetFuncErrorCode();
}

/*
 * Sends the voice envelope values together with the timing measurement. The
 * measurement is cached and reused for RSSD_ENVELOPE_CACHE_FRAMES polls.
 */
void x1_RssdGetVoiceEnvX(void) {
    int envelopes[SSD_VOICE_COUNT];
    RssdRpcPacket request;
    SsdGlobalWork *work = x1_SsdGetGlobalWorkPtr();
    EnvelopeCache *cache = &x1_rssd_RssdWork.envelopeCache;
    int voice;
    if (!cache->frames) {
        cache->processingTicks = work->processing_ticks;
        cache->interrupts = work->measured_interrupts;
        work->measured_interrupts = 0;
        work->processing_ticks = 0;
        cache->frames = RSSD_ENVELOPE_CACHE_FRAMES;
    }
    --cache->frames;
    request.arguments[0] = cache->processingTicks;
    request.arguments[1] = cache->interrupts;
    request.arguments[2] = work->timer_interval;
    for (voice = 0; voice < SSD_VOICE_COUNT; ++voice)
        envelopes[voice] = work->voices[voice].allocation.priority; /* whole word: ENVX in the low byte */
    x1_rssd_RssdCallFunc(RSSD_CMD_GET_VOICE_ENV, &request, envelopes, sizeof(envelopes));
}

/* Fills the play ticks, play time, tempo and time signature of sequence arguments[0] and sends them back. */
void x1_RssdGetSeqPlayInfo(RssdRpcPacket *packet) {
    SsdSequence *sequence = x1_SsdGetSequencePtr(packet->arguments[0]);
    packet->arguments[1] = sequence->play_ticks;
    packet->arguments[2] = sequence->play_time >> 8;
    packet->arguments[3] = (sequence->tempo.value & 0xffff0000) + sequence->master_tempo.current.parts.integer;
    /* The 16 bytes from unmodeled_58 through time_numerator go out as one block. */
    x1_rssd_RssdCallFunc(RSSD_CMD_GET_SEQ_PLAY_INFO, packet, &sequence->unmodeled_58, RSSD_SEQ_PLAY_INFO_SIZE);
}

/* Client thread: sends the queued RPC requests one at a time and frees each one after it is sent. */
int x1_RssdSifClientThread(void *argument) {
    for (;;) {
        RssdRequestNode *request;
        RssdRpcPacket *packet;
        void *context;
        int receiveSize;
        int sendSize;
        void (*callback)(void *);
        SleepThread();
        request = x1_rssd_RssdWork.firstRequest;
        if (request) {
            WaitSema(x1_rssd_RssdWork.completionSemaphore);
            CpuDisableIntr();
            x1_rssd_RssdWork.firstRequest = request->next;
            CpuEnableIntr();
            packet = &request->packet;
            x1_rssd_RssdWork.completionCallback = request->callback;
            x1_rssd_RssdWork.completionArgument = request->callbackArgument;
            x1_rssd_RssdWork.flags |= RSSD_FLAG_RPC_BUSY;
            context = &x1_rssd_RssdWork;
            receiveSize = sizeof(RssdRpcPacket);
            callback = x1_rssd_RssdSifRpcCallback;
            sendSize = packet->dataSize + sizeof(RssdRpcPacket);
            if (sceSifCallRpc(&x1_rssd_RssdWork.client, packet->command, 0, packet, sendSize, packet, receiveSize, callback,
                              context) < 0) {
                x1_rssd_RssdWork.flags &= ~RSSD_FLAG_RPC_BUSY;
                SignalSema(x1_rssd_RssdWork.completionSemaphore);
            }
            CpuDisableIntr();
            FreeSysMemory(request);
            CpuEnableIntr();
        }
    }
}

/* RPC completion: clears the busy flag, releases the completion semaphore and runs the request callback. */
void x1_rssd_RssdSifRpcCallback(void *argument) {
    x1_rssd_RssdWork.flags &= ~RSSD_FLAG_RPC_BUSY;
    iSignalSema(x1_rssd_RssdWork.completionSemaphore);
    if (x1_rssd_RssdWork.completionCallback)
        x1_rssd_RssdWork.completionCallback(x1_rssd_RssdWork.completionArgument);
}

/* Queues an RPC request with a copy of data, then wakes the client thread. */
void x1_rssd_RssdCallFunc(int command, const void *requestData, const void *data, int size) {
    const RssdRpcPacket *request = requestData;
    RssdRequestNode *node;
    RssdRequestNode *tail;
    RssdRpcPacket *packet;
    int allocationSize;
    if (!data)
        size = 0;
    allocationSize = size + sizeof(RssdRequestNode);
    CpuDisableIntr();
    node = AllocSysMemory(SMEM_Low, allocationSize, 0);
    CpuEnableIntr();
    packet = &node->packet;
    if (request)
        *packet = *request;
    node->packet.command = command;
    packet->dataSize = size;
    if (size)
        x1_SsdMemoryCopy(node->data, data, size);
    node->next = 0;
    node->callback = x1_rssd_RssdWork.nextCallback;
    node->callbackArgument = x1_rssd_RssdWork.nextCallbackArgument;
    CpuDisableIntr();
    tail = x1_rssd_RssdWork.firstRequest;
    if (tail) {
        while (tail->next)
            tail = tail->next;
        tail->next = node;
    } else {
        x1_rssd_RssdWork.firstRequest = node;
    }
    CpuEnableIntr();
    x1_rssd_RssdWork.nextCallback = 0;
    x1_rssd_RssdWork.nextCallbackArgument = 0;
    WakeupThread(x1_rssd_RssdWork.clientThread);
}

/* Interrupt-context version of RssdCallFunc: queues the request without disabling interrupts. */
void x1_iRssdCallFunc(int command, const void *requestData, const void *data, int size) {
    const RssdRpcPacket *request = requestData;
    RssdRequestNode *node;
    RssdRequestNode *tail;
    RssdRpcPacket *packet;
    if (!data)
        size = 0;
    node = AllocSysMemory(SMEM_Low, size + sizeof(RssdRequestNode), 0);
    packet = &node->packet;
    if (request)
        *packet = *request;
    node->packet.command = command;
    packet->dataSize = size;
    if (size)
        x1_SsdMemoryCopy(node->data, data, size);
    node->next = 0;
    node->callback = x1_rssd_RssdWork.nextCallback;
    node->callbackArgument = x1_rssd_RssdWork.nextCallbackArgument;
    tail = x1_rssd_RssdWork.firstRequest;
    if (tail) {
        while (tail->next)
            tail = tail->next;
        tail->next = node;
    } else {
        x1_rssd_RssdWork.firstRequest = node;
    }
    x1_rssd_RssdWork.nextCallback = 0;
    x1_rssd_RssdWork.nextCallbackArgument = 0;
    iWakeupThread(x1_rssd_RssdWork.clientThread);
}

void x1_RssdSetFuncCallback(RssdFunctionCallback callback, void *argument) {
    x1_rssd_RssdWork.nextCallback = callback;
    x1_rssd_RssdWork.nextCallbackArgument = argument;
}
