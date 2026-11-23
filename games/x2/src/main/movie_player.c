#include "common.h"
#include "shared.h"
#include "main/movie_player.h"
#include "main/sound_driver.h"
#include "main/gr_screen.h"
#include "main/xgl_cd.h"
#include "x2_picture.h"
#include "x2_sound.h"
#include "engine/zgs_sound_clock.h"
#include "zohar/zlog.h"
#include "zohar/zv.h"

/*
 * Playback of the story movies.
 *
 * The original handed a movie file to a movie library that read it from the disc, decoded its
 * pictures and played its sound, and this file uploaded each picture the library had ready and
 * copied it to the page shown. Here the pictures come from the video service (zohar/zv.h) and go
 * into an image of the render services that is drawn over the whole picture.
 *
 * The game calls moviePlayerUpdate once a frame. The library showed a new picture when its time
 * came; here the frames that passed since the start give the picture that is due, by the rate
 * the movie states and the rate of the game's frames.
 *
 * The movie's sound. A movie file carries it twice, as an ADX stream (stereo) and as an AC-3 stream (5.1). The original
 * played the ADX stream through its movie library at the volume of the game's volume curve, and with the Dolby
 * Digital option on it created an extra stream object and set no volume, which sent the AC-3 stream to the console's
 * digital output. The port has no digital output and plays the ADX stream in both cases, at full volume with the
 * option on. The bytes of the stream are read out of the file by the video service and fed to a stream player of the
 * sound system (x2_sound.h), which decodes them. The sound starts with the first picture, holds with the pause, and
 * stops with the close, and the movie ends when the pictures and the sound are both done (the sound of a few movies
 * is longer than their pictures). The movies of the event scenes (ipu files, x2_movie.h) have no sound. While the sound
 * plays, the frame clock follows the sound that the voice bank has mixed (engine/zgs_sound_clock.h): the original's
 * display and sound chip kept their ratio, a PC's do not. A step run does not use that clock and mixes by the frame.
 */

/* The game's frames in a thousand seconds (59.94 a second), the unit the pictures are timed in. */
#define MOVIE_GAME_FRAMES_PER_1000_SECONDS 59940

#define MOVIE_PATH_MAX 256

/* The audio stream of the movie files that holds ADX. */
#define MOVIE_ADX_STREAM 0xC0
/* The sound is kept this far ahead of its output (bytes of the ADX stream, about 0.6 seconds), and read in pieces. */
#define MOVIE_SOUND_AHEAD 32768
#define MOVIE_SOUND_PIECE 4096
/* Game frames the end of a movie waits for its sound at the most (4 seconds). */
#define MOVIE_SOUND_END_FRAMES 240

struct MoviePlayer {
    ZvMovie *movie;
    ZrImage *image;
    int width;
    int height;
    int rate_num; /* pictures in rate_den seconds */
    int rate_den;
    x2_s64 frames;   /* game frames played since the start of the file */
    x2_s64 pictures; /* pictures taken */
    unsigned char paused;
    unsigned char ended;
    unsigned char failed;
    ZvSfdAudio *sound;       /* the movie's ADX stream, null for a movie without sound */
    X2SndStream *stream;     /* the stream player it is fed to */
    int taken_slot;          /* the sound slot whose stream player the movie took, plus 1, or 0 */
    unsigned char sound_fed; /* the whole ADX stream is handed over */
    unsigned char sound_running;
    int end_frames; /* game frames spent after the last picture, waiting for the sound */
};

/* The game plays one movie at a time. */
static MoviePlayer moviePlayer;

/* The disc folder of the movie files ("movie\"). */
extern const char *x2_moviePathPrefix;

static int movie_log(void) {
    return zlog_channel("x2.movie");
}

/* Gives the stream player back, and the sound slot its own when the movie took the slot's. */
static void sound_close(MoviePlayer *player) {
    int slot = player->taken_slot - 1;

    zgs_sound_clock_follow(player, 0, x2_snd_bank);
    if (player->sound != 0) {
        zv_sfd_audio_close(player->sound);
    }
    if (player->stream != 0) {
        x2_snd_stream_destroy(player->stream);
    }
    if (slot >= 0) {
        x2_soundSlotReopen(slot);
    }
    player->sound = 0;
    player->stream = 0;
    player->taken_slot = 0;
}

/* Takes a stream player. The game's two sound slots hold both of them, and they are stopped while a movie plays, so
 * the movie takes slot 1's. */
static X2SndStream *sound_take_stream(MoviePlayer *player) {
    X2SndStream *stream = x2_snd_stream_create();
    int slot;

    for (slot = 1; stream == 0 && slot >= 0; slot--) {
        if (x2_soundCtrl.slots[slot].stream != 0) {
            x2_snd_stream_destroy(x2_soundCtrl.slots[slot].stream);
            x2_soundCtrl.slots[slot].stream = 0;
            player->taken_slot = slot + 1;
            stream = x2_snd_stream_create();
        }
    }
    return stream;
}

/* Opens the movie's ADX stream and its stream player. A movie without usable sound plays silent. */
static void sound_open(MoviePlayer *player, const char *path, int extra_enabled, int volume) {
    struct ZfsFile *file = x2_xglCdOpenStream(path);
    ZvSfdAudio *sound = file != 0 ? zv_sfd_audio_open((ZfsFile *)file, MOVIE_ADX_STREAM) : 0;

    player->taken_slot = 0;
    if (sound == 0) {
        zlog_write(movie_log(), ZLOG_WARN, "the movie %s has no ADX sound stream", path);
        return;
    }
    player->stream = sound_take_stream(player);
    x2_snd_stream_set_group(player->stream, ZA_GROUP_MOVIES);
    if (player->stream == 0 || x2_snd_stream_start_fed(player->stream) != 0) {
        zlog_write(movie_log(), ZLOG_WARN, "no stream player for the sound of %s", path);
        player->sound = sound;
        sound_close(player);
        return;
    }
    player->sound = sound;
    /* The pictures set the pace: the sound is held until the first one. */
    x2_snd_stream_pause(player->stream, 1);
    if (extra_enabled == 0) {
        x2_snd_stream_set_volume(player->stream, x2_seVolumeCurve(volume));
    }
}

/* Keeps the stream player supplied with the sound's bytes. */
static void sound_feed(MoviePlayer *player) {
    unsigned char piece[MOVIE_SOUND_PIECE];

    while (!player->sound_fed && x2_snd_stream_fed_pending(player->stream) < MOVIE_SOUND_AHEAD) {
        int count = zv_sfd_audio_read(player->sound, piece, sizeof(piece));

        if (count > 0 && x2_snd_stream_feed(player->stream, piece, (size_t)count) != 0) {
            count = -1;
        }
        if (count < (int)sizeof(piece)) {
            /* The end of the stream, or a read that failed: the sound ends there. */
            x2_snd_stream_feed_end(player->stream);
            player->sound_fed = 1;
        }
    }
}

/* Whether the sound has played to its end, or has none. */
static int sound_finished(MoviePlayer *player) {
    int state;

    if (player->stream == 0) {
        return 1;
    }
    state = x2_snd_stream_status(player->stream);
    return state == X2_SND_STREAM_PLAYEND || state == X2_SND_STREAM_ERROR || state == X2_SND_STREAM_STOP;
}

static void movie_close(MoviePlayer *player) {
    sound_close(player);
    if (player->movie != 0) {
        zv_close(player->movie);
    }
    if (player->image != 0) {
        x2_picture_release(player);
    }
    memset(player, 0, sizeof(*player));
}

/* Starts the movie file `name` on the record's player: builds "<moviePathPrefix><name with / as \>" and opens
 * it. Returns -1 when the file is missing or cannot be decoded, else 0. */
int x2_moviePlayerStartFile(MoviePlayerRecord *player, const char *name) {
    char path[MOVIE_PATH_MAX];
    ZvOpenParams params;
    struct ZfsFile *file;
    x2_s64 count;
    size_t prefix = strlen(x2_moviePathPrefix);
    size_t length = strlen(name);
    size_t i;

    movie_close(player->handle);
    if (prefix + length >= sizeof(path)) {
        return -1;
    }
    memcpy(path, x2_moviePathPrefix, prefix);
    for (i = 0; i <= length; i++) {
        path[prefix + i] = name[i] == '/' ? '\\' : name[i];
    }
    file = x2_xglCdOpenStream(path);
    if (file == 0) {
        return -1;
    }
    memset(&params, 0, sizeof(params));
    params.kind = ZV_KIND_AUTO;
    player->handle->movie = zv_open((ZfsFile *)file, &params);
    if (player->handle->movie == 0) {
        zlog_write(movie_log(), ZLOG_ERROR, "the movie %s cannot be decoded", path);
        return -1;
    }
    if (zv_info(player->handle->movie, &player->handle->width, &player->handle->height, &player->handle->rate_num,
                &player->handle->rate_den, &count) != Z_OK ||
        player->handle->rate_num <= 0 || player->handle->rate_den <= 0) {
        zlog_write(movie_log(), ZLOG_ERROR, "the movie %s does not state its size and rate", path);
        movie_close(player->handle);
        return -1;
    }
    player->frame_stamp = -1;
    sound_open(player->handle, path, player->extra_enabled, player->volume);
    return 0;
}

/* One step of playback: takes the pictures that are due and draws the last one taken over the picture. Returns 1
 * at the end of the movie, -1 on a playback error (GameMpeg2Play shows its prompt), 0 otherwise. */
int x2_moviePlayerUpdate(MoviePlayerRecord *player) {
    MoviePlayer *movie = player->handle;
    ZvPicture picture;
    x2_s64 due;
    int result;

    if (movie->movie == 0) {
        return -1;
    }
    if (!movie->paused && !movie->ended && !movie->failed) {
        /* The picture due after this frame: frames * rate / game rate. */
        due = movie->frames * 1000 * movie->rate_num / ((x2_s64)movie->rate_den * MOVIE_GAME_FRAMES_PER_1000_SECONDS);
        movie->frames++;
        while (movie->pictures <= due) {
            result = zv_next_picture(movie->movie, &picture);
            if (result == -1) {
                movie->ended = 1;
                break;
            }
            if (result != 1) {
                zlog_write(movie_log(), ZLOG_ERROR, "the movie stops at picture %d with error %d", (int)movie->pictures,
                           result);
                movie->failed = 1;
                break;
            }
            movie->pictures++;
            if (movie->pictures > due) {
                movie->image = x2_picture_image(movie, picture.width, picture.height);
                if (movie->image != 0) {
                    zr_image_update(movie->image, picture.rgba);
                }
                player->frame_stamp = (int)picture.index;
            }
        }
    }
    if (player->frame_stamp >= 0 && movie->image != 0) {
        x2_picture_draw(movie->image, 0, 0, MOVIE_WIDTH, MOVIE_HEIGHT, 0, 0);
    }
    if (movie->stream != 0) {
        sound_feed(movie);
        /* The sound starts with the first picture and holds while the movie does. */
        if (!movie->sound_running && player->frame_stamp >= 0) {
            movie->sound_running = 1;
            /* From here the frame clock follows the mixed sound, so that picture and sound cannot drift apart. */
            zgs_sound_clock_follow(movie, 1, x2_snd_bank);
        }
        x2_snd_stream_pause(movie->stream, movie->paused || !movie->sound_running);
    }
    if (movie->failed) {
        return -1;
    }
    if (movie->ended && !movie->paused) {
        /* The pictures are done. The movie ends when its sound has played, or soon after. */
        movie->end_frames++;
        return sound_finished(movie) || movie->end_frames > MOVIE_SOUND_END_FRAMES ? 1 : 0;
    }
    return movie->ended ? 1 : 0;
}

/* Pauses (on != 0) or resumes the player of record; game_movie toggles it with START. */
int x2_moviePlayerPause(MoviePlayerRecord *player, int on) {
    player->handle->paused = on != 0;
    if (player->handle->stream != 0) {
        x2_snd_stream_pause(player->handle->stream, on != 0 || !player->handle->sound_running);
    }
    return 0;
}

/* Stops and closes the player of record. */
int x2_moviePlayerDestroy(MoviePlayerRecord *player) {
    movie_close(player->handle);
    return 0;
}

/* The caption text of a movie is at most a few kilobytes. */
#define MOVIE_CAPTION_ROOM 0x10000

/* Bytes of the game's work memory that GameMpeg2Play asks for. The original's library took its work area, its
 * upload chain and a block for the second sound format from it; the pictures here are the video service's. What is
 * left is the room GameMpeg2Play itself uses at the start of the buffer, for the caption text of the movie. */
int x2_movieRenderBufferSize(int include_extra) {
    (void)include_extra;
    return MOVIE_CAPTION_ROOM;
}

/* Sets the record up for a player and returns the cursor of the work memory, which the player does not use. */
unsigned char *x2_movieRenderBufferAlloc(MoviePlayerRecord *record, unsigned char *cursor, int extra_enabled) {
    record->volume = SOUND_LEVEL_MAX;
    record->frame_held = 0;
    record->extra_enabled = extra_enabled;
    record->frame_stamp = -1;
    movie_close(&moviePlayer);
    record->handle = &moviePlayer;
    return cursor;
}

/* Movie subsystem start, called by InitializeSystem: the original started the console's picture decoder. */
void x2_xglMovieInit(void) {
}

/* The original started the movie library with the rate of the display. */
void x2_moviePlayerLibraryInit(void) {
}

/* Ends what the start of the render and movie systems began. */
void x2_xglRenderAndMovieShutdown(void) {
    movie_close(&moviePlayer);
}

const char *x2_moviePathPrefix = "movie\\";
