/* The sound probe of the port (game argument sound=): plays one sound in isolation through the
 * game's own sound calls, so that a step run with --audio-out records it alone. It runs in place
 * of the logos and the title, after the start-up has loaded the system bank, and holds the frame
 * loop until the run ends. Nothing of the game's state is touched beyond the sound slots it loads.
 *
 *   sound=effect,BANK[@SLOT],NOTE[,REPEAT]
 *        a sound effect: the bank (sound\vsf\BANK.vsf and .prj) is loaded into the bank slot SLOT
 *        (3, the map's first bank slot, by default) as the game's bank loader does, then the voice
 *        of that slot and the note is started as seVoiceStart starts it. REPEAT starts it again
 *        every that many frames
 *   sound=music,NAME[,volume=N]
 *        a song by the name the game gives (three digits: sound\smf\NAME.mid and its bank), started
 *        as the game's music call starts it
 *   sound=stream,NAME
 *        a stream: sound\adx\NAME.adx on the first stream slot, as the game's streams are started
 *   sound=movie,NAME
 *        a movie by the name the game's movie player takes
 *   sound=sweep,effect,BANK[@SLOT]+BANK...[,FRAMES]
 *        every note of the first program of each bank in turn, each for FRAMES frames (45 by
 *        default), with one log line for each sound (channel x2.sound_probe): the bank, the note,
 *        the key and its samples, the voices it started and the peak of the mix
 *   sound=sweep,music,NAME+NAME...[,FRAMES]
 *        each song for FRAMES frames (300 by default) with one log line each */
#ifndef X2_SOUND_PROBE_H
#define X2_SOUND_PROBE_H

/* Reads the argument. Returns 1 when it names a sound to play, else logs and returns 0. */
int x2_sound_probe_read(const char *spec);
/* True when sound= named a sound. */
int x2_sound_probe_asked(void);
/* Plays the sound and holds the frame loop. Returns 0 at once when sound= was not given; else it
 * does not return before the run ends (a movie returns when it is over, and the loop holds after
 * it). */
int x2_sound_probe_run(void);

/* The note list of a bank slot's first program: the notes that start a voice. Writes up to
 * count notes to notes and returns how many there are. For tests and the sweep. */
int x2_sound_probe_notes(int slot, int *notes, int count);

#endif
