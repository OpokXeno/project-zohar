/* The game's movie players against the user's converted game data: the picture stream
 * player is driven as the logo screen drives it, on the game's threads and frame control,
 * and the pictures that reach the game target are compared with pictures decoded directly.
 * Without the data, the decoding library or a graphics device the test is skipped: no movie
 * can be part of the repository. */
#include "shared.h"
#include "main/xgl_1.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_movie.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"
#include "zohar/zv.h"
#include "x1_test_data.h"

#undef printf

void x1_xglRenderDispOn(void);
void x1_xglRenderClearDepth(void);

#define LOGO_PATH "data\\namco.ipu"
#define LOGO_PICTURES 121
#define STREAM_PATH "data\\movie\\mpeg2\\prologue.pss"
#define DEFAULT_PACK X1_TEST_MAIN_PACK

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
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];
/* The darkest and the brightest channel value of the target read last. */
static int target_low, target_high;

/* Mean absolute difference per color channel between the game target and a picture. */
static double target_difference(const ZvPicture *picture) {
    long long sum = 0;
    int x, y, c;

    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
    CHECK(picture->width == ZR_GAME_WIDTH && picture->height == ZR_GAME_HEIGHT);
    target_low = 255;
    target_high = 0;
    for (y = 0; y < ZR_GAME_HEIGHT; y++) {
        for (x = 0; x < ZR_GAME_WIDTH; x++) {
            const unsigned char *a = &pixels[(y * ZR_GAME_WIDTH + x) * 4];
            const unsigned char *b = &picture->rgba[(y * picture->width + x) * 4];
            for (c = 0; c < 3; c++) {
                sum += abs(a[c] - b[c]);
                if (a[c] < target_low)
                    target_low = a[c];
                if (a[c] > target_high)
                    target_high = a[c];
            }
        }
    }
    return (double)sum / (ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3);
}

static ZvMovie *reference_open(const char *key) {
    ZvOpenParams params = {ZV_KIND_AUTO, 0};
    ZfsFile *file = zfs_open(files, key);

    return file ? zv_open(file, &params) : 0;
}

/* The sprite the logo screen sends after every picture (TestEnv_1 of src/ov02/logo.c). */
static void logo_sprite(const XglMovieWork *movie) {
    X1MovieSprite sprite;

    memset(&sprite, 0, sizeof(sprite));
    sprite.x0 = 0x6FF8 - X1_MOVIE_ORIGIN_X;
    sprite.y0 = 0x71F7 - X1_MOVIE_ORIGIN_Y;
    sprite.x1 = 0x8FF8 - X1_MOVIE_ORIGIN_X;
    sprite.y1 = 0x8DF7 - X1_MOVIE_ORIGIN_Y;
    sprite.texel_u = 0x2000;
    sprite.texel_v = 0x1C00;
    sprite.z = 0xFFFFFF;
    sprite.rgba = 0x80808080u;
    sprite.blend = ZR_BLEND_NONE;
    x1_movie_draw(movie, &sprite);
}

/* ipuplay of src/ov02/logo.c without the pad and the random numbers. Returns the frames shown. */
static int ipuplay(const char *path, double *worst) {
    XglMovieWork movie;
    ZvMovie *reference = reference_open(path);
    ZvPicture picture;
    int frames = 0;
    int status;

    CHECK(reference != 0);
    x1_xglMovieInfoInit(&movie);
    movie.source = 0;
    movie.sourceSize = 0x80000;
    movie.transMode = MOVIE_TRANS_BUFFER_0;
    CHECK(x1_xglMovieOpen(&movie, path) == 0);
    movie.imageAddress[0] = 0;
    movie.imageAddress[1] = 0;
    CHECK(movie.width == 512 && movie.height == 448 && movie.frameCount == LOGO_PICTURES);
    CHECK(movie.stripQwords == 0x800 && movie.currentFrame == 0);
    CHECK(x1_movie_open_count() == 1);
    CHECK(x1_movie_image(&movie) != 0);

    for (;;) {
        status = x1_xglMoviePlay(&movie);
        if (status != 0)
            break;
        logo_sprite(&movie);
        x1_xglSleep();
        frames++;
        CHECK(movie.currentFrame == frames);
        /* The frame just shown holds picture frames - 1. */
        CHECK(reference && zv_next_picture(reference, &picture) == 1);
        if (reference && (frames == 1 || frames == 2 || frames % 30 == 0)) {
            double difference = target_difference(&picture);
            printf("  frame %3d: picture %lld, difference %.3f\n", frames, (long long)picture.index, difference);
            CHECK(picture.index == frames - 1);
            CHECK(difference < 2.0);
            /* The logo is on screen in the middle of the movie: the target is not one flat color. */
            if (frames == 60)
                CHECK(target_high - target_low > 64);
            if (difference > *worst)
                *worst = difference;
        }
    }
    /* The call that decodes the last picture reports the end, and the logo screen leaves
     * without showing that picture. */
    CHECK(status == 1);
    CHECK(movie.currentFrame == movie.frameCount);
    CHECK(x1_xglMoviePlay(&movie) == 1);
    CHECK(movie.currentFrame == movie.frameCount);

    CHECK(x1_xglMovieClose(&movie) == 0);
    CHECK(x1_movie_image(&movie) == 0);
    CHECK(x1_movie_open_count() == 0);
    x1_xglSleep();
    if (reference)
        zv_close(reference);
    return frames;
}

/* A movie that loops starts over after the call that reports the end. */
static void loop_check(void) {
    static XglMovieWork movie;
    ZvMovie *reference = reference_open(LOGO_PATH);
    ZvPicture picture;
    int calls = 0;
    double difference;

    x1_xglMovieInfoInit(&movie);
    movie.transMode = MOVIE_TRANS_BUFFER_0;
    movie.loop = 1;
    CHECK(x1_xglMovieOpen(&movie, LOGO_PATH) == 0);
    while (x1_xglMoviePlay(&movie) == 0 && calls < 1000)
        calls++;
    CHECK(calls == LOGO_PICTURES - 1);
    CHECK(movie.currentFrame == 0);
    CHECK(x1_xglMoviePlay(&movie) == 0);
    CHECK(movie.currentFrame == 1);
    logo_sprite(&movie);
    x1_xglSleep();
    CHECK(reference && zv_next_picture(reference, &picture) == 1);
    difference = reference ? target_difference(&picture) : 99.0;
    printf("  loop: first picture again, difference %.3f\n", difference);
    CHECK(difference < 2.0);
    x1_xglMovieClose(&movie);
    CHECK(x1_movie_open_count() == 0);
    if (reference)
        zv_close(reference);
}

/* Pictures copied to memory, with the transparency thresholds. */
static void memory_check(void) {
    static XglMovieWork movie;
    unsigned char *buffers[2];
    const int low = 0x60, high = 0xC0;
    int i, clear = 0, half = 0, solid = 0, wrong = 0;

    x1_xglMovieInfoInit(&movie);
    CHECK(movie.transMode == MOVIE_TRANS_MEMORY && movie.currentFrame == -1);
    movie.threshold0 = low;
    movie.threshold1 = high;
    CHECK(x1_xglMovieOpen(&movie, LOGO_PATH) == 0);
    buffers[0] = calloc(1, (size_t)movie.imageQwords * 16);
    buffers[1] = calloc(1, (size_t)movie.imageQwords * 16);
    movie.imageAddress[0] = buffers[0];
    movie.imageAddress[1] = buffers[1];
    for (i = 0; i < 40; i++)
        CHECK(x1_xglMoviePlay(&movie) == 0);
    CHECK(movie.bufferIndex == 0);
    for (i = 0; i < 512 * 448; i++) {
        const unsigned char *p = &buffers[1][i * 4];
        if (p[3] == 0) {
            clear++;
            wrong += p[0] || p[1] || p[2];
        } else if (p[3] == 0x40) {
            half++;
            wrong += p[0] >= high || p[1] >= high || p[2] >= high || (p[0] < low && p[1] < low && p[2] < low);
        } else {
            solid++;
            wrong += p[3] != 0x80 || (p[0] < high && p[1] < high && p[2] < high);
        }
    }
    printf("  memory copy of picture 39: %d transparent, %d half, %d opaque pixels\n", clear, half, solid);
    CHECK(wrong == 0);
    CHECK(clear + half + solid == 512 * 448 && solid > 0 && clear + half > 0);
    x1_xglMovieClose(&movie);
    free(buffers[0]);
    free(buffers[1]);
}

/* The program stream player draws its picture itself. */
static void stream_check(void) {
    static XglMovieInfo movie;
    static unsigned char arena[0x2D67C0];
    ZvMovie *reference = reference_open(STREAM_PATH);
    ZvPicture picture;
    double difference = 0.0;
    int i;

    if (!reference) {
        printf("  %s is not in the pack, the program stream player was not run\n", STREAM_PATH);
        return;
    }
    CHECK((unsigned char *)x1_xglMpeg2InfoInit2(&movie, arena, 0x40000) - arena == 0x2D67C0);
    CHECK(x1_xglMpeg2Open(&movie, "data\\movie\\mpeg2\\absent.pss") == -1);
    CHECK(x1_xglMpeg2Play(&movie) == -1);
    CHECK(x1_xglMpeg2Open(&movie, STREAM_PATH) == 0);
    CHECK(movie.mpeg.width == 512 && movie.mpeg.height == 448);
    for (i = 0; i < 40; i++) {
        CHECK(x1_xglMpeg2Play(&movie) == 0);
        CHECK(movie.mpeg.frameCount == i);
        x1_xglSleep();
        CHECK(zv_next_picture(reference, &picture) == 1);
    }
    difference = target_difference(&picture);
    printf("  program stream: picture %d, difference %.3f\n", movie.mpeg.frameCount, difference);
    CHECK(difference < 2.0);
    CHECK(x1_xglMpeg2Close(&movie) == 0);
    CHECK(x1_movie_open_count() == 0);
    zv_close(reference);
}

/* ---- Stand-ins for the parts of the game this test does not link ---- */
signed char x1_FLAG_FRAME_60;
void x1_sefDrawEffect3D(void) {}
void x1_nmlModelFlush(void) {}
void x1_nmlModelFlushClear(void) {}
void x1_nmlModelConstruct(void) {}
/* The model library's flush is not linked: a function queued for its direct list draws at
 * once, where the flush of the frame would have drawn it. */
void x1_nmlModelDirectDraw(int mode, void (*draw)(void *user), void *user) {
    (void)mode;
    if (draw != 0)
        draw(user);
}
int x1_nmlModelIsBackBufferRequest(void) {
    return 0;
}
int x1_nmlModelSendPacketChangeSignal(void) {
    return 0;
}
void x1_xglFontFlush(void) {}
void x1_xglSendSePacket(void) {}
void x1_xglPadFrameRead(void) {}
void x1_xglPadRead(void) {}
void x1_xglStudioInit(void) {}
void x1_xglStudioPictureWidth(int before, int now) {
    (void)before;
    (void)now;
}
void x1_xglStudioMainCameraInit(void) {}

void x1_xglCdControlThread(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}
void x1_xglStudioEntry(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}

/* The control thread. Each x1_xglSleep is one turn of the render thread, so one frame. */
void x1_ControlEntry(void *argument) {
    static XglMovieWork absent;
    double worst = 0.0;
    int frames;
    unsigned int flips;
    (void)argument;
    x1_xglSleep(); /* the render thread initialises on its first turn */
    x1_xglRenderDispOn();

    /* A file that does not exist is refused like a wrong signature. */
    x1_xglMovieInfoInit(&absent);
    CHECK(x1_xglMovieOpen(&absent, "data\\absent.ipu") == 1);
    CHECK(x1_movie_open_count() == 0);
    CHECK(x1_xglMoviePlay(&absent) == -1);

    /* x1_Logo of src/ov02/logo.c for the first logo movie. */
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80000000u);
    x1_xglSleep();
    x1_xglRenderClearDepth();
    flips = x1_frame_flips();
    frames = ipuplay(LOGO_PATH, &worst);
    printf("%s: %d frames shown in %u turns of the render thread, worst difference %.3f\n", LOGO_PATH, frames,
           x1_frame_flips() - flips, worst);
    CHECK(frames == LOGO_PICTURES - 1);
    /* One picture per logic frame, plus the turn after the close. */
    CHECK(x1_frame_flips() - flips == (unsigned int)frames + 1);

    loop_check();
    memory_check();
    stream_check();

    zrt_coop_request_exit(0);
}

int main(void) {
    ZrContextDesc desc;
    ZGameRunArgs args;
    const char *pack = getenv("ZOHAR_TEST_PACK");

    zlog_add_console_sink();
    files = zfs_create(1);
    if (!zv_available() || zfs_mount_pack(files, pack ? pack : DEFAULT_PACK, 0, 0) != Z_OK) {
        printf("no decoding library or no game data, skipped\n");
        return 77;
    }
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, skipped\n");
        return 77;
    }
    x1_files_set_system(files);
    memset(&args, 0, sizeof(args));
    args.render = context;
    x1_frame_session_set(&args);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);

    x1_xglThreadInitial();
    x1_xglThreadRotate();

    printf("%d failures\n", failures);
    return failures ? 1 : 0;
}
