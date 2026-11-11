/* The input options of the program: the profiles of bindings per kind of device, their tuning,
 * and which device drives which pad. They live in the settings registry under input.*, with
 * descriptions that the saved file shows, and the input module follows every change at once.
 *
 * A profile's bindings are one text option in the form of zi_bindings_format. There are the
 * profiles of the keyboard and mouse, of any gamepad, and of each gamepad model that has one of
 * its own. A model's options start as "as the gamepad profile" field by field, so a model gets a
 * profile of its own only where it differs. The operations below are the remapping screen's:
 * the launcher's and the in-game settings page's. */
#ifndef ZOHAR_APP_INPUT_OPTIONS_H
#define ZOHAR_APP_INPUT_OPTIONS_H

#include "zohar/zcfg.h"
#include "zohar/zi.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

/* The value of a model's bindings option for a profile without any binding ("" is the gamepad
 * profile's bindings). */
#define INPUT_NO_BINDINGS "none"
/* How long a capture of a new source waits for a press. */
const uint64_t kInputCaptureNs = 5000000000ull;

struct InputProfileOptions {
    std::string id;                    /* ZI_PROFILE_KEYBOARD, ZI_PROFILE_GAMEPAD or a gamepad model */
    ZcfgOption *name = nullptr;        /* models: the name the pad gave, for whoever reads the file */
    ZcfgOption *bindings = nullptr;    /* zi_bindings_format text; a model's "" is the gamepad profile's */
    ZcfgOption *dead_zone = nullptr;   /* gamepads, percent; a model's -1 is the gamepad profile's */
    ZcfgOption *threshold = nullptr;   /* gamepads, percent; a model's -1 is the gamepad profile's */
    ZcfgOption *sensitivity = nullptr; /* gamepads, percent; a model's -1 is the gamepad profile's */
};

struct InputOptions {
    ZcfgRegistry *registry = nullptr;
    ZcfgOption *keyboard_pad = nullptr;                         /* 0 pad 1, 1 pad 2, 2 none */
    ZcfgOption *pad_gamepad[ZI_PORTS] = {};                     /* "auto", "none" or a model */
    std::vector<std::unique_ptr<InputProfileOptions>> profiles; /* keyboard, gamepad, then models */
};

/* Registers the options (once per registry), with the model profiles that the settings file at
 * settings_path holds (may be null or absent), so that a following zcfg_load reads them. */
void input_register_options(ZcfgRegistry *r, const char *settings_path, InputOptions *out);
/* The options of a profile, registering those of a model on first use. Null for an id that
 * cannot be a key of the settings file. */
InputProfileOptions *input_profile_options(InputOptions *o, const std::string &id);

/* What the input module is given from the options and keeps being given at each change. */
struct InputRuntime;
/* Applies the options to the input module (after zi_init and zi_set_actions) and follows them. */
InputRuntime *input_start(InputOptions *o, int log);
/* Stops following. The runtime stays allocated: the registry's change callbacks keep its address. */
void input_stop(InputRuntime *rt);
/* When set, each operation below writes the settings file at once. The program leaves it unset:
 * the launcher and a session write the file through the settings autosave (settings_view.h),
 * which follows every change of the registry. */
void input_set_save_path(InputRuntime *rt, const std::string &path);
/* The result of the last write: Z_OK, or the error, or Z_ERROR_NOT_FOUND before any. */
int input_last_save(const InputRuntime *rt);

/* ---- What the screen shows ---- */

/* Adds the English texts of the labels below to the interface strings (zstr.h), once. The labels
 * call it themselves. */
void input_register_strings();

/* The keyboard, the gamepad profile, then the models with options or connected now. */
std::vector<std::string> input_profile_ids(InputRuntime *rt);
/* "Keyboard and mouse", "Any gamepad", or the model's name with its id. */
std::string input_profile_label(InputRuntime *rt, const std::string &id);
/* A model with options of its own; the keyboard and gamepad profiles always are their own. */
bool input_profile_is_own(InputRuntime *rt, const std::string &id);
/* The bindings in effect for the profile, the gamepad profile's for a model without its own. */
std::vector<ZiBinding> input_bindings(InputRuntime *rt, const std::string &id);
ZiTuning input_tuning(InputRuntime *rt, const std::string &id);
/* A source in words, such as "Key Z", "Pad south button" or "Axis left trigger +". */
std::string input_source_label(const ZiBinding &b);
/* A source bound to more than one action of a profile, with those actions' controls. */
struct InputConflict {
    ZiBinding source;
    std::vector<int> controls;
};
std::vector<InputConflict> input_conflicts(InputRuntime *rt, const std::string &id);
/* The other controls of the profile that the source of b also drives. */
std::vector<int> input_conflicts_of(InputRuntime *rt, const std::string &id, const ZiBinding &b);

/* ---- Operations: each takes effect at once and is saved ---- */

/* Binds a source to a control: added to its sources, or in place of them with replace. A source
 * already bound to that control is not added twice. Sources of the wrong kind of device for the
 * profile are refused with Z_ERROR_INVALID_ARGUMENT. */
int input_bind(InputRuntime *rt, const std::string &id, int control, const ZiBinding &source, bool replace);
/* Removes one source (by its index among the control's sources) or all sources of a control. */
int input_unbind(InputRuntime *rt, const std::string &id, int control, int which);
int input_clear(InputRuntime *rt, const std::string &id, int control);
/* The keyboard and gamepad profiles go back to the built-in ones, a model to the gamepad profile. */
int input_reset_profile(InputRuntime *rt, const std::string &id);
/* Tuning of a gamepad profile, percent. A model's -1 follows the gamepad profile. */
int input_set_dead_zone(InputRuntime *rt, const std::string &id, int percent);
int input_set_threshold(InputRuntime *rt, const std::string &id, int percent);
int input_set_sensitivity(InputRuntime *rt, const std::string &id, int percent);
/* The pad of the keyboard and mouse, -1 for none. */
int input_set_keyboard_pad(InputRuntime *rt, int port);
int input_keyboard_pad(InputRuntime *rt);
/* A pad's gamepad: "auto", "none" or a model. */
int input_set_pad_gamepad(InputRuntime *rt, int port, const std::string &rule);
std::string input_pad_gamepad(InputRuntime *rt, int port);

/* Capture of a new source for a control of a profile: the next press of the profile's kind of
 * device is bound when input_capture_update sees it (added, or in place with replace). Escape
 * cancels, and so does the time limit of kInputCaptureNs. now_ns: zp_time_ns or the test's clock. */
int input_capture_begin(InputRuntime *rt, const std::string &id, int control, bool replace, uint64_t now_ns);
/* ZI_CAPTURE_WAITING while it waits, then the outcome once (DONE when bound), then IDLE. */
int input_capture_update(InputRuntime *rt, uint64_t now_ns);
void input_capture_cancel(InputRuntime *rt);
/* Whether a capture waits, with its profile, control and time left. */
bool input_capturing(const InputRuntime *rt, std::string *id, int *control, uint64_t now_ns, uint64_t *left_ns);

#endif
