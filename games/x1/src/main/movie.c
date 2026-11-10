#include "common.h"
#include "shared.h"
#include "main/jni.h"
#include "main/game_movie.h"
#include "main/game_snap_shot.h"
#include "main/string_utf_get_hash.h"
#include "main/toolkit.h"

/*
 * The natives of xeno/Movie, the scene movie of the field (src/main/game_movie.c). Every
 * native receives the calling script thread, the argument slots and the result slot
 * (include/main/jni.h). arguments[0] is the Movie object and the declared parameters follow.
 */

/* Positions of the movie number's digits in "data\\movie\\full\\mv0000.ipu". */
#define MOVIE_PATH_DIGIT_ONES 21
#define MOVIE_PATH_DIGIT_TENS 20
#define MOVIE_PATH_DIGIT_HUNDREDS 19
#define MOVIE_PATH_DIGIT_THOUSANDS 18

/* Defined in src/main/game_movie.c. */
extern void x1_GameMovieInit(int size);

/* Calls GameMovieInit with the first argument converted from KiB to bytes. */
void x1_Java_xeno_Movie_init__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_GameMovieInit(arguments[1].i << 10);
}

/* Plays the movie whose number is the first argument. */
void x1_Java_xeno_Movie_start__I(JThread *thread, VMSlot *arguments, VMSlot *result) {
    /* Four decimal digits in the movie asset path are replaced at playback. */
    static char name[] = "data\\movie\\full\\mv0000.ipu";
    int movie_id = arguments[1].i;

    name[MOVIE_PATH_DIGIT_ONES] = movie_id % 10 + '0';
    movie_id /= 10;
    name[MOVIE_PATH_DIGIT_TENS] = movie_id % 10 + '0';
    movie_id /= 10;
    name[MOVIE_PATH_DIGIT_HUNDREDS] = movie_id % 10 + '0';
    movie_id /= 10;
    name[MOVIE_PATH_DIGIT_THOUSANDS] = movie_id % 10 + '0';

    x1_GameMoviePlay(name);
}

void x1_Java_xeno_Movie_stop__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    x1_GameMovieStop();
}

/*
 * Writes GameMovieFrame into the Movie object's frame field, then reads the low bytes of
 * the transparent and alpha fields back into the GameMovie globals. Does nothing for a null
 * object, which the original followed.
 */
void x1_Java_xeno_Movie_update__(JThread *thread, VMSlot *arguments, VMSlot *result) {
    SceneObject object = x1_XTK_argObject(&arguments[0]);

    if (object == 0) {
        return;
    }
    x1_XTK_field(object, x1_classJava_xeno_Movie, "frame")->i = x1_GameMovieFrame;
    x1_GameMovieTransparent = x1_XTK_field(object, x1_classJava_xeno_Movie, "transparent")->b;
    x1_GameMovieAlpha = x1_XTK_field(object, x1_classJava_xeno_Movie, "alpha")->b;
}
