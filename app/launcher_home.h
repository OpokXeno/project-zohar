/* The launcher's main screen: the episodes and the menu Play, Settings, Mods and Quit, drawn with
 * RmlUi (zohar/zui.h) from ui/launcher.rml beside the program. The other pages of the launcher are
 * still its ImGui pages: the main screen asks for them through home_take_action.
 *
 * Input: Up and Down (keys, D-pad, left stick) change the episode, Left and Right move along the
 * menu, Enter or the bottom face button chooses. The pointer focuses a menu entry by pointing at it
 * and chooses it by a click; a click on an episode selects it. */
#ifndef ZOHAR_APP_LAUNCHER_HOME_H
#define ZOHAR_APP_LAUNCHER_HOME_H

#include "zohar/zp.h"
#include "zohar/zr_gpu.h"

#include <string>
#include <vector>

struct LauncherHome;

enum HomeAction { HOME_NONE = 0, HOME_PLAY, HOME_SETTINGS, HOME_MODS, HOME_QUIT };

/* One line of the episode list. */
struct HomeEpisode {
    std::string id;    /* the game module's id, which names the player's art: art/<id>.png */
    std::string title; /* the game's label */
    std::string state; /* one short line under the title */
    bool selectable = true;
};

/* Null when the document or its fonts cannot be loaded: the launcher then keeps its ImGui pages. */
LauncherHome *home_create(ZrGpuDevice *gpu, int width, int height, int log);
void home_destroy(LauncherHome *h);
void home_resize(LauncherHome *h, int width, int height);
/* Takes the event when it is the main screen's. */
bool home_event(LauncherHome *h, const ZpEvent *event);
/* Sets the list, the texts in the interface language and the line of the bar. Changes the document
 * only where something changed, so it can be called every frame. */
void home_update(LauncherHome *h, const std::vector<HomeEpisode> &episodes, const std::string &status);
/* The index of the selected episode in the list. */
int home_selected(const LauncherHome *h);
/* The entry chosen since the last call, once. */
HomeAction home_take_action(LauncherHome *h);
/* Focuses Play again, for when the main screen shows after another page. */
void home_reset_focus(LauncherHome *h);
/* Updates and draws the document into a list for zr_context_set_interface. */
const ZrGpuStyledList *home_build(LauncherHome *h);

#endif
