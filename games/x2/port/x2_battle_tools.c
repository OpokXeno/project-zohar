/* The battle tools of the port, see x2_battle_tools.h. */
#include "x2_battle_tools.h"

#include "x2_battle_pilot.h"
#include "x2_battle_report.h"
#include "x2_effect_probe.h"
#include "main/game_data.h"
#include "main/pt_member.h"
#include "ov01/calc.h"
#include "ov01/choice_menu.h"
#include "ov01/unit_cmd.h"
#include "ov01/unit_tbl.h"

#include "zohar/zgame.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"

#include <stdlib.h>
#include <string.h>

/* The original's debug switches of the battle configuration menu (ov01/debug_entry.c): LEARN ALL
 * gives the party every skill, pair attack and item. */
void x2_configLearnAllApply(void);
/* Adds experience to a party unit's counter and steps its levels up (ov01/calc.c). */
int x2_calcLvUp(int key, int gain, struct BattleResultRow *row);

#define PARTY_SIZE 3
#define CHARACTER_LAST 10
#define LEVEL_MAX 99
#define TURN_LIMIT_MAX 1000000

static struct {
    int turns;
    int party[PARTY_SIZE];
    int party_set;
    int level;
    int invincible;
    int ichigeki;
    int defeat;
    int stock;
    int learn;
    int quit;
} args;

static int in_battle;
static int after_battle;
static int quit_sent;

static int log_channel(void) {
    static int channel = -1;

    if (channel < 0)
        channel = zlog_channel("x2.battle");
    return channel;
}

static int read_int(const char *text, long low, long high, int *out) {
    char *end = 0;
    long value;

    if (!text || !*text)
        return 0;
    value = strtol(text, &end, 0);
    if (*end != 0 || value < low || value > high)
        return 0;
    *out = (int)value;
    return 1;
}

/* A 0 or 1. */
static int read_flag(const char *text, int *out) {
    return read_int(text, 0, 1, out);
}

static int read_party(const char *text) {
    int party[PARTY_SIZE] = {0, 0, 0};
    int count = 0;
    char copy[64];
    char *field, *next;

    if (strlen(text) >= sizeof(copy))
        return 0;
    strcpy(copy, text);
    for (field = copy; field; field = next) {
        if (count >= PARTY_SIZE)
            return 0;
        next = strchr(field, '+');
        if (next)
            *next++ = 0;
        if (!read_int(field, 0, CHARACTER_LAST, &party[count]))
            return 0;
        count++;
    }
    memcpy(args.party, party, sizeof(party));
    args.party_set = 1;
    return 1;
}

int x2_battle_tools_read(const char *key, const char *value) {
    int number, ok;

    if (strcmp(key, "pilot") == 0) {
        ok = read_flag(value, &number);
        if (ok)
            x2_battle_pilot_enable(number);
    } else if (strcmp(key, "turns") == 0) {
        ok = read_int(value, 1, TURN_LIMIT_MAX, &args.turns);
    } else if (strcmp(key, "party") == 0) {
        ok = read_party(value);
    } else if (strcmp(key, "level") == 0) {
        ok = read_int(value, 1, LEVEL_MAX, &args.level);
    } else if (strcmp(key, "invincible") == 0) {
        ok = 1;
        if (strcmp(value, "party") == 0)
            args.invincible = X2_INVINCIBLE_PARTY;
        else if (strcmp(value, "enemy") == 0)
            args.invincible = X2_INVINCIBLE_ENEMY;
        else if (strcmp(value, "both") == 0)
            args.invincible = X2_INVINCIBLE_BOTH;
        else if (strcmp(value, "off") == 0)
            args.invincible = X2_INVINCIBLE_NONE;
        else
            ok = 0;
    } else if (strcmp(key, "ichigeki") == 0) {
        ok = read_flag(value, &args.ichigeki);
    } else if (strcmp(key, "defeat") == 0) {
        ok = read_flag(value, &args.defeat);
    } else if (strcmp(key, "stock") == 0) {
        ok = read_flag(value, &args.stock);
    } else if (strcmp(key, "learn") == 0) {
        ok = read_flag(value, &args.learn);
    } else if (strcmp(key, "quit") == 0) {
        ok = read_flag(value, &args.quit);
    } else {
        return 0;
    }
    if (!ok)
        zlog_write(log_channel(), ZLOG_WARN, "the battle key '%s=%s' has a value that is not understood, ignored", key,
                   value);
    return 1;
}

int x2_battle_tools_read_argument(const char *argument) {
    char key[24];
    const char *equals = strchr(argument, '=');
    size_t length;

    if (!equals)
        return 0;
    length = (size_t)(equals - argument);
    if (length == 0 || length >= sizeof(key))
        return 0;
    memcpy(key, argument, length);
    key[length] = 0;
    return x2_battle_tools_read(key, equals + 1);
}

int x2_battle_tools_read_list(const char *text) {
    char copy[256];
    char *field, *next;
    int ok = 1;

    if (!text || !*text)
        return 1;
    if (strlen(text) >= sizeof(copy))
        return 0;
    strcpy(copy, text);
    for (field = copy; field; field = next) {
        next = strchr(field, ',');
        if (next)
            *next++ = 0;
        if (!x2_battle_tools_read_argument(field)) {
            zlog_write(log_channel(), ZLOG_WARN, "the battle key '%s' is not understood, ignored", field);
            ok = 0;
        }
    }
    return ok;
}

void x2_battle_tools_set_invincible(int who) {
    args.invincible = who;
}

int x2_battle_tools_invincible(void) {
    return args.invincible;
}

void x2_battle_tools_set_ichigeki(int on) {
    args.ichigeki = on != 0;
}

int x2_battle_tools_ichigeki(void) {
    return args.ichigeki;
}

void x2_battle_tools_set_defeat(int on) {
    args.defeat = on != 0;
}

int x2_battle_tools_defeat(void) {
    return args.defeat;
}

void x2_battle_tools_set_stock(int on) {
    args.stock = on != 0;
}

int x2_battle_tools_stock(void) {
    return args.stock;
}

int x2_battle_tools_in_battle(void) {
    return in_battle;
}

int x2_battle_tools_after_battle(void) {
    return after_battle;
}

/* Raises the member to level: the experience calls of the battle's result, which step the level up
 * and its growth, then the hit points and energy of the slot to the new maxima. */
int x2_battle_tools_raise_member(int id, int level) {
    struct BattleResultRow row;
    StatBlock *slot = id >= 1 && id < 16 ? x2_battleSlotGet(id) : 0;
    SlotRecord *record = slot ? x2_slotRecordByIndex(id) : 0;
    const StatBlock *total;
    int guard;

    if (!slot || !record)
        return -1;
    for (guard = 0; slot->expLevel < level && guard < LEVEL_MAX; guard++) {
        memset(&row, 0, sizeof(row));
        x2_calcLvUp(id, record->expCounter > 0 ? record->expCounter : 1, &row);
    }
    total = x2_calcTotalParaMenu(id);
    if (total) {
        slot->hp = total->maxHp;
        slot->ep = total->maxEp;
    }
    return slot->expLevel;
}

int x2_battle_tools_set_start(const char *party, int level, int learn) {
    int ok = 1;

    args.level = level < 0 ? 0 : level > LEVEL_MAX ? LEVEL_MAX : level;
    args.learn = learn != 0;
    args.party_set = 0;
    if (party != 0 && party[0] != 0)
        ok = read_party(party);
    return ok;
}

void x2_battle_tools_begin(void) {
    PartyStatusBlock *status = x2_ptGetStatusBlock();
    int i;

    in_battle = 1;
    after_battle = 0;
    if (args.party_set) {
        for (i = 0; i < PARTY_SIZE; i++)
            status->memberIds[i] = (unsigned char)args.party[i];
    }
    if (args.level > 0) {
        for (i = 0; i < PARTY_SIZE; i++) {
            if (status->memberIds[i] != 0)
                x2_battle_tools_raise_member(status->memberIds[i], args.level);
        }
    }
    if (args.learn)
        x2_configLearnAllApply();
    x2_battle_report_begin(x2_thinkNoGet(), x2_cfMonsSetNoGet(), args.turns);
    x2_battle_pilot_begin();
    zlog_write(log_channel(), ZLOG_INFO, "battle: enemy group %d, think %d, party %d+%d+%d", x2_cfMonsSetNoGet(),
               x2_thinkNoGet(), status->memberIds[0], status->memberIds[1], status->memberIds[2]);
}

void x2_battle_tools_end(void) {
    const int status = x2_battleRetCodeGet();

    in_battle = 0;
    after_battle = 1;
    x2_battle_report_end(status);
    x2_battle_pilot_end();
    zlog_write(log_channel(), ZLOG_INFO, "battle: over, %s after %lu turns", x2_battle_report_end_name(status),
               x2_battle_report_turns());
}

void x2_battle_tools_frame(void) {
    if (args.stock) {
        struct BoostGauge *gauge = x2_boostGaugeSelect(0);

        if (gauge)
            gauge->stock = gauge->maxStockCount;
    }
    x2_effect_probe_frame();
}

void x2_battle_tools_unit(struct BattleUnit *unit, int side) {
    if (unit && unit->stats)
        x2_battle_report_unit(unit->stats->key, side, unit->stats->maxHp, unit->stats->expLevel);
}

int x2_battle_tools_hp(struct BattleUnit *unit, int before, int after) {
    const int key = unit->stats->key;
    const int party = key < 16;

    if (!in_battle)
        return after;
    /* A hit by an enemy that does no damage (a weak enemy against a strong party) is a hit too. */
    if (party && args.defeat && x2_battle_report_attacker() >= 16)
        after = 0;
    else if (after < before) {
        if ((party && (args.invincible == X2_INVINCIBLE_PARTY || args.invincible == X2_INVINCIBLE_BOTH)) ||
            (!party && (args.invincible == X2_INVINCIBLE_ENEMY || args.invincible == X2_INVINCIBLE_BOTH)))
            after = before;
        else if (!party && args.ichigeki && x2_battle_report_attacker() >= 0 && x2_battle_report_attacker() < 16)
            after = 0;
    }
    x2_battle_report_hp(key, after - before, before, after);
    return after;
}

void x2_battle_tools_main_turn(void) {
    /* quit=1: the battle is over and the field has the control again (the result screens are done). */
    if (after_battle && args.quit && !quit_sent && x2_gameWork.encounterReaction == -1) {
        quit_sent = 1;
        zrt_coop_request_exit(Z_EXIT_QUIT);
    }
}
