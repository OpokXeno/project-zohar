/* The program's own controls: the keys and buttons that open the settings page, change the window,
 * speed up the game and so on, as opposed to the pad's controls that the game reads (zi.h). Each is
 * bindable to several sources (a key, a mouse button, a gamepad button, a trigger, or two of them
 * together), edited in the input screen and saved in the settings as input.program.NAME.
 *
 * HOW TO ADD A CONTROL. Three steps, and nothing else in the input code changes:
 *   1. Add one line to kProgramControls in program_controls.cpp: the name, the sources it has until
 *      the player changes them (the text of zi_source_format, several separated by spaces, or "" for
 *      none) and its flags.
 *   2. Add its two texts to app/lang/en.toml and es.toml: "input.program.NAME" (the label the input
 *      screen shows) and "settings.input.program.NAME" (the comment above its line in the settings
 *      file).
 *   3. Where the program can act on it, give the control's session a handler:
 *          program_controls_on(controls, "NAME", handler, user);
 *      The handler is called with down true when the control is pressed and with false when it is let
 *      go (a control that works while held, such as fast forward, needs both; one that acts once
 *      ignores the false). It returns true when it used the press, and then the press does not reach
 *      the game. A control with no handler does nothing.
 * Nothing else: the settings option, the input screen's row, the capture, the conflict warnings, the
 * reset buttons and the saved file all follow the table. */
#ifndef ZOHAR_APP_PROGRAM_CONTROLS_H
#define ZOHAR_APP_PROGRAM_CONTROLS_H

#include "zohar/zcfg.h"
#include "zohar/zi.h"
#include "zohar/zp.h"

#include <string>
#include <vector>

enum {
    /* Acts also while the overlay has the keyboard (a text field being typed in, the settings page).
     * Without it the control waits until the overlay lets the keys through. */
    PROGRAM_CONTROL_ALWAYS = 1,
    /* A gamepad button of this control does not act while the game's own bindings use that button,
     * so that the game keeps what it was given (the guide button opens the settings page only when
     * no control of the game is on it). */
    PROGRAM_CONTROL_YIELDS = 2,
    /* The press goes on to the game after the handler took it: the handler is still told of the release, but
     * its use of the press is not reported as used (the fast text control, whose button the game reads too). */
    PROGRAM_CONTROL_PASSES = 4
};

struct ProgramControlDef {
    const char *name;     /* the settings key's last part and the end of the interface strings' keys */
    const char *defaults; /* sources: "key:F1" or "key:Escape pad:guide", "" for none */
    int flags;            /* PROGRAM_CONTROL_ */
};

/* The table of the program's controls, in the order the input screen shows them. */
const ProgramControlDef *program_control_defs(int *count);
/* The index of a control by name, or -1. */
int program_control_index(const std::string &name);

/* Sources as text (several separated by spaces) and back. A source that is not understood is left out. */
std::string program_sources_format(const std::vector<ZiBinding> &sources);
std::vector<ZiBinding> program_sources_parse(const std::string &text);

/* The runtime: it keeps its own picture of the held keys, buttons and triggers from the events it is
 * given, finds the moment a control's sources are all held, and calls its handler. */
struct ProgramControls;
/* options: the controls' source options, in table order (InputOptions::program). They are followed. */
ProgramControls *program_controls_create(const std::vector<ZcfgOption *> &options);
void program_controls_destroy(ProgramControls *pc);
/* bool handler(void *user, bool down). The last handler given for a name replaces the earlier. */
typedef bool (*ProgramControlHandler)(void *user, bool down);
void program_controls_on(ProgramControls *pc, const char *name, ProgramControlHandler handler, void *user);
/* Decides for a YIELDS control whether the game's own bindings use a gamepad button now. */
typedef bool (*ProgramControlYield)(void *user, int device, const ZiBinding &source);
void program_controls_set_yield(ProgramControls *pc, ProgramControlYield yield, void *user);
/* Calls the handler of a control by name, as its press (down) or release did: for automation. Returns what the
 * handler returned, false when the control has none. */
bool program_controls_trigger(ProgramControls *pc, const char *name, bool down);
/* Gives an event to the controls. overlay_used: the overlay took the event (a control without
 * PROGRAM_CONTROL_ALWAYS then does not act on it). Returns true when a handler used a press made by
 * this event, which then goes no further. When several controls' sources are held at once the most
 * specific wins: a combination of two sources over a single one of them. */
bool program_controls_event(ProgramControls *pc, const ZpEvent *event, bool overlay_used);

#endif
