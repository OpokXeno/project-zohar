/* The folder the player chose to keep the program's files in (the user folder: data/, config/, mods/), remembered
 * across starts without a flag.
 *
 * The settings live inside the user folder, so the choice cannot be a setting. It is one line in the file
 * data-folder.txt of the system's own user folder (zp_default_root). At the start the program uses it as
 * --data-dir would, unless --data-dir is given or portable.txt sits beside the program. A line that names a folder
 * that is gone is ignored. */
#ifndef ZOHAR_APP_DATA_FOLDER_H
#define ZOHAR_APP_DATA_FOLDER_H

#include <filesystem>
#include <string>

/* Folder names cross the program as UTF-8 (the system folder chooser and zp_set_data_root); std::filesystem::path
 * reads a narrow string in the system code page on Windows, which turns a name with an accent into another folder.
 * These two convert at that edge. */
std::filesystem::path data_folder_path(const std::string &utf8);
std::string data_folder_string(const std::filesystem::path &path);

/* The remembered folder, or empty when none is set or it no longer exists. */
std::string data_folder_remembered();
/* Remembers folder, or forgets the choice when it is empty. False when the file could not be written. */
bool data_folder_remember(const std::string &folder);

#endif
