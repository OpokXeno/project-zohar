/* The display options and their application in a session. */
#include "display.h"

#include "zohar/za_dev.h"
#include "zohar/zlog.h"
#include "zohar/zr_scene.h"
#include "zohar/zrt.h"
#include "zohar/zstep.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

const char *const kDisplayBackends[5] = {"default", "vulkan", "opengl", "metal", "dx12"};

namespace {

const char *const kWindowModes[] = {"windowed", "borderless", "exclusive"};
const char *const kVsyncModes[] = {"off", "on", "adaptive"};
const char *const kFieldRates[] = {"console", "60"};
const char *const kFrameRates[] = {"30", "60", "75", "90", "120", "144", "165", "180", "200", "240", "display", "unlimited"};
/* Frames per second of the numbered values of video.frame_rate. */
const int kFrameRateValues[] = {30, 60, 75, 90, 120, 144, 165, 180, 200, 240};
static_assert(sizeof(kFrameRates) / sizeof(kFrameRates[0]) == DISPLAY_FRAME_RATE_COUNT, "one name per value");
const char *const kScaleModes[] = {"fit", "integer", "square-pixels", "stretch"};
const char *const kIntegerAspects[] = {"4:3", "square", "640x448", "whole-pair"};
/* The shapes of video.aspect and their proportions. 21:9 is the 64:27 of the displays sold under
 * that name. */
const char *const kPictureAspects[] = {"4:3", "16:10", "16:9", "21:9", "32:9"};
const int kPictureAspectX[] = {4, 16, 16, 64, 32};
const int kPictureAspectY[] = {3, 10, 9, 27, 9};
const char *const kInterfaceWidths[] = {"16:9", "picture"};
const char *const kFilters[] = {"nearest", "linear", "sharp"};
const char *const kLineBlends[] = {"game", "off", "on"};
const char *const kVertexStages[] = {"precise", "fast", "very_fast", "compare"};
const char *const kLightingModes[] = {"vertex", "pixel"};

const char *const kShadowModes[] = {"original", "dynamic"};
const char *const kShadowQualities[] = {"low", "medium", "high"};
/* The shadow map's texels along a side for each value of video.shadow_quality. */
const int kShadowSizes[] = {1024, 2048, 4096};
static_assert(sizeof(kShadowModes) / sizeof(kShadowModes[0]) == ZR_SHADOWS_COUNT, "one name per mode");
static_assert(sizeof(kShadowQualities) / sizeof(kShadowQualities[0]) == sizeof(kShadowSizes) / sizeof(kShadowSizes[0]),
              "one size per value");
const char *const kResolutions[] = {"240p", "original", "480p", "720p", "1080p", "1440p", "4k", "window"};
static_assert(sizeof(kResolutions) / sizeof(kResolutions[0]) == DISPLAY_RESOLUTION_COUNT, "one name per value");
/* The lines of each value of video.resolution: 0 for the original, -1 for the window. */
const int kResolutionLines[DISPLAY_RESOLUTION_COUNT] = {240, 0, 480, 720, 1080, 1440, 2160, -1};
static_assert(sizeof(kVertexStages) / sizeof(kVertexStages[0]) == ZR_VERTEX_STAGE_COUNT, "one name per stage");
static_assert(sizeof(kLightingModes) / sizeof(kLightingModes[0]) == ZR_LIGHTING_COUNT, "one name per mode");


/* The session's stage differs from the chosen one (display_vertex_stage_replaced). */
bool vertex_stage_replaced = false;

/* The rate of NTSC fields: 60000/1001 per second, a period of 1001/60 milliseconds. */
const int kNtscMillihertz = 59940;

ZcfgOption *describe(ZcfgOption *o, const char *text) {
    zcfg_set_description(o, text);
    return o;
}

} // namespace

void display_register_options(ZcfgRegistry *r, DisplayOptions *o) {
    ZcfgMeta now = {nullptr, ZCFG_APPLY_NOW};
    ZcfgMeta restart = {nullptr, ZCFG_APPLY_RESTART};
    now.description_key = "settings.video.window_mode";
    o->window_mode = describe(
        zcfg_register_enum(r, "video.window_mode", ZP_WINDOWED, kWindowModes, 3, &now),
        "How the game's window is shown. windowed: a window of the size and at the place it had last. borderless: "
        "the whole of the chosen display without a mode change. exclusive: the chosen display alone, in the mode of "
        "video.exclusive_resolution, where the system offers it (Windows and X11); elsewhere borderless. F11 cycles "
        "through them.");
    now.description_key = "settings.video.window_width";
    o->window_width = describe(zcfg_register_int(r, "video.window_width", 1280, 320, 16384, &now),
                               "Width of the window in the windowed mode, in window units. Kept at exit.");
    now.description_key = "settings.video.window_height";
    o->window_height = describe(zcfg_register_int(r, "video.window_height", 960, 240, 16384, &now),
                                "Height of the window in the windowed mode, in window units. Kept at exit.");
    now.description_key = "settings.video.window_x";
    o->window_x = describe(zcfg_register_int(r, "video.window_x", DISPLAY_CENTERED, -32768, 32767, &now),
                           "Left edge of the window in the windowed mode, in desktop coordinates. Kept at exit. "
                           "-32768 places the window at the centre of its display, as does a place on no display.");
    now.description_key = "settings.video.window_y";
    o->window_y = describe(zcfg_register_int(r, "video.window_y", DISPLAY_CENTERED, -32768, 32767, &now),
                           "Top edge of the window in the windowed mode, as video.window_x.");
    now.description_key = "settings.video.display";
    o->display = describe(zcfg_register_int(r, "video.display", -1, -1, 63, &now),
                          "The display for the full screen modes and for a new window, by its number in the "
                          "system's list (0 is the first). -1 for the primary display.");
    now.description_key = "settings.video.display_name";
    o->display_name = describe(zcfg_register_string(r, "video.display_name", "", &now),
                               "The name of the chosen display. When a display has this name it is used, whatever its "
                               "number, so that the choice survives displays being added or removed.");
    now.description_key = "settings.video.exclusive_resolution";
    o->exclusive_resolution =
        describe(zcfg_register_string(r, "video.exclusive_resolution", "desktop", &now),
                 "The display mode of the exclusive mode: desktop, or WIDTHxHEIGHT, or WIDTHxHEIGHT@HERTZ such as "
                 "1920x1080@59.94. The closest mode the display has is taken.");
    restart.description_key = "settings.video.backend";
    o->backend = describe(zcfg_register_enum(r, "video.backend", 0, kDisplayBackends, 5, &restart),
                          "The graphics interface. default lets the graphics library choose. Read at start.");
    now.description_key = "settings.video.vsync";
    o->vsync = describe(
        zcfg_register_enum(r, "video.vsync", ZR_VSYNC_ON, kVsyncModes, 3, &now),
        "Waiting for the display's refresh before a new picture is shown. on: no tearing, as on the console. off: "
        "shown at once, the picture may tear (falls back to a tear-free queue without waiting, then to on, where the "
        "graphics driver lacks it). adaptive: waits, but shows a late picture at once (falls back to on). The game's "
        "speed does not depend on this choice.");
    now.description_key = "settings.video.frame_limiter";
    o->frame_limiter = describe(
        zcfg_register_bool(r, "video.frame_limiter", true, &now),
        "At most one new picture per display field of the game, on a schedule against the clock that does not "
        "drift, as the console could not show more. The game itself always runs at its own rate, paced by its frame "
        "clock: this keeps the pictures evenly spaced when the display does not wait (vsync off, or a display much "
        "faster than the game). false shows each picture as soon as it is drawn.");
    now.description_key = "settings.video.frame_rate";
    o->frame_rate = describe(
        zcfg_register_enum(r, "video.frame_rate", DISPLAY_FRAME_RATE_ORIGINAL, kFrameRates, DISPLAY_FRAME_RATE_COUNT,
                           &now),
        "Frames per second. 30: the original's rate, one picture per step of the game. A higher value makes the game "
        "itself advance in smaller steps, so every picture is a real one: motion, animation and the camera are "
        "worked out for each picture, not blended from two others. display: the refresh rate of the display. "
        "unlimited: as many as the machine draws. Parts of the game that are not adapted yet keep moving 30 times "
        "per second, and movies always keep their own rate.");
    now.description_key = "settings.video.field_rate";
    o->field_rate = describe(
        zcfg_register_enum(r, "video.field_rate", DISPLAY_RATE_CONSOLE, kFieldRates, 2, &now),
        "The rate the game, its sound and its pictures run at. console: the console's NTSC rate of 59.94 fields "
        "(29.97 game frames) per second, the original timing and pitch; on a 60 Hz display with vsync one picture is "
        "shown a refresh longer about every 17 seconds. 60: exactly 60 fields (30 game frames) per second, evenly "
        "paced on a 60 Hz display, with game and sound 0.1% faster (a pitch 1.7 cents higher, as on a 60 Hz "
        "television). For data of another region it is the console's rate rounded to whole fields.");
    now.description_key = "settings.video.scale";
    o->scale = describe(zcfg_register_enum(r, "video.scale", ZR_SCALE_FIT, kScaleModes, 4, &now),
                        "How the 512 x 448 picture, meant for a 4:3 display, fills the window. fit: the largest 4:3 "
                        "picture, as a television showed it. integer: whole factors only, in the proportions of "
                        "video.integer_aspect. square-pixels: integer with square pixels. stretch: the whole window. "
                        "The rest of the window is black.");
    now.description_key = "settings.video.integer_aspect";
    o->integer_aspect = describe(
        zcfg_register_enum(r, "video.integer_aspect", ZR_ASPECT_4_3, kIntegerAspects, 4, &now),
        "Proportions of the integer scale. 4:3: a whole vertical factor and the width of a 4:3 picture (best with "
        "the sharp filter). square: one whole factor both ways, square pixels, an 8:7 picture. 640x448: the picture "
        "taken as 640 x 448 first, then one whole factor. whole-pair: whole factors in each direction nearest to "
        "640 x 448 proportions, so every pixel is a block of whole size. A window too small for a factor of 1 gets "
        "the fit picture.");
    restart.description_key = "settings.video.aspect";
    o->aspect = describe(
        zcfg_register_enum(r, "video.aspect", 0, kPictureAspects, 5, &restart),
        "The shape of the game's picture. 4:3: the original picture. 16:10, 16:9, 21:9, 32:9: a wider picture "
        "with the same lines: the scene shows more to its sides and nothing is stretched. The interface is laid "
        "out for the wider picture, and movies and still pictures keep their own shape in the middle. A window "
        "of another shape gets black bars. Applies when the game is started again.");
    now.description_key = "settings.video.interface_width";
    o->interface_width = describe(
        zcfg_register_enum(r, "video.interface_width", 0, kInterfaceWidths, 2, &now),
        "Where the interface's edge elements lie in a picture wider than 16:9. 16:9: within the middle 16:9 of "
        "the picture. picture: at the picture's own edges. Applies at the next frame.");
    now.description_key = "settings.video.filter";
    o->filter = describe(zcfg_register_enum(r, "video.filter", ZR_PRESENT_NEAREST, kFilters, 3, &now),
                         "How the picture is resampled to its size in the window. linear: smooth, near the softness "
                         "of a television. nearest: hard pixel blocks, uneven in width at factors that are not whole. "
                         "sharp: enlarged by the largest whole factor as nearest does, then the rest of the way "
                         "linearly, so pixels stay crisp without shimmer or blur.");
    now.description_key = "settings.video.line_blend";
    o->line_blend = describe(
        zcfg_register_enum(r, "video.line_blend", ZR_LINE_BLEND_OFF, kLineBlends, 3, &now),
        "The console's blend of its two display circuits, which shows each line mixed half and half with the line "
        "below to calm the flicker of the interlaced picture. game: as the game sets it, which is on in most scenes. "
        "off: never, the sharper picture of the game's drawing alone. on: always.");
    now.description_key = "settings.video.pause_unfocused";
    o->pause_unfocused =
        describe(zcfg_register_bool(r, "video.pause_unfocused", true, &now),
                 "When the game's window loses the focus, the game pauses until the window has it again: no game "
                 "frame, no new picture and no sound. false: the game goes on in the background.");
    now.description_key = "settings.video.vertex_stage";
    o->vertex_stage = describe(
        zcfg_register_enum(r, "video.vertex_stage", ZR_VERTEX_STAGE_FAST, kVertexStages, ZR_VERTEX_STAGE_COUNT,
                           &now),
        "Where the corners of the 3D models are worked out each frame. precise: by the processor, exactly as the "
        "original does; the reference, and the safe choice. fast: by the graphics card, with the processor's own "
        "arithmetic, so the picture is exactly the same while the processor does less and less data goes to the "
        "card every frame; the best choice unless the graphics card is very weak. very fast: by the graphics card "
        "with its own arithmetic, lighter still for weak and built-in graphics; a few pixels may differ by a shade "
        "and small decals on the floor may sparkle faintly for a frame. A graphics card that cannot do it leaves "
        "the work to the processor, and this page says so. Applies at the next frame.");
    now.description_key = "settings.video.lighting";
    o->lighting = describe(
        zcfg_register_enum(r, "video.lighting", ZR_LIGHTING_VERTEX, kLightingModes, ZR_LIGHTING_COUNT, &now),
        "Where the light on the characters and objects is worked out. vertex: at the corners of the models, "
        "with the colors blended across each triangle, exactly as the original. pixel: at every pixel, with the "
        "same lights and the same formulas: rounder shading and highlights on models with few corners, a "
        "little brighter between the corners of curved surfaces. The places and rooms keep their own painted "
        "light in both. With the OpenGL graphics interface the light stays at the corners. Applies at the next "
        "frame.");
    now.description_key = "settings.video.shadows";
    o->shadows = describe(
        zcfg_register_enum(r, "video.shadows", ZR_SHADOWS_ORIGINAL, kShadowModes, ZR_SHADOWS_COUNT, &now),
        "The shadows of characters and objects. original: the original's own shadows (a circle, a flattened "
        "model or a silhouette under the characters), exactly as the original. dynamic: an experiment, shadows "
        "cast from the shapes of the characters and objects along the scene's main light onto the places and "
        "onto each other, in place of the original's, worked out at every pixel. Every shadow is as dark as the "
        "others, as dark as the original's shadows of the main characters in the story scenes, and darkens what "
        "it falls on by the same share everywhere. The places cast no shadows, since their painted light already "
        "holds them, and nothing casts a shadow on itself. Works with both values of video.lighting. With the OpenGL graphics interface "
        "the shadows stay the original's. Applies at the next frame.");
    now.description_key = "settings.video.shadow_quality";
    o->shadow_quality = describe(
        zcfg_register_enum(r, "video.shadow_quality", 1, kShadowQualities,
                           static_cast<int>(sizeof(kShadowQualities) / sizeof(kShadowQualities[0])), &now),
        "With video.shadows dynamic: the detail of the shadows, the size of the picture of the scene seen from "
        "the light (low 1024, medium 2048, high 4096 points along a side). Higher is sharper and takes more video "
        "memory. Applies at the next frame.");
    now.description_key = "settings.video.shadow_strength";
    o->shadow_strength = describe(
        zcfg_register_float(r, "video.shadow_strength", 1.0f, 0.0f, 2.0f, &now),
        "With video.shadows dynamic: how dark the shadows are. 1 is the default, as dark as the original's shadows "
        "of the main characters in the story scenes, 0 none, 2 twice as dark. Applies at the next frame.");
    now.description_key = "settings.video.shadow_softness";
    o->shadow_softness = describe(
        zcfg_register_float(r, "video.shadow_softness", 1.0f, 0.0f, 2.0f, &now),
        "With video.shadows dynamic: how soft the edges of the shadows are, 0 sharp, 1 the default, 2 twice as "
        "wide. The width is the same at every value of video.shadow_quality. Applies at the next frame.");
    now.description_key = "settings.video.resolution";
    o->resolution = describe(
        zcfg_register_enum(r, "video.resolution", DISPLAY_RESOLUTION_ORIGINAL, kResolutions, DISPLAY_RESOLUTION_COUNT,
                           &now),
        "The internal resolution: how many pixels the game's picture is drawn with. original: the console's 512 x 448, "
        "exactly as the original. 240p to 4k: that many lines and the width of a 4:3 picture with square pixels "
        "(240p 320 x 240, 480p 640 x 480, 720p 960 x 720, 1080p 1440 x 1080, 1440p 1920 x 1440, 4k 2880 x 2160). "
        "window: one pixel for each pixel of the picture's place in the window, following the window's size. The "
        "models, effects and text are drawn at that size, not enlarged: edges get finer, textures keep their own "
        "detail. The picture is then fitted to the window by video.scale and video.filter (not needed with window). "
        "Higher sizes need more of the graphics card; a size it cannot make falls back to the original and the log "
        "says so. Applies at the next frame.");
}

void display_resolution_size(int value, int *width, int *height) {
    *width = *height = ZR_RESOLUTION_ORIGINAL;
    if (value < 0 || value >= DISPLAY_RESOLUTION_COUNT)
        return;
    const int lines = kResolutionLines[value];
    if (lines < 0)
        *width = *height = ZR_RESOLUTION_WINDOW;
    else if (lines > 0)
        zr_resolution_for_lines(lines, width, height);
}

bool display_parse_resolution(const char *text, int *width, int *height, int *refresh_millihertz) {
    *width = *height = *refresh_millihertz = 0;
    if (!text || !std::strcmp(text, "desktop") || !text[0])
        return text != nullptr;
    char *end = nullptr;
    long w = std::strtol(text, &end, 10);
    if (end == text || (*end != 'x' && *end != 'X'))
        return false;
    const char *rest = end + 1;
    long h = std::strtol(rest, &end, 10);
    if (end == rest || w < 1 || h < 1 || w > 16384 || h > 16384)
        return false;
    double hz = 0.0;
    if (*end == '@') {
        rest = end + 1;
        hz = std::strtod(rest, &end);
        if (end == rest || hz <= 0.0 || hz > 1000.0)
            return false;
    }
    if (*end != '\0')
        return false;
    *width = static_cast<int>(w);
    *height = static_cast<int>(h);
    *refresh_millihertz = static_cast<int>(std::lround(hz * 1000.0));
    return true;
}

void display_field_period(int field_rate_millihertz, int rate, uint64_t *num, uint64_t *den) {
    if (field_rate_millihertz <= 0)
        field_rate_millihertz = kNtscMillihertz;
    if (rate == DISPLAY_RATE_WHOLE) {
        uint64_t whole = static_cast<uint64_t>((field_rate_millihertz + 500) / 1000);
        *num = 1000000000ull;
        *den = whole > 0 ? whole : 1;
    } else if (field_rate_millihertz == kNtscMillihertz) {
        *num = 1001000000ull; /* 1001/60000 s = 1001000000/60 ns */
        *den = 60;
    } else {
        *num = 1000000000000ull;
        *den = static_cast<uint64_t>(field_rate_millihertz);
    }
}

void display_window_desc(const DisplayOptions &o, ZpWindowDesc *desc) {
    desc->width = zcfg_get_int(o.window_width);
    desc->height = zcfg_get_int(o.window_height);
    desc->mode = zcfg_get_int(o.window_mode);
    int display = zp_display_find(zcfg_get_string(o.display_name));
    desc->display = display >= 0 ? display : zcfg_get_int(o.display);
    int x = zcfg_get_int(o.window_x), y = zcfg_get_int(o.window_y);
    desc->positioned = x != DISPLAY_CENTERED && y != DISPLAY_CENTERED;
    desc->x = desc->positioned ? x : 0;
    desc->y = desc->positioned ? y : 0;
}

/* The value of video.aspect that the running session took, -1 before it has. */
static int sSessionShape = -1;

ZrPresentOptions display_present_options(const DisplayOptions &o, int field_rate_millihertz, bool step) {
    ZrPresentOptions p = {};
    p.scale_mode = zcfg_get_int(o.scale);
    p.filter = zcfg_get_int(o.filter);
    p.vsync = step ? ZR_VSYNC_OFF : zcfg_get_int(o.vsync);
    p.integer_aspect = zcfg_get_int(o.integer_aspect);
    p.line_blend = zcfg_get_int(o.line_blend);
    if (o.aspect) {
        /* The game lays its cameras and its picture out for the shape once, at its start. */
        if (sSessionShape < 0)
            sSessionShape = zcfg_get_int(o.aspect);
        const int shape = sSessionShape;
        if (shape > 0 && shape < 5)
            p.picture_width = zr_picture_width_for(kPictureAspectX[shape], kPictureAspectY[shape]);
    }
    if (o.interface_width && zcfg_get_int(o.interface_width) == 0)
        p.interface_width = zr_picture_width_for(16, 9);
    if (!step && zcfg_get_bool(o.frame_limiter))
        display_field_period(field_rate_millihertz, zcfg_get_int(o.field_rate), &p.limit_period_num,
                             &p.limit_period_den);
    return p;
}

int display_apply_overrides(ZcfgRegistry *r, const std::vector<std::string> &pairs, DisplayOverrides *out, int log) {
    int failed = 0;
    for (const std::string &pair : pairs) {
        size_t eq = pair.find('=');
        ZcfgOption *option = eq == std::string::npos ? nullptr : zcfg_find(r, pair.substr(0, eq).c_str());
        if (!option) {
            zlog_write(log, ZLOG_WARN, "no setting '%s'", pair.substr(0, eq).c_str());
            failed++;
            continue;
        }
        /* The value before, as text that zcfg_set_from_text takes back. */
        std::string before;
        switch (zcfg_type(option)) {
        case ZCFG_BOOL: before = zcfg_get_bool(option) ? "true" : "false"; break;
        case ZCFG_ENUM: before = zcfg_enum_name(option, zcfg_get_int(option)); break;
        case ZCFG_STRING: before = zcfg_get_string(option); break;
        case ZCFG_FLOAT: {
            char text[64];
            std::snprintf(text, sizeof(text), "%.9g", static_cast<double>(zcfg_get_float(option)));
            before = text;
            break;
        }
        default: before = std::to_string(zcfg_get_int(option)); break;
        }
        if (zcfg_set_from_text(option, pair.c_str() + eq + 1) != Z_OK) {
            zlog_write(log, ZLOG_WARN, "the setting %s cannot take the value '%s'", zcfg_key(option),
                       pair.c_str() + eq + 1);
            failed++;
            continue;
        }
        out->entries.push_back({option, before});
    }
    /* A file written during the run keeps the values from before, those of an option's first
     * entry when it was given twice (zcfg_hold_for_run). */
    for (size_t i = 0; i < out->entries.size(); i++) {
        bool first = true;
        for (size_t j = 0; j < i; j++)
            first = first && out->entries[j].option != out->entries[i].option;
        if (first)
            zcfg_hold_for_run(out->entries[i].option, out->entries[i].before.c_str());
    }
    return failed;
}

void display_restore_overrides(DisplayOverrides *o) {
    /* An option still held gets its value from before, that of its first entry. One that was
     * changed during the run (in the settings page) keeps the change. */
    for (size_t i = 0; i < o->entries.size(); i++) {
        bool first = true;
        for (size_t j = 0; j < i; j++)
            first = first && o->entries[j].option != o->entries[i].option;
        if (first && zcfg_held_for_run(o->entries[i].option)) {
            zcfg_set_from_text(o->entries[i].option, o->entries[i].before.c_str());
            /* The value from before can be the run's own value, which changes nothing. */
            zcfg_release_hold(o->entries[i].option);
        }
    }
    o->entries.clear();
}

struct DisplayRuntime {
    DisplayOptions options;
    ZpWindow *window = nullptr;
    ZrContext *render = nullptr;
    int field_rate_millihertz = 0;
    int fields_per_frame = 2;
    bool step = false;
    int log = 0;
    bool applying_window = false; /* the window mode is being set: its own change is not applied again */
    bool stopped = false;
};

namespace {

void apply_present(void *user) {
    DisplayRuntime *d = static_cast<DisplayRuntime *>(user);
    if (d->stopped)
        return;
    ZrPresentOptions p = display_present_options(d->options, d->field_rate_millihertz, d->step);
    /* The limiter spaces the pictures of a higher frame rate by that rate's period, and leaves a
     * rate without limit alone. */
    if (p.limit_period_den != 0 && zstep_active()) {
        p.limit_period_num *= static_cast<uint64_t>(d->fields_per_frame) * zstep_logic_millihertz();
        p.limit_period_den *= zstep_picture_millihertz();
    }
    if (zstep_measured())
        p.limit_period_num = p.limit_period_den = 0;
    zr_context_set_present(d->render, &p);
}

/* video.frame_rate: the rates of the step service. The game's logic rate is its field rate over
 * its fields per frame, the same whichever field rate runs, so a numbered value keeps its
 * proportion to it: 60 is twice the logic rate. */
void apply_frame_rate(void *user) {
    DisplayRuntime *d = static_cast<DisplayRuntime *>(user);
    if (d->stopped)
        return;
    const int choice = d->options.frame_rate ? zcfg_get_int(d->options.frame_rate) : DISPLAY_FRAME_RATE_ORIGINAL;
    const int field_rate = d->field_rate_millihertz > 0 ? d->field_rate_millihertz : kNtscMillihertz;
    const uint32_t nominal = static_cast<uint32_t>((field_rate + 500) / 1000 * 1000 / d->fields_per_frame);
    uint32_t logic = nominal, picture = nominal;
    bool measured = false;
    if (choice == DISPLAY_FRAME_RATE_UNLIMITED && !d->step) {
        measured = true;
    } else if (choice == DISPLAY_FRAME_RATE_DISPLAY && !d->step) {
        ZpDisplayInfo displays[16];
        const int count = zp_display_list(displays, 16);
        const int index = d->window ? zp_window_display(d->window) : 0;
        const int refresh = index >= 0 && index < count ? displays[index].refresh_millihertz : 0;
        /* The logic rate that runs: the field rate chosen, over the fields per frame. */
        uint64_t num = 0, den = 0;
        display_field_period(d->field_rate_millihertz, zcfg_get_int(d->options.field_rate), &num, &den);
        logic = static_cast<uint32_t>(1000000000000ull * den / num / static_cast<uint64_t>(d->fields_per_frame));
        picture = refresh > 0 ? static_cast<uint32_t>(refresh) : logic;
        /* A refresh rate within half a percent of a whole multiple of the logic rate is that
         * multiple: the pictures then fall on the logic frames exactly. */
        const uint32_t multiple = (picture + logic / 2) / logic;
        const uint32_t exact = multiple * logic;
        const uint32_t off = picture > exact ? picture - exact : exact - picture;
        if (multiple >= 1 && static_cast<uint64_t>(off) * 200 <= exact) {
            logic = 1;
            picture = multiple;
        }
    } else if (choice > DISPLAY_FRAME_RATE_ORIGINAL && choice < DISPLAY_FRAME_RATE_DISPLAY) {
        picture = static_cast<uint32_t>(kFrameRateValues[choice]) * 1000;
    }
    zstep_set_rates(logic, picture);
    zstep_set_measured(measured);
    zlog_write(d->log, ZLOG_INFO, "frame rate %s: %s", zcfg_enum_name(d->options.frame_rate, choice),
               measured ? "no limit" : zstep_active() ? "frames shorter than the game's logic frames" : "the game's own");
    apply_present(user);
}

void apply_rate(void *user) {
    DisplayRuntime *d = static_cast<DisplayRuntime *>(user);
    if (d->stopped)
        return;
    if (!d->step) {
        /* The clock and the sound move together: the sound plays faster by the ratio of the
         * console's period to the chosen one. */
        uint64_t num = 0, den = 0, console_num = 0, console_den = 0;
        int rate = zcfg_get_int(d->options.field_rate);
        display_field_period(d->field_rate_millihertz, rate, &num, &den);
        display_field_period(d->field_rate_millihertz, DISPLAY_RATE_CONSOLE, &console_num, &console_den);
        zrt_clock_set_field_period_ns((num + den / 2) / den);
        double ratio = (static_cast<double>(console_num) / static_cast<double>(console_den)) /
                       (static_cast<double>(num) / static_cast<double>(den));
        za_dev_set_rate(ratio);
        zlog_write(d->log, ZLOG_INFO, "field rate %s: %.5f fields per second, sound at %.5f times",
                   zcfg_enum_name(d->options.field_rate, rate),
                   1e9 * static_cast<double>(den) / static_cast<double>(num), ratio);
    }
    apply_present(user); /* the limiter follows the field period */
}

void apply_vertex_stage(void *user) {
    DisplayRuntime *d = static_cast<DisplayRuntime *>(user);
    if (d->stopped || !d->options.vertex_stage)
        return;
    const int asked = zcfg_get_int(d->options.vertex_stage);
    /* The comparison of the native variant is a developer's switch of the environment. */
    const char *native = std::getenv("ZOHAR_VERTEX_STAGE_COMPARE_NATIVE");
    const int use = zr_scene_set_vertex_stage(d->render, asked, native && native[0] == '1');
    vertex_stage_replaced = use != asked;
    zlog_write(d->log, ZLOG_INFO, "vertex stage %s%s%s", zcfg_enum_name(d->options.vertex_stage, use),
               use != asked ? ", in place of " : "", use != asked ? zcfg_enum_name(d->options.vertex_stage, asked) : "");
}

void apply_lighting(void *user) {
    DisplayRuntime *d = static_cast<DisplayRuntime *>(user);
    if (d->stopped || !d->options.lighting)
        return;
    const int asked = zcfg_get_int(d->options.lighting);
    const int use = zr_scene_set_lighting(d->render, asked);
    zlog_write(d->log, ZLOG_INFO, "lighting %s%s%s", zcfg_enum_name(d->options.lighting, use),
               use != asked ? ", in place of " : "", use != asked ? zcfg_enum_name(d->options.lighting, asked) : "");
}


void apply_shadows(void *user) {
    DisplayRuntime *d = static_cast<DisplayRuntime *>(user);
    if (d->stopped || !d->options.shadows)
        return;
    if (d->options.shadow_quality)
        zr_scene_set_shadow_size(d->render, kShadowSizes[zcfg_get_int(d->options.shadow_quality)]);
    if (d->options.shadow_strength)
        zr_scene_set_shadow_strength(d->render, zcfg_get_float(d->options.shadow_strength));
    if (d->options.shadow_softness)
        zr_scene_set_shadow_softness(d->render, zcfg_get_float(d->options.shadow_softness));
    const int asked = zcfg_get_int(d->options.shadows);
    const int use = zr_scene_set_shadows(d->render, asked);
    zlog_write(d->log, ZLOG_INFO, "shadows %s%s%s", zcfg_enum_name(d->options.shadows, use),
               use != asked ? ", in place of " : "", use != asked ? zcfg_enum_name(d->options.shadows, asked) : "");
}

void apply_resolution(void *user) {
    DisplayRuntime *d = static_cast<DisplayRuntime *>(user);
    if (d->stopped || !d->options.resolution)
        return;
    const int value = zcfg_get_int(d->options.resolution);
    int width = 0, height = 0;
    display_resolution_size(value, &width, &height);
    zr_context_set_resolution(d->render, width, height);
    if (width > 0)
        zlog_write(d->log, ZLOG_INFO, "internal resolution %s: %d x %d", zcfg_enum_name(d->options.resolution, value),
                   width, height);
    else
        zlog_write(d->log, ZLOG_INFO, "internal resolution %s", zcfg_enum_name(d->options.resolution, value));
}

void apply_window(void *user) {
    DisplayRuntime *d = static_cast<DisplayRuntime *>(user);
    if (d->stopped || d->applying_window)
        return;
    d->applying_window = true;
    int width = 0, height = 0, refresh = 0;
    const char *resolution = zcfg_get_string(d->options.exclusive_resolution);
    if (!display_parse_resolution(resolution, &width, &height, &refresh))
        zlog_write(d->log, ZLOG_WARN, "the exclusive resolution '%s' is not WIDTHxHEIGHT[@HZ], the desktop's is used",
                   resolution);
    int asked = zcfg_get_int(d->options.window_mode);
    int display = zp_display_find(zcfg_get_string(d->options.display_name));
    if (display < 0)
        display = zcfg_get_int(d->options.display);
    int set = zp_window_set_mode(d->window, asked, display, width, height, refresh);
    if (set != asked)
        zlog_write(d->log, ZLOG_INFO, "window mode asked %s, set %s", kWindowModes[asked], kWindowModes[set]);
    else
        zlog_write(d->log, ZLOG_INFO, "window mode %s", kWindowModes[set]);
    /* The mode the system gave is what the file keeps: a refused exclusive mode stays borderless. */
    zcfg_set_int(d->options.window_mode, set);
    d->applying_window = false;
}

} // namespace

DisplayRuntime *display_start(const DisplayOptions &o, ZpWindow *window, ZrContext *render, int field_rate_millihertz,
                              int fields_per_frame, bool step, int log) {
    DisplayRuntime *d = new DisplayRuntime();
    d->options = o;
    d->window = window;
    d->render = render;
    d->field_rate_millihertz = field_rate_millihertz;
    d->fields_per_frame = fields_per_frame > 0 ? fields_per_frame : 2;
    d->step = step;
    d->log = log;
    sSessionShape = -1;
    for (ZcfgOption *option :
         {o.vsync, o.frame_limiter, o.scale, o.integer_aspect, o.filter, o.line_blend, o.aspect, o.interface_width})
        zcfg_on_change(option, apply_present, d);
    zcfg_on_change(o.field_rate, apply_rate, d);
    if (o.frame_rate) {
        zcfg_on_change(o.frame_rate, apply_frame_rate, d);
        zcfg_on_change(o.field_rate, apply_frame_rate, d);
        apply_frame_rate(d);
    }
    if (o.vertex_stage) {
        zcfg_on_change(o.vertex_stage, apply_vertex_stage, d);
        apply_vertex_stage(d);
    }
    if (o.resolution) {
        zcfg_on_change(o.resolution, apply_resolution, d);
        apply_resolution(d);
    }
    if (o.lighting) {
        zcfg_on_change(o.lighting, apply_lighting, d);
        apply_lighting(d);
    }

    if (o.shadows) {
        for (ZcfgOption *option : {o.shadows, o.shadow_quality, o.shadow_strength, o.shadow_softness})
            if (option)
                zcfg_on_change(option, apply_shadows, d);
        apply_shadows(d);
    }
    for (ZcfgOption *option : {o.window_mode, o.display, o.display_name, o.exclusive_resolution})
        zcfg_on_change(option, apply_window, d);
    apply_rate(d); /* and the present options */
    return d;
}

void display_stop(DisplayRuntime *d) {
    if (!d)
        return;
    int x = 0, y = 0, width = 0, height = 0;
    zp_window_windowed_rect(d->window, &x, &y, &width, &height);
    d->stopped = true;
    if (width > 0 && height > 0) {
        zcfg_set_int(d->options.window_width, width);
        zcfg_set_int(d->options.window_height, height);
    }
    /* A place that the system did not report (Wayland gives none) stays as it was. */
    if (x != 0 || y != 0) {
        zcfg_set_int(d->options.window_x, x);
        zcfg_set_int(d->options.window_y, y);
    }
    /* The registry keeps the callbacks, which see the stopped flag; the runtime stays allocated
     * for them until the registry goes. */
}

void display_set_window_mode(DisplayRuntime *d, int mode) {
    zcfg_set_int(d->options.window_mode, mode);
}

void display_set_display(DisplayRuntime *d, int index) {
    ZpDisplayInfo displays[16];
    int count = zp_display_list(displays, 16);
    /* The name first, then the number: one change of the window for both. */
    zcfg_set_string(d->options.display_name, index >= 0 && index < count && index < 16 ? displays[index].name : "");
    zcfg_set_int(d->options.display, index);
}

void display_set_vsync(DisplayRuntime *d, int vsync) {
    zcfg_set_int(d->options.vsync, vsync);
}

void display_set_frame_limiter(DisplayRuntime *d, bool enabled) {
    zcfg_set_bool(d->options.frame_limiter, enabled);
}

void display_set_field_rate(DisplayRuntime *d, int rate) {
    zcfg_set_int(d->options.field_rate, rate);
}

void display_set_scale(DisplayRuntime *d, int scale) {
    zcfg_set_int(d->options.scale, scale);
}

void display_set_integer_aspect(DisplayRuntime *d, int aspect) {
    zcfg_set_int(d->options.integer_aspect, aspect);
}

void display_set_filter(DisplayRuntime *d, int filter) {
    zcfg_set_int(d->options.filter, filter);
}

void display_set_line_blend(DisplayRuntime *d, int mode) {
    zcfg_set_int(d->options.line_blend, mode);
}

void display_set_resolution(DisplayRuntime *d, int value) {
    zcfg_set_int(d->options.resolution, value);
}

bool display_vertex_stage_replaced() {
    return vertex_stage_replaced;
}

bool display_choice_hidden(const ZcfgOption *o, int value) {
    return !std::strcmp(zcfg_key(o), "video.vertex_stage") && value == ZR_VERTEX_STAGE_COMPARE &&
           zcfg_get_int(o) != value;
}

void display_cycle_window_mode(DisplayRuntime *d) {
    display_set_window_mode(d, (zp_window_get_mode(d->window) + 1) % 3);
}
