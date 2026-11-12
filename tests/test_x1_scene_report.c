/* The end of a scene's event for automated runs (game argument end=1, x1_run_report.h): the
 * field's control ends a run only after the settle frames, the first end counts and the
 * report's end and movies members say what happened. No game data is needed. */
#include "x1_run_report.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef printf

static int failures;

static void check(int condition, const char *what) {
    if (!condition) {
        printf("FAIL: %s\n", what);
        failures++;
    }
}

/* The report's end member, as text. */
static void end_text(char *text, size_t size, unsigned long frames) {
    FILE *file = tmpfile();
    ZreportWriter *writer;
    size_t length;

    if (!file) {
        text[0] = 0;
        return;
    }
    writer = zreport_writer_create(file);
    x1_scene_report_write_end(writer, frames);
    x1_scene_report_write_movies(writer, frames);
    zreport_writer_finish(writer);
    rewind(file);
    length = fread(text, 1, size - 1, file);
    text[length] = 0;
    fclose(file);
}

int main(void) {
    char text[1024];
    int i;

    x1_run_report_end_setup(500, 10);
    check(!x1_run_report_end_asked(), "nothing is asked without the report");
    x1_scene_report_enable();
    check(x1_run_report_end_asked(), "end=1 with the report asks for the end");
    check(x1_scene_report_stall_frames() == 500, "stall=500 is read");

    /* The field's control does not count before the settle frames of the session. */
    for (i = 0; i < 9; i++)
        x1_scene_report_frame(i > 0);
    check(x1_run_report_field_control() == 0, "no end before the settle frames");
    x1_scene_report_frame(1);
    x1_scene_report_frame(1);
    x1_run_report_movie("data\\movie\\a.pss", X1_RUN_MOVIE_OPENED);
    x1_scene_report_frame(1);
    x1_scene_report_frame(1);
    x1_run_report_movie("data\\movie\\a.pss", X1_RUN_MOVIE_CLOSED);
    x1_run_report_movie("data\\movie\\b.pss", X1_RUN_MOVIE_FAILED);
    check(x1_run_report_field_control() == 1, "the field's control ends the run after the settle frames");
    check(!x1_run_report_end_asked(), "an ended run asks for nothing more");

    /* A later end does not replace the first. */
    x1_scene_report_end(X1_SCENE_END_JUMP, 0x10000000 + 1010, 1);
    end_text(text, sizeof(text), 13);
    printf("%s\n", text);
    check(strstr(text, "\"reason\": \"control\", \"frame\": 13") != 0, "the end is the field's control at frame 13");
    check(strstr(text, "\"target\"") == 0, "the later jump is not written");
    check(strstr(text, "\"stall_frames\": 500, \"settle_frames\": 10") != 0, "the keys are written");
    check(strstr(text, "{\"name\": \"data\\\\movie\\\\a.pss\", \"opens\": 1, \"failures\": 0, \"first_frame\": 11, "
                       "\"last_frame\": 13, \"frames_open\": 2, \"open_at_end\": 0}") != 0,
          "the movie that played is noted with its frames");
    check(strstr(text, "\"name\": \"data\\\\movie\\\\b.pss\", \"opens\": 0, \"failures\": 1") != 0,
          "the movie that could not be opened is noted");
    printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
