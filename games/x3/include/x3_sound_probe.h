/* The sound probe of the port (game argument sound=): plays one sound in isolation through the
 * game's own sound calls, so that a step run with --audio-out records it alone. It runs in place of
 * the logos and the title and holds the frame loop until the run ends.
 *
 *   sound=number,N[,MODE][,repeat=R][,reverb=V]
 *        sound number N of the master bank (snd\dat\Master.dap in slots 0 to 3) in layout mode MODE
 *        (0 by default), started as seVoiceStartDefault starts it. Optional repeat=R (or a fourth
 *        positional number after MODE) starts it again every R frames; optional reverb=V sets the
 *        effect return level through x3_soundEffectReturnSet before starting
 *   sound=bank,PATH[,SLOT[,FRAMES]]
 *        the bank file PATH (a game path, a .dap list or a .dat bank) installed at slot SLOT (16 by
 *        default) as the game's bank installer does, then every sound number of its slots in turn,
 *        FRAMES frames each (45 by default), one log line each (channel x3.sound_probe)
 *   sound=music,NAME
 *        snd\adx\NAME.adx on sound slot 0 as the music queue starts it
 *   sound=stream,PATH
 *        an ADX file by its game path on sound slot 1
 *   sound=movie,NAME
 *        a movie file (mov\NAME, or mov\NAME.sfd when NAME has no extension) through the game's
 *        movie player */
#ifndef X3_SOUND_PROBE_H
#define X3_SOUND_PROBE_H

/* Reads the argument. Returns 1 when it names a sound to play, else logs and returns 0. */
int x3_sound_probe_read(const char *spec);
/* True when sound= named a sound. */
int x3_sound_probe_asked(void);
/* Plays the sound and holds the frame loop. Returns 0 at once when sound= was not given, else it
 * does not return. */
int x3_sound_probe_run(void);

#endif
