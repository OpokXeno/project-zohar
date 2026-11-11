/* The full-screen movies of the game against the user's converted data.
 *
 * The game boots on its own threads as in test_x1_boot.c, the script skips the logos and
 * chooses "New Game", and the play session is a stand-in that calls the field's movie
 * player, GameMpeg2Play, twice:
 *
 *   1. data\movie\mpeg2\1004_1.pss, 140 pictures, to its end. Counted: the pictures, the
 *      frame of the end signal, the sound bytes handed to the sound driver against the
 *      bytes the file holds. A drawn frame is compared with the picture decoded directly.
 *      The mixed sound is compared with the movie's sound decoded by the test: where in
 *      the mix each part of the sound is heard tells how far the sound is from its
 *      picture, at the start and at the end of the movie.
 *   2. data\movie\mpeg2\prologue.pss for 300 pictures, then START (the pause screen) and
 *      TRIANGLE (skip) through the input module. The movie must stop with the skip signal
 *      to the script and the finish signal with mode 2.
 *
 * The clock runs in the deterministic mode and the test pulls the mixer itself, 1,601.6
 * output frames per logic frame, which is the ratio the frame clock keeps in a session.
 *
 * A frame of each movie is written to PICTURE_FOLDER for looking at, and three seconds of
 * the mixed sound of the second movie for listening. Exit code 77 means that the packs, the
 * movie library or a graphics device are not there and the test was skipped. */
#include "shared.h"
#include "game_movie.h"
#include "main/control_entry.h"
#include "main/game_loop_state.h"
#include "main/game_movie.h"
#include "main/ssd_3.h"
#include "main/ssd_init.h"
#include "main/xgl_1.h"
#include "main/xgl_mc.h"
#include "main/xgl_pad.h"
#include "main/xgl_thread.h"
#include "x1_boot.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_movie.h"
#include "x1_overlay.h"
#include "x1_saves.h"
#include "x1_sound_hw.h"
#include "zohar/zfs.h"
#include "zohar/zi.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zp.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"
#include "zohar/zv.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <math.h>
#include <sys/stat.h>
#include "x1_test_data.h"

#undef printf

#define MAIN_PACK X1_TEST_MAIN_PACK
#define RENDER_PACK X1_TEST_RENDER_PACK
#define PICTURE_FOLDER X1_TEST_OUTPUT("movie-check")
#define SHORT_MOVIE "data\\movie\\mpeg2\\1004_1.pss"
#define SHORT_MOVIE_PICTURES 140
#define LONG_MOVIE "data\\movie\\mpeg2\\prologue.pss"
#define LONG_MOVIE_PICTURES 300

/* The buttons of a gamepad by position, as the platform layer numbers them. */
enum { BUTTON_NORTH = 3, BUTTON_START = 6 };
#define GAMEPAD_ID 9

#define ROUND_LIMIT 2400
#define TITLE_SETTLE_ROUNDS 100

/* Output frames of the mixer per logic frame: 48000 * 1001 / 30000. */
#define FRAMES_PER_ROUND_NUM 8008
#define FRAMES_PER_ROUND_DEN 5
#define FRAMES_PER_ROUND 1601.6

extern PadPrefix x1_PadData;

static int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)

static ZrContext *context;
static ZfsSystem *files;
static ZaBank *bank;
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];
static int rounds;

/* ---- The mixer, pulled by the logic frame, and its recording ---- */
static int16_t *mix; /* stereo frames since the start of the program */
static long long mix_frames;
static long long mix_capacity;

static void pull_mixer(void) {
    long long target = (long long)rounds * FRAMES_PER_ROUND_NUM / FRAMES_PER_ROUND_DEN;
    int count = (int)(target - mix_frames);

    if (count <= 0 || mix_frames + count > mix_capacity)
        return;
    za_bank_render(bank, mix + mix_frames * 2, count);
    mix_frames += count;
}

static void write_wave(const char *name, const int16_t *stereo, int frames) {
    char path[256];
    unsigned char header[44];
    unsigned int bytes = (unsigned int)frames * 4;
    unsigned int rate = ZA_OUTPUT_RATE;
    FILE *out;

    x1_test_make_output(PICTURE_FOLDER);
    snprintf(path, sizeof(path), PICTURE_FOLDER "/%s", name);
    out = fopen(path, "wb");
    if (!out) {
        CHECK(out != 0);
        return;
    }
    memcpy(header, "RIFF", 4);
    *(unsigned int *)(header + 4) = 36 + bytes;
    memcpy(header + 8, "WAVEfmt ", 8);
    *(unsigned int *)(header + 16) = 16;
    *(unsigned short *)(header + 20) = 1;
    *(unsigned short *)(header + 22) = 2;
    *(unsigned int *)(header + 24) = rate;
    *(unsigned int *)(header + 28) = rate * 4;
    *(unsigned short *)(header + 32) = 4;
    *(unsigned short *)(header + 34) = 16;
    memcpy(header + 36, "data", 4);
    *(unsigned int *)(header + 40) = bytes;
    fwrite(header, 1, sizeof(header), out);
    fwrite(stereo, 4, (size_t)frames, out);
    fclose(out);
    printf("sound: %s\n", path);
}

/* Peak and root mean square of both channels, of full scale 32768. */
static void levels(const int16_t *stereo, long long frames, int *peak, double *rms) {
    double sum = 0.0;
    long long index;
    int high = 0;

    for (index = 0; index < frames * 2; index++) {
        int value = stereo[index] < 0 ? -stereo[index] : stereo[index];

        if (value > high)
            high = value;
        sum += (double)value * value;
    }
    *peak = high;
    *rms = frames > 0 ? sqrt(sum / (double)(frames * 2)) : 0.0;
}

/* ---- The movie's sound decoded by the test ---- */

/* The left channel of a sound body: blocks of 1024 bytes, left and right in turn, each a row
 * of 16-byte packets of 28 samples with a shift, a predictor number and a flag byte. */
static int16_t *decode_left(const unsigned char *body, long long bytes, long long *samples) {
    static const int predictor[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};
    long long blocks = bytes / (X1_MOVIE_SOUND_INTERLEAVE * 2);
    int16_t *out = malloc((size_t)(blocks * 64 * 28 + 1) * sizeof(int16_t));
    long long count = 0;
    long long block;
    int older = 0, old = 0;
    int packet, nibble;

    for (block = 0; block < blocks; block++) {
        const unsigned char *left = body + block * X1_MOVIE_SOUND_INTERLEAVE * 2;

        for (packet = 0; packet < 64; packet++) {
            const unsigned char *p = left + packet * 16;
            int shift = p[0] & 15;
            int filter = p[0] >> 4;

            if (filter > 4)
                filter = 0;
            for (nibble = 0; nibble < 28; nibble++) {
                int raw = (p[2 + nibble / 2] >> ((nibble & 1) * 4)) & 15;
                int value = (int16_t)(raw << 12) >> shift;

                value += (old * predictor[filter][0] + older * predictor[filter][1]) >> 6;
                if (value > 32767)
                    value = 32767;
                if (value < -32768)
                    value = -32768;
                older = old;
                old = value;
                out[count++] = (int16_t)value;
            }
        }
    }
    *samples = count;
    return out;
}

/* Where in the mix the window of the decoded sound at source is heard best: the lag in
 * output frames after origin + source, searched from 0 to lag_limit. quality receives the
 * normalised correlation, 1.0 for the same wave. Returns -1 when the window is too quiet. */
static int find_lag(const int16_t *reference, long long source, int window, long long origin, int lag_limit,
                    double *quality) {
    double reference_energy = 0.0;
    double best = -2.0;
    int best_lag = -1;
    int lag, index;

    for (index = 0; index < window; index++)
        reference_energy += (double)reference[source + index] * reference[source + index];
    if (reference_energy / window < 100.0 * 100.0)
        return -1;
    for (lag = 0; lag <= lag_limit; lag++) {
        const int16_t *heard = mix + (origin + source + lag) * 2;
        double cross = 0.0, energy = 0.0, value;

        if (origin + source + lag + window > mix_frames)
            break;
        for (index = 0; index < window; index++) {
            cross += (double)reference[source + index] * heard[index * 2];
            energy += (double)heard[index * 2] * heard[index * 2];
        }
        value = energy > 0.0 ? cross / sqrt(energy * reference_energy) : 0.0;
        if (value > best) {
            best = value;
            best_lag = lag;
        }
    }
    *quality = best;
    return best_lag;
}

/* ---- Looking at the frame ---- */
static void write_picture(const char *name) {
    static unsigned char rgb[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3];
    char path[256];
    int i;

    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++)
        memcpy(&rgb[i * 3], &pixels[i * 4], 3);
    x1_test_make_output(PICTURE_FOLDER);
    snprintf(path, sizeof(path), PICTURE_FOLDER "/%s.png", name);
    if (stbi_write_png(path, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 3, rgb, ZR_GAME_WIDTH * 3))
        printf("picture: %s\n", path);
}

/* The pictures first to first + count - 1 of a movie, decoded directly. */
#define KEPT_PICTURES 3
static unsigned char *kept[KEPT_PICTURES];

static void keep_pictures(const char *key, int first) {
    ZvOpenParams params = {ZV_KIND_PSS, 0};
    ZfsFile *file = zfs_open(files, key);
    ZvPss *movie = file ? zv_pss_open(file, &params) : 0;
    ZvPicture picture;
    int index;

    CHECK(movie != 0);
    if (!movie)
        return;
    for (index = 0; index < first + KEPT_PICTURES; index++) {
        CHECK(zv_pss_next_picture(movie, &picture) == 1);
        if (index >= first) {
            CHECK(picture.width == ZR_GAME_WIDTH && picture.height == ZR_GAME_HEIGHT);
            if (!kept[index - first])
                kept[index - first] = malloc(sizeof(pixels));
            memcpy(kept[index - first], picture.rgba, sizeof(pixels));
        }
    }
    zv_pss_close(movie);
}

/* Mean absolute difference per color channel between the game target and a kept picture. */
static double kept_difference(int which) {
    long long sum = 0;
    int i, c;

    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++)
        for (c = 0; c < 3; c++)
            sum += abs(pixels[i * 4 + c] - kept[which][i * 4 + c]);
    return (double)sum / (ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3);
}

/* Reads the target and reports which kept picture it shows. */
static int look_at_frame(const char *name, double *difference) {
    int which, best = -1;
    int low = 255, high = 0, i, c;

    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
    write_picture(name);
    *difference = 1000.0;
    for (which = 0; which < KEPT_PICTURES; which++) {
        double value = kept[which] ? kept_difference(which) : 1000.0;

        if (value < *difference) {
            *difference = value;
            best = which;
        }
    }
    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++) {
        for (c = 0; c < 3; c++) {
            if (pixels[i * 4 + c] < low)
                low = pixels[i * 4 + c];
            if (pixels[i * 4 + c] > high)
                high = pixels[i * 4 + c];
        }
    }
    /* A picture, not one flat color. */
    CHECK(high - low > 64);
    return best;
}

/* ---- The signals of the movie player, and other parts of the game that are not linked ---- */
char x1_GameMovieTransparent;
char x1_GameMovieAlpha;
short x1_GameMovieFrame;

static int start_signals, finish_signals, finish_mode = -1, fade_cancels;
static int start_round, finish_round;
static long long start_mix_frames;
static int pause_screens, seek_error_screens;

void x1_nmlModelSendSignalMovieStart(void) {
    start_signals++;
    start_round = rounds;
    start_mix_frames = (long long)za_bank_frames_rendered(bank);
}

void x1_nmlModelSendSignalMovieFinish(int mode) {
    finish_signals++;
    finish_mode = mode;
    finish_round = rounds;
}

void x1_nmlModelSetActiveFadeInCancel(int frames) {
    (void)frames;
    fade_cancels++;
}

/* The script host: an event is active or not, and the skip signal is counted. */
static int event_active, skip_signals;

int x1_SCRIPT_getEventActiveFlag(void) {
    return event_active;
}

int x1_SCRIPT_getFadeTime(void) {
    return 30;
}

void x1_SCRIPT_sendMovieSkipSignal(void) {
    skip_signals++;
}

/* The resource system: the free memory where the player reads the caption file, and the
 * block of the scene movie, which this test does not play. */
static char resource_memory[0x10000];

char *x1_GameResourceGetFreeAddr(void) {
    return resource_memory;
}

void *x1_GameResourceAlloc(int size) {
    return calloc(1, (size_t)size);
}

void x1_GamePauseDispEvent(void) {
    pause_screens++;
}

void x1_GamePauseDispBG(void) {
    seek_error_screens++;
}

/* ---- The script, on the main thread's turn ---- */
static void button(int which, int down) {
    ZpEvent e;
    memset(&e, 0, sizeof(e));
    e.type = ZP_EVENT_GAMEPAD_BUTTON;
    e.a = GAMEPAD_ID;
    e.b = which;
    e.c = down;
    zi_handle_event(&e);
}

#define BUTTON_KINDS 16
static int release_round[BUTTON_KINDS];

static void press(int which) {
    button(which, 1);
    release_round[which] = rounds + 2;
}

static void release_due(void) {
    int which;

    for (which = 0; which < BUTTON_KINDS; which++) {
        if (release_round[which] != 0 && rounds >= release_round[which]) {
            button(which, 0);
            release_round[which] = 0;
        }
    }
}

enum {
    PHASE_BOOT,        /* the logos are skipped, the title chooses "New Game" */
    PHASE_SHORT,       /* the short movie plays to its end */
    PHASE_LONG,        /* the long movie plays its first pictures */
    PHASE_LONG_PAUSED, /* START was pressed: the pause screen */
    PHASE_LONG_SKIP,   /* TRIANGLE was pressed */
    PHASE_DONE
};
static int phase, since;
static int game_reached;
static int logo_seen, title_rounds;

/* What the script saw of the short movie. */
static int short_frame_picture = -1;
static double short_frame_difference;
static int short_most_pictures;
/* What it saw of the long movie. */
static int long_frame_picture = -1;
static double long_frame_difference;
static int long_pause_round, long_pause_pictures, long_skip_round;
static int long_pictures_in_pause = -1;
static int triangle_seen;

static void enter(int next) {
    phase = next;
    since = 0;
}

static void script(void) {
    X1MovieStreamStats stats;

    since++;
    x1_movie_stream_stats(&stats);
    switch (phase) {
    case PHASE_BOOT:
        if (x1_movie_open_count() == 1) {
            logo_seen = 1;
            title_rounds = 0;
            if (since % 8 == 0)
                press(BUTTON_START);
        } else if (logo_seen) {
            title_rounds++;
            if (title_rounds >= TITLE_SETTLE_ROUNDS && (title_rounds - TITLE_SETTLE_ROUNDS) % 40 == 0)
                press(BUTTON_START);
        }
        break;
    case PHASE_SHORT:
        if (stats.open && stats.pictures > short_most_pictures)
            short_most_pictures = stats.pictures;
        /* The frame on the target is the one that the round before built. */
        if (stats.open && stats.pictures == 101 && short_frame_picture < 0)
            short_frame_picture = 98 + look_at_frame("1004_1_frame", &short_frame_difference);
        break;
    case PHASE_LONG:
        if (stats.open && stats.pictures == 201 && long_frame_picture < 0)
            long_frame_picture = 198 + look_at_frame("prologue_frame", &long_frame_difference);
        if (stats.open && stats.pictures >= LONG_MOVIE_PICTURES) {
            press(BUTTON_START);
            enter(PHASE_LONG_PAUSED);
        }
        break;
    case PHASE_LONG_PAUSED:
        /* The pause screen is drawn twice, then the player waits for a button. */
        if (pause_screens == 2 && long_pause_round == 0) {
            long_pause_round = rounds;
            long_pause_pictures = stats.pictures;
        }
        if (long_pause_round != 0 && rounds == long_pause_round + 6) {
            long_pictures_in_pause = stats.pictures;
            press(BUTTON_NORTH);
            long_skip_round = rounds;
            enter(PHASE_LONG_SKIP);
        }
        CHECK(since < 20);
        break;
    case PHASE_LONG_SKIP:
        if (x1_PadData.half_28 & PAD_TRIANGLE)
            triangle_seen = 1;
        CHECK(since < 20 || finish_signals == 2);
        break;
    default: break;
    }
}

void x1_session_main_turn(void *user) {
    (void)user;
    rounds++;
    release_due();
    script();
    zi_frame_advance();
    pull_mixer();
    if (rounds >= ROUND_LIMIT) {
        fprintf(stderr, "the script did not finish in %d rounds (phase %d)\n", ROUND_LIMIT, phase);
        failures++;
        zrt_coop_request_exit(1);
    }
}

/* ---- The play session: the two movies, on the control thread ---- */

/* The sound body of a movie as the file holds it. */
static unsigned char *read_sound(const char *key, long long *total, int *sample_rate) {
    ZvOpenParams params = {ZV_KIND_PSS, 0};
    ZfsFile *file = zfs_open(files, key);
    ZvPss *movie = file ? zv_pss_open(file, &params) : 0;
    ZvPssAudioInfo info;
    unsigned char *body;

    *total = 0;
    CHECK(movie != 0);
    if (!movie)
        return 0;
    CHECK(zv_pss_audio_info(movie, &info) == Z_OK);
    *sample_rate = (int)info.sample_rate;
    *total = zv_pss_audio_total(movie);
    CHECK(*total > 0);
    body = malloc((size_t)*total + 1);
    CHECK(zv_pss_read_audio(movie, body, (int)*total, 0) == *total);
    zv_pss_close(movie);
    return body;
}

static void short_movie(void) {
    X1MovieStreamStats stats;
    unsigned char *body;
    int16_t *reference;
    long long total, samples, source, origin;
    int sample_rate = 0;
    int status = 0, peak = 0;
    int lag, first_lag = -1, low_lag = 1 << 30, high_lag = -1, windows = 0;
    double rms = 0.0, quality = 0.0, worst_quality = 1.0;
    const int window = 4096;

    body = read_sound(SHORT_MOVIE, &total, &sample_rate);
    keep_pictures(SHORT_MOVIE, 98);
    enter(PHASE_SHORT);
    CHECK(x1_movie_clock_follows_sound() == 0);
    x1_GameMpeg2Play(SHORT_MOVIE, 0);

    /* The signals: one start, one finish with the mode that was passed. Open and the first
     * picture are in the frame of the start signal, picture n is in frame n after it, and
     * the call after the last picture reports the end. */
    CHECK(start_signals == 1 && finish_signals == 1 && finish_mode == 0);
    printf("%s: the end signal came %d frames after the start signal\n", SHORT_MOVIE, finish_round - start_round);
    CHECK(finish_round - start_round == SHORT_MOVIE_PICTURES);
    CHECK(skip_signals == 0 && fade_cancels == 0 && pause_screens == 0 && seek_error_screens == 0);
    x1_movie_stream_stats(&stats);
    printf("  %d pictures, sound: %lld bytes read, %lld bytes to the driver, the file holds %lld at %d Hz\n",
           stats.pictures, (long long)stats.sound_read, (long long)stats.sound_queued, total, sample_rate);
    CHECK(stats.open == 0);
    CHECK(stats.pictures == SHORT_MOVIE_PICTURES);
    CHECK(short_most_pictures == SHORT_MOVIE_PICTURES);
    CHECK(stats.sample_rate == 48000 && sample_rate == 48000);
    CHECK(stats.sound_ended);
    CHECK(stats.sound_read == total);
    /* As on the console, the last piece of the sound (4 KiB or less) is not handed over. */
    CHECK(stats.sound_queued == total - (total % 4096 != 0 ? total % 4096 : 4096));
    CHECK(x1_movie_open_count() == 0);
    /* The driver's stream is gone. */
    x1_SsdGetVagStreamStatusStereo();
    CHECK(x1_SsdGetResultValue(&status) == 0 && status == -1);

    /* The frame that was looked at: the picture of that frame, as decoded directly. */
    printf("  the frame after picture 100 was decoded shows picture %d, difference %.3f\n", short_frame_picture,
           short_frame_difference);
    CHECK(short_frame_picture == 99 || short_frame_picture == 100);
    CHECK(short_frame_difference < 2.0);

    /* The mix of the movie's frames is not silent. */
    origin = start_mix_frames;
    levels(mix + origin * 2, mix_frames - origin, &peak, &rms);
    printf("  mixed sound of the movie: peak %d, rms %.1f of 32768\n", peak, rms);
    CHECK(peak > 1000 && rms > 100.0);

    /* Sound against picture. Sample s of the movie's sound belongs to picture s / 1601.6,
     * which was decoded when the mixer stood at origin + s. The lag is how much later the
     * sample is heard. */
    reference = body ? decode_left(body, total, &samples) : 0;
    if (reference) {
        for (source = 0; source + window < samples; source += 12000) {
            lag = find_lag(reference, source, window, origin, 16000, &quality);
            if (lag < 0)
                continue;
            printf("    sound of picture %5.1f is heard %5d output frames later (%.2f game frames), match %.3f\n",
                   (double)source / FRAMES_PER_ROUND, lag, (double)lag / FRAMES_PER_ROUND, quality);
            if (quality < 0.5)
                continue; /* the end of the sound that the close cut off */
            if (first_lag < 0)
                first_lag = lag;
            if (lag < low_lag)
                low_lag = lag;
            if (lag > high_lag)
                high_lag = lag;
            if (quality < worst_quality)
                worst_quality = quality;
            windows++;
        }
        printf("  %d windows: lag %d to %d output frames, worst match %.3f\n", windows, low_lag, high_lag,
               worst_quality);
        CHECK(windows >= 8);
        CHECK(worst_quality > 0.9);
        /* No drift and no gap: every part of the sound has the same lag. */
        CHECK(high_lag - low_lag <= 2);
        /* The lag is what the sound driver's double buffer gives: the voices start on an
         * empty buffer and the first piece is heard when the half that played at the start
         * is over, 2048 bytes of a channel or 3,584 samples, plus the few samples of the
         * voice's interpolation. */
        CHECK(low_lag >= 3584 && high_lag <= 3584 + 32);
    }
    free(reference);
    free(body);
}

static void long_movie(void) {
    X1MovieStreamStats stats;
    long long origin, frames, best_start = 0, start;
    int status = 0, peak = 0;
    double rms = 0.0, best_rms = -1.0;
    const long long three_seconds = 3 * ZA_OUTPUT_RATE;

    keep_pictures(LONG_MOVIE, 198);
    event_active = 1;
    enter(PHASE_LONG);
    x1_GameMpeg2Play(LONG_MOVIE, 0);
    event_active = 0;

    x1_movie_stream_stats(&stats);
    printf("%s: START after picture %d (pause screen %d frames later), TRIANGLE %d frames into the pause\n", LONG_MOVIE,
           LONG_MOVIE_PICTURES, long_pause_round - start_round - LONG_MOVIE_PICTURES,
           long_skip_round - long_pause_round);
    printf("  stopped %d frames after TRIANGLE with %d pictures decoded, finish mode %d, %lld sound bytes queued\n",
           finish_round - long_skip_round, stats.pictures, finish_mode, (long long)stats.sound_queued);
    /* The pause screen came up at once and held the movie. */
    CHECK(pause_screens == 2);
    CHECK(long_pause_pictures >= LONG_MOVIE_PICTURES && long_pause_pictures <= LONG_MOVIE_PICTURES + 2);
    CHECK(long_pictures_in_pause == long_pause_pictures);
    CHECK(stats.pictures == long_pause_pictures);
    CHECK(triangle_seen);
    /* The documented signals of a skip during an event: the script's skip signal with the
     * fade-in cancelled, and the finish signal with mode 2. */
    CHECK(start_signals == 2 && finish_signals == 2);
    CHECK(finish_mode == 2);
    CHECK(skip_signals == 1 && fade_cancels == 1);
    CHECK(finish_round - long_skip_round <= 3);
    CHECK(x1_GameLoopState.status == 64);
    CHECK(seek_error_screens == 0);
    CHECK(stats.open == 0 && x1_movie_open_count() == 0);
    CHECK(x1_movie_clock_follows_sound() == 0);
    x1_SsdGetVagStreamStatusStereo();
    CHECK(x1_SsdGetResultValue(&status) == 0 && status == -1);

    printf("  the frame after picture 200 was decoded shows picture %d, difference %.3f\n", long_frame_picture,
           long_frame_difference);
    CHECK(long_frame_picture == 199 || long_frame_picture == 200);
    CHECK(long_frame_difference < 2.0);

    /* Three seconds of the mix for listening: the loudest stretch of the pictures played. */
    origin = start_mix_frames;
    frames = (long long)LONG_MOVIE_PICTURES * FRAMES_PER_ROUND_NUM / FRAMES_PER_ROUND_DEN;
    if (origin + frames > mix_frames)
        frames = mix_frames - origin;
    levels(mix + origin * 2, frames, &peak, &rms);
    printf("  mixed sound of the %d pictures: peak %d, rms %.1f of 32768\n", LONG_MOVIE_PICTURES, peak, rms);
    CHECK(peak > 1000 && rms > 100.0);
    for (start = 0; start + three_seconds <= frames; start += ZA_OUTPUT_RATE / 2) {
        levels(mix + (origin + start) * 2, three_seconds, &peak, &rms);
        if (rms > best_rms) {
            best_rms = rms;
            best_start = start;
        }
    }
    levels(mix + (origin + best_start) * 2, three_seconds, &peak, &rms);
    write_wave("prologue_audio.wav", mix + (origin + best_start) * 2, (int)three_seconds);
    printf("  prologue_audio.wav: 3 seconds from %.1f s of the movie, peak %d (%.1f dBFS), rms %.1f (%.1f dBFS)\n",
           (double)best_start / ZA_OUTPUT_RATE, peak, 20.0 * log10((peak > 0 ? peak : 1) / 32768.0), rms,
           20.0 * log10((rms > 0 ? rms : 1) / 32768.0));
}

void x1_Game(void) {
    int wait;

    game_reached = 1;
    printf("the play session was reached after %d rounds\n", rounds);
    CHECK((x1_GameLoopState.flags & 0x10000000) == 0);
    /* The title's sounds end before the first movie, so that the mix holds the movie alone. */
    for (wait = 0; wait < 120; wait++)
        x1_xglSleep();
    short_movie();
    long_movie();
    enter(PHASE_DONE);
    zrt_coop_request_exit(0);
}

static int in_pack(const char *key) {
    ZfsFile *file = zfs_open(files, key);

    if (file)
        zfs_close(file);
    return file != 0;
}

/* The frame clock while a movie with sound plays, in a mode that waits (the game's run used
 * the deterministic mode, where the clock is left alone). */
static void clock_check(void) {
    static int16_t block[2048 * 2];
    static int movie; /* stands for a work record */
    uint64_t before, after;
    long long done = 0;
    int frame, late = 0;

    zrt_clock_set_mode(ZRT_CLOCK_TIMER);
    x1_movie_clock_follow_sound(&movie, 1);
    CHECK(x1_movie_clock_follows_sound());
    CHECK(zrt_clock_mode() == ZRT_CLOCK_AUDIO);
    /* The mixer is pulled faster than real time, each time to just before the end of the
     * frame: 60 frames follow it and do not wait for the timer, which would take two
     * seconds. */
    zrt_clock_wait_frame(2, &late);
    before = zp_time_ns();
    for (frame = 1; frame <= 60; frame++) {
        long long target = (long long)frame * FRAMES_PER_ROUND_NUM / FRAMES_PER_ROUND_DEN - 2;

        za_bank_render(bank, block, (int)(target - done));
        done = target;
        zrt_clock_wait_frame(2, &late);
    }
    after = zp_time_ns();
    printf("frame clock on the sound: 60 frames with the mixer pulled ahead took %.1f ms",
           (double)(after - before) / 1e6);
    CHECK(after - before < 500000000ull);
    CHECK(late == 0);
    /* Nothing pulls the mixer: the frames keep coming at the timer's pace, 33.4 ms each. */
    before = zp_time_ns();
    for (frame = 0; frame < 15; frame++)
        zrt_clock_wait_frame(2, &late);
    after = zp_time_ns();
    printf(", 15 frames without the mixer took %.1f ms\n", (double)(after - before) / 1e6);
    CHECK(after - before > 400000000ull && after - before < 800000000ull);
    /* Another record does not release the clock, the movie's own record does. */
    x1_movie_clock_follow_sound(&late, 0);
    CHECK(x1_movie_clock_follows_sound());
    x1_movie_clock_follow_sound(&movie, 0);
    CHECK(!x1_movie_clock_follows_sound());
    CHECK(zrt_clock_mode() == ZRT_CLOCK_TIMER);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);
}

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");
    if (probe)
        fclose(probe);
    return probe != 0;
}

int main(int argc, char **argv) {
    static char *game_arguments[] = {"x1", 0};
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZsvStore *store;
    ZpEvent added;
    char folder[1024];
    int slot;

    zrt_float_mode_enter();
    zlog_add_console_sink();
    if (!zv_available() || !file_exists(MAIN_PACK) || !file_exists(RENDER_PACK)) {
        printf("skipped: no decoding library, or %s or %s does not exist\n", MAIN_PACK, RENDER_PACK);
        return 77;
    }
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, skipped\n");
        return 77;
    }
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != Z_OK) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, RENDER_PACK, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
    if (!in_pack(SHORT_MOVIE) || !in_pack(LONG_MOVIE)) {
        printf("skipped: the pack has no movies\n");
        return 77;
    }
    snprintf(folder, sizeof(folder), "%s/test_x1_movie_pss_saves", argc > 1 ? argv[1] : ".");
    store = zsv_store_open(folder, "x1", "SLUS-20469", MC_SAVE_SLOT_COUNT);
    if (!store) {
        printf("cannot open a save store in %s\n", folder);
        return 1;
    }
    for (slot = 0; slot < zsv_slot_count(store); slot++)
        zsv_slot_delete(store, slot);
    x1_saves_set_store(store);

    /* A voice bank without an audio device: the test pulls the mixer by the logic frame. */
    bank = za_bank_create(ZA_SOUND_MEMORY_SIZE, X1_SOUND_HW_VOICES);
    if (!bank || x1_sound_hw_start_with_bank(bank) != 0) {
        printf("cannot start the sound hardware layer\n");
        return 1;
    }
    mix_capacity = (long long)(ROUND_LIMIT + 1) * FRAMES_PER_ROUND_NUM / FRAMES_PER_ROUND_DEN;
    mix = calloc((size_t)mix_capacity * 2, sizeof(int16_t));

    zi_init();
    memset(&added, 0, sizeof(added));
    added.type = ZP_EVENT_GAMEPAD_ADDED;
    added.a = GAMEPAD_ID;
    zi_handle_event(&added);

    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    x1_overlay_init();
    zrt_clock_set_mode(ZRT_CLOCK_STEP);

    x1_main(1, game_arguments);

    CHECK(game_reached);
    CHECK(phase == PHASE_DONE);
    clock_check();
    CHECK(x1_movie_open_count() == 0);
    printf("%d rounds, %u frames, %d failures\n", rounds, x1_frame_flips(), failures);
    x1_saves_set_store(0);
    zsv_store_close(store);
    return failures ? 1 : 0;
}
