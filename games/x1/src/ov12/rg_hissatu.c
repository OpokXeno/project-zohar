/*
 * OV12 original TU 14: 0x00a10318..0x00a10618 (3 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_hissatu.h"
#include "ov12/rg_weapon_db.h"
#include "x1_text.h"

/* Declared here: the assert text of _IsSpecWep, defined at the end of this file. */
extern const char x1_hissatuAssertNameNotNil[];

/* Defined here: the assert strings and the weapon database names a special move needs. */
const char x1_hissatuSourcePath[24] = "../rg_hissatu.euc.c";
const char x1_hissatuAssertWeaponNotNil[16] = "apWep != NIL";

static int _IsSpecWep(RgWeapon *weapon, const char *weaponName);

/* Returns 1 when weapon is the weapon named weaponName, has shots left and is not busy. */
static int _IsSpecWep(RgWeapon *weapon, const char *weaponName) {
    RgWeaponEssence *essence;

    if (weaponName == 0) {
        x1_assert_prog(x1_hissatuAssertNameNotNil, x1_hissatuSourcePath, 21);
    }
    if (weapon == 0) {
        return 0;
    }
    essence = x1_RgWeaponGetEss(weapon);
    if (essence == 0 || strcasecmp(essence->databaseName, weaponName) != 0) {
        return 0;
    }
    if (x1_RgWeaponGetShotNum(weapon) <= 0.0f || x1_RgWeaponIsNotBusy(weapon) == 0) {
        return 0;
    }
    return 1;
}

/* Returns 1 when weapon is absent or has the unarmed control kind. */
static int _IsUnarmed(RgWeapon *weapon) {
    int isUnarmed;

    isUnarmed = 1;
    if (weapon != 0) {
        isUnarmed = (x1_RgWeaponGetControlFlag(weapon) & RG_WEAPON_CONTROL_KIND_MASK) == RG_WEAPON_CONTROL_KIND_UNARMED;
    }
    return isUnarmed;
}

/*
 * Returns 1 when the left and right weapons are ready and match the special move
 * attackType. The back weapon must be absent or unarmed.
 */
int x1_RgHissatuCheck(unsigned int attackType, RgWeapon *weapons[RG_EQUIP_TYPE_NUM]) {
    RgWeapon *weapon0;
    RgWeapon *weapon1;
    RgWeapon *weapon2;

    if (weapons == 0) {
        x1_assert_prog(x1_hissatuAssertWeaponNotNil, x1_hissatuSourcePath, 48);
    }
    weapon0 = weapons[RG_EQUIP_TYPE_LEFT];
    weapon1 = weapons[RG_EQUIP_TYPE_RIGHT];
    weapon2 = weapons[RG_EQUIP_TYPE_BACK];
    if (weapon2 != 0 &&
        (x1_RgWeaponGetControlFlag(weapon2) & RG_WEAPON_CONTROL_KIND_MASK) != RG_WEAPON_CONTROL_KIND_UNARMED) {
        return 0;
    }
    if (weapon0 == 0) {
        return 0;
    }
    if (weapon1 == 0) {
        return 0;
    }
    if (x1_RgWeaponIsNotBusy(weapon0) == 0) {
        return 0;
    }
    if (x1_RgWeaponIsNotBusy(weapon1) == 0) {
        return 0;
    }
    /* Each attack type checks the weapon names, or the unarmed state, for both hands. */
    switch (attackType) {
    case 0:
        if (_IsSpecWep(weapon1, x1_text(X1_TEXT_OV12_HISSATU_WEAPON_NAME_LM11VX)) != 0) {
            if (_IsSpecWep(weapon0, x1_text(X1_TEXT_OV12_HISSATU_WEAPON_NAME_SHD02AG)) != 0) {
                return 1;
            }
            if (_IsSpecWep(weapon0, x1_text(X1_TEXT_OV12_HISSATU_WEAPON_NAME_SHD12VX)) != 0) {
                return 1;
            }
        }
        break;
    case 2:
        if (_IsSpecWep(weapon1, x1_text(X1_TEXT_OV12_HISSATU_WEAPON_NAME_HG75VX)) != 0 ||
            _IsSpecWep(weapon1, x1_text(X1_TEXT_OV12_HISSATU_WEAPON_NAME_HG45VX)) != 0) {
            if (_IsSpecWep(weapon0, x1_text(X1_TEXT_OV12_HISSATU_WEAPON_NAME_HG75VX)) != 0) {
                return 1;
            }
            if (_IsSpecWep(weapon0, x1_text(X1_TEXT_OV12_HISSATU_WEAPON_NAME_HG45VX)) != 0) {
                return 1;
            }
        }
        break;
    case 4:
        if (_IsSpecWep(weapon0, x1_text(X1_TEXT_OV12_HISSATU_WEAPON_NAME_ER_VX)) != 0) {
            if (_IsSpecWep(weapon1, x1_text(X1_TEXT_OV12_HISSATU_WEAPON_NAME_HG75VX)) != 0) {
                return 1;
            }
            if (_IsSpecWep(weapon1, x1_text(X1_TEXT_OV12_HISSATU_WEAPON_NAME_HG45VX)) != 0) {
                return 1;
            }
        }
        break;
    case 5:
        if (_IsSpecWep(weapon1, x1_text(X1_TEXT_OV12_HISSATU_WEAPON_NAME_BSW13AG)) != 0 &&
            _IsSpecWep(weapon0, x1_text(X1_TEXT_OV12_HISSATU_WEAPON_NAME_GRD20AG)) != 0) {
            return 1;
        }
        break;
    case 3:
        if (_IsUnarmed(weapon1) != 0) {
            if (_IsUnarmed(weapon0) != 0) {
                return 1;
            }
        }
        break;
    case 1:
        if (_IsSpecWep(weapon1, x1_text(X1_TEXT_OV12_HISSATU_WEAPON_NAME_HMR55AG)) != 0 &&
            _IsSpecWep(weapon0, x1_text(X1_TEXT_OV12_HISSATU_WEAPON_NAME_HMR55AG)) != 0) {
            return 1;
        }
        break;
    default: break;
    }
    return 0;
}

const char x1_hissatuAssertNameNotNil[16] = "pszName != NIL";
