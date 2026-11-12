/* The debug content registry seen from inside the debug infrastructure: the overlay lists the
 * panels, the console completes and explains the actions and lists the watch values. */
#ifndef ZOHAR_ZDBG_REGISTRY_H
#define ZOHAR_ZDBG_REGISTRY_H

#include "zohar/zdbg_content.h"

#include <string>
#include <vector>

namespace zdbg_registry {

struct Panel {
    std::string id, title_key, group, help_key;
    ZdbgAudience audience = ZDBG_FOR_DEVELOPER;
    void (*draw)(void *) = nullptr;
    void *user = nullptr;
    ZdbgUnavailable unavailable = nullptr;
    unsigned flags = 0;
};

struct Param {
    std::string name;
    ZdbgParamKind kind = ZDBG_PARAM_INT;
    int min = 0, max = 0, default_value = 0;
    int (*choices)(void *, ZdbgChoice *, int) = nullptr;
};

struct Action {
    std::string id, label_key, help_key;
    ZdbgAudience audience = ZDBG_FOR_DEVELOPER;
    std::vector<Param> params;
    ZdbgSafePoint safe_point = ZDBG_AT_ANY_FRAME;
    ZdbgUnavailable unavailable = nullptr;
    int (*run)(void *, const int *, const char *const *, char *, size_t) = nullptr;
    void *user = nullptr;
    unsigned flags = 0;
};

/* The panels in registration order. Main thread. */
const std::vector<Panel> &panels();
/* A copy of the actions in registration order, safe from any thread. */
std::vector<Action> actions();
/* The action of this id, copied. */
bool find_action(const std::string &id, Action *out);
/* The texts of the queued requests, in order. */
std::vector<std::string> pending_lines();
/* The choices of a CHOICE parameter now, or none. */
std::vector<ZdbgChoice> choices_of(const Action &action, const Param &param);

void remove_action(const std::string &id);

/* The named layouts (zdbg_add_layout), in registration order. */
struct Layout {
    std::string id, title_key;
    std::vector<std::string> panels;
};
const std::vector<Layout> &layouts();

/* The text of a key: the translation for a tester entry, the text itself for a developer one
 * (a developer entry's texts are plain English, which zstr_get gives back unchanged when it is
 * not a key). */
const char *text_of(const char *key_or_text);

/* The group's place in the menu bar: the order of ZDBG_GROUP_*, then the others. */
int group_rank(const std::string &group);

} // namespace zdbg_registry

/* The console and the watch panel (zdbg_console.cpp), added by the overlay. */
void zdbg_console_register(void);

#endif
