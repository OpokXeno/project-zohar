/* The step layer of Episode II: how the frame of each round is cut into pieces of logic frames
 * (main/xgl_thread.h) at the original rate, at whole multiples of it, at a rate that is no
 * multiple, in a loop of whole logic frames, at another field count and with measured frames,
 * the frames that finish a logic frame that a loop of whole frames takes over in the middle of,
 * and what a draw run between two logic frames (x2_StepDrawRun) takes again and gives back: the
 * model library's frame settings, the random generator and the values of the screen records, and
 * the cameras of the pictures between two logic frames, the forms of the actors between two
 * logic frames, the moment of a motion and the step of a dynamics node that the pose of a
 * picture between two logic frames is produced with, the forms of the map models between two
 * logic frames, the values of the effects between two logic frames, the tracks of the event
 * scenes between two ticks, the passes of the battle's effect objects in the pictures of a
 * logic frame and the values those objects show between two logic frames, the battle interface's objects and the message slots between two logic frames, and the screen
 * filters between two logic frames.
 * The game's code is linked in as it is in the program; no game data is read. */
#include "main/nml_model_set.h"
#include "main/xgl_2.h"
#include "main/game_defocus.h"
#include "main/record_render.h"
#include "main/xgl_camera.h"
#include "main/gr_screen.h"
#include "main/xgl_render.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "main/xenoActor.h"
#include "main/ti_dynamics_node.h"
#include "main/game_map_object.h"
#include "main/sef.h"
#include "main/cfe_track.h"
#include "main/m_se_obj.h"
#include "main/msg_slot_core.h"
#include "main/msg_window_run.h"
#include "main/step_loop.h"
#include "main/xgl_tick.h"
#include "main/font_obj.h"
#include "main/xgl_cd_arena.h"
#include "ov01/obj_slot.h"
#include "ov01/obj.h"
#include "ov01/menu_wep_sp_panel.h"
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

    x2_xglStepRound();
    count = x2_xglStepPieces(pieces);
    for (i = 0; i < count; i++)
        *time += pieces[i].dt;
    return count;
}

/* The original rate: every frame is one whole logic frame with dt exactly 1, also in a loop that
 * advances by pieces. */
static void test_equal_rates(void) {
    ZstepPiece pieces[2];
    double time = 0;
    int i;

    zstep_set_rates(29970, 29970);
    x2_xglStepLoopWhole(0);
    for (i = 0; i < 100; i++) {
        check(round_pieces(pieces, &time) == 1, "equal rates: one piece");
        check(pieces[0].dt == 1.0f && pieces[0].tick, "equal rates: a whole logic frame with its tick");
        check(x2_xglStepRoundTick() && x2_StepDrawTick, "equal rates: every round holds a tick");
        check(x2_StepFrameDt == 1.0f, "equal rates: the frame lasts one logic frame");
    }
    check(zstep_ticks() == 100, "equal rates: one logic frame per frame");
}

/* Four times the rate: a tick every fourth frame, a quarter of a logic frame each. The frame
 * handed to the render step is the one decided in the round before. */
static void test_four_times(void) {
    ZstepPiece pieces[2];
    ZstepSpan before = {0, 0, 0};
    double time = 0;
    int i, ticks = 0;

    zstep_set_rates(30000, 120000);
    x2_xglStepLoopWhole(0);
    for (i = 0; i < 400; i++) {
        check(round_pieces(pieces, &time) == 1, "120: one piece a frame");
        check(fabsf(pieces[0].dt - 0.25f) < 1e-6f, "120: a quarter of a logic frame");
        check(pieces[0].tick == (i % 4 == 0), "120: a tick every fourth frame, the first on the boundary");
        check(x2_xglStepRoundTick() == pieces[0].tick, "120: the round's tick is the frame's");
        if (i > 0)
            check(x2_xglStepHandedSpan().ticks == before.ticks && x2_xglStepHandedSpan().num == before.num,
                  "120: the render step hands over the frame of the round before");
        before = zstep_frame_span();
        ticks += pieces[0].tick;
    }
    check(ticks == 100 && fabs(time - 100.0) < 1e-3, "120: 400 frames are 100 logic frames");
}

/* 144 frames a second: no multiple of the logic rate, so some frames are split at the boundary.
 * The time on every tick is a whole number of logic frames. */
static void test_no_multiple(void) {
    ZstepPiece pieces[2];
    double time = 0;
    int i, n, ticks = 0, split = 0;

    zstep_set_rates(30000, 144000);
    x2_xglStepLoopWhole(0);
    for (i = 0; i < 144 * 10; i++) {
        double at = time;

        n = round_pieces(pieces, &time);
        split += n == 2;
        check(x2_StepDrawTick == pieces[n - 1].tick, "144: the drawn frame holds a tick when its last piece starts one");
        if (pieces[n - 1].tick) {
            double boundary = n == 2 ? at + pieces[0].dt : at;

            check(fabs(boundary - floor(boundary + 0.5)) < 1e-3, "144: a tick lies on a logic frame boundary");
            ticks++;
        }
        check(fabsf(x2_StepFrameDt - (float)(time - at)) < 1e-5f, "144: the frame lasts the sum of its pieces");
    }
    check(split > 0, "144: frames split at a boundary");
    check(ticks == 300 && fabs(time - 300.0) < 1e-2, "144: ten seconds are 300 logic frames");
}

/* A loop that does not know the service ends whole logic frames at any rate; a loop of pieces
 * that follows it starts on a boundary. A loop whose frames last another number of fields than
 * the logic rate's (a phase of the title, a movie) shows the pictures of the frame rate too. */
static void test_whole_loops(void) {
    ZstepPiece pieces[2];
    double time = 0;
    int i;

    zstep_set_rates(30000, 120000);
    x2_xglStepLoopWhole(1);
    /* The frames of a loop of whole logic frames keep the picture rate: the frame that holds a logic
     * frame's start draws it, and the three after it show its picture again (x2_xglSleep). */
    for (i = 0; i < 12; i++) {
        check(round_pieces(pieces, &time) == 1 && fabsf(pieces[0].dt - 0.25f) < 1e-6f &&
                  pieces[0].tick == (i % 4 == 0),
              "whole loop: a quarter of a logic frame at 120, the logic frame's start every fourth");
        check(zstep_frame_span().num * 4 == zstep_frame_span().den, "whole loop: the frame clock waits a quarter");
    }
    x2_xglStepLoopWhole(0);
    round_pieces(pieces, &time);
    check(pieces[0].tick && fabsf(pieces[0].dt - 0.25f) < 1e-6f, "pieces after a whole loop start on a boundary");
    /* A phase of the title: logic frames of three fields, six pictures each at 120. */
    x2_xglRenderVSyncInterval = 3;
    for (i = 0; i < 12; i++) {
        check(round_pieces(pieces, &time) == 1 && fabsf(pieces[0].dt - 1.0f / 6.0f) < 1e-6f &&
                  pieces[0].tick == (i % 6 == 0),
              "a loop of three fields: a sixth of a logic frame at 120, the logic frame's start every sixth");
    }
    /* A movie: frames of one field, two pictures each at 120. */
    x2_xglRenderVSyncInterval = 1;
    for (i = 0; i < 8; i++) {
        round_pieces(pieces, &time);
        if (pieces[0].tick)
            break;
    }
    for (i = 0; i < 8; i++) {
        check(round_pieces(pieces, &time) == 1 && fabsf(pieces[0].dt - 0.5f) < 1e-6f && pieces[0].tick == (i % 2 == 1),
              "a loop of one field: half of its frame at 120, the frame's start every second picture");
    }
    x2_xglRenderVSyncInterval = 2;
}

/* A rate that nothing fixes, and a late frame of a fixed rate: the frame lasts what the one before
 * it took. */
static void test_measured(void) {
    ZstepPiece pieces[2];
    double time = 0, at;
    int n;

    zstep_set_rates(30000, 120000);
    x2_xglStepLoopWhole(0);
    round_pieces(pieces, &time);
    x2_xglStepLate(350000);
    at = time;
    n = round_pieces(pieces, &time);
    check(fabs(time - at - 0.6) < 1e-4, "the frame after a late frame takes its share and the time lost");
    check(n == 1 || pieces[1].tick, "a late frame splits at the boundary it passes");
    at = time;
    round_pieces(pieces, &time);
    check(fabs(time - at - 0.25) < 1e-4, "the frame after it takes its share again");

    zstep_set_rates(30000, 120000);
    zstep_set_measured(1);
    x2_xglStepElapsed(100000);
    at = time;
    round_pieces(pieces, &time);
    check(fabs(time - at - 0.1) < 1e-4, "measured rate: the frame lasts what was measured");
    zstep_set_measured(0);
}

/* The rest of a logic frame that a loop of whole frames takes over in the middle of (x2_xglSleepFinish):
 * after the frame that ran the logic frame, the frames show the parts on to the whole logic frame, and
 * at a rate whose frames do not end on the boundary the frame before the one that holds it shows all
 * of the logic frame. */
static void finish_from_tick(void) {
    ZstepPiece pieces[2];
    double time = 0;

    do {
        round_pieces(pieces, &time);
    } while (!pieces[0].tick);
    x2_StepReached = pieces[0].dt;
}

static void test_finish(void) {
    zstep_set_rates(30000, 120000);
    x2_xglStepLoopWhole(0);
    finish_from_tick();
    x2_xglStepRound();
    check(x2_xglStepFinishPiece() == 0 && fabsf(x2_StepReached - 0.5f) < 1e-6f && x2_StepShown == x2_StepReached,
          "finish at 120: the second picture at a half");
    x2_xglStepRound();
    check(x2_xglStepFinishPiece() == 0 && fabsf(x2_StepReached - 0.75f) < 1e-6f, "finish at 120: the third picture");
    x2_xglStepRound();
    check(x2_xglStepFinishPiece() == 1 && x2_StepReached == 1.0f, "finish at 120: the last picture is the whole logic frame");

    zstep_set_rates(30000, 144000);
    x2_xglStepLoopWhole(0);
    finish_from_tick();
    x2_xglStepRound();
    check(x2_xglStepFinishPiece() == 0, "finish at 144: a picture on the way");
    x2_xglStepRound();
    check(x2_xglStepFinishPiece() == 0, "finish at 144: another picture on the way");
    x2_xglStepRound();
    check(x2_xglStepFinishPiece() == 1 && x2_StepReached == 1.0f,
          "finish at 144: the frame before the next boundary shows the whole logic frame");
    x2_xglStepRound();
    check(x2_xglStepFinishPiece() == -1, "finish at 144: the frame that holds the boundary starts the next logic frame");
    x2_StepReached = 1.0f;
    x2_StepShown = 1.0f;
    zstep_set_rates(30000, 30000);
}

/* The model library's frame settings that the logic frame gave come back in a draw run, after a
 * frame that began without them. */
extern Vector4 x2_pxyGlobalColor;
extern int pxyFreezeAnimation;
void x2_pxyClearEntryTable(void);

static void test_draw_run_frame_settings(void) {
    Vector4 color = {0.5f, 0.25f, 0.75f, 1.0f};

    x2_pxyClearEntryTable();
    x2_pxySetColorScale(&color);
    x2_pxySetFreezeAnimation();
    x2_pxyFrameSettingsKeep();
    x2_pxyClearEntryTable();
    check(x2_pxyGlobalColor.x == 1.0f && pxyFreezeAnimation == 0, "a frame begins without the logic frame's settings");
    x2_pxyFrameSettingsAgain();
    check(x2_pxyGlobalColor.x == 0.5f && x2_pxyGlobalColor.y == 0.25f && x2_pxyGlobalColor.z == 0.75f,
          "a draw run takes the logic frame's colour scale again");
    check(pxyFreezeAnimation == 1, "a draw run takes the logic frame's animation freeze again");
    x2_pxyClearEntryTable();
}

/* The random generator gives the same numbers again from a state that was read. */
static void test_draw_run_random(void) {
    unsigned long long state = x2_xglRandStateGet();
    unsigned short first = x2_xglSRand(), second = x2_xglSRand();

    x2_xglRandStateSet(state);
    check(x2_xglSRand() == first && x2_xglSRand() == second, "the generator repeats its numbers from a kept state");
}

/* The screen records draw in a draw run from the values the logic frame's draw kept, and leave the
 * values that the logic frame left. */
extern int x2_recordAngle;
extern int x2_recordTunnelRadius;
void x2_recordRenderAll(XglPacket *packet);

static void test_draw_run_records(void) {
    zstep_set_rates(30000, 120000);
    x2_StepDrawRun = 0;
    x2_recordAngle = 10;
    x2_recordTunnelRadius = 300;
    x2_recordRenderAll(0);
    x2_recordAngle = 50;
    x2_recordTunnelRadius = 320;
    x2_StepDrawRun = 1;
    x2_recordRenderAll(0);
    x2_StepDrawRun = 0;
    check(x2_recordAngle == 50 && x2_recordTunnelRadius == 320, "a draw run of the records leaves the logic frame's values");
    zstep_set_rates(30000, 30000);
}

/* The cameras of the pictures between two logic frames: a camera that moves in two logic frames
 * in a row is shown on its way at the part reached, the logic frame's camera comes back after the
 * picture, the picture at the end of the logic frame is the logic frame's own, and a camera that
 * jumps from standing still is shown at once. */
static void set_camera(XglCamera *camera, float x, float turn) {
    camera->travel.position.x = x;
    camera->travel.position.y = 0.0f;
    camera->travel.position.z = 0.0f;
    camera->travel.rotation.y = turn;
    x2_xglCameraMove(camera);
}

static void test_cameras_between(void) {
    XglCamera *camera;
    Matrix4 view;

    x2_xglStudioSetup();
    camera = x2_xglStudioSelectGetActiveCamera(0);
    check(camera != 0, "cameras: studio 0 has an active camera");
    if (camera == 0)
        return;
    set_camera(camera, 0.0f, 0.0f);
    x2_xglStudioStepKeep(100);
    set_camera(camera, 1.0f, 0.1f);
    x2_xglStudioStepKeep(101);
    set_camera(camera, 2.0f, 0.2f);
    x2_xglStudioStepKeep(102);
    memcpy(view, camera->travel.transform, sizeof(view));
    x2_xglStudioStepShow(0.25f);
    check(fabsf(camera->travel.position.x - 1.25f) < 1e-5f && fabsf(camera->travel.rotation.y - 0.125f) < 1e-6f,
          "cameras: the picture shows the camera at the part reached");
    check(memcmp(view, camera->travel.transform, sizeof(view)) != 0, "cameras: the view is made for the picture");
    x2_xglStudioStepRestore();
    check(camera->travel.position.x == 2.0f && camera->travel.rotation.y == 0.2f &&
              memcmp(view, camera->travel.transform, sizeof(view)) == 0,
          "cameras: the logic frame's camera comes back after the picture");
    x2_xglStudioStepShow(1.0f);
    check(camera->travel.position.x == 2.0f, "cameras: the picture at the end of the logic frame is the logic frame's");
    x2_xglStudioStepRestore();
    /* A turn across the half circle goes the shorter way. */
    set_camera(camera, 2.0f, 3.1f);
    x2_xglStudioStepKeep(103);
    set_camera(camera, 2.0f, -3.1f);
    x2_xglStudioStepKeep(104);
    x2_xglStudioStepShow(0.5f);
    check(fabsf(camera->travel.rotation.y - 3.1416f) < 1e-3f, "cameras: a turn goes the shorter way round");
    x2_xglStudioStepRestore();
    /* Standing still, then a jump: a cut. */
    x2_xglStudioStepKeep(105);
    set_camera(camera, 500.0f, -3.1f);
    x2_xglStudioStepKeep(106);
    x2_xglStudioStepShow(0.5f);
    check(camera->travel.position.x == 500.0f, "cameras: a jump from standing still is shown at once");
    x2_xglStudioStepRestore();
    /* A logic frame missing between two keeps (a loop of whole frames ran): no move is shown. */
    set_camera(camera, 501.0f, -3.1f);
    x2_xglStudioStepKeep(110);
    x2_xglStudioStepShow(0.5f);
    check(camera->travel.position.x == 501.0f, "cameras: no move is shown across logic frames that were not kept");
    x2_xglStudioStepRestore();
}

/* Live aspect-ratio changes while a between-frame camera is shown: the shown camera, the saved
 * logic camera, and the kept drawn camera all take the new width and stay centered across
 * restore/swap and repeated width transitions. */
static void test_cameras_picture_width(void) {
    XglCamera *camera;
    XglMatrixStack stack_before;

    x2_sRender.reso.frame_width = 512;
    x2_sRender.reso.frame_height = 448;
    x2_DispEnv.display1.field.magh = 4;
    x2_xglStudioSetup();
    camera = x2_xglStudioSelectGetActiveCamera(0);
    check(camera != 0, "camera picture width: studio 0 has an active camera");
    if (camera == 0)
        return;
    set_camera(camera, 0.0f, 0.0f);
    x2_xglStudioStepKeep(200);
    set_camera(camera, 1.0f, 0.1f);
    x2_xglStudioDrawnCamerasKeep();
    x2_xglStudioStepKeep(201);
    set_camera(camera, 2.0f, 0.2f);
    x2_xglStudioStepKeep(202);

    x2_xglStudioStepShow(0.5f);
    x2_xglMatrixStackUnit();
    x2_xglMatrixStack.current[3][0] = 42.0f;
    memcpy(&stack_before, &x2_xglMatrixStack, sizeof(stack_before));

    x2_xglStudioPictureWidth(512, 682);
    check(memcmp(&stack_before, &x2_xglMatrixStack, sizeof(stack_before)) == 0,
          "camera picture width: matrix stack is preserved");
    check(camera->screen.resolution.x == 682.0f && camera->screen.window.z == 682.0f &&
              camera->screen.screenOffset.x == 2048.0f,
          "camera picture width: shown camera takes new width and stays centered immediately");
    check(fabsf(camera->screen.projection.x - 682.0f * (25.0f / 22.0f)) < 1e-3f &&
              fabsf(camera->screen.clipRange.vector.z / camera->screen.clipRange.vector.w -
                    camera->screen.projection.x / camera->screen.projection.y) < 1e-5f,
          "camera picture width: projection and clip range match new width on first update");

    x2_xglStudioStepRestore();
    check(camera->travel.position.x == 2.0f, "camera picture width: restore gives back logic pose");
    check(camera->screen.resolution.x == 682.0f && camera->screen.window.z == 682.0f &&
              camera->screen.screenOffset.x == 2048.0f,
          "camera picture width: restore keeps resolution 682, window 682, centered offset 2048");

    x2_xglStudioDrawnCamerasSwap();
    check(camera->screen.resolution.x == 682.0f && camera->screen.window.z == 682.0f &&
              camera->screen.screenOffset.x == 2048.0f,
          "camera picture width: drawn camera swap keeps updated width and centering");
    x2_xglStudioDrawnCamerasSwap();

    /* Repeated live aspect transitions: 682 -> 910 -> 512 stay centered. */
    x2_xglStudioPictureWidth(682, 910);
    check(camera->screen.resolution.x == 910.0f && camera->screen.window.z == 910.0f &&
              camera->screen.screenOffset.x == 2048.0f,
          "camera picture width: 682 -> 910 stays centered");
    x2_xglStudioPictureWidth(910, 512);
    check(camera->screen.resolution.x == 512.0f && camera->screen.window.z == 512.0f &&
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

    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
            if (fabsf(a[i][j] - b[i][j]) > most)
                most = fabsf(a[i][j] - b[i][j]);
    return most;
}

/* The forms of the actors between two logic frames: the end of the way is the logic frame's matrix
 * itself, the middle is the turn halfway along the shorter arc with the size and the place
 * halfway, a mirrored matrix goes along a line, and the draws outside the field show the logic
 * frame's state. */
static void test_actor_forms(void) {
    float from[4][4], to[4][4], out[4][4], want[4][4];

    turned(from, 0.1f, 1.0f, 0.0f, 0.0f, 0.0f);
    turned(to, 1.6f, 2.0f, 4.0f, 2.0f, -8.0f);
    x2_XenoActorStepMatrixAt(out, from, to, 1.0f);
    check(memcmp(out, to, sizeof(out)) == 0, "actor forms: at the end of the logic frame its own matrix");
    x2_XenoActorStepMatrixAt(out, from, to, 0.0f);
    check(apart(out, from) < 1.0e-5f, "actor forms: at the start the matrix before");
    x2_XenoActorStepMatrixAt(out, from, to, 0.5f);
    turned(want, 0.85f, 1.5f, 2.0f, 1.0f, -4.0f);
    check(apart(out, want) < 1.0e-4f, "actor forms: halfway turn, size and place");
    /* The shorter arc: from just below a whole turn to just above none. */
    turned(from, 6.2f, 1.0f, 0.0f, 0.0f, 0.0f);
    turned(to, 0.1f, 1.0f, 0.0f, 0.0f, 0.0f);
    x2_XenoActorStepMatrixAt(out, from, to, 0.5f);
    turned(want, 6.2f + (0.1f + 6.2831855f - 6.2f) * 0.5f, 1.0f, 0.0f, 0.0f, 0.0f);
    check(apart(out, want) < 1.0e-4f, "actor forms: the turn goes the shorter way round");
    /* A mirrored matrix has no turn: each value along a line. */
    turned(from, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    from[0][0] = -1.0f;
    turned(to, 0.0f, 1.0f, 2.0f, 0.0f, 0.0f);
    x2_XenoActorStepMatrixAt(out, from, to, 0.5f);
    check(fabsf(out[0][0]) < 1.0e-6f && fabsf(out[3][0] - 1.0f) < 1.0e-6f, "actor forms: a mirrored matrix along a line");
    /* Outside a frame of the field the draws show the logic frame's state. */
    x2_xglStepLoopWhole(1);
    check(x2_StepShown == 1.0f, "actor forms: the part shown outside the field is the whole logic frame");
}

/* The poses of the pictures between two logic frames: the moment of a motion clock on its way, on
 * to the limit of a clock that started over and at the logic frame's own position, and the step of
 * a dynamics node by a part of a logic frame. */
static void test_actor_poses(void) {
    TiHrcDynamics node;
    TiSolverState whole;

    check(x2_XenoActorPoseMoment(1, 10.0f, 11.0f, 1.0f, 0.0f, 40.0f, 1.0f) == 11.0f,
          "actor poses: at the end of the logic frame its own position");
    check(x2_XenoActorPoseMoment(1, 10.0f, 11.0f, 1.0f, 0.0f, 40.0f, 0.25f) == 10.25f,
          "actor poses: a quarter of the way from the position before");
    check(x2_XenoActorPoseMoment(0, 10.0f, 3.0f, 1.0f, 0.0f, 40.0f, 0.25f) == 3.0f,
          "actor poses: a motion that begins shows the logic frame's position");
    check(x2_XenoActorPoseMoment(2, 29.5f, 0.0f, 1.0f, 0.0f, 30.0f, 0.25f) == 29.75f,
          "actor poses: a clock that started over goes on toward its end");
    check(x2_XenoActorPoseMoment(2, 29.5f, 0.0f, 1.0f, 0.0f, 30.0f, 0.75f) == 30.0f,
          "actor poses: a clock that started over holds at the limit it passed");
    check(x2_XenoActorPoseMoment(2, 29.5f, 0.0f, 1.0f, 0.0f, 30.0f, 1.0f) == 0.0f,
          "actor poses: a clock that started over is at its new position at the end");

    memset(&node, 0, sizeof(node));
    node.gravity = 0.01f;
    node.damping = 0.81f;
    memset(&whole, 0, sizeof(whole));
    whole.position.vector.x = 1.0f;
    whole.position.vector.y = 2.0f;
    whole.velocity.vector.x = 0.04f;
    whole.velocity.vector.y = 0.02f;
    x2_tiDynamicsNodeIntegrate(&node, &whole);
    check(whole.position.vector.x == 1.0f + 0.04f && whole.position.vector.y == 2.0f + (0.02f - 0.01f),
          "actor poses: a whole step of a dynamics node is the original's");
    check(whole.velocity.vector.x == 0.04f * 0.81f, "actor poses: a whole step damps the velocity by its factor");
}

/* The forms of the map models between two logic frames: the logic frame's own form at 1, the place
 * and the tilt halfway, the tilt the shorter way round, and the cuts: a model shown at once after a
 * logic frame that did not draw it, with another model, or after a move far larger than the one
 * before. */
static void test_map_object_forms(void) {
    float from[4][4], to[4][4], out[4][4], want[4][4], tilt;

    turned(from, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    turned(to, 0.1f, 1.0f, 1.0f, 0.0f, 0.0f);
    x2_mapObjectStepKeep(3, 8, 6.2f, from, 100);
    x2_mapObjectStepKeep(3, 8, 0.1f, to, 101);
    x2_mapObjectStepFormAt(3, 1.0f, out, &tilt);
    check(memcmp(out, to, sizeof(out)) == 0 && tilt == 0.1f, "map forms: at the end of the logic frame its own form");
    x2_mapObjectStepFormAt(3, 0.5f, out, &tilt);
    turned(want, 0.05f, 1.0f, 0.5f, 0.0f, 0.0f);
    check(apart(out, want) < 1.0e-4f, "map forms: halfway turn and place");
    check(fabsf(tilt - (6.2f + (0.1f + 6.2831855f - 6.2f) * 0.5f)) < 1.0e-4f, "map forms: the tilt goes the shorter way round");
    /* A move far larger than the move before is a cut. */
    turned(from, 0.1f, 1.0f, 30.0f, 0.0f, 0.0f);
    x2_mapObjectStepKeep(3, 8, 0.1f, from, 102);
    x2_mapObjectStepFormAt(3, 0.5f, out, &tilt);
    check(memcmp(out, from, sizeof(out)) == 0, "map forms: a model set down elsewhere is shown at once");
    /* A move like the one before goes along its way. */
    turned(to, 0.1f, 1.0f, 31.0f, 0.0f, 0.0f);
    x2_mapObjectStepKeep(3, 8, 0.1f, to, 103);
    x2_mapObjectStepFormAt(3, 0.5f, out, &tilt);
    check(fabsf(out[3][0] - 30.5f) < 1.0e-5f, "map forms: a model that moves on after a cut is shown along its way");
    /* Logic frames that did not draw it, or another model. */
    x2_mapObjectStepKeep(3, 8, 0.1f, from, 105);
    x2_mapObjectStepFormAt(3, 0.5f, out, &tilt);
    check(memcmp(out, from, sizeof(out)) == 0, "map forms: no way across a logic frame that did not draw it");
    x2_mapObjectStepKeep(3, 9, 0.1f, to, 106);
    x2_mapObjectStepFormAt(3, 0.5f, out, &tilt);
    check(memcmp(out, to, sizeof(out)) == 0, "map forms: another model is shown at once");
}


/* The effects' values between two logic frames (main/sef.h): the values of the logic frame before as the start,
 * the value at r of the way for a picture, the logic frame's values given back after it, a record taken anew and a
 * value written after the keep shown as they are, and the pose check's comparison. */
static void test_effect_values(void) {
    SefShowKept kept;
    float x = 1.0f, y = 2.0f, z = 3.0f;
    float *values[3] = {&x, &y, &z};
    float place;

    memset(&kept, 0, sizeof(kept));
    x2_sefShowForget(&kept);
    x2_sefShowKeep(&kept, values, 3, 200);
    check(!kept.paired, "effects: the first keep has no start");
    x2_sefShowPut(&kept, values, 3, 0.5f);
    check(x == 1.0f && kept.put == 0, "effects: a value without a start is shown as it is");
    x = 3.0f;
    z = 7.0f;
    x2_sefShowKeep(&kept, values, 3, 201);
    check(kept.paired, "effects: a keep in the next logic frame pairs");
    x2_sefShowPut(&kept, values, 3, 0.5f);
    check(x == 2.0f && y == 2.0f && z == 5.0f, "effects: halfway between the logic frames");
    check(x2_sefShowDiffers(&kept, 3, 0.5f, &place) && fabsf(place - sqrtf(5.0f)) < 1e-6f,
          "effects: the pose check sees a value on its way");
    x2_sefShowTake(&kept, values, 3);
    check(x == 3.0f && y == 2.0f && z == 7.0f, "effects: the logic frame's values after the picture");
    check(!x2_sefShowDiffers(&kept, 3, 1.0f, &place), "effects: at 1 the shown values are the logic frame's");
    x2_sefShowPut(&kept, values, 3, 1.0f);
    check(x == 3.0f && kept.put == 0, "effects: the picture at 1 changes nothing");
    x2_sefShowPut(&kept, values, 3, 0.25f);
    check(x == 1.5f, "effects: a quarter of the way");
    x = 9.0f;
    x2_sefShowTake(&kept, values, 3);
    check(x == 9.0f && z == 7.0f, "effects: a value written after the put is not given back");
    x2_sefShowPut(&kept, values, 3, 0.25f);
    check(x == 9.0f && z == 4.0f, "effects: a value written after the keep is shown as written");
    x2_sefShowTake(&kept, values, 3);
    x2_sefShowForget(&kept);
    x2_sefShowKeep(&kept, values, 3, 202);
    check(!kept.paired, "effects: a record taken anew has no start");
    x2_sefShowKeep(&kept, values, 3, 204);
    check(!kept.paired, "effects: a logic frame without a keep breaks the pairing");
}

/* The event scene's tracks between two ticks: the same keys and curves as at a tick, the tick's own
 * value at a whole time, and a camera track that jumps is a cut. */
static void test_event_tracks(void) {
    CfeTrackNode nodes[4];
    const int times[4] = {0, 10, 20, 21};
    const float values[4] = {1.0f, 3.0f, 2.0f, 8.0f};
    int linear;
    int i;
    int t;

    for (linear = 0; linear < 2; linear++) {
        memset(nodes, 0, sizeof(nodes));
        for (i = 0; i < 4; i++) {
            nodes[i].flags = linear ? CFE_TRACK_LINEAR : 0;
            nodes[i].startTime = times[i];
            nodes[i].value = (int)(values[i] * 256.0f);
            nodes[i].prev = i > 0 ? &nodes[i - 1] : 0;
            nodes[i].next = i < 3 ? &nodes[i + 1] : 0;
        }
        x2_cfeTrackUpdateDirections(nodes);
        for (t = -3; t < 26; t++) {
            float a = x2_cfeTrackSample(nodes, t);
            float b = x2_cfeTrackSampleAt(nodes, (float)t);

            check(memcmp(&a, &b, sizeof(a)) == 0, "event tracks: at a whole time the tick's value");
        }
        for (t = 0; t < 20; t++) {
            float before = x2_cfeTrackSample(nodes, t);
            float after = x2_cfeTrackSample(nodes, t + 1);
            float half = x2_cfeTrackSampleAt(nodes, (float)t + 0.5f);
            float low = before < after ? before : after;
            float high = before < after ? after : before;

            check(half >= low - 0.05f && half <= high + 0.05f, "event tracks: between two ticks on the way");
        }
        if (linear) {
            check(fabsf(x2_cfeTrackSampleAt(nodes, 2.5f) - 1.5f) < 1e-5f, "event tracks: a linear key goes along a line");
        }
        check(x2_cfeTrackSampleAt(nodes, -0.5f) == 1.0f && x2_cfeTrackSampleAt(nodes, 21.5f) == 8.0f,
              "event tracks: the first key before the start, the last after the end");
    }
    {
        const float still[7] = {1.0f, 2.0f, 3.0f, 0.1f, 0.2f, 0.3f, 0.7f};
        float moved[7];
        float further[7];

        memcpy(moved, still, sizeof(moved));
        memcpy(further, still, sizeof(further));
        moved[0] += 1.0f;
        further[0] += 2.0f;
        check(!x2_xglStudioStepCuts(still, moved, further), "event camera: a steady move is no cut");
        further[0] = still[0] + 40.0f;
        check(x2_xglStudioStepCuts(still, moved, further), "event camera: a jump far larger than the move before cuts");
        further[0] = moved[0];
        further[4] = still[4] + 1.0f;
        check(x2_xglStudioStepCuts(still, moved, further), "event camera: a turn far larger than the turn before cuts");
    }
}

/* The passes of the battle's effect objects (main/m_se_obj.c) in the pictures of a loop that
 * advances by pieces: the step once per logic frame in the picture that holds its start, with the
 * logic frame's camera, the draws in every picture with the picture's camera, the advance once per
 * logic frame after the draw of its last picture, and the logic frame's camera snapshot back after
 * the picture. At the original rate every picture runs the four passes in their order. */
static struct {
    char order[64];
    int count;
    float step_turn, draw_turn;
} mse_seen;

static void mse_note(char what) {
    if (mse_seen.count < (int)sizeof(mse_seen.order) - 1)
        mse_seen.order[mse_seen.count++] = what;
}

static void mse_step(MSeObj *object) {
    (void)object;
    mse_note('S');
    mse_seen.step_turn = x2_MEfCamParams.rotation.y;
}

static void mse_models(MSeObj *object) {
    (void)object;
    mse_note('m');
}

static void mse_draw(MSeObj *object) {
    (void)object;
    mse_note('d');
    mse_seen.draw_turn = x2_MEfCamParams.rotation.y;
}

static void mse_advance(MSeObj *object) {
    (void)object;
    mse_note('A');
}

/* The render step's passes of one picture: the program's turn has decided the next frame. */
static void mse_picture(void) {
    ZstepPiece pieces[2];
    const int count = x2_xglStepPieces(pieces);

    x2_StepDrawRun = !pieces[count - 1].tick;
    x2_xglStepRound();
    x2_MSeObjPicture3D();
    x2_MSeObjPicture2D();
    x2_MSeObjShowTake();
    x2_StepDrawRun = 0;
}

static void test_effect_objects(void) {
    XglCamera *camera;
    MSeObj *object;
    int i;

    x2_xglStudioSetup();
    camera = x2_xglStudioGetCamera2(0);
    x2_MSeObjInit();
    object = x2_MSeObjAlloc();
    check(object != 0, "effect objects: a slot of the pool");
    if (object == 0)
        return;
    object->modeProc[0] = mse_step;
    object->modeProc[1] = mse_models;
    object->modeProc[2] = mse_draw;
    object->modeProc[3] = mse_advance;

    zstep_set_rates(29970, 29970);
    x2_xglStepLoopWhole(0);
    x2_xglStepRound();
    memset(&mse_seen, 0, sizeof(mse_seen));
    for (i = 0; i < 2; i++)
        mse_picture();
    check(strcmp(mse_seen.order, "SmdASmdA") == 0, "effect objects: the original rate runs the four passes in every picture");

    zstep_set_rates(30000, 120000);
    x2_xglStepLoopWhole(0);
    x2_xglStepRound();
    memset(&mse_seen, 0, sizeof(mse_seen));
    for (i = 0; i < 8; i++)
        mse_picture();
    check(strcmp(mse_seen.order, "SmdmdmdmdASmdmdmdmdA") == 0,
          "effect objects: at 120 the step and the advance run once per logic frame, the draws in every picture");

    /* A picture that shows the camera on its way: the step takes the logic frame's camera, the draws
     * the picture's, and the snapshot of the logic frame comes back after the picture. */
    set_camera(camera, 0.0f, 0.0f);
    x2_xglStudioStepKeep(200);
    set_camera(camera, 1.0f, 0.1f);
    x2_xglStudioStepKeep(201);
    set_camera(camera, 2.0f, 0.2f);
    x2_xglStudioStepKeep(202);
    x2_xglStudioStepShow(0.25f);
    memset(&mse_seen, 0, sizeof(mse_seen));
    x2_MSeObjPicture3D();
    x2_MSeObjPicture2D();
    x2_MSeObjShowTake();
    x2_xglStudioStepRestore();
    check(fabsf(mse_seen.step_turn - 0.2f) < 1e-6f, "effect objects: the step takes the logic frame's camera");
    check(fabsf(mse_seen.draw_turn - 0.125f) < 1e-5f, "effect objects: the draws take the picture's camera");
    check(fabsf(x2_MEfCamParams.rotation.y - 0.2f) < 1e-6f && x2_MEfCamParams.camera == camera,
          "effect objects: the logic frame's camera snapshot comes back after the picture");
    x2_MSeObjShutdown();
}

/* The values of the battle's effect objects between two logic frames (x2_MSeObjShowForm): a picture at r below 1
 * shows a point, a float and a matrix of an object on their way from what the logic frame before drew, the trail
 * rows slide by one entry of their row when the object's counter moved on, and the turns of a trail go the shorter
 * way round; at 1 the object is the logic frame's. In the pictures of a loop of pieces at four times the rate the
 * drawn place goes in even steps, a new object shows the logic frame's place, and the logic frame's object comes
 * back after each picture. */
typedef struct MseShownTest {
    MSeObj head;
} MseShownTest;

#define MSEV_POINT 0x60
#define MSEV_FLOAT 0x70
#define MSEV_MATRIX 0x80
#define MSEV_TRAIL 0xC0
#define MSEV_TURNS 0x100
#define MSEV_COUNTER 0x140

static const MSeShownValues msevValues[] = {
    {MSEV_POINT, 1, MSE_SHOWN_POINTS},
    {MSEV_FLOAT, 1, MSE_SHOWN_FLOATS},
    {MSEV_MATRIX, 1, MSE_SHOWN_MATRICES},
    {MSEV_TRAIL, 4, MSE_SHOWN_TRAIL_POINTS},
    {MSEV_TURNS, 4, MSE_SHOWN_TRAIL_ANGLES},
};
static const MSeShownForm msevForm = {msevValues, 5, MSEV_COUNTER};

static float *msev_floats(MSeObj *object, int offset) {
    return (float *)((unsigned char *)object + offset);
}

static float msev_drawn[32];
static int msev_count;

static void msev_step(MSeObj *object) {
    (void)object;
}

static void msev_draw(MSeObj *object) {
    if (msev_count < 32)
        msev_drawn[msev_count++] = msev_floats(object, MSEV_POINT)[0];
}

static void msev_advance(MSeObj *object) {
    msev_floats(object, MSEV_POINT)[0] += 8.0f;
    (*(short *)((unsigned char *)object + MSEV_COUNTER))++;
}

static float msev_reached;

static void msev_picture(void) {
    ZstepPiece pieces[2];
    int count;

    /* The loop takes the pieces of the frame, the program's turn decides the next frame, then the render step
     * draws. */
    count = x2_xglStepPieces(pieces);
    x2_Step = pieces[count - 1];
    x2_xglStepPictureBegin();
    x2_xglStepRound();
    x2_StepDrawRun = !pieces[count - 1].tick;
    msev_reached = pieces[count - 1].tick ? pieces[count - 1].dt : msev_reached + pieces[count - 1].dt;
    x2_StepShown = msev_reached > 0.9999f ? 1.0f : msev_reached;
    x2_MSeObjPicture3D();
    x2_MSeObjPicture2D();
    x2_MSeObjShowTake();
    x2_StepDrawRun = 0;
    x2_StepShown = 1.0f;
}

static void test_effect_object_values(void) {
    static _Alignas(16) MSeObj before, logic, shown;
    float *m;
    MSeObj *object;
    int i;

    memset(&before, 0, sizeof(before));
    memset(&logic, 0, sizeof(logic));
    msev_floats(&before, MSEV_POINT)[0] = 0.0f;
    msev_floats(&logic, MSEV_POINT)[0] = 8.0f;
    msev_floats(&logic, MSEV_POINT)[3] = 1.0f;
    msev_floats(&before, MSEV_FLOAT)[0] = 1.0f;
    msev_floats(&logic, MSEV_FLOAT)[0] = 0.5f;
    /* The matrix: a half turn about y at the logic frame, none before, and a move of 4 in x. */
    m = msev_floats(&before, MSEV_MATRIX);
    m[0] = m[5] = m[10] = m[15] = 1.0f;
    m = msev_floats(&logic, MSEV_MATRIX);
    m[0] = 0.0f, m[2] = -1.0f, m[5] = 1.0f, m[8] = 1.0f, m[10] = 0.0f, m[12] = 4.0f, m[15] = 1.0f;
    for (i = 0; i < 4; i++) {
        msev_floats(&logic, MSEV_TRAIL)[i * 4] = (float)(i * 10);
        msev_floats(&before, MSEV_TRAIL)[i * 4] = (float)(i * 10);
        msev_floats(&logic, MSEV_TURNS)[i * 4] = i == 2 ? -3.0f : 3.0f;
    }
    *(short *)((unsigned char *)&logic + MSEV_COUNTER) = 1;

    x2_MSeObjShownAt(&shown, &before, &logic, &msevForm, 0.25f);
    check(fabsf(msev_floats(&shown, MSEV_POINT)[0] - 2.0f) < 1e-6f && msev_floats(&shown, MSEV_POINT)[3] == 1.0f,
          "effect object values: a point a quarter of the way, w the logic frame's");
    check(fabsf(msev_floats(&shown, MSEV_FLOAT)[0] - 0.875f) < 1e-6f, "effect object values: a float a quarter of the way");
    m = msev_floats(&shown, MSEV_MATRIX);
    check(fabsf(m[12] - 1.0f) < 1e-5f && fabsf(m[0] * m[0] + m[2] * m[2] - 1.0f) < 1e-4f && fabsf(m[2] + 0.3827f) < 1e-3f,
          "effect object values: a matrix a quarter of the way, its place along a line and its turn along the arc");
    check(fabsf(msev_floats(&shown, MSEV_TRAIL)[0]) < 1e-6f && fabsf(msev_floats(&shown, MSEV_TRAIL)[4] - 2.5f) < 1e-5f &&
              fabsf(msev_floats(&shown, MSEV_TRAIL)[12] - 22.5f) < 1e-5f,
          "effect object values: a trail entry shown on its way from the entry before it");
    check(fabsf(cosf(msev_floats(&shown, MSEV_TURNS)[8]) - cosf(3.0708f)) < 1e-3f &&
              fabsf(sinf(msev_floats(&shown, MSEV_TURNS)[8]) - sinf(3.0708f)) < 1e-3f,
          "effect object values: a turn of a trail the shorter way round");
    x2_MSeObjShownAt(&shown, &before, &logic, &msevForm, 1.0f);
    check(memcmp(&shown, &logic, sizeof(logic)) == 0, "effect object values: at 1 the logic frame's object");
    *(short *)((unsigned char *)&before + MSEV_COUNTER) = 1;
    x2_MSeObjShownAt(&shown, &before, &logic, &msevForm, 0.25f);
    check(fabsf(msev_floats(&shown, MSEV_TRAIL)[4] - 10.0f) < 1e-6f,
          "effect object values: a trail whose counter stood still does not slide");

    /* The pictures of a loop of pieces at four times the rate. */
    x2_xglStudioSetup();
    x2_MSeObjInit();
    object = x2_MSeObjAlloc();
    check(object != 0, "effect object values: a slot of the pool");
    if (object == 0)
        return;
    memset(msev_floats(object, MSEV_POINT), 0, 16);
    *(short *)((unsigned char *)object + MSEV_COUNTER) = 0;
    object->modeProc[0] = msev_step;
    object->modeProc[1] = 0;
    object->modeProc[2] = msev_draw;
    object->modeProc[3] = msev_advance;
    x2_MSeObjShowForm(object, &msevForm);
    zstep_set_rates(30000, 120000);
    x2_xglStepLoopWhole(0);
    x2_xglStepRound();
    msev_count = 0;
    for (i = 0; i < 12; i++)
        msev_picture();
    check(msev_count == 12, "effect object values: a draw in every picture");
    check(msev_drawn[0] == 0.0f && msev_drawn[3] == 0.0f, "effect object values: a new object shows the logic frame's place");
    for (i = 4; i < 12; i++) {
        const float logicPlace = (float)(8 * (i / 4));
        const float expected = logicPlace - 8.0f + 2.0f * (float)(i % 4 + 1);

        if (fabsf(msev_drawn[i] - expected) > 1e-5f) {
            printf("picture %d drew %g, %g expected\n", i, (double)msev_drawn[i], (double)expected);
            check(0, "effect object values: the place goes in even steps of a quarter of the logic frame's move");
            break;
        }
    }
    check(fabsf(msev_floats(object, MSEV_POINT)[0] - 24.0f) < 1e-6f,
          "effect object values: after the pictures the object holds the logic frame's place");
    x2_MSeObjShutdown();
}

/* One logic frame of a loop of pieces at the rate set: the rounds up to the one that holds its start. */
static void next_tick(void) {
    ZstepPiece pieces[2];
    double time = 0;

    do {
        round_pieces(pieces, &time);
    } while (!pieces[0].tick);
}

/* A picture of the render step at the part r of the logic frame, as a draw run or as the logic frame's picture. */
static void interface_picture(float r, int run) {
    x2_xglStepPictureBegin();
    x2_StepShown = r;
    x2_StepDrawRun = run;
    x2_ov01DrawAll(0);
    x2_StepDrawRun = 0;
    x2_StepShown = 1.0f;
}

static float interface_drawn;

static void interface_update(MenuState *panel) {
    panel->slide.position.x += 8.0f;
}

static void interface_draw(MenuState *panel) {
    interface_drawn = panel->slide.position.x;
}

/* The battle interface's objects between two logic frames: a place that the object's update moves is shown on its
 * way from the place the logic frame before drew, in the logic frame's picture and in the draw runs; the logic
 * frame's place comes back after each picture; a new object, a place that other code wrote before or after the
 * update and the original rate show the logic frame's place. */
static void test_interface_objects(void) {
    MenuState *panel;

    zstep_set_rates(30000, 120000);
    x2_xglStepLoopWhole(0);
    x2_ov01ClearTables();
    panel = x2_objSlotAlloc();
    check(panel != 0, "interface: a slot of the object table");
    if (panel == 0)
        return;
    panel->update = interface_update;
    panel->draw = interface_draw;
    x2_objStdInit(&panel->slide);
    next_tick();
    x2_ov01UpdateAll();
    interface_picture(0.25f, 0);
    check(interface_drawn == 8.0f, "interface: an object allocated anew shows the logic frame's place");
    interface_picture(1.0f, 1);
    next_tick();
    x2_ov01UpdateAll();
    interface_picture(0.25f, 0);
    check(interface_drawn == 10.0f, "interface: the logic frame's picture shows the place a quarter of the way");
    check(panel->slide.position.x == 16.0f, "interface: the logic frame's place comes back after the picture");
    interface_picture(0.5f, 1);
    check(interface_drawn == 12.0f, "interface: a draw run shows the place half of the way");
    interface_picture(1.0f, 1);
    check(interface_drawn == 16.0f, "interface: the last picture shows the logic frame's place");
    next_tick();
    panel->slide.position.x = 100.0f;
    x2_ov01UpdateAll();
    interface_picture(0.25f, 0);
    check(interface_drawn == 108.0f, "interface: a place that other code wrote shows at once");
    interface_picture(1.0f, 1);
    next_tick();
    x2_ov01UpdateAll();
    panel->slide.position.x = 50.0f;
    interface_picture(0.25f, 0);
    check(interface_drawn == 50.0f, "interface: a place written after the update shows at once");
    interface_picture(1.0f, 1);
    zstep_set_rates(30000, 30000);
    x2_xglStepLoopWhole(0);
    next_tick();
    x2_ov01UpdateAll();
    interface_picture(1.0f, 0);
    check(interface_drawn == 58.0f, "interface: the original rate draws the logic frame's place");
    x2_ov01ClearTables();
}

/* The message slots between two logic frames: the scale of a frame that opens is shown on its way in the pictures of
 * a logic frame, and the logic frame's own scale in its last picture and at the original rate. */
static float message_scale;

static void message_picture(MsgSlot *slot, float r) {
    x2_xglStepPictureBegin();
    x2_StepShown = r;
    x2_StepDrawRun = 1;
    x2_msgSlotsDrawAgain();
    x2_StepDrawRun = 0;
    x2_StepShown = 1.0f;
    message_scale = x2_msgSlotOpenScale(slot);
}

/* The records that an event scene's slot requested are kept with the logic frame, and a bank that something else
 * wrote since is no longer the request's. */
static void test_slot_records(void) {
    int params[12];

    memset(params, 0, sizeof(params));
    zstep_set_rates(30000, 120000);
    x2_xglStepLoopWhole(0);
    next_tick();
    x2_xglStepPictureBegin();
    params[0] = 0x40000000;
    x2_recordSetPreset(1, 10, 0, params);
    x2_recordShowKeepBank(1);
    check(x2_recordShowBankIntact(1), "slots: the bank holds the request of the logic frame");
    check(!x2_recordShowBankIntact(2), "slots: a bank without a request");
    params[0] = 0x50000000;
    x2_recordSetPreset(1, 10, 0, params);
    check(!x2_recordShowBankIntact(1), "slots: a bank written after the request");
    x2_recordShowKeepBank(1);
    next_tick();
    x2_xglStepPictureBegin();
    check(!x2_recordShowBankIntact(1), "slots: the request of the logic frame before is not this one's");
    x2_recordClearBanks();
    zstep_set_rates(30000, 30000);
    x2_xglStepLoopWhole(0);
}

/* The screen filters between two logic frames: a layer that the logic frame sets anew shows its values on their way
 * from the logic frame before, and the logic frame's values come back after the picture; what the layers count (the
 * fade of type 10, the phases of type 11, the random sparks of type 08) counts on the logic frame's picture only. */
typedef struct TestDefocusLayer {
    unsigned char type, state, index, unused;
    int parameters[16];
} TestDefocusLayer;
extern TestDefocusLayer x2_GameDefocusParam[16];

static void defocus_picture(float r, int run) {
    x2_xglStepPictureBegin();
    x2_StepShown = r;
    x2_StepDrawRun = run;
    x2_GameDefocusShowPut();
}

static void defocus_picture_end(void) {
    x2_GameDefocusShowTake();
    x2_StepDrawRun = 0;
    x2_StepShown = 1.0f;
}

static void test_screen_filters(void) {
    int settings[16];
    unsigned long long random;

    memset(settings, 0, sizeof(settings));
    zstep_set_rates(30000, 120000);
    x2_xglStepLoopWhole(0);
    next_tick();
    settings[0] = 0x100;
    settings[1] = 0x80204060;
    settings[2] = 10;
    settings[4] = 100;
    x2_GameDefocusSet(3, 6, settings);
    defocus_picture(0.25f, 0);
    check(x2_GameDefocusParam[3].parameters[2] == 10, "filters: a layer without a logic frame before shows its values");
    defocus_picture_end();
    next_tick();
    settings[1] = 0x80406080;
    settings[2] = 30;
    settings[4] = 140;
    x2_GameDefocusSet(3, 6, settings);
    defocus_picture(0.25f, 0);
    check(x2_GameDefocusParam[3].parameters[2] == 15 && x2_GameDefocusParam[3].parameters[4] == 110,
          "filters: the logic frame's picture shows the place a quarter of the way");
    check((unsigned int)x2_GameDefocusParam[3].parameters[1] == 0x80284868u,
          "filters: the colour a quarter of the way, a byte at a time");
    defocus_picture_end();
    check(x2_GameDefocusParam[3].parameters[2] == 30 && (unsigned int)x2_GameDefocusParam[3].parameters[1] == 0x80406080u,
          "filters: the logic frame's values after the picture");
    defocus_picture(0.5f, 1);
    check(x2_GameDefocusParam[3].parameters[2] == 20, "filters: a draw run halfway");
    x2_GameDefocusParam[3].parameters[4] = 7;
    defocus_picture_end();
    check(x2_GameDefocusParam[3].parameters[4] == 7 && x2_GameDefocusParam[3].parameters[2] == 30,
          "filters: a value written after the put is not given back");
    x2_GameDefocusParam[3].parameters[4] = 140;
    defocus_picture(1.0f, 1);
    check(x2_GameDefocusParam[3].parameters[2] == 30, "filters: the picture at 1 shows the logic frame's values");
    defocus_picture_end();
    next_tick();
    x2_GameDefocusSet(3, 5, settings);
    defocus_picture(0.25f, 0);
    check(x2_GameDefocusParam[3].parameters[2] == 30, "filters: a layer that changes its type shows the logic frame's values");
    defocus_picture_end();
    x2_GameDefocusSet(-1, 0, 0);

    /* Type 11: the phases advance on the logic frame's picture and not in a draw run. */
    memset(settings, 0, sizeof(settings));
    settings[4] = 64;
    settings[7] = 32;
    x2_GameDefocusSet(5, 11, settings);
    next_tick();
    x2_xglStepPictureBegin();
    x2_StepShown = 0.25f;
    x2_DefocusMain(0);
    check(x2_GameDefocusParam[5].parameters[8] == 64 && x2_GameDefocusParam[5].parameters[9] == 32,
          "filters: the waves' phases advance on the logic frame's picture");
    x2_StepDrawRun = 1;
    x2_StepShown = 0.5f;
    x2_DefocusMain(0);
    check(x2_GameDefocusParam[5].parameters[8] == 64, "filters: the waves' phases do not advance in a draw run");
    x2_StepDrawRun = 0;
    x2_GameDefocusSet(-1, 0, 0);

    /* Type 10: the fade steps once per logic frame. */
    memset(settings, 0, sizeof(settings));
    settings[0] = 0x08080808;
    settings[1] = 2;
    x2_GameDefocusSet(6, 10, settings);
    next_tick();
    x2_xglStepPictureBegin();
    x2_StepShown = 0.25f;
    x2_DefocusMain(0);
    check((unsigned int)x2_GameDefocusParam[6].parameters[5] == 0x78787878u && x2_GameDefocusParam[6].parameters[6] == 2,
          "filters: the fade steps on the logic frame's picture");
    x2_StepDrawRun = 1;
    x2_StepShown = 0.75f;
    x2_DefocusMain(0);
    check((unsigned int)x2_GameDefocusParam[6].parameters[5] == 0x78787878u && x2_GameDefocusParam[6].parameters[6] == 2,
          "filters: the fade does not step in a draw run");
    x2_StepDrawRun = 0;
    x2_GameDefocusSet(-1, 0, 0);

    /* Type 08: the game's random generator is drawn from on the logic frame's picture only. */
    memset(settings, 0, sizeof(settings));
    settings[2] = 3;
    settings[5] = 2;
    settings[6] = 5;
    x2_GameDefocusSet(7, 8, settings);
    next_tick();
    x2_xglStepPictureBegin();
    x2_StepShown = 0.25f;
    random = x2_xglRandStateGet();
    x2_DefocusMain(0);
    check(x2_xglRandStateGet() != random, "filters: the sparks draw from the game's generator on the logic frame");
    random = x2_xglRandStateGet();
    x2_StepDrawRun = 1;
    x2_StepShown = 0.5f;
    x2_DefocusMain(0);
    check(x2_xglRandStateGet() == random, "filters: the sparks of a draw run leave the game's generator");
    x2_StepDrawRun = 0;
    x2_StepShown = 1.0f;
    x2_GameDefocusSet(-1, 0, 0);
    zstep_set_rates(30000, 30000);
    x2_xglStepLoopWhole(0);
}

/* The pacing of every kind of loop: no loop advances its logic faster than the game's 30 logic frames a second. A
 * loop in pieces lasts two fields per logic frame at every rate, also at rates that are no multiple of it; a loop of
 * whole logic frames lasts two fields per logic frame; a frame of the 60 Hz mode (the save screen, the configuration
 * screen, the battle's result) lasts one field and counts no logic frame. */
extern signed char x2_pxyTickScaleDouble;

static void pace_loop(unsigned int picture_millihertz, int whole, int frames, unsigned long long *fields,
                      unsigned long long *logic, unsigned long long *pictures) {
    int i;

    zstep_set_rates(30000, picture_millihertz);
    x2_xglStepLoopWhole(whole);
    x2_xglStepRound();
    *fields = *logic = *pictures = 0;
    for (i = 0; i < frames; i++) {
        unsigned long long frame_fields;
        int tick;

        x2_xglStepRound();
        x2_xglRenderPaceOf(&frame_fields, &tick);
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
        x2_pxyTickScaleDouble = 1;
        pace_loop(rates[i], 1, 1200, &fields, &logic, &pictures);
        x2_pxyTickScaleDouble = 0;
        snprintf(what, sizeof(what), "pacing: the 60 Hz mode at %u mHz shows rate / 60 pictures per field", rates[i]);
        check(logic == 0 && llabs((long long)(fields / 1000000ull * rates[i]) - (long long)(pictures * 60000ull)) <=
                                (long long)rates[i],
              what);
        /* The screens of the 60 Hz mode in pieces (main/step_loop.h). */
        x2_pxyTickScaleDouble = 1;
        pace_loop(rates[i], 0, 1200, &fields, &logic, &pictures);
        x2_pxyTickScaleDouble = 0;
        snprintf(what, sizeof(what), "pacing: the 60 Hz mode in pieces at %u mHz draws rate / 60 pictures per field",
                 rates[i]);
        check(logic == 0 && llabs((long long)(fields / 1000000ull * rates[i]) - (long long)(pictures * 60000ull)) <=
                                (long long)rates[i],
              what);
    }
    zstep_set_rates(30000, 30000);
    x2_xglStepLoopWhole(0);
    x2_xglStepRound();
}

/* The screens that advance by pieces (main/step_loop.h): a value that the logic frame moves is shown on its way in the
 * pictures of the logic frame and given back after each, a value written after the move shows at once, a state that
 * the end of a move changes holds its value before up to the last picture, a font track that the logic frame eases is
 * drawn on its way and a draw run moves it no further, and at the original rate nothing is noted. */
static void test_screen_values(void) {
    static FontTrack track;
    unsigned short value = 128, valueBefore;
    unsigned char flag = 1, flagBefore;
    FontTrack trackBefore, trackAfter;
    int eased;

    zstep_set_rates(30000, 120000);
    x2_xglStepLoopWhole(0);
    next_tick();
    check(x2_StepLoopFrameBegin() == 1, "screens: the frame that holds a logic frame's start runs it");
    check(x2_StepShownNoting(), "screens: a loop of pieces notes what it moves");
    valueBefore = value;
    value = 120;
    x2_StepShownMoved(&value, X2_STEP_SHOWN_USHORT, &valueBefore);
    flagBefore = flag;
    flag = 0;
    x2_StepShownMoved(&flag, X2_STEP_SHOWN_BYTE_HELD, &flagBefore);
    valueBefore = value;
    value = 112;
    x2_StepShownMoved(&value, X2_STEP_SHOWN_USHORT, &valueBefore);
    x2_StepShownPut(0.5f);
    check(value == 120 && flag == 1, "screens: halfway from the value before the logic frame's first move");
    x2_StepShownTake();
    check(value == 112 && flag == 0, "screens: the logic frame's values after the picture");
    x2_StepShownPut(0.25f);
    check(value == 124, "screens: a quarter of the way");
    value = 50;
    x2_StepShownTake();
    check(value == 50, "screens: a value written after the put is not given back");
    x2_StepShownPut(0.75f);
    check(value == 50 && flag == 1, "screens: a value written after the move shows as written");
    x2_StepShownTake();
    x2_StepShownPut(1.0f);
    check(value == 50 && flag == 0 && !x2_StepShownIn(), "screens: the picture at 1 puts nothing in");
    x2_StepLoopLeave();

    /* A font track eased by the logic frame. */
    x2_fontTrackSetBoth(&track, 0, 0);
    x2_fontTrackSetTarget(&track, 256, 0);
    next_tick();
    x2_StepLoopFrameBegin();
    trackBefore = track;
    x2_fontTrackEase(&track);
    x2_fontTrackEase(&track);
    eased = track.current_pair.x;
    trackAfter = track;
    check(eased > 0 && eased < 256, "screens: the track moves in its logic frame");
    x2_StepShownPut(0.5f);
    check(track.current_pair.x == x2_StepShownBetween(trackBefore.current_pair.x, eased, 0.5f) &&
              track.scaled_pair.x == x2_StepShownBetween(trackBefore.scaled_pair.x, trackAfter.scaled_pair.x, 0.5f) &&
              track.current_pair.x != eased,
          "screens: the track is drawn halfway from its place before the logic frame");
    x2_StepShownTake();
    x2_StepDrawRun = 1;
    x2_StepShownPut(0.75f);
    x2_fontTrackEase(&track);
    check(track.current_pair.x == x2_StepShownBetween(trackBefore.current_pair.x, eased, 0.75f),
          "screens: a draw run's ease writes the place shown and moves nothing");
    x2_StepShownTake();
    x2_StepDrawRun = 0;
    check(track.current_pair.x == eased, "screens: the track's logic frame place after a draw run");
    x2_StepLoopLeave();

    /* The original rate. */
    zstep_set_rates(30000, 30000);
    x2_xglStepLoopWhole(0);
    x2_xglStepRound();
    check(x2_StepLoopFrameBegin() == 1 && !x2_StepShownNoting(), "screens: the original rate notes nothing");
    eased = track.current_pair.x;
    x2_fontTrackEase(&track);
    x2_StepShownPut(0.5f);
    check(track.current_pair.x > eased && !x2_StepShownIn(), "screens: the original rate draws the logic frame's place");
    x2_StepLoopLeave();
}

/* The draws of a screen that advances by pieces: the logic frame's picture runs them once, for real, with the values
 * shown in; at the original rate the render step runs them whole with the logic frame's values. */
static int screen_draws;
static int screen_draw_runs;

static void screen_draw(void) {
    screen_draws++;
    if (x2_StepDrawRun) {
        screen_draw_runs++;
    }
}

void x2_buffer_reset(void);

static void test_screen_draws(void) {
    x2_buffer_reset();
    zstep_set_rates(30000, 120000);
    x2_xglStepLoopWhole(0);
    next_tick();
    x2_StepLoopFrameBegin();
    screen_draws = screen_draw_runs = 0;
    x2_xglCallbackQueueAdd(screen_draw);
    x2_StepLoopShownForPicture();
    check(screen_draws == 0 && x2_StepShownIn(), "screens: the logic frame's picture puts the values shown in");
    x2_xglCallbackQueueRun();
    check(screen_draws == 1 && screen_draw_runs == 0, "screens: the logic frame's picture runs the draws once, for real");
    x2_StepLoopLeave();
    zstep_set_rates(30000, 30000);
    x2_xglStepLoopWhole(0);
    x2_xglStepRound();
    x2_StepLoopFrameBegin();
    screen_draws = screen_draw_runs = 0;
    x2_xglCallbackQueueAdd(screen_draw);
    x2_StepLoopShownForPicture();
    x2_xglCallbackQueueRun();
    check(screen_draws == 1 && screen_draw_runs == 0 && !x2_StepShownIn(), "screens: the original rate draws once, whole");
    x2_StepLoopLeave();
}

static void test_message_slots(void) {
    static MsgSlot slot;

    memset(&slot, 0, sizeof(slot));
    slot.flags = MSG_SLOT_ACTIVE | MSG_SLOT_OPENING;
    slot.slot_type = MSG_SLOT_TYPE_TIMECODE;
    slot.open_counter = 2;
    zstep_set_rates(30000, 120000);
    x2_xglStepLoopWhole(0);
    next_tick();
    x2_xglStepPictureBegin();
    x2_msgSlotRun(&slot);
    check(slot.open_counter == 3, "messages: the update runs in the logic frame's flush");
    next_tick();
    x2_xglStepPictureBegin();
    x2_StepShown = 0.25f;
    x2_msgSlotRun(&slot);
    x2_StepShown = 1.0f;
    check(slot.open_counter == 4, "messages: the logic frame's counter after its picture");
    check(fabsf(x2_msgSlotOpenScale(&slot) - 0.32f) < 1e-6f, "messages: outside a draw the scale is the logic frame's");
    message_picture(&slot, 0.5f);
    check(slot.open_counter == 4 && slot.flags == (MSG_SLOT_ACTIVE | MSG_SLOT_OPENING),
          "messages: a draw run gives the slot back as the logic frame left it");
    zstep_set_rates(30000, 30000);
    x2_xglStepLoopWhole(0);
}

int main(void) {
    x2_xglRenderVSyncInterval = 2;
    test_equal_rates();
    test_four_times();
    test_no_multiple();
    test_whole_loops();
    test_measured();
    test_finish();
    test_draw_run_frame_settings();
    test_draw_run_random();
    test_draw_run_records();
    test_slot_records();
    test_cameras_between();
    test_cameras_picture_width();
    test_actor_forms();
    test_actor_poses();
    test_map_object_forms();
    test_effect_values();
    test_event_tracks();
    test_effect_objects();
    test_effect_object_values();
    test_interface_objects();
    test_message_slots();
    test_screen_values();
    test_screen_draws();
    test_screen_filters();
    test_pacing();
    if (failures) {
        printf("%d failures\n", failures);
        return 1;
    }
    printf("ok\n");
    return 0;
}
