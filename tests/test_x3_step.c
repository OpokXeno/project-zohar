/* The step layer of Episode III: how the frame of each round is cut into pieces of logic frames
 * (main/xgl_thread.h) at the original rate, at whole multiples of it, at a rate that is no
 * multiple, in a loop of whole logic frames, at another field count and with measured frames,
 * the frames that finish a logic frame that a loop of whole frames takes over in the middle of,
 * what a draw run between two logic frames (x3_StepDrawRun) takes again and gives back (the
 * model library's frame settings, the random generator and the shown values of step_loop.c),
 * the cameras of the pictures between two logic frames, the forms and pose moments of the actors
 * between two logic frames, and the pacing of loops in pieces and whole frames.
 * The game's code is linked in as it is in the program; no game data is read. */
#include "main/TiMRPackage.h"
#include "main/elevator.h"
#include "main/nml_model_set.h"
#include "main/rg_dispmodel.h"
#include "main/step_loop.h"
#include "main/xenoActor.h"
#include "main/xgl_2.h"
#include "main/xgl_camera.h"
#include "main/xgl_render.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "zohar/zstep.h"

#include <math.h>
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

/* One round of a loop that advances by pieces: the program's turn decides the frame, the loop
 * takes its pieces. Returns their count and adds their lengths to time. */
static int round_pieces(ZstepPiece pieces[2], double *time) {
    int count, i;

    x3_xglStepRound();
    count = x3_xglStepPieces(pieces);
    for (i = 0; i < count; i++) {
        *time += pieces[i].dt;
    }
    return count;
}

static void next_tick(void) {
    do {
        x3_xglStepRound();
    } while (!x3_xglStepRoundTick());
}

/* The original rate: every frame is one whole logic frame with dt exactly 1, also in a loop that
 * advances by pieces. */
static void test_equal_rates(void) {
    ZstepPiece pieces[2];
    double time = 0.0;
    int i;

    zstep_set_rates(29970, 29970);
    x3_xglStepLoopWhole(0);
    for (i = 0; i < 100; i++) {
        check(round_pieces(pieces, &time) == 1, "equal rates: one piece");
        check(pieces[0].dt == 1.0f && pieces[0].tick, "equal rates: a whole logic frame with its tick");
        check(x3_xglStepRoundTick() && x3_StepDrawTick, "equal rates: every round holds a tick");
        check(x3_StepFrameDt == 1.0f, "equal rates: the frame lasts one logic frame");
    }
    check(zstep_ticks() == 100, "equal rates: one logic frame per frame");
}

/* Four times the rate: a tick every fourth frame, a quarter of a logic frame each. The frame
 * handed to the render step is the one decided in the round before. */
static void test_four_times(void) {
    ZstepPiece pieces[2];
    ZstepSpan before = {0, 0, 0};
    double time = 0.0;
    int i, ticks = 0;

    zstep_set_rates(30000, 120000);
    x3_xglStepLoopWhole(0);
    for (i = 0; i < 400; i++) {
        check(round_pieces(pieces, &time) == 1, "120: one piece a frame");
        check(fabsf(pieces[0].dt - 0.25f) < 1e-6f, "120: a quarter of a logic frame");
        check(pieces[0].tick == (i % 4 == 0), "120: a tick every fourth frame, the first on the boundary");
        check(x3_xglStepRoundTick() == pieces[0].tick, "120: the round's tick is the frame's");
        if (i > 0) {
            check(x3_xglStepHandedSpan().ticks == before.ticks && x3_xglStepHandedSpan().num == before.num,
                  "120: the render step hands over the frame of the round before");
        }
        before = zstep_frame_span();
        ticks += pieces[0].tick;
    }
    check(ticks == 100 && fabs(time - 100.0) < 1e-3, "120: 400 frames are 100 logic frames");
}

/* 144 frames a second: no multiple of the logic rate, so some frames are split at the boundary.
 * The time on every tick is a whole number of logic frames. */
static void test_no_multiple(void) {
    ZstepPiece pieces[2];
    double time = 0.0;
    int i, n, ticks = 0, split = 0;

    zstep_set_rates(30000, 144000);
    x3_xglStepLoopWhole(0);
    for (i = 0; i < 144 * 10; i++) {
        double at = time;

        n = round_pieces(pieces, &time);
        split += n == 2;
        check(x3_StepDrawTick == pieces[n - 1].tick,
              "144: the drawn frame holds a tick when its last piece starts one");
        if (pieces[n - 1].tick) {
            double boundary = n == 2 ? at + pieces[0].dt : at;

            check(fabs(boundary - floor(boundary + 0.5)) < 1e-3, "144: a tick lies on a logic frame boundary");
            ticks++;
        }
        check(fabsf(x3_StepFrameDt - (float)(time - at)) < 1e-5f, "144: the frame lasts the sum of its pieces");
    }
    check(split > 0, "144: frames split at a boundary");
    check(ticks == 300 && fabs(time - 300.0) < 1e-2, "144: ten seconds are 300 logic frames");
}

/* A loop that does not know the service ends whole logic frames at any rate; a loop of pieces
 * that follows it starts on a boundary. A loop whose frames last another number of fields than
 * the logic rate's (menus, movies) shows the pictures of the frame rate too. */
static void test_whole_loops(void) {
    ZstepPiece pieces[2];
    double time = 0.0;
    int i;

    zstep_set_rates(30000, 120000);
    x3_xglStepLoopWhole(1);
    for (i = 0; i < 12; i++) {
        check(round_pieces(pieces, &time) == 1 && fabsf(pieces[0].dt - 0.25f) < 1e-6f &&
                  pieces[0].tick == (i % 4 == 0),
              "whole loop: a quarter of a logic frame at 120, the logic frame's start every fourth");
        check(zstep_frame_span().num * 4 == zstep_frame_span().den, "whole loop: the frame clock waits a quarter");
    }
    x3_xglStepLoopWhole(0);
    round_pieces(pieces, &time);
    check(pieces[0].tick && fabsf(pieces[0].dt - 0.25f) < 1e-6f, "pieces after a whole loop start on a boundary");
    /* Three fields per logic frame: six pictures each at 120. */
    x3_gVsyncsPerFrame = 3;
    for (i = 0; i < 12; i++) {
        check(round_pieces(pieces, &time) == 1 && fabsf(pieces[0].dt - 1.0f / 6.0f) < 1e-6f &&
                  pieces[0].tick == (i % 6 == 0),
              "a loop of three fields: a sixth of a logic frame at 120, the logic frame's start every sixth");
    }
    /* One field per frame (menus, movies): two pictures each at 120. */
    x3_gVsyncsPerFrame = 1;
    for (i = 0; i < 8; i++) {
        round_pieces(pieces, &time);
        if (pieces[0].tick) {
            break;
        }
    }
    for (i = 0; i < 8; i++) {
        check(round_pieces(pieces, &time) == 1 && fabsf(pieces[0].dt - 0.5f) < 1e-6f && pieces[0].tick == (i % 2 == 1),
              "a loop of one field: half of its frame at 120, the frame's start every second picture");
    }
    x3_gVsyncsPerFrame = 2;
}

/* A rate that nothing fixes, and a late frame of a fixed rate: the frame lasts what the one before
 * it took. */
static void test_measured(void) {
    ZstepPiece pieces[2];
    double time = 0.0, at;
    int n;

    zstep_set_rates(30000, 120000);
    x3_xglStepLoopWhole(0);
    round_pieces(pieces, &time);
    x3_xglStepLate(350000);
    at = time;
    n = round_pieces(pieces, &time);
    check(fabs(time - at - 0.6) < 1e-4, "the frame after a late frame takes its share and the time lost");
    check(n == 1 || pieces[1].tick, "a late frame splits at the boundary it passes");
    at = time;
    round_pieces(pieces, &time);
    check(fabs(time - at - 0.25) < 1e-4, "the frame after it takes its share again");

    zstep_set_rates(30000, 120000);
    zstep_set_measured(1);
    x3_xglStepElapsed(100000);
    at = time;
    round_pieces(pieces, &time);
    check(fabs(time - at - 0.1) < 1e-4, "measured rate: the frame lasts what was measured");
    zstep_set_measured(0);
}

/* The rest of a logic frame that a loop of whole frames takes over in the middle of (x3_xglSleepFinish
 * / x3_xglStepFinishRest): after the frame that ran the logic frame, the frames show the parts on to
 * the whole logic frame, and at a rate whose frames do not end on the boundary the frame before the
 * one that holds it shows all of the logic frame. */
static int finish_rest_calls;

static void finish_rest_callback(void) {
    finish_rest_calls++;
}

static void finish_from_tick(void) {
    ZstepPiece pieces[2];
    double time = 0.0;

    do {
        round_pieces(pieces, &time);
    } while (!pieces[0].tick);
    x3_StepReached = pieces[0].dt;
}

static void test_finish(void) {
    zstep_set_rates(30000, 120000);
    x3_xglStepLoopWhole(0);
    finish_from_tick();
    x3_xglStepRound();
    check(x3_xglStepFinishPiece() == 0 && fabsf(x3_StepReached - 0.5f) < 1e-6f && x3_StepShown == x3_StepReached,
          "finish at 120: the second picture at a half");
    x3_xglStepRound();
    check(x3_xglStepFinishPiece() == 0 && fabsf(x3_StepReached - 0.75f) < 1e-6f, "finish at 120: the third picture");
    x3_xglStepRound();
    check(x3_xglStepFinishPiece() == 1 && x3_StepReached == 1.0f,
          "finish at 120: the last picture is the whole logic frame");

    /* Guard conditions of x3_xglStepFinishRest: no-op when already at 1.0, in a whole loop,
     * during a draw run, with a null callback, or at the original rate. */
    finish_rest_calls = 0;
    x3_xglStepFinishRest(finish_rest_callback);
    check(finish_rest_calls == 0, "finish rest: nothing to finish at reached 1.0");
    x3_StepReached = 0.25f;
    x3_xglStepLoopWhole(1);
    x3_xglStepFinishRest(finish_rest_callback);
    check(finish_rest_calls == 0, "finish rest: no-op in a whole loop");
    x3_xglStepLoopWhole(0);
    x3_StepDrawRun = 1;
    x3_xglStepFinishRest(finish_rest_callback);
    check(finish_rest_calls == 0, "finish rest: no-op inside a draw run");
    x3_StepDrawRun = 0;
    x3_xglStepFinishRest(0);
    check(finish_rest_calls == 0, "finish rest: no-op without callback");

    zstep_set_rates(30000, 144000);
    x3_xglStepLoopWhole(0);
    finish_from_tick();
    x3_xglStepRound();
    check(x3_xglStepFinishPiece() == 0, "finish at 144: a picture on the way");
    x3_xglStepRound();
    check(x3_xglStepFinishPiece() == 0, "finish at 144: another picture on the way");
    x3_xglStepRound();
    check(x3_xglStepFinishPiece() == 1 && x3_StepReached == 1.0f,
          "finish at 144: the frame before the next boundary shows the whole logic frame");
    x3_xglStepRound();
    check(x3_xglStepFinishPiece() == -1, "finish at 144: the frame that holds the boundary starts the next logic frame");
    x3_StepReached = 1.0f;
    x3_StepShown = 1.0f;
    zstep_set_rates(30000, 30000);
    x3_StepReached = 0.25f;
    x3_xglStepFinishRest(finish_rest_callback);
    check(finish_rest_calls == 0, "finish rest: no-op at original rate");
    x3_StepReached = 1.0f;
}

/* The model library's frame settings that the logic frame gave come back in a draw run, after a
 * frame that began without them. */
extern Vector4 x3_pxyGlobalColor;
void x3_pxyClearEntryTable(void);
void x3_pxySetColorScale(Vector4 *color);
void x3_pxyGlowPendingSet(void);
s32 x3_pxyGlowPendingGet(void);

static void test_draw_run_frame_settings(void) {
    Vector4 color = {0.5f, 0.25f, 0.75f, 1.0f};

    x3_pxyClearEntryTable();
    x3_pxySetColorScale(&color);
    x3_pxyGlowPendingSet();
    x3_pxyFrameSettingsKeep();
    x3_pxyClearEntryTable();
    check(x3_pxyGlobalColor.x == 1.0f && x3_pxyGlowPendingGet() == 0,
          "a frame begins without the logic frame's settings");
    x3_pxyFrameSettingsAgain();
    check(x3_pxyGlobalColor.x == 0.5f && x3_pxyGlobalColor.y == 0.25f && x3_pxyGlobalColor.z == 0.75f,
          "a draw run takes the logic frame's colour scale again");
    check(x3_pxyGlowPendingGet() != 0, "a draw run takes the logic frame's draw flags again");
    x3_pxyClearEntryTable();
}

/* The random generator gives the same numbers again from a state that was read. */
static void test_draw_run_random(void) {
    unsigned long long state = x3_xglRandStateGet();
    unsigned short first = x3_xglSRand(), second = x3_xglSRand();

    x3_xglRandStateSet(state);
    check(x3_xglSRand() == first && x3_xglSRand() == second, "the generator repeats its numbers from a kept state");
}

/* The cameras of the pictures between two logic frames: a camera that moves in two logic frames
 * in a row is shown on its way at the part reached, the logic frame's camera comes back after the
 * picture, the picture at the end of the logic frame is the logic frame's own, a turn across the
 * half circle goes the shorter way, and a camera that jumps from standing still is shown at once. */
static void set_camera(XglCamera *camera, float x, float turn) {
    camera->travel.position.x = x;
    camera->travel.position.y = 0.0f;
    camera->travel.position.z = 0.0f;
    camera->travel.rotation.y = turn;
    x3_xglCameraMove(camera);
}

static void test_cameras_between(void) {
    XglCamera *camera;
    XglCamera *logicCamera;
    Matrix4 view;
    const float still[7] = {1.0f, 2.0f, 3.0f, 0.1f, 0.2f, 0.3f, 0.7f};
    float moved[7];
    float further[7];

    x3_gRenderStateBlock.frame_width = 512;
    x3_gRenderStateBlock.frame_height = 448;
    x3_xglStudioInit();
    camera = x3_xglStudioSelectGetActiveCamera(0);
    check(camera != 0, "cameras: studio 0 has an active camera");
    if (camera == 0) {
        return;
    }
    set_camera(camera, 0.0f, 0.0f);
    x3_xglStudioStepKeep(100);
    set_camera(camera, 1.0f, 0.1f);
    x3_xglStudioStepKeep(101);
    set_camera(camera, 2.0f, 0.2f);
    x3_xglStudioStepKeep(102);
    memcpy(view, camera->travel.transform.rows, sizeof(view));
    x3_xglStudioStepShow(0.25f);
    check(fabsf(camera->travel.position.x - 1.25f) < 1e-5f && fabsf(camera->travel.rotation.y - 0.125f) < 1e-6f,
          "cameras: the picture shows the camera at the part reached");
    check(memcmp(view, camera->travel.transform.rows, sizeof(view)) != 0, "cameras: the view is made for the picture");
    logicCamera = x3_xglStudioStepLogicCamera(camera);
    check(logicCamera != camera && logicCamera->travel.position.x == 2.0f && logicCamera->travel.rotation.y == 0.2f,
          "cameras: logic camera helper returns the saved logic frame camera");
    x3_xglStudioStepRestore();
    check(camera->travel.position.x == 2.0f && camera->travel.rotation.y == 0.2f &&
              memcmp(view, camera->travel.transform.rows, sizeof(view)) == 0,
          "cameras: the logic frame's camera comes back after the picture");
    check(x3_xglStudioStepLogicCamera(camera) == camera,
          "cameras: after restore logic camera helper returns the camera itself");
    x3_xglStudioStepShow(1.0f);
    check(camera->travel.position.x == 2.0f, "cameras: the picture at the end of the logic frame is the logic frame's");
    x3_xglStudioStepRestore();
    /* A turn across the half circle goes the shorter way. */
    set_camera(camera, 2.0f, 3.1f);
    x3_xglStudioStepKeep(103);
    set_camera(camera, 2.0f, -3.1f);
    x3_xglStudioStepKeep(104);
    x3_xglStudioStepShow(0.5f);
    check(fabsf(camera->travel.rotation.y - 3.1416f) < 1e-3f, "cameras: a turn goes the shorter way round");
    x3_xglStudioStepRestore();
    /* Standing still, then a jump: a cut. */
    x3_xglStudioStepKeep(105);
    set_camera(camera, 500.0f, -3.1f);
    x3_xglStudioStepKeep(106);
    x3_xglStudioStepShow(0.5f);
    check(camera->travel.position.x == 500.0f, "cameras: a jump from standing still is shown at once");
    x3_xglStudioStepRestore();
    /* A logic frame missing between two keeps (a loop of whole frames ran): no move is shown. */
    set_camera(camera, 501.0f, -3.1f);
    x3_xglStudioStepKeep(110);
    x3_xglStudioStepShow(0.5f);
    check(camera->travel.position.x == 501.0f, "cameras: no move is shown across logic frames that were not kept");
    x3_xglStudioStepRestore();
    /* Drawn-camera keep/swap pair. */
    set_camera(camera, 10.0f, 0.5f);
    x3_xglStudioDrawnCamerasKeep();
    set_camera(camera, 20.0f, 1.0f);
    x3_xglStudioDrawnCamerasSwap();
    check(camera->travel.position.x == 10.0f && camera->travel.rotation.y == 0.5f,
          "cameras: drawn camera swap puts the kept camera in");
    x3_xglStudioDrawnCamerasSwap();
    check(camera->travel.position.x == 20.0f && camera->travel.rotation.y == 1.0f,
          "cameras: second swap gives back the live camera");
    /* Direct cut detector checks. */
    memcpy(moved, still, sizeof(moved));
    memcpy(further, still, sizeof(further));
    moved[0] += 1.0f;
    further[0] += 2.0f;
    check(!x3_xglStudioStepCuts(still, moved, further), "camera cuts: a steady move is no cut");
    further[0] = still[0] + 40.0f;
    check(x3_xglStudioStepCuts(still, moved, further), "camera cuts: a jump far larger than the move before cuts");
    further[0] = moved[0];
    further[4] = still[4] + 1.0f;
    check(x3_xglStudioStepCuts(still, moved, further), "camera cuts: a turn far larger than the turn before cuts");
}

/* Live aspect-ratio changes while a between-frame camera is shown: the shown camera, the saved
 * logic camera, and the kept drawn camera all take the new width and stay centered across
 * restore/swap and repeated width transitions. */
static void test_cameras_picture_width(void) {
    XglCamera *camera;
    XglMatrixStack stack_before;

    x3_gRenderStateBlock.frame_width = 512;
    x3_gRenderStateBlock.frame_height = 448;
    x3_xglStudioInit();
    camera = x3_xglStudioSelectGetActiveCamera(0);
    check(camera != 0, "camera picture width: studio 0 has an active camera");
    if (camera == 0) {
        return;
    }
    set_camera(camera, 0.0f, 0.0f);
    x3_xglStudioStepKeep(200);
    set_camera(camera, 1.0f, 0.1f);
    x3_xglStudioDrawnCamerasKeep();
    x3_xglStudioStepKeep(201);
    set_camera(camera, 2.0f, 0.2f);
    x3_xglStudioStepKeep(202);

    x3_xglStudioStepShow(0.5f);
    memset(&x3_xglMatrixStack, 0, sizeof(x3_xglMatrixStack));
    x3_xglMatrixStack.current[3][0] = 42.0f;
    memcpy(&stack_before, &x3_xglMatrixStack, sizeof(stack_before));

    x3_xglStudioPictureWidth(512, 682);
    check(memcmp(&stack_before, &x3_xglMatrixStack, sizeof(stack_before)) == 0,
          "camera picture width: matrix stack is preserved");
    check(camera->screen.resolution.vector.x == 682.0f && camera->screen.window.vector.z == 682.0f &&
              camera->screen.screenOffset.x == 2048.0f,
          "camera picture width: shown camera takes new width and stays centered immediately");
    check(fabsf(camera->screen.projection.x - 682.0f * (25.0f / 22.0f)) < 1e-3f &&
              fabsf(camera->screen.clipRange.vector.z / camera->screen.clipRange.vector.w -
                    camera->screen.projection.x / camera->screen.projection.y) < 1e-5f,
          "camera picture width: projection and clip range match new width on first update");

    x3_xglStudioStepRestore();
    check(camera->travel.position.x == 2.0f, "camera picture width: restore gives back logic pose");
    check(camera->screen.resolution.vector.x == 682.0f && camera->screen.window.vector.z == 682.0f &&
              camera->screen.screenOffset.x == 2048.0f,
          "camera picture width: restore keeps resolution 682, window 682, centered offset 2048");

    x3_xglStudioDrawnCamerasSwap();
    check(camera->screen.resolution.vector.x == 682.0f && camera->screen.window.vector.z == 682.0f &&
              camera->screen.screenOffset.x == 2048.0f,
          "camera picture width: drawn camera swap keeps updated width and centering");
    x3_xglStudioDrawnCamerasSwap();

    /* Repeated live aspect transitions: 682 -> 910 -> 512 stay centered. */
    x3_xglStudioPictureWidth(682, 910);
    check(camera->screen.resolution.vector.x == 910.0f && camera->screen.window.vector.z == 910.0f &&
              camera->screen.screenOffset.x == 2048.0f,
          "camera picture width: 682 -> 910 stays centered");
    x3_xglStudioPictureWidth(910, 512);
    check(camera->screen.resolution.vector.x == 512.0f && camera->screen.window.vector.z == 512.0f &&
              camera->screen.screenOffset.x == 2048.0f,
          "camera picture width: 910 -> 512 stays centered");
}

/* A matrix turned about the vertical axis, scaled and placed. */
static void turned(float m[4][4], float angle, float scale, float x, float y, float z) {
    memset(m, 0, sizeof(float) * 16);
    m[0][0] = cosf(angle) * scale;
    m[0][2] = -sinf(angle) * scale;
    m[1][1] = scale;
    m[2][0] = sinf(angle) * scale;
    m[2][2] = cosf(angle) * scale;
    m[3][0] = x;
    m[3][1] = y;
    m[3][2] = z;
    m[3][3] = 1.0f;
}

static float apart(float a[4][4], float b[4][4]) {
    float most = 0.0f;
    int i, j;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            if (fabsf(a[i][j] - b[i][j]) > most) {
                most = fabsf(a[i][j] - b[i][j]);
            }
        }
    }
    return most;
}

/* The forms of the actors between two logic frames: the end of the way is the logic frame's matrix
 * itself, the middle is the turn halfway along the shorter arc with the size and the place
 * halfway, a turn of more than a quarter snaps to the new facing, a mirrored matrix goes along a
 * line, and the draws outside a loop of pieces show the logic frame's state. */
static void test_actor_forms(void) {
    float from[4][4], to[4][4], out[4][4], want[4][4];
    Vector4 pos = {1.0f, 2.0f, 3.0f, 1.0f};
    Vector4 rot = {0.0f, 0.5f, 0.0f, 0.0f};
    XenoActor dummy;

    turned(from, 0.1f, 1.0f, 0.0f, 0.0f, 0.0f);
    turned(to, 1.6f, 2.0f, 4.0f, 2.0f, -8.0f);
    x3_XenoActorStepMatrixAt(out, from, to, 1.0f);
    check(memcmp(out, to, sizeof(out)) == 0, "actor forms: at the end of the logic frame its own matrix");
    x3_XenoActorStepMatrixAt(out, from, to, 0.0f);
    check(apart(out, from) < 1.0e-5f, "actor forms: at the start the matrix before");
    x3_XenoActorStepMatrixAt(out, from, to, 0.5f);
    turned(want, 0.85f, 1.5f, 2.0f, 1.0f, -4.0f);
    check(apart(out, want) < 1.0e-4f, "actor forms: halfway turn, size and place");
    /* The shorter arc: from just below a whole turn to just above none. */
    turned(from, 6.2f, 1.0f, 0.0f, 0.0f, 0.0f);
    turned(to, 0.1f, 1.0f, 0.0f, 0.0f, 0.0f);
    x3_XenoActorStepMatrixAt(out, from, to, 0.5f);
    turned(want, 6.2f + (0.1f + 6.2831855f - 6.2f) * 0.5f, 1.0f, 0.0f, 0.0f, 0.0f);
    check(apart(out, want) < 1.0e-4f, "actor forms: the turn goes the shorter way round");
    /* More than a quarter turn in one logic frame snaps orientation while interpolating place. */
    turned(from, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    turned(to, 2.0f, 1.0f, 4.0f, 0.0f, 0.0f);
    x3_XenoActorStepMatrixAt(out, from, to, 0.5f);
    turned(want, 2.0f, 1.0f, 2.0f, 0.0f, 0.0f);
    check(apart(out, want) < 1.0e-4f, "actor forms: a turn past a quarter snaps facing and lerps place");
    /* A mirrored matrix has no turn: each value along a line. */
    turned(from, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    from[0][0] = -1.0f;
    turned(to, 0.0f, 1.0f, 2.0f, 0.0f, 0.0f);
    x3_XenoActorStepMatrixAt(out, from, to, 0.5f);
    check(fabsf(out[0][0]) < 1.0e-6f && fabsf(out[3][0] - 1.0f) < 1.0e-6f,
          "actor forms: a mirrored matrix along a line");
    /* Step place + restore + draw-again begin are safe with no active draw. */
    memset(&dummy, 0, sizeof(dummy));
    x3_XenoActorStepPlace(&dummy, &pos, &rot);
    x3_XenoActorDrawAgainBegin();
    x3_XenoActorStepRestore();
    /* Outside a frame of a loop of pieces the draws show the logic frame's state. */
    x3_xglStepLoopWhole(1);
    check(x3_StepShown == 1.0f, "actor forms: the part shown outside pieces is the whole logic frame");
}

/* The poses of the pictures between two logic frames: the moment of a motion clock on its way, on
 * to the limit of a clock that started over and at the logic frame's own position, and a whole step
 * of Episode III's dynamics node integrator. */
void x3_tiDynamicsNodeIntegrate(TiHrcDynamics *dynamicsNode, TiSolverState *solverBody, float scale);

static void test_actor_poses(void) {
    TiHrcDynamics node;
    TiSolverState whole;
    float prev[4] = {0.9f, 1.9f, 0.0f, 0.0f};

    check(x3_XenoActorPoseMoment(1, 10.0f, 11.0f, 1.0f, 0.0f, 40.0f, 1.0f) == 11.0f,
          "actor poses: at the end of the logic frame its own position");
    check(x3_XenoActorPoseMoment(1, 10.0f, 11.0f, 1.0f, 0.0f, 40.0f, 0.25f) == 10.25f,
          "actor poses: a quarter of the way from the position before");
    check(x3_XenoActorPoseMoment(0, 10.0f, 3.0f, 1.0f, 0.0f, 40.0f, 0.25f) == 3.0f,
          "actor poses: a motion that begins shows the logic frame's position");
    check(x3_XenoActorPoseMoment(2, 29.5f, 0.0f, 1.0f, 0.0f, 30.0f, 0.25f) == 29.75f,
          "actor poses: a clock that started over goes on toward its end");
    check(x3_XenoActorPoseMoment(2, 29.5f, 0.0f, 1.0f, 0.0f, 30.0f, 0.75f) == 30.0f,
          "actor poses: a clock that started over holds at the limit it passed");
    check(x3_XenoActorPoseMoment(2, 29.5f, 0.0f, 1.0f, 0.0f, 30.0f, 1.0f) == 0.0f,
          "actor poses: a clock that started over is at its new position at the end");

    memset(&node, 0, sizeof(node));
    node.damping = 0.5f;
    memset(&whole, 0, sizeof(whole));
    memcpy(whole.previous_position, prev, sizeof(prev));
    whole.position.vector.x = 1.0f;
    whole.position.vector.y = 2.0f;
    whole.accumulator.vector.x = 0.04f;
    whole.accumulator.vector.y = 0.02f;
    x3_tiDynamicsNodeIntegrate(&node, &whole, 1.0f);
    {
        const float expectedAx = 0.04f + (1.0f - 0.9f) * 0.5f;
        const float expectedAy = 0.02f + (2.0f - 1.9f) * 0.5f;

        check(fabsf(whole.position.vector.x - (1.0f + expectedAx)) < 1e-6f &&
                  fabsf(whole.position.vector.y - (2.0f + expectedAy)) < 1e-6f,
              "actor poses: a whole step of a dynamics node advances position by damped motion + accumulator");
        check(fabsf(whole.accumulator.vector.x - expectedAx * 0.4f) < 1e-6f,
              "actor poses: a whole step damps the accumulator by 0.4");
    }
}

/* The screens that advance by pieces (main/step_loop.h): a value that the logic frame moves is
 * shown on its way in the pictures of the logic frame and given back after each, a value written
 * after the move shows at once, a state that the end of a move changes holds its value before up
 * to the last picture, logical reads see the logic frame's value while shown values are in, and at
 * the original rate nothing is noted. */
static void test_screen_values(void) {
    unsigned short value = 128, valueBefore, logicalValue;
    float fval = 10.0f, fvalBefore, logicalFloat;
    unsigned char flag = 1, flagBefore;

    zstep_set_rates(30000, 120000);
    x3_xglStepLoopWhole(0);
    next_tick();
    check(x3_StepLoopFrameBegin() == 1, "screens: the frame that holds a logic frame's start runs it");
    check(x3_StepShownNoting(), "screens: a loop of pieces notes what it moves");
    valueBefore = value;
    value = 120;
    x3_StepShownMoved(&value, X3_STEP_SHOWN_USHORT, &valueBefore);
    fvalBefore = fval;
    fval = 14.0f;
    x3_StepShownMoved(&fval, X3_STEP_SHOWN_FLOAT, &fvalBefore);
    flagBefore = flag;
    flag = 0;
    x3_StepShownMoved(&flag, X3_STEP_SHOWN_BYTE_HELD, &flagBefore);
    valueBefore = value;
    value = 112;
    x3_StepShownMoved(&value, X3_STEP_SHOWN_USHORT, &valueBefore);
    x3_StepShownPut(0.5f);
    check(value == 120 && fabsf(fval - 12.0f) < 1e-6f && flag == 1,
          "screens: halfway from the value before the logic frame's first move");
    x3_StepShownLogicalRead(&value, X3_STEP_SHOWN_USHORT, &logicalValue);
    x3_StepShownLogicalRead(&fval, X3_STEP_SHOWN_FLOAT, &logicalFloat);
    check(logicalValue == 112 && fabsf(logicalFloat - 14.0f) < 1e-6f,
          "screens: logical read returns the logic frame's own value while shown values are in");
    x3_StepShownTake();
    check(value == 112 && fabsf(fval - 14.0f) < 1e-6f && flag == 0,
          "screens: the logic frame's values after the picture");
    x3_StepShownPut(0.25f);
    check(value == 124, "screens: a quarter of the way");
    value = 50;
    x3_StepShownTake();
    check(value == 50, "screens: a value written after the put is not given back");
    x3_StepShownPut(0.75f);
    check(value == 50 && flag == 1, "screens: a value written after the move shows as written");
    x3_StepShownTake();
    x3_StepShownPut(1.0f);
    check(value == 50 && flag == 0 && !x3_StepShownIn(), "screens: the picture at 1 puts nothing in");
    check(x3_StepShownBetween(10, 20, 0.5f) == 15 && x3_StepShownBetween(10, 20, 1.0f) == 20,
          "screens: x3_StepShownBetween rounds and reaches target at 1");
    x3_StepLoopLeave();

    /* The original rate notes nothing. */
    zstep_set_rates(30000, 30000);
    x3_xglStepLoopWhole(0);
    x3_xglStepRound();
    check(x3_StepLoopFrameBegin() == 1 && !x3_StepShownNoting(), "screens: the original rate notes nothing");
    x3_StepShownPut(0.5f);
    check(!x3_StepShownIn(), "screens: the original rate puts nothing in");
    x3_StepLoopLeave();
}

/* The pacing of every kind of loop: a loop in pieces lasts two fields per logic frame at every
 * rate (with x3_gVsyncsPerFrame == 2), also at rates that are no multiple of it; a loop of whole
 * logic frames lasts two fields per logic frame; a 60 Hz loop (x3_gVsyncsPerFrame == 1) lasts one
 * field per logic frame. */
static void pace_loop(unsigned int picture_millihertz, int whole, int frames, unsigned long long *fields,
                      unsigned long long *logic, unsigned long long *pictures) {
    int i;

    zstep_set_rates(30000, picture_millihertz);
    x3_xglStepLoopWhole(whole);
    x3_xglStepRound();
    *fields = *logic = *pictures = 0;
    for (i = 0; i < frames; i++) {
        unsigned long long frame_fields;
        int tick;

        x3_xglStepRound();
        x3_xglRenderPaceOf(&frame_fields, &tick);
        *fields += frame_fields;
        *logic += (unsigned long long)tick;
        (*pictures)++;
    }
}

static void test_pacing(void) {
    static const unsigned int rates[] = {60000, 120000, 144000, 165000, 240000};
    unsigned long long fields, logic, pictures;
    char what[160];
    unsigned int i;

    for (i = 0; i < sizeof(rates) / sizeof(rates[0]); i++) {
        x3_gVsyncsPerFrame = 2;
        pace_loop(rates[i], 0, 1200, &fields, &logic, &pictures);
        snprintf(what, sizeof(what), "pacing: a loop in pieces at %u mHz lasts two fields per logic frame", rates[i]);
        check(logic > 1 && fields + pictures >= (logic - 1) * 2000000ull && fields <= (logic + 1) * 2000000ull, what);
        snprintf(what, sizeof(what), "pacing: a loop in pieces at %u mHz draws rate / 30 pictures per logic frame",
                 rates[i]);
        check(llabs((long long)(pictures * 30000ull) - (long long)(logic * rates[i])) <= (long long)rates[i], what);

        pace_loop(rates[i], 1, 1200, &fields, &logic, &pictures);
        snprintf(what, sizeof(what), "pacing: a loop of whole logic frames at %u mHz lasts two fields per logic frame",
                 rates[i]);
        check(logic > 1 && fields + pictures >= (logic - 1) * 2000000ull && fields <= (logic + 1) * 2000000ull, what);
        snprintf(what, sizeof(what),
                 "pacing: a loop of whole logic frames at %u mHz shows rate / 30 pictures per logic frame", rates[i]);
        check(llabs((long long)(pictures * 30000ull) - (long long)(logic * rates[i])) <= (long long)rates[i], what);

        x3_gVsyncsPerFrame = 1;
        pace_loop(rates[i], 1, 1200, &fields, &logic, &pictures);
        snprintf(what, sizeof(what), "pacing: the 60 Hz mode at %u mHz lasts one field per logic frame", rates[i]);
        check(logic > 1 && fields + pictures >= (logic - 1) * 1000000ull && fields <= (logic + 1) * 1000000ull, what);
        snprintf(what, sizeof(what), "pacing: the 60 Hz mode at %u mHz shows rate / 60 pictures per logic frame",
                 rates[i]);
        check(llabs((long long)(pictures * 60000ull) - (long long)(logic * rates[i])) <= (long long)rates[i], what);

        pace_loop(rates[i], 0, 1200, &fields, &logic, &pictures);
        snprintf(what, sizeof(what), "pacing: the 60 Hz mode in pieces at %u mHz lasts one field per logic frame",
                 rates[i]);
        check(logic > 1 && fields + pictures >= (logic - 1) * 1000000ull && fields <= (logic + 1) * 1000000ull, what);
        snprintf(what, sizeof(what),
                 "pacing: the 60 Hz mode in pieces at %u mHz draws rate / 60 pictures per logic frame", rates[i]);
        check(llabs((long long)(pictures * 60000ull) - (long long)(logic * rates[i])) <= (long long)rates[i], what);
    }
    x3_gVsyncsPerFrame = 2;
    zstep_set_rates(30000, 30000);
    x3_xglStepLoopWhole(0);
    x3_xglStepRound();
}

/* Regression tests for Episode III step-interpolation invariants:
 * - hidden / 1-frame-skipped actors (drawFlags & 0x6) are never paired across skip frames;
 * - attached child actors cut cleanly on joint/overrideMatrix switch, parent teleport, parent
 *   large-turn snap, and parent step-place override;
 * - x3_elevatorStepShow keeps model->position at the logic-frame value while synchronizing both
 *   the stage output row and the elevator actor's shown pose across logic ticks and draw runs. */
XenoActor *x3_XenoActorAlloc(void);
int x3_XenoActorAttachChild(XenoActor *parent, XenoActor *child);
void x3_elevatorStepAll(void);
void x3_elevatorBind(s32 slotValue, s32 elevatorIndex, RgDispModel *owner);

static void step_logic_disp(float r) {
    next_tick();
    x3_xglStepFrameBegin();
    x3_StepShown = r;
    x3_xglStepPictureBegin();
    x3_XenoActorDisp();
}

static void test_actor_skipped_and_attach_cuts(void) {
    XenoActor *parent;
    XenoActor *child;
    XenoMatrix matA, matB;
    Vector4 shown;

    zstep_set_rates(30000, 120000);
    x3_xglStepLoopWhole(0);
    x3_XenoActorPoolInitDefault();
    parent = x3_XenoActorAlloc();
    child = x3_XenoActorAlloc();
    check(parent != 0 && child != 0, "actor step: allocated test actors");
    if (parent == 0 || child == 0) {
        return;
    }

    /* Bug 1: hidden (0x4) and 1-frame-skipped (0x2) actors must not pair or interpolate from stale forms. */
    parent->position.x = 0.0f;
    step_logic_disp(0.25f);

    parent->drawFlags |= 0x4;
    parent->position.x = 2.0f;
    step_logic_disp(0.25f);
    x3_XenoActorStepShowPosition(parent, 0.25f, &shown);
    check(fabsf(shown.x - 2.0f) < 1e-5f, "actor skipped: hidden actor does not interpolate");

    parent->drawFlags &= ~0x4;
    parent->position.x = 3.0f;
    step_logic_disp(0.25f);
    x3_XenoActorStepShowPosition(parent, 0.25f, &shown);
    check(fabsf(shown.x - 3.0f) < 1e-5f, "actor skipped: unhiding cuts cleanly instead of pairing with hidden frame");

    parent->position.x = 4.0f;
    step_logic_disp(0.25f);
    x3_XenoActorStepShowPosition(parent, 0.25f, &shown);
    check(fabsf(shown.x - 3.25f) < 1e-5f, "actor skipped: consecutive visible frames interpolate normally");

    parent->drawFlags |= 0x2;
    parent->position.x = 5.0f;
    step_logic_disp(0.25f);
    x3_XenoActorStepShowPosition(parent, 0.25f, &shown);
    check(fabsf(shown.x - 5.0f) < 1e-5f, "actor skipped: 1-frame skip does not interpolate");
    check((parent->drawFlags & 0x2) == 0, "actor skipped: 1-frame skip flag cleared by draw");

    parent->position.x = 6.0f;
    step_logic_disp(0.25f);
    x3_XenoActorStepShowPosition(parent, 0.25f, &shown);
    check(fabsf(shown.x - 6.0f) < 1e-5f, "actor skipped: frame after 1-frame skip cuts cleanly");

    /* Bug 3: attached child inherits parent cuts / large turns / step-place and cuts on attach-joint switch. */
    memset(&matA, 0, sizeof(matA));
    memset(&matB, 0, sizeof(matB));
    matA.m[0][0] = matA.m[1][1] = matA.m[2][2] = matA.m[3][3] = 1.0f;
    matB.m[0][0] = matB.m[1][1] = matB.m[2][2] = matB.m[3][3] = 1.0f;
    matA.m[3][0] = 1.0f;
    matB.m[3][0] = 2.0f;
    check(x3_XenoActorAttachChild(parent, child) == 1, "actor attach: attached child to parent");
    child->overrideMatrix = &matA;

    parent->position.x = 0.0f;
    parent->rotation.y = 0.0f;
    child->position.x = 10.0f;
    step_logic_disp(0.5f);

    parent->position.x = 1.0f;
    child->position.x = 11.0f;
    step_logic_disp(0.5f);
    x3_XenoActorStepShowPosition(child, 0.5f, &shown);
    check(fabsf(shown.x - 10.5f) < 1e-5f, "actor attach: smooth parent move pairs child");

    child->overrideMatrix = &matB;
    child->position.x = 12.0f;
    step_logic_disp(0.5f);
    x3_XenoActorStepShowPosition(child, 0.5f, &shown);
    check(fabsf(shown.x - 12.0f) < 1e-5f, "actor attach: switching overrideMatrix cuts child cleanly");

    parent->position.x = 2.0f;
    child->position.x = 13.0f;
    step_logic_disp(0.5f);
    x3_XenoActorStepShowPosition(child, 0.5f, &shown);
    check(fabsf(shown.x - 12.5f) < 1e-5f, "actor attach: steady attach re-pairs child");

    parent->rotation.y = 3.14159265f;
    child->position.x = 14.0f;
    step_logic_disp(0.5f);
    x3_XenoActorStepShowPosition(child, 0.5f, &shown);
    check(fabsf(shown.x - 14.0f) < 1e-5f, "actor attach: parent large turn snap cuts child cleanly");

    child->position.x = 15.0f;
    step_logic_disp(0.5f);
    x3_XenoActorStepShowPosition(child, 0.5f, &shown);
    check(fabsf(shown.x - 14.5f) < 1e-5f, "actor attach: frame after parent turn re-pairs child");

    parent->vector70.x = 100.0f;
    child->position.x = 16.0f;
    step_logic_disp(0.5f);
    x3_XenoActorStepShowPosition(child, 0.5f, &shown);
    check(fabsf(shown.x - 16.0f) < 1e-5f, "actor attach: parent root-move cut propagates to child");

    parent->vector70.x = 100.0f;
    parent->position.x = 3.0f;
    child->position.x = 17.0f;
    step_logic_disp(0.5f);
    x3_XenoActorStepShowPosition(child, 0.5f, &shown);
    check(fabsf(shown.x - 16.5f) < 1e-5f, "actor attach: frame after parent cut re-pairs child");

    parent->position.x = 4.0f;
    child->position.x = 18.0f;
    next_tick();
    x3_xglStepFrameBegin();
    x3_StepShown = 0.5f;
    x3_xglStepPictureBegin();
    x3_XenoActorStepPlace(parent, &parent->position, &parent->rotation);
    x3_XenoActorDisp();
    x3_XenoActorStepShowPosition(child, 0.5f, &shown);
    check(fabsf(shown.x - 18.0f) < 1e-5f, "actor attach: parent step-place override cuts child cleanly");

    x3_XenoActorStepRestore();
    x3_XenoActorPoolInitDefault();
    x3_StepShown = 1.0f;
    x3_StepReached = 1.0f;
    zstep_set_rates(30000, 30000);
    x3_xglStepRound();
}

static void test_elevator_step_no_position_mutation(void) {
    XenoActor *elevActor;
    RgDispModel owner;
    Matrix4 partMatrix;
    ElevatorMoveRequest req;
    Vector4 shown;

    zstep_set_rates(30000, 120000);
    x3_xglStepLoopWhole(0);
    x3_XenoActorPoolInitDefault();
    x3_elevatorTableReset();
    elevActor = x3_XenoActorAlloc();
    check(elevActor != 0, "elevator step: allocated elevator actor");
    if (elevActor == 0) {
        return;
    }

    memset(&owner, 0, sizeof(owner));
    memset(partMatrix, 0, sizeof(partMatrix));
    partMatrix[0][0] = partMatrix[1][1] = partMatrix[2][2] = partMatrix[3][3] = 1.0f;
    owner.actor = elevActor;
    owner.block.mapPart.matrix = &partMatrix;
    x3_elevatorBind(42, 1, &owner);

    memset(&req, 0, sizeof(req));
    req.hasY = 1;
    req.y = 400;
    req.count = 4;
    x3_elevatorStartMove(0, &req);

    /* Logic frame 1: elevator steps from y = 0 to y = 1. */
    next_tick();
    x3_xglStepFrameBegin();
    x3_StepShown = 0.25f;
    x3_xglStepPictureBegin();
    x3_elevatorStepAll();
    check(fabsf(elevActor->position.y - 1.0f) < 1e-5f && fabsf(partMatrix[3][1] - 1.0f) < 1e-5f,
          "elevator step: logic frame 1 advances to y = 1");

    x3_elevatorStepShow(x3_StepShown);
    check(fabsf(elevActor->position.y - 1.0f) < 1e-5f,
          "elevator step: x3_elevatorStepShow does not mutate model->position");
    check(fabsf(partMatrix[3][1] - 0.25f) < 1e-5f,
          "elevator step: output row shows interpolated y = 0.25 on logic tick");

    x3_XenoActorDisp();
    check(fabsf(elevActor->position.y - 1.0f) < 1e-5f,
          "elevator step: model->position remains 1.0 after XenoActorDisp");
    x3_XenoActorStepShowPosition(elevActor, 0.25f, &shown);
    check(fabsf(shown.y - 0.25f) < 1e-5f,
          "elevator step: actor shown position matches output row at r = 0.25");

    x3_XenoActorStepRestore();
    x3_elevatorStepRestore();
    check(fabsf(partMatrix[3][1] - 1.0f) < 1e-5f && fabsf(elevActor->position.y - 1.0f) < 1e-5f,
          "elevator step: restore returns output row to y = 1.0");

    /* Draw-again sub-frame at r = 0.75. */
    x3_StepDrawRun = 1;
    x3_StepShown = 0.75f;
    x3_XenoActorDrawAgainBegin();
    x3_elevatorStepShow(x3_StepShown);
    check(fabsf(elevActor->position.y - 1.0f) < 1e-5f && fabsf(partMatrix[3][1] - 0.75f) < 1e-5f,
          "elevator step: draw-again shows y = 0.75 without mutating model->position");
    x3_XenoActorDisp();
    x3_XenoActorStepShowPosition(elevActor, 0.75f, &shown);
    check(fabsf(shown.y - 0.75f) < 1e-5f,
          "elevator step: draw-again actor shown position matches output row at r = 0.75");
    x3_XenoActorStepRestore();
    x3_elevatorStepRestore();
    x3_StepDrawRun = 0;

    /* Logic frame 2: elevator steps from y = 1 to y = 2. */
    next_tick();
    x3_xglStepFrameBegin();
    x3_StepShown = 0.25f;
    x3_xglStepPictureBegin();
    x3_elevatorStepAll();
    x3_elevatorStepShow(x3_StepShown);
    x3_XenoActorDisp();
    check(fabsf(elevActor->position.y - 2.0f) < 1e-5f && fabsf(partMatrix[3][1] - 1.25f) < 1e-5f,
          "elevator step: logic frame 2 advances cleanly from 1.0 to 2.0 and shows 1.25");
    x3_XenoActorStepShowPosition(elevActor, 0.25f, &shown);
    check(fabsf(shown.y - 1.25f) < 1e-5f,
          "elevator step: logic frame 2 actor shown position matches 1.25");
    x3_XenoActorStepRestore();
    x3_elevatorStepRestore();

    /* Zero-frame snap: both output row and actor snap to y = 5.0 at r = 0.25. */
    memset(&req, 0, sizeof(req));
    req.hasY = 1;
    req.y = 500;
    req.count = 0;
    x3_elevatorStartMove(0, &req);
    next_tick();
    x3_xglStepFrameBegin();
    x3_StepShown = 0.25f;
    x3_xglStepPictureBegin();
    x3_elevatorStepAll();
    x3_elevatorStepShow(x3_StepShown);
    x3_XenoActorDisp();
    x3_XenoActorStepShowPosition(elevActor, 0.25f, &shown);
    check(fabsf(elevActor->position.y - 5.0f) < 1e-5f && fabsf(partMatrix[3][1] - 5.0f) < 1e-5f &&
              fabsf(shown.y - 5.0f) < 1e-5f,
          "elevator step: zero-frame snap holds both output row and actor at target");

    x3_XenoActorStepRestore();
    x3_elevatorStepRestore();
    x3_elevatorTableReset();
    x3_XenoActorPoolInitDefault();
    x3_StepShown = 1.0f;
    x3_StepReached = 1.0f;
    zstep_set_rates(30000, 30000);
    x3_xglStepRound();
}

int main(void) {
    x3_gVsyncsPerFrame = 2;
    test_equal_rates();
    test_four_times();
    test_no_multiple();
    test_whole_loops();
    test_measured();
    test_finish();
    test_draw_run_frame_settings();
    test_draw_run_random();
    test_cameras_between();
    test_cameras_picture_width();
    test_actor_forms();
    test_actor_poses();
    test_screen_values();
    test_pacing();
    test_actor_skipped_and_attach_cuts();
    test_elevator_step_no_position_mutation();
    if (failures) {
        printf("%d failures\n", failures);
        return 1;
    }
    printf("ok\n");
    return 0;
}
