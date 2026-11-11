/* The sound probe of the port (x1_boot.h, game argument sound=): plays one sound effect, one
 * music sequence, one stream or one movie in isolation through the game's own sound calls,
 * so that a step run with --audio-out records it alone. It runs in place of the logos and the
 * title, after the start-up has loaded the resident system banks, and holds the frame loop
 * until the run ends. Nothing of the game's state is touched beyond the sound slots it loads. */
#include "x1_boot.h"

#include "common.h"
#include "main/control_entry.h"
#include "main/ssd_1.h"
#include "main/xgl_1.h"
#include "main/xgl_cd.h"
#include "main/xgl_sound.h"
#include "main/xgl_thread.h"
#include "zohar/zlog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Functions of main/xgl_sound.c that its header does not declare. */
void x1_xglSoundLoadEffect(const char *file_name, void *buffer, int bank);
int x1_xglSoundSendSed(void *sed, int bank);

/* The effect bank slot the probe loads into: slot 1, the common field bank of the game. Slot 0
 * keeps the resident system bank REGIST, which the probe plays from without loading. */
#define PROBE_EFFECT_SLOT 1
/* The sequence channel of the probe, and the slot of an environment bank (command_loadse's). */
#define PROBE_SEQUENCE_CHANNEL 0
#define PROBE_ENVIRONMENT_SLOT 3
/* The game's own stream defaults: 48 kHz is pitch 0x1000, the volume and the centre pan of
 * Sound.streamPlay's one-argument form. */
#define PROBE_STREAM_PITCH 0x1000
#define PROBE_STREAM_VOLUME 127
#define PROBE_STREAM_PAN 64
/* Ring size of the movie reader, as GameMpeg2Play gives it. */
#define PROBE_MOVIE_RING_SIZE 0x40000
/* Frames the probe waits after loading before it starts the sound, so that the start does not
 * fall on the frame of a load. */
#define PROBE_START_DELAY 2

typedef enum ProbeKind { PROBE_NONE, PROBE_EFFECT, PROBE_BATTLE_EFFECT, PROBE_MUSIC, PROBE_STREAM, PROBE_MOVIE } ProbeKind;

static struct {
    ProbeKind kind;
    char name[200];        /* bank, file or movie name */
    char wave_bank[200];   /* music: the SWD to send to the channel, empty for the music's own */
    char environment[64];  /* music: an environment bank for effect slot 3 */
    int pair;              /* battle container: the SED and SWD pair */
    int id;                /* effect index, stream id */
    int nth;               /* effect: with @N, the Nth playable effect of the bank instead of id */
    int volume;            /* music volume, 0 to 127 */
    int repeat;            /* effect: replay every this many frames, 0 for once */
} probe;

static int log_channel(void) {
    static int channel = -1;
    if (channel < 0)
        channel = zlog_channel("x1.sound_probe");
    return channel;
}

/* Copies text into out and turns forward slashes into the game's backslashes. */
static void copy_path(char *out, size_t size, const char *text, size_t length) {
    size_t i;

    if (length >= size)
        length = size - 1;
    for (i = 0; i < length; i++)
        out[i] = text[i] == '/' ? '\\' : text[i];
    out[length] = 0;
}

/* Splits text at commas into at most count fields. Returns the number of fields. */
static int split(const char *text, const char **fields, size_t *lengths, int count) {
    int n = 0;

    while (n < count) {
        const char *comma = strchr(text, ',');

        fields[n] = text;
        lengths[n] = comma ? (size_t)(comma - text) : strlen(text);
        n++;
        if (!comma)
            break;
        text = comma + 1;
    }
    return n;
}

static int field_number(const char *text, size_t length, int *out) {
    char buffer[32];
    char *end = 0;
    long value;

    if (length == 0 || length >= sizeof(buffer))
        return 0;
    memcpy(buffer, text, length);
    buffer[length] = 0;
    value = strtol(buffer, &end, 0);
    if (*end != 0 || value < 0 || value > 0x7FFFFFFF)
        return 0;
    *out = (int)value;
    return 1;
}

/* An effect index: a number, or @N for the Nth effect of the bank that has tracks. */
static int field_effect(const char *text, size_t length) {
    if (length > 1 && text[0] == '@')
        return field_number(text + 1, length - 1, &probe.nth) && probe.nth > 0;
    return field_number(text, length, &probe.id);
}

int x1_boot_read_sound_probe(const char *spec) {
    const char *f[6];
    size_t l[6];
    int n = split(spec, f, l, 6);
    int i;

    memset(&probe, 0, sizeof(probe));
    probe.volume = SOUND_VOLUME_MAX;
    if (n >= 3 && l[0] == 6 && memcmp(f[0], "effect", 6) == 0) {
        probe.kind = PROBE_EFFECT;
        copy_path(probe.name, sizeof(probe.name), f[1], l[1]);
        if (!field_effect(f[2], l[2]) || (n >= 4 && !field_number(f[3], l[3], &probe.repeat)))
            probe.kind = PROBE_NONE;
    } else if (n >= 4 && l[0] == 6 && memcmp(f[0], "battle", 6) == 0) {
        probe.kind = PROBE_BATTLE_EFFECT;
        copy_path(probe.name, sizeof(probe.name), f[1], l[1]);
        if (!field_number(f[2], l[2], &probe.pair) || !field_effect(f[3], l[3]) ||
            (n >= 5 && !field_number(f[4], l[4], &probe.repeat)))
            probe.kind = PROBE_NONE;
    } else if (n >= 2 && l[0] == 5 && memcmp(f[0], "music", 5) == 0) {
        probe.kind = PROBE_MUSIC;
        copy_path(probe.name, sizeof(probe.name), f[1], l[1]);
        for (i = 2; i < n; i++) {
            if (l[i] > 4 && memcmp(f[i], "swd=", 4) == 0)
                copy_path(probe.wave_bank, sizeof(probe.wave_bank), f[i] + 4, l[i] - 4);
            else if (l[i] > 4 && memcmp(f[i], "env=", 4) == 0)
                copy_path(probe.environment, sizeof(probe.environment), f[i] + 4, l[i] - 4);
            else if (!(l[i] > 7 && memcmp(f[i], "volume=", 7) == 0 && field_number(f[i] + 7, l[i] - 7, &probe.volume) &&
                       probe.volume <= SOUND_VOLUME_MAX))
                probe.kind = PROBE_NONE;
        }
    } else if (n == 2 && l[0] == 6 && memcmp(f[0], "stream", 6) == 0) {
        probe.kind = PROBE_STREAM;
        if (!field_number(f[1], l[1], &probe.id))
            probe.kind = PROBE_NONE;
    } else if (n == 2 && l[0] == 5 && memcmp(f[0], "movie", 5) == 0) {
        probe.kind = PROBE_MOVIE;
        copy_path(probe.name, sizeof(probe.name), f[1], l[1]);
    }
    if (probe.kind == PROBE_NONE) {
        zlog_write(log_channel(), ZLOG_WARN,
                   "the game argument 'sound=%s' is not sound=effect,BANK,INDEX[,REPEAT] | battle,FILE,PAIR,INDEX[,REPEAT] "
                   "| music,PATH[,swd=PATH][,env=BANK][,volume=N] | stream,ID | movie,PATH, ignored",
                   spec);
        return 0;
    }
    zlog_write(log_channel(), ZLOG_INFO, "the session plays the sound probe '%s' in place of the title", spec);
    return 1;
}

int x1_boot_take_sound_probe(void) {
    return probe.kind != PROBE_NONE;
}

static void sleep_frames(int frames) {
    while (frames-- > 0)
        x1_xglSleep();
}

/* Reads a file of the game into the work area. Returns its size, or a negative value. */
static int read_file(const char *path, void *buffer) {
    const int size = x1_xglCdReadFile(path, buffer, 0, 0);

    if (size <= 0)
        zlog_write(log_channel(), ZLOG_WARN, "sound probe: the file '%s' cannot be read", path);
    return size;
}

/* The effect index to play: the given one, or for @N the Nth entry of the SED's offset table
 * (u16 count at +0x1A, u16 offsets from +0x34) whose offset is not 0 and whose track count (the
 * entry's byte 3) is not 0. Effect 0 never exists and many banks have holes. */
static int effect_index(const u8 *sed, int size) {
    int count;
    int i;
    int left = probe.nth;

    if (probe.nth == 0)
        return probe.id;
    if (size < 0x34 || memcmp(sed, "seds", 4) != 0)
        return -1;
    count = sed[0x1A] | (sed[0x1B] << 8);
    for (i = 1; i < count && 0x34 + i * 2 + 1 < size; i++) {
        const int offset = sed[0x34 + i * 2] | (sed[0x35 + i * 2] << 8);

        if (offset != 0 && offset + 3 < size && sed[offset + 3] != 0 && --left == 0) {
            zlog_write(log_channel(), ZLOG_INFO,
                       "sound probe: effect @%d of the bank is index %d (flags 0x%02x, volume %d, priority %d, %d tracks)",
                       probe.nth, i, sed[offset], sed[offset + 1], sed[offset + 2], sed[offset + 3]);
            return i;
        }
    }
    zlog_write(log_channel(), ZLOG_WARN, "sound probe: the bank has fewer than %d playable effects", probe.nth);
    return -1;
}

/* An effect: the bank's SWD and SED as xglSoundLoadEffect loads them, then the effect by its
 * index in the bank as xglSoundEffectNormalID plays it. REGIST is the resident bank of slot 0. */
static int effect_start(void) {
    char path[256];
    int slot = 0;
    int index;

    /* The field's segment rule (GameCFSoundReload): banks that name 0x70000 fill 64 KiB segments. */
    x1_SsdSetSegmentAllocMode(0x70000, 0x10000);
    if (strcmp(probe.name, "REGIST") != 0) {
        slot = PROBE_EFFECT_SLOT;
        x1_xglSoundLoadEffect(probe.name, x1_WorkEnd, slot);
    }
    if (x1_SoundWork.effect_banks[slot].handle == SOUND_HANDLE_NONE) {
        zlog_write(log_channel(), ZLOG_WARN, "sound probe: the effect bank '%s' did not load", probe.name);
        return -1;
    }
    /* The bank's SED for @N, read again into the work area. */
    snprintf(path, sizeof(path), "data\\sound\\sed\\%s.SED", probe.name);
    index = effect_index(x1_WorkEnd, probe.nth ? x1_xglCdReadFile(path, x1_WorkEnd, 0, 0) : 0);
    if (index < 0)
        return -1;
    return (slot << 16) | (index & 0xFFFF);
}

/* A battle effect: one SED and SWD pair of a container of data\yamamoto\snd\sed\, sent to an
 * effect slot with xglSoundSendSwd and xglSoundSendSed as the battle's sndSeTrans does. */
static int battle_effect_start(void) {
    char path[256];
    const u32 *header = (const u32 *)x1_WorkEnd;
    int size;
    int index;
    u32 count;

    snprintf(path, sizeof(path), "data\\yamamoto\\snd\\sed\\%s.bin", probe.name);
    size = read_file(path, x1_WorkEnd);
    if (size <= 0)
        return -1;
    count = header[0] / 2;
    if ((u32)probe.pair >= count || header[2 + probe.pair * 2 + 1] >= (u32)size) {
        zlog_write(log_channel(), ZLOG_WARN, "sound probe: '%s' has %u pairs, no pair %d", path, count, probe.pair);
        return -1;
    }
    /* The segment rule of the battle (GameCFSoundPurge before it): the banks of the containers
     * name 0xA8000 and fill 64 KiB segments from there instead of overwriting each other. */
    x1_SsdSetSegmentAllocMode(0xA8000, 0x10000);
    /* The chosen pair goes to effect slot 1, where the battle keeps most unit sounds (sndBankGet). */
    x1_xglSoundSendSwd(x1_WorkEnd + header[2 + probe.pair * 2 + 1], PROBE_EFFECT_SLOT);
    while (x1_SsdSpuDmaCompleted(0) != 0) {
    }
    x1_xglSoundSendSed(x1_WorkEnd + header[2 + probe.pair * 2], PROBE_EFFECT_SLOT);
    if (x1_SoundWork.effect_banks[PROBE_EFFECT_SLOT].handle == SOUND_HANDLE_NONE)
        return -1;
    index = effect_index(x1_WorkEnd + header[2 + probe.pair * 2],
                         (int)(header[2 + probe.pair * 2 + 1] - header[2 + probe.pair * 2]));
    if (index < 0)
        return -1;
    return (PROBE_EFFECT_SLOT << 16) | (index & 0xFFFF);
}

/* Music: an environment bank into effect slot 3 as the scene command loadse does, the wave
 * bank into the channel and the SMD as the battle and U.M.N. music are sent, then
 * xglSoundSequenceNormal2. */
static int music_start(void) {
    char path[256];

    if (probe.environment[0])
        x1_xglSoundLoadEffect(probe.environment, x1_WorkEnd, PROBE_ENVIRONMENT_SLOT);
    snprintf(path, sizeof(path), "%s.SWD", probe.wave_bank[0] ? probe.wave_bank : probe.name);
    if (x1_xglCdReadFile(path, x1_WorkEnd, 0, 0) > 0) {
        x1_xglSoundSendSwd(x1_WorkEnd, -1 - PROBE_SEQUENCE_CHANNEL);
        while (x1_SsdSpuDmaCompleted(0) != 0) {
        }
    } else if (probe.wave_bank[0]) {
        zlog_write(log_channel(), ZLOG_WARN, "sound probe: the wave bank '%s' cannot be read", path);
    }
    snprintf(path, sizeof(path), "%s.SMD", probe.name);
    if (read_file(path, x1_WorkEnd) <= 0)
        return 0;
    if (x1_xglSoundSendSmd2(x1_WorkEnd, PROBE_SEQUENCE_CHANNEL) == SOUND_HANDLE_NONE) {
        zlog_write(log_channel(), ZLOG_WARN, "sound probe: the driver refused the sequence '%s'", path);
        return 0;
    }
    sleep_frames(PROBE_START_DELAY);
    x1_xglSoundSequenceNormal2(PROBE_SEQUENCE_CHANNEL, probe.volume);
    return 1;
}

/* A stream by the id of Sound.streamPlay: below 1,000,000 a mono .vdm with the centre pan,
 * else a stereo .vds, at 48 kHz, fed every frame by xglSoundStreamMain. */
static int stream_start(void) {
    char path[64];

    snprintf(path, sizeof(path), "data\\sound\\vda\\s%06d.%s", probe.id % 1000000, probe.id < 1000000 ? "vdm" : "vds");
    sleep_frames(PROBE_START_DELAY);
    if (probe.id < 1000000)
        x1_xglSoundStreamOpenVagMultiParam(0, path, PROBE_STREAM_PITCH, PROBE_STREAM_VOLUME, PROBE_STREAM_PAN);
    else
        x1_xglSoundStreamOpenVagStereoParam(0, path, PROBE_STREAM_PITCH, PROBE_STREAM_VOLUME);
    return 1;
}

/* A movie through the game's program stream player, as GameMpeg2Play plays it without captions. */
static void movie_run(void) {
    XglMovieInfo mpeg;
    char path[256];

    snprintf(path, sizeof(path), "data\\movie\\mpeg2\\%s.pss", probe.name);
    memset(&mpeg, 0, sizeof(mpeg));
    x1_xglMpeg2InfoInit2(&mpeg, x1_WorkEnd, PROBE_MOVIE_RING_SIZE);
    if (x1_xglMpeg2Open(&mpeg, path) < 0) {
        zlog_write(log_channel(), ZLOG_WARN, "sound probe: the movie '%s' cannot be opened", path);
        return;
    }
    /* One picture per frame, as GameMpeg2Play sleeps once after each picture. */
    while (x1_xglMpeg2Play(&mpeg) == 0) {
        x1_xglSleep();
    }
    x1_xglMpeg2Close(&mpeg);
    zlog_write(log_channel(), ZLOG_INFO, "sound probe: the movie '%s' ended", path);
}

void x1_sound_probe_run(void) {
    int effect = -1;
    int frame = 0;

    switch (probe.kind) {
    case PROBE_EFFECT: effect = effect_start(); break;
    case PROBE_BATTLE_EFFECT: effect = battle_effect_start(); break;
    case PROBE_MUSIC: music_start(); break;
    case PROBE_STREAM: stream_start(); break;
    case PROBE_MOVIE: movie_run(); break;
    default: break;
    }
    if (effect >= 0)
        sleep_frames(PROBE_START_DELAY);
    /* The run ends with --frames. Until then the probe replays an effect when asked and feeds a
     * stream, and the frame loop sends the queued effect packets. */
    for (;; frame++) {
        if (effect >= 0 && (frame == 0 || (probe.repeat > 0 && frame % probe.repeat == 0)))
            x1_xglSoundEffectNormalID(effect, 0);
        if (probe.kind == PROBE_STREAM)
            x1_xglSoundStreamMain();
        x1_xglSleep();
    }
}
