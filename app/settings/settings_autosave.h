/* The settings autosave of the launcher and of a session. A change goes through the registry, which
 * the running parts follow (display.h, input_options.h, ui_strings.h), and the autosave writes it to
 * the settings file. */
#ifndef ZOHAR_APP_SETTINGS_AUTOSAVE_H
#define ZOHAR_APP_SETTINGS_AUTOSAVE_H

#include "zohar/zcfg.h"

#include <string>

/* Writes the settings file whenever an option changes: changes are marked as they come and the
 * file is written at the next flush. Options registered later are followed from the next flush. */
struct SettingsAutosave;
/* Writes the changes made here into the file, which the launcher and a game beside it share. A session knows
 * only its own game's options, and the launcher may have made a control profile since: those stay. */
int settings_save(ZcfgRegistry *r, const std::string &path);
SettingsAutosave *settings_autosave_start(ZcfgRegistry *r, const std::string &path);
/* Writes the file when something changed since the last write. Returns true when it wrote. */
bool settings_autosave_flush(SettingsAutosave *a);
/* Z_OK, the error of the last write, or Z_ERROR_NOT_FOUND before any. */
int settings_autosave_result(const SettingsAutosave *a);
int settings_autosave_writes(const SettingsAutosave *a);

#endif
