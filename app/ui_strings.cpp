/* The program's interface strings and the choice of the language. */
#include "ui_strings.h"

#include "input_options.h"

#include "zohar/zi.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zstr.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>

namespace {

/* The English texts. A {N} is filled by the code that shows the text, in the order given there. */
const ZstrEntry kStrings[] = {
    {"language.name", "English"},

    /* ---- The launcher ---- */
    {"launcher.data_ready", "Data ready ({1} files)."},
    {"launcher.play", "Play"},
    {"launcher.no_data", "Choose your own disc of this game ({1}) to convert its data."},
    {"launcher.disc", "Disc"},
    {"launcher.disc_hint", "Image file (iso, chd, cso, zso) or folder with the disc's files"},
    {"launcher.data", "Game data"},
    {"launcher.saves.need_data", "Convert the game's data first."},
    {"launcher.browse", "Browse"},
    {"launcher.disc_dialog", "Disc image"},
    {"launcher.convert", "Convert"},
    {"launcher.convert_again", "Convert again"},
    {"launcher.convert.reading", "Reading the disc"},
    {"launcher.convert.verifying", "Checking the written data"},
    {"launcher.convert.stop", "Stop"},
    {"launcher.convert.not_a_disc", "This file is not a disc image the program can read."},
    {"launcher.convert.ready", "The game data is ready."},
    {"launcher.convert.not_verified", "The written data did not pass verification:"},
    {"launcher.convert.stopped", "Stopped. Starting again continues where it stopped."},
    {"launcher.convert.failed", "The conversion failed."},
    {"launcher.convert.rendering", "Building the render pack"},
    {"launcher.convert.render_stopped",
     "Stopped while building the render pack. The data read from the disc is kept, and the render pack is "
     "built again from the beginning."},
    {"launcher.convert.render_failed", "The render pack could not be built:"},
    {"launcher.no_render_pack", "The render pack is missing. Build it to play."},
    {"launcher.build_render_pack", "Build the render pack"},
    {"launcher.settings", "Settings"},
    {"launcher.about", "About"},
    {"launcher.about_text",
     "Project Zohar is free software under the MIT license. It contains no game data: the data comes from your own "
     "disc. The third-party components and their license texts are in the folder licenses of the distribution, "
     "listed in licenses/README.md."},
    {"launcher.about_version", "Project Zohar version {1}"},
    {"launcher.about_components", "Third-party components"},
    {"launcher.about_component", "Component"},
    {"launcher.about_component_version", "Version"},
    {"launcher.about_notices", "License and notice texts"},
    {"launcher.quit", "Quit"},
    {"launcher.no_device", "No usable graphics device was found."},

    /* ---- Failures before a session starts ---- */
    {"session.start.no_memory", "The memory range for the game could not be reserved."},
    {"session.start.no_data", "The game data was not found. Add the game's disc in the launcher first."},
    {"session.start.no_window", "The window could not be created."},
    {"session.start.no_device", "No usable graphics device was found."},

    {"launcher.saves", "Saves"},
    {"launcher.saves.no_folder", "The save folder of the user's data cannot be opened."},
    {"launcher.saves.slot", "Slot {1}: written {2}"},
    {"launcher.saves.slot_backup", "Slot {1}: written {2} (from its backup)"},
    {"launcher.saves.slot_damaged", "Slot {1}: damaged"},
    {"launcher.saves.slot_other_data_set", "Slot {1}: a save of another release of the game, not read"},
    {"launcher.saves.none", "No saves."},
    {"launcher.saves.refresh", "Update the list"},
    {"launcher.saves.import_title", "Import"},
    {"launcher.saves.import_help",
     "Saves of the original game: a memory card image (with or without error correction), a folder card, a .psu "
     "file or a .max file. Each save goes to the slot of its number."},
    {"launcher.saves.checksum_mismatch",
     "The checksum of the .max file does not match its bytes. Its saves were read anyway, and each one was "
     "imported only if it passed the game's own check."},
    {"launcher.saves.source", "Source"},
    {"launcher.saves.source_dialog", "Card image or save file"},
    {"launcher.saves.replace", "Replace saves in used slots"},
    {"launcher.saves.import", "Import"},
    {"launcher.saves.import_unreadable", "The file cannot be read: {1}"},
    {"launcher.saves.imported",
     "Imported {1} of {2} saves of this game. {3} slots already held a save (replace them with the option above), "
     "{4} saves were damaged or not readable."},
    {"launcher.saves.export_title", "Export"},
    {"launcher.saves.export_slot", "Slot"},
    {"launcher.saves.format_psu", ".psu file"},
    {"launcher.saves.format_card", "Card image (added to it, or a new 8 MB card)"},
    {"launcher.saves.target", "Target"},
    {"launcher.saves.export", "Export"},
    {"launcher.saves.no_icons", "The icon files of a save come from the converted game data, which has none."},
    {"launcher.saves.exported", "The save was written."},
    {"launcher.saves.slot_empty", "The slot is empty."},
    {"launcher.saves.card_full", "The card image has no room for the save."},
    {"launcher.saves.not_a_card", "The target is not a card image."},
    {"launcher.saves.damaged", "The slot or the card image is damaged."},
    {"launcher.saves.not_written", "The file could not be written."},

    /* ---- The settings view and the in-game settings page ---- */
    {"settings.page.title", "Settings"},
    {"settings.page.hint", "F2 or a gamepad's guide button closes this page. The game goes on running."},
    {"settings.search", "Search the settings"},
    {"settings.help.hint", "Point at a setting to read what it does. Every change is saved at once."},
    {"settings.section.window", "Window"},
    {"settings.section.picture", "Picture"},
    {"settings.section.graphics", "Graphics"},
    {"settings.section.advanced", "Advanced"},
    {"settings.save_failed", "The settings file cannot be written."},
    {"settings.defaults", "Back to the defaults"},
    {"settings.note.restart", "Read at start: a change applies at the next start."},
    {"settings.note.restart_pending", "Changed: the new value applies at the next start. This game keeps the old one."},
    {"settings.note.next_scene", "A change applies at the next scene."},
    {"settings.note.vertex_stage_replaced",
     "This graphics card cannot do it: the processor does the work in this session (precise), or the graphics card "
     "with the processor's arithmetic (fast) when only very fast is missing. The choice stays saved."},
    {"settings.input.unavailable", "The input module is not running."},
    {"settings.group.video", "Display"},
    {"settings.group.ui", "Interface"},
    {"settings.group.input", "Input"},
    {"settings.group.files", "Files"},
    {"settings.group.game", "Game options ({1})"},
    {"settings.group.other", "Other ({1})"},
    {"settings.language.auto", "As the system ({1})"},
    {"settings.display.primary", "The primary display"},
    {"settings.display.entry", "{1}: {2}"},
    {"settings.display.absent", "not connected"},

    /* The labels of the options. Their descriptions come with the options. */
    {"settings.game.x1.limit.battle_file_areas.label", "Larger battle file areas"},
    {"settings.game.x1.fix.card_attack_palette.label", "Card game: fix the attack effect's colours"},
    {"settings.game.x1.debug.menus.label", "The original's debug menus"},
    {"settings.game.x1.debug.english.label", "Debug menus in English"},
    {"settings.video.window_mode.label", "Window mode"},
    {"settings.video.window_width.label", "Window width"},
    {"settings.video.window_height.label", "Window height"},
    {"settings.video.window_x.label", "Window left edge"},
    {"settings.video.window_y.label", "Window top edge"},
    {"settings.video.display.label", "Display"},
    {"settings.video.display_name.label", "Display name"},
    {"settings.video.exclusive_resolution.label", "Exclusive mode resolution"},
    {"settings.video.backend.label", "Graphics backend"},
    {"settings.video.vsync.label", "VSync"},
    {"settings.video.frame_limiter.label", "Frame limiter"},
    {"settings.video.field_rate.label", "Field rate"},
    {"settings.video.frame_rate.label", "Frame rate"},
    {"settings.video.scale.label", "Scaling"},
    {"settings.video.integer_aspect.label", "Integer scale proportions"},
    {"settings.video.aspect.label", "Picture shape"},
    {"settings.video.interface_width.label", "Interface width"},
    {"settings.video.filter.label", "Filter"},
    {"settings.video.line_blend.label", "Line blend"},
    {"settings.video.pause_unfocused.label", "Pause in the background"},
    {"settings.video.vertex_stage.label", "Model vertices"},
    {"settings.video.vertex_stage.choice.very_fast", "very fast"},
    {"settings.video.vertex_stage.choice.compare", "compare (developer)"},
    {"settings.video.lighting.label", "Lighting"},
    {"settings.video.lighting.choice.vertex", "per vertex (original)"},
    {"settings.video.lighting.choice.pixel", "per pixel"},

    {"settings.video.shadows.label", "Shadows"},
    {"settings.video.shadows.choice.original", "original"},
    {"settings.video.shadows.choice.dynamic", "dynamic (experiment)"},
    {"settings.video.shadow_quality.label", "Shadow detail"},
    {"settings.video.shadow_quality.choice.low", "low"},
    {"settings.video.shadow_quality.choice.medium", "medium"},
    {"settings.video.shadow_quality.choice.high", "high"},
    {"settings.video.shadow_strength.label", "Shadow strength"},
    {"settings.video.shadow_softness.label", "Shadow softness"},
    {"settings.ui.language.label", "Language"},
    {"settings.ui.font.label", "Font file"},
    {"settings.ui.font_size.label", "Font size"},
    {"settings.files.overrides.label", "Override folders and packs"},

    /* ---- The remapping screen ---- */
    {"input.intro",
     "A change takes effect at once, in a running game too, and is saved. The game reads two pads: each device "
     "drives one of them."},
    {"input.pads", "Pads"},
    {"input.bindings", "Bindings"},
    {"input.pad1", "pad 1"},
    {"input.pad2", "pad 2"},
    {"input.none", "none"},
    {"input.keyboard_drives", "Keyboard and mouse drive"},
    {"input.pad_gamepad", "Pad {1} gamepad"},
    {"input.pad_gamepad.auto", "the first free gamepad"},
    {"input.no_gamepad", "No gamepad is connected."},
    {"input.unknown_model", "a gamepad of unknown model"},
    {"input.gamepad_on_pad", "{1}: pad {2}"},
    {"input.gamepad_no_pad", "{1}: no pad"},
    {"input.dead_zone", "Stick dead zone"},
    {"input.dead_zone.help", "Travel of a stick read as rest. The game applies its own dead zone after it."},
    {"input.threshold", "Button threshold"},
    {"input.threshold.help", "Travel of an axis, such as a trigger, that presses the button bound to it."},
    {"input.sensitivity", "Stick sensitivity"},
    {"input.sensitivity.help", "The factor on a stick's travel: above 100% the full range is reached sooner."},
    {"input.conflicts.one",
     "{1} source drives more than one action. That is allowed: each of them is pressed together."},
    {"input.conflicts.many",
     "{1} sources drive more than one action. That is allowed: each of them is pressed together."},
    {"input.column.action", "Action"},
    {"input.column.sources", "Sources"},
    {"input.control_number", "control {1}"},
    {"input.source.also", "Also drives {1}. Click to remove it from {2}."},
    {"input.source.remove", "Click to remove it from {1}."},
    {"input.press", "press..."},
    {"input.set", "Set"},
    {"input.set.help", "The next press replaces the sources of {1}."},
    {"input.add", "Add"},
    {"input.add.help", "The next press is one more source of {1}."},
    {"input.clear", "Clear"},
    {"input.capture.keyboard",
     "Press a key, a mouse button or the mouse wheel for {1} ({2}). Escape cancels. {3} s left."},
    {"input.capture.gamepad",
     "Press a button, a trigger or a stick of the gamepad for {1} ({2}). Escape cancels. {3} s left."},
    {"input.capture.stop", "Stop waiting"},
    {"input.capture.done", "{1} now has: {2}."},
    {"input.capture.timed_out", "No press came in time: {1} is unchanged."},
    {"input.capture.cancelled", "Cancelled: {1} is unchanged."},
    {"input.model_shared", "This model uses the profile of any gamepad. A change here gives it a profile of its own."},
    {"input.gamepad_profile", "For every gamepad whose model has no profile of its own."},
    {"input.use_gamepad_profile", "Use the profile of any gamepad"},

    /* ---- Problem reports and the log file ---- */
    {"problems.report.saved", "The problem report is in {1}. Nothing was sent: send this folder by hand."},
    {"problems.report.partly", "The problem report is in {1}, but some of its files could not be written."},
    {"problems.report.failed", "The problem report could not be written: the folder {1} of the data folder "
                               "cannot be made."},
    /* The Performance and Speed panels of the debug overlay. */
    {"perf.title", "Performance"},
    {"perf.help",
     "How fast the program runs, measured over the last second: each figure with what is normal for it. "
     "Point at a row for what it measures."},
    {"perf.measuring", "Measuring: the first figures come after one second."},
    {"perf.deterministic",
     "Deterministic run (--step): the game runs as fast as it can and nothing waits, so the times here are "
     "not real-time figures."},
    {"perf.row.period", "Measured over"},
    {"perf.value.period", "{1} seconds"},
    {"perf.tip.period",
     "The figures below are averages over this time, renewed every second while the panels are shown."},
    {"perf.row.speed", "Game speed"},
    {"perf.value.speed", "{1} times the normal speed"},
    {"perf.value.speed_paused", "Paused"},
    {"perf.tip.speed",
     "The speed was changed with the Speed panel or its keys (F5 to F8). The game runs at its normal speed "
     "again with \"Normal speed\" or when the tester tools are switched off."},
    {"perf.row.logic", "Game frames"},
    {"perf.value.logic", "{1} per second, of {2} at this speed"},
    {"perf.value.logic_plain", "{1} per second"},
    {"perf.tip.logic",
     "The frames of the game's own logic. Green when the game keeps its pace, yellow or red when it falls "
     "behind because a frame took longer than it may."},
    {"perf.row.pictures", "Pictures shown"},
    {"perf.value.pictures", "{1} per second"},
    {"perf.tip.pictures",
     "How many pictures reached the window. The game draws one picture per game frame; the display "
     "settings may show it more often."},
    {"perf.row.present", "Time between pictures"},
    {"perf.value.present", "{1} ms on average, {2} ms for the slowest 1 %, {3} ms at worst"},
    {"perf.tip.present",
     "The time from one picture on the window to the next. Even times mean smooth motion; a few long ones "
     "are felt as stutters."},
    {"perf.row.work", "Game work per frame"},
    {"perf.value.work",
     "{1} ms on average ({2} % of the {3} ms a frame may take), {4} ms for the slowest 1 %, {5} ms at "
     "worst"},
    {"perf.value.work_plain", "{1} ms on average, {2} ms for the slowest 1 %, {3} ms at worst"},
    {"perf.tip.work",
     "The time the game and the program spend on one frame, without the wait for the next one. Green when "
     "every frame fits in its time, yellow when one did not, red when the slowest frames do not: then the "
     "game slows down."},
    {"perf.row.cpu", "Processor use"},
    {"perf.value.cpu", "{1} % of one core ({2} ms per frame)"},
    {"perf.tip.cpu",
     "The processor time of the whole program, every thread counted. The program runs several threads (the "
     "game, drawing, sound), so a figure above 100 % is normal: 100 % is one core busy, not the whole "
     "processor."},
    {"perf.row.memory", "Memory"},
    {"perf.value.memory", "{1} MiB for the program, {2} MiB of it the game's own"},
    {"perf.tip.memory",
     "The memory the program holds in the machine, and the part of it that the game's records take (the "
     "Memory panel shows them by scope)."},
    {"perf.row.gpu_memory", "Graphics card memory"},
    {"perf.value.gpu_memory", "{1} textures ({2} MiB), buffers {3} MiB, model arrays {4} MiB"},
    {"perf.tip.gpu_memory",
     "What the program keeps on the graphics card: the pictures of the models and menus, the buffers of "
     "each frame and the models kept there for the vertex stage."},
    {"perf.row.upload", "Sent to the card per frame"},
    {"perf.value.upload", "{1} KiB (another {2} KiB unchanged and not sent)"},
    {"perf.tip.upload",
     "The data sent to the graphics card for each frame. What did not change since the frame before is not "
     "sent again."},
    {"perf.row.draws", "Draw calls per frame"},
    {"perf.tip.draws",
     "How many times a frame asks the graphics card to draw. A few hundred are normal for this game."},
    {"perf.row.scene", "Scene per frame"},
    {"perf.value.scene", "{1} vertices, {2} triangles drawn"},
    {"perf.tip.scene",
     "The size of the 3D scene of a frame: the corners of the models' surfaces and the triangles that "
     "reach the picture."},
    {"perf.row.model_vertices", "Model vertices"},
    {"perf.value.model_vertices", "{1} on the graphics card, {2} on the processor (vertex stage: {3})"},
    {"perf.tip.model_vertices",
     "Where the models' corners are computed (the setting video.vertex_stage). Some models stay on the "
     "processor by design."},
    {"perf.row.vertex_work", "Vertex work per frame"},
    {"perf.value.vertex_work", "{1} ms on the processor, {2} ms on the graphics card"},
    {"perf.tip.vertex_work", "The time spent placing and lighting the models' corners."},
    {"perf.row.reads", "Game data read"},
    {"perf.value.reads", "{1} reads, {2} KiB, {3} ms"},
    {"perf.tip.reads",
     "The reads of the game's files during the last second: many while a place loads, none while the game "
     "plays."},
    {"perf.row.game", "Game"},
    {"perf.tip.game", "What the game is doing, in the game's words."},
    {"perf.frames.header", "Frame times"},
    {"perf.frames.work", "Game work of the last frames (the line: the {1} ms a frame may take)"},
    {"perf.tip.frames.work",
     "One point per game frame. Points above the line are frames that took longer than they may: the game "
     "falls behind there."},
    {"perf.frames.present", "Time between the last pictures (the line: {1} ms)"},
    {"perf.tip.frames.present", "One point per picture shown. A flat line is smooth motion; a peak is a stutter."},
    {"perf.frames.adapter", "Graphics card: {1} ({2})"},
    {"perf.frames.errors", "Graphics errors: {1}"},
    {"perf.tip.frames.errors",
     "Errors that the graphics card's driver reported. Any error is a defect of the program: note what was "
     "on screen."},
    {"perf.frames.pipelines", "Drawing programs prepared: {1}"},
    {"perf.tip.frames.pipelines",
     "The combinations of drawing states prepared on the graphics card so far. Each new one costs a little "
     "time once."},
    {"speed.title", "Speed"},
    {"speed.help",
     "Pause the game, run it one frame at a time, slow it down or speed it up. Only the program's clock "
     "changes: the game itself does not know, and a recording or a deterministic run is not changed."},
    {"speed.unavailable.step",
     "A deterministic run (--step) has no game speed: every frame runs as soon as the one before it ends."},
    {"speed.rate.quarter", "a quarter of the normal speed"},
    {"speed.rate.half", "half the normal speed"},
    {"speed.rate.normal", "the normal speed"},
    {"speed.rate.double", "twice the normal speed"},
    {"speed.rate.quadruple", "four times the normal speed"},
    {"speed.state.normal", "The game runs at its normal speed."},
    {"speed.state.paused", "Paused at game frame {1}."},
    {"speed.state.slow", "Slow motion: {1}."},
    {"speed.state.fast", "Fast forward: {1}."},
    {"speed.status.paused", "Paused (game frame {1}). F5 goes on, F6 runs one frame"},
    {"speed.status.slow", "Slow motion: {1}"},
    {"speed.status.fast", "Fast forward: {1}"},
    {"speed.movie",
     "A movie is playing: it follows its own sound, so a speed other than normal applies after it. Pausing "
     "works."},
    {"speed.frame", "Game frame: {1}"},
    {"speed.tip.frame",
     "The number of the game's logic frame since the start. The game runs about 30 of them a second."},
    {"speed.button.pause", "Pause (F5)"},
    {"speed.button.resume", "Go on (F5)"},
    {"speed.button.step", "One frame (F6)"},
    {"speed.button.normal", "Normal speed"},
    {"speed.tip.pause",
     "Holds the game between two frames. The picture and these panels stay, the sound stops until the game "
     "goes on."},
    {"speed.tip.step", "Runs one game frame and pauses again. Pauses first when the game runs."},
    {"speed.tip.normal", "Goes back to the normal speed and goes on if paused."},
    {"speed.choose", "Speed (F7 slower, F8 faster):"},
    {"speed.keys", "Keys while the tester tools are on: F5 pause or go on, F6 one frame, F7 slower, F8 faster."},
    {"speed.sound",
     "Sound: silent while paused. At the other speeds the sound keeps its own pace: the music keeps its "
     "tempo and pitch, and the sounds of the game come when the game asks for them."},
    {"speed.action.pause", "Pause the game"},
    {"speed.action.pause.help",
     "Holds the game between two logic frames: speed.pause, or speed.pause seconds=5 to go on by itself "
     "after 5 seconds."},
    {"speed.action.resume", "Let the game go on"},
    {"speed.action.resume.help", "Ends a pause: the game goes on at the speed chosen."},
    {"speed.action.step", "Run game frames one at a time"},
    {"speed.action.step.help",
     "Runs this many logic frames and pauses again (speed.step, speed.step frames=10). Pauses first when "
     "the game runs."},
    {"speed.action.set", "Change the game speed"},
    {"speed.action.set.help",
     "Runs the game slower or faster: speed.set speed=quarter, half, normal, double or quadruple."},
    {"speed.action.normal", "Normal game speed"},
    {"speed.action.normal.help", "The normal speed, and the game goes on if it is paused."},
    {"settings.action.set", "Change a setting"},
    {"settings.action.set.help", "settings.set option=video.aspect value=16:9 gives a setting a value, written as the settings file writes it. A setting that applies at once does so."},
    {"settings.action.set.done", "{1} is now {2}."},
    {"settings.action.set.unknown", "There is no setting {1}."},
    {"settings.action.set.refused", "{1} does not take the value {2}."},
    /* The game's tester panels of the debug overlay (games/x1/port/x1_debug_tester.c). */
    {"x1.debug.where.title", "Where am I"},
    {"x1.debug.where.help", "Where the play is now, in words: the place, the mode of the game, the party, the story position and the play time. Copy the sentence at the top into a bug report."},
    {"x1.debug.travel.title", "Travel"},
    {"x1.debug.travel.help", "Goes to any field place or event scene of the game, as the original's debug menu does with Run CF and Run event."},
    {"x1.debug.battle.title", "Battle"},
    {"x1.debug.battle.help", "Starts a battle of the game with the party and level you choose, as the original's battle test does. The field comes back when it ends."},
    {"x1.debug.party.title", "Party"},
    {"x1.debug.party.help", "Who has joined the party, who fights in the attack line and who leads, changed through the game's own party functions."},
    {"x1.debug.character.title", "Character"},
    {"x1.debug.character.help", "Level, experience, points, hit points and ether points of one character. The level rises as the settlement screen raises it."},
    {"x1.debug.items.title", "Money and items"},
    {"x1.debug.items.help", "The money and the items the party holds, changed as the shop buys and sells."},
    {"x1.debug.play_time.title", "Play time"},
    {"x1.debug.play_time.help", "The play time the game counts and shows on the save screen."},
    {"x1.debug.save.title", "Save anywhere"},
    {"x1.debug.save.help", "Opens the game's save screen where the player stands, as a save point does."},
    {"x1.debug.action.travel", "Travel to a place"},
    {"x1.debug.action.travel.help", "Goes to a field place (cfNNNN) or an event scene (evNNNN) at an entrance; -1 keeps the entrance the game has stored."},
    {"x1.debug.action.battle", "Start a battle"},
    {"x1.debug.action.battle.help", "Starts the monster set of a think file (think.set) with up to three party members, an optional level for them, the configuration screen's switches and gifts, and the battle pilot."},
    {"x1.debug.action.party_member", "Party member in or out"},
    {"x1.debug.action.party_member.help", "A member joins (join=1) or leaves (join=0) the party, as the scripts' setFriend and resetFriend do."},
    {"x1.debug.action.party_attack", "Attack line"},
    {"x1.debug.action.party_attack.help", "Puts a member who has joined into a slot of the attack line (1 to 3), or empties the slot with member=keep."},
    {"x1.debug.action.party_leader", "Party leader"},
    {"x1.debug.action.party_leader.help", "Makes a member of the attack line the leader that walks in the field, as the character menu does, when the story allows it."},
    {"x1.debug.action.level", "Raise the level"},
    {"x1.debug.action.level.help", "Raises a character to a level (2 to 99) one level at a time, as the settlement screen does after a battle: the parameters grow and the special techniques are learned. A level cannot go down."},
    {"x1.debug.action.experience", "Give experience"},
    {"x1.debug.action.experience.help", "Gives a character experience as a battle's share is given (at most 9,999,999 in all); the levels it reaches are gained."},
    {"x1.debug.action.points", "Set the points"},
    {"x1.debug.action.points.help", "Sets a character's tech, ether and skill points (0 to 9,999, the game's cap); -1 keeps one."},
    {"x1.debug.action.hp", "Set HP and EP"},
    {"x1.debug.action.hp.help", "Sets a character's hit points and ether points, at most the maxima the menus show; -1 keeps one."},
    {"x1.debug.action.recover", "Recover everyone"},
    {"x1.debug.action.recover.help", "Restores the hit points and ether points of every character and A.G.W.S., as a save point does."},
    {"x1.debug.action.money", "Set the money"},
    {"x1.debug.action.money.help", "Sets the party's money (0 to 999,999,999 G, the game's cap)."},
    {"x1.debug.action.give_item", "Give or take items"},
    {"x1.debug.action.give_item.help", "Adds (count above 0) or removes (count below 0) pieces of an item, as the shop does; the game keeps at most 99 of each."},
    {"x1.debug.action.play_time", "Set the play time"},
    {"x1.debug.action.play_time.help", "Sets the play time (at most 99:59:59, the game's cap), which then goes on counting from there."},
    {"x1.debug.action.save", "Save here"},
    {"x1.debug.action.save.help", "Opens the game's save screen where the player stands; a game loaded from it starts here."},
    {"x1.debug.gate.ready", "The field takes requests now."},
    {"x1.debug.gate.waits", "Requests wait: {1}"},
    {"x1.debug.gate.help", "Changes are made where the field would let the pause screen or the main menu open, so that no script, window or load is cut short. A request made earlier waits for that moment."},
    {"x1.debug.gate.pending", "{1} requests wait in the queue."},
    {"x1.debug.gate.last", "Last request: {1}. {2}"},
    {"x1.debug.gate.refused", "not done"},
    {"x1.debug.wait.not_field", "the game is not in a field place or an event now."},
    {"x1.debug.wait.event", "an event is playing."},
    {"x1.debug.wait.battle", "a battle is running."},
    {"x1.debug.wait.menu", "a menu or a debug screen is open."},
    {"x1.debug.wait.no_player", "the field has no player yet."},
    {"x1.debug.wait.script", "a script holds the player."},
    {"x1.debug.wait.gate", "the field has not reached the place where changes are made."},
    {"x1.debug.wait.taken", "an earlier request took this frame of the field (a travel, a battle, a new leader or the save screen)."},
    {"x1.debug.where.sentence", "Scene {1} ({2}), {3}: {4} Party: {5}. Story position {6}. Play time {7}."},
    {"x1.debug.where.outside", "The game is at the {1}."},
    {"x1.debug.where.in_control", "the player is in control."},
    {"x1.debug.where.map_named", "{2}, map {1}"},
    {"x1.debug.where.map_model", "map {1}, model {2}"},
    {"x1.debug.where.map_number", "map {1}"},
    {"x1.debug.where.no_map", "no map loaded"},
    {"x1.debug.where.leader", "{1} (leader)"},
    {"x1.debug.where.no_party", "nobody in the attack line"},
    {"x1.debug.where.mode", "Mode"},
    {"x1.debug.where.mode.help", "What the game is doing: a field place, an event, a battle, a menu or the title screen."},
    {"x1.debug.where.scene", "Scene"},
    {"x1.debug.where.scene_value", "{1}, script {2}"},
    {"x1.debug.where.scene.help", "The scene's id (cfNNNN a field place, evNNNN an event) and the name of its script, as the Travel panel and the scene= start argument take it."},
    {"x1.debug.where.place", "Place"},
    {"x1.debug.where.place.help", "The name the save screen gives this map, when the map has a save point; otherwise the map's number and the name of its model."},
    {"x1.debug.where.entrance", "Entrance"},
    {"x1.debug.where.entrance.help", "The entrance the scene was entered by. The scene's script decides where each entrance puts the player."},
    {"x1.debug.where.control", "Player"},
    {"x1.debug.where.control.help", "Whether the player can move now, or what holds the player. Changes from the test panels wait until the player is in control."},
    {"x1.debug.where.position", "Position"},
    {"x1.debug.where.position.help", "The player's position in the map, in the game's units."},
    {"x1.debug.where.party", "Attack line"},
    {"x1.debug.where.party.help", "The members who fight in battle, the leader marked."},
    {"x1.debug.where.story", "Story position"},
    {"x1.debug.where.story.help", "The game's scenario number, from the story flags: it decides what the menus allow (for example who may lead)."},
    {"x1.debug.where.play_time", "Play time"},
    {"x1.debug.where.play_time.help", "Hours, minutes and seconds played, as the save screen will show them. The game stops counting while it is paused."},
    {"x1.debug.where.money", "Money"},
    {"x1.debug.where.money.help", "The party's money in G, the game's currency; at most 999,999,999 G."},
    {"x1.debug.details", "Details"},
    {"x1.debug.attention", "careful"},
    {"x1.debug.mode.title", "title screen"},
    {"x1.debug.mode.card_game", "card game"},
    {"x1.debug.mode.casino", "casino"},
    {"x1.debug.mode.agws_game", "A.G.W.S. minigame"},
    {"x1.debug.mode.other", "another part of the program"},
    {"x1.debug.mode.init", "scene start"},
    {"x1.debug.mode.pause", "pause screen"},
    {"x1.debug.mode.field", "field"},
    {"x1.debug.mode.event", "event"},
    {"x1.debug.mode.battle", "battle"},
    {"x1.debug.mode.event_debug", "event debug screen"},
    {"x1.debug.mode.event_tools", "event tools"},
    {"x1.debug.mode.debug_menu", "debug menu"},
    {"x1.debug.state.battle", "Battle {2}, started from field place {1}"},
    {"x1.debug.state.battle_short", "battle {2}"},
    {"x1.debug.state.field", "Scene {1} ({2}), {3}: {4}"},
    {"x1.debug.choice.keep", "(keep)"},
    {"x1.debug.travel.intro", "Choose a scene and an entrance. Field places are cfNNNN, event scenes evNNNN."},
    {"x1.debug.travel.scene", "Scene"},
    {"x1.debug.travel.scene.help", "Every scene of the game data: type part of its id to filter the list."},
    {"x1.debug.travel.entrance", "Entrance"},
    {"x1.debug.travel.entrance.help", "Where the scene's script puts the player: the entrances a place accepts are the ones the story's own jumps use (zscript jumps lists them); -1 keeps the stored entrance, as the original's debug menu does."},
    {"x1.debug.travel.go", "Travel"},
    {"x1.debug.travel.event_warning", "An event writes story flags and goes on to the scene that follows it: the story moves for real."},
    {"x1.debug.travel.done", "Travelled to {1} by entrance {2}."},
    {"x1.debug.travel.done_keep", "Travelled to {1} by the stored entrance, {2}."},
    {"x1.debug.battle.intro", "A battle is a monster set of a think file: think 1, set 1 is the first test battle. The stage and the enemies come from the set."},
    {"x1.debug.battle.think", "Think file"},
    {"x1.debug.battle.think.help", "The number of data\\yamamoto\\think\\thinkNNN.bin, 0 to 99: the enemies' behaviour code."},
    {"x1.debug.battle.set", "Monster set"},
    {"x1.debug.battle.set.help", "The set of that file, 0 to 99: the enemies, their places and the stage."},
    {"x1.debug.battle.level", "Party level"},
    {"x1.debug.battle.level.help", "0 keeps the levels; 1 to 99 raises the attack line to that level by the settlement screen's level-up, then restores HP and EP."},
    {"x1.debug.battle.member", "Attack slot {1}"},
    {"x1.debug.battle.invincible_party", "Invincible party"},
    {"x1.debug.battle.invincible_enemies", "Invincible enemies"},
    {"x1.debug.battle.one_hit", "One-hit kills"},
    {"x1.debug.battle.kit", "Configuration screen gifts"},
    {"x1.debug.battle.kit.help", "The items, ethers, skills and equipment the original's battle configuration screen gives."},
    {"x1.debug.battle.pilot", "Battle pilot"},
    {"x1.debug.battle.pilot.help", "The program plays the party: it heals, revives, guards and attacks through the buttons."},
    {"x1.debug.battle.go", "Start the battle"},
    {"x1.debug.battle.warning", "Some think and set pairs need data the story provides and stop or hang, in the original as well."},
    {"x1.debug.battle.no_think", "There is no think file {1} in the game data."},
    {"x1.debug.battle.not_friend", "{1} has not joined the party."},
    {"x1.debug.battle.done", "Battle {1}.{2} is over: {3}"},
    {"x1.debug.battle.won", "the party won."},
    {"x1.debug.battle.lost", "the party lost."},
    {"x1.debug.battle.escaped", "the party escaped."},
    {"x1.debug.battle.ended", "it ended without a result."},
    {"x1.debug.party.member", "Member"},
    {"x1.debug.party.joined_column", "Joined"},
    {"x1.debug.party.line_column", "Attack line"},
    {"x1.debug.party.leader_column", "Leader"},
    {"x1.debug.party.joined.help", "Ticked: the member has joined the party. Untick to send the member away."},
    {"x1.debug.party.in_slot", "slot {1}"},
    {"x1.debug.party.put_in_slot", "Put this member into that slot of the attack line."},
    {"x1.debug.party.is_leader", "leads"},
    {"x1.debug.party.make_leader", "Make leader"},
    {"x1.debug.party.make_leader.help", "The leader walks in the field. The story allows only some leaders at some times; the result says when it does not."},
    {"x1.debug.party.empty_slot", "Empty slot {1}"},
    {"x1.debug.party.joined", "{1} has joined the party."},
    {"x1.debug.party.left", "{1} has left the party."},
    {"x1.debug.party.in_line", "{1} fights in the attack line: take them out of it first."},
    {"x1.debug.party.line_empty", "Slot {1} holds the last member of the attack line ({2}): the line cannot be empty."},
    {"x1.debug.party.line_gap", "Slot {1} would leave a gap in the attack line, and the game reads the line only up to its first empty slot ({2} was asked for). Fill or empty the slots in order."},
    {"x1.debug.party.leader_out", "The member of slot {1} leads the party: choose another leader first ({2} was asked for)."},
    {"x1.debug.party.already_in_line", "{2} is already in another slot of the attack line (slot {1} was asked for)."},
    {"x1.debug.party.slot_emptied", "Slot {1} of the attack line is empty now ({2} left it)."},
    {"x1.debug.party.slot_set", "{2} fights in slot {1} of the attack line."},
    {"x1.debug.party.not_friend", "{2} has not joined the party, so cannot take slot {1}."},
    {"x1.debug.party.leader_story", "The story does not let {1} lead now."},
    {"x1.debug.party.leader_not_in_line", "{1} is not in the attack line: only its members can lead."},
    {"x1.debug.party.leader_already", "{1} already leads the party."},
    {"x1.debug.party.leader_set", "{1} leads the party now."},
    {"x1.debug.character.who", "Character"},
    {"x1.debug.character.level", "Level"},
    {"x1.debug.character.level.help", "1 to 99. It rises with experience; it never goes down."},
    {"x1.debug.character.exp", "Experience"},
    {"x1.debug.character.exp.help", "All the experience gained, at most 9,999,999."},
    {"x1.debug.character.next", "Experience to the next level"},
    {"x1.debug.character.next.help", "What the character still needs for the next level."},
    {"x1.debug.character.hp", "Hit points (HP)"},
    {"x1.debug.character.ep", "Ether points (EP)"},
    {"x1.debug.character.hp.help", "Now and the most the character has without equipment; the menus add what the equipment gives."},
    {"x1.debug.character.points", "Tech / ether / skill points"},
    {"x1.debug.character.points.help", "The points the menus spend on techniques, ethers and skills; at most 9,999 each."},
    {"x1.debug.character.new_level", "New level"},
    {"x1.debug.character.raise", "Raise"},
    {"x1.debug.character.gain", "Experience to give"},
    {"x1.debug.character.give_exp", "Give"},
    {"x1.debug.character.tech", "Tech points (-1 keeps)"},
    {"x1.debug.character.ether", "Ether points (-1 keeps)"},
    {"x1.debug.character.skill", "Skill points (-1 keeps)"},
    {"x1.debug.character.set_points", "Set the points"},
    {"x1.debug.character.new_hp", "HP (-1 keeps)"},
    {"x1.debug.character.new_ep", "EP (-1 keeps)"},
    {"x1.debug.character.set_hp", "Set HP and EP"},
    {"x1.debug.character.recover", "Recover everyone"},
    {"x1.debug.character.level_down", "{1} is level {2}: the game has no way to lower it to {3}."},
    {"x1.debug.character.level_same", "{1} is already level {2}."},
    {"x1.debug.character.level_done", "{1} went from level {2} to level {3}."},
    {"x1.debug.character.exp_done", "{1} gained {2} experience and is level {3}."},
    {"x1.debug.character.points_done", "{1} has {2} tech, {3} ether and {4} skill points."},
    {"x1.debug.character.hp_done", "{1} has {2} HP and {3} EP."},
    {"x1.debug.character.recovered", "Every character and A.G.W.S. has full HP and EP."},
    {"x1.debug.items.money_now", "Money: {1} G"},
    {"x1.debug.items.money", "New amount (G)"},
    {"x1.debug.items.set_money", "Set the money"},
    {"x1.debug.items.category", "Kind"},
    {"x1.debug.items.category.item", "Items"},
    {"x1.debug.items.category.weapon", "Weapons"},
    {"x1.debug.items.category.ammo", "Ammunition"},
    {"x1.debug.items.category.accessory", "Accessories"},
    {"x1.debug.items.category.event_item", "Event items"},
    {"x1.debug.items.which", "Item"},
    {"x1.debug.items.count", "Pieces (below 0 takes)"},
    {"x1.debug.items.give", "Give"},
    {"x1.debug.items.name_column", "Held"},
    {"x1.debug.items.count_column", "Pieces"},
    {"x1.debug.items.of_99", "{1} of 99"},
    {"x1.debug.items.none_held", "The party holds nothing of this kind."},
    {"x1.debug.items.no_name", "The game has no item {1} of this kind."},
    {"x1.debug.items.done", "{1}: {2} before, {3} now."},
    {"x1.debug.money.done", "The money went from {1} G to {2} G."},
    {"x1.debug.play_time.now", "Play time now: {1}"},
    {"x1.debug.play_time.hours", "Hours"},
    {"x1.debug.play_time.minutes", "Minutes"},
    {"x1.debug.play_time.seconds", "Seconds"},
    {"x1.debug.play_time.set", "Set the play time"},
    {"x1.debug.play_time.done", "The play time is {1} now."},
    {"x1.debug.save.intro", "The save screen opens at once where the player stands, and the game is saved with the pad as at a save point. A game loaded from that save starts at this spot."},
    {"x1.debug.save.open", "Open the save screen"},
    {"x1.debug.save.closed", "The save screen was closed; the save screen itself says whether a save was written."},
    /* The game's tester panels, part 2: equipment, abilities, A.G.W.S., story flags, events and
     * movies, the collision display, the sound test and the text check. */
    {"x1.debug.battle.aborted", "Battle {1}.{2} was abandoned with the battle's debug abort, and the game loop ends."},
    {"x1.debug.none", "none"},
    {"x1.debug.equipment.title", "Equipment"},
    {"x1.debug.equipment.help", "A character's weapon and accessories, changed as the character menu changes them: only what that character may wear, taken from the item box and put back into it."},
    {"x1.debug.abilities.title", "Ethers, skills and tech attacks"},
    {"x1.debug.abilities.help", "What a character has learned and what is set in their slots. Learning uses the game's own learning functions; setting checks what the skill and tech menus check."},
    {"x1.debug.agws.title", "A.G.W.S."},
    {"x1.debug.agws.help", "The A.G.W.S. units: which the party owns, their frame and generator, and the frame's hit points."},
    {"x1.debug.story_flags.title", "Story flags"},
    {"x1.debug.story_flags.help", "The story flags by number, with the scripts of the game that read or write each one, and the flags that changed while this panel was open."},
    {"x1.debug.events.title", "Events and movies"},
    {"x1.debug.events.help", "Plays any event scene or movie of the game, and tells how to get back."},
    {"x1.debug.collision.title", "Collision display"},
    {"x1.debug.collision.help", "The original's own debug drawings of the field objects: collision boxes, object information, shot lines and model number tags."},
    {"x1.debug.sound_test.title", "Sound test"},
    {"x1.debug.sound_test.help", "Plays sound effects, voices and music by the game's own numbers through the game's own sound calls."},
    {"x1.debug.text_check.title", "Text check"},
    {"x1.debug.text_check.help", "Shows every entry of the game's text tables with its control codes written out in words."},
    {"x1.debug.action.equip_weapon", "Equip a weapon"},
    {"x1.debug.action.equip_weapon.help", "Puts a weapon from the item box in the character's hands, as the character menu does; the weapon held before goes back into the box."},
    {"x1.debug.action.equip_accessory", "Equip an accessory"},
    {"x1.debug.action.equip_accessory.help", "Puts an accessory from the item box in one of the character's three slots (0 takes it off), with the character menu's rules."},
    {"x1.debug.action.learn", "Learn an ability"},
    {"x1.debug.action.learn.help", "Teaches a character an ether, a skill or one of their own tech attacks with the game's learning functions. The ether menu's order of learning is not followed."},
    {"x1.debug.action.set_ability", "Set an ability in a slot"},
    {"x1.debug.action.set_ability.help", "Sets a learned ether, skill or tech attack in a slot (id 0 empties it). Skills and tech attacks are set once each, as their menus allow."},
    {"x1.debug.action.agws_own", "Own an A.G.W.S."},
    {"x1.debug.action.agws_own.help", "Gives the party an A.G.W.S. unit or takes it away, as the scripts and the shop do."},
    {"x1.debug.action.agws_part", "Fit an A.G.W.S. part"},
    {"x1.debug.action.agws_part.help", "Fits a frame or a generator to an A.G.W.S. unit, only one the shop would let that unit take."},
    {"x1.debug.action.agws_hp", "Set an A.G.W.S. frame's hit points"},
    {"x1.debug.action.agws_hp.help", "Sets the frame's hit points, at most its maximum; -1 repairs every unit as a save point does."},
    {"x1.debug.action.flag", "Set a story flag"},
    {"x1.debug.action.flag.help", "Writes a field of the story flags (bit, number of bits, value) as the scripts' setFlags does."},
    {"x1.debug.action.flags_copy", "Keep or restore the story flags"},
    {"x1.debug.action.flags_copy.help", "keep=1 keeps a copy of every story flag; keep=0 puts that copy back."},
    {"x1.debug.action.movie", "Play a movie"},
    {"x1.debug.action.movie.help", "Plays a movie of the game as the scripts do; the field goes on where it was when it ends."},
    {"x1.debug.action.travel_back", "Travel back"},
    {"x1.debug.action.travel_back.help", "Travels back to the field place and entrance the last travel left from."},
    {"x1.debug.action.display", "Collision display"},
    {"x1.debug.action.display.help", "Turns the original's debug drawings on and off: collision, objects, shots, tags."},
    {"x1.debug.action.sound_effect", "Play a sound effect"},
    {"x1.debug.action.sound_effect.help", "Plays effect number id of a loaded effect bank, as the scripts' Sound.effectPlay does."},
    {"x1.debug.action.sound_voice", "Play a voice"},
    {"x1.debug.action.sound_voice.help", "Plays voice file number id as the scripts' Sound.streamPlay does."},
    {"x1.debug.action.sound_music", "Play music"},
    {"x1.debug.action.sound_music.help", "Starts the music loaded on a channel, as the scripts' Sound.sequencePlay does."},
    {"x1.debug.action.sound_stop", "Stop the music and the voice"},
    {"x1.debug.action.sound_stop.help", "Stops every music channel and the voice stream."},
    {"x1.debug.equip.weapon", "Weapon"},
    {"x1.debug.equip.accessory_slot", "Accessory {1}"},
    {"x1.debug.equip.intro", "The lists show only what is in the item box and what this character may wear. Give an item first in the Money and items panel."},
    {"x1.debug.equip.weapons", "Weapons in the box this character can hold"},
    {"x1.debug.equip.accessories", "Accessories in the box this character can wear"},
    {"x1.debug.equip.no_weapons", "No weapon in the box fits this character."},
    {"x1.debug.equip.no_accessories", "No accessory in the box fits this character."},
    {"x1.debug.equip.slot", "Accessory slot"},
    {"x1.debug.equip.take_off", "Take off the accessory of this slot"},
    {"x1.debug.equip.fixed_weapon", "{1} keeps the same weapon: the character menu has no weapon list for them."},
    {"x1.debug.equip.cannot_hold", "{1} cannot hold {2}."},
    {"x1.debug.equip.cannot_wear", "{1} cannot wear {2} there."},
    {"x1.debug.equip.not_in_box", "{2} is not in the item box; give one first."},
    {"x1.debug.equip.weapon_done", "{1} holds {2} now; {3} went back into the box."},
    {"x1.debug.equip.weapon_new", "{1} holds {2} now."},
    {"x1.debug.equip.accessory_done", "{1} wears {2} in slot {4} now."},
    {"x1.debug.equip.accessory_off", "{1} took off {3} from slot {4}; it went back into the box."},
    {"x1.debug.equip.slot_empty", "Slot {4} of {1} was already empty."},
    {"x1.debug.ability.ether", "ether"},
    {"x1.debug.ability.skill", "skill"},
    {"x1.debug.ability.tech", "tech attack"},
    {"x1.debug.ability.ethers", "Ethers of the character"},
    {"x1.debug.ability.skills", "Skills of the character"},
    {"x1.debug.ability.techs", "Tech attacks of the character"},
    {"x1.debug.ability.kind", "Kind"},
    {"x1.debug.ability.slot", "Slot {1}"},
    {"x1.debug.ability.target_slot", "Slot to set"},
    {"x1.debug.ability.clear_slot", "Empty this slot"},
    {"x1.debug.ability.ether_rules", "The ether menu's weight limit and order of learning are not checked here."},
    {"x1.debug.ability.tech_rules", "The tech menu's checks of the target and the speed of each slot are not applied here."},
    {"x1.debug.ability.name_column", "Name"},
    {"x1.debug.ability.learned_column", "Learned"},
    {"x1.debug.ability.do_column", "Action"},
    {"x1.debug.ability.yes", "yes"},
    {"x1.debug.ability.no", "no"},
    {"x1.debug.ability.learn", "Learn"},
    {"x1.debug.ability.put_in_slot", "Set in the slot"},
    {"x1.debug.ability.no_name", "There is no {3} number {2} in the game's tables."},
    {"x1.debug.ability.not_theirs", "{2} is not a {3} of {1}."},
    {"x1.debug.ability.already", "{1} already knows the {3} {2}."},
    {"x1.debug.ability.learned", "{1} learned the {3} {2}."},
    {"x1.debug.ability.no_slot", "{1} has no {3} slot {4}."},
    {"x1.debug.ability.not_learned", "{1} has not learned {2} yet."},
    {"x1.debug.ability.already_set", "{2} is already set in another slot of {1}."},
    {"x1.debug.ability.set", "{1} has {2} in {3} slot {4} now."},
    {"x1.debug.ability.cleared", "{3} slot {4} of {1} is empty now."},
    {"x1.debug.agws.unit_column", "Unit"},
    {"x1.debug.agws.owned_column", "Owned"},
    {"x1.debug.agws.frame_column", "Frame"},
    {"x1.debug.agws.engine_column", "Generator"},
    {"x1.debug.agws.hp_column", "Frame hit points"},
    {"x1.debug.agws.unit", "Unit"},
    {"x1.debug.agws.part_kind", "Part"},
    {"x1.debug.agws.parts_intro", "Parts the shop would let this unit take:"},
    {"x1.debug.agws.new_hp", "New frame hit points (-1 repairs all)"},
    {"x1.debug.agws.set_hp", "Set the hit points"},
    {"x1.debug.agws.owned", "The party owns {1} now."},
    {"x1.debug.agws.given_up", "The party does not own {1} any more."},
    {"x1.debug.agws.no_part", "There is no part number {2}."},
    {"x1.debug.agws.part_does_not_fit", "{2} does not fit {1}."},
    {"x1.debug.agws.frame_set", "{1} has the frame {2} now."},
    {"x1.debug.agws.engine_set", "{1} has the generator {2} now."},
    {"x1.debug.agws.hp_done", "The frame of {1} has {2} hit points now."},
    {"x1.debug.flags.story", "Story position: {1}"},
    {"x1.debug.flags.index", "{1} flag calls found in {2} script volumes of the game."},
    {"x1.debug.flags.computed", "{1} calls compute their flag number while the game runs and are not listed."},
    {"x1.debug.flags.bit", "Flag (bit number)"},
    {"x1.debug.flags.count", "Bits"},
    {"x1.debug.flags.value_now", "Value now: {1}"},
    {"x1.debug.flags.scripts", "Scripts: {1}"},
    {"x1.debug.flags.no_scripts", "No script of the game names this flag with a fixed number."},
    {"x1.debug.flags.new_value", "New value"},
    {"x1.debug.flags.set", "Set"},
    {"x1.debug.flags.clear", "Clear"},
    {"x1.debug.flags.warning", "Flags drive the scripts: a change takes effect when a scene loads next, and a wrong flag can make the story skip or repeat a part. Keep a copy first."},
    {"x1.debug.flags.keep", "Keep a copy of all flags"},
    {"x1.debug.flags.restore", "Restore the copy"},
    {"x1.debug.flags.used", "Flags the scripts use"},
    {"x1.debug.flags.only_set", "Only flags that are not 0"},
    {"x1.debug.flags.field_column", "Flag"},
    {"x1.debug.flags.value_column", "Value"},
    {"x1.debug.flags.scripts_column", "Scripts"},
    {"x1.debug.flags.changes", "Changes while this panel was open"},
    {"x1.debug.flags.no_changes", "No flag changed yet."},
    {"x1.debug.flags.change", "Flag {1}: {2} to {3} (frame {4})"},
    {"x1.debug.flags.reads", "reads"},
    {"x1.debug.flags.writes", "writes"},
    {"x1.debug.flags.reads_writes", "reads and writes"},
    {"x1.debug.flags.outside", "Bits {1} to {1}+{2} lie outside the story flags."},
    {"x1.debug.flags.done", "Flag {1} ({2} bits) went from {3} to {4}."},
    {"x1.debug.flags.kept", "A copy of every story flag is kept."},
    {"x1.debug.flags.no_copy", "No copy of the story flags is kept yet."},
    {"x1.debug.flags.restored", "The story flags are as in the kept copy again."},
    {"x1.debug.events.intro", "An event scene plays until it hands over to the scene that follows it in the story, which may be another event. To come back, travel back to the field place you left (the button below) or to any place in the Travel panel."},
    {"x1.debug.events.event", "Event scene"},
    {"x1.debug.events.play", "Play the event"},
    {"x1.debug.events.back", "Back to {1}"},
    {"x1.debug.events.back_none", "No travel yet: there is no place to go back to."},
    {"x1.debug.events.movie", "Movie"},
    {"x1.debug.events.play_movie", "Play the movie"},
    {"x1.debug.events.movie_return", "A movie plays to its end, or until START and SELECT skip it, and the field goes on where it was."},
    {"x1.debug.events.no_origin", "No travel was made yet, so there is no place to go back to."},
    {"x1.debug.events.back_done", "Travelled back to {1} by entrance {2}."},
    {"x1.debug.movie.done", "The movie {1} was played."},
    {"x1.debug.display.intro", "These are the original's own debug drawings (the debug menu's field objects page and model number row). They draw over the picture while the field runs."},
    {"x1.debug.display.collision", "Collision boxes and trap spheres"},
    {"x1.debug.display.collision.help", "The collision boxes of the field objects and the spheres of the traps."},
    {"x1.debug.display.objects", "Object information"},
    {"x1.debug.display.objects.help", "Text beside each field object with its state."},
    {"x1.debug.display.shots", "Shot lines"},
    {"x1.debug.display.shots.help", "The path of each shot of the field."},
    {"x1.debug.display.tags", "Model number tags"},
    {"x1.debug.display.tags.help", "The number of each model beside it."},
    {"x1.debug.display.done", "The original's debug drawings were switched as asked."},
    {"x1.debug.display.not_drawn", "not shown"},
    {"x1.debug.display.not_feasible", "The ground the player walks on, the camera zones, the event triggers and the entrances have no drawing in the original. The panel World drawing draws them from the game's data."},
    {"x1.debug.sound.intro", "Sounds are played by the game's own numbers. Effects and music come from what the current place has loaded; loading other banks would replace the place's sounds."},
    {"x1.debug.sound.effects", "Sound effects"},
    {"x1.debug.sound.banks", "Loaded effect banks:"},
    {"x1.debug.sound.no_banks", "No effect bank is loaded."},
    {"x1.debug.sound.bank", "Bank"},
    {"x1.debug.sound.effect", "Effect number"},
    {"x1.debug.sound.volume", "Volume (0 to 127)"},
    {"x1.debug.sound.pan", "Pan (0 left, 64 centre, 127 right)"},
    {"x1.debug.sound.play_effect", "Play the effect"},
    {"x1.debug.sound.voices", "Voices"},
    {"x1.debug.sound.voice", "Voice number"},
    {"x1.debug.sound.voice.help", "The number of a voice file, data\\sound\\vda\\sNNNNNN; numbers from 1000000 are stereo files."},
    {"x1.debug.sound.play_voice", "Play the voice"},
    {"x1.debug.sound.music", "Music"},
    {"x1.debug.sound.no_music_loaded", "No music is loaded in this place."},
    {"x1.debug.sound.play_music", "Play the music of this channel"},
    {"x1.debug.sound.music_note", "Music of other places is loaded with those places: travel there to hear it."},
    {"x1.debug.sound.stop", "Stop the music and the voice"},
    {"x1.debug.sound.no_bank", "No effect bank is loaded in slot {1}."},
    {"x1.debug.sound.effect_done", "Effect {2} of bank {1} was played."},
    {"x1.debug.sound.no_voice", "There is no voice file number {1}."},
    {"x1.debug.sound.voice_done", "Voice {1} is playing."},
    {"x1.debug.sound.no_music", "No music is loaded on channel {1}."},
    {"x1.debug.sound.music_done", "The music of channel {1} is playing."},
    {"x1.debug.sound.stopped", "The music and the voice were stopped."},
    {"x1.debug.text.intro", "The game's own texts, each with the bytes as stored and as the font reads them: control codes are written in braces."},
    {"x1.debug.text.unit", "Table"},
    {"x1.debug.text.language", "Language"},
    {"x1.debug.text.language.help", "The languages that have the game's text tables: the game's own, and any translation mounted over it."},
    {"x1.debug.text.filter", "Filter"},
    {"x1.debug.text.no_table", "This table does not exist in this language."},
    {"x1.debug.text.key_column", "Key"},
    {"x1.debug.text.raw_column", "Stored bytes:"},
    {"x1.debug.text.shown_column", "As the font reads it"},
    {"x1.debug.text.code.1", "x"},
    {"x1.debug.text.code.2", "x"},
    {"x1.debug.text.code.3", "x"},
    {"x1.debug.text.code.4", "y"},
    {"x1.debug.text.code.5", "y"},
    {"x1.debug.text.code.6", "depth"},
    {"x1.debug.text.code.7", "nothing"},
    {"x1.debug.text.code.8", "position"},
    {"x1.debug.text.code.9", "tab"},
    {"x1.debug.text.code.10", "new line"},
    {"x1.debug.text.code.11", "reset style"},
    {"x1.debug.text.code.12", "colour"},
    {"x1.debug.text.code.13", "effect"},
    {"x1.debug.text.code.14", "effect parameters"},
    {"x1.debug.text.code.15", "blend"},
    {"x1.debug.text.code.16", "hex digits"},
    {"x1.debug.text.code.17", "number"},
    {"x1.debug.text.code.18", "scale"},
    {"x1.debug.text.code.19", "effect packet"},
    {"x1.debug.text.code.21", "setting"},
    {"x1.debug.text.code.23", "callback"},
    {"x1.debug.text.code.24", "small kana"},
    {"x1.debug.text.code.25", "style"},
    {"x1.debug.text.code.27", "glyph"},
    {"x1.debug.agws.hp_column.help", "The frame's hit points now and the maximum of its record; the maximum with the parts fitted is what the frame recovers to, and the result of a change says it."},
    {"x1.debug.text.reader", "Read the codes as"},
    {"x1.debug.text.reader.font", "the font (messages, windows)"},
    {"x1.debug.text.reader.labels", "the menus' label printer"},
    {"x1.debug.text.reader.help", "The game prints its texts with two printers that read the bytes below 32 differently: the font of messages and windows, and the small label letters of the menus (\\001Money is a right-aligned label there)."},
    {"x1.debug.text.right_aligned", "right aligned"},
    {"x1.debug.text.advance", "move on"},
    {"x1.debug.display.needs_debug", "The original prints the object information and the model number tags with its debug text, which shows only with the setting of the original's debug tools on (game.x1.debug.menus, or the game argument debug=1). Collision boxes and shot lines appear only where the place has field objects or shots."},

    /* The game's detectors: their problems, their names and their watch values
     * (games/x1/port/x1_detectors.c). */
    {"x1.problem.x1.script.guard", "A script asked for something that does not exist, and the port refused it"},
    {"x1.problem.x1.script.guard.advice", "The scene usually goes on. If something is missing or wrong right after, save a problem report."},
    {"x1.problem.x1.script.no_yield", "A script has been running for a long time without letting the game go on"},
    {"x1.problem.x1.script.no_yield.advice", "The game is probably stuck. Save a problem report, then close the game."},
    {"x1.problem.x1.script.wait", "A script has waited more than a minute for a character or the game, and it does not end"},
    {"x1.problem.x1.script.wait.advice", "The scene may be stuck. Wait a little longer; if nothing happens, save a problem report."},
    {"x1.problem.x1.scene.stall", "A scene has done nothing for more than a minute"},
    {"x1.problem.x1.scene.stall.advice", "The scene may be stuck. If pressing the buttons does not help, save a problem report."},
    {"x1.problem.x1.scene.load", "The game has been loading for more than 20 seconds"},
    {"x1.problem.x1.scene.load.advice", "Loading takes a few seconds. If the screen stays the same, save a problem report."},
    {"x1.problem.x1.battle.stall", "A battle has not gone on for a minute after the enemies' turn began"},
    {"x1.problem.x1.battle.stall.advice", "The battle may be stuck. If nothing moves, save a problem report and load the last save."},
    {"x1.problem.x1.heap.close", "The game's memory is almost full: the original game would run out of it soon"},
    {"x1.problem.x1.heap.close.advice", "The port goes on. Save a problem report so that this place can be checked."},
    {"x1.problem.x1.pool.full", "A table of the original game is full: the next character or effect may not appear"},
    {"x1.problem.x1.pool.full.advice", "The console has the same limit. Write down what is missing on the screen and save a problem report."},
    {"x1.problem.x1.nan", "A position of a character or of the camera became an invalid number"},
    {"x1.problem.x1.nan.advice", "This is a fault of the port: the console cannot make such a number. Characters may vanish. Save a problem report."},
    {"x1.problem.x1.runaway", "A character or the camera moved impossibly far away"},
    {"x1.problem.x1.runaway.advice", "Characters may vanish or the view may be wrong. Save a problem report."},
    {"x1.problem.x1.fell", "The player has been falling for seconds: the character may have left the floor of the place"},
    {"x1.problem.x1.fell.advice", "If the character does not come back, load the last save and save a problem report."},
    {"x1.problem.x1.softlock", "Buttons were pressed for 30 seconds and nothing in the game changed"},
    {"x1.problem.x1.softlock.advice", "The game may be stuck. Try the menu button; if nothing helps, save a problem report."},
    {"x1.problem.x1.sound.voices", "Many sounds played at once, and some were cut short to make room"},
    {"x1.problem.x1.sound.voices.advice", "The console cuts sounds the same way. Report it only if a sound you expected was missing."},
    {"x1.problem.x1.missing_native", "A script called a part of the game that the port does not have yet"},
    {"x1.problem.x1.missing_native.advice", "What happens next may be wrong. Save a problem report."},
    {"x1.problem.x1.save.read", "A saved game could not be read"},
    {"x1.problem.x1.save.read.advice", "The save may be damaged. Keep the save folder as it is and save a problem report."},
    {"x1.detector.script.guard", "Requests of the scripts that the port's guards refuse"},
    {"x1.detector.script.no_yield", "A script that never lets the game go on"},
    {"x1.detector.missing_native", "Parts of the game that the scripts call and the port lacks"},
    {"x1.detector.save.read", "Saved games that cannot be read"},
    {"x1.detector.script.wait", "Script waits for a character or the game that never end"},
    {"x1.detector.scene.stall", "Scenes that do nothing for a minute"},
    {"x1.detector.scene.load", "Loading that lasts more than 20 seconds"},
    {"x1.detector.battle.stall", "Battles that do not go on after an enemy turn"},
    {"x1.detector.limits", "The original game's memory and tables close to full"},
    {"x1.detector.values", "Invalid or impossibly far positions of characters and cameras"},
    {"x1.detector.fell", "The player falling out of a place"},
    {"x1.detector.softlock", "Buttons pressed for 30 seconds with nothing changing"},
    {"x1.detector.sound.voices", "Sounds cut short for want of a free voice"},
    {"x1.watch.script_heap", "Script memory in use"},
    {"x1.watch.work_area", "Work memory in use"},
    {"x1.watch.actors", "Characters in use"},
    {"x1.watch.effects", "Effects in use"},
    {"x1.watch.effect_lines", "Effect lines in use"},
    {"x1.watch.particles", "Effect particles in use"},
    {"x1.watch.voices", "Sound voices playing"},
    /* Drawing in the game's world: the panel, its actions and the game's layers. */
    {"world.title", "World drawing"},
    {"world.help", "Lines drawn over the game picture from the game's own data: the ground the characters walk on, the camera zones, the event triggers, the entrances and the characters. They only show what the game holds and change nothing in it."},
    {"world.intro", "Tick a layer to draw it over the game. The lines are drawn on top of the picture, or hidden by the walls in front of them while Hidden by walls is ticked. Pictures of the game alone (captures and their hash) never include them."},
    {"world.all_on", "All on"},
    {"world.all_off", "All off"},
    {"world.all", "every layer"},
    {"world.labels", "Labels"},
    {"world.none", "The game has no layers to draw."},
    {"world.figures", "{1} shapes, {2} of them in view"},
    {"world.done.all_on", "Every layer of the world drawing is on."},
    {"world.done.all_off", "Every layer of the world drawing is off."},
    {"world.done.unknown", "There is no layer named {1}."},
    {"world.done.on", "The layer {1} is drawn."},
    {"world.done.off", "The layer {1} is no longer drawn."},
    {"world.done.labels_on", "The labels of the world drawing are shown."},
    {"world.done.labels_off", "The labels of the world drawing are hidden."},
    {"world.action.layer", "Draw a layer in the world"},
    {"world.action.layer.help", "world.layer name=x1.walk_mesh on=1 draws the layer over the game picture, on=0 stops it; name=all switches every layer. The panel World drawing lists the layers."},
    {"world.action.labels", "Show the labels of the world drawing"},
    {"world.action.labels.help", "world.labels on=0 hides the names and numbers written beside the shapes, on=1 shows them again."},
    {"x1.world.need_field", "Only in a field place with its map loaded."},
    {"x1.world.walk_mesh.title", "Walk mesh"},
    {"x1.world.walk_mesh.help", "The triangles the characters walk on (the map's walk floors). Red edges stop a move: open edges and walls. Fills show the floor's kind: yellow runs a script when stepped on, cyan is walk only, magenta a ladder, blue a conveyor, green a height taken from a table, brown a footstep effect, red a wall. The player's floor is bright, the map's other floors are faint."},
    {"x1.world.camera_zones.title", "Camera zones"},
    {"x1.world.camera_zones.help", "The areas that choose the field camera: when the player walks into one, the camera changes to its number. Grey areas keep the camera in use. The zone of the camera in use is filled more strongly, and white lines are the borders between zones."},
    {"x1.world.triggers.title", "Event triggers"},
    {"x1.world.triggers.help", "The places that start a script. Yellow floor areas run it while the player stands on them. Event markers run it when the player crosses a line (red), presses the button at a line (orange), inside a circle (green) or a square (blue), or walks into a square (magenta). An arrow and a place name mean the script leaves for another place."},
    {"x1.world.entrances.title", "Entrances and exits"},
    {"x1.world.entrances.help", "Entrances are the points where the player appears when arriving, with the facing as an arrow; the one used to arrive is green. Exits are the triggers whose script goes to another place, in orange, with the place and entrance it goes to (cf0241:5 is entrance 5 of field place cf0241). Several destinations mean the story decides which one."},
    {"x1.world.actors.title", "Characters and their collision"},
    {"x1.world.actors.help", "Every character in use, with its collision circle, its facing and its slot and id. White is the player, orange the party, blue other people, green enemies, red other characters."},
    {"x1.world.zone_keep", "keeps the camera"},
    {"x1.world.camera", "camera"},
    {"x1.world.now", "now"},
    {"x1.world.area", "area"},
    {"x1.world.event", "event"},
    {"x1.world.entrance", "entrance"},
    {"x1.world.kind.none", "(never fires)"},
    {"x1.world.kind.line_button", "line, button"},
    {"x1.world.kind.line_touch", "line, crossing"},
    {"x1.world.kind.circle_button", "circle, button"},
    {"x1.world.kind.square_facing", "square, button, facing"},
    {"x1.world.kind.square_button", "square, button"},
    {"x1.world.kind.square_touch", "square, entering"},
    {"x1.world.original", "The original's own debug drawing of the field objects' collision boxes, the traps' spheres and the shot lines is switched in the panel Collision and triggers."},
    {"x1.world.on", "on"},
    {"x1.world.off", "off"},
    {"x1.world.open_original", "Open the original's switches"},
    {"x1.world.original_needs_tools", "That panel needs the tester tools (settings, Debugging)."},
    {"x1.world.open_world", "Open the world drawing"},
    {"x1.light.title", "Lighting"},
    {"x1.light.help", "The values that shape the look of the scene: its lights, the map's colour, the background, the fog, the lights of characters on lit floors and the hair wind. Every change is written as the game's own scripts and its light and wind editors write it, and can be undone with Restore."},
    {"x1.light.unchanged", "The scene's own values: nothing changed here."},
    {"x1.light.changed", "Changed in this scene:"},
    {"x1.light.restore", "Restore the scene's values"},
    {"x1.light.restore.help", "Writes back the values the scene had before the first change made here."},
    {"x1.light.hold", "Hold my values"},
    {"x1.light.hold.help", "Writes the changed values again before every frame is drawn, also when the scene's own scripts set them again."},
    {"x1.light.copy_actions", "Copy as actions"},
    {"x1.light.copy_actions.help", "Copies the current values as action lines, to paste into the console, a --debug-action argument or a report."},
    {"x1.light.copy_script", "Copy as script lines"},
    {"x1.light.copy_script.help", "Copies the current values in the form the original's light and wind editors wrote for the scene scripts."},
    {"x1.light.section.scene", "Scene lights"},
    {"x1.light.section.colours", "Map colour and background"},
    {"x1.light.section.fog", "Fog"},
    {"x1.light.section.floor", "Lights of characters on lit floors"},
    {"x1.light.section.points", "Point lights"},
    {"x1.light.section.wind", "Hair wind"},
    {"x1.light.section.other", "Not changed here"},
    {"x1.light.section.text", "Current values as text"},
    {"x1.light.scene.help", "The light set of the scene: an ambient colour and three parallel lights. The map and every character without a light of its own are lit by it. 1 is full strength, more is brighter."},
    {"x1.light.ambient", "Ambient"},
    {"x1.light.parallel", "Light"},
    {"x1.light.yaw", "Comes from (yaw)"},
    {"x1.light.yaw.help", "The compass direction the light comes from, in degrees: 0 from +z, 90 from +x."},
    {"x1.light.pitch", "Height"},
    {"x1.light.pitch.help", "How high above the horizon the light comes from, in degrees: 90 straight from above, negative from below."},
    {"x1.light.vector", "Direction vector:"},
    {"x1.light.map_color", "Map colour"},
    {"x1.light.map_color.help", "The colour the map is multiplied with (Stage.setColor). 1, 1, 1 leaves it as it is; values up to 10 brighten it."},
    {"x1.light.clear_color", "Background colour"},
    {"x1.light.clear_color.help", "The colour the picture is cleared with before the scene is drawn: it shows where no model covers the screen."},
    {"x1.light.fog.need_field", "Fog is set per field camera, only in a field place."},
    {"x1.light.fog.camera", "Fog of field camera {1}, the camera in use:"},
    {"x1.light.fog.none", "This camera has no fog."},
    {"x1.light.fog.add", "Add fog to this camera"},
    {"x1.light.fog.near", "Near"},
    {"x1.light.fog.far", "Far"},
    {"x1.light.fog.min", "Fog at near"},
    {"x1.light.fog.max", "Fog at far"},
    {"x1.light.fog.amount.help", "How much of the fog colour covers a model at that distance: 0 none, 1 all."},
    {"x1.light.fog.color", "Fog colour"},
    {"x1.light.floor.help", "Characters standing on a lit floor of the map (shown by the world layer Floor lights) take one of sixteen light sets instead of the scene's. The scenes' scripts set them."},
    {"x1.light.floor.users", "Characters lit by a floor light now:"},
    {"x1.light.floor.no_users", "No character stands on a lit floor now."},
    {"x1.light.floor.slot", "Light set"},
    {"x1.light.actor", "Actor"},
    {"x1.light.point", "Point light"},
    {"x1.light.point.none", "No point light is on."},
    {"x1.light.point.help", "Point lights are set by the scenes' scripts for the whole scene or for one character; they are shown here and in the world layer Lights, not changed."},
    {"x1.light.wind.mode", "Wind"},
    {"x1.light.wind.keep", "keep"},
    {"x1.light.wind.off", "off"},
    {"x1.light.wind.directional", "from a direction"},
    {"x1.light.wind.point", "from a point"},
    {"x1.light.wind.vector.help", "x, y, z: the direction of a wind from a direction, or the point a wind blows from; w: its strength."},
    {"x1.light.wind.power", "Shake strength"},
    {"x1.light.wind.time", "Shake speed"},
    {"x1.light.wind.time.help", "How fast the wind's shake swings, from -6.28 to 6.28."},
    {"x1.light.other", "Fades, the full-screen tints of transitions, the blur of distant parts (the camera's defocus) and the colour filters of single characters are timed effects run by the scene's scripts: changing them would change how the scene runs, so this panel leaves them alone."},
    {"x1.light.note.edited", "Changed here; the scene has not set it again."},
    {"x1.light.note.overwritten", "The scene's own code set this again after your change ({1} frames). Use Hold my values to keep yours."},
    {"x1.light.note.held", "The scene sets this again every frame ({1} frames); your values are written again before each frame is drawn."},
    {"x1.light.kind.scene", "scene lights"},
    {"x1.light.kind.map", "map colour"},
    {"x1.light.kind.clear", "background"},
    {"x1.light.kind.fog", "fog"},
    {"x1.light.kind.floor", "floor lights"},
    {"x1.light.kind.wind", "hair wind"},
    {"x1.light.bad_numbers", "The value of {1} is not a list of numbers of the right length."},
    {"x1.light.nothing", "Nothing to change: give at least one of {1}."},
    {"x1.light.ambient_no_direction", "The ambient light (index 0) has no direction."},
    {"x1.light.done.light", "Scene light {1} set: {2}."},
    {"x1.light.done.floor", "Floor light set {1}, light {2} set: {3}."},
    {"x1.light.done.map", "Map colour set: {1}."},
    {"x1.light.done.clear", "Background colour set: {1}."},
    {"x1.light.done.fog", "Fog of camera {1} set: {2}."},
    {"x1.light.done.wind", "Hair wind set: {1}."},
    {"x1.light.restore.done", "The scene's own lighting values are back."},
    {"x1.light.restore.nothing", "Nothing was changed in this scene."},
    {"x1.light.hold.on", "The changed values are held."},
    {"x1.light.hold.off", "The changed values are no longer held."},
    {"x1.light.hold.nothing", "Nothing was changed in this scene to hold."},
    {"x1.light.text.done", "The lighting values were written to the log."},
    {"x1.light.text.actions", "as actions"},
    {"x1.light.text.script", "as script lines"},
    {"x1.light.action.light", "Set a scene light"},
    {"x1.light.action.light.help", "index 0 is the ambient light, 1 to 3 the parallel lights. color=R,G,B (1 is full), dir=X,Y,Z (towards the light) or yaw= and pitch= in degrees."},
    {"x1.light.action.floor_light", "Set a floor light"},
    {"x1.light.action.floor_light.help", "slot 1 to 16 is the light set, index and the values as for x1.light."},
    {"x1.light.action.map_color", "Set the map colour"},
    {"x1.light.action.map_color.help", "color=R,G,B: the colour the map is multiplied with, 1 leaves it as it is."},
    {"x1.light.action.clear_color", "Set the background colour"},
    {"x1.light.action.clear_color.help", "color=R,G,B from 0 to 255."},
    {"x1.light.action.fog", "Set the fog"},
    {"x1.light.action.fog.help", "camera (-1 for the camera in use) or all=1; near=, far=, min= and max= (the fog amount at near and far, 0 to 1), color=R,G,B from 0 to 255."},
    {"x1.light.action.wind", "Set the hair wind"},
    {"x1.light.action.wind.help", "mode=off, directional or point; vector=X,Y,Z,W; power= and time= for the shake."},
    {"x1.light.action.restore", "Restore the scene's lighting"},
    {"x1.light.action.restore.help", "Writes back what the scene had before the first lighting change."},
    {"x1.light.action.hold", "Hold the lighting changes"},
    {"x1.light.action.hold.help", "on=1 writes the changed values again before every frame is drawn."},
    {"x1.light.action.text", "Write the lighting values to the log"},
    {"x1.light.action.text.help", "form=actions or script."},
    {"x1.world.need_battle", "Only while a battle runs."},
    {"x1.world.need_world", "Only in a field place or a battle."},
    {"x1.world.npc_ground.title", "Ground of other characters"},
    {"x1.world.npc_ground.help", "The ground the map's other characters walk on (record 0): red is a wall, a coloured area a territory a character must stay in."},
    {"x1.world.enemy_ground.title", "Ground of enemies"},
    {"x1.world.enemy_ground.help", "The ground the field's enemies walk on (record 4): red is a wall, each coloured area a territory an enemy keeps to."},
    {"x1.world.footsteps.title", "Footstep sounds"},
    {"x1.world.footsteps.help", "The ground materials that change the sound of the player's footsteps (record 3)."},
    {"x1.world.floor_lights.title", "Floor lights"},
    {"x1.world.floor_lights.help", "The areas where a character takes one of the light sets of the floor lights instead of the scene's light (record 6), in the colour of the set's first light."},
    {"x1.world.placements.title", "Placement points"},
    {"x1.world.placements.help", "The points the scene scripts put characters on (groups 4 and 5, a circle with a facing) and effects on (group 6, a small sphere)."},
    {"x1.world.lights.title", "Lights"},
    {"x1.world.lights.help", "The scene's three parallel lights as arrows that come from where the light comes from, in their colours, the ambient colour, point lights as spheres and the floor light each character takes."},
    {"x1.world.skeletons.title", "Skeletons"},
    {"x1.world.skeletons.help", "The joints of the characters near the player as lines from each joint to its parent. Green for bodies, yellow for faces and parts bound to a body."},
    {"x1.world.joint_numbers.title", "Joint numbers"},
    {"x1.world.joint_numbers.help", "The number of each joint of the characters near the player. The skeleton files have no joint names."},
    {"x1.world.battle_units.title", "Battle units"},
    {"x1.world.battle_units.help", "Each unit of the battle with its slot (0 to 2 the party, 3 to 7 the enemies), its facing and its position number. A white line leads to where its command sends it, a yellow line to the unit it aims at. Grey units are down."},
    {"x1.world.battle_stage.title", "Battle positions and camera"},
    {"x1.world.battle_stage.help", "The places units stand on, as crosses with their number and line (blue the party's side, red the enemies'), and the battle camera's target as a sphere with a line to the camera."},
    {"x1.world.wall", "wall"},
    {"x1.world.territory", "territory"},
    {"x1.world.footstep", "footstep sound"},
    {"x1.world.floor_light", "floor light"},
    {"x1.world.place_character", "character point"},
    {"x1.world.place_effect", "effect point"},
    {"x1.world.slot", "slot"},
    {"x1.world.party", "party"},
    {"x1.world.enemy", "enemy"},
    {"x1.world.position", "position"},
    {"x1.world.camera_target", "camera target"},
    {"x1.world.light", "light"},
    {"x1.world.ambient", "ambient"},
    {"x1.world.point_light", "point light"},
    {"x1.world.face_of", "face of"},
    {"x1.world.bound_to", "bound to"},
    {"x1.world.label_range", "Labels within (m, 0 all)"},
    {"x1.world.label_range.help", "Labels farther than this from the player (in a battle from the camera's target) are left out, so that crowded places stay readable."},
    {"x1.world.label_range.done", "Labels are shown within {1} m of the player."},
    {"x1.world.label_range.all", "Every label is shown."},
    {"x1.world.action.label_range", "Labels near the player"},
    {"x1.world.action.label_range.help", "metres=N shows only labels within N metres of the player; 0 shows all."},
    {"x1.world.script_actors.title", "Scripts on characters"},
    {"x1.world.script_actors.help", "Over each character a script drives: the script thread (class and method) and what it waits for now. A thread is tied to a character when it is the character's own thread or when it waits for the character's move, motion or signal; a scene that moves a character without waiting for it is not seen. Over the player: held (a script or an event has taken control away) or free."},
    {"x1.world.script.held", "held"},
    {"x1.world.script.free", "free"},
    {"x1.world.script.running", "running"},
    {"x1.world.script.idle", "idle"},
    {"x1.world.script.done", "done"},
    {"x1.world.script.faulted", "stopped by an error"},
    {"x1.world.script.timer", "timer, frames left:"},
    {"x1.world.script.wait_thread", "waits for another thread"},
    {"x1.world.script.wait_window", "waits for a message window"},
    {"x1.world.script.wait_actor", "waits for the move or motion of actor"},
    {"x1.world.script.wait_signal", "waits for the signal of actor"},
    {"x1.world.script.wait_game", "waits for the game state"},
    {"x1.world.script.waiting", "waiting"},
    {"x1.world.script.in_call", "in"},
    /* The render views (base.render_views) and the world drawing hidden by walls. */
    {"views.title", "Render views"},
    {"views.help", "Other ways to show the game picture, for finding what draws a wrong pixel: the triangles as lines, the depth, the textures alone or none, how often each pixel is drawn, the blend of each draw, or only the first draws of the picture. They only change what the window shows, never the game."},
    {"views.intro", "Choose how the game picture is shown. The game goes on as usual: only the window shows the view, and a capture taken while a view is on saves the view. Pause the game (F5 or the Speed panel) to look at one picture: the view is drawn again whenever a setting changes."},
    {"views.no_renderer", "There is no picture to show views of in this run."},
    {"views.mode.normal", "Normal"},
    {"views.mode.normal.help", "The picture as the game draws it, with the switches below."},
    {"views.mode.wireframe", "Wireframe"},
    {"views.mode.wireframe.help", "The edges of every triangle the picture is made of, on black. Yellow is the 2D interface, cyan the effects drawn from a copy of the picture, the scene in one color per vertex program family."},
    {"views.mode.wireframe_over", "Wireframe over the picture"},
    {"views.mode.wireframe_over.help", "The same edges drawn over the normal picture."},
    {"views.mode.depth", "Depth"},
    {"views.mode.depth.help", "The depth buffer as grey: near is light, far is dark, dark blue where nothing was drawn."},
    {"views.mode.no_textures", "No textures"},
    {"views.mode.no_textures.help", "Every draw without its texture: the vertex colors and the lighting alone. Cut-outs drawn with the texture's alpha become solid."},
    {"views.mode.textures_only", "Textures only"},
    {"views.mode.textures_only.help", "The textures without the vertex colors and the lighting. Draws without a texture are mid grey."},
    {"views.mode.overdraw", "Overdraw"},
    {"views.mode.overdraw.help", "How many draws wrote each pixel, as a heat ramp: blue once, then cyan, green, yellow, red, and white at the chosen count and more."},
    {"views.mode.states", "Blend and tests"},
    {"views.mode.states.help", "Each draw tinted by what it does with the picture: its blend, its alpha test and whether it writes the depth."},
    {"views.mode.layout", "Interface layout"},
    {"views.mode.layout.help", "Each interface draw tinted by where it is anchored across a wide picture: green in the middle, blue to the left edge, red to the right edge, yellow from edge to edge, purple scaled to fill, grey in the picture's own coordinates. White lines mark the sides of the original picture, yellow lines the interface width."},
    {"views.depth.linear", "Even distances"},
    {"views.depth.linear.help", "On: the grey follows the distance from the camera evenly, worked out from the camera's projection. Off: the depth as the buffer stores it, which crowds the far part of the scene into the dark end."},
    {"views.depth.range", "Far end"},
    {"views.depth.range.help", "Where the ramp reaches black, as a share of the way from the nearest thing in the picture to the farthest. Lower it to spread the near part of the scene over more greys."},
    {"views.depth.planes", "In this picture: the nearest at distance {1}, the farthest at {2} (in the game's units). The 2D interface does not take part."},
    {"views.depth.planes_raw", "In this picture: stored depths from {1} (nearest) to {2} (farthest). The 2D interface does not take part."},
    {"views.depth.no_view", "This picture has no 3D camera: the stored depth is shown, from the nearest to the farthest drawn."},
    {"views.heat.max", "White at"},
    {"views.heat.legend", "Black: no draw. Blue: one draw. Then cyan, green, yellow and red as the count grows, white at the chosen count. Every pixel a draw covers counts, pixels its alpha test discards do not."},
    {"views.wire.legend", "Yellow: the 2D interface. Cyan: effects drawn from a copy of the picture. The scene: one color per vertex program family."},
    {"views.wire.indices", "This graphics card cannot draw triangles as lines: the edges are drawn from the triangles' corners instead."},
    {"views.wire.card_missing", "This graphics card cannot draw triangles as lines, and the scene's vertices are computed on the card (setting video.vertex_stage): those draws are left out of the wireframe. Choose the precise vertex stage to see them."},
    {"views.class.opaque", "Opaque, writes the depth"},
    {"views.class.no_depth_write", "Opaque, does not write the depth"},
    {"views.class.alpha_test", "Opaque, an alpha test cuts pixels out"},
    {"views.class.blend", "Mixed with the picture (alpha or a fixed share)"},
    {"views.class.add", "Added to the picture"},
    {"views.class.subtract", "Subtracted from the picture"},
    {"views.class.other", "Another blend (darken, difference, keep)"},
    {"views.hide.title", "Leave out:"},
    {"views.hide.2d", "2D interface"},
    {"views.hide.scene", "3D scene"},
    {"views.hide.effects", "Effects"},
    {"views.hide.fog", "Fog"},
    {"views.hide.families", "Scene draws by vertex program family"},
    {"views.family.0", "family 0"},
    {"views.family.1", "skinned"},
    {"views.family.2", "plain"},
    {"views.family.3", "projected texture"},
    {"views.family.4", "point lights, skinned"},
    {"views.family.5", "point lights"},
    {"views.family.6", "silhouette"},
    {"views.family.7", "drop shadow"},
    {"views.step.on", "Only the first draws"},
    {"views.step.help", "Draws the picture up to one draw and marks that draw in magenta, with its edges in white, so that the picture can be built up one draw at a time to find the draw that makes a wrong pixel. Its details are listed below."},
    {"views.step.draw", "Draw"},
    {"views.step.of", "Draw {1} of {2}:"},
    {"views.draw.what", "What"},
    {"views.draw.layer", "Layer"},
    {"views.draw.model", "Model and block"},
    {"views.draw.key", "Item key"},
    {"views.draw.image", "Image of the texture set"},
    {"views.draw.texture", "Texture"},
    {"views.draw.vertices", "Vertices"},
    {"views.draw.blend", "Blend"},
    {"views.draw.depth", "Depth"},
    {"views.draw.alpha_test", "Alpha test"},
    {"views.draw.mask", "Mask test and write"},
    {"views.draw.fog", "Fog"},
    {"views.draw.scissor", "Scissor"},
    {"views.draw.triangles", "triangles"},
    {"views.draw.lines", "lines"},
    {"views.draw.points", "points"},
    {"views.draw.on_card", ", computed on the graphics card"},
    {"views.draw.test", "test"},
    {"views.draw.write", "write"},
    {"views.draw.failing", ", the pixels that fail it"},
    {"views.yes", "yes"},
    {"views.no", "no"},
    {"views.texture.none", "none"},
    {"views.texture.image", "image"},
    {"views.texture.capture", "copy of the picture"},
    {"views.texture.aux", "off-screen picture"},
    {"views.kind.2d", "2D interface"},
    {"views.layer.scene", "Scene"},
    {"views.layer.effects", "World effects drawn by the game as 2D"},
    {"views.layer.interface", "Interface"},
    {"views.layer.post", "Pass over the whole picture"},
    {"views.kind.scene", "3D scene"},
    {"views.kind.effect", "effect"},
    {"views.off", "The picture is shown as the game draws it."},
    {"views.waiting", "Waiting for the next picture of the game."},
    {"views.unavailable", "This graphics card cannot draw this view: the picture is shown without it."},
    {"views.counts", "This picture: {1} draws of the 3D scene, {2} of the 2D interface, {3} effects."},
    {"views.card", "{1} scene draws took their vertices from the graphics card."},
    {"views.pictures", "The game's own picture, its captures and its hash never contain a view."},
    {"views.done.unknown", "There is nothing named {1}."},
    {"views.done.view", "The picture is shown as: {1}."},
    {"views.done.option_on", "{1}: on."},
    {"views.done.option_off", "{1}: off."},
    {"views.done.step", "Only the first {1} draws of the picture are shown."},
    {"views.done.step_off", "Every draw of the picture is shown."},
    {"views.done.range", "The depth ramp ends at {1} % of the way to the far plane."},
    {"views.done.heat", "The overdraw ramp is white at {1} draws."},
    {"views.action.view", "Show the picture another way"},
    {"views.action.view.help", "render.view name=wireframe shows the triangles as lines; the names are normal, wireframe, wireframe_over, depth, no_textures, textures_only, overdraw, states and layout."},
    {"views.action.option", "Switch a part of the render views"},
    {"views.action.option.help", "render.option name=hide_2d on=1 leaves the 2D interface out; also hide_scene, hide_effects, hide_fog, hide_family_1 to hide_family_7, and depth_linear for even distances in the depth view."},
    {"views.action.step", "Show only the first draws"},
    {"views.action.step.help", "render.step n=25 draws the picture up to its 25th draw and marks that draw; n=0 draws all of it."},
    {"views.action.range", "Set the far end of the depth view"},
    {"views.action.range.help", "render.depth_range percent=20 makes the depth ramp reach black at 20 % of the way to the camera's far plane."},
    {"views.action.heat", "Set the top of the overdraw ramp"},
    {"views.action.heat.help", "render.heat max=8 shows 8 or more draws of one pixel as white."},
    {"views.action.layout", "Check the interface layout"},
    {"views.action.layout.help", "render.layout counts, in the picture kept for the views, the interface draws anchored to the middle that show something outside the original picture's sides (what the edge of the original screen hid or cut), and lists the first of them by their number in the picture. Run it twice when no picture was kept yet."},
    {"views.done.layout", "Picture {1} wide: {2} draws revealed beside the original picture.{3}"},
    {"views.layout.no_frame", "No picture is kept yet: a picture is kept from the next one on, run the action again."},
    {"world.hidden_by_walls", "Hidden by walls"},
    {"world.hidden_by_walls.help", "On: the scene in front of a shape hides it, as a wall hides what lies behind it (labels stay on top). Off: the shapes are drawn over everything."},
    {"world.done.hidden_by_walls", "The world drawing is hidden by the scene in front of it."},
    {"world.done.on_top", "The world drawing is drawn on top of everything."},
    {"world.action.depth", "Hide the world drawing behind walls"},
    {"world.action.depth.help", "world.depth on=1 lets the scene in front of the shapes hide them, on=0 draws them on top of everything."},
    /* ---- The free camera (base.freecam) ---- */
    {"freecam.title", "Free camera"},
    {"freecam.help", "A view of the world from any place, flown with the mouse and the keyboard, while the game goes on with its own camera. It changes only the picture, never the game."},
    {"freecam.state.off", "The game camera shows the game."},
    {"freecam.state.attached", "The free camera is on and follows the game camera until you move it."},
    {"freecam.state.free", "The free camera is on and flies on its own."},
    {"freecam.refused", "The free camera is not available while an input recording is being made or played."},
    {"freecam.need_on", "The free camera is off."},
    {"freecam.no_world", "The game shows no world now."},
    {"freecam.button.on", "Turn on (F9)"},
    {"freecam.button.off", "Turn off (F9)"},
    {"freecam.button.home", "Game camera (Home)"},
    {"freecam.button.player", "To the player (P)"},
    {"freecam.tip.home", "Back to the game camera: the free camera follows it until you move it again."},
    {"freecam.tip.player", "Puts the camera behind and above the player, looking at them. In a battle, at the battle camera's target."},
    {"freecam.tip.speed", "Units per second. The wheel changes it in steps."},
    {"freecam.position", "Position"},
    {"freecam.angles", "Turn and tilt"},
    {"freecam.fov", "Field of view"},
    {"freecam.speed", "Speed"},
    {"freecam.keys", "F9 turns the free camera on and off. Hold the right mouse button and move the mouse to look. W, A, S and D move forward, left, back and right, Q goes down and E up. Hold Shift to go five times faster and Ctrl to go at a fifth of the speed. The wheel changes the speed, and with Alt held the field of view, as [ and ] do. Home goes back to the game camera and P to the player. Alt with the left mouse button turns around the point in front of the camera. While the camera is on, these keys and buttons do not reach the game. F10 gives the keyboard back to the game, to walk the character with the view left where it is, and takes it again."},
    {"freecam.keys.pad", "Gamepad: the left stick moves, the right stick looks, the right trigger goes up and the left trigger down. The sticks and triggers do not reach the game while the camera is on, the buttons do."},
    {"freecam.limits", "The game goes on with its own camera: characters still walk relative to it, and text balloons and menus stay where it shows them. What the game hides or never loads for its own camera is missing, and large faces very close to the camera can vanish."},
    {"freecam.action.on", "Turn the free camera on"},
    {"freecam.action.on.help", "freecam.on turns the free camera on at the game camera. It is refused while an input recording is made or played; force=1 turns it on anyway, for automated checks."},
    {"freecam.action.off", "Turn the free camera off"},
    {"freecam.action.off.help", "freecam.off gives the picture back to the game camera."},
    {"freecam.action.home", "Free camera back to the game camera"},
    {"freecam.action.home.help", "freecam.home makes the free camera follow the game camera until it is moved again."},
    {"freecam.action.player", "Free camera to the player"},
    {"freecam.action.player.help", "freecam.player puts the free camera behind and above the player, looking at them."},
    {"freecam.action.set", "Place the free camera"},
    {"freecam.action.set.help", "freecam.set pos=x,y,z yaw=30 pitch=-10 fov=50 places the free camera (angles in degrees; what is not given stays) and turns it on."},
    {"freecam.action.no_culling", "No culling"},
    {"freecam.action.no_culling.help", "Draws what the game leaves out because it is outside its own view or hidden from it. On: freecam.no_culling on=1."},
    {"freecam.action.no_filters", "No screen filters"},
    {"freecam.action.no_filters.help", "Leaves out the screen filters (trails of the picture before, Gnosis and stealth filters) that look wrong from another place. On: freecam.no_filters on=1."},
    {"freecam.action.no_fog", "No fog"},
    {"freecam.action.no_fog.help", "Draws the models without fog. On: freecam.no_fog on=1."},
    {"freecam.action.game_keys", "Keyboard moves the character (F10)"},
    {"freecam.action.game_keys.help", "The keyboard goes to the game while the free camera stays on: walk the character and keep the view where it is. The mouse still looks, orbits and changes the speed. F10 switches between flying and walking. On: freecam.game_keys on=1."},
    {"freecam.action.pad", "Fly with the gamepad"},
    {"freecam.action.pad.help", "The gamepad's sticks and triggers fly the free camera and do not reach the game. On: freecam.pad on=1."},
    {"freecam.action.speed", "Set the free camera's speed"},
    {"freecam.action.speed.help", "freecam.speed value=5 sets the base speed in units per second (0.25 to 200)."},
    /* The pick tool (base.pick) and the game's words for what is picked. */
    {"pick.title", "Pick"},
    {"pick.help", "Click a pixel of the game picture to learn which draw put it there, what the game says of it, the world point under it and the world shapes there. It only looks: the game and its picture do not change."},
    {"pick.intro", "Ctrl+click on the game picture, where no panel is, picks that pixel. With 'Plain click picks' on, a click without Ctrl picks too, and the game does not get it. The picked draw is marked in magenta in the window only."},
    {"pick.armed", "Plain click picks"},
    {"pick.armed.help", "On: every left click on the picture picks, and the game does not see those clicks. Off: only Ctrl+click picks."},
    {"pick.preview", "Preview under the pointer"},
    {"pick.preview.help", "While a plain click picks, what is under the pointer is shown beside it."},
    {"pick.clear", "Clear"},
    {"pick.waiting", "Waiting for a frame drawn with the pick tool on..."},
    {"pick.none_yet", "Nothing picked yet."},
    {"pick.at_pixel", "Pixel {1}, {2} of the game picture"},
    {"pick.no_frame", "The picture on screen was drawn while the pick tool was off: let the game draw one more frame with the panel open and pick again."},
    {"pick.no_draw", "No draw covers this pixel: it is the picture's background."},
    {"pick.row.kind", "What"},
    {"pick.row.layer", "Layer"},
    {"pick.row.draw", "Draw"},
    {"pick.row.model", "Model"},
    {"pick.row.block", "Block"},
    {"pick.row.key", "Item key and pass"},
    {"pick.row.texture", "Texture"},
    {"pick.row.blend", "Blend"},
    {"pick.row.depth", "Depth"},
    {"pick.row.tag", "Tag"},
    {"pick.row.over", "Effect over it"},
    {"pick.image", "image"},
    {"pick.set", "set"},
    {"pick.show_in_views", "Show in Render views"},
    {"pick.show_in_views.help", "Sets the draw stepping of the Render views panel to this draw: the picture up to it, with it marked."},
    {"pick.frame_moved", "The game has drawn newer frames since: the draw number is that of the picked frame. Pause the game (F5) before picking to step to it."},
    {"pick.game", "What the game says"},
    {"pick.row.point", "World point"},
    {"pick.row.distance", "Distance"},
    {"pick.copy_point", "Copy the point"},
    {"pick.no_point", "No 3D scene under this pixel: no world point."},
    {"pick.no_shapes", "No world shape of the layers that are on lies under this pixel."},
    {"pick.layers_off", "Turn on layers of the World drawing panel to pick their shapes too."},
    {"pick.shapes", "World shapes, nearest first:"},
    {"pick.action.at", "Pick a pixel of the picture"},
    {"pick.action.at.help", "pick.at x=256 y=300 picks that pixel of the game picture (512 x 448) and writes what is there to the log; window=1 takes the window's pixels instead."},
    {"pick.action.clear", "Forget the pick"},
    {"pick.action.clear.help", "pick.clear removes the pick and its mark."},
    {"pick.action.arm", "Let a plain click pick"},
    {"pick.action.arm.help", "pick.arm on=1 makes a click on the picture pick without Ctrl; on=0 goes back to Ctrl+click only."},
    {"pick.done.at", "Picking pixel {1}, {2}."},
    {"pick.done.outside", "That point is outside the game picture."},
    {"pick.done.clear", "The pick is cleared."},
    {"pick.done.armed", "A click on the picture picks now."},
    {"pick.done.disarmed", "Only Ctrl+click picks now."},
    {"x1.pick.walk", "Walk floor {1}, triangle {2}, attribute {3}: {4}"},
    {"x1.pick.walk_player", "Walk floor {1} (the player's), triangle {2}, attribute {3}: {4}"},
    {"x1.pick.edges", "Edges: {1}"},
    {"x1.pick.edge_open", "open"},
    {"x1.pick.floor.wall", "wall"},
    {"x1.pick.floor.script", "floor script {1}"},
    {"x1.pick.floor.script_to", "floor script {1}, goes to {2}"},
    {"x1.pick.floor.ladder", "ladder or its arrival point"},
    {"x1.pick.floor.conveyor", "conveyor"},
    {"x1.pick.floor.walk_only", "walk only"},
    {"x1.pick.floor.height", "height from the height table"},
    {"x1.pick.floor.footstep", "footstep effect"},
    {"x1.pick.floor.plain", "plain floor"},
    {"x1.pick.zone", "Camera zone {1}"},
    {"x1.pick.zone_now", "Camera zone {1}, the camera in use"},
    {"x1.pick.zone_keep", "Area that keeps the camera in use"},
    {"x1.pick.area", "Floor script area {1}: the scene script's entered({1}) runs while the player stands on it"},
    {"x1.pick.goes_to", "Goes to {1}"},
    {"x1.pick.event", "Event marker {1}, {2}: the scene script's KickEvent receives event {1}"},
    {"x1.pick.entrance", "Entrance {1} at {2}, facing {3} degrees"},
    {"x1.pick.entrance_used", "Entrance {1} at {2}, facing {3} degrees, the one used to arrive"},
    {"x1.pick.actor", "Character in slot {1}, id {2}, {3}"},
    {"x1.pick.actor_face", "Face in slot {1}, id {2}, of the character in slot {3}"},
    {"x1.pick.actor_bound", "Character in slot {1}, id {2}, bound to the character in slot {3}"},
    {"x1.pick.actor_free", "Slot {1} is free now"},
    {"x1.pick.class.player", "the player"},
    {"x1.pick.class.party", "a party member"},
    {"x1.pick.class.person", "another person"},
    {"x1.pick.class.enemy", "an enemy"},
    {"x1.pick.class.other", "another character"},
    {"x1.pick.position", "Position {1}, facing {2} degrees"},
    {"x1.pick.battle_unit", "Battle unit {1}, {2}, position {3}"},
    {"x1.pick.scripts", "Scripts: {1}"},
    {"x1.pick.no_script", "No script thread drives it or waits for it"},
    {"x1.pick.place", "{1} {2} at {3}"},
    {"x1.pick.light", "Parallel light {1}, colour {2}, direction {3}"},
    {"x1.pick.point_light", "Global point light {1}, colour {2}"},
    {"x1.pick.actor_light", "Point light {2} of the character in slot {1}, colour {3}"},
    {"x1.pick.joint", "Joint {1} of the character in slot {2}"},
    {"x1.pick.camera_target", "The battle camera's target"},
    {"x1.pick.battle_position", "Battle position {1} (line {2}), {3} side"},
    {"x1.pick.map", "Field map {1}, part {2}"},
    {"x1.pick.map_unit", "Map unit {1} at {2}"},
    {"x1.pick.battle_map", "Battle stage map, part {1}"},
    {"x1.pick.effect", "Effect model: {1}"},
    {"x1.pick.effect.1", "battle effect"},
    {"x1.pick.effect.2", "image effect"},
    {"x1.pick.effect.3", "effect library"},
    {"x1.pick.menu", "Menu model: {1}"},
    {"x1.pick.menu.0", "unknown"},
    {"x1.pick.menu.1", "main menu"},
    {"x1.pick.menu.2", "enemy page of the pause menu"},
    {"x1.pick.menu.3", "title screen"},
    {"x1.pick.menu.4", "item found"},
    {"x1.pick.no_owner", "Entered by a part of the game that names no owner"},
    {"x1.pick.texture_file", "Texture file {1}"},
    {"x1.pick.tag.effects", "Effects, projected by the game and drawn as 2D"},
    {"x1.pick.tag.models", "A screen pass of the model library's flush (filters, stencil shadows, picture copies)"},
    {"x1.pick.tag.direct", "A draw the game handed to the model library to run during its flush, at its place in the order (often a 2D part of the screen)"},
    {"x1.pick.tag.final", "Final packets of the frame (the game's own last drawing)"},
    /* The internal resolution (video.resolution). */
    {"settings.video.resolution.label", "Internal resolution"},
    {"settings.video.resolution.choice.240p", "240p (320 x 240)"},
    {"settings.video.resolution.choice.original", "original (512 x 448)"},
    {"settings.video.resolution.choice.480p", "480p (640 x 480)"},
    {"settings.video.resolution.choice.720p", "720p (960 x 720)"},
    {"settings.video.resolution.choice.1080p", "1080p (1440 x 1080)"},
    {"settings.video.resolution.choice.1440p", "1440p (1920 x 1440)"},
    {"settings.video.resolution.choice.4k", "4K (2880 x 2160)"},
    {"settings.video.resolution.choice.window", "window (one pixel per screen pixel)"},
};

const char kLanguageFolder[] = "lang";

/* The folders that may hold language files, the user's first. */
std::vector<std::string> language_folders() {
    std::vector<std::string> folders;
    char folder[1024];
    if (zp_path(ZP_PATH_CONFIG, folder, sizeof(folder)) == Z_OK)
        folders.push_back(std::string(folder) + kLanguageFolder + "/");
    if (zp_path(ZP_PATH_EXECUTABLE, folder, sizeof(folder)) == Z_OK)
        folders.push_back(std::string(folder) + kLanguageFolder + "/");
    return folders;
}

/* A language code is letters, digits, '-' and '_': it names a file. */
bool valid_code(const std::string &code) {
    if (code.empty() || code.size() > 32)
        return false;
    for (char c : code) {
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_')
            return false;
    }
    return true;
}

void log_problem(void *user, int problem, const char *key, int line, const char *message) {
    int log = *static_cast<int *>(user);
    if (key[0])
        zlog_write(log, ZLOG_WARN, "language file, line %d, '%s': %s", line, key, message);
    else
        zlog_write(log, ZLOG_WARN, "language file, line %d: %s", line, message);
    (void)problem;
}

void print_problem(void *, int problem, const char *key, int line, const char *message) {
    static const char *const kKinds[] = {"syntax",      "not text",    "empty",    "placeholders",
                                         "unknown key", "missing key", "not UTF-8"};
    const char *kind = problem >= 0 && problem < 7 ? kKinds[problem] : "problem";
    if (line > 0)
        std::printf("%s: line %d: %s: %s\n", kind, line, key, message);
    else
        std::printf("%s: %s: %s\n", kind, key, message);
}

/* Writes a TOML basic string. */
std::string quoted(const char *text) {
    std::string out = "\"";
    for (const char *c = text; *c; c++) {
        switch (*c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\t': out += "\\t"; break;
        default: out += *c;
        }
    }
    return out + "\"";
}

} // namespace

void ui_strings_register() {
    static std::once_flag once;
    std::call_once(once, [] {
        zstr_add_table(kStrings, static_cast<int>(sizeof(kStrings) / sizeof(kStrings[0])));
        input_register_strings();
        zdbg_register_strings();
    });
}

const char *ui_text(const char *key) {
    return zstr_get(key);
}

std::string ui_format(const char *key, std::initializer_list<std::string> args) {
    std::vector<const char *> pointers;
    for (const std::string &a : args)
        pointers.push_back(a.c_str());
    std::string out(256, '\0');
    size_t n = zstr_format(out.data(), out.size(), key, pointers.data(), static_cast<int>(pointers.size()));
    if (n >= out.size()) {
        out.resize(n + 1);
        zstr_format(out.data(), out.size(), key, pointers.data(), static_cast<int>(pointers.size()));
    }
    out.resize(n);
    return out;
}

std::string ui_label(const char *key, const char *id) {
    return std::string(zstr_get(key)) + "###" + id;
}

std::string ui_option_text_key(const ZcfgOption *o) {
    const char *key = zcfg_description_key(o);
    return key ? std::string(key) : std::string("settings.") + zcfg_key(o);
}

std::string ui_option_label(const ZcfgOption *o) {
    std::string key = ui_option_text_key(o) + ".label";
    return zstr_known(key.c_str()) ? zstr_get(key.c_str()) : zcfg_key(o);
}

std::string ui_option_description(const ZcfgOption *o) {
    std::string key = ui_option_text_key(o);
    if (zstr_known(key.c_str()))
        return zstr_get(key.c_str());
    const char *description = zcfg_description(o);
    return description ? description : "";
}

std::string ui_option_choice(const ZcfgOption *o, int value) {
    const char *name = zcfg_enum_name(o, value);
    if (!name)
        return "?";
    std::string key = ui_option_text_key(o) + ".choice." + name;
    return zstr_known(key.c_str()) ? zstr_get(key.c_str()) : name;
}

void ui_register_option_strings(ZcfgRegistry *r) {
    for (int i = 0; i < zcfg_count(r); i++) {
        ZcfgOption *o = zcfg_at(r, i);
        std::string key = ui_option_text_key(o);
        if (const char *description = zcfg_description(o))
            zstr_add(key.c_str(), description);
        for (int v = 0; zcfg_enum_name(o, v); v++)
            zstr_add((key + ".choice." + zcfg_enum_name(o, v)).c_str(), zcfg_enum_name(o, v));
    }
    int count = 0;
    const ZiAction *actions = zi_actions(&count);
    for (int i = 0; i < count; i++)
        zstr_add((std::string("input.action.") + actions[i].name).c_str(), actions[i].label);
}

void ui_register_options(ZcfgRegistry *r, UiOptions *o) {
    ZcfgMeta now = {"settings.ui.language", ZCFG_APPLY_NOW};
    o->language = zcfg_register_string(r, "ui.language", "auto", &now);
    zcfg_set_description(o->language,
                         "The language of the launcher and the overlay, by the code of its file (es for lang/es.toml "
                         "in the settings folder or beside the program). auto: the system's language when there is a "
                         "file for it, English otherwise. en: English. The game's own text does not change: a "
                         "translation of the game is an override (files.overrides).");
    now.description_key = "settings.ui.font";
    o->font = zcfg_register_string(r, "ui.font", "", &now);
    zcfg_set_description(o->font,
                         "A TrueType or OpenType font file for the launcher and the overlay. Empty: the built-in "
                         "font, which has the Latin letters with accents only. A language in another script, such as "
                         "Greek, Cyrillic, Japanese or Chinese, needs a font file that has its letters.");
    now.description_key = "settings.ui.font_size";
    o->font_size = zcfg_register_int(r, "ui.font_size", 0, 0, 12, &now);
    zcfg_set_description(o->font_size, "Pixels added to the size of the interface's letters. 0: the built-in size of 13.");
}

std::vector<UiLanguage> ui_languages() {
    std::vector<UiLanguage> languages = {
        {"en", zstr_english("language.name") ? zstr_english("language.name") : "English", ""}};
    for (const std::string &folder : language_folders()) {
        std::error_code ec;
        for (const auto &entry : std::filesystem::directory_iterator(folder, ec)) {
            if (entry.path().extension() != ".toml")
                continue;
            std::string code = entry.path().stem().string();
            if (!valid_code(code) || code == "en")
                continue;
            bool known = false;
            for (const UiLanguage &l : languages)
                known = known || l.code == code;
            if (known)
                continue; /* the user's file of a code wins */
            char name[128];
            std::string path = entry.path().string();
            if (zstr_file_language_name(path.c_str(), name, sizeof(name)) != Z_OK)
                std::snprintf(name, sizeof(name), "%s", code.c_str());
            languages.push_back({code, name, path});
        }
    }
    std::sort(languages.begin() + 1, languages.end(),
              [](const UiLanguage &a, const UiLanguage &b) { return a.code < b.code; });
    return languages;
}

UiLanguage ui_resolve_language(const char *setting, const char *system_languages) {
    std::vector<UiLanguage> languages = ui_languages();
    auto find = [&](const std::string &code) -> const UiLanguage * {
        for (const UiLanguage &l : languages) {
            if (l.code == code)
                return &l;
        }
        return nullptr;
    };
    std::string wanted = setting ? setting : "auto";
    if (wanted != "auto") {
        const UiLanguage *l = find(wanted);
        return l ? *l : languages.front();
    }
    /* Each of the system's languages with its region, then without it: es_MX, then es. */
    std::string list = system_languages ? system_languages : "";
    size_t at = 0;
    while (at < list.size()) {
        size_t end = list.find(',', at);
        if (end == std::string::npos)
            end = list.size();
        std::string code = list.substr(at, end - at);
        at = end + 1;
        if (const UiLanguage *l = find(code))
            return *l;
        size_t region = code.find_first_of("_-");
        if (region != std::string::npos) {
            if (const UiLanguage *l = find(code.substr(0, region)))
                return *l;
        }
    }
    return languages.front();
}

std::string ui_apply_language(const char *setting, int log) {
    char system[256] = "";
    zp_preferred_languages(system, sizeof(system));
    UiLanguage language = ui_resolve_language(setting, system);
    if (setting && std::strcmp(setting, "auto") != 0 && language.code != setting)
        zlog_write(log, ZLOG_WARN, "no language file for '%s': the interface is in English", setting);
    if (language.path.empty()) {
        zstr_use_english();
        return "en";
    }
    if (zstr_load_file(language.code.c_str(), language.path.c_str(), log_problem, &log) != Z_OK) {
        zlog_write(log, ZLOG_WARN, "the language file '%s' cannot be used: the interface is in English",
                   language.path.c_str());
        zstr_use_english();
        return "en";
    }
    zlog_write(log, ZLOG_INFO, "interface language %s (%s)", language.code.c_str(), language.path.c_str());
    return language.code;
}

std::string ui_apply_language_from_settings(int log) {
    ui_strings_register();
    ZcfgRegistry *registry = zcfg_registry_create();
    UiOptions options;
    ui_register_options(registry, &options);
    char folder[1024];
    if (zp_path(ZP_PATH_CONFIG, folder, sizeof(folder)) == Z_OK)
        zcfg_load(registry, (std::string(folder) + "settings.toml").c_str());
    std::string code = ui_apply_language(zcfg_get_string(options.language), log);
    zcfg_registry_destroy(registry);
    return code;
}

struct UiRuntime {
    UiOptions options;
    ZdbgOverlay *overlay = nullptr;
    int log = 0;
};

namespace {

void language_changed(void *user) {
    UiRuntime *rt = static_cast<UiRuntime *>(user);
    ui_apply_language(zcfg_get_string(rt->options.language), rt->log);
}

void font_changed(void *user) {
    UiRuntime *rt = static_cast<UiRuntime *>(user);
    if (!rt->overlay)
        return;
    const char *path = zcfg_get_string(rt->options.font);
    /* The setting counts pixels above the built-in size of 13. */
    const int extra = zcfg_get_int(rt->options.font_size);
    if (zdbg_overlay_set_font(rt->overlay, path, extra > 0 ? 13.0f + static_cast<float>(extra) : 0.0f) != Z_OK)
        zlog_write(rt->log, ZLOG_WARN, "the font file '%s' cannot be read: the built-in font stays", path);
}

} // namespace

UiRuntime *ui_start(const UiOptions &o, ZdbgOverlay *overlay, int log) {
    UiRuntime *rt = new UiRuntime();
    rt->options = o;
    rt->overlay = overlay;
    rt->log = log;
    language_changed(rt);
    if (zcfg_get_string(o.font)[0] || zcfg_get_int(o.font_size) > 0)
        font_changed(rt);
    zcfg_on_change(o.language, language_changed, rt);
    zcfg_on_change(o.font, font_changed, rt);
    zcfg_on_change(o.font_size, font_changed, rt);
    return rt;
}

void ui_print_template() {
    std::printf("# Interface strings of the launcher and the overlay, with their English texts.\n"
                "# Save a translation as lang/CODE.toml in the settings folder or beside the program, and choose\n"
                "# it with the setting ui.language. Keep each {1}, {2} and so on: the program fills them in.\n");
    for (int i = 0; i < zstr_count(); i++) {
        const char *key = zstr_key_at(i);
        std::printf("%s = %s\n", quoted(key).c_str(), quoted(zstr_english(key)).c_str());
    }
}

int ui_check_language_file(const char *path) {
    int problems = zstr_check_file(path, print_problem, nullptr);
    if (problems == Z_ERROR_NOT_FOUND) {
        std::printf("the file '%s' cannot be read\n", path);
        return 1;
    }
    std::printf("%d problems in %s, %d keys in the program\n", problems, path, zstr_count());
    return problems;
}
