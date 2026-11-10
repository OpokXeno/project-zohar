#include "ssd/ssd_init.h"
#include "ssd/ssd_chan.h"
#include "ssd/ssd_data.h"
#include "ssd/ssd_dev.h"
#include "ssd/ssd_midi.h"
#include "ssd/ssd_pcm.h"
#include "ssd/ssd_sec.h"
#include "ssd/ssd_seq.h"
#include "ssd/ssd_vag.h"
#include "ssd/ssd_voic.h"

#define SSD_RANDOM_SEED 0x12345678
#define SSD_REVERB_DEPTH 10240
#define SSD_REVERB_END_CORE1 0x1e0000

extern struct SsdExportLibrary ssd_entry;

SsdGlobalWork x1_SsdWork;

unsigned int x1_SsdMainInterruptProcess(void *argument);
int x1_SsdInitInterrupt(void);
int x1_SsdInitTimer(void);
void x1_SsdQuitInterrupt(void);
void x1_SsdQuitTimer(void);

/* IRX module identity read by the loader: name and version 2.5. */
typedef struct ModuleInfo {
    const char *name;
    unsigned short version;
} ModuleInfo;

ModuleInfo x1_ssd_Module = {"PS2_SuzukiSoundDriver", 0x0205};

/* IRX entry point: prints the driver version and registers the library entries. */
int x1_SsdStart(int argc, char **argv) {
    printf("SSD Ver 2.5.0.020108,%04x.%02x\n", 96, 1);
    RegisterLibraryEntries(&ssd_entry);
    return 0;
}

SsdGlobalWork *x1_SsdGetGlobalWorkPtr(void) {
    return &x1_SsdWork;
}

/*
 * Initializes the driver over memory (size bytes): resets the work area, sets up the
 * managers, interrupts, timer and output, and the two reverb cores. Returns 0 with an
 * error when the driver is already initialized.
 */
void *x1_ssd_SsdInit(void *memory, unsigned int size, int mode) {
    int flags;
    SsdReverbState *reverb;
    unsigned int reverb_size;
    printf("Ssd init  Suzuki sound driver  version 2.5\n");
    if (x1_SsdWork.flags < 0) {
        x1_SsdErrorProc(SSD_ERROR_ALREADY_INITIALIZED, 0);
        return 0;
    }
    flags = SSD_FLAG_INITIALIZED | 0xe00 | SSD_FLAG_ENABLED;
    if (mode & SSD_INIT_TIMER_LOCKED)
        flags |= SSD_FLAG_TIMER_LOCKED;
    x1_SsdWork.flags = flags;
    x1_SsdWork.random_state = SSD_RANDOM_SEED;
    x1_SsdWork.sequences = 0;
    x1_SsdWork.effect_sequence = 0;
    x1_SsdWork.effect_sets = 0;
    x1_SsdWork.wave_banks = 0;
    x1_SsdWork.devices = 0;
    x1_SsdWork.interrupt_count = 0;
    x1_SsdWork.wave_interrupt_count = 0;
    x1_SsdWork.stream_interrupt_count = 0;
    x1_SsdWork.irq_interrupt_count = 0;
    x1_SsdWork.pcm_callback = 0;
    x1_SsdWork.vag_callback = 0;
    x1_SsdWork.irq_callback = 0;
    x1_SsdMidi.enabled = 0;
    x1_SsdInitMainMemoryManager((unsigned int)memory, size);
    reverb = &x1_SsdWork.cores.reverb[0];
    x1_SsdInitSpuMemoryManager();
    x1_SsdInitDmaManager();
    x1_SsdInitVoiceManager();
    x1_SsdInitTimer();
    x1_SsdInitInterrupt();
    x1_SsdInitOutputControl();
    x1_SsdWork.effect_sequence = x1_SsdMakeEffectSequenceRec(44, 0);
    x1_SsdLinkSequence(x1_SsdWork.effect_sequence);
    reverb_size = x1_SpuReverbWorkSize[SD_EFFECT_MODE_STUDIO_C];
    x1_SsdWork.reverb_clear_result = 0;
    reverb->work_end = SSD_SPU_RAM_SIZE;
    reverb->mode = SSD_REVERB_MODE_NONE;
    reverb->work_handle = x1_SsdSpuMallocAdrs(reverb_size, SSD_SPU_RAM_SIZE - reverb_size, SSD_SPU_BLOCK_REVERB_CORE0);
    reverb = &x1_SsdWork.cores.reverb[1];
    reverb_size = x1_SpuReverbWorkSize[SD_EFFECT_MODE_STUDIO_C];
    reverb->work_end = SSD_REVERB_END_CORE1;
    reverb->mode = SSD_REVERB_MODE_NONE;
    reverb->work_handle = x1_SsdSpuMallocAdrs(reverb_size, SSD_REVERB_END_CORE1 - reverb_size, SSD_SPU_BLOCK_REVERB_CORE1);
    x1_ssd_SsdSetReverbParameter(SD_EFFECT_MODE_STUDIO_C, SSD_REVERB_DEPTH, 0, 0);
    x1_ssd_SsdSetReverbParameter(SSD_REVERB_MODE_CORE1 | SD_EFFECT_MODE_STUDIO_C, SSD_REVERB_DEPTH, 0, 0);
    x1_SsdSetReverb(0, 1);
    x1_SsdSetReverb(1, 1);
    x1_SsdReverbClearCompleted(1, 1);
    x1_SsdEnableReverbParam(0);
    x1_SsdEnableReverbParam(1);
    x1_SsdSpuMalloc(SSD_SPU_STREAM_BASE - SSD_SPU_SYSTEM_SIZE, SSD_SPU_BLOCK_DRIVER);
    x1_SsdWork.stream_buffer = x1_SsdSpuMalloc(SSD_SPU_STREAM_SIZE, SSD_SPU_BLOCK_STREAM);
    x1_SsdWork.stream_buffer_size = 32768;
    return memory;
}

/* Shuts the driver down and returns the memory area it was initialized over, or 0 if it was not initialized. */
void *x1_ssd_SsdQuit(void) {
    void *memory;
    if (x1_SsdWork.flags & SSD_FLAG_INITIALIZED) {
        x1_SsdWork.flags = 0;
        x1_SsdQuitInterrupt();
        x1_SsdQuitTimer();
        x1_SsdCompellingKeyoff();
        memory = x1_SsdWork.main_memory.first;
        x1_SsdWork.errors.function_code = 0;
        x1_SsdWork.errors.sequence_code = 0;
        x1_SsdWork.errors.detail = 0;
    } else {
        x1_SsdErrorProc(SSD_ERROR_NOT_INITIALIZED, 0);
        memory = 0;
    }
    return memory;
}

/* Installs the SPU2 and DMA interrupt handlers and enables their interrupts. */
int x1_SsdInitInterrupt(void) {
    sceSdSetSpu2IntrHandler(x1_SsdIrqInterruptProcess, &x1_SsdWork);
    sceSdSetTransIntrHandler(0, x1_SsdWaveTransferInterruptProcess, &x1_SsdWork);
    CpuEnableIntr();
    EnableIntr(SSD_INTR_SPU2_DMA0);
    EnableIntr(SSD_INTR_SPU2_DMA1);
    EnableIntr(SSD_INTR_SPU2);
    return 0;
}

/* Starts the hardware timer that calls SsdMainInterruptProcess at a fixed interval. */
int x1_SsdInitTimer(void) {
    IopSysClock clock;
    int timer;
    USec2SysClock(2000000, &clock);
    x1_SsdWork.timer_interval = clock.low / 1000;
    timer = AllocHardTimer(1, 32, 1);
    x1_SsdWork.timer_id = timer;
    SetTimerHandler(timer, x1_SsdWork.timer_interval, x1_SsdMainInterruptProcess, &x1_SsdWork);
    SetupHardTimer(timer, 1, 0, 1);
    StartHardTimer(timer);
    return 0;
}

/* Disables the SPU2 and DMA interrupts. */
void x1_SsdQuitInterrupt(void) {
    int previous_state;
    DisableIntr(SSD_INTR_SPU2_DMA0, &previous_state);
    DisableIntr(SSD_INTR_SPU2_DMA1, &previous_state);
    DisableIntr(SSD_INTR_SPU2, &previous_state);
}

/* Stops the main timer. */
void x1_SsdQuitTimer(void) {
    StopHardTimer(x1_SsdWork.timer_id);
    printf("SSD2 - Release timer interrupt.\n");
}

/* Resumes all devices and streams and restores the master volume. */
void x1_ssd_SsdResume(void) {
    CpuDisableIntr();
    x1_SsdResumeDeviceAll();
    x1_SsdResumePcmStream();
    x1_SsdResumeVagStream();
    sceSdSetParam(SD_P_MVOLL | SD_CORE_0, SSD_MASTER_VOLUME_DEFAULT);
    sceSdSetParam(SD_P_MVOLR | SD_CORE_0, SSD_MASTER_VOLUME_DEFAULT);
    sceSdSetParam(SD_P_MVOLL | SD_CORE_1, SSD_MASTER_VOLUME_DEFAULT);
    sceSdSetParam(SD_P_MVOLR | SD_CORE_1, SSD_MASTER_VOLUME_DEFAULT);
    x1_SsdWork.flags &= ~SSD_FLAG_SUSPENDED;
    CpuEnableIntr();
    printf("Ssd resume\n");
}

/* Suspends all devices and streams and mutes the master volume. */
void x1_ssd_SsdSuspend(void) {
    CpuDisableIntr();
    x1_SsdSuspendDeviceAll();
    x1_SsdSuspendPcmStream();
    x1_SsdSuspendVagStream();
    sceSdSetParam(SD_P_MVOLL | SD_CORE_0, 0);
    sceSdSetParam(SD_P_MVOLR | SD_CORE_0, 0);
    sceSdSetParam(SD_P_MVOLL | SD_CORE_1, 0);
    sceSdSetParam(SD_P_MVOLR | SD_CORE_1, 0);
    x1_SsdWork.flags |= SSD_FLAG_SUSPENDED;
    CpuEnableIntr();
    printf("Ssd suspend\n");
}

/* Starts the main timer and sets the enabled flag, unless the timer is locked or the driver is already enabled. */
void x1_SsdEnable(void) {
    if (!(x1_SsdWork.flags & SSD_FLAG_TIMER_LOCKED)) {
        if (!(x1_SsdWork.flags & SSD_FLAG_ENABLED)) {
            StartHardTimer(x1_SsdWork.timer_id);
            x1_SsdWork.flags |= SSD_FLAG_ENABLED;
        }
    }
}

/* Stops the main timer and clears the enabled flag, unless the timer is locked or the driver is not enabled. */
void x1_SsdDisable(void) {
    if (!(x1_SsdWork.flags & SSD_FLAG_TIMER_LOCKED)) {
        if (x1_SsdWork.flags & SSD_FLAG_ENABLED) {
            StopHardTimer(x1_SsdWork.timer_id);
            x1_SsdWork.flags &= ~SSD_FLAG_ENABLED;
        }
    }
}

/* Advances the random state and returns its low 15 bits. */
int x1_SsdGetRSRandom(void) {
    int state = x1_SsdWork.random_state;
    state ^= state << 17;
    state ^= state >> 15;
    x1_SsdWork.random_state = state;
    return state & 0x7fff;
}

/* Timer handler: runs the sequencer's interrupt process and returns the timer interval. */
unsigned int x1_SsdMainInterruptProcess(void *argument) {
    SsdGlobalWork *work = argument;
    x1_SsdSeqInterruptProcess(work);
    return work->timer_interval;
}

/* Appends process to the end of the process list and returns it. */
SsdProc *x1_SsdLinkProc(SsdProc *process, SsdProcCallback callback, void *argument) {
    SsdProc *tail;
    process->kind = SSD_PROC_LINKED;
    process->flags = 0;
    process->callback = callback;
    process->argument = argument;
    process->next = 0;
    tail = x1_SsdWork.processes;
    if (tail) {
        while (tail->next)
            tail = tail->next;
        tail->next = process;
    } else {
        x1_SsdWork.processes = process;
    }
    return process;
}

/* Removes process from the process list. */
void x1_SsdUnlinkProc(SsdProc *process) {
    SsdProc *previous = x1_SsdWork.processes;
    if (previous == process) {
        x1_SsdWork.processes = process->next;
    } else {
        while (previous->next != process)
            previous = previous->next;
        previous->next = process->next;
    }
    process->kind = 0;
}
