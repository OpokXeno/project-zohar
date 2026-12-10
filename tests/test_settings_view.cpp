/* The settings view's model and the program's interface strings: the widget of each kind of
 * option, the groups, the save at each change, the run's command line settings that a save keeps
 * out of the file, the language files (the shipped Spanish file is complete and switches the
 * strings), and every key the program's sources look up has an English text. */
#include "autosave.h"
#include "debug_wiring.h"
#include "display.h"
#include "field_options.h"
#include "input_options.h"
#include "mods.h"
#include "settings_view.h"
#include "speed_control.h"
#include "ui_strings.h"

#include "zohar/zcfg.h"
#include "zohar/zgame.h"
#include "zohar/zi.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zr_scene.h"
#include "zohar/zsettings.h"
#include "zohar/zsettings_page.h"
#include "zohar/zstr.h"
#include "ztest.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

namespace {

std::string read_file(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool contains(const std::string &text, const char *part) {
    return text.find(part) != std::string::npos;
}

const SettingsGroup *find_group(const std::vector<SettingsGroup> &groups, const char *id) {
    for (const SettingsGroup &g : groups) {
        if (g.id == id)
            return &g;
    }
    return nullptr;
}

/* The file also carries the texts of the options that a game module registers. This test links
 * no game module, so those keys are unknown to it and are not counted: the program's own check
 * (zohar --check-language) covers them with the game linked. */
void count_problem(void *user, int, const char *key, int, const char *message) {
    if (std::strncmp(key, "settings.game.", 14) == 0 && std::strncmp(key, "settings.game.test.", 19) != 0)
        return;
    ++*static_cast<int *>(user);
    std::fprintf(stderr, "language file: %s: %s\n", key, message);
}

} // namespace

int main(int argc, char **argv) {
    std::string build = argc > 1 ? argv[1] : ".";
    std::string source = argc > 2 ? argv[2] : "..";
    std::string root = build + "/test_settings_view_root/";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root, ec);
    zp_set_data_root(root.c_str());
    int log = zlog_channel("test");

    ui_strings_register();
    ZcfgRegistry *r = zcfg_registry_create();
    DisplayOptions display;
    display_register_options(r, &display);
    UiOptions ui;
    ui_register_options(r, &ui);
    InputOptions input;
    input_register_options(r, nullptr, &input);
    SpeedOptions speed;
    speed_register_options(r, &speed);
    mods_register_options(r, {"x1", "x2"});
    DebugOptions debug;
    debug_register_options(r, &debug);
    AutosaveOptions autosave_options;
    autosave_register_options(r, &autosave_options);
    FieldOptions field_options;
    field_register_options(r, &field_options);
    ZTEST_CHECK(!zcfg_get_bool(debug.tester_tools)); /* the tools that change the game are off at first */
    /* Options of the kinds a game registers. */
    ZcfgMeta now = {"settings.game.test.fix.a", ZCFG_APPLY_NEXT_SCENE};
    ZcfgOption *game_bool = zcfg_register_bool(r, "game.test.fix.a", false, &now);
    (void)game_bool;
    zstr_add("settings.game.test.fix.a", "A fix of the test game.");
    ZcfgOption *game_float = zcfg_register_float(r, "game.test.limit.b", 1.0f, 0.0f, 4.0f, nullptr);
    ZcfgOption *game_wide = zcfg_register_float(r, "game.test.limit.c", 0.0f, -1e6f, 1e6f, nullptr);
    ZcfgOption *odd = zcfg_register_int(r, "zz.other", 5, 0, 10, nullptr);
    ui_register_option_strings(r);

    /* ---- Which widget for which option ---- */
    ZTEST_CHECK_EQ(settings_widget_for(display.pause_unfocused), SETTINGS_WIDGET_CHECKBOX);
    /* The texture levels and the anisotropy: choices beside the other graphics options, both off by default. */
    ZTEST_CHECK_EQ(settings_widget_for(display.mipmaps), SETTINGS_WIDGET_COMBO);
    ZTEST_CHECK_EQ(settings_widget_for(display.anisotropy), SETTINGS_WIDGET_COMBO);
    ZTEST_CHECK_STR(settings_section_for(display.mipmaps), "quality");
    ZTEST_CHECK_STR(settings_section_for(display.anisotropy), "quality");
    ZTEST_CHECK_STR(settings_group_for(display.mipmaps), "graphics");
    ZTEST_CHECK_EQ(zcfg_get_int(display.mipmaps), 0);
    ZTEST_CHECK_STR(zcfg_enum_name(display.anisotropy, zcfg_get_int(display.anisotropy)), "off");
    ZTEST_CHECK_STR(zcfg_enum_name(display.mipmaps, 1), "scenery");
    ZTEST_CHECK_STR(zcfg_enum_name(display.anisotropy, 4), "16x");
    /* HDR and tone mapping: defaults, categories/sections, and enable rule for hdr_paper_white. */
    ZTEST_CHECK_EQ(settings_widget_for(display.hdr), SETTINGS_WIDGET_COMBO);
    ZTEST_CHECK_STR(settings_group_for(display.hdr), "display");
    ZTEST_CHECK_STR(settings_section_for(display.hdr), "picture");
    ZTEST_CHECK_EQ(settings_widget_for(display.hdr_paper_white), SETTINGS_WIDGET_SLIDER_FLOAT);
    ZTEST_CHECK_STR(settings_group_for(display.hdr_paper_white), "display");
    ZTEST_CHECK_STR(settings_section_for(display.hdr_paper_white), "picture");
    ZTEST_CHECK(zsettings_dependent(display.hdr_paper_white));
    ZTEST_CHECK(!settings_option_enabled(r, display.hdr_paper_white));
    zcfg_set_int(display.hdr, ZR_HDR_AUTO);
    ZTEST_CHECK(settings_option_enabled(r, display.hdr_paper_white));
    zcfg_set_int(display.hdr, ZR_HDR_ON);
    ZTEST_CHECK(settings_option_enabled(r, display.hdr_paper_white));
    zcfg_reset(display.hdr);
    ZTEST_CHECK(!settings_option_enabled(r, display.hdr_paper_white));
    ZTEST_CHECK_EQ(settings_widget_for(display.tone_mapping), SETTINGS_WIDGET_COMBO);
    ZTEST_CHECK_STR(settings_group_for(display.tone_mapping), "graphics");
    ZTEST_CHECK_STR(settings_section_for(display.tone_mapping), "effects");
    ZTEST_CHECK_STR(zcfg_enum_name(display.tone_mapping, zcfg_get_int(display.tone_mapping)), "classic");
    ZTEST_CHECK_STR(zcfg_enum_name(display.tone_mapping, ZR_TONE_MAPPING_AGX), "agx");
    ZTEST_CHECK_STR(zcfg_enum_name(display.tone_mapping, ZR_TONE_MAPPING_ACES), "aces");
    ZTEST_CHECK_EQ(settings_widget_for(display.materials), SETTINGS_WIDGET_COMBO);
    ZTEST_CHECK_STR(settings_group_for(display.materials), "graphics");
    ZTEST_CHECK_STR(settings_section_for(display.materials), "effects");
    ZTEST_CHECK_STR(zcfg_enum_name(display.materials, zcfg_get_int(display.materials)), "classic");
    ZTEST_CHECK_STR(zcfg_enum_name(display.materials, ZR_MATERIALS_PBR), "pbr");
    ZTEST_CHECK(zsettings_dependent(display.materials));
    ZTEST_CHECK(!settings_option_enabled(r, display.materials));
    zcfg_set_int(display.lighting, ZR_LIGHTING_PIXEL);
    ZTEST_CHECK(settings_option_enabled(r, display.materials));
    zcfg_reset(display.lighting);
    ZTEST_CHECK(!settings_option_enabled(r, display.materials));
    /* Cinematic HDR post-processing options: defaults, widgets, and graphics/effects placement. */
    ZTEST_CHECK_EQ(settings_widget_for(display.dof), SETTINGS_WIDGET_COMBO);
    ZTEST_CHECK_STR(settings_group_for(display.dof), "graphics");
    ZTEST_CHECK_STR(settings_section_for(display.dof), "effects");
    ZTEST_CHECK_STR(zcfg_enum_name(display.dof, zcfg_get_int(display.dof)), "off");
    ZTEST_CHECK_STR(zcfg_enum_name(display.dof, ZR_DOF_CUTSCENES), "cutscenes");
    ZTEST_CHECK_EQ(settings_widget_for(display.lens_flare), SETTINGS_WIDGET_CHECKBOX);
    ZTEST_CHECK_STR(settings_group_for(display.lens_flare), "graphics");
    ZTEST_CHECK_STR(settings_section_for(display.lens_flare), "effects");
    ZTEST_CHECK(!zcfg_get_bool(display.lens_flare));
    ZTEST_CHECK_EQ(settings_widget_for(display.vsync), SETTINGS_WIDGET_COMBO);
    ZTEST_CHECK_EQ(settings_widget_for(display.window_x), SETTINGS_WIDGET_INPUT_INT); /* -32768 to 32767 */
    ZTEST_CHECK_EQ(settings_widget_for(ui.font_size), SETTINGS_WIDGET_SLIDER_INT);    /* 0 to 12 */
    ZTEST_CHECK_EQ(settings_widget_for(display.display_name), SETTINGS_WIDGET_TEXT);
    ZTEST_CHECK_EQ(settings_widget_for(display.display), SETTINGS_WIDGET_DISPLAY);
    ZTEST_CHECK_EQ(settings_widget_for(ui.language), SETTINGS_WIDGET_LANGUAGE);
    ZTEST_CHECK_EQ(settings_widget_for(ui.font), SETTINGS_WIDGET_TEXT);
    ZTEST_CHECK_EQ(settings_widget_for(input.keyboard_pad), SETTINGS_WIDGET_REMAPPING);
    ZTEST_CHECK_EQ(settings_widget_for(input.pad_gamepad[1]), SETTINGS_WIDGET_REMAPPING);
    ZTEST_CHECK_EQ(settings_widget_for(game_bool), SETTINGS_WIDGET_CHECKBOX);
    ZTEST_CHECK_EQ(settings_widget_for(game_float), SETTINGS_WIDGET_SLIDER_FLOAT);
    ZTEST_CHECK_EQ(settings_widget_for(game_wide), SETTINGS_WIDGET_INPUT_FLOAT);
    ZTEST_CHECK_EQ(settings_widget_for(odd), SETTINGS_WIDGET_SLIDER_INT);

    /* ---- The categories: in order, every option in exactly one ---- */
    settings_set_game_label("test", "Test game");
    std::vector<SettingsGroup> groups = settings_groups(r);
    ZTEST_CHECK(groups.size() == 7); /* no sound options in this test */
    if (groups.size() == 7) {
        ZTEST_CHECK_STR(groups[0].id.c_str(), "display");
        ZTEST_CHECK_STR(groups[1].id.c_str(), "graphics");
        ZTEST_CHECK_STR(groups[2].id.c_str(), "input");
        ZTEST_CHECK_STR(groups[3].id.c_str(), "game");
        ZTEST_CHECK_STR(groups[4].id.c_str(), "ui");
        ZTEST_CHECK_STR(groups[5].id.c_str(), "mods");
        ZTEST_CHECK_STR(groups[6].id.c_str(), "advanced");
        ZTEST_CHECK(groups[2].remapping && !groups[0].remapping && groups[2].sections.empty());
        ZTEST_CHECK_STR(groups[0].title.c_str(), "Display");
        ZTEST_CHECK_STR(groups[1].title.c_str(), "Graphics");
        ZTEST_CHECK_STR(groups[3].title.c_str(), "Gameplay");
        /* The older key and button settings of the fast forward are not listed: the program control is. */
        ZTEST_CHECK(!settings_option_listed(zcfg_find(r, "input.fast_forward.key")));
        ZTEST_CHECK(!settings_option_listed(zcfg_find(r, "input.fast_forward.pad")));
        /* Gameplay: the speed (the fast forward's three and the battle speed), the saves (five),
         * the field conveniences (three), then the test game's fix and limits under its name. */
        const SettingsGroup &game = groups[3];
        ZTEST_CHECK_EQ(game.options.size(), 15u);
        ZTEST_CHECK(game.sections.size() == 4);
        if (game.sections.size() == 4) {
            ZTEST_CHECK_STR(game.sections[0].id.c_str(), "speed");
            ZTEST_CHECK_EQ(game.sections[0].options.size(), 4u);
            ZTEST_CHECK_STR(game.sections[1].id.c_str(), "saves");
            ZTEST_CHECK_EQ(game.sections[1].options.size(), 5u);
            ZTEST_CHECK_STR(game.sections[1].title.c_str(), "Saves");
            ZTEST_CHECK_STR(game.sections[2].id.c_str(), "field");
            ZTEST_CHECK_EQ(game.sections[2].options.size(), 3u);
            ZTEST_CHECK_STR(game.sections[2].title.c_str(), "Field");
            ZTEST_CHECK_STR(game.sections[3].id.c_str(), "game.test");
            ZTEST_CHECK_STR(game.sections[3].title.c_str(), "Test game");
            ZTEST_CHECK_EQ(game.sections[3].options.size(), 3u);
        }
        /* Graphics: quality and effects open, the expert options folded. */
        const SettingsGroup &graphics = groups[1];
        ZTEST_CHECK(!graphics.sections.empty() && graphics.sections.back().id == "advanced" &&
                    graphics.sections.back().folded);
        ZTEST_CHECK(!graphics.sections.empty() && graphics.sections.front().id == "quality" &&
                    !graphics.sections.front().folded);
        /* Mods: the lists of the Mods page as text, folded. */
        ZTEST_CHECK(!groups[5].sections.empty() && groups[5].sections[0].id == "mod_lists" &&
                    groups[5].sections[0].folded);
        /* Advanced: the tester tools, then a namespace the view does not know under its own name. */
        const SettingsGroup &advanced = groups[6];
        ZTEST_CHECK(advanced.sections.size() == 2);
        if (advanced.sections.size() == 2) {
            ZTEST_CHECK_STR(advanced.sections[0].id.c_str(), "tools");
            ZTEST_CHECK_STR(advanced.sections[1].id.c_str(), "other.zz");
            ZTEST_CHECK_STR(advanced.sections[1].title.c_str(), "Other (zz)");
        }
    }
    /* Every option of a category is in one of its sections. */
    for (const SettingsGroup &g : groups) {
        size_t in_sections = 0;
        for (const SettingsSection &s : g.sections)
            in_sections += s.options.size();
        ZTEST_CHECK(g.remapping || in_sections == g.options.size());
    }
    /* The words of the command line: the categories, and the namespaces they replace. */
    ZTEST_CHECK_STR(settings_group_of_word("video").c_str(), "display");
    ZTEST_CHECK_STR(settings_group_of_word("graphics").c_str(), "graphics");
    ZTEST_CHECK_STR(settings_group_of_word("files").c_str(), "mods");
    ZTEST_CHECK_STR(settings_group_of_word("debug").c_str(), "advanced");
    ZTEST_CHECK_STR(settings_group_of_word("speed").c_str(), "game");
    ZTEST_CHECK_STR(settings_group_of_word("field").c_str(), "game");
    ZTEST_CHECK_STR(settings_group_of_word("game.x1").c_str(), "game");
    ZTEST_CHECK(settings_group_of_word("nothing").empty());
    /* A game's debugging tools go with the other tools. */
    ZcfgOption *game_debug = zcfg_register_bool(r, "game.test.debug.menus", false, nullptr);
    ZTEST_CHECK_STR(settings_group_for(game_debug), "advanced");
    ZTEST_CHECK_STR(settings_group_for(game_bool), "game");
    groups = settings_groups(r);
    /* The automatic save: on every 10 minutes by default, its interval and notice greyed while it is
     * off, the interval for tests not shown. */
    ZTEST_CHECK(zcfg_get_bool(autosave_options.enabled));
    ZTEST_CHECK_STR(zcfg_enum_name(autosave_options.minutes, zcfg_get_int(autosave_options.minutes)), "10");
    ZTEST_CHECK(!settings_option_listed(autosave_options.test_seconds));
    ZTEST_CHECK(!zcfg_get_bool(autosave_options.save_anywhere)); /* saving at the save points only, as the original */
    ZTEST_CHECK(settings_option_listed(autosave_options.save_anywhere));
    ZTEST_CHECK(!zcfg_get_bool(field_options.quick_heal)); /* off by default, as the original */
    ZTEST_CHECK(settings_option_listed(field_options.quick_heal));
    ZTEST_CHECK_STR(settings_group_for(field_options.quick_heal), "game");
    ZTEST_CHECK_STR(settings_section_for(field_options.quick_heal), "field");
    ZTEST_CHECK_EQ(settings_widget_for(field_options.quick_heal), SETTINGS_WIDGET_CHECKBOX);
    ZTEST_CHECK(settings_option_listed(field_options.quick_heal_priority));
    ZTEST_CHECK_STR(zcfg_enum_name(field_options.quick_heal_priority, zcfg_get_int(field_options.quick_heal_priority)),
                    "items");
    ZTEST_CHECK_EQ(settings_widget_for(field_options.quick_heal_priority), SETTINGS_WIDGET_COMBO);
    ZTEST_CHECK(zsettings_dependent(field_options.quick_heal_priority));
    ZTEST_CHECK(settings_option_listed(field_options.quick_heal_notice));
    ZTEST_CHECK(zcfg_get_bool(field_options.quick_heal_notice));
    ZTEST_CHECK_EQ(settings_widget_for(field_options.quick_heal_notice), SETTINGS_WIDGET_CHECKBOX);
    ZTEST_CHECK(zsettings_dependent(field_options.quick_heal_notice));
    ZTEST_CHECK(!settings_option_enabled(r, field_options.quick_heal_priority));
    ZTEST_CHECK(!settings_option_enabled(r, field_options.quick_heal_notice));
    zcfg_set_bool(field_options.quick_heal, true);
    ZTEST_CHECK(settings_option_enabled(r, field_options.quick_heal_priority));
    ZTEST_CHECK(settings_option_enabled(r, field_options.quick_heal_notice));
    /* In-game options screen Gameplay tab includes field options (and dependent ones while on),
     * excluding game-specific options. */
    {
        ZcfgOption *rows[64];
        auto has_row = [](ZcfgOption *const *list, int n, const ZcfgOption *target) {
            for (int i = 0; i < n; i++) {
                if (list[i] == target)
                    return true;
            }
            return false;
        };
        int gameplay_tab = -1;
        for (int t = 0; t < ZSETTINGS_PAGE_TAB_COUNT; t++) {
            if (!std::strcmp(zsettings_page_tab_name(t), "Gameplay"))
                gameplay_tab = t;
        }
        ZTEST_CHECK(gameplay_tab > ZSETTINGS_PAGE_TAB_GAME);
        int n = zsettings_page_rows(r, gameplay_tab, rows, 64);
        ZTEST_CHECK(has_row(rows, n, field_options.quick_heal));
        ZTEST_CHECK(has_row(rows, n, field_options.quick_heal_priority));
        ZTEST_CHECK(has_row(rows, n, field_options.quick_heal_notice));
        ZTEST_CHECK(!has_row(rows, n, game_bool));
        zcfg_reset(field_options.quick_heal);
        n = zsettings_page_rows(r, gameplay_tab, rows, 64);
        ZTEST_CHECK(has_row(rows, n, field_options.quick_heal));
        ZTEST_CHECK(!has_row(rows, n, field_options.quick_heal_priority));
        ZTEST_CHECK(!has_row(rows, n, field_options.quick_heal_notice));
    }
    ZTEST_CHECK(settings_option_listed(autosave_options.minutes));
    ZTEST_CHECK(settings_option_enabled(r, autosave_options.minutes));
    zcfg_set_bool(autosave_options.enabled, false);
    ZTEST_CHECK(!settings_option_enabled(r, autosave_options.minutes) && !settings_option_enabled(r, autosave_options.notice));
    zcfg_reset(autosave_options.enabled);
    size_t grouped = 0;
    for (const SettingsGroup &g : groups)
        grouped += g.options.size();
    ZTEST_CHECK_EQ(grouped, static_cast<size_t>(zcfg_count(r)));

    /* ---- Notes for what waits ---- */
    ZTEST_CHECK_STR(settings_apply_note(display.backend, true), "settings.note.restart");
    ZTEST_CHECK_STR(settings_apply_note(game_bool, true), "settings.note.next_scene");
    ZTEST_CHECK(settings_apply_note(display.vsync, true) == nullptr);
    ZTEST_CHECK(settings_apply_note(display.backend, false) == nullptr);

    /* ---- Labels, descriptions and choices in English ---- */
    ZTEST_CHECK_STR(ui_option_label(display.vsync).c_str(), "VSync");
    ZTEST_CHECK_STR(ui_option_label(game_bool).c_str(), "game.test.fix.a"); /* no label: the key */
    ZTEST_CHECK_STR(ui_option_description(game_bool).c_str(), "A fix of the test game.");
    ZTEST_CHECK(ui_option_description(game_float).empty());
    ZTEST_CHECK_STR(ui_option_choice(display.vsync, ZR_VSYNC_ADAPTIVE).c_str(), "adaptive");
    ZTEST_CHECK_STR(ui_option_text_key(game_float).c_str(), "settings.game.test.limit.b");

    /* ---- Sections of a tab, and options that wait for another's choice ---- */
    ZTEST_CHECK_STR(settings_section_for(display.vsync), "frames");
    ZTEST_CHECK_STR(settings_section_for(display.aspect), "picture");
    ZTEST_CHECK_STR(settings_section_for(display.display_name), "advanced"); /* not listed: the last section */
    ZTEST_CHECK(settings_section_for(ui.font) == nullptr);
    ZTEST_CHECK(zstr_known("settings.section.picture") && zstr_known("settings.section.advanced"));
    for (const char *section : {"window", "frames", "quality", "effects", "volume", "output", "speed", "saves", "field",
                                "mod_lists", "tools"})
        ZTEST_CHECK(zstr_known((std::string("settings.section.") + section).c_str()));
    ZTEST_CHECK(!settings_option_listed(display.window_x) && !settings_option_listed(display.scale));
    ZTEST_CHECK(settings_option_listed(display.vsync));
    /* A game that does not call for a picture addition does not list its options. */
    ZTEST_CHECK(settings_option_listed(display.reflections) && settings_option_listed(display.glow_light));
    zsettings_set_picture_additions(ZGAME_PICTURE_GLOW);
    ZTEST_CHECK(!settings_option_listed(display.reflections) && !settings_option_listed(display.reflection_strength));
    ZTEST_CHECK(settings_option_listed(display.glow) && settings_option_listed(display.glow_bloom));
    zsettings_set_picture_additions(0);
    ZTEST_CHECK(!settings_option_listed(display.glow) && settings_option_listed(display.occlusion));
    zsettings_set_picture_additions(~0u);
    ZcfgOption *exclusive = zcfg_find(r, "video.exclusive_resolution");
    ZTEST_CHECK(exclusive && !settings_option_enabled(r, exclusive));
    ZTEST_CHECK(settings_option_enabled(r, display.vsync));

    /* ---- Save at each change, at the next flush ---- */
    char config[1024];
    ZTEST_CHECK_EQ(zp_path(ZP_PATH_CONFIG, config, sizeof(config)), Z_OK);
    std::string settings_path = std::string(config) + "settings.toml";
    /* SettingsAutosave and UiRuntime have no stop API (process-lifetime callbacks); keep pointers
     * reachable for LeakSanitizer while destroying the registry itself. */
    static SettingsAutosave *autosave = nullptr;
    autosave = settings_autosave_start(r, settings_path);
    ZTEST_CHECK(!settings_autosave_flush(autosave)); /* nothing changed */
    ZTEST_CHECK_EQ(settings_autosave_result(autosave), Z_ERROR_NOT_FOUND);
    zcfg_set_int(display.vsync, ZR_VSYNC_OFF);
    ZTEST_CHECK(settings_autosave_flush(autosave));
    ZTEST_CHECK_EQ(settings_autosave_result(autosave), Z_OK);
    ZTEST_CHECK(contains(read_file(settings_path), "\nvideo.vsync = \"off\"\n"));
    ZTEST_CHECK(!settings_autosave_flush(autosave));
    /* An option registered later (a new gamepad model's) is followed from the next flush. */
    InputProfileOptions *model = input_profile_options(&input, "pad-1234-abcd");
    ZTEST_CHECK(!settings_autosave_flush(autosave));
    zcfg_set_int(model->tuning[INPUT_DEAD_ZONE], 12);
    ZTEST_CHECK(settings_autosave_flush(autosave));
    ZTEST_CHECK(contains(read_file(settings_path), "input.profiles.default.model.pad-1234-abcd.dead_zone = 12"));
    ZTEST_CHECK_EQ(settings_autosave_writes(autosave), 2);

    /* ---- The run's command line settings never reach a file written during the run ---- */
    DisplayOverrides overridden;
    ZTEST_CHECK_EQ(display_apply_overrides(r, {"video.scale=integer", "video.filter=sharp", "video.filter=nearest"},
                                           &overridden, log),
                   0);
    ZTEST_CHECK(zcfg_held_for_run(display.scale) && zcfg_held_for_run(display.filter));
    zcfg_set_bool(display.pause_unfocused, false); /* some other change writes the file */
    ZTEST_CHECK(settings_autosave_flush(autosave));
    std::string text = read_file(settings_path);
    ZTEST_CHECK(!contains(text, "\nvideo.scale = "));
    ZTEST_CHECK(!contains(text, "\nvideo.filter = "));
    ZTEST_CHECK(contains(text, "\nvideo.pause_unfocused = false\n"));
    /* A setting changed on the page during the run is the user's: saved, and kept at the end. */
    zcfg_set_int(display.scale, ZR_SCALE_STRETCH);
    ZTEST_CHECK(!zcfg_held_for_run(display.scale));
    ZTEST_CHECK(settings_autosave_flush(autosave));
    ZTEST_CHECK(contains(read_file(settings_path), "\nvideo.scale = \"stretch\"\n"));
    display_restore_overrides(&overridden);
    ZTEST_CHECK_EQ(zcfg_get_int(display.scale), ZR_SCALE_STRETCH);
    ZTEST_CHECK_EQ(zcfg_get_int(display.filter), ZR_PRESENT_NEAREST); /* from before both entries */
    ZTEST_CHECK(!zcfg_held_for_run(display.filter));
    ZTEST_CHECK_EQ(zcfg_hold_for_run(display.filter, "blurry"), Z_ERROR_FORMAT);
    ZTEST_CHECK(!zcfg_held_for_run(display.filter));

    /* ---- Languages: English, the files found, the system's choice ---- */
    std::vector<UiLanguage> languages = ui_languages();
    ZTEST_CHECK(!languages.empty() && languages[0].code == "en");
    std::string lang_folder = std::string(config) + "lang/";
    std::filesystem::create_directories(lang_folder, ec);
    std::filesystem::copy_file(source + "/app/lang/es.toml", lang_folder + "es.toml",
                               std::filesystem::copy_options::overwrite_existing, ec);
    ZTEST_CHECK(!ec);
    languages = ui_languages();
    bool spanish = false;
    for (const UiLanguage &l : languages)
        spanish = spanish || (l.code == "es" && l.name == "Español");
    ZTEST_CHECK(spanish);
    ZTEST_CHECK_STR(ui_resolve_language("auto", "fr_FR,es_MX,en_US").code.c_str(), "es");
    ZTEST_CHECK_STR(ui_resolve_language("auto", "fr_FR,de").code.c_str(), "en");
    ZTEST_CHECK_STR(ui_resolve_language("auto", "").code.c_str(), "en");
    ZTEST_CHECK_STR(ui_resolve_language("en", "es").code.c_str(), "en");
    ZTEST_CHECK_STR(ui_resolve_language("es", "").code.c_str(), "es");
    ZTEST_CHECK_STR(ui_resolve_language("../es", "").code.c_str(), "en"); /* not a code: no file */

    /* ---- The Spanish file is complete for every key of the program's own options ---- */
    zi_set_actions(nullptr, 0); /* the console pad's controls, which the game module's equal */
    ui_register_option_strings(r);
    /* The test's own options are not the program's: their keys are the only ones allowed to lack. */
    int problems = 0;
    zstr_check_file((source + "/app/lang/es.toml").c_str(), count_problem, &problems);
    int test_keys = 0;
    for (int i = 0; i < zstr_count(); i++) {
        const char *key = zstr_key_at(i);
        test_keys += std::strncmp(key, "settings.game.test.", 19) == 0;
    }
    ZTEST_CHECK_EQ(problems, test_keys);

    /* ---- Switching the language changes the strings, a missing key stays English ---- */
    ZcfgOption *language = ui.language;
    static UiRuntime *ui_runtime = nullptr;
    ui_runtime = ui_start(ui, nullptr, log);
    ZTEST_CHECK(ui_runtime != nullptr);
    zcfg_set_string(language, "es");
    ZTEST_CHECK_STR(zstr_language(), "es");
    ZTEST_CHECK_STR(ui_text("launcher.play"), "Jugar");
    ZTEST_CHECK_STR(ui_option_label(display.vsync).c_str(), "VSync");
    ZTEST_CHECK_STR(ui_option_choice(display.vsync, ZR_VSYNC_ADAPTIVE).c_str(), "adaptativo");
    ZTEST_CHECK(contains(ui_option_description(display.scale), "Cómo llena la imagen la ventana"));
    ZTEST_CHECK_STR(ui_format("launcher.disc_number", {"12"}).c_str(), "Disco 12");
    ZTEST_CHECK_STR(ui_format("launcher.data_summary", {"SLUS-20469", "12"}).c_str(), "Tu disco: SLUS-20469.");
    ZTEST_CHECK_STR(input_profile_label(nullptr, ZI_PROFILE_KEYBOARD).c_str(), "Teclado y ratón");
    ZTEST_CHECK_STR(ui_option_description(game_bool).c_str(), "A fix of the test game.");
    groups = settings_groups(r);
    ZTEST_CHECK(find_group(groups, "display") && find_group(groups, "display")->title == "Pantalla");
    ZTEST_CHECK(find_group(groups, "graphics") && find_group(groups, "graphics")->title == "Gráficos");
    zcfg_set_string(language, "en");
    ZTEST_CHECK_STR(ui_text("launcher.play"), "Play");
    /* A language file of the user's with a damaged line: English stays. */
    {
        std::ofstream out(lang_folder + "xx.toml");
        out << "\"launcher.play\" = \"broken\n";
    }
    zcfg_set_string(language, "xx");
    ZTEST_CHECK_STR(zstr_language(), "en");
    ZTEST_CHECK_STR(ui_text("launcher.play"), "Play");

    /* ---- Every key the program's sources look up has an English text ---- */
    const char *const sources[] = {"launcher.cpp", "session.cpp", "settings_view.cpp", "input_screen.cpp",
                                   "input_options.cpp", "autosave.cpp", "debug_wiring.cpp", "perf_stats.cpp"};
    std::regex lookup(R"re((?:ui_text|ui_format|ui_label|zstr_get|text)\(\s*"([a-z0-9_.]+)")re");
    std::regex choice(R"re(\?\s*"((?:launcher|settings|input)\.[a-z0-9_.]+)"\s*:)re");
    int looked_up = 0;
    for (const char *file : sources) {
        std::string code = read_file(source + "/app/" + file);
        ZTEST_CHECK(!code.empty());
        for (const std::regex &re : {lookup, choice}) {
            for (auto it = std::sregex_iterator(code.begin(), code.end(), re); it != std::sregex_iterator(); ++it) {
                std::string key = (*it)[1].str();
                looked_up++;
                if (!zstr_known(key.c_str())) {
                    std::fprintf(stderr, "%s: the key '%s' has no English text\n", file, key.c_str());
                    ZTEST_CHECK(zstr_known(key.c_str()));
                }
            }
        }
    }
    ZTEST_CHECK(looked_up > 100);
    zcfg_registry_destroy(r);
    ZTEST_END();
}
