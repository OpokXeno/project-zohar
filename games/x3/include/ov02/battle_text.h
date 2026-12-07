/* header_harvest: hand-maintained (the functions of ov02/battle_text). */
#ifndef INCLUDE_OV02_BATTLE_TEXT_H
#define INCLUDE_OV02_BATTLE_TEXT_H

#include "shared.h"

char *x3_batUnitNameGet(s32 entryNumber);
char *x3_battleSpecialEntryTextGet(s32 entryNumber, s32 field);
char *x3_battleAccessoryEntryTextGet(s32 entryNumber, s32 field);
char *x3_battleWeaponEntryTextGet(s32 entryNumber, s32 field);
char *x3_battleArmorEntryTextGet(s32 entryNumber, s32 field);
char *x3_battleEsFrameEntryTextGet(s32 entryNumber, s32 field);
char *x3_battleEsGeneratorEntryTextGet(s32 entryNumber, s32 field);
char *x3_battleEsCpuEntryTextGet(s32 entryNumber, s32 field);
char *x3_battleEsDiskEntryTextGet(s32 entryNumber, s32 field);
char *x3_battleCommandNameByKind(s32 kind, s32 entryNumber);
char *x3_battleRecordNameByKind(s32 kind, s32 entryNumber);
char *x3_battleChunkedEntryTextGet(s32 entryNumber, s32 field);
char *x3_battleArtsEntryTextGet(s32 entryNumber, s32 field);

char *x3_battleEtherEntryTextGet(s32 entryNumber, s32 field);
char *x3_battleItemRecordTextGet(s32 entryNumber, s32 field);
char *x3_battlePoolEntryTextGet(s32 entryNumber, s32 field);
char *x3_battlePairEntryTextGet(s32 set, s32 entryNumber, s32 field);
char *x3_battleKeyItemTextGet(s32 entryNumber, s32 field);
char *x3_stringTableGet(s32 stringId);

#endif /* INCLUDE_OV02_BATTLE_TEXT_H */
