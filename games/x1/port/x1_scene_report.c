/* The end of the scene's event (end=1) and the movie notes of the run report, see
 * x1_run_report.h.
 *
 * The file depends on the base library only, so that the field loop and the movie module that
 * call it do not bring the whole report and the game loop into the tests that link a part of
 * the game. */
#include "x1_run_report.h"

#include "zohar/zgame.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <string.h>

#define MOVIE_LIMIT 32

typedef struct MovieNote {
    char name[64];
    unsigned long opens, failures;
    unsigned long first_frame, last_frame; /* of the last open and the last close */
    unsigned long frames_open;
    int open;
} MovieNote;

static const char *const endNames[] = {
    [X1_SCENE_END_NONE] = "frames",         [X1_SCENE_END_JUMP] = "jump",
    [X1_SCENE_END_BATTLE] = "battle",       [X1_SCENE_END_FIELD_BATTLE] = "battle",
    [X1_SCENE_END_MINIGAME] = "minigame",   [X1_SCENE_END_CONTROL] = "control",
    [X1_SCENE_END_GAME_OVER] = "game_over", [X1_SCENE_END_TITLE] = "title",
    [X1_SCENE_END_STALL] = "stall",
};

static int enabled;
static unsigned long frames, framesInGame;
static MovieNote movieNotes[MOVIE_LIMIT];
static int movieCount;

static int endAsked;
static unsigned long endStall = 1800, endSettle = 60;
static int endReason;
static unsigned long endFrame;
static int endA, endB;

void x1_scene_report_enable(void) {
    enabled = 1;
}

void x1_scene_report_frame(int in_game) {
    frames++;
    if (in_game)
        framesInGame++;
}

void x1_run_report_end_setup(int stall_frames, int settle_frames) {
    endAsked = 1;
    if (stall_frames > 0)
        endStall = (unsigned long)stall_frames;
    if (settle_frames >= 0)
        endSettle = (unsigned long)settle_frames;
}

int x1_run_report_end_asked(void) {
    return endAsked && enabled && endReason == X1_SCENE_END_NONE;
}

unsigned long x1_scene_report_stall_frames(void) {
    return endStall;
}

void x1_scene_report_end(int reason, int a, int b) {
    if (!endAsked || !enabled || endReason != X1_SCENE_END_NONE)
        return;
    endReason = reason;
    endFrame = frames;
    endA = a;
    endB = b;
    zlog_write(zlog_channel("x1"), ZLOG_INFO, "end=1: the event ended at frame %lu (%s)", frames, endNames[reason]);
    zrt_coop_request_exit(Z_EXIT_QUIT);
}

int x1_run_report_field_control(void) {
    if (!x1_run_report_end_asked() || framesInGame < endSettle)
        return 0;
    x1_scene_report_end(X1_SCENE_END_CONTROL, 0, 0);
    return 1;
}

void x1_run_report_movie(const char *name, int event) {
    int i;

    if (!enabled || !name)
        return;
    for (i = 0; i < movieCount && strcmp(movieNotes[i].name, name) != 0; i++) {
    }
    if (i == movieCount) {
        if (movieCount >= MOVIE_LIMIT)
            return;
        snprintf(movieNotes[i].name, sizeof(movieNotes[i].name), "%s", name);
        movieCount++;
    }
    switch (event) {
    case X1_RUN_MOVIE_OPENED:
        movieNotes[i].opens++;
        movieNotes[i].first_frame = frames;
        movieNotes[i].open = 1;
        break;
    case X1_RUN_MOVIE_FAILED:
        movieNotes[i].failures++;
        break;
    case X1_RUN_MOVIE_CLOSED:
        if (movieNotes[i].open)
            movieNotes[i].frames_open += frames - movieNotes[i].first_frame;
        movieNotes[i].last_frame = frames;
        movieNotes[i].open = 0;
        break;
    }
}

/* A name written into the JSON text: the movie keys are paths of the pack. */
static void put_name(FILE *file, const char *text) {
    fputc('"', file);
    for (; *text; text++) {
        if (*text == '"' || *text == '\\')
            fputc('\\', file);
        if ((unsigned char)*text >= 0x20)
            fputc(*text, file);
    }
    fputc('"', file);
}

void x1_scene_report_write_end(FILE *file, unsigned long frames_now) {
    fprintf(file, "  \"end\": {\"asked\": %d, \"reason\": \"%s\", \"frame\": %lu", endAsked, endNames[endReason],
            endReason != X1_SCENE_END_NONE ? endFrame : frames_now);
    switch (endReason) {
    case X1_SCENE_END_JUMP:
        fprintf(file, ", \"target\": %d, \"target_name\": \"%s%04d\", \"entrance\": %d", endA,
                (endA & 0x10000000) ? "ev" : "cf", (endA & 0x0FFFFFFF) % 10000, endB);
        break;
    case X1_SCENE_END_BATTLE:
    case X1_SCENE_END_FIELD_BATTLE:
        fprintf(file, ", \"battle_map\": %d, \"battle_set\": %d, \"battle_from\": \"%s\"", endA, endB,
                endReason == X1_SCENE_END_FIELD_BATTLE ? "field" : "script");
        break;
    case X1_SCENE_END_MINIGAME:
        fprintf(file, ", \"minigame\": %d", endA);
        break;
    }
    fprintf(file, ", \"stall_frames\": %lu, \"settle_frames\": %lu},\n", endStall, endSettle);
}

void x1_scene_report_write_movies(FILE *file, unsigned long frames_now) {
    int i;

    fprintf(file, "\"movies\": [");
    for (i = 0; i < movieCount; i++) {
        const MovieNote *movie = &movieNotes[i];

        fprintf(file, "%s{\"name\": ", i ? ", " : "");
        put_name(file, movie->name);
        fprintf(file,
                ", \"opens\": %lu, \"failures\": %lu, \"first_frame\": %lu, \"last_frame\": %lu, \"frames_open\": %lu, "
                "\"open_at_end\": %d}",
                movie->opens, movie->failures, movie->first_frame, movie->last_frame,
                movie->frames_open + (movie->open ? frames_now - movie->first_frame : 0), movie->open);
    }
    fprintf(file, "]");
}
