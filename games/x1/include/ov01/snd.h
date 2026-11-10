#ifndef INCLUDE_OV01_SND_H
#define INCLUDE_OV01_SND_H

#include "shared.h"
#include "ov01/battle_init.h"

/* Functions and data used by other translation units. */

/* sndConvSpid (defined in src/ov01/snd.c). */
int x1_sndConvSpid(BattleUnit *unit, int mode, int tecId, int itmId);

/* sndSePlay (defined in src/ov01/snd.c): the unit the sound belongs to, the
 * sound-effect id and the sound number. */
int x1_sndSePlay(BattleUnit *unit, int id, int no);

/* sndSeTransPlay (defined in src/ov01/snd.c): loads and transfers the bank of
 * seId for unit, then queues sndSePlay with pan once the transfer completes. */
void x1_sndSeTransPlay(BattleUnit *unit, int seId, int pan);

/* The sound records of a battle: sndInit clears them and frees the loaded sound files,
 * sndRelease also clears the sound banks the battle sent its units' sounds to. */
void x1_sndInit(void);
void x1_sndInit2(void);
void x1_sndRelease(void);

/* A unit's own sound files: the registration and the load of its base file (and of the
 * weapon files of an A.G.W.S.), then, once the reads are done, the banks inside them. */
int x1_dataSndSeRegLoad(BattleUnit *unit);
void x1_dataSndSeRegLoad2(BattleUnit *unit);
int x1_sndSeRegRemove(int id);
/* The banks of the shared file of the start and end voices and the effect sounds, once its
 * read (dataSndSeLoad) is done. */
void x1_dataSndSeLoad2(BattleUnit *unit);

/* Sends the bank of seId of unit to the sound driver; 1 on success. */
int x1_sndSeTrans(BattleUnit *unit, int seId);
/* The sound bank sound-effect id of unit plays from. */
int x1_sndBankGet(BattleUnit *unit, int id);
int x1_sndSeStop(BattleUnit *unit, int id);
int x1_sndSysSePlay(int soundId);

/* The battle music: load set mode (0 to 2), send it and start it. */
int x1_dataSndMuLoad(int mode);
int x1_sndMuTrans(int mode);
void x1_sndMuTransPlay(int mode);
int x1_sndMuStop(void);

#endif /* INCLUDE_OV01_SND_H */
