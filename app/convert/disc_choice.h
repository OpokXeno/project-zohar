/* The discs the player chose for a game on the launcher's main screen, kept in the file discs.txt of
 * the game's data folder so that a disc that was chosen and not converted yet is still offered at
 * the next start. The file holds a line "N=PATH" for each disc chosen, N from 1, in UTF-8. It is not
 * a setting: the launcher alone writes it, also while a game runs and writes the settings. */
#ifndef ZOHAR_APP_DISC_CHOICE_H
#define ZOHAR_APP_DISC_CHOICE_H

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

/* The path chosen for each disc of the game, empty for none. A missing file has none, and a line
 * that names no disc of the game is left out. */
std::vector<std::string> disc_choices_read(const std::string &folder, int disc_count);
/* Writes them, making the folder when it is missing. Returns false when the file cannot be written. */
bool disc_choices_write(const std::string &folder, const std::vector<std::string> &paths);
/* Whether the file or folder is there now: an image can be moved, a drive unplugged. */
bool disc_choice_present(const std::string &path);

enum DiscPresence { DISC_ABSENT = 0, DISC_THERE, DISC_CHECKING };
/* Asks whether a chosen disc is there without making the caller wait: a drive that sleeps or a network folder
 * that is gone can take long to answer. Each question has a thread of its own, which nobody waits for, and there
 * is never more than one for a path. */
class DiscLook {
public:
    /* Asks about the path, unless the question about it is still open. present is another one only in a test. */
    void ask(const std::string &path, bool (*present)(const std::string &) = disc_choice_present);
    /* The disc was just read. */
    void found(const std::string &path);
    /* The last answer. DISC_CHECKING when there is none yet, and when a disc that was there has not answered
     * for more than a second. One that was gone stays so until it is found. */
    DiscPresence state();

private:
    std::string path;
    std::shared_ptr<std::atomic<int>> answer; /* DISC_CHECKING until the thread answers, null without a question */
    std::chrono::steady_clock::time_point asked;
    DiscPresence last = DISC_ABSENT;
};

/* The name of the file or folder, shortened in its middle to at most the count of characters. */
std::string disc_choice_name(const std::string &path, size_t characters);

#endif
