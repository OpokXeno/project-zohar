/* The camera shots of the free camera (camera_shots.h). */
#include "camera_shots.h"

#include "detector_wiring.h"
#include "problem_report.h"
#include "ui_strings.h"

#include "zohar/zp.h"
#include "zohar/zrt.h"

#include <SDL3/SDL.h>

#include <cstdio>

namespace {

const char *const kFile = "camera_shots.toml";

std::string quoted(const std::string &text) {
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\')
            out += '\\';
        out += static_cast<unsigned char>(c) < 0x20 ? ' ' : c;
    }
    return out + "\"";
}

double degrees(float radians) {
    return static_cast<double>(radians) * 57.29577951308232;
}

} // namespace

std::string camera_shot_text(const CameraShot &shot) {
    const ZdbgFreecamPose &p = shot.pose;
    const double x = static_cast<double>(p.position[0]), y = static_cast<double>(p.position[1]),
                 z = static_cast<double>(p.position[2]);
    char line[512];
    std::string out = "[[shot]]\ngame = " + quoted(shot.game) + "\nsaved = " + quoted(shot.saved) +
                      "\nwhere = " + quoted(shot.where) + "\nstate = " + quoted(shot.state) +
                      "\npicture = " + quoted(shot.picture) + "\n";
    std::snprintf(line, sizeof(line), "state_frames = %llu\nframe = %llu\nposition = [%.4f, %.4f, %.4f]\n",
                  static_cast<unsigned long long>(shot.state_frames), static_cast<unsigned long long>(shot.frame), x, y,
                  z);
    out += line;
    std::snprintf(line, sizeof(line), "yaw = %.4f\npitch = %.4f\nroll = %.4f\nfov = %.4f\n", degrees(p.yaw),
                  degrees(p.pitch), degrees(p.roll), degrees(p.fov));
    out += line;
    const auto flag = [&shot](unsigned bit) { return shot.switches & bit ? "true" : "false"; };
    std::snprintf(line, sizeof(line), "no_culling = %s\nno_filters = %s\nno_fog = %s\n", flag(ZDBG_FREECAM_NO_CULLING),
                  flag(ZDBG_FREECAM_NO_FILTERS), flag(ZDBG_FREECAM_NO_FOG));
    out += line;
    out += std::string("hide_interface = ") + (shot.hide_interface ? "true" : "false") + "\n";
    if (shot.hide_interface)
        out += "interface_command = \"render.option name=hide_interface on=1\"\n";
    std::snprintf(line, sizeof(line), "freecam.set pos=%.4f,%.4f,%.4f yaw=%.4f pitch=%.4f fov=%.4f roll=%.4f", x, y, z,
                  degrees(p.yaw), degrees(p.pitch), degrees(p.fov), degrees(p.roll));
    return out + "command = " + quoted(line) + "\n\n";
}

int camera_shot_save(const ZGameModule *game, const ZdbgFreecamPose &pose, bool hide_interface,
                     const std::function<bool(const std::string &path)> &write_picture, std::string *result) {
    CameraShot shot;
    shot.pose = pose;
    shot.switches = zdbg_freecam_switches();
    shot.hide_interface = hide_interface;
    shot.frame = zrt_clock_frame_count();
    shot.state_frames = detectors_state_frames();
    char text[256] = "";
    problem_where_text(game, text, sizeof(text));
    shot.where = text;
    if (game) {
        shot.game = game->id;
        text[0] = 0;
        if (game->state_text)
            game->state_text(text, sizeof(text), 1);
        shot.state = text;
    }
    ZpDateTime t = {};
    zp_wall_clock(&t);
    std::snprintf(text, sizeof(text), "%04d-%02d-%02d %02d:%02d:%02d", t.year, t.month, t.day, t.hour, t.minute,
                  t.second);
    shot.saved = text;
    char data[1024] = "";
    const bool found = zp_path(ZP_PATH_USER_DATA, data, sizeof(data)) == Z_OK;
    const std::string path = std::string(data) + kFile;
    if (found && SDL_CreateDirectory((std::string(data) + "camera_shots").c_str())) {
        char name[128];
        std::snprintf(name, sizeof(name), "camera_shots/%s-%04d%02d%02d-%02d%02d%02d-%llu.png", shot.game.c_str(),
                      t.year, t.month, t.day, t.hour, t.minute, t.second, static_cast<unsigned long long>(shot.frame));
        if (write_picture(std::string(data) + name))
            shot.picture = name;
    }
    const std::string entry = camera_shot_text(shot);
    std::FILE *f = found ? std::fopen(path.c_str(), "ab") : nullptr;
    bool ok = !shot.picture.empty() && f && std::fwrite(entry.data(), 1, entry.size(), f) == entry.size();
    if (f)
        ok = std::fclose(f) == 0 && ok;
    *result = ui_format(ok ? "freecam.shot.saved" : "freecam.shot.failed", {kFile});
    return ok ? Z_OK : Z_ERROR_IO;
}
