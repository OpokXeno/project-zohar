/* The picture behind the launcher's main screen for an episode, drawn once on the player's own
 * computer from the player's own converted data. The program holds only a recipe for each
 * episode: the scene (Episode I) or place (Episodes II and III), the frame, the free camera's
 * place and how the picture sits on the screen. No picture of a game is shipped.
 *
 * An episode has several pictures. A conversion draws them all; those a stop or a new recipe leaves
 * are drawn in the background, one hidden run each, at the lowest priority, while the launcher has
 * nothing else to do. Each start shows another of those drawn.
 *
 * To draw one, the program starts itself again, hidden: the game plays the recipe's scene from its
 * start without input, frame by frame, with the best graphics settings whatever the player chose,
 * and writes the recipe's frame to the game's data folder: launcher-art.png for the first picture,
 * launcher-art-2.png and on for the others. The .txt file beside each names the recipe it was drawn
 * from. */
#ifndef ZOHAR_APP_LAUNCHER_ART_H
#define ZOHAR_APP_LAUNCHER_ART_H

#include "zohar/zgame.h"

#include <functional>
#include <string>
#include <vector>

struct ArtRecipe {
    const char *game;   /* the game module's id */
    int disc;           /* 1-based disc number whose data hold this scene */
    const char *scene;  /* the scene, as --game-arg scene= takes it */
    int frame;          /* the frame of the picture in a run from the scene's start */
    const char *camera; /* the arguments of freecam.set */
    float shift;        /* the picture's left edge on the main screen, in parts of the window's width */
    float keep;         /* the right edge of what must show, from that edge, in parts of the picture's height:
                         * a narrow window moves the picture left to keep it in view */
    bool quick;         /* the frames before the picture can be played small, with the settings switched at
                         * the end */
    bool no_bars;       /* the free camera's switch "no cut scene bars" (Episode III's cut scenes) */
};

/* The game's recipes: how many, and one of them (the first is drawn at the conversion), or null. */
int art_count(const ZGameModule *game);
const ArtRecipe *art_recipe(const ZGameModule *game, int index = 0);
/* A picture's path in the game's data folder. */
std::string art_picture_path(const std::string &folder, int index = 0);
/* The picture is there and was drawn from the current recipe. */
bool art_current(const ZGameModule *game, const std::string &folder, int index = 0);
/* The picture this start shows, among those drawn: another than the last start's when there are two or
 * more. Chosen at the first call and kept until the program ends; -1 for none. */
int art_shown(const ZGameModule *game, const std::string &folder);
/* Removes the pictures and their notes, and what a stopped drawing left. */
void art_remove(const std::string &folder);

enum class ArtOutcome { Done, Stopped, Failed };
/* Draws a picture: runs the program hidden, at the lowest priority when in the background, on the pack and waits for it. stop is asked about
 * twice a second and ends the run; progress gets an estimate from 0 to 1. Tries the best settings
 * first and, when that run fails, once more with lighter ones. Blocks: for a thread of its own. */
ArtOutcome art_draw(const ZGameModule *game, const std::string &folder, const std::string &pack, int index,
                    bool background, const std::function<bool()> &stop, const std::function<void(float)> &progress, int log,
                    std::string *error);
/* Draws one or more pictures that share the same scene in a single hidden run. */
ArtOutcome art_draw_batch(const ZGameModule *game, const std::string &folder, const std::string &pack,
                          const std::vector<int> &indices, bool background, const std::function<bool()> &stop,
                          const std::function<void(float)> &progress, int log, std::string *error);

#endif
