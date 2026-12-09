/* The picture behind the launcher's main screen for an episode, drawn once on the player's own
 * computer from the player's own converted data. The program holds only a recipe for each
 * episode: the scene, the frame, the free camera's place and how the picture sits on the screen.
 * No picture of a game is shipped.
 *
 * After a conversion, and when the data are there but the picture is missing or was drawn from an
 * older recipe, the program starts itself again, hidden: the game plays the recipe's scene from its
 * start without input, frame by frame, with the best graphics settings whatever the player chose,
 * and writes the recipe's frame to launcher-art.png in the game's data folder. launcher-art.txt beside
 * it names the recipe it was drawn from. */
#ifndef ZOHAR_APP_LAUNCHER_ART_H
#define ZOHAR_APP_LAUNCHER_ART_H

#include "zohar/zgame.h"

#include <functional>
#include <string>

struct ArtRecipe {
    const char *game;   /* the game module's id */
    const char *scene;  /* the scene, as --game-arg scene= takes it */
    int frame;          /* the frame of the picture in a run from the scene's start */
    const char *camera; /* the arguments of freecam.set */
    float shift;        /* the picture's left edge on the main screen, in parts of the window's width */
    float keep;         /* the right edge of what must show, from that edge, in parts of the picture's height:
                         * a narrow window moves the picture left to keep it in view */
};

/* The recipe of the game, or null for a game that has none. */
const ArtRecipe *art_recipe(const ZGameModule *game);
/* The picture's path in the game's data folder. */
std::string art_picture_path(const std::string &folder);
/* The picture is there and was drawn from the current recipe. */
bool art_current(const ZGameModule *game, const std::string &folder);
/* Removes the picture and its note, and what a stopped drawing left. */
void art_remove(const std::string &folder);

enum class ArtOutcome { Done, Stopped, Failed };
/* Draws the picture: runs the program hidden on the pack and waits for it. stop is asked about
 * twice a second and ends the run; progress gets an estimate from 0 to 1. Tries the best settings
 * first and, when that run fails, once more with lighter ones. Blocks: for a thread of its own. */
ArtOutcome art_draw(const ZGameModule *game, const std::string &folder, const std::string &pack,
                    const std::function<bool()> &stop, const std::function<void(float)> &progress, int log,
                    std::string *error);

#endif
