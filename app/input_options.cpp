/* The input options and the remapping operations. */
#include "input_options.h"

#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zstr.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <set>

namespace {

/* The words of the labels below, by their keys (zstr.h). */
const ZstrEntry kStrings[] = {
    {"input.profile.keyboard", "Keyboard and mouse"},
    {"input.profile.gamepad", "Any gamepad"},
    {"input.profile.model", "{1} ({2})"},
    {"input.source.key", "Key {1}"},
    {"input.source.mouse.left", "Mouse left button"},
    {"input.source.mouse.middle", "Mouse middle button"},
    {"input.source.mouse.right", "Mouse right button"},
    {"input.source.mouse.x1", "Mouse side button 1"},
    {"input.source.mouse.x2", "Mouse side button 2"},
    {"input.source.mouse_button", "Mouse button {1}"},
    {"input.source.wheel.up", "Mouse wheel up"},
    {"input.source.wheel.down", "Mouse wheel down"},
    {"input.source.wheel.left", "Mouse wheel left"},
    {"input.source.wheel.right", "Mouse wheel right"},
    {"input.source.wheel", "Mouse wheel"},
    {"input.source.pad.south", "Pad south button"},
    {"input.source.pad.east", "Pad east button"},
    {"input.source.pad.west", "Pad west button"},
    {"input.source.pad.north", "Pad north button"},
    {"input.source.pad.back", "Pad back button"},
    {"input.source.pad.guide", "Pad guide button"},
    {"input.source.pad.start", "Pad start button"},
    {"input.source.pad.leftstick", "Pad left stick press"},
    {"input.source.pad.rightstick", "Pad right stick press"},
    {"input.source.pad.leftshoulder", "Pad left shoulder"},
    {"input.source.pad.rightshoulder", "Pad right shoulder"},
    {"input.source.pad.dpup", "Pad d-pad up"},
    {"input.source.pad.dpdown", "Pad d-pad down"},
    {"input.source.pad.dpleft", "Pad d-pad left"},
    {"input.source.pad.dpright", "Pad d-pad right"},
    {"input.source.pad.misc1", "Pad misc button"},
    {"input.source.pad.rightpaddle1", "Pad right paddle 1"},
    {"input.source.pad.leftpaddle1", "Pad left paddle 1"},
    {"input.source.pad.rightpaddle2", "Pad right paddle 2"},
    {"input.source.pad.leftpaddle2", "Pad left paddle 2"},
    {"input.source.pad.touchpad", "Pad touchpad press"},
    {"input.source.pad_button", "Pad button {1}"},
    {"input.source.axis.leftx.minus", "Pad left stick left"},
    {"input.source.axis.leftx.plus", "Pad left stick right"},
    {"input.source.axis.lefty.minus", "Pad left stick up"},
    {"input.source.axis.lefty.plus", "Pad left stick down"},
    {"input.source.axis.rightx.minus", "Pad right stick left"},
    {"input.source.axis.rightx.plus", "Pad right stick right"},
    {"input.source.axis.righty.minus", "Pad right stick up"},
    {"input.source.axis.righty.plus", "Pad right stick down"},
    {"input.source.axis.lefttrigger.minus", "Pad left trigger (negative)"},
    {"input.source.axis.lefttrigger.plus", "Pad left trigger"},
    {"input.source.axis.righttrigger.minus", "Pad right trigger (negative)"},
    {"input.source.axis.righttrigger.plus", "Pad right trigger"},
    {"input.source.axis", "Pad axis {1}"},
    {"input.source.threshold", "{1} past {2}%"},
    {"input.source.dead_zone", "{1}, dead zone {2}%"},
};

/* A text of the table above, which is added on first use so that the labels work without the
 * program's other strings (the unit test). */
std::string text(const char *key, std::initializer_list<std::string> args = {}) {
    input_register_strings();
    std::vector<const char *> pointers;
    for (const std::string &a : args)
        pointers.push_back(a.c_str());
    char out[512];
    zstr_format(out, sizeof(out), key, pointers.data(), static_cast<int>(pointers.size()));
    return out;
}

const char *const kKeyboardPads[] = {"pad1", "pad2", "none"};
const char kProfilePrefix[] = "input.profile.";

ZcfgOption *describe(ZcfgOption *o, const char *text) {
    zcfg_set_description(o, text);
    return o;
}

bool is_keyboard_source(int source) {
    return source == ZI_SOURCE_KEY || source == ZI_SOURCE_MOUSE_BUTTON || source == ZI_SOURCE_MOUSE_WHEEL;
}

bool is_model(const std::string &id) {
    return id != ZI_PROFILE_KEYBOARD && id != ZI_PROFILE_GAMEPAD;
}

/* A profile id becomes one bare segment of a settings key. */
bool valid_id(const std::string &id) {
    if (id.empty() || id.size() > 31)
        return false;
    for (char c : id) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'))
            return false;
    }
    return true;
}

std::string default_text(bool keyboard) {
    ZiBinding b[ZI_MAX_BINDINGS];
    int count = zi_profile_defaults(keyboard, b, ZI_MAX_BINDINGS, nullptr);
    std::string text(zi_bindings_format(b, count, nullptr, 0) + 1, '\0');
    zi_bindings_format(b, count, text.data(), text.size());
    text.pop_back();
    return text;
}

std::string format(const std::vector<ZiBinding> &b) {
    std::string text(zi_bindings_format(b.data(), static_cast<int>(b.size()), nullptr, 0) + 1, '\0');
    zi_bindings_format(b.data(), static_cast<int>(b.size()), text.data(), text.size());
    text.pop_back();
    return text;
}

InputProfileOptions *register_profile(InputOptions *o, const std::string &id) {
    for (auto &p : o->profiles) {
        if (p->id == id)
            return p.get();
    }
    if (!valid_id(id))
        return nullptr;
    ZcfgRegistry *r = o->registry;
    auto p = std::make_unique<InputProfileOptions>();
    p->id = id;
    std::string base = kProfilePrefix + id + ".";
    ZcfgMeta now = {nullptr, ZCFG_APPLY_NOW};
    if (id == ZI_PROFILE_KEYBOARD) {
        now.description_key = "settings.input.profile.keyboard.bindings";
        p->bindings = describe(
            zcfg_register_string(r, (base + "bindings").c_str(), default_text(true).c_str(), &now),
            "The keys and mouse buttons of each control of the pad that the keyboard drives, as ACTION=SOURCE "
            "SOURCE entries joined by \"; \". A source is key:NAME (key:Z, key:Space, key:Up, key:F1, key:Keypad4, "
            "key:LeftShift or the key's number), mouse:left, mouse:middle, mouse:right, mouse:x1, mouse:x2, "
            "mouse:wheelup, mouse:wheeldown, mouse:wheelleft or mouse:wheelright. A key on a stick direction pushes "
            "the stick fully. An action left out has no source. Several sources may drive one action, and one "
            "source may drive several. The launcher's input screen edits this.");
    } else if (id == ZI_PROFILE_GAMEPAD) {
        now.description_key = "settings.input.profile.gamepad.bindings";
        p->bindings = describe(
            zcfg_register_string(r, (base + "bindings").c_str(), default_text(false).c_str(), &now),
            "The buttons and axes of each control for every gamepad whose model has no profile of its own, as "
            "ACTION=SOURCE SOURCE entries joined by \"; \". A source is pad:BUTTON (south, east, west, north, back, "
            "guide, start, leftstick, rightstick, leftshoulder, rightshoulder, dpup, dpdown, dpleft, dpright, "
            "misc1, the paddles and touchpad), or axis:AXIS+ or axis:AXIS- (leftx, lefty, rightx, righty, "
            "lefttrigger, righttrigger, with + right or down), optionally followed by /threshold=N for a button or "
            "/dead_zone=N for a stick, in percent. The default places the console's cross on the south button, "
            "circle east, square west and triangle north, L2 and R2 on the triggers.");
        now.description_key = "settings.input.profile.gamepad.dead_zone";
        p->dead_zone = describe(zcfg_register_int(r, (base + "dead_zone").c_str(), 0, 0, 90, &now),
                                "Percent of a gamepad axis's travel read as rest when it drives a stick, for a worn "
                                "stick that does not return to the centre. The rest of the travel is spread over the "
                                "whole of the console's stick range. The game applies its own dead zone after it.");
        now.description_key = "settings.input.profile.gamepad.threshold";
        p->threshold = describe(zcfg_register_int(r, (base + "threshold").c_str(), 50, 1, 100, &now),
                                "Percent of an axis's travel that presses a button bound to it, such as a trigger "
                                "on L2.");
        now.description_key = "settings.input.profile.gamepad.sensitivity";
        p->sensitivity = describe(zcfg_register_int(r, (base + "sensitivity").c_str(), 100, 10, 400, &now),
                                  "Percent: the factor on a stick's travel past the dead zone. Above 100 the console's "
                                  "full stick range is reached before the stick is pushed fully.");
    } else {
        now.description_key = "settings.input.profile.model.name";
        p->name = describe(zcfg_register_string(r, (base + "name").c_str(), "", &now),
                           "The name the gamepad of this model gave, for reading this file.");
        now.description_key = "settings.input.profile.model.bindings";
        p->bindings = describe(zcfg_register_string(r, (base + "bindings").c_str(), "", &now),
                               "The bindings of this gamepad model, in the form of input.profile.gamepad.bindings. "
                               "Empty: those of input.profile.gamepad. none: no binding at all.");
        now.description_key = "settings.input.profile.model.dead_zone";
        p->dead_zone = describe(zcfg_register_int(r, (base + "dead_zone").c_str(), -1, -1, 90, &now),
                                "As input.profile.gamepad.dead_zone for this model. -1: that value.");
        now.description_key = "settings.input.profile.model.threshold";
        p->threshold = describe(zcfg_register_int(r, (base + "threshold").c_str(), -1, -1, 100, &now),
                                "As input.profile.gamepad.threshold for this model. -1: that value.");
        now.description_key = "settings.input.profile.model.sensitivity";
        p->sensitivity = describe(zcfg_register_int(r, (base + "sensitivity").c_str(), -1, -1, 400, &now),
                                  "As input.profile.gamepad.sensitivity for this model. -1: that value.");
    }
    o->profiles.push_back(std::move(p));
    return o->profiles.back().get();
}

void file_key(void *user, const char *key) {
    InputOptions *o = static_cast<InputOptions *>(user);
    std::string rest = key + std::strlen(kProfilePrefix);
    size_t dot = rest.find('.');
    if (dot != std::string::npos)
        register_profile(o, rest.substr(0, dot));
}

} // namespace

void input_register_options(ZcfgRegistry *r, const char *settings_path, InputOptions *o) {
    o->registry = r;
    ZcfgMeta now = {nullptr, ZCFG_APPLY_NOW};
    now.description_key = "settings.input.keyboard.pad";
    o->keyboard_pad = describe(zcfg_register_enum(r, "input.keyboard.pad", 0, kKeyboardPads, 3, &now),
                               "The console pad that the keyboard and mouse drive: pad1, pad2 or none.");
    now.description_key = "settings.input.pad1.gamepad";
    o->pad_gamepad[0] = describe(
        zcfg_register_string(r, "input.pad1.gamepad", "auto", &now),
        "The gamepad that drives pad 1. auto: the first connected gamepad that pad 2 does not have. none: no "
        "gamepad. A model id such as pad-045e-028e (input.profile.MODEL): the first gamepad of that model. A gamepad "
        "keeps its pad while it stays connected, and a pad that loses its gamepad takes the next one.");
    now.description_key = "settings.input.pad2.gamepad";
    o->pad_gamepad[1] = describe(zcfg_register_string(r, "input.pad2.gamepad", "auto", &now),
                                 "The gamepad that drives pad 2, as input.pad1.gamepad: by default the second "
                                 "gamepad connected. The original's debug cameras read pad 2.");
    register_profile(o, ZI_PROFILE_KEYBOARD);
    register_profile(o, ZI_PROFILE_GAMEPAD);
    if (settings_path && settings_path[0])
        zcfg_file_keys(settings_path, kProfilePrefix, file_key, o);
}

InputProfileOptions *input_profile_options(InputOptions *o, const std::string &id) {
    return register_profile(o, id);
}

struct InputRuntime {
    InputOptions *options = nullptr;
    int log = 0;
    bool stopped = false;
    std::string save_path;
    int last_save = Z_ERROR_NOT_FOUND;
    struct Hook {
        InputRuntime *rt;
        std::string id;
    };
    std::vector<std::unique_ptr<Hook>> hooks;
    std::set<std::string> hooked;
    bool capturing = false;
    std::string capture_id;
    int capture_control = 0;
    bool capture_replace = false;
    uint64_t capture_deadline = 0;
};

namespace {

/* The bindings of a text, with those of the wrong kind of device for the profile left out. */
std::vector<ZiBinding> parse(InputRuntime *rt, const std::string &id, const char *text) {
    std::vector<ZiBinding> b(ZI_MAX_BINDINGS);
    int skipped = 0;
    b.resize(static_cast<size_t>(zi_bindings_parse(text, b.data(), ZI_MAX_BINDINGS, &skipped)));
    bool keyboard = id == ZI_PROFILE_KEYBOARD;
    size_t before = b.size();
    b.erase(std::remove_if(b.begin(), b.end(),
                           [&](const ZiBinding &x) { return is_keyboard_source(x.source) != keyboard; }),
            b.end());
    skipped += static_cast<int>(before - b.size());
    if (skipped)
        zlog_write(rt->log, ZLOG_WARN, "the bindings of the %s profile have %d entries that are not understood",
                   id.c_str(), skipped);
    return b;
}

InputProfileOptions *find_profile(InputRuntime *rt, const std::string &id) {
    for (auto &p : rt->options->profiles) {
        if (p->id == id)
            return p.get();
    }
    return nullptr;
}

std::vector<ZiBinding> effective_bindings(InputRuntime *rt, const std::string &id) {
    InputProfileOptions *p = find_profile(rt, id);
    if (!p)
        p = find_profile(rt, ZI_PROFILE_GAMEPAD);
    const char *text = zcfg_get_string(p->bindings);
    if (is_model(p->id)) {
        if (!std::strcmp(text, INPUT_NO_BINDINGS))
            return {};
        if (!text[0])
            return effective_bindings(rt, ZI_PROFILE_GAMEPAD);
    }
    return parse(rt, p->id, text);
}

ZiTuning effective_tuning(InputRuntime *rt, const std::string &id) {
    ZiTuning t = {};
    zi_profile_defaults(false, nullptr, 0, &t);
    InputProfileOptions *gamepad = find_profile(rt, ZI_PROFILE_GAMEPAD);
    t.dead_zone = static_cast<uint8_t>(zcfg_get_int(gamepad->dead_zone));
    t.threshold = static_cast<uint8_t>(zcfg_get_int(gamepad->threshold));
    t.stick_sensitivity = static_cast<uint16_t>(zcfg_get_int(gamepad->sensitivity));
    InputProfileOptions *p = is_model(id) ? find_profile(rt, id) : nullptr;
    if (p) {
        if (zcfg_get_int(p->dead_zone) >= 0)
            t.dead_zone = static_cast<uint8_t>(zcfg_get_int(p->dead_zone));
        if (zcfg_get_int(p->threshold) >= 1)
            t.threshold = static_cast<uint8_t>(zcfg_get_int(p->threshold));
        if (zcfg_get_int(p->sensitivity) >= 10)
            t.stick_sensitivity = static_cast<uint16_t>(zcfg_get_int(p->sensitivity));
    }
    return t;
}

bool own(const InputProfileOptions *p) {
    if (!is_model(p->id))
        return true;
    return !zcfg_is_default(p->bindings) || !zcfg_is_default(p->dead_zone) || !zcfg_is_default(p->threshold) ||
           !zcfg_is_default(p->sensitivity);
}

void apply_profile(InputRuntime *rt, InputProfileOptions *p) {
    if (is_model(p->id) && !own(p)) {
        zi_profile_remove(p->id.c_str());
        return;
    }
    std::vector<ZiBinding> b = effective_bindings(rt, p->id);
    ZiTuning t = effective_tuning(rt, p->id);
    int result = zi_profile_set(p->id.c_str(), b.data(), static_cast<int>(b.size()), &t);
    if (result != Z_OK)
        zlog_write(rt->log, ZLOG_WARN, "the %s profile cannot be applied (%d)", p->id.c_str(), result);
}

void profile_changed(void *user) {
    InputRuntime::Hook *hook = static_cast<InputRuntime::Hook *>(user);
    InputRuntime *rt = hook->rt;
    if (rt->stopped)
        return;
    InputProfileOptions *p = find_profile(rt, hook->id);
    if (!p)
        return;
    apply_profile(rt, p);
    /* The models take what they do not set from the gamepad profile. */
    if (p->id == ZI_PROFILE_GAMEPAD) {
        for (auto &other : rt->options->profiles) {
            if (is_model(other->id))
                apply_profile(rt, other.get());
        }
    }
}

void ports_changed(void *user) {
    InputRuntime *rt = static_cast<InputRuntime *>(user);
    if (rt->stopped)
        return;
    int keyboard = zcfg_get_int(rt->options->keyboard_pad);
    zi_keyboard_set_port(keyboard < ZI_PORTS ? keyboard : -1);
    for (int i = 0; i < ZI_PORTS; i++) {
        const char *rule = zcfg_get_string(rt->options->pad_gamepad[i]);
        zi_port_set_gamepad(i, rule[0] ? rule : "auto");
    }
}

void follow(InputRuntime *rt, InputProfileOptions *p) {
    if (rt->hooked.count(p->id))
        return;
    rt->hooked.insert(p->id);
    rt->hooks.push_back(std::make_unique<InputRuntime::Hook>(InputRuntime::Hook{rt, p->id}));
    InputRuntime::Hook *hook = rt->hooks.back().get();
    for (ZcfgOption *o : {p->bindings, p->dead_zone, p->threshold, p->sensitivity}) {
        if (o)
            zcfg_on_change(o, profile_changed, hook);
    }
}

void save(InputRuntime *rt) {
    if (!rt->save_path.empty())
        rt->last_save = zcfg_save(rt->options->registry, rt->save_path.c_str());
}

/* The options of a profile to change, a model's registered and given its name first. Every
 * change of a profile is a setter call of the main thread, so a model registered here during
 * play is registered on the main thread, as zcfg.h asks: the game threads only read options
 * through pointers they already hold. */
InputProfileOptions *editable(InputRuntime *rt, const std::string &id) {
    InputProfileOptions *p = register_profile(rt->options, id);
    if (!p)
        return nullptr;
    follow(rt, p);
    if (p->name && !zcfg_get_string(p->name)[0]) {
        ZiDeviceInfo pads[16];
        int count = std::min(zi_gamepad_list(pads, 16), 16);
        for (int i = 0; i < count; i++) {
            char name[128];
            if (id == pads[i].model && zp_gamepad_name(pads[i].device, name, sizeof(name)) == Z_OK) {
                zcfg_set_string(p->name, name);
                break;
            }
        }
    }
    return p;
}

int write_bindings(InputRuntime *rt, const std::string &id, const std::vector<ZiBinding> &b) {
    InputProfileOptions *p = editable(rt, id);
    if (!p)
        return Z_ERROR_INVALID_ARGUMENT;
    std::string text = format(b);
    if (text.empty() && is_model(id))
        text = INPUT_NO_BINDINGS;
    int result = zcfg_set_string(p->bindings, text.c_str());
    save(rt);
    return result;
}

bool same_source(const ZiBinding &a, const ZiBinding &b) {
    return a.source == b.source && a.code == b.code;
}

} // namespace

InputRuntime *input_start(InputOptions *o, int log) {
    InputRuntime *rt = new InputRuntime();
    rt->options = o;
    rt->log = log;
    for (ZcfgOption *option : {o->keyboard_pad, o->pad_gamepad[0], o->pad_gamepad[1]})
        zcfg_on_change(option, ports_changed, rt);
    ports_changed(rt);
    /* Snapshot: following may register nothing new, but a profile list grown later is followed by editable. */
    for (size_t i = 0; i < o->profiles.size(); i++) {
        follow(rt, o->profiles[i].get());
        apply_profile(rt, o->profiles[i].get());
    }
    return rt;
}

void input_stop(InputRuntime *rt) {
    if (rt)
        rt->stopped = true;
}

void input_set_save_path(InputRuntime *rt, const std::string &path) {
    rt->save_path = path;
}

int input_last_save(const InputRuntime *rt) {
    return rt->last_save;
}

std::vector<std::string> input_profile_ids(InputRuntime *rt) {
    std::vector<std::string> ids;
    for (auto &p : rt->options->profiles)
        ids.push_back(p->id);
    ZiDeviceInfo pads[16];
    int count = std::min(zi_gamepad_list(pads, 16), 16);
    for (int i = 0; i < count; i++) {
        std::string model = pads[i].model;
        if (valid_id(model) && is_model(model) && std::find(ids.begin(), ids.end(), model) == ids.end())
            ids.push_back(model);
    }
    return ids;
}

void input_register_strings() {
    static std::once_flag once;
    std::call_once(once, [] { zstr_add_table(kStrings, static_cast<int>(sizeof(kStrings) / sizeof(kStrings[0]))); });
}

std::string input_profile_label(InputRuntime *rt, const std::string &id) {
    if (id == ZI_PROFILE_KEYBOARD)
        return text("input.profile.keyboard");
    if (id == ZI_PROFILE_GAMEPAD)
        return text("input.profile.gamepad");
    InputProfileOptions *p = find_profile(rt, id);
    std::string name = p && p->name ? zcfg_get_string(p->name) : "";
    if (name.empty()) {
        ZiDeviceInfo pads[16];
        int count = std::min(zi_gamepad_list(pads, 16), 16);
        for (int i = 0; i < count && name.empty(); i++) {
            char text[128];
            if (id == pads[i].model && zp_gamepad_name(pads[i].device, text, sizeof(text)) == Z_OK)
                name = text;
        }
    }
    return name.empty() ? id : text("input.profile.model", {name, id});
}

bool input_profile_is_own(InputRuntime *rt, const std::string &id) {
    InputProfileOptions *p = find_profile(rt, id);
    return p ? own(p) : !is_model(id);
}

std::vector<ZiBinding> input_bindings(InputRuntime *rt, const std::string &id) {
    return effective_bindings(rt, id);
}

ZiTuning input_tuning(InputRuntime *rt, const std::string &id) {
    return effective_tuning(rt, id);
}

std::string input_source_label(const ZiBinding &b) {
    /* The names of the settings file (zi_source_format) make the keys. */
    static const char *const kButtons[] = {
        "south",     "east",       "west",         "north",         "back",         "guide",       "start",
        "leftstick", "rightstick", "leftshoulder", "rightshoulder", "dpup",         "dpdown",      "dpleft",
        "dpright",   "misc1",      "rightpaddle1", "leftpaddle1",   "rightpaddle2", "leftpaddle2", "touchpad"};
    static const char *const kAxes[] = {"leftx", "lefty", "rightx", "righty", "lefttrigger", "righttrigger"};
    static const char *const kMouse[] = {"", "left", "middle", "right", "x1", "x2"};
    static const char *const kWheel[] = {"up", "down", "left", "right"};
    char name[64];
    std::string label;
    switch (b.source) {
    case ZI_SOURCE_KEY: zi_source_format(&b, name, sizeof(name)); return text("input.source.key", {name + 4});
    case ZI_SOURCE_MOUSE_BUTTON:
        if (b.code >= 1 && b.code <= 5)
            return text(("input.source.mouse." + std::string(kMouse[b.code])).c_str());
        return text("input.source.mouse_button", {std::to_string(b.code)});
    case ZI_SOURCE_MOUSE_WHEEL:
        if (b.code < 4)
            return text(("input.source.wheel." + std::string(kWheel[b.code])).c_str());
        return text("input.source.wheel");
    case ZI_SOURCE_PAD_BUTTON:
        if (b.code < sizeof(kButtons) / sizeof(kButtons[0]))
            return text(("input.source.pad." + std::string(kButtons[b.code])).c_str());
        return text("input.source.pad_button", {std::to_string(b.code)});
    case ZI_SOURCE_PAD_AXIS_PLUS:
    case ZI_SOURCE_PAD_AXIS_MINUS:
        label = b.code < 6 ? text(("input.source.axis." + std::string(kAxes[b.code]) +
                                   (b.source == ZI_SOURCE_PAD_AXIS_PLUS ? ".plus" : ".minus"))
                                      .c_str())
                           : text("input.source.axis", {std::to_string(b.code)});
        if (b.threshold)
            label = text("input.source.threshold", {label, std::to_string(b.threshold)});
        if (b.dead_zone)
            label = text("input.source.dead_zone", {label, std::to_string(b.dead_zone)});
        return label;
    default: return "?";
    }
}

std::vector<InputConflict> input_conflicts(InputRuntime *rt, const std::string &id) {
    std::vector<ZiBinding> b = effective_bindings(rt, id);
    std::vector<InputConflict> out;
    for (size_t i = 0; i < b.size(); i++) {
        bool seen = false;
        for (const InputConflict &c : out)
            seen |= same_source(c.source, b[i]);
        if (seen)
            continue;
        InputConflict c;
        c.source = b[i];
        for (size_t j = i; j < b.size(); j++) {
            if (same_source(b[i], b[j]) &&
                std::find(c.controls.begin(), c.controls.end(), b[j].control) == c.controls.end())
                c.controls.push_back(b[j].control);
        }
        if (c.controls.size() > 1)
            out.push_back(c);
    }
    return out;
}

std::vector<int> input_conflicts_of(InputRuntime *rt, const std::string &id, const ZiBinding &b) {
    std::vector<int> out;
    for (const InputConflict &c : input_conflicts(rt, id)) {
        if (!same_source(c.source, b))
            continue;
        for (int control : c.controls) {
            if (control != b.control)
                out.push_back(control);
        }
    }
    return out;
}

int input_bind(InputRuntime *rt, const std::string &id, int control, const ZiBinding &source, bool replace) {
    if (control < 0 || control >= ZI_CONTROL_COUNT || is_keyboard_source(source.source) != (id == ZI_PROFILE_KEYBOARD))
        return Z_ERROR_INVALID_ARGUMENT;
    std::vector<ZiBinding> b = effective_bindings(rt, id);
    if (replace)
        b.erase(std::remove_if(b.begin(), b.end(), [&](const ZiBinding &x) { return x.control == control; }), b.end());
    for (const ZiBinding &x : b) {
        if (x.control == control && same_source(x, source))
            return Z_OK;
    }
    ZiBinding n = source;
    n.control = static_cast<uint8_t>(control);
    /* Placed after the control's other sources, so the text keeps them together in their order. */
    auto last = std::find_if(b.rbegin(), b.rend(), [&](const ZiBinding &x) { return x.control == control; });
    b.insert(last == b.rend() ? b.end() : last.base(), n);
    return write_bindings(rt, id, b);
}

int input_unbind(InputRuntime *rt, const std::string &id, int control, int which) {
    std::vector<ZiBinding> b = effective_bindings(rt, id);
    int seen = 0;
    for (size_t i = 0; i < b.size(); i++) {
        if (b[i].control != control)
            continue;
        if (seen++ == which) {
            b.erase(b.begin() + static_cast<std::ptrdiff_t>(i));
            return write_bindings(rt, id, b);
        }
    }
    return Z_ERROR_NOT_FOUND;
}

int input_clear(InputRuntime *rt, const std::string &id, int control) {
    std::vector<ZiBinding> b = effective_bindings(rt, id);
    b.erase(std::remove_if(b.begin(), b.end(), [&](const ZiBinding &x) { return x.control == control; }), b.end());
    return write_bindings(rt, id, b);
}

int input_reset_profile(InputRuntime *rt, const std::string &id) {
    InputProfileOptions *p = find_profile(rt, id);
    if (!p)
        return is_model(id) ? Z_OK : Z_ERROR_NOT_FOUND;
    /* The bindings last, so that a model is applied once it has nothing of its own. */
    for (ZcfgOption *o : {p->dead_zone, p->threshold, p->sensitivity, p->bindings}) {
        if (o)
            zcfg_reset(o);
    }
    save(rt);
    return Z_OK;
}

namespace {

int set_tuning(InputRuntime *rt, const std::string &id, ZcfgOption *InputProfileOptions::*field, int percent) {
    if (id == ZI_PROFILE_KEYBOARD)
        return Z_ERROR_INVALID_ARGUMENT;
    InputProfileOptions *p = editable(rt, id);
    if (!p)
        return Z_ERROR_INVALID_ARGUMENT;
    int result = zcfg_set_int(p->*field, percent);
    save(rt);
    return result;
}

} // namespace

int input_set_dead_zone(InputRuntime *rt, const std::string &id, int percent) {
    return set_tuning(rt, id, &InputProfileOptions::dead_zone, percent);
}

int input_set_threshold(InputRuntime *rt, const std::string &id, int percent) {
    return set_tuning(rt, id, &InputProfileOptions::threshold, percent);
}

int input_set_sensitivity(InputRuntime *rt, const std::string &id, int percent) {
    return set_tuning(rt, id, &InputProfileOptions::sensitivity, percent);
}

int input_set_keyboard_pad(InputRuntime *rt, int port) {
    int result = zcfg_set_int(rt->options->keyboard_pad, port >= 0 && port < ZI_PORTS ? port : 2);
    save(rt);
    return result;
}

int input_keyboard_pad(InputRuntime *rt) {
    int value = zcfg_get_int(rt->options->keyboard_pad);
    return value < ZI_PORTS ? value : -1;
}

std::string input_pad_gamepad(InputRuntime *rt, int port) {
    if (port < 0 || port >= ZI_PORTS)
        return "none";
    std::string rule = zcfg_get_string(rt->options->pad_gamepad[port]);
    return rule.empty() ? "auto" : rule;
}

int input_set_pad_gamepad(InputRuntime *rt, int port, const std::string &rule) {
    if (port < 0 || port >= ZI_PORTS || (rule != "auto" && rule != "none" && !valid_id(rule)))
        return Z_ERROR_INVALID_ARGUMENT;
    int result = zcfg_set_string(rt->options->pad_gamepad[port], rule.c_str());
    save(rt);
    return result;
}

int input_capture_begin(InputRuntime *rt, const std::string &id, int control, bool replace, uint64_t now_ns) {
    if (control < 0 || control >= ZI_CONTROL_COUNT || !valid_id(id))
        return Z_ERROR_INVALID_ARGUMENT;
    int result = zi_capture_begin(id.c_str(), now_ns + kInputCaptureNs);
    if (result != Z_OK)
        return result;
    rt->capturing = true;
    rt->capture_id = id;
    rt->capture_control = control;
    rt->capture_replace = replace;
    rt->capture_deadline = now_ns + kInputCaptureNs;
    return Z_OK;
}

int input_capture_update(InputRuntime *rt, uint64_t now_ns) {
    if (!rt->capturing)
        return ZI_CAPTURE_IDLE;
    ZiBinding b = {};
    int state = zi_capture_poll(now_ns, &b);
    if (state == ZI_CAPTURE_WAITING)
        return state;
    rt->capturing = false;
    if (state == ZI_CAPTURE_DONE) {
        int result = input_bind(rt, rt->capture_id, rt->capture_control, b, rt->capture_replace);
        if (result != Z_OK)
            zlog_write(rt->log, ZLOG_WARN, "the captured source cannot be bound (%d)", result);
    }
    return state;
}

void input_capture_cancel(InputRuntime *rt) {
    if (rt->capturing)
        zi_capture_cancel();
}

bool input_capturing(const InputRuntime *rt, std::string *id, int *control, uint64_t now_ns, uint64_t *left_ns) {
    if (!rt->capturing)
        return false;
    if (id)
        *id = rt->capture_id;
    if (control)
        *control = rt->capture_control;
    if (left_ns)
        *left_ns = now_ns < rt->capture_deadline ? rt->capture_deadline - now_ns : 0;
    return true;
}
