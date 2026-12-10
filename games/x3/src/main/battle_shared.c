#include "common.h"
#include "main/battle_shared.h"

BattleStats x3_gBattleKeySlots[BATTLE_UNIT_COUNT] = {{0}};

ExpRecord x3_gExpRecords[BATTLE_UNIT_COUNT] = {{{0}}};

int x3_partyRecordTable[PARTY_RECORD_WORDS] = {0};

int x3_enemyRecordTable[ENEMY_RECORD_WORDS] = {0};

BattleStatusBlock x3_gBattleStatusBlock = {{0}};

BattleCounterBlock x3_gBattleCounters = {{0}};

_Alignas(16) unsigned char x3_battleDataSectionTable[BATTLE_DATA_BYTES] = {0};
