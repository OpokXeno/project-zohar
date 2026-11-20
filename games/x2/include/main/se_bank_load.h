#ifndef INCLUDE_MAIN_SE_BANK_LOAD_H
#define INCLUDE_MAIN_SE_BANK_LOAD_H

/* Functions of src/main/se_bank_load.c that other files call. */

void x2_seBgmStop(void);
void x2_seSetMuted(int player_id, int flag);
void x2_seVoiceStartDefault(int voice);
int x2_seBankLoad(int slot, const char *name, int bank_address);
int x2_seBankLoadDefault(int slot, const char *name);
int x2_seBankLoadMemory(int slot, void *vsf, void *prj, int bank_address);
void x2_seBgmPlay(int packed, const char *name, int bank_address);
/* Loads the song `name` (its bank and, for a packed id up to the maximum, its MIDI file); the id is the packed
 * bank/song id. */
int x2_seBgmLoad(int packed, const char *name, int bank_address);
/* Starts song id (loaded as next_id by seBgmLoad); returns the driver's reply. */
int x2_seBgmStart(int id, int next_id);
/* Plays bank `packed & 0x7F` on the next channel in turn; above 0xFFFFFF it also carries volume and pan. */
void x2_seTonePlay(int packed);
void x2_seVolumeSet(int level, int step);
void x2_seVoiceStart(int voice, int volume, int pan);
void x2_seVoiceStop(int voice);
void x2_seVoiceSetPanVolume(int voice, int volume, int pan);

#endif /* INCLUDE_MAIN_SE_BANK_LOAD_H */
