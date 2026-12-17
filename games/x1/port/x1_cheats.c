/* The cheats of Episode I (x1_cheats.h). */
#include "x1_cheats.h"

#include "ov01/actor.h"
#include "x1_options.h"

#include <stddef.h>

static int in_party(const BattleUnit *unit) {
    return unit != NULL && unit->work != NULL && !(unit->work->flags & ACTOR_FLAG_ENEMY);
}

static int without_loss(X1Option option, const BattleUnit *unit, int delta) {
    return delta < 0 && in_party(unit) && x1_option(option) ? 0 : delta;
}

int x1_cheat_hp(const BattleUnit *unit, int delta) {
    return without_loss(X1_OPTION_CHEAT_NO_DAMAGE, unit, delta);
}

int x1_cheat_ep(const BattleUnit *unit, int delta) {
    return without_loss(X1_OPTION_CHEAT_INFINITE_EP, unit, delta);
}

int x1_cheat_boosts(const BattleUnit *unit, int delta) {
    return without_loss(X1_OPTION_CHEAT_FREE_BOOSTS, unit, delta);
}

int x1_cheat_critical(const BattleUnit *unit, int rate) {
    return in_party(unit) && x1_option(X1_OPTION_CHEAT_ALWAYS_CRITICAL) ? 100 : rate;
}

int x1_cheat_one_hit(const BattleUnit *user, const BattleUnit *target) {
    return in_party(user) && target != NULL && !in_party(target) && x1_option(X1_OPTION_CHEAT_ONE_HIT);
}

/* The gains stay far below the range of an int, also after the game adds its own percentages to them. */
static void multiply(int *gain, X1Option option) {
    const long long most = 9999999, product = (long long)*gain * x1_option_factor(option);

    if (*gain > 0 && product != *gain)
        *gain = (int)(product < most ? product : most);
}

void x1_cheat_rewards(MonsGain *gain) {
    multiply(&gain->exp, X1_OPTION_CHEAT_EXPERIENCE);
    multiply(&gain->tp, X1_OPTION_CHEAT_EXPERIENCE);
    multiply(&gain->ep, X1_OPTION_CHEAT_EXPERIENCE);
    multiply(&gain->sp, X1_OPTION_CHEAT_EXPERIENCE);
    multiply(&gain->money, X1_OPTION_CHEAT_MONEY);
}

int x1_cheat_no_encounters(void) {
    return x1_option(X1_OPTION_CHEAT_NO_ENCOUNTERS);
}

int x1_cheat_any(void) {
    for (int i = X1_OPTION_CHEAT_FIRST; i <= X1_OPTION_CHEAT_LAST; i++)
        if (x1_option((X1Option)i))
            return 1;
    return 0;
}
