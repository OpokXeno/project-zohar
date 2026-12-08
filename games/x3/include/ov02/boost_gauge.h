/* header_harvest: hand-maintained (the boost gauges of boost_gauge.c, read by the battle files and data_vpad). */
#ifndef INCLUDE_OV02_BOOST_GAUGE_H
#define INCLUDE_OV02_BOOST_GAUGE_H

#include "shared.h"
#include "ov02/robo.h"
#include "ov02/unit_tbl.h"

struct BoostGauge {
    signed char maxStock; /* +0x00 */
    signed char stock;    /* +0x01 */
    signed char progress; /* +0x02 */
    unsigned char unk_03;
};

extern struct BoostGauge x3_gBoostGaugeTable[2];

struct BoostGauge *x3_boostGaugeAt(s32 index);
struct BoostGauge *x3_boostGaugeGet(BattleUnit *unit);
void x3_boostGaugeAddStock(struct BoostGauge *gauge, int amount);

void x3_boostGaugeTableInit(void);
void x3_boostGaugeSave(void);
void x3_boostGaugeUpdateMax(s32 side);
void x3_boostGaugeAddStockCurrent(BattleUnit *unit, s32 amount);
void x3_boostGaugeAddProgressCurrent(BattleUnit *unit, s32 amount);
void x3_calcEp(BattleUnit *unit, s32 amount);
s32 x3_calcHp(BattleUnit *unit, s32 amount);
s32 x3_unitIsAtQuarter(BattleUnit *unit);

#endif /* INCLUDE_OV02_BOOST_GAUGE_H */
