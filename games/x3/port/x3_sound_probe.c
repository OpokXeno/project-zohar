/* The sound probe of the port, see x3_sound_probe.h. */
#include "x3_sound_probe.h"

#include "x3_sound_internal.h"

#include "main/control_entry.h"
#include "main/moviePlayer.h"
#include "main/sound_driver.h"
#include "main/xgl_render.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The slot a probe bank goes to unless the argument says: the first slot of the map banks. */
#define PROBE_SLOT 16
/* Frames each sound of a bank is given by default. */
#define PROBE_FRAMES 45
#define PROBE_SETTLE_FRAMES 8
#define PROBE_LAYOUT_MODES 5
#define NAME_SIZE 128
/* The work buffer the probe gives the two ADX sound slots (the port's players only need one to be there). */
#define PROBE_WORK_BYTES 64

/* The game's own calls the probe uses (sound_driver.c). */
void *x3_soundWorkSource(int soundSlotNumber, void *workBuffer, int workBufferSize);
void x3_seBankInstall(int id, void *bankAddress);
void x3_seVoiceStartDefault(unsigned int voice);
void x3_soundLayoutModeSelect(int mode);
void x3_soundSlotStartFile(int soundSlotNumber, const char *fileKey);
int x3_soundSlotStatus(int soundSlotNumber);
s32 x3_soundEffectReturnSet(s32 requestedVolume);

typedef enum ProbeKind { PROBE_NONE, PROBE_NUMBER, PROBE_BANK, PROBE_MUSIC, PROBE_STREAM, PROBE_MOVIE } ProbeKind;

static struct {
    ProbeKind kind;
    char name[NAME_SIZE];
    int number;
    int mode;
    int repeat;
    int reverb;
    int slot;
    int frames;
} probe;

static unsigned char probe_work[2][PROBE_WORK_BYTES];

static int log_channel(void) {
    static int channel = -1;

    if (channel < 0)
        channel = zlog_channel("x3.sound_probe");
    return channel;
}

static int number(const char *text, int *out) {
    char *end = 0;
    long value;

    if (!text || !*text)
        return 0;
    value = strtol(text, &end, 0);
    if (*end != 0 || value < 0 || value > 0x7FFFFFF)
        return 0;
    *out = (int)value;
    return 1;
}

/* Splits text at commas into at most count fields (the text is changed). Returns the number. */
static int split(char *text, char **fields, int count) {
    int n = 0;

    while (n < count) {
        fields[n++] = text;
        text = strchr(text, ',');
        if (!text)
            break;
        *text++ = 0;
    }
    return n;
}

static int copy_name(const char *text) {
    if (strlen(text) == 0 || strlen(text) >= NAME_SIZE)
        return 0;
    strcpy(probe.name, text);
    return 1;
}

int x3_sound_probe_read(const char *spec) {
    char copy[512];
    char *f[6];
    int n;

    memset(&probe, 0, sizeof(probe));
    probe.mode = -1;
    probe.reverb = -1;
    probe.slot = PROBE_SLOT;
    probe.frames = PROBE_FRAMES;
    if (strlen(spec) < sizeof(copy)) {
        strcpy(copy, spec);
        n = split(copy, f, 6);
        if (n >= 2 && strcmp(f[0], "number") == 0) {
            int i;
            int positional = 0;

            probe.kind = PROBE_NUMBER;
            if (!number(f[1], &probe.number) || probe.number == 0 || probe.number >= SOUND_ASSIGN_COUNT) {
                probe.kind = PROBE_NONE;
            } else {
                for (i = 2; i < n; i++) {
                    if (strncmp(f[i], "repeat=", 7) == 0) {
                        if (!number(f[i] + 7, &probe.repeat))
                            probe.kind = PROBE_NONE;
                    } else if (strncmp(f[i], "reverb=", 7) == 0) {
                        if (!number(f[i] + 7, &probe.reverb))
                            probe.kind = PROBE_NONE;
                    } else if (positional == 0 && i == 2) {
                        if (!number(f[i], &probe.mode) || probe.mode >= PROBE_LAYOUT_MODES)
                            probe.kind = PROBE_NONE;
                        positional = 1;
                    } else if (positional == 1 && i == 3) {
                        if (!number(f[i], &probe.repeat))
                            probe.kind = PROBE_NONE;
                        positional = 2;
                    } else {
                        probe.kind = PROBE_NONE;
                    }
                }
            }
        } else if (n >= 2 && n <= 4 && strcmp(f[0], "bank") == 0) {
            probe.kind = PROBE_BANK;
            if (!copy_name(f[1]) || (n >= 3 && (!number(f[2], &probe.slot) || probe.slot >= X3_SND_BANK_SLOTS)) ||
                (n >= 4 && (!number(f[3], &probe.frames) || probe.frames == 0)))
                probe.kind = PROBE_NONE;
        } else if (n == 2 && strcmp(f[0], "music") == 0) {
            probe.kind = copy_name(f[1]) ? PROBE_MUSIC : PROBE_NONE;
        } else if (n == 2 && strcmp(f[0], "stream") == 0) {
            probe.kind = copy_name(f[1]) ? PROBE_STREAM : PROBE_NONE;
        } else if (n == 2 && strcmp(f[0], "movie") == 0) {
            probe.kind = copy_name(f[1]) ? PROBE_MOVIE : PROBE_NONE;
        }
    }
    if (probe.kind == PROBE_NONE) {
        zlog_write(log_channel(), ZLOG_WARN,
                   "the game argument 'sound=%s' is not sound=number,N[,MODE][,repeat=N][,reverb=N] "
                   "| bank,PATH[,SLOT[,FRAMES]] | music,NAME | stream,PATH | movie,NAME, ignored",
                   spec);
        return 0;
    }
    zlog_write(log_channel(), ZLOG_INFO, "the session plays the sound probe '%s' in place of the title", spec);
    return 1;
}

int x3_sound_probe_asked(void) {
    return probe.kind != PROBE_NONE;
}

static void sleep_frames(int frames) {
    while (frames-- > 0)
        x3_xglSleep();
}

static int peak_since(ZaBank *bank) {
    int left = 0, right = 0;

    if (!bank)
        return 0;
    za_bank_take_peak(bank, &left, &right);
    return left > right ? left : right;
}

static int active_voices(void) {
    int voice, count = 0;

    for (voice = 0; voice < X3_SND_VOICES; voice++) {
        if (x3_snd.voices[voice].used)
            count++;
    }
    return count;
}

/* Installs the bank file as the game's installer does, then plays every sound number that now names one of the slots
 * the file filled, one after another. */
static void play_bank(void) {
    unsigned int before[X3_SND_BANK_SLOTS];
    int filled[X3_SND_BANK_SLOTS];
    ZaBank *za = x3_snd_bank();
    size_t size;
    void *data;
    int slot, sound, played = 0;

    data = x3_snd_read_file(probe.name, &size);
    if (data == NULL) {
        zlog_write(log_channel(), ZLOG_WARN, "sound probe: the bank %s cannot be read", probe.name);
        return;
    }
    for (slot = 0; slot < X3_SND_BANK_SLOTS; slot++)
        before[slot] = x3_snd.slots[slot].generation;
    x3_seBankInstall(probe.slot, data);
    zmem_free(data);
    for (slot = 0; slot < X3_SND_BANK_SLOTS; slot++) {
        filled[slot] = x3_snd.slots[slot].generation != before[slot] && x3_snd.slots[slot].loaded;
        if (filled[slot])
            zlog_write(log_channel(), ZLOG_INFO, "sound probe: %s filled bank slot %d", probe.name, slot);
    }
    sleep_frames(2);
    for (sound = 1; sound < SOUND_ASSIGN_COUNT; sound++) {
        const unsigned int assign = x3_gSoundRecordBlock.channelAssign[sound];
        const int bank = (int)(assign >> 24);
        int frame, peak = 0, voices;

        if (assign == 0 || bank >= X3_SND_BANK_SLOTS || !filled[bank])
            continue;
        peak_since(za);
        x3_seVoiceStartDefault((unsigned int)sound);
        sleep_frames(2);
        voices = active_voices();
        for (frame = 2; frame < probe.frames; frame++) {
            const int p = peak_since(za);

            if (p > peak)
                peak = p;
            x3_xglSleep();
        }
        zlog_write(log_channel(), ZLOG_INFO, "sound probe: sound %d (slot %d, kind %d, group %d, index %d): %d voices, peak %d",
                   sound, bank, (int)((assign >> 16) & 0xFF), (int)((assign >> 8) & 0xFF), (int)(assign & 0xFF), voices,
                   peak);
        x3_soundChannelsReset();
        sleep_frames(PROBE_SETTLE_FRAMES);
        played++;
    }
    zlog_write(log_channel(), ZLOG_INFO, "sound probe: %d sounds of %s played", played, probe.name);
}

static void play_number(void) {
    int frame;

    if (probe.mode >= 0)
        x3_soundLayoutModeSelect(probe.mode);
    if (probe.reverb >= 0)
        x3_soundEffectReturnSet(probe.reverb);
    x3_seVoiceStartDefault((unsigned int)probe.number);
    for (frame = 1;; frame++) {
        x3_xglSleep();
        if (frame == 2)
            zlog_write(log_channel(), ZLOG_INFO, "sound probe: sound %d, %d voices", probe.number, active_voices());
        if (probe.repeat > 0 && frame % probe.repeat == 0)
            x3_seVoiceStartDefault((unsigned int)probe.number);
    }
}

static void play_movie(void) {
    MoviePlayerRecord player;
    signed char saved_vsyncs;
    uint64_t start;
    int opened;

    zlog_write(log_channel(), ZLOG_INFO, "sound probe: movie %s", probe.name);
    memset(&player, 0, sizeof(player));
    x3_moviePlayerSetDimensions(512, 448);
    x3_moviePlayerSetupObject(&player, 0, 0);
    opened = x3_moviePlayerStartFile(&player, probe.name);
    if (opened < 0 && strchr(probe.name, '.') == NULL) {
        char with_ext[NAME_SIZE + 8];

        snprintf(with_ext, sizeof(with_ext), "%s.sfd", probe.name);
        opened = x3_moviePlayerStartFile(&player, with_ext);
    }
    if (opened < 0) {
        zlog_write(log_channel(), ZLOG_WARN, "sound probe: the movie %s cannot be opened", probe.name);
        x3_moviePlayerReleaseHandle(&player);
        return;
    }
    saved_vsyncs = x3_gVsyncsPerFrame;
    x3_gVsyncsPerFrame = 1;
    start = zrt_clock_frame_count();
    while (x3_moviePlayerUpdate(&player) == 0)
        x3_xglSleep();
    x3_moviePlayerReleaseHandle(&player);
    x3_gVsyncsPerFrame = saved_vsyncs;
    zlog_write(log_channel(), ZLOG_INFO, "sound probe: the movie %s ended after %llu frames", probe.name,
               (unsigned long long)(zrt_clock_frame_count() - start));
}

int x3_sound_probe_run(void) {
    if (probe.kind == PROBE_NONE)
        return 0;
    x3_soundWorkSource(0, probe_work[0], PROBE_WORK_BYTES);
    x3_soundWorkSource(1, probe_work[1], PROBE_WORK_BYTES);
    sleep_frames(2);
    switch (probe.kind) {
    case PROBE_NUMBER: play_number(); break;
    case PROBE_BANK: play_bank(); break;
    case PROBE_MUSIC:
        x3_soundSlotStartNumbered(0, probe.name);
        sleep_frames(2);
        zlog_write(log_channel(), ZLOG_INFO, "sound probe: music %s, state %d", probe.name, x3_soundSlotStatus(0));
        break;
    case PROBE_STREAM:
        x3_soundSlotStartFile(1, probe.name);
        sleep_frames(2);
        zlog_write(log_channel(), ZLOG_INFO, "sound probe: stream %s, state %d", probe.name, x3_soundSlotStatus(1));
        break;
    case PROBE_MOVIE: play_movie(); break;
    default: break;
    }
    for (;;)
        x3_xglSleep();
}
