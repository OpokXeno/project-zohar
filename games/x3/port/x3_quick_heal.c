/* Optional field quick-heal for Episode III (x3_quick_heal.h). */
#include "x3_quick_heal.h"

#include "x3_module.h"
#include "main/equipSkill.h"
#include "main/partyRoster.h"
#include "main/sound_driver.h"
#include "ov02/battle_data_records.h"
#include "ov02/battle_unit_slots.h"
#include "ov02/calc.h"
#include "ov02/calc_hit.h"
#include "ov02/exp_record.h"
#include "ov02/item_pool_bonus.h"

#include "zohar/zlog.h"

#define X3_ITEM_READY_FIELD 0x0001u
#define X3_ITEM_READY_DISABLED 0x0004u
#define X3_ITEM_READY_CHARACTER 0x0008u
#define X3_ITEM_READY_ES 0x0010u
#define X3_ITEM_CLASS_BUFF 0x40u
#define X3_UNLOCK_ITEM_FIRST 0x39
#define X3_UNLOCK_ITEM_LAST 0x3B
#define X3_SE_CONFIRM 2
#define X3_SE_REFUSE 3

static int x3_qh_read_party(void *ctx, ZgsQuickHealMember *out, int capacity) {
    s32 roster = x3_battleCurrentRosterIndexGet();
    s32 count = x3_battleRosterEntryIdCountGet(roster);
    int written = 0;
    s32 i;
    (void)ctx;

    for (i = 0; i < count && written < capacity; i++) {
        s32 id = x3_battleRosterEntryIdGet(i, roster);
        BattleStats *stats;

        if (id <= 0)
            continue;
        stats = x3_unitGetValueById(id);
        if (!stats)
            continue;
        out[written].id = id;
        out[written].hp = stats->hp;
        out[written].max_hp = stats->maxHp;
        out[written].ep = stats->ep;
        out[written].reserve = i >= 3;
        written++;
    }
    return written;
}

static int x3_qh_list_items(void *ctx, ZgsQuickHealItem *out, int capacity) {
    s32 roster = x3_battleCurrentRosterIndexGet();
    u8 held[0xC0];
    s32 held_count = x3_inventoryHeldItemsCollect(held, 0);
    int written = 0;
    s32 i;
    (void)ctx;

    for (i = 0; i < held_count && written < capacity; i++) {
        s32 id = held[i];
        s32 count = x3_inventoryCountGet(0, id);
        ItemData *item;
        const CombatCommand *cmd;
        int all_party;

        if (count <= 0 || (id >= X3_UNLOCK_ITEM_FIRST && id <= X3_UNLOCK_ITEM_LAST))
            continue;
        item = x3_itemDataGet(0, id);
        if (!item)
            continue;
        cmd = &item->consumable;
        if ((cmd->readyFlags & X3_ITEM_READY_FIELD) == 0 || (cmd->readyFlags & X3_ITEM_READY_DISABLED) != 0)
            continue;
        all_party = (cmd->flags & ITEM_TARGETS_PARTY) != 0;
        if (all_party) {
            /* x3_itemPartyUse and x3_unitUseItemOnTargets pick the roster from readyFlags bit 0x10. */
            if ((((s32)cmd->readyFlags >> 4) & 1) != roster)
                continue;
        } else {
            u16 need_flag = roster == 0 ? X3_ITEM_READY_CHARACTER : X3_ITEM_READY_ES;
            if ((cmd->readyFlags & need_flag) == 0)
                continue;
        }
        if ((cmd->classFlags & ITEM_RESTORES_HP) == 0)
            continue;
        if ((cmd->classFlags & (ITEM_RESTORES_STATS | ITEM_RESTORES_EXPERIENCE | X3_ITEM_CLASS_BUFF)) != 0)
            continue;
        if (cmd->statBits <= 0)
            continue;
        out[written].id = id;
        out[written].count = count;
        out[written].all_party = all_party;
        out[written].tier = (cmd->classFlags & ITEM_RESTORES_EP) != 0 ? 1 : 0;
        written++;
    }
    return written;
}

static int x3_qh_predict_item_heal(void *ctx, int item_id, int target_id) {
    BattleUnit *unit = x3_unitSideGet(target_id);
    s32 amount;
    (void)ctx;

    if (!unit || !unit->stats)
        return 0;
    amount = x3_battleSlotAmountGet(0, unit, item_id, 1);
    return amount > 0 ? amount : 0;
}

static int x3_qh_use_item(void *ctx, int item_id, int target_id) {
    (void)ctx;
    if (x3_inventoryCountGet(0, item_id) <= 0)
        return 0;
    return x3_itemCharacterUse(target_id, item_id) != 0;
}

static int x3_qh_list_skills(void *ctx, const ZgsQuickHealMember *members, int member_count, ZgsQuickHealSkill *out,
                             int capacity) {
    int written = 0;
    int i;
    (void)ctx;

    /* Field ethers are available only for the character roster (roster 0). */
    if (x3_battleCurrentRosterIndexGet() != 0)
        return 0;

    for (i = 0; i < member_count && written < capacity; i++) {
        u8 learned[8];
        s32 learned_count = x3_characterSlotValuesCollect(members[i].id, learned);
        s32 j;

        for (j = 0; j < learned_count && written < capacity; j++) {
            s32 ether_id = learned[j];
            CombatCommand *cmd = x3_battleEtherEntryGet(ether_id);
            s32 cost;

            if (!cmd)
                continue;
            if ((cmd->actionKind != 2 && cmd->actionKind != 3) || (cmd->moveFlags & 0xAu) != 0 || cmd->power == 0)
                continue;
            cost = x3_unitEtherCostGet(members[i].id, ether_id);
            if (cost < 0 || members[i].ep < cost)
                continue;
            out[written].caster_index = i;
            out[written].caster_id = members[i].id;
            out[written].skill_id = ether_id;
            out[written].ep_cost = cost;
            out[written].all_party = (cmd->flags & ITEM_TARGETS_PARTY) != 0;
            out[written].self_only = 0;
            written++;
        }
    }
    return written;
}

static int x3_qh_predict_skill_heal(void *ctx, int caster_id, int skill_id, int target_id) {
    CombatCommand *cmd = x3_battleEtherEntryGet(skill_id);
    BattleUnit *acting;
    s32 atk;
    s32 dmg;
    s32 bonus = 0;
    (void)ctx;
    (void)target_id;

    if (!cmd || (cmd->actionKind != 2 && cmd->actionKind != 3) || (cmd->moveFlags & 0xAu) != 0)
        return 0;
    acting = x3_unitSideGet(caster_id);
    if (!acting || !acting->stats)
        return 0;
    /* Mirrors x3_unitUseEtherOnTargets -> x3_calcDmg (ov02/calc_hit.c). */
    atk = cmd->handlerKind == 0 ? acting->stats->physAttack : acting->stats->magAttack;
    dmg = atk * (s32)cmd->power;
    if (x3_unitPoolBonusGet(acting, 0xC, 1, &bonus) != 0)
        dmg += dmg * bonus / 100;
    dmg = dmg / (((s32)cmd->unk_0E >> 4) + 1);
    if (dmg < 0)
        dmg = 0;
    if (dmg > 99999)
        dmg = 99999;
    return dmg;
}

static int x3_qh_use_skill(void *ctx, int caster_id, int skill_id, int target_id) {
    (void)ctx;
    return x3_etherHealUse(caster_id, target_id, skill_id) != 0;
}

int x3_quick_heal_on(void) {
    const ZGameRunArgs *session = x3_session();

    return session && session->quick_heal_on && session->quick_heal_on(session->service_user);
}

int x3_quick_heal_priority(void) {
    const ZGameRunArgs *session = x3_session();

    if (session && session->quick_heal_priority)
        return session->quick_heal_priority(session->service_user);
    return ZGAME_QUICK_HEAL_ITEMS_FIRST;
}

int x3_quick_heal_run(int priority, ZgsQuickHealResult *out) {
    static const ZgsQuickHealOps ops = {
        x3_qh_read_party,  x3_qh_list_items,         x3_qh_predict_item_heal, x3_qh_use_item,
        x3_qh_list_skills, x3_qh_predict_skill_heal, x3_qh_use_skill,
    };
    return zgs_quick_heal_run(&ops, 0, priority, out);
}

void x3_quick_heal_trigger(void) {
    const ZGameRunArgs *session = x3_session();
    int priority = x3_quick_heal_priority();
    ZgsQuickHealResult result;
    int outcome = x3_quick_heal_run(priority, &result);

    zlog_write(zlog_channel("x3"), ZLOG_INFO, "quick heal (%s, roster=%d): outcome=%d items=%d skills=%d ep=%d hp=%d",
               priority == ZGAME_QUICK_HEAL_SKILLS_FIRST ? "skills" : "items", x3_battleCurrentRosterIndexGet(),
               outcome, result.items_used, result.skills_used, result.ep_spent, result.hp_restored);
    if (outcome == ZGAME_QUICK_HEAL_FULL || outcome == ZGAME_QUICK_HEAL_PARTIAL)
        x3_seVoiceStartDefault(X3_SE_CONFIRM);
    else if (outcome == ZGAME_QUICK_HEAL_UNAVAILABLE)
        x3_seVoiceStartDefault(X3_SE_REFUSE);
    if (session && session->quick_heal_notice)
        session->quick_heal_notice(session->service_user, outcome, result.items_used, result.ep_spent);
}
