/* The tester's tools of Episode II's debug overlay that change the party, the items, the play time and
 * the battle, and the audio panel (zohar/zdbg_content.h). Like the actions of x2_debug_actions.h, those
 * that touch the game's records run at the field gate.
 *
 *   x2.party_add id           the member joins the party (ptAddMember)
 *   x2.party_remove id        the member leaves it (ptRemoveMember)
 *   x2.leader id              the member joins if needed and becomes the one the field shows (ptPlaceMember)
 *   x2.level id level         the member is raised to the level by the experience calls of the battle's result
 *   x2.points id exp skill class
 *                             the experience and the two point pools the menus show (-1 keeps one)
 *   x2.item category id count the quantity of an item in the data box (the original's four categories)
 *   x2.play_time h m s        the play time the menus show
 *   x2.save, x2.load          the game's own save and load screens, as a save point and the title's Continue open them
 *   x2.battle set             a battle with the enemy group, as the encounter without a map enemy starts it, in a
 *                             place that holds a battle script
 *   x2.battle_switches pilot invincible ichigeki stock
 *                             the switches of x2_battle_tools.h, for the next and the running battle
 *   x2.sound_effect bank slot note, x2.sound_music name, x2.sound_stop
 *                             the sound probe's calls (x2_sound_probe.h) from the overlay
 * The panels: Battle, Members, Items, Play time and save (tester) and Audio (developer). */
#ifndef X2_DEBUG_TESTER_H
#define X2_DEBUG_TESTER_H

/* Declares the actions and the panels. */
void x2_debug_tester_register(void);

#endif
