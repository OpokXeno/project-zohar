#include "common.h"
#include "shared.h"
#include "main/characterResourceTable.h"
#include "main/gameLoop.h"
#include "main/gameLoopRuntime.h"
#include "main/runtime.h"

extern const int x3_gPartyCostumeDefaults[];

extern CharacterResourceEntry x3_gCharacterResourceTable[];
static CharacterResourceEntry sGameOverScratchEntry;
extern const s32 x3_gPartyCostumeAlternates[];
/* Overlay callees; no header owns them yet. */
s32 x3_entryWearsDefaultArmor(s32 slot);
s32 x3_entryArmorModelGet(s32 slot);

/* Resets the party costume record: copies the default costume keys of the 16 party slots (PARTY_COSTUME_RECORD_SIZE
 * bytes of gPartyCostumeDefaults) into gPartyCostumes. No game over is involved. */
void x3_partyCostumesReset(void) {
    bcopy(x3_gPartyCostumeDefaults, x3_gPartyCostumes, PARTY_COSTUME_RECORD_SIZE);
}

/* Returns the costume key of a party slot (1..16): the alternate key of gPartyCostumeAlternates when the random roll
   or the overlay hook asks for it, the overlay's own value when it has one, else the stored key.
   Slot 0 passes the range check and indexes [-1], as in the original. */
s32 x3_partyCostumeGet(s32 slot) {
    unsigned int index = slot - 1;
    s32 result;

    if ((unsigned int)slot > PARTY_COSTUME_SLOT_COUNT) {
        return 0;
    }
    if ((GAME_LOOP_BLOCK->loopFlags & LOOP_FLAG_RANDOM_ROLL) && x3_itemHeldOrWornTest(slot) != 0) {
        return x3_gPartyCostumeAlternates[index];
    }
    if (x3_entryWearsDefaultArmor(slot) != 0) {
        return x3_gPartyCostumeAlternates[index];
    }
    result = x3_entryArmorModelGet(slot);
    if (result != 0) {
        return result;
    }
    return x3_gPartyCostumes[index];
}

/* Stores the costume key of a party slot (1..16). Slot 0 passes the range check and writes [-1], as in the original. */
s32 x3_partyCostumeSet(unsigned int slot, s32 value) {
    unsigned int index = slot - 1;
    if (slot > PARTY_COSTUME_SLOT_COUNT) {
        return 0;
    }
    x3_gPartyCostumes[index] = value;
    return 1;
}

/* Returns the 12-byte character resource entry (model key, battle motion pack key, field motion pack key) for a 1-based
   character id, or 0 out of range; ids below 13 return a scratch copy whose model key is the current costume from
   partyCostumeGet. */
CharacterResourceEntry *x3_characterResourceGet(s32 id) {
    if ((unsigned int)(id - 1) >= CHARACTER_RESOURCE_COUNT) {
        return 0;
    }
    if (id < CHARACTER_RESOURCE_FIRST_FIXED_ID) {
        sGameOverScratchEntry = x3_gCharacterResourceTable[id - 1];
        sGameOverScratchEntry.modelKey = x3_partyCostumeGet(id);
        return &sGameOverScratchEntry;
    }
    return &x3_gCharacterResourceTable[id - 1];
}

extern s32 x3_gWeaponModelKeys[];

/* Address of the weapon model key at a 1-based position of gWeaponModelKeys; other files read the keys through it. */
void *x3_weaponModelKeyAt(s32 slotNumber) {
    return &x3_gWeaponModelKeys[slotNumber - 1];
}

/* Returns the 1-based character id whose model key (first field) is key, or 0. */
s32 x3_characterIdFindByModelKey(s32 key) {
    s32 i;

    for (i = 0; i < CHARACTER_RESOURCE_COUNT; i++) {
        if (x3_gCharacterResourceTable[i].modelKey == key) {
            return i + 1;
        }
    }
    return 0;
}

typedef struct CharacterRecordHeader {
    u8 unk_00[0x1A];
    u16 flags; /* 0x1A */
} CharacterRecordHeader;
CharacterRecordHeader *x3_batUnitRecordGet(s32 id);
/* Tests flag 0x800 of the character record with this id; 0 when there is no record. Not related to the game-over table.
 */
s32 x3_characterInfoHasFlag800(s32 id) {
    CharacterRecordHeader *record;

    record = x3_batUnitRecordGet(id);
    if (record == 0) {
        return 0;
    }
    return (record->flags >> 11) & 1; /* bit 0x800 of the record flags */
}

void x3_cameraActorFalloffUpdate(void);
void x3_cameraActorFalloffReset(void);

/* Calls the camera falloff update, then the camera falloff reset. Not related to the game-over table. */
void x3_cameraActorFalloffStep(void) {
    x3_cameraActorFalloffUpdate();
    x3_cameraActorFalloffReset();
}

/* .rodata: the default party costume keys, the alternate costume keys followed by the ANSI-coloured debug texts, then
 * the string pool of the key tables, in address order. */
const int x3_gPartyCostumeDefaults[18] = {
    0x2000001, 0x200001E, 0x2000018, 0x2000024, 0x2000010, 0x2000021, 0x200001A, 0x200002A, 0x2000029,
    0x2000026, 0x0,       0x0,       0x2060002, 0x2060004, 0x2060001, 0x2060005, 0x0,       0x0,
};

const s32 x3_gPartyCostumeAlternates[48] = {
    0x2000007,  0x2000020,  0x2000019,  0x2000025,  0x2000017,  0x2000022,  0x200001C,  0x200002A,
    0x2000029,  0x2000026,  0x0,        0x0,        0x2060002,  0x2060004,  0x2060001,  0x2060005,
    0x0,        0x0,        0x35335B1B, 0x76613C6D, 0x616C6961, 0x3E656C62, 0x6D5B1B,   0x0,
    0x32335B1B, 0x74733C6D, 0x6D616572, 0x66756220, 0x3E726566, 0x6D5B1B,   0x32335B1B, 0x616D3C6D,
    0x61642070, 0x1B3E6174, 0x6D5B,     0x0,        0x32335B1B, 0x66653C6D, 0x74636566, 0x63617020,
    0x5B1B3E6B, 0x6D,       0x36335B1B, 0x6E753C6D, 0x776F6E6B, 0x5B1B3E6E, 0x6D,       0x0,
};

const char x3_gXcNameE3MEV23[16] = "E3_MEV23";
const char x3_gXcNameE3MEV22[16] = "E3_MEV22";
const char x3_gXcNameE3MEV21[16] = "E3_MEV21";
const char x3_gXcNameE3MEV20[16] = "E3_MEV20";
const char x3_gXcNameE3MEV19[16] = "E3_MEV19";
const char x3_gXcNameE3MEV18[16] = "E3_MEV18";
const char x3_gXcNameE3MEV17[16] = "E3_MEV17";
const char x3_gXcNameE3MEV16[16] = "E3_MEV16";
const char x3_gXcNameE3MEV15[16] = "E3_MEV15";
const char x3_gXcNameE3MEV14[16] = "E3_MEV14";
const char x3_gXcNameE3MEV13[16] = "E3_MEV13";
const char x3_gXcNameE3MEV12[16] = "E3_MEV12";
const char x3_gXcNameE3MEV11[16] = "E3_MEV11";
const char x3_gXcNameE3MEV10[16] = "E3_MEV10";
const char x3_gXcNameE3MEV09[16] = "E3_MEV09";
const char x3_gXcNameE3MEV08[16] = "E3_MEV08";
const char x3_gXcNameE3MEV07[16] = "E3_MEV07";
const char x3_gXcNameE3MEV06[16] = "E3_MEV06";
const char x3_gXcNameE3MEV05[16] = "E3_MEV05";
const char x3_gXcNameE3MEV04[16] = "E3_MEV04";
const char x3_gXcNameE3MEV03[16] = "E3_MEV03";
const char x3_gXcNameE3MEV02[16] = "E3_MEV02";
const char x3_gXcNameE3MEV01[16] = "E3_MEV01";
const char x3_gXcNameE3ZDA22[16] = "E3_ZDA22";
const char x3_gXcNameE3ZDA21[16] = "E3_ZDA21";
const char x3_gXcNameE3ZDA20[16] = "E3_ZDA20";
const char x3_gXcNameE3ZDA19[16] = "E3_ZDA19";
const char x3_gXcNameE3ZDA18[16] = "E3_ZDA18";
const char x3_gXcNameE3ZDA17[16] = "E3_ZDA17";
const char x3_gXcNameE3ZDA16[16] = "E3_ZDA16";
const char x3_gXcNameE3ZDA15[16] = "E3_ZDA15";
const char x3_gXcNameE3ZDA14[16] = "E3_ZDA14";
const char x3_gXcNameE3ZDA13[16] = "E3_ZDA13";
const char x3_gXcNameE3ZDA12[16] = "E3_ZDA12";
const char x3_gXcNameE3ZDA11[16] = "E3_ZDA11";
const char x3_gXcNameE3ZDA10[16] = "E3_ZDA10";
const char x3_gXcNameE3ZDA09[16] = "E3_ZDA09";
const char x3_gXcNameE3ZDA08[16] = "E3_ZDA08";
const char x3_gXcNameE3ZDA07[16] = "E3_ZDA07";
const char x3_gXcNameE3ZDA06[16] = "E3_ZDA06";
const char x3_gXcNameE3ZDA05[16] = "E3_ZDA05";
const char x3_gXcNameE3ZDA04[16] = "E3_ZDA04";
const char x3_gXcNameE3ZDA03[16] = "E3_ZDA03";
const char x3_gXcNameE3ZDA02[16] = "E3_ZDA02";
const char x3_gXcNameE3ZDA01[16] = "E3_ZDA01";
const char x3_gXcNameE3ZCF16[16] = "E3_ZCF16";
const char x3_gXcNameE3ZCF15[16] = "E3_ZCF15";
const char x3_gXcNameE3ZCF14[16] = "E3_ZCF14";
const char x3_gXcNameE3ZCF13[16] = "E3_ZCF13";
const char x3_gXcNameE3ZCF12[16] = "E3_ZCF12";
const char x3_gXcNameE3ZCF11[16] = "E3_ZCF11";
const char x3_gXcNameE3ZCF10[16] = "E3_ZCF10";
const char x3_gXcNameE3ZCF09[16] = "E3_ZCF09";
const char x3_gXcNameE3ZCF08[16] = "E3_ZCF08";
const char x3_gXcNameE3ZCF07[16] = "E3_ZCF07";
const char x3_gXcNameE3ZCF06[16] = "E3_ZCF06";
const char x3_gXcNameE3ZCF05[16] = "E3_ZCF05";
const char x3_gXcNameE3ZCF04[16] = "E3_ZCF04";
const char x3_gXcNameE3ZCF03[16] = "E3_ZCF03";
const char x3_gXcNameE3ZCF02[16] = "E3_ZCF02";
const char x3_gXcNameE3ZCF01[16] = "E3_ZCF01";
const char x3_gXcNameE3UMD10[16] = "E3_UMD10";
const char x3_gXcNameE3UMD09[16] = "E3_UMD09";
const char x3_gXcNameE3UMD08[16] = "E3_UMD08";
const char x3_gXcNameE3UMD07[16] = "E3_UMD07";
const char x3_gXcNameE3UMD06[16] = "E3_UMD06";
const char x3_gXcNameE3UMD05[16] = "E3_UMD05";
const char x3_gXcNameE3UMD04[16] = "E3_UMD04";
const char x3_gXcNameE3UMD03[16] = "E3_UMD03";
const char x3_gXcNameE3UMD02[16] = "E3_UMD02";
const char x3_gXcNameE3UMD01[16] = "E3_UMD01";
const char x3_gXcNameE3SYU15[16] = "E3_SYU15";
const char x3_gXcNameE3SYU14[16] = "E3_SYU14";
const char x3_gXcNameE3SYU13[16] = "E3_SYU13";
const char x3_gXcNameE3SYU12[16] = "E3_SYU12";
const char x3_gXcNameE3SYU11[16] = "E3_SYU11";
const char x3_gXcNameE3SYU10[16] = "E3_SYU10";
const char x3_gXcNameE3SYU09[16] = "E3_SYU09";
const char x3_gXcNameE3SYU08[16] = "E3_SYU08";
const char x3_gXcNameE3SYU07[16] = "E3_SYU07";
const char x3_gXcNameE3SYU06[16] = "E3_SYU06";
const char x3_gXcNameE3SYU05[16] = "E3_SYU05";
const char x3_gXcNameE3SYU04[16] = "E3_SYU04";
const char x3_gXcNameE3SYU03[16] = "E3_SYU03";
const char x3_gXcNameE3SYU02[16] = "E3_SYU02";
const char x3_gXcNameE3SYU01[16] = "E3_SYU01";
const char x3_gXcNameE3REN18[16] = "E3_REN18";
const char x3_gXcNameE3REN17[16] = "E3_REN17";
const char x3_gXcNameE3REN16[16] = "E3_REN16";
const char x3_gXcNameE3REN15[16] = "E3_REN15";
const char x3_gXcNameE3REN14[16] = "E3_REN14";
const char x3_gXcNameE3REN13[16] = "E3_REN13";
const char x3_gXcNameE3REN12[16] = "E3_REN12";
const char x3_gXcNameE3REN11[16] = "E3_REN11";
const char x3_gXcNameE3REN10[16] = "E3_REN10";
const char x3_gXcNameE3REN09[16] = "E3_REN09";
const char x3_gXcNameE3REN08[16] = "E3_REN08";
const char x3_gXcNameE3REN07[16] = "E3_REN07";
const char x3_gXcNameE3REN06[16] = "E3_REN06";
const char x3_gXcNameE3REN05[16] = "E3_REN05";
const char x3_gXcNameE3REN04[16] = "E3_REN04";
const char x3_gXcNameE3REN03[16] = "E3_REN03";
const char x3_gXcNameE3REN02[16] = "E3_REN02";
const char x3_gXcNameE3REN01[16] = "E3_REN01";
const char x3_gXcNameE3RAV23[16] = "E3_RAV23";
const char x3_gXcNameE3RAV22[16] = "E3_RAV22";
const char x3_gXcNameE3RAV21[16] = "E3_RAV21";
const char x3_gXcNameE3RAV20[16] = "E3_RAV20";
const char x3_gXcNameE3RAV19[16] = "E3_RAV19";
const char x3_gXcNameE3RAV18[16] = "E3_RAV18";
const char x3_gXcNameE3RAV17[16] = "E3_RAV17";
const char x3_gXcNameE3RAV16[16] = "E3_RAV16";
const char x3_gXcNameE3RAV15[16] = "E3_RAV15";
const char x3_gXcNameE3RAV14[16] = "E3_RAV14";
const char x3_gXcNameE3RAV13[16] = "E3_RAV13";
const char x3_gXcNameE3RAV12[16] = "E3_RAV12";
const char x3_gXcNameE3RAV11[16] = "E3_RAV11";
const char x3_gXcNameE3RAV10[16] = "E3_RAV10";
const char x3_gXcNameE3RAV09[16] = "E3_RAV09";
const char x3_gXcNameE3RAV08[16] = "E3_RAV08";
const char x3_gXcNameE3RAV07[16] = "E3_RAV07";
const char x3_gXcNameE3RAV06[16] = "E3_RAV06";
const char x3_gXcNameE3RAV05[16] = "E3_RAV05";
const char x3_gXcNameE3RAV04[16] = "E3_RAV04";
const char x3_gXcNameE3RAV03[16] = "E3_RAV03";
const char x3_gXcNameE3RAV02[16] = "E3_RAV02";
const char x3_gXcNameE3RAV01[16] = "E3_RAV01";
const char x3_gXcNameE3MUJ05[16] = "E3_MUJ05";
const char x3_gXcNameE3MUJ04[16] = "E3_MUJ04";
const char x3_gXcNameE3MUJ03[16] = "E3_MUJ03";
const char x3_gXcNameE3MUJ02[16] = "E3_MUJ02";
const char x3_gXcNameE3MUJ01[16] = "E3_MUJ01";
const char x3_gXcNameE3MOR17[16] = "E3_MOR17";
const char x3_gXcNameE3MOR16[16] = "E3_MOR16";
const char x3_gXcNameE3MOR15[16] = "E3_MOR15";
const char x3_gXcNameE3MOR14[16] = "E3_MOR14";
const char x3_gXcNameE3MOR13[16] = "E3_MOR13";
const char x3_gXcNameE3MOR12[16] = "E3_MOR12";
const char x3_gXcNameE3MOR11[16] = "E3_MOR11";
const char x3_gXcNameE3MOR10[16] = "E3_MOR10";
const char x3_gXcNameE3MOR09[16] = "E3_MOR09";
const char x3_gXcNameE3MOR08[16] = "E3_MOR08";
const char x3_gXcNameE3MOR07[16] = "E3_MOR07";
const char x3_gXcNameE3MOR06[16] = "E3_MOR06";
const char x3_gXcNameE3MOR05[16] = "E3_MOR05";
const char x3_gXcNameE3MOR04[16] = "E3_MOR04";
const char x3_gXcNameE3MOR03[16] = "E3_MOR03";
const char x3_gXcNameE3MOR02[16] = "E3_MOR02";
const char x3_gXcNameE3MOR01[16] = "E3_MOR01";
const char x3_gXcNameE3MIK25[16] = "E3_MIK25";
const char x3_gXcNameE3MIK24[16] = "E3_MIK24";
const char x3_gXcNameE3MIK23[16] = "E3_MIK23";
const char x3_gXcNameE3MIK22[16] = "E3_MIK22";
const char x3_gXcNameE3MIK21[16] = "E3_MIK21";
const char x3_gXcNameE3MIK20[16] = "E3_MIK20";
const char x3_gXcNameE3MIK19[16] = "E3_MIK19";
const char x3_gXcNameE3MIK18[16] = "E3_MIK18";
const char x3_gXcNameE3MIK17[16] = "E3_MIK17";
const char x3_gXcNameE3MIK16[16] = "E3_MIK16";
const char x3_gXcNameE3MIK15[16] = "E3_MIK15";
const char x3_gXcNameE3MIK14[16] = "E3_MIK14";
const char x3_gXcNameE3MIK13[16] = "E3_MIK13";
const char x3_gXcNameE3MIK12[16] = "E3_MIK12";
const char x3_gXcNameE3MIK11[16] = "E3_MIK11";
const char x3_gXcNameE3MIK10[16] = "E3_MIK10";
const char x3_gXcNameE3MIK09[16] = "E3_MIK09";
const char x3_gXcNameE3MIK08[16] = "E3_MIK08";
const char x3_gXcNameE3MIK07[16] = "E3_MIK07";
const char x3_gXcNameE3MIK06[16] = "E3_MIK06";
const char x3_gXcNameE3MIK05[16] = "E3_MIK05";
const char x3_gXcNameE3MIK04[16] = "E3_MIK04";
const char x3_gXcNameE3MIK03[16] = "E3_MIK03";
const char x3_gXcNameE3MIK02[16] = "E3_MIK02";
const char x3_gXcNameE3MIK01[16] = "E3_MIK01";
const char x3_gXcNameE3MER07[16] = "E3_MER07";
const char x3_gXcNameE3MER06[16] = "E3_MER06";
const char x3_gXcNameE3MER05[16] = "E3_MER05";
const char x3_gXcNameE3MER04[16] = "E3_MER04";
const char x3_gXcNameE3MER03[16] = "E3_MER03";
const char x3_gXcNameE3MER02[16] = "E3_MER02";
const char x3_gXcNameE3MER01[16] = "E3_MER01";
const char x3_gXcNameE3KYO07[16] = "E3_KYO07";
const char x3_gXcNameE3KYO06[16] = "E3_KYO06";
const char x3_gXcNameE3KYO05[16] = "E3_KYO05";
const char x3_gXcNameE3KYO04[16] = "E3_KYO04";
const char x3_gXcNameE3KYO03[16] = "E3_KYO03";
const char x3_gXcNameE3KYO02[16] = "E3_KYO02";
const char x3_gXcNameE3KYO01[16] = "E3_KYO01";
const char x3_gXcNameE3KYM02[16] = "E3_KYM02";
const char x3_gXcNameE3KYM01[16] = "E3_KYM01";
const char x3_gXcNameE3HOS25[16] = "E3_HOS25";
const char x3_gXcNameE3HOS24[16] = "E3_HOS24";
const char x3_gXcNameE3HOS23[16] = "E3_HOS23";
const char x3_gXcNameE3HOS22[16] = "E3_HOS22";
const char x3_gXcNameE3HOS21[16] = "E3_HOS21";
const char x3_gXcNameE3HOS20[16] = "E3_HOS20";
const char x3_gXcNameE3HOS19[16] = "E3_HOS19";
const char x3_gXcNameE3HOS18[16] = "E3_HOS18";
const char x3_gXcNameE3HOS17[16] = "E3_HOS17";
const char x3_gXcNameE3HOS16[16] = "E3_HOS16";
const char x3_gXcNameE3HOS15[16] = "E3_HOS15";
const char x3_gXcNameE3HOS14[16] = "E3_HOS14";
const char x3_gXcNameE3HOS13[16] = "E3_HOS13";
const char x3_gXcNameE3HOS12[16] = "E3_HOS12";
const char x3_gXcNameE3HOS11[16] = "E3_HOS11";
const char x3_gXcNameE3HOS10[16] = "E3_HOS10";
const char x3_gXcNameE3HOS09[16] = "E3_HOS09";
const char x3_gXcNameE3HOS08[16] = "E3_HOS08";
const char x3_gXcNameE3HOS07[16] = "E3_HOS07";
const char x3_gXcNameE3HOS06[16] = "E3_HOS06";
const char x3_gXcNameE3HOS05[16] = "E3_HOS05";
const char x3_gXcNameE3HOS04[16] = "E3_HOS04";
const char x3_gXcNameE3HOS03[16] = "E3_HOS03";
const char x3_gXcNameE3HOS02[16] = "E3_HOS02";
const char x3_gXcNameE3HOS01[16] = "E3_HOS01";
const char x3_gXcNameE3HAK22[16] = "E3_HAK22";
const char x3_gXcNameE3HAK21[16] = "E3_HAK21";
const char x3_gXcNameE3HAK20[16] = "E3_HAK20";
const char x3_gXcNameE3HAK19[16] = "E3_HAK19";
const char x3_gXcNameE3HAK18[16] = "E3_HAK18";
const char x3_gXcNameE3HAK17[16] = "E3_HAK17";
const char x3_gXcNameE3HAK16[16] = "E3_HAK16";
const char x3_gXcNameE3HAK15[16] = "E3_HAK15";
const char x3_gXcNameE3HAK14[16] = "E3_HAK14";
const char x3_gXcNameE3HAK13[16] = "E3_HAK13";
const char x3_gXcNameE3HAK12[16] = "E3_HAK12";
const char x3_gXcNameE3HAK11[16] = "E3_HAK11";
const char x3_gXcNameE3HAK10[16] = "E3_HAK10";
const char x3_gXcNameE3HAK09[16] = "E3_HAK09";
const char x3_gXcNameE3HAK08[16] = "E3_HAK08";
const char x3_gXcNameE3HAK07[16] = "E3_HAK07";
const char x3_gXcNameE3HAK06[16] = "E3_HAK06";
const char x3_gXcNameE3HAK05[16] = "E3_HAK05";
const char x3_gXcNameE3HAK04[16] = "E3_HAK04";
const char x3_gXcNameE3HAK03[16] = "E3_HAK03";
const char x3_gXcNameE3HAK02[16] = "E3_HAK02";
const char x3_gXcNameE3HAK01[16] = "E3_HAK01";
const char x3_gXcNameE3ELS10[16] = "E3_ELS10";
const char x3_gXcNameE3ELS09[16] = "E3_ELS09";
const char x3_gXcNameE3ELS08[16] = "E3_ELS08";
const char x3_gXcNameE3ELS07[16] = "E3_ELS07";
const char x3_gXcNameE3ELS06[16] = "E3_ELS06";
const char x3_gXcNameE3ELS05[16] = "E3_ELS05";
const char x3_gXcNameE3ELS04[16] = "E3_ELS04";
const char x3_gXcNameE3ELS03[16] = "E3_ELS03";
const char x3_gXcNameE3ELS02[16] = "E3_ELS02";
const char x3_gXcNameE3ELS01[16] = "E3_ELS01";
const char x3_gXcNameE3DYU13[16] = "E3_DYU13";
const char x3_gXcNameE3DYU12[16] = "E3_DYU12";
const char x3_gXcNameE3DYU11[16] = "E3_DYU11";
const char x3_gXcNameE3DYU10[16] = "E3_DYU10";
const char x3_gXcNameE3DYU09[16] = "E3_DYU09";
const char x3_gXcNameE3DYU08[16] = "E3_DYU08";
const char x3_gXcNameE3DYU07[16] = "E3_DYU07";
const char x3_gXcNameE3DYU06[16] = "E3_DYU06";
const char x3_gXcNameE3DYU05[16] = "E3_DYU05";
const char x3_gXcNameE3DYU04[16] = "E3_DYU04";
const char x3_gXcNameE3DYU03[16] = "E3_DYU03";
const char x3_gXcNameE3DYU02[16] = "E3_DYU02";
const char x3_gXcNameE3DYU01[16] = "E3_DYU01";
const char x3_gXcNameE3DOU12[16] = "E3_DOU12";
const char x3_gXcNameE3DOU11[16] = "E3_DOU11";
const char x3_gXcNameE3DOU10[16] = "E3_DOU10";
const char x3_gXcNameE3DOU09[16] = "E3_DOU09";
const char x3_gXcNameE3DOU08[16] = "E3_DOU08";
const char x3_gXcNameE3DOU07[16] = "E3_DOU07";
const char x3_gXcNameE3DOU06[16] = "E3_DOU06";
const char x3_gXcNameE3DOU05[16] = "E3_DOU05";
const char x3_gXcNameE3DOU04[16] = "E3_DOU04";
const char x3_gXcNameE3DOU03[16] = "E3_DOU03";
const char x3_gXcNameE3DOU02[16] = "E3_DOU02";
const char x3_gXcNameE3DOU01[16] = "E3_DOU01";
const char x3_gXcNameE3CIT11[16] = "E3_CIT11";
const char x3_gXcNameE3CIT10[16] = "E3_CIT10";
const char x3_gXcNameE3CIT09[16] = "E3_CIT09";
const char x3_gXcNameE3CIT08[16] = "E3_CIT08";
const char x3_gXcNameE3CIT07[16] = "E3_CIT07";
const char x3_gXcNameE3CIT06[16] = "E3_CIT06";
const char x3_gXcNameE3CIT05[16] = "E3_CIT05";
const char x3_gXcNameE3CIT04[16] = "E3_CIT04";
const char x3_gXcNameE3CIT03[16] = "E3_CIT03";
const char x3_gXcNameE3CIT02[16] = "E3_CIT02";
const char x3_gXcNameE3CIT01[16] = "E3_CIT01";
const char x3_gXcNameMdlMapCf[16] = "mdl\\map\\cf\\";
const char x3_gXcNameBSPB01[8] = "BSP_B01";
const char x3_gXcNameMIKB13[8] = "MIK_B13";
const char x3_gXcNameMIKB12[8] = "MIK_B12";
const char x3_gXcNameMIKB11[8] = "MIK_B11";
const char x3_gXcNameMIKB10[8] = "MIK_B10";
const char x3_gXcNameMIKB09[8] = "MIK_B09";
const char x3_gXcNameMIKB08[8] = "MIK_B08";
const char x3_gXcNameMIKB07[8] = "MIK_B07";
const char x3_gXcNameMIKB06[8] = "MIK_B06";
const char x3_gXcNameMIKB05[8] = "MIK_B05";
const char x3_gXcNameMIKB04[8] = "MIK_B04";
const char x3_gXcNameMIKB03[8] = "MIK_B03";
const char x3_gXcNameMIKB02[8] = "MIK_B02";
const char x3_gXcNameMIKB01[8] = "MIK_B01";
const char x3_gXcNameHAKB13[8] = "HAK_B13";
const char x3_gXcNameHAKB12[8] = "HAK_B12";
const char x3_gXcNameHAKB11[8] = "HAK_B11";
const char x3_gXcNameHAKB10[8] = "HAK_B10";
const char x3_gXcNameHAKB09[8] = "HAK_B09";
const char x3_gXcNameHAKB08[8] = "HAK_B08";
const char x3_gXcNameHAKB07[8] = "HAK_B07";
const char x3_gXcNameHAKB06[8] = "HAK_B06";
const char x3_gXcNameHAKB05[8] = "HAK_B05";
const char x3_gXcNameHAKB04[8] = "HAK_B04";
const char x3_gXcNameHAKB03[8] = "HAK_B03";
const char x3_gXcNameHAKB02[8] = "HAK_B02";
const char x3_gXcNameHAKB01[8] = "HAK_B01";
const char x3_gXcNameDYUB03[8] = "DYU_B03";
const char x3_gXcNameDYUB02[8] = "DYU_B02";
const char x3_gXcNameDYUB01[8] = "DYU_B01";
const char x3_gXcNameMERB03[8] = "MER_B03";
const char x3_gXcNameMERB02[8] = "MER_B02";
const char x3_gXcNameMERB01[8] = "MER_B01";
const char x3_gXcNameRAVB04[8] = "RAV_B04";
const char x3_gXcNameRAVB03[8] = "RAV_B03";
const char x3_gXcNameRAVB02[8] = "RAV_B02";
const char x3_gXcNameRAVB01[8] = "RAV_B01";
const char x3_gXcNameHOSB08[8] = "HOS_B08";
const char x3_gXcNameHOSB07[8] = "HOS_B07";
const char x3_gXcNameHOSB06[8] = "HOS_B06";
const char x3_gXcNameHOSB05[8] = "HOS_B05";
const char x3_gXcNameHOSB04[8] = "HOS_B04";
const char x3_gXcNameHOSB03[8] = "HOS_B03";
const char x3_gXcNameHOSB02[8] = "HOS_B02";
const char x3_gXcNameHOSB01[8] = "HOS_B01";
const char x3_gXcNameCITB01[8] = "CIT_B01";
const char x3_gXcNameDOUB02[8] = "DOU_B02";
const char x3_gXcNameDOUB01[8] = "DOU_B01";
const char x3_gXcNameKYOB02[8] = "KYO_B02";
const char x3_gXcNameKYOB01[8] = "KYO_B01";
const char x3_gXcNameMORB03[8] = "MOR_B03";
const char x3_gXcNameMORB02[8] = "MOR_B02";
const char x3_gXcNameMORB01[8] = "MOR_B01";
const char x3_gXcNameRENB03[8] = "REN_B03";
const char x3_gXcNameRENB02[8] = "REN_B02";
const char x3_gXcNameRENB01[8] = "REN_B01";
const char x3_gXcNameZDAB05[8] = "ZDA_B05";
const char x3_gXcNameZDAB04[8] = "ZDA_B04";
const char x3_gXcNameZDAB03[8] = "ZDA_B03";
const char x3_gXcNameZDAB02[8] = "ZDA_B02";
const char x3_gXcNameZDAB01[8] = "ZDA_B01";
const char x3_gXcNameELSB01[8] = "ELS_B01";
const char x3_gXcNameMUJB01[8] = "MUJ_B01";
const char x3_gXcNameSPCB01[8] = "SPC_B01";
const char x3_gXcNameUMDB04[8] = "UMD_B04";
const char x3_gXcNameUMDB03[8] = "UMD_B03";
const char x3_gXcNameUMDB02[8] = "UMD_B02";
const char x3_gXcNameUMDB01[8] = "UMD_B01";
const char x3_gXcNameBatleBg[16] = "batle_bg";
const char x3_gXcNameMdlMapBat[16] = "mdl\\map\\bat\\";
const char x3_gXcNameMdlMapCfTst[16] = "mdl\\map\\cf\\tst\\";
const char x3_gXcNameMdlMapCfChk[16] = "mdl\\map\\cf\\chk\\";
const char x3_gXcNameC3kosmos17[16] = "C3kosmos17";
const char x3_gXcNameC3momoH01[16] = "C3momoH01";
const char x3_gXcNameC3momoH00[16] = "C3momoH00";
const char x3_gXcNameC3allen03[16] = "C3allen03";
const char x3_gXcNameC3allenH03[16] = "C3allenH03";
const char x3_gXcNameC3allenH01[16] = "C3allenH01";
const char x3_gXcNameC3allenH00[16] = "C3allenH00";
const char x3_gXcNameC3ziggyH01[16] = "C3ziggyH01";
const char x3_gXcNameC3ziggyH00[16] = "C3ziggyH00";
const char x3_gXcNameC3chaosH02[16] = "C3chaosH02";
const char x3_gXcNameC3chaosH01[16] = "C3chaosH01";
const char x3_gXcNameC3chaosH00[16] = "C3chaosH00";
const char x3_gXcNameC3jinH02[16] = "C3jinH02";
const char x3_gXcNameC3jinH01[16] = "C3jinH01";
const char x3_gXcNameC3jinH00[16] = "C3jinH00";
const char x3_gXcNameC3jrH02[8] = "C3jrH02";
const char x3_gXcNameC3jrH01[8] = "C3jrH01";
const char x3_gXcNameC3jrH00[8] = "C3jrH00";
const char x3_gXcNameC3kosmosH07[16] = "C3kosmosH07";
const char x3_gXcNameC3kosmosH06[16] = "C3kosmosH06";
const char x3_gXcNameC3kosmosH05[16] = "C3kosmosH05";
const char x3_gXcNameC3kosmosH04[16] = "C3kosmosH04";
const char x3_gXcNameC3kosmosH01[16] = "C3kosmosH01";
const char x3_gXcNameC3kosmosH00[16] = "C3kosmosH00";
const char x3_gXcNameC3shionH09[16] = "C3shionH09";
const char x3_gXcNameC3shionH06[16] = "C3shionH06";
const char x3_gXcNameC3shionH05[16] = "C3shionH05";
const char x3_gXcNameC3shionH04[16] = "C3shionH04";
const char x3_gXcNameC3shionH00[16] = "C3shionH00";
const char x3_gXcNameC3miyuki01[16] = "C3miyuki01";
const char x3_gXcNameC3miyuki00[16] = "C3miyuki00";
const char x3_gXcNameC3canan00[16] = "C3canan00";
const char x3_gXcNameC3allen02[16] = "C3allen02";
const char x3_gXcNameC3allen01[16] = "C3allen01";
const char x3_gXcNameC3allen00[16] = "C3allen00";
const char x3_gXcNameC3ziggy01[16] = "C3ziggy01";
const char x3_gXcNameC3ziggy00[16] = "C3ziggy00";
const char x3_gXcNameC3chaos02[16] = "C3chaos02";
const char x3_gXcNameC3chaos01[16] = "C3chaos01";
const char x3_gXcNameC3chaos00[16] = "C3chaos00";
const char x3_gXcNameC3jin02[8] = "C3jin02";
const char x3_gXcNameC3jin01[8] = "C3jin01";
const char x3_gXcNameC3jin00[8] = "C3jin00";
const char x3_gXcNameC3jr99[8] = "C3jr99";
const char x3_gXcNameC3jr02[8] = "C3jr02";
const char x3_gXcNameC3jr01[8] = "C3jr01";
const char x3_gXcNameC3jr00[8] = "C3jr00";
const char x3_gXcNameC3momo01[16] = "C3momo01";
const char x3_gXcNameC3momo00[16] = "C3momo00";
const char x3_gXcNameC3kosmos07[16] = "C3kosmos07";
const char x3_gXcNameC3kosmos06[16] = "C3kosmos06";
const char x3_gXcNameC3kosmos05[16] = "C3kosmos05";
const char x3_gXcNameC3kosmos04[16] = "C3kosmos04";
const char x3_gXcNameC3kosmos03[16] = "C3kosmos03";
const char x3_gXcNameC3kosmos02[16] = "C3kosmos02";
const char x3_gXcNameC3kosmos01[16] = "C3kosmos01";
const char x3_gXcNameC3kosmos00[16] = "C3kosmos00";
const char x3_gXcNameC3shion99[16] = "C3shion99";
const char x3_gXcNameC3shion13[16] = "C3shion13";
const char x3_gXcNameC3shion12[16] = "C3shion12";
const char x3_gXcNameC3shion11[16] = "C3shion11";
const char x3_gXcNameC3shion10[16] = "C3shion10";
const char x3_gXcNameC3shion09[16] = "C3shion09";
const char x3_gXcNameC3shion08[16] = "C3shion08";
const char x3_gXcNameC3shion07[16] = "C3shion07";
const char x3_gXcNameC3shion06[16] = "C3shion06";
const char x3_gXcNameC3shion05[16] = "C3shion05";
const char x3_gXcNameC3shion04[16] = "C3shion04";
const char x3_gXcNameC3shion03[16] = "C3shion03";
const char x3_gXcNameC3shion02[16] = "C3shion02";
const char x3_gXcNameC3shion01[16] = "C3shion01";
const char x3_gXcNameC3shion00[16] = "C3shion00";
const char x3_gXcNameMdlChrPc[16] = "mdl\\chr\\pc\\";
const char x3_gXcNameC3virgilH04[16] = "C3virgilH04";
const char x3_gXcNameC3virgilH03[16] = "C3virgilH03";
const char x3_gXcNameC3virgilH02[16] = "C3virgilH02";
const char x3_gXcNameC3virgilH01[16] = "C3virgilH01";
const char x3_gXcNameC3marglisH00[16] = "C3marglisH00";
const char x3_gXcNameC3febroniaH00[16] = "C3febroniaH00";
const char x3_gXcNameC3terosH00[16] = "C3terosH00";
const char x3_gXcNameC3yurievH01[16] = "C3yurievH01";
const char x3_gXcNameC3yurievH00[16] = "C3yurievH00";
const char x3_gXcNameC3kebinH07[16] = "C3kebinH07";
const char x3_gXcNameC3kebinH03[16] = "C3kebinH03";
const char x3_gXcNameC3kebinH02[16] = "C3kebinH02";
const char x3_gXcNameC3kebinH01[16] = "C3kebinH01";
const char x3_gXcNameC3gaignunH02[16] = "C3gaignunH02";
const char x3_gXcNameC3gaignunH01[16] = "C3gaignunH01";
const char x3_gXcNameC3gaignunH00[16] = "C3gaignunH00";
const char x3_gXcNameC3albeltH00[16] = "C3albeltH00";
const char x3_gXcNameC3voyagerH01[16] = "C3voyagerH01";
const char x3_gXcNameC3virhelmH00[16] = "C3virhelmH00";
const char x3_gXcNameC3aizen00[16] = "C3aizen00";
const char x3_gXcNameC3mai00[8] = "C3mai00";
const char x3_gXcNameC3helmer00[16] = "C3helmer00";
const char x3_gXcNameC3shimam00[16] = "C3shimam00";
const char x3_gXcNameC3shidad00[16] = "C3shidad00";
const char x3_gXcNameC3scott00[16] = "C3scott00";
const char x3_gXcNameC3hakase00[16] = "C3hakase00";
const char x3_gXcNameC3maria00[16] = "C3maria00";
const char x3_gXcNameC3febronia01[16] = "C3febronia01";
const char x3_gXcNameC3febronia00[16] = "C3febronia00";
const char x3_gXcNameC3mathews00[16] = "C3mathews00";
const char x3_gXcNameC3hammer00[16] = "C3hammer00";
const char x3_gXcNameC3tonny00[16] = "C3tonny00";
const char x3_gXcNameC3sakura00[16] = "C3sakura00";
const char x3_gXcNameC3citren00[16] = "C3citren00";
const char x3_gXcNameC3shelley00[16] = "C3shelley00";
const char x3_gXcNameC3mary00[16] = "C3mary00";
const char x3_gXcNameC3yuriev01[16] = "C3yuriev01";
const char x3_gXcNameC3yuriev00[16] = "C3yuriev00";
const char x3_gXcNameC3gaignun03[16] = "C3gaignun03";
const char x3_gXcNameC3gaignun02[16] = "C3gaignun02";
const char x3_gXcNameC3gaignun01[16] = "C3gaignun01";
const char x3_gXcNameC3gaignun00[16] = "C3gaignun00";
const char x3_gXcNameC3joachim01[16] = "C3joachim01";
const char x3_gXcNameC3joachim00[16] = "C3joachim00";
const char x3_gXcNameC3yuri00[16] = "C3yuri00";
const char x3_gXcNameC3togashi00[16] = "C3togashi00";
const char x3_gXcNameC3sergius00[16] = "C3sergius00";
const char x3_gXcNameC3hynlin00[16] = "C3hynlin00";
const char x3_gXcNameC3sellers00[16] = "C3sellers00";
const char x3_gXcNameC3hermann00[16] = "C3hermann00";
const char x3_gXcNameC3richard00[16] = "C3richard00";
const char x3_gXcNameC3pelegri01[16] = "C3pelegri01";
const char x3_gXcNameC3pelegri00[16] = "C3pelegri00";
const char x3_gXcNameC3marglis01[16] = "C3marglis01";
const char x3_gXcNameC3marglis00[16] = "C3marglis00";
const char x3_gXcNameC3abel02[16] = "C3abel02";
const char x3_gXcNameC3abel01[16] = "C3abel01";
const char x3_gXcNameC3abel00[16] = "C3abel00";
const char x3_gXcNameC3nephilim01[16] = "C3nephilim01";
const char x3_gXcNameC3nephilim00[16] = "C3nephilim00";
const char x3_gXcNameC3doctus00[16] = "C3doctus00";
const char x3_gXcNameC3virhelm01[16] = "C3virhelm01";
const char x3_gXcNameC3virhelm00[16] = "C3virhelm00";
const char x3_gXcNameC3teros00[16] = "C3teros00";
const char x3_gXcNameC3virgil03[16] = "C3virgil03";
const char x3_gXcNameC3virgil02[16] = "C3virgil02";
const char x3_gXcNameC3virgil04[16] = "C3virgil04";
const char x3_gXcNameC3virgil01[16] = "C3virgil01";
const char x3_gXcNameC3virgil00[16] = "C3virgil00";
const char x3_gXcNameC3albelt01[16] = "C3albelt01";
const char x3_gXcNameC3albelt00[16] = "C3albelt00";
const char x3_gXcNameC3voyager01[16] = "C3voyager01";
const char x3_gXcNameC3voyager00[16] = "C3voyager00";
const char x3_gXcNameC3kemam01[16] = "C3kemam01";
const char x3_gXcNameC3kemam00[16] = "C3kemam00";
const char x3_gXcNameC3kebin07[16] = "C3kebin07";
const char x3_gXcNameC3kebin06[16] = "C3kebin06";
const char x3_gXcNameC3kebin05[16] = "C3kebin05";
const char x3_gXcNameC3kebin04[16] = "C3kebin04";
const char x3_gXcNameC3kebin03[16] = "C3kebin03";
const char x3_gXcNameC3kebin02[16] = "C3kebin02";
const char x3_gXcNameC3kebin01[16] = "C3kebin01";
const char x3_gXcNameC3kebin00[16] = "C3kebin00";
const char x3_gXcNameMdlChrNpc[16] = "mdl\\chr\\npc\\";
const char x3_gXcNameC3pelesol05[16] = "C3pelesol05";
const char x3_gXcNameC3pelesol04[16] = "C3pelesol04";
const char x3_gXcNameC3pelesol03[16] = "C3pelesol03";
const char x3_gXcNameC3pelesol02[16] = "C3pelesol02";
const char x3_gXcNameC3pelesol01[16] = "C3pelesol01";
const char x3_gXcNameC3pelesol00[16] = "C3pelesol00";
const char x3_gXcNameC3yurim02[16] = "C3yurim02";
const char x3_gXcNameC3yurim01[16] = "C3yurim01";
const char x3_gXcNameC3yurim00[16] = "C3yurim00";
const char x3_gXcNameC3engm02[16] = "C3engm02";
const char x3_gXcNameC3engm01[16] = "C3engm01";
const char x3_gXcNameC3engm00[16] = "C3engm00";
const char x3_gXcNameC3brealm03[16] = "C3brealm03";
const char x3_gXcNameC3brealm02[16] = "C3brealm02";
const char x3_gXcNameC3brealm01[16] = "C3brealm01";
const char x3_gXcNameC3brealm00[16] = "C3brealm00";
const char x3_gXcNameC3realf00[16] = "C3realf00";
const char x3_gXcNameC3realm00[16] = "C3realm00";
const char x3_gXcNameC3duf02[8] = "C3duf02";
const char x3_gXcNameC3duf01[8] = "C3duf01";
const char x3_gXcNameC3duf00[8] = "C3duf00";
const char x3_gXcNameC3dum03[8] = "C3dum03";
const char x3_gXcNameC3dum02[8] = "C3dum02";
const char x3_gXcNameC3dum01[8] = "C3dum01";
const char x3_gXcNameC3dum00[8] = "C3dum00";
const char x3_gXcNameC3gfgass02[16] = "C3gfgass02";
const char x3_gXcNameC3gfgass01[16] = "C3gfgass01";
const char x3_gXcNameC3gfgass00[16] = "C3gfgass00";
const char x3_gXcNameC3hyaku00[16] = "C3hyaku00";
const char x3_gXcNameC3uticm02[16] = "C3uticm02";
const char x3_gXcNameC3uticm01[16] = "C3uticm01";
const char x3_gXcNameC3uticm00[16] = "C3uticm00";
const char x3_gXcNameC3urtvm00[16] = "C3urtvm00";
const char x3_gXcNameC3gfgf04[16] = "C3gfgf04";
const char x3_gXcNameC3gfgf03[16] = "C3gfgf03";
const char x3_gXcNameC3gfgf02[16] = "C3gfgf02";
const char x3_gXcNameC3gfgf01[16] = "C3gfgf01";
const char x3_gXcNameC3gfgf00[16] = "C3gfgf00";
const char x3_gXcNameC3gfgm04[16] = "C3gfgm04";
const char x3_gXcNameC3gfgm03[16] = "C3gfgm03";
const char x3_gXcNameC3gfgm02[16] = "C3gfgm02";
const char x3_gXcNameC3gfgm01[16] = "C3gfgm01";
const char x3_gXcNameC3gfgm00[16] = "C3gfgm00";
const char x3_gXcNameC3vecf04[16] = "C3vecf04";
const char x3_gXcNameC3vecf03[16] = "C3vecf03";
const char x3_gXcNameC3vecf02[16] = "C3vecf02";
const char x3_gXcNameC3vecf01[16] = "C3vecf01";
const char x3_gXcNameC3vecf00[16] = "C3vecf00";
const char x3_gXcNameC3vecm04[16] = "C3vecm04";
const char x3_gXcNameC3vecm03[16] = "C3vecm03";
const char x3_gXcNameC3vecm02[16] = "C3vecm02";
const char x3_gXcNameC3vecm01[16] = "C3vecm01";
const char x3_gXcNameC3vecm00[16] = "C3vecm00";
const char x3_gXcNameC3uticref02[16] = "C3uticref02";
const char x3_gXcNameC3uticref01[16] = "C3uticref01";
const char x3_gXcNameC3uticref00[16] = "C3uticref00";
const char x3_gXcNameC3uticrem02[16] = "C3uticrem02";
const char x3_gXcNameC3uticrem01[16] = "C3uticrem01";
const char x3_gXcNameC3uticrem00[16] = "C3uticrem00";
const char x3_gXcNameC3zoharf02[16] = "C3zoharf02";
const char x3_gXcNameC3zoharf01[16] = "C3zoharf01";
const char x3_gXcNameC3zoharf00[16] = "C3zoharf00";
const char x3_gXcNameC3zoharm03[16] = "C3zoharm03";
const char x3_gXcNameC3zoharm02[16] = "C3zoharm02";
const char x3_gXcNameC3zoharm01[16] = "C3zoharm01";
const char x3_gXcNameC3zoharm00[16] = "C3zoharm00";
const char x3_gXcNameC3gfgsol01[16] = "C3gfgsol01";
const char x3_gXcNameC3gfgsol00[16] = "C3gfgsol00";
const char x3_gXcNameC3kereal00[16] = "C3kereal00";
const char x3_gXcNameMdlChrCfn[16] = "mdl\\chr\\cfn\\";
const char x3_gXcNameC3egirl00[16] = "C3egirl00";
const char x3_gXcNameC3saru00[16] = "C3saru00";
const char x3_gXcNameC3abby00[16] = "C3abby00";
const char x3_gXcNameC3rat00[8] = "C3rat00";
const char x3_gXcNameC3dog00[8] = "C3dog00";
const char x3_gXcNameC3cat00[8] = "C3cat00";
const char x3_gXcNameC3kitten00[16] = "C3kitten00";
const char x3_gXcNameC3ukun00[16] = "C3ukun00";
const char x3_gXcNameC3rorbo02[16] = "C3rorbo02";
const char x3_gXcNameC3rorbo01[16] = "C3rorbo01";
const char x3_gXcNameC3rorbo00[16] = "C3rorbo00";
const char x3_gXcNameC3oldf201[16] = "C3oldf201";
const char x3_gXcNameC3oldf200[16] = "C3oldf200";
const char x3_gXcNameC3oldf101[16] = "C3oldf101";
const char x3_gXcNameC3oldf100[16] = "C3oldf100";
const char x3_gXcNameC3oldm201[16] = "C3oldm201";
const char x3_gXcNameC3oldm200[16] = "C3oldm200";
const char x3_gXcNameC3oldm101[16] = "C3oldm101";
const char x3_gXcNameC3oldm100[16] = "C3oldm100";
const char x3_gXcNameC3woman401[16] = "C3woman401";
const char x3_gXcNameC3woman400[16] = "C3woman400";
const char x3_gXcNameC3woman301[16] = "C3woman301";
const char x3_gXcNameC3woman300[16] = "C3woman300";
const char x3_gXcNameC3woman201[16] = "C3woman201";
const char x3_gXcNameC3woman200[16] = "C3woman200";
const char x3_gXcNameC3woman101[16] = "C3woman101";
const char x3_gXcNameC3woman100[16] = "C3woman100";
const char x3_gXcNameC3man401[16] = "C3man401";
const char x3_gXcNameC3man400[16] = "C3man400";
const char x3_gXcNameC3man301[16] = "C3man301";
const char x3_gXcNameC3man300[16] = "C3man300";
const char x3_gXcNameC3man201[16] = "C3man201";
const char x3_gXcNameC3man200[16] = "C3man200";
const char x3_gXcNameC3man101[16] = "C3man101";
const char x3_gXcNameC3man100[16] = "C3man100";
const char x3_gXcNameC3girl501[16] = "C3girl501";
const char x3_gXcNameC3girl500[16] = "C3girl500";
const char x3_gXcNameC3girl401[16] = "C3girl401";
const char x3_gXcNameC3girl400[16] = "C3girl400";
const char x3_gXcNameC3girl301[16] = "C3girl301";
const char x3_gXcNameC3girl300[16] = "C3girl300";
const char x3_gXcNameC3girl201[16] = "C3girl201";
const char x3_gXcNameC3girl200[16] = "C3girl200";
const char x3_gXcNameC3girl101[16] = "C3girl101";
const char x3_gXcNameC3girl100[16] = "C3girl100";
const char x3_gXcNameC3boy601[16] = "C3boy601";
const char x3_gXcNameC3boy600[16] = "C3boy600";
const char x3_gXcNameC3boy501[16] = "C3boy501";
const char x3_gXcNameC3boy500[16] = "C3boy500";
const char x3_gXcNameC3boy401[16] = "C3boy401";
const char x3_gXcNameC3boy400[16] = "C3boy400";
const char x3_gXcNameC3boy301[16] = "C3boy301";
const char x3_gXcNameC3boy300[16] = "C3boy300";
const char x3_gXcNameC3boy201[16] = "C3boy201";
const char x3_gXcNameC3boy200[16] = "C3boy200";
const char x3_gXcNameC3boy101[16] = "C3boy101";
const char x3_gXcNameC3boy100[16] = "C3boy100";
const char x3_gXcNameC3kidf300[16] = "C3kidf300";
const char x3_gXcNameC3kidf201[16] = "C3kidf201";
const char x3_gXcNameC3kidf200[16] = "C3kidf200";
const char x3_gXcNameC3kidf101[16] = "C3kidf101";
const char x3_gXcNameC3kidf100[16] = "C3kidf100";
const char x3_gXcNameC3kidm300[16] = "C3kidm300";
const char x3_gXcNameC3kidm201[16] = "C3kidm201";
const char x3_gXcNameC3kidm200[16] = "C3kidm200";
const char x3_gXcNameC3kidm101[16] = "C3kidm101";
const char x3_gXcNameC3kidm100[16] = "C3kidm100";
const char x3_gXcNameC3mioldf100[16] = "C3mioldf100";
const char x3_gXcNameC3mioldm100[16] = "C3mioldm100";
const char x3_gXcNameC3miwoman100[16] = "C3miwoman100";
const char x3_gXcNameC3miman100[16] = "C3miman100";
const char x3_gXcNameC3migirl200[16] = "C3migirl200";
const char x3_gXcNameC3migirl100[16] = "C3migirl100";
const char x3_gXcNameC3miboy200[16] = "C3miboy200";
const char x3_gXcNameC3miboy100[16] = "C3miboy100";
const char x3_gXcNameC3mikidf100[16] = "C3mikidf100";
const char x3_gXcNameC3mikidm100[16] = "C3mikidm100";
const char x3_gXcNameC3reoldf100[16] = "C3reoldf100";
const char x3_gXcNameC3reoldm100[16] = "C3reoldm100";
const char x3_gXcNameC3rewoman100[16] = "C3rewoman100";
const char x3_gXcNameC3reman100[16] = "C3reman100";
const char x3_gXcNameC3regirl200[16] = "C3regirl200";
const char x3_gXcNameC3regirl100[16] = "C3regirl100";
const char x3_gXcNameC3reboy200[16] = "C3reboy200";
const char x3_gXcNameC3reboy100[16] = "C3reboy100";
const char x3_gXcNameC3rekidf100[16] = "C3rekidf100";
const char x3_gXcNameC3rekidm100[16] = "C3rekidm100";
const char x3_gXcNameMdlChrCit[16] = "mdl\\chr\\cit\\";
const char x3_gXcNameShopP[8] = "Shop_P";
const char x3_gXcNameRetP[8] = "Ret_P";
const char x3_gXcNameEvsP[8] = "Evs_P";
const char x3_gXcNameSaveP[8] = "Save_P";
const char x3_gXcNameTre002[8] = "Tre002";
const char x3_gXcNameTre001[8] = "Tre001";
const char x3_gXcNameTra001[8] = "Tra001";
const char x3_gXcNameE3obj350[16] = "E3obj350";
const char x3_gXcNameE3obj349[16] = "E3obj349";
const char x3_gXcNameE3obj348[16] = "E3obj348";
const char x3_gXcNameE3obj347[16] = "E3obj347";
const char x3_gXcNameE3obj346[16] = "E3obj346";
const char x3_gXcNameE3obj345[16] = "E3obj345";
const char x3_gXcNameE3obj344[16] = "E3obj344";
const char x3_gXcNameE3obj343[16] = "E3obj343";
const char x3_gXcNameE3obj342[16] = "E3obj342";
const char x3_gXcNameE3obj341[16] = "E3obj341";
const char x3_gXcNameE3obj340[16] = "E3obj340";
const char x3_gXcNameE3obj339[16] = "E3obj339";
const char x3_gXcNameE3obj338[16] = "E3obj338";
const char x3_gXcNameE3obj337[16] = "E3obj337";
const char x3_gXcNameE3obj336[16] = "E3obj336";
const char x3_gXcNameE3obj335[16] = "E3obj335";
const char x3_gXcNameE3obj334[16] = "E3obj334";
const char x3_gXcNameE3obj333[16] = "E3obj333";
const char x3_gXcNameE3obj332[16] = "E3obj332";
const char x3_gXcNameE3obj331[16] = "E3obj331";
const char x3_gXcNameE3obj330[16] = "E3obj330";
const char x3_gXcNameE3obj329[16] = "E3obj329";
const char x3_gXcNameE3obj328[16] = "E3obj328";
const char x3_gXcNameE3obj327[16] = "E3obj327";
const char x3_gXcNameE3obj326[16] = "E3obj326";
const char x3_gXcNameE3obj325[16] = "E3obj325";
const char x3_gXcNameE3obj324[16] = "E3obj324";
const char x3_gXcNameE3obj323[16] = "E3obj323";
const char x3_gXcNameE3obj322[16] = "E3obj322";
const char x3_gXcNameE3obj321[16] = "E3obj321";
const char x3_gXcNameE3obj320[16] = "E3obj320";
const char x3_gXcNameE3obj319[16] = "E3obj319";
const char x3_gXcNameE3obj318[16] = "E3obj318";
const char x3_gXcNameE3obj317[16] = "E3obj317";
const char x3_gXcNameE3obj316[16] = "E3obj316";
const char x3_gXcNameE3obj315[16] = "E3obj315";
const char x3_gXcNameE3obj314[16] = "E3obj314";
const char x3_gXcNameE3obj313[16] = "E3obj313";
const char x3_gXcNameE3obj312[16] = "E3obj312";
const char x3_gXcNameE3obj311[16] = "E3obj311";
const char x3_gXcNameE3obj310[16] = "E3obj310";
const char x3_gXcNameE3obj309[16] = "E3obj309";
const char x3_gXcNameE3obj308[16] = "E3obj308";
const char x3_gXcNameE3obj307[16] = "E3obj307";
const char x3_gXcNameE3obj306[16] = "E3obj306";
const char x3_gXcNameE3obj305[16] = "E3obj305";
const char x3_gXcNameE3obj304[16] = "E3obj304";
const char x3_gXcNameE3obj303[16] = "E3obj303";
const char x3_gXcNameE3obj302[16] = "E3obj302";
const char x3_gXcNameE3obj301[16] = "E3obj301";
const char x3_gXcNameE3obj300[16] = "E3obj300";
const char x3_gXcNameE3obj299[16] = "E3obj299";
const char x3_gXcNameE3obj298[16] = "E3obj298";
const char x3_gXcNameE3obj297[16] = "E3obj297";
const char x3_gXcNameE3obj296[16] = "E3obj296";
const char x3_gXcNameE3obj295[16] = "E3obj295";
const char x3_gXcNameE3obj294[16] = "E3obj294";
const char x3_gXcNameE3obj293[16] = "E3obj293";
const char x3_gXcNameE3obj292[16] = "E3obj292";
const char x3_gXcNameE3obj291[16] = "E3obj291";
const char x3_gXcNameE3obj290[16] = "E3obj290";
const char x3_gXcNameE3obj289[16] = "E3obj289";
const char x3_gXcNameE3obj288[16] = "E3obj288";
const char x3_gXcNameE3obj287[16] = "E3obj287";
const char x3_gXcNameE3obj286[16] = "E3obj286";
const char x3_gXcNameE3obj285[16] = "E3obj285";
const char x3_gXcNameE3obj284[16] = "E3obj284";
const char x3_gXcNameE3obj283[16] = "E3obj283";
const char x3_gXcNameE3obj282[16] = "E3obj282";
const char x3_gXcNameE3obj281[16] = "E3obj281";
const char x3_gXcNameE3obj280[16] = "E3obj280";
const char x3_gXcNameE3obj279[16] = "E3obj279";
const char x3_gXcNameE3obj278[16] = "E3obj278";
const char x3_gXcNameE3obj277[16] = "E3obj277";
const char x3_gXcNameE3obj276[16] = "E3obj276";
const char x3_gXcNameE3obj275[16] = "E3obj275";
const char x3_gXcNameE3obj274[16] = "E3obj274";
const char x3_gXcNameE3obj273[16] = "E3obj273";
const char x3_gXcNameE3obj272[16] = "E3obj272";
const char x3_gXcNameE3obj271[16] = "E3obj271";
const char x3_gXcNameE3obj270[16] = "E3obj270";
const char x3_gXcNameE3obj269[16] = "E3obj269";
const char x3_gXcNameE3obj268[16] = "E3obj268";
const char x3_gXcNameE3obj267[16] = "E3obj267";
const char x3_gXcNameE3obj266[16] = "E3obj266";
const char x3_gXcNameE3obj265[16] = "E3obj265";
const char x3_gXcNameE3obj264[16] = "E3obj264";
const char x3_gXcNameE3obj263[16] = "E3obj263";
const char x3_gXcNameE3obj262[16] = "E3obj262";
const char x3_gXcNameE3obj261[16] = "E3obj261";
const char x3_gXcNameE3obj260[16] = "E3obj260";
const char x3_gXcNameE3obj259[16] = "E3obj259";
const char x3_gXcNameE3obj258[16] = "E3obj258";
const char x3_gXcNameE3obj257[16] = "E3obj257";
const char x3_gXcNameE3obj256[16] = "E3obj256";
const char x3_gXcNameE3obj255[16] = "E3obj255";
const char x3_gXcNameE3obj254[16] = "E3obj254";
const char x3_gXcNameE3obj253[16] = "E3obj253";
const char x3_gXcNameE3obj252[16] = "E3obj252";
const char x3_gXcNameE3obj251[16] = "E3obj251";
const char x3_gXcNameE3obj250[16] = "E3obj250";
const char x3_gXcNameE3obj249[16] = "E3obj249";
const char x3_gXcNameE3obj248[16] = "E3obj248";
const char x3_gXcNameE3obj247[16] = "E3obj247";
const char x3_gXcNameE3obj246b[16] = "E3obj246b";
const char x3_gXcNameE3obj246a[16] = "E3obj246a";
const char x3_gXcNameE3obj245d[16] = "E3obj245d";
const char x3_gXcNameE3obj245c[16] = "E3obj245c";
const char x3_gXcNameE3obj245b[16] = "E3obj245b";
const char x3_gXcNameE3obj245a[16] = "E3obj245a";
const char x3_gXcNameE3obj245[16] = "E3obj245";
const char x3_gXcNameE3obj244[16] = "E3obj244";
const char x3_gXcNameE3obj243[16] = "E3obj243";
const char x3_gXcNameE3obj242[16] = "E3obj242";
const char x3_gXcNameE3obj241[16] = "E3obj241";
const char x3_gXcNameE3obj240[16] = "E3obj240";
const char x3_gXcNameE3obj239[16] = "E3obj239";
const char x3_gXcNameE3obj238[16] = "E3obj238";
const char x3_gXcNameE3obj237[16] = "E3obj237";
const char x3_gXcNameE3obj236[16] = "E3obj236";
const char x3_gXcNameE3obj235[16] = "E3obj235";
const char x3_gXcNameE3obj234[16] = "E3obj234";
const char x3_gXcNameE3obj233[16] = "E3obj233";
const char x3_gXcNameE3obj232[16] = "E3obj232";
const char x3_gXcNameE3obj231[16] = "E3obj231";
const char x3_gXcNameE3obj230[16] = "E3obj230";
const char x3_gXcNameE3obj229[16] = "E3obj229";
const char x3_gXcNameE3obj228[16] = "E3obj228";
const char x3_gXcNameE3obj227[16] = "E3obj227";
const char x3_gXcNameE3obj226[16] = "E3obj226";
const char x3_gXcNameE3obj225[16] = "E3obj225";
const char x3_gXcNameE3obj224[16] = "E3obj224";
const char x3_gXcNameE3obj223[16] = "E3obj223";
const char x3_gXcNameE3obj222[16] = "E3obj222";
const char x3_gXcNameE3obj221[16] = "E3obj221";
const char x3_gXcNameE3obj220[16] = "E3obj220";
const char x3_gXcNameE3obj219[16] = "E3obj219";
const char x3_gXcNameE3obj218[16] = "E3obj218";
const char x3_gXcNameE3obj217[16] = "E3obj217";
const char x3_gXcNameE3obj216[16] = "E3obj216";
const char x3_gXcNameE3obj215[16] = "E3obj215";
const char x3_gXcNameE3obj214[16] = "E3obj214";
const char x3_gXcNameE3obj213[16] = "E3obj213";
const char x3_gXcNameE3obj212[16] = "E3obj212";
const char x3_gXcNameE3obj211[16] = "E3obj211";
const char x3_gXcNameE3obj210[16] = "E3obj210";
const char x3_gXcNameE3obj209[16] = "E3obj209";
const char x3_gXcNameE3obj208[16] = "E3obj208";
const char x3_gXcNameE3obj207[16] = "E3obj207";
const char x3_gXcNameE3obj206[16] = "E3obj206";
const char x3_gXcNameE3obj205[16] = "E3obj205";
const char x3_gXcNameE3obj204[16] = "E3obj204";
const char x3_gXcNameE3obj203[16] = "E3obj203";
const char x3_gXcNameE3obj202[16] = "E3obj202";
const char x3_gXcNameE3obj201[16] = "E3obj201";
const char x3_gXcNameE3obj200[16] = "E3obj200";
const char x3_gXcNameE3obj199[16] = "E3obj199";
const char x3_gXcNameE3obj198[16] = "E3obj198";
const char x3_gXcNameE3obj197[16] = "E3obj197";
const char x3_gXcNameE3obj196[16] = "E3obj196";
const char x3_gXcNameE3obj195[16] = "E3obj195";
const char x3_gXcNameE3obj194[16] = "E3obj194";
const char x3_gXcNameE3obj193[16] = "E3obj193";
const char x3_gXcNameE3obj192[16] = "E3obj192";
const char x3_gXcNameE3obj191[16] = "E3obj191";
const char x3_gXcNameE3obj190[16] = "E3obj190";
const char x3_gXcNameE3obj189[16] = "E3obj189";
const char x3_gXcNameE3obj188[16] = "E3obj188";
const char x3_gXcNameE3obj187[16] = "E3obj187";
const char x3_gXcNameE3obj186[16] = "E3obj186";
const char x3_gXcNameE3obj185[16] = "E3obj185";
const char x3_gXcNameE3obj184[16] = "E3obj184";
const char x3_gXcNameE3obj183[16] = "E3obj183";
const char x3_gXcNameE3obj182[16] = "E3obj182";
const char x3_gXcNameE3obj181[16] = "E3obj181";
const char x3_gXcNameE3obj180[16] = "E3obj180";
const char x3_gXcNameE3obj179[16] = "E3obj179";
const char x3_gXcNameE3obj178[16] = "E3obj178";
const char x3_gXcNameE3obj177[16] = "E3obj177";
const char x3_gXcNameE3obj176[16] = "E3obj176";
const char x3_gXcNameE3obj175[16] = "E3obj175";
const char x3_gXcNameE3obj174[16] = "E3obj174";
const char x3_gXcNameE3obj173[16] = "E3obj173";
const char x3_gXcNameE3obj172[16] = "E3obj172";
const char x3_gXcNameE3obj171[16] = "E3obj171";
const char x3_gXcNameE3obj170[16] = "E3obj170";
const char x3_gXcNameE3obj169[16] = "E3obj169";
const char x3_gXcNameE3obj168[16] = "E3obj168";
const char x3_gXcNameE3obj167[16] = "E3obj167";
const char x3_gXcNameE3obj166[16] = "E3obj166";
const char x3_gXcNameE3obj165[16] = "E3obj165";
const char x3_gXcNameE3obj164[16] = "E3obj164";
const char x3_gXcNameE3obj163[16] = "E3obj163";
const char x3_gXcNameE3obj162[16] = "E3obj162";
const char x3_gXcNameE3obj161[16] = "E3obj161";
const char x3_gXcNameE3obj160[16] = "E3obj160";
const char x3_gXcNameE3obj159[16] = "E3obj159";
const char x3_gXcNameE3obj158[16] = "E3obj158";
const char x3_gXcNameE3obj157[16] = "E3obj157";
const char x3_gXcNameE3obj156[16] = "E3obj156";
const char x3_gXcNameE3obj155[16] = "E3obj155";
const char x3_gXcNameE3obj154[16] = "E3obj154";
const char x3_gXcNameE3obj153[16] = "E3obj153";
const char x3_gXcNameE3obj152[16] = "E3obj152";
const char x3_gXcNameE3obj151[16] = "E3obj151";
const char x3_gXcNameE3obj150[16] = "E3obj150";
const char x3_gXcNameE3obj149[16] = "E3obj149";
const char x3_gXcNameE3obj148[16] = "E3obj148";
const char x3_gXcNameE3obj147[16] = "E3obj147";
const char x3_gXcNameE3obj146[16] = "E3obj146";
const char x3_gXcNameE3obj145[16] = "E3obj145";
const char x3_gXcNameE3obj144[16] = "E3obj144";
const char x3_gXcNameE3obj143[16] = "E3obj143";
const char x3_gXcNameE3obj142[16] = "E3obj142";
const char x3_gXcNameE3obj141[16] = "E3obj141";
const char x3_gXcNameE3obj140[16] = "E3obj140";
const char x3_gXcNameE3obj139[16] = "E3obj139";
const char x3_gXcNameE3obj138[16] = "E3obj138";
const char x3_gXcNameE3obj137[16] = "E3obj137";
const char x3_gXcNameE3obj136[16] = "E3obj136";
const char x3_gXcNameE3obj135[16] = "E3obj135";
const char x3_gXcNameE3obj134[16] = "E3obj134";
const char x3_gXcNameE3obj133[16] = "E3obj133";
const char x3_gXcNameE3obj132[16] = "E3obj132";
const char x3_gXcNameE3obj131[16] = "E3obj131";
const char x3_gXcNameE3obj130[16] = "E3obj130";
const char x3_gXcNameE3obj129[16] = "E3obj129";
const char x3_gXcNameE3obj128[16] = "E3obj128";
const char x3_gXcNameE3obj127[16] = "E3obj127";
const char x3_gXcNameE3obj126[16] = "E3obj126";
const char x3_gXcNameE3obj125b[16] = "E3obj125b";
const char x3_gXcNameE3obj125[16] = "E3obj125";
const char x3_gXcNameE3obj124[16] = "E3obj124";
const char x3_gXcNameE3obj123[16] = "E3obj123";
const char x3_gXcNameE3obj122[16] = "E3obj122";
const char x3_gXcNameE3obj121[16] = "E3obj121";
const char x3_gXcNameE3obj120[16] = "E3obj120";
const char x3_gXcNameE3obj119[16] = "E3obj119";
const char x3_gXcNameE3obj118[16] = "E3obj118";
const char x3_gXcNameE3obj117[16] = "E3obj117";
const char x3_gXcNameE3obj116[16] = "E3obj116";
const char x3_gXcNameE3obj115[16] = "E3obj115";
const char x3_gXcNameE3obj114[16] = "E3obj114";
const char x3_gXcNameE3obj113[16] = "E3obj113";
const char x3_gXcNameE3obj112[16] = "E3obj112";
const char x3_gXcNameE3obj111[16] = "E3obj111";
const char x3_gXcNameE3obj110[16] = "E3obj110";
const char x3_gXcNameE3obj109[16] = "E3obj109";
const char x3_gXcNameE3obj108[16] = "E3obj108";
const char x3_gXcNameE3obj107[16] = "E3obj107";
const char x3_gXcNameE3obj106[16] = "E3obj106";
const char x3_gXcNameE3obj105[16] = "E3obj105";
const char x3_gXcNameE3obj104[16] = "E3obj104";
const char x3_gXcNameE3obj103[16] = "E3obj103";
const char x3_gXcNameE3obj102[16] = "E3obj102";
const char x3_gXcNameE3obj101[16] = "E3obj101";
const char x3_gXcNameE3obj100[16] = "E3obj100";
const char x3_gXcNameE3obj099[16] = "E3obj099";
const char x3_gXcNameE3obj098[16] = "E3obj098";
const char x3_gXcNameE3obj097[16] = "E3obj097";
const char x3_gXcNameE3obj096[16] = "E3obj096";
const char x3_gXcNameE3obj095[16] = "E3obj095";
const char x3_gXcNameE3obj094[16] = "E3obj094";
const char x3_gXcNameE3obj093[16] = "E3obj093";
const char x3_gXcNameE3obj092[16] = "E3obj092";
const char x3_gXcNameE3obj091[16] = "E3obj091";
const char x3_gXcNameE3obj090[16] = "E3obj090";
const char x3_gXcNameE3obj089[16] = "E3obj089";
const char x3_gXcNameE3obj088[16] = "E3obj088";
const char x3_gXcNameE3obj087[16] = "E3obj087";
const char x3_gXcNameE3obj086[16] = "E3obj086";
const char x3_gXcNameE3obj085[16] = "E3obj085";
const char x3_gXcNameE3obj084[16] = "E3obj084";
const char x3_gXcNameE3obj083[16] = "E3obj083";
const char x3_gXcNameE3obj082[16] = "E3obj082";
const char x3_gXcNameE3obj081[16] = "E3obj081";
const char x3_gXcNameE3obj080[16] = "E3obj080";
const char x3_gXcNameE3obj079[16] = "E3obj079";
const char x3_gXcNameE3obj078[16] = "E3obj078";
const char x3_gXcNameE3obj077[16] = "E3obj077";
const char x3_gXcNameE3obj076[16] = "E3obj076";
const char x3_gXcNameE3obj075[16] = "E3obj075";
const char x3_gXcNameE3obj074[16] = "E3obj074";
const char x3_gXcNameE3obj073[16] = "E3obj073";
const char x3_gXcNameE3obj072[16] = "E3obj072";
const char x3_gXcNameE3obj071b[16] = "E3obj071b";
const char x3_gXcNameE3obj071a[16] = "E3obj071a";
const char x3_gXcNameE3obj070fb[16] = "E3obj070fb";
const char x3_gXcNameE3obj070f[16] = "E3obj070f";
const char x3_gXcNameE3obj070e[16] = "E3obj070e";
const char x3_gXcNameE3obj070db[16] = "E3obj070db";
const char x3_gXcNameE3obj070d[16] = "E3obj070d";
const char x3_gXcNameE3obj070c[16] = "E3obj070c";
const char x3_gXcNameE3obj070b[16] = "E3obj070b";
const char x3_gXcNameE3obj070ab[16] = "E3obj070ab";
const char x3_gXcNameE3obj070a[16] = "E3obj070a";
const char x3_gXcNameE3obj069fb[16] = "E3obj069fb";
const char x3_gXcNameE3obj069f[16] = "E3obj069f";
const char x3_gXcNameE3obj069eb[16] = "E3obj069eb";
const char x3_gXcNameE3obj069e[16] = "E3obj069e";
const char x3_gXcNameE3obj069db[16] = "E3obj069db";
const char x3_gXcNameE3obj069d[16] = "E3obj069d";
const char x3_gXcNameE3obj069c[16] = "E3obj069c";
const char x3_gXcNameE3obj069b[16] = "E3obj069b";
const char x3_gXcNameE3obj069ab[16] = "E3obj069ab";
const char x3_gXcNameE3obj069a[16] = "E3obj069a";
const char x3_gXcNameE3obj068fb[16] = "E3obj068fb";
const char x3_gXcNameE3obj068f[16] = "E3obj068f";
const char x3_gXcNameE3obj068eb[16] = "E3obj068eb";
const char x3_gXcNameE3obj068e[16] = "E3obj068e";
const char x3_gXcNameE3obj068d[16] = "E3obj068d";
const char x3_gXcNameE3obj068cb[16] = "E3obj068cb";
const char x3_gXcNameE3obj068c[16] = "E3obj068c";
const char x3_gXcNameE3obj068bb[16] = "E3obj068bb";
const char x3_gXcNameE3obj068b[16] = "E3obj068b";
const char x3_gXcNameE3obj068ab[16] = "E3obj068ab";
const char x3_gXcNameE3obj068a[16] = "E3obj068a";
const char x3_gXcNameE3obj067[16] = "E3obj067";
const char x3_gXcNameE3obj066[16] = "E3obj066";
const char x3_gXcNameE3obj065[16] = "E3obj065";
const char x3_gXcNameE3obj064[16] = "E3obj064";
const char x3_gXcNameE3obj063[16] = "E3obj063";
const char x3_gXcNameE3obj062[16] = "E3obj062";
const char x3_gXcNameE3obj061[16] = "E3obj061";
const char x3_gXcNameE3obj060[16] = "E3obj060";
const char x3_gXcNameE3obj059[16] = "E3obj059";
const char x3_gXcNameE3obj058[16] = "E3obj058";
const char x3_gXcNameE3obj057[16] = "E3obj057";
const char x3_gXcNameE3obj056[16] = "E3obj056";
const char x3_gXcNameE3obj055[16] = "E3obj055";
const char x3_gXcNameE3obj054[16] = "E3obj054";
const char x3_gXcNameE3obj053[16] = "E3obj053";
const char x3_gXcNameE3obj052[16] = "E3obj052";
const char x3_gXcNameE3obj051[16] = "E3obj051";
const char x3_gXcNameE3obj050[16] = "E3obj050";
const char x3_gXcNameE3obj049[16] = "E3obj049";
const char x3_gXcNameE3obj048[16] = "E3obj048";
const char x3_gXcNameE3obj047[16] = "E3obj047";
const char x3_gXcNameE3obj046[16] = "E3obj046";
const char x3_gXcNameE3obj045[16] = "E3obj045";
const char x3_gXcNameE3obj044[16] = "E3obj044";
const char x3_gXcNameE3obj043[16] = "E3obj043";
const char x3_gXcNameE3obj042[16] = "E3obj042";
const char x3_gXcNameE3obj041[16] = "E3obj041";
const char x3_gXcNameE3obj040[16] = "E3obj040";
const char x3_gXcNameE3obj039[16] = "E3obj039";
const char x3_gXcNameE3obj038[16] = "E3obj038";
const char x3_gXcNameE3obj037[16] = "E3obj037";
const char x3_gXcNameE3obj036[16] = "E3obj036";
const char x3_gXcNameE3obj035[16] = "E3obj035";
const char x3_gXcNameE3obj034[16] = "E3obj034";
const char x3_gXcNameE3obj033[16] = "E3obj033";
const char x3_gXcNameE3obj032[16] = "E3obj032";
const char x3_gXcNameE3obj031[16] = "E3obj031";
const char x3_gXcNameE3obj030[16] = "E3obj030";
const char x3_gXcNameE3obj029[16] = "E3obj029";
const char x3_gXcNameE3obj028[16] = "E3obj028";
const char x3_gXcNameE3obj027[16] = "E3obj027";
const char x3_gXcNameE3obj026[16] = "E3obj026";
const char x3_gXcNameE3obj025[16] = "E3obj025";
const char x3_gXcNameE3obj024[16] = "E3obj024";
const char x3_gXcNameE3obj023[16] = "E3obj023";
const char x3_gXcNameE3obj022[16] = "E3obj022";
const char x3_gXcNameE3obj021[16] = "E3obj021";
const char x3_gXcNameE3obj020d[16] = "E3obj020d";
const char x3_gXcNameE3obj020c[16] = "E3obj020c";
const char x3_gXcNameE3obj020b[16] = "E3obj020b";
const char x3_gXcNameE3obj020a[16] = "E3obj020a";
const char x3_gXcNameE3obj020[16] = "E3obj020";
const char x3_gXcNameE3obj019[16] = "E3obj019";
const char x3_gXcNameE3obj018[16] = "E3obj018";
const char x3_gXcNameE3obj017[16] = "E3obj017";
const char x3_gXcNameE3obj016[16] = "E3obj016";
const char x3_gXcNameE3obj015[16] = "E3obj015";
const char x3_gXcNameE3obj014[16] = "E3obj014";
const char x3_gXcNameE3obj013[16] = "E3obj013";
const char x3_gXcNameE3obj012[16] = "E3obj012";
const char x3_gXcNameE3obj011[16] = "E3obj011";
const char x3_gXcNameE3obj010[16] = "E3obj010";
const char x3_gXcNameE3obj009[16] = "E3obj009";
const char x3_gXcNameE3obj008[16] = "E3obj008";
const char x3_gXcNameE3obj007[16] = "E3obj007";
const char x3_gXcNameE3obj006[16] = "E3obj006";
const char x3_gXcNameE3obj005[16] = "E3obj005";
const char x3_gXcNameE3obj004[16] = "E3obj004";
const char x3_gXcNameE3obj003[16] = "E3obj003";
const char x3_gXcNameE3obj002[16] = "E3obj002";
const char x3_gXcNameE3obj001[16] = "E3obj001";
const char x3_gXcNameE3obj000[16] = "E3obj000";
const char x3_gXcNameMdlObj[16] = "mdl\\obj\\";
const char x3_gXcNameTop035[8] = "top035";
const char x3_gXcNameTop034[8] = "top034";
const char x3_gXcNameTop033[8] = "top033";
const char x3_gXcNameTop032[8] = "top032";
const char x3_gXcNameTop031[8] = "top031";
const char x3_gXcNameTop030[8] = "top030";
const char x3_gXcNameTop029[8] = "top029";
const char x3_gXcNameTop028[8] = "top028";
const char x3_gXcNameTop027[8] = "top027";
const char x3_gXcNameTop026[8] = "top026";
const char x3_gXcNameTop025[8] = "top025";
const char x3_gXcNameTop024[8] = "top024";
const char x3_gXcNameTop023[8] = "top023";
const char x3_gXcNameTop022[8] = "top022";
const char x3_gXcNameTop021[8] = "top021";
const char x3_gXcNameTop020[8] = "top020";
const char x3_gXcNameTop019[8] = "top019";
const char x3_gXcNameTop018[8] = "top018";
const char x3_gXcNameTop017[8] = "top017";
const char x3_gXcNameTop016[8] = "top016";
const char x3_gXcNameTop015[8] = "top015";
const char x3_gXcNameTop014[8] = "top014";
const char x3_gXcNameTop013[8] = "top013";
const char x3_gXcNameTop012[8] = "top012";
const char x3_gXcNameTop011[8] = "top011";
const char x3_gXcNameTop010[8] = "top010";
const char x3_gXcNameTop009[8] = "top009";
const char x3_gXcNameTop008[8] = "top008";
const char x3_gXcNameTop007[8] = "top007";
const char x3_gXcNameTop006[8] = "top006";
const char x3_gXcNameTop005[8] = "top005";
const char x3_gXcNameTop004[8] = "top004";
const char x3_gXcNameTop003[8] = "top003";
const char x3_gXcNameTop002[8] = "top002";
const char x3_gXcNameTop001[8] = "top001";
const char x3_gXcNameRob021[8] = "rob021";
const char x3_gXcNameRob020[8] = "rob020";
const char x3_gXcNameRob019[8] = "rob019";
const char x3_gXcNameRob018[8] = "rob018";
const char x3_gXcNameRob017[8] = "rob017";
const char x3_gXcNameRob016[8] = "rob016";
const char x3_gXcNameRob015[8] = "rob015";
const char x3_gXcNameRob014[8] = "rob014";
const char x3_gXcNameRob013[8] = "rob013";
const char x3_gXcNameRob012[8] = "rob012";
const char x3_gXcNameRob011[8] = "rob011";
const char x3_gXcNameRob010[8] = "rob010";
const char x3_gXcNameRob009[8] = "rob009";
const char x3_gXcNameRob008[8] = "rob008";
const char x3_gXcNameRob007[8] = "rob007";
const char x3_gXcNameRob006[8] = "rob006";
const char x3_gXcNameRob005[8] = "rob005";
const char x3_gXcNameRob004[8] = "rob004";
const char x3_gXcNameRob003[8] = "rob003";
const char x3_gXcNameRob002[8] = "rob002";
const char x3_gXcNameRob001[8] = "rob001";
const char x3_gXcNameMac034[8] = "mac034";
const char x3_gXcNameMac033[8] = "mac033";
const char x3_gXcNameMac032[8] = "mac032";
const char x3_gXcNameMac031[8] = "mac031";
const char x3_gXcNameMac030[8] = "mac030";
const char x3_gXcNameMac029[8] = "mac029";
const char x3_gXcNameMac028[8] = "mac028";
const char x3_gXcNameMac027[8] = "mac027";
const char x3_gXcNameMac026[8] = "mac026";
const char x3_gXcNameMac025[8] = "mac025";
const char x3_gXcNameMac024[8] = "mac024";
const char x3_gXcNameMac023[8] = "mac023";
const char x3_gXcNameMac022[8] = "mac022";
const char x3_gXcNameMac021[8] = "mac021";
const char x3_gXcNameMac020[8] = "mac020";
const char x3_gXcNameMac019[8] = "mac019";
const char x3_gXcNameMac018[8] = "mac018";
const char x3_gXcNameMac017[8] = "mac017";
const char x3_gXcNameMac016[8] = "mac016";
const char x3_gXcNameMac015[8] = "mac015";
const char x3_gXcNameMac014[8] = "mac014";
const char x3_gXcNameMac013[8] = "mac013";
const char x3_gXcNameMac012[8] = "mac012";
const char x3_gXcNameMac011[8] = "mac011";
const char x3_gXcNameMac010[8] = "mac010";
const char x3_gXcNameMac009[8] = "mac009";
const char x3_gXcNameMac008[8] = "mac008";
const char x3_gXcNameMac007[8] = "mac007";
const char x3_gXcNameMac006[8] = "mac006";
const char x3_gXcNameMac005[8] = "mac005";
const char x3_gXcNameMac004[8] = "mac004";
const char x3_gXcNameMac003[8] = "mac003";
const char x3_gXcNameMac002[8] = "mac002";
const char x3_gXcNameMac001[8] = "mac001";
const char x3_gXcNameMon034[8] = "mon034";
const char x3_gXcNameMon033[8] = "mon033";
const char x3_gXcNameMon032[8] = "mon032";
const char x3_gXcNameMon031[8] = "mon031";
const char x3_gXcNameMon030[8] = "mon030";
const char x3_gXcNameMon029[8] = "mon029";
const char x3_gXcNameMon028[8] = "mon028";
const char x3_gXcNameMon027[8] = "mon027";
const char x3_gXcNameMon026[8] = "mon026";
const char x3_gXcNameMon025[8] = "mon025";
const char x3_gXcNameMon024[8] = "mon024";
const char x3_gXcNameMon023[8] = "mon023";
const char x3_gXcNameMon022[8] = "mon022";
const char x3_gXcNameMon021[8] = "mon021";
const char x3_gXcNameMon020[8] = "mon020";
const char x3_gXcNameMon019[8] = "mon019";
const char x3_gXcNameMon018[8] = "mon018";
const char x3_gXcNameMon017[8] = "mon017";
const char x3_gXcNameMon016[8] = "mon016";
const char x3_gXcNameMon015[8] = "mon015";
const char x3_gXcNameMon014[8] = "mon014";
const char x3_gXcNameMon013[8] = "mon013";
const char x3_gXcNameMon012[8] = "mon012";
const char x3_gXcNameMon011[8] = "mon011";
const char x3_gXcNameMon010[8] = "mon010";
const char x3_gXcNameMon009[8] = "mon009";
const char x3_gXcNameMon008[8] = "mon008";
const char x3_gXcNameMon007[8] = "mon007";
const char x3_gXcNameMon006[8] = "mon006";
const char x3_gXcNameMon005[8] = "mon005";
const char x3_gXcNameMon004[8] = "mon004";
const char x3_gXcNameMon003[8] = "mon003";
const char x3_gXcNameMon002[8] = "mon002";
const char x3_gXcNameMon001[8] = "mon001";
const char x3_gXcNameSol034[8] = "sol034";
const char x3_gXcNameSol033[8] = "sol033";
const char x3_gXcNameSol032[8] = "sol032";
const char x3_gXcNameSol031[8] = "sol031";
const char x3_gXcNameSol030[8] = "sol030";
const char x3_gXcNameSol029[8] = "sol029";
const char x3_gXcNameSol028[8] = "sol028";
const char x3_gXcNameSol027[8] = "sol027";
const char x3_gXcNameSol026[8] = "sol026";
const char x3_gXcNameSol025[8] = "sol025";
const char x3_gXcNameSol024[8] = "sol024";
const char x3_gXcNameSol023[8] = "sol023";
const char x3_gXcNameSol022[8] = "sol022";
const char x3_gXcNameSol021[8] = "sol021";
const char x3_gXcNameSol020[8] = "sol020";
const char x3_gXcNameSol019[8] = "sol019";
const char x3_gXcNameSol018[8] = "sol018";
const char x3_gXcNameSol017[8] = "sol017";
const char x3_gXcNameSol016[8] = "sol016";
const char x3_gXcNameSol015[8] = "sol015";
const char x3_gXcNameSol014[8] = "sol014";
const char x3_gXcNameSol013[8] = "sol013";
const char x3_gXcNameSol012[8] = "sol012";
const char x3_gXcNameSol011[8] = "sol011";
const char x3_gXcNameSol010[8] = "sol010";
const char x3_gXcNameSol009[8] = "sol009";
const char x3_gXcNameSol008[8] = "sol008";
const char x3_gXcNameSol007[8] = "sol007";
const char x3_gXcNameSol006[8] = "sol006";
const char x3_gXcNameSol005[8] = "sol005";
const char x3_gXcNameSol004[8] = "sol004";
const char x3_gXcNameSol003[8] = "sol003";
const char x3_gXcNameSol002[8] = "sol002";
const char x3_gXcNameSol001[8] = "sol001";
const char x3_gXcNameMdlEne[16] = "mdl\\ene\\";
const char x3_gXcNameM3reubenH01[16] = "M3reubenH01";
const char x3_gXcNameM3reuben01[16] = "M3reuben01";
const char x3_gXcNameM3zebulun01[16] = "M3zebulun01";
const char x3_gXcNameM3asher05[16] = "M3asher05";
const char x3_gXcNameM3asher01[16] = "M3asher01";
const char x3_gXcNameM3dinah01[16] = "M3dinah01";
const char x3_gXcNameMdlRobPcr[16] = "mdl\\rob\\pcr\\";
const char x3_gXcNameM3npcr21[16] = "M3npcr21";
const char x3_gXcNameM3npcr20[16] = "M3npcr20";
const char x3_gXcNameM3npcr19[16] = "M3npcr19";
const char x3_gXcNameM3npcr17[16] = "M3npcr17";
const char x3_gXcNameM3npcr15[16] = "M3npcr15";
const char x3_gXcNameM3npcr12[16] = "M3npcr12";
const char x3_gXcNameMdlRobNpr[16] = "mdl\\rob\\npr\\";
const char x3_gXcNameDurandal[16] = "durandal";
const char x3_gXcNameElsa[8] = "elsa";
const char x3_gXcNameE3eru04[8] = "E3eru04";
const char x3_gXcNameE3eru03[8] = "E3eru03";
const char x3_gXcNameE3eru02[8] = "E3eru02";
const char x3_gXcNameE3eru01[8] = "E3eru01";
const char x3_gXcNameMdlEtc[16] = "mdl\\etc\\";
const char x3_gXcNameReubenSp03a[16] = "reuben_sp03a";
const char x3_gXcNameReubenSp02a[16] = "reuben_sp02a";
const char x3_gXcNameReubenSp01a[16] = "reuben_sp01a";
const char x3_gXcNameReubenTh02T[16] = "reuben_th02_t";
const char x3_gXcNameReubenTh02[16] = "reuben_th02";
const char x3_gXcNameReubenTh01T[16] = "reuben_th01_t";
const char x3_gXcNameReubenTh01[16] = "reuben_th01";
const char x3_gXcNameReubenSw04T[16] = "reuben_sw04_t";
const char x3_gXcNameReubenSw04[16] = "reuben_sw04";
const char x3_gXcNameReubenSw03T[16] = "reuben_sw03_t";
const char x3_gXcNameReubenSw03[16] = "reuben_sw03";
const char x3_gXcNameReubenSw02T[16] = "reuben_sw02_t";
const char x3_gXcNameReubenSw02[16] = "reuben_sw02";
const char x3_gXcNameReubenSw01T[16] = "reuben_sw01_t";
const char x3_gXcNameReubenSw01[16] = "reuben_sw01";
const char x3_gXcNameDinahSp01a[16] = "dinah_sp01a";
const char x3_gXcNameDinahBaz01T[16] = "dinah_baz01_t";
const char x3_gXcNameDinahBaz01[16] = "dinah_baz01";
const char x3_gXcNameDinahSnp01T[16] = "dinah_snp01_t";
const char x3_gXcNameDinahSnp01[16] = "dinah_snp01";
const char x3_gXcNameDinahGat01T[16] = "dinah_gat01_t";
const char x3_gXcNameDinahGat01[16] = "dinah_gat01";
const char x3_gXcNameDinahRif01T[16] = "dinah_rif01_t";
const char x3_gXcNameDinahRif01[16] = "dinah_rif01";
const char x3_gXcNameDinahGun01T[16] = "dinah_gun01_t";
const char x3_gXcNameDinahGun01[16] = "dinah_gun01";
const char x3_gXcNameDinahSw01[16] = "dinah_sw01";
const char x3_gXcNameZebulunFun02T[16] = "zebulun_fun02_t";
const char x3_gXcNameZebulunFun02[16] = "zebulun_fun02";
const char x3_gXcNameZebulunFun01T[16] = "zebulun_fun01_t";
const char x3_gXcNameZebulunFun01[16] = "zebulun_fun01";
const char x3_gXcNameZebulunCut01T[16] = "zebulun_cut01_t";
const char x3_gXcNameZebulunCut01[16] = "zebulun_cut01";
const char x3_gXcNameZebulunNet01T[16] = "zebulun_net01_t";
const char x3_gXcNameZebulunNet01[16] = "zebulun_net01";
const char x3_gXcNameZebulunPod01T[16] = "zebulun_pod01_t";
const char x3_gXcNameZebulunPod01[16] = "zebulun_pod01";
const char x3_gXcNameZebulunSld01T[16] = "zebulun_sld01_t";
const char x3_gXcNameZebulunSld01[16] = "zebulun_sld01";
const char x3_gXcNameAsherSp03a[16] = "asher_sp03a";
const char x3_gXcNameAsherSp02a[16] = "asher_sp02a";
const char x3_gXcNameAsherSp01a[16] = "asher_sp01a";
const char x3_gXcNameAsherGre01T[16] = "asher_gre01_t";
const char x3_gXcNameAsherGre01[16] = "asher_gre01";
const char x3_gXcNameAsherBaz01T[16] = "asher_baz01_t";
const char x3_gXcNameAsherBaz01[16] = "asher_baz01";
const char x3_gXcNameAsherSgun01T[16] = "asher_sgun01_t";
const char x3_gXcNameAsherSgun01[16] = "asher_sgun01";
const char x3_gXcNameAsherSld01T[16] = "asher_sld01_t";
const char x3_gXcNameAsherSld01[16] = "asher_sld01";
const char x3_gXcNameAsherGat01T[16] = "asher_gat01_t";
const char x3_gXcNameAsherGat01[16] = "asher_gat01";
const char x3_gXcNameAllenBow01[16] = "allen_bow01";
const char x3_gXcNameCannanKif01[16] = "cannan_kif01";
const char x3_gXcNameMiyukiBox01[16] = "miyuki_box01";
const char x3_gXcNameJrLgun04[16] = "jr_lgun04";
const char x3_gXcNameJrRgun04[16] = "jr_rgun04";
const char x3_gXcNameJrLgun03[16] = "jr_lgun03";
const char x3_gXcNameJrRgun03[16] = "jr_rgun03";
const char x3_gXcNameJrLgun02T[16] = "jr_lgun02_t";
const char x3_gXcNameJrRgun02T[16] = "jr_rgun02_t";
const char x3_gXcNameJrLgun02[16] = "jr_lgun02";
const char x3_gXcNameJrRgun02[16] = "jr_rgun02";
const char x3_gXcNameJrLgun01T2[16] = "jr_lgun01_t2";
const char x3_gXcNameJrRgun01T2[16] = "jr_rgun01_t2";
const char x3_gXcNameJrLgun01T[16] = "jr_lgun01_t";
const char x3_gXcNameJrRgun01T[16] = "jr_rgun01_t";
const char x3_gXcNameJrLgun01[16] = "jr_lgun01";
const char x3_gXcNameJrRgun01[16] = "jr_rgun01";
const char x3_gXcNameChaosLarm04T[16] = "chaos_larm04_t";
const char x3_gXcNameChaosRarm04T[16] = "chaos_rarm04_t";
const char x3_gXcNameChaosLarm04[16] = "chaos_larm04";
const char x3_gXcNameChaosRarm04[16] = "chaos_rarm04";
const char x3_gXcNameChaosLarm03T[16] = "chaos_larm03_t";
const char x3_gXcNameChaosRarm03T[16] = "chaos_rarm03_t";
const char x3_gXcNameChaosLarm03[16] = "chaos_larm03";
const char x3_gXcNameChaosRarm03[16] = "chaos_rarm03";
const char x3_gXcNameChaosLarm02T[16] = "chaos_larm02_t";
const char x3_gXcNameChaosRarm02T[16] = "chaos_rarm02_t";
const char x3_gXcNameChaosLarm02[16] = "chaos_larm02";
const char x3_gXcNameChaosRarm02[16] = "chaos_rarm02";
const char x3_gXcNameChaosLarm01T[16] = "chaos_larm01_t";
const char x3_gXcNameChaosRarm01T[16] = "chaos_rarm01_t";
const char x3_gXcNameChaosLarm01[16] = "chaos_larm01";
const char x3_gXcNameChaosRarm01[16] = "chaos_rarm01";
const char x3_gXcNameKosmosSp01a[16] = "kosmos_sp01a";
const char x3_gXcNameKosmosLc02T[16] = "kosmos_lc02_t";
const char x3_gXcNameKosmosRb02T[16] = "kosmos_rb02_t";
const char x3_gXcNameKosmosLc02[16] = "kosmos_lc02";
const char x3_gXcNameKosmosRb02[16] = "kosmos_rb02";
const char x3_gXcNameKosmosLc01T[16] = "kosmos_lc01_t";
const char x3_gXcNameKosmosRb01T[16] = "kosmos_rb01_t";
const char x3_gXcNameKosmosLc01[16] = "kosmos_lc01";
const char x3_gXcNameKosmosRb01[16] = "kosmos_rb01";
const char x3_gXcNameZiggySp03a[16] = "ziggy_sp03a";
const char x3_gXcNameZiggySp02a[16] = "ziggy_sp02a";
const char x3_gXcNameZiggySp01a[16] = "ziggy_sp01a";
const char x3_gXcNameZiggyLkn03T[16] = "ziggy_lkn03_t";
const char x3_gXcNameZiggyRkn03T[16] = "ziggy_rkn03_t";
const char x3_gXcNameZiggyLkn03[16] = "ziggy_lkn03";
const char x3_gXcNameZiggyRkn03[16] = "ziggy_rkn03";
const char x3_gXcNameZiggyLkn02T[16] = "ziggy_lkn02_t";
const char x3_gXcNameZiggyRkn02T[16] = "ziggy_rkn02_t";
const char x3_gXcNameZiggyLkn02[16] = "ziggy_lkn02";
const char x3_gXcNameZiggyRkn02[16] = "ziggy_rkn02";
const char x3_gXcNameZiggyLkn01T[16] = "ziggy_lkn01_t";
const char x3_gXcNameZiggyRkn01T[16] = "ziggy_rkn01_t";
const char x3_gXcNameZiggyLkn01[16] = "ziggy_lkn01";
const char x3_gXcNameZiggyRkn01[16] = "ziggy_rkn01";
const char x3_gXcNameMomoBow04[16] = "momo_bow04";
const char x3_gXcNameMomoBow03T[16] = "momo_bow03_t";
const char x3_gXcNameMomoBow03[16] = "momo_bow03";
const char x3_gXcNameMomoBow02T[16] = "momo_bow02_t";
const char x3_gXcNameMomoBow02[16] = "momo_bow02";
const char x3_gXcNameMomoBow01T[16] = "momo_bow01_t";
const char x3_gXcNameMomoBow01[16] = "momo_bow01";
const char x3_gXcNameJinSp03a[16] = "jin_sp03a";
const char x3_gXcNameJinSaya01T[16] = "jin_saya01_t";
const char x3_gXcNameJinSaya01[16] = "jin_saya01";
const char x3_gXcNameJinSw03T[16] = "jin_sw03_t";
const char x3_gXcNameJinSw03[16] = "jin_sw03";
const char x3_gXcNameJinSw02T[16] = "jin_sw02_t";
const char x3_gXcNameJinSw02[16] = "jin_sw02";
const char x3_gXcNameJinSw01T[16] = "jin_sw01_t";
const char x3_gXcNameJinSw01[16] = "jin_sw01";
const char x3_gXcNameShionBox05[16] = "shion_box05";
const char x3_gXcNameShionBox04[16] = "shion_box04";
const char x3_gXcNameShionBox03T[16] = "shion_box03_t";
const char x3_gXcNameShionBox03[16] = "shion_box03";
const char x3_gXcNameShionBox02T[16] = "shion_box02_t";
const char x3_gXcNameShionBox02[16] = "shion_box02";
const char x3_gXcNameShionBox01T[16] = "shion_box01_t";
const char x3_gXcNameShionBox01[16] = "shion_box01";
const char x3_gXcNameMdlWpn[16] = "mdl\\wpn\\";
const char x3_gXcNameItemsChp[16] = "items.chp";
const char x3_gXcNameMdlPac[16] = "mdl\\pac\\";
const char x3_gXcNameShion11Sal[16] = "shion11_sal";
const char x3_gXcNameShion11Jol[16] = "shion11_jol";
const char x3_gXcNameShion11Thl[16] = "shion11_thl";
const char x3_gXcNameShion11Awl[16] = "shion11_awl";
const char x3_gXcNameShion11Sul[16] = "shion11_sul";
const char x3_gXcNameShion11Nol[16] = "shion11_nol";
const char x3_gXcNameShion10Nol[16] = "shion10_nol";
const char x3_gXcNameShion09Nol[16] = "shion09_nol";
const char x3_gXcNameAllen04Sal[16] = "allen04_sal";
const char x3_gXcNameAllen04Anl[16] = "allen04_anl";
const char x3_gXcNameChaos02Jol[16] = "chaos02_jol";
const char x3_gXcNameMiyuki02Sul[16] = "miyuki02_sul";
const char x3_gXcNameShion01Jol[16] = "shion01_jol";
const char x3_gXcNameDoctus02Arl[16] = "doctus02_arl";
const char x3_gXcNameAllen02Apl[16] = "allen02_apl";
const char x3_gXcNameShion02Anl[16] = "shion02_anl";
const char x3_gXcNameShion01Sal[16] = "shion01_sal";
const char x3_gXcNameChaos02Sal[16] = "chaos02_sal";
const char x3_gXcNameCanan02Arl[16] = "canan02_arl";
const char x3_gXcNameMai01Nol[16] = "mai01_nol";
const char x3_gXcNameVoyger01Nol[16] = "voyger01_nol";
const char x3_gXcNameZoharf01Nol[16] = "zoharf01_nol";
const char x3_gXcNameYuriev02Arl[16] = "yuriev02_arl";
const char x3_gXcNameYuri02Sal[16] = "yuri02_sal";
const char x3_gXcNameShion01Anl[16] = "shion01_anl";
const char x3_gXcNameJr02Anl[16] = "jr02_anl";
const char x3_gXcNameJin03Sal[16] = "jin03_sal";
const char x3_gXcNameKebin08Arl[16] = "kebin08_arl";
const char x3_gXcNameKebin08Thl[16] = "kebin08_thl";
const char x3_gXcNameKebin08Awl[16] = "kebin08_awl";
const char x3_gXcNameKebin08Sul[16] = "kebin08_sul";
const char x3_gXcNameKebin08Jol[16] = "kebin08_jol";
const char x3_gXcNameKebin08Sal[16] = "kebin08_sal";
const char x3_gXcNameKebin08Anl[16] = "kebin08_anl";
const char x3_gXcNameKebin08Nol[16] = "kebin08_nol";
const char x3_gXcNameGaignun02Jol[16] = "gaignun02_jol";
const char x3_gXcNameGaignun02Nol[16] = "gaignun02_nol";
const char x3_gXcNameMiyuki03Awl[16] = "miyuki03_awl";
const char x3_gXcNameMiyuki03Sul[16] = "miyuki03_sul";
const char x3_gXcNameMiyuki03Sal[16] = "miyuki03_sal";
const char x3_gXcNameMiyuki03Anl[16] = "miyuki03_anl";
const char x3_gXcNameMiyuki03Nol[16] = "miyuki03_nol";
const char x3_gXcNameYuriev03Arl[16] = "yuriev03_arl";
const char x3_gXcNameYuriev03Nol[16] = "yuriev03_nol";
const char x3_gXcNameChaos02Nol[16] = "chaos02_nol";
const char x3_gXcNameYuri02Nol[16] = "yuri02_nol";
const char x3_gXcNameKosmos04Nol[16] = "kosmos04_nol";
const char x3_gXcNameMiyuki01Arl[16] = "miyuki01_arl";
const char x3_gXcNameYuriev02Sal[16] = "yuriev02_sal";
const char x3_gXcNameMary01Apl[16] = "mary01_apl";
const char x3_gXcNameMary01Sal[16] = "mary01_sal";
const char x3_gXcNameUdo01Nol[16] = "udo01_nol";
const char x3_gXcNameHynlin01Nol[16] = "hynlin01_nol";
const char x3_gXcNameRichard01Nol[16] = "richard01_nol";
const char x3_gXcNameZoharf01Sul[16] = "zoharf01_sul";
const char x3_gXcNameVecf02Sul[16] = "vecf02_sul";
const char x3_gXcNameVecf01Nol[16] = "vecf01_nol";
const char x3_gXcNameVecm01Nol[16] = "vecm01_nol";
const char x3_gXcNameUticref01Nol[16] = "uticref01_nol";
const char x3_gXcNameYurim01Nol[16] = "yurim01_nol";
const char x3_gXcNameOrmm01Nol[16] = "ormm01_nol";
const char x3_gXcNameUticm01Nol[16] = "uticm01_nol";
const char x3_gXcNameAizen01Sul[16] = "aizen01_sul";
const char x3_gXcNameAizen01Sal[16] = "aizen01_sal";
const char x3_gXcNameAizen01Anl[16] = "aizen01_anl";
const char x3_gXcNameAizen01Nol[16] = "aizen01_nol";
const char x3_gXcNameHyaku01Nol[16] = "hyaku01_nol";
const char x3_gXcNameHelmer01Nol[16] = "helmer01_nol";
const char x3_gXcNameMiyuki02Arl[16] = "miyuki02_arl";
const char x3_gXcNameMiyuki01Awl[16] = "miyuki01_awl";
const char x3_gXcNameMiyuki01Sul[16] = "miyuki01_sul";
const char x3_gXcNameMiyuki02Jol[16] = "miyuki02_jol";
const char x3_gXcNameMiyuki01Jol[16] = "miyuki01_jol";
const char x3_gXcNameMiyuki02Sal[16] = "miyuki02_sal";
const char x3_gXcNameMiyuki01Sal[16] = "miyuki01_sal";
const char x3_gXcNameMiyuki01Anl[16] = "miyuki01_anl";
const char x3_gXcNameMiyuki02Nol[16] = "miyuki02_nol";
const char x3_gXcNameMiyuki01Nol[16] = "miyuki01_nol";
const char x3_gXcNameShidad01Arl[16] = "shidad01_arl";
const char x3_gXcNameShidad01Thl[16] = "shidad01_thl";
const char x3_gXcNameShidad01Awl[16] = "shidad01_awl";
const char x3_gXcNameShidad01Sul[16] = "shidad01_sul";
const char x3_gXcNameShidad01Sal[16] = "shidad01_sal";
const char x3_gXcNameShidad01Anl[16] = "shidad01_anl";
const char x3_gXcNameShidad01Nol[16] = "shidad01_nol";
const char x3_gXcNameScott01Arl[16] = "scott01_arl";
const char x3_gXcNameScott01Jol[16] = "scott01_jol";
const char x3_gXcNameScott01Sal[16] = "scott01_sal";
const char x3_gXcNameScott01Nol[16] = "scott01_nol";
const char x3_gXcNameHakase01Arl[16] = "hakase01_arl";
const char x3_gXcNameHakase01Jol[16] = "hakase01_jol";
const char x3_gXcNameHakase01Nol[16] = "hakase01_nol";
const char x3_gXcNameMai01Apl[16] = "mai01_apl";
const char x3_gXcNameMai01Thl[16] = "mai01_thl";
const char x3_gXcNameMai01Sul[16] = "mai01_sul";
const char x3_gXcNameMai01Anl[16] = "mai01_anl";
const char x3_gXcNameFebronia01Thl[16] = "febronia01_thl";
const char x3_gXcNameFebronia01Awl[16] = "febronia01_awl";
const char x3_gXcNameFebronia01Sul[16] = "febronia01_sul";
const char x3_gXcNameFebronia01Jol[16] = "febronia01_jol";
const char x3_gXcNameFebronia01Sal[16] = "febronia01_sal";
const char x3_gXcNameFebronia01Anl[16] = "febronia01_anl";
const char x3_gXcNameFebronia01Nol[16] = "febronia01_nol";
const char x3_gXcNameTeros01Nol[16] = "teros01_nol";
const char x3_gXcNameMathews01Awl[16] = "mathews01_awl";
const char x3_gXcNameMathews01Sul[16] = "mathews01_sul";
const char x3_gXcNameMathews02Jol[16] = "mathews02_jol";
const char x3_gXcNameMathews01Jol[16] = "mathews01_jol";
const char x3_gXcNameMathews01Sal[16] = "mathews01_sal";
const char x3_gXcNameMathews02Anl[16] = "mathews02_anl";
const char x3_gXcNameMathews01Anl[16] = "mathews01_anl";
const char x3_gXcNameMathews01Nol[16] = "mathews01_nol";
const char x3_gXcNameHammer01Sul[16] = "hammer01_sul";
const char x3_gXcNameHammer02Jol[16] = "hammer02_jol";
const char x3_gXcNameHammer01Nol[16] = "hammer01_nol";
const char x3_gXcNameTonny01Sul[16] = "tonny01_sul";
const char x3_gXcNameTonny02Jol[16] = "tonny02_jol";
const char x3_gXcNameTonny01Sal[16] = "tonny01_sal";
const char x3_gXcNameTonny01Nol[16] = "tonny01_nol";
const char x3_gXcNameCitren01Arl[16] = "citren01_arl";
const char x3_gXcNameCitren01Sal[16] = "citren01_sal";
const char x3_gXcNameCitren01Anl[16] = "citren01_anl";
const char x3_gXcNameCitren01Nol[16] = "citren01_nol";
const char x3_gXcNameShelley02Awl[16] = "shelley02_awl";
const char x3_gXcNameShelley02Sul[16] = "shelley02_sul";
const char x3_gXcNameShelley02Jol[16] = "shelley02_jol";
const char x3_gXcNameShelley02Sal[16] = "shelley02_sal";
const char x3_gXcNameShelley02Anl[16] = "shelley02_anl";
const char x3_gXcNameShelley02Nol[16] = "shelley02_nol";
const char x3_gXcNameMary01Awl[16] = "mary01_awl";
const char x3_gXcNameMary01Sul[16] = "mary01_sul";
const char x3_gXcNameMary01Jol[16] = "mary01_jol";
const char x3_gXcNameMary01Anl[16] = "mary01_anl";
const char x3_gXcNameMary01Nol[16] = "mary01_nol";
const char x3_gXcNameYuriev01Arl[16] = "yuriev01_arl";
const char x3_gXcNameYuriev02Awl[16] = "yuriev02_awl";
const char x3_gXcNameYuriev01Awl[16] = "yuriev01_awl";
const char x3_gXcNameYuriev01Sal[16] = "yuriev01_sal";
const char x3_gXcNameYuriev01Nol[16] = "yuriev01_nol";
const char x3_gXcNameGaignun01Arl[16] = "gaignun01_arl";
const char x3_gXcNameGaignun01Sul[16] = "gaignun01_sul";
const char x3_gXcNameGaignun01Jol[16] = "gaignun01_jol";
const char x3_gXcNameGaignun01Sal[16] = "gaignun01_sal";
const char x3_gXcNameGaignun01Nol[16] = "gaignun01_nol";
const char x3_gXcNameJoachim01Thl[16] = "joachim01_thl";
const char x3_gXcNameJoachim01Jol[16] = "joachim01_jol";
const char x3_gXcNameJoachim01Sal[16] = "joachim01_sal";
const char x3_gXcNameJoachim01Nol[16] = "joachim01_nol";
const char x3_gXcNameYuri01Arl[16] = "yuri01_arl";
const char x3_gXcNameYuri01Thl[16] = "yuri01_thl";
const char x3_gXcNameYuri01Awl[16] = "yuri01_awl";
const char x3_gXcNameYuri01Sul[16] = "yuri01_sul";
const char x3_gXcNameYuri01Jol[16] = "yuri01_jol";
const char x3_gXcNameYuri01Sal[16] = "yuri01_sal";
const char x3_gXcNameYuri01Nol[16] = "yuri01_nol";
const char x3_gXcNameTogash02Arl[16] = "togash02_arl";
const char x3_gXcNameTogash01Arl[16] = "togash01_arl";
const char x3_gXcNameTogash02Awl[16] = "togash02_awl";
const char x3_gXcNameTogash01Jol[16] = "togash01_jol";
const char x3_gXcNameTogash01Sal[16] = "togash01_sal";
const char x3_gXcNameTogash01Anl[16] = "togash01_anl";
const char x3_gXcNameTogash02Nol[16] = "togash02_nol";
const char x3_gXcNameTogash01Nol[16] = "togash01_nol";
const char x3_gXcNameAllen01Apl[16] = "allen01_apl";
const char x3_gXcNameAllen01Arl[16] = "allen01_arl";
const char x3_gXcNameAllen01Thl[16] = "allen01_thl";
const char x3_gXcNameAllen03Awl[16] = "allen03_awl";
const char x3_gXcNameAllen02Awl[16] = "allen02_awl";
const char x3_gXcNameAllen01Awl[16] = "allen01_awl";
const char x3_gXcNameAllen03Sul[16] = "allen03_sul";
const char x3_gXcNameAllen02Sul[16] = "allen02_sul";
const char x3_gXcNameAllen01Sul[16] = "allen01_sul";
const char x3_gXcNameAllen01Jol[16] = "allen01_jol";
const char x3_gXcNameAllen03Sal[16] = "allen03_sal";
const char x3_gXcNameAllen02Sal[16] = "allen02_sal";
const char x3_gXcNameAllen01Sal[16] = "allen01_sal";
const char x3_gXcNameAllen03Anl[16] = "allen03_anl";
const char x3_gXcNameAllen01Anl[16] = "allen01_anl";
const char x3_gXcNameAllen03Nol[16] = "allen03_nol";
const char x3_gXcNameAllen02Nol[16] = "allen02_nol";
const char x3_gXcNameAllen01Nol[16] = "allen01_nol";
const char x3_gXcNameCanan01Apl[16] = "canan01_apl";
const char x3_gXcNameCanan01Arl[16] = "canan01_arl";
const char x3_gXcNameCanan01Awl[16] = "canan01_awl";
const char x3_gXcNameCanan01Sal[16] = "canan01_sal";
const char x3_gXcNameCanan02Nol[16] = "canan02_nol";
const char x3_gXcNameCanan01Nol[16] = "canan01_nol";
const char x3_gXcNameSellers01Arl[16] = "sellers01_arl";
const char x3_gXcNameSellers01Sal[16] = "sellers01_sal";
const char x3_gXcNameSellers01Anl[16] = "sellers01_anl";
const char x3_gXcNameSellers01Nol[16] = "sellers01_nol";
const char x3_gXcNamePelegri02Arl[16] = "pelegri02_arl";
const char x3_gXcNamePelegri01Arl[16] = "pelegri01_arl";
const char x3_gXcNamePelegri01Thl[16] = "pelegri01_thl";
const char x3_gXcNamePelegri02Sul[16] = "pelegri02_sul";
const char x3_gXcNamePelegri01Sul[16] = "pelegri01_sul";
const char x3_gXcNamePelegri01Jol[16] = "pelegri01_jol";
const char x3_gXcNamePelegri01Sal[16] = "pelegri01_sal";
const char x3_gXcNamePelegri02Anl[16] = "pelegri02_anl";
const char x3_gXcNamePelegri01Anl[16] = "pelegri01_anl";
const char x3_gXcNamePelegri02Nol[16] = "pelegri02_nol";
const char x3_gXcNamePelegri01Nol[16] = "pelegri01_nol";
const char x3_gXcNameMarglis02Arl[16] = "marglis02_arl";
const char x3_gXcNameMarglis01Arl[16] = "marglis01_arl";
const char x3_gXcNameMarglis02Thl[16] = "marglis02_thl";
const char x3_gXcNameMarglis01Thl[16] = "marglis01_thl";
const char x3_gXcNameMarglis01Awl[16] = "marglis01_awl";
const char x3_gXcNameMarglis01Sul[16] = "marglis01_sul";
const char x3_gXcNameMarglis01Sal[16] = "marglis01_sal";
const char x3_gXcNameMarglis02Anl[16] = "marglis02_anl";
const char x3_gXcNameMarglis01Anl[16] = "marglis01_anl";
const char x3_gXcNameMarglis02Nol[16] = "marglis02_nol";
const char x3_gXcNameMarglis01Nol[16] = "marglis01_nol";
const char x3_gXcNameAbel01Nol[16] = "abel01_nol";
const char x3_gXcNameNephilim01Thl[16] = "nephilim01_thl";
const char x3_gXcNameNephilim01Jol[16] = "nephilim01_jol";
const char x3_gXcNameNephilim01Sal[16] = "nephilim01_sal";
const char x3_gXcNameNephilim01Nol[16] = "nephilim01_nol";
const char x3_gXcNameDoctus01Arl[16] = "doctus01_arl";
const char x3_gXcNameDoctus01Awl[16] = "doctus01_awl";
const char x3_gXcNameDoctus02Jol[16] = "doctus02_jol";
const char x3_gXcNameDoctus02Nol[16] = "doctus02_nol";
const char x3_gXcNameDoctus01Nol[16] = "doctus01_nol";
const char x3_gXcNameVoyger01Arl[16] = "voyger01_arl";
const char x3_gXcNameVoyger01Anl[16] = "voyger01_anl";
const char x3_gXcNameVirhelm01Arl[16] = "virhelm01_arl";
const char x3_gXcNameVirhelm01Awl[16] = "virhelm01_awl";
const char x3_gXcNameVirhelm01Nol[16] = "virhelm01_nol";
const char x3_gXcNameVirgil04Arl[16] = "virgil04_arl";
const char x3_gXcNameVirgil02Thl[16] = "virgil02_thl";
const char x3_gXcNameVirgil02Sul[16] = "virgil02_sul";
const char x3_gXcNameVirgil02Jol[16] = "virgil02_jol";
const char x3_gXcNameVirgil03Sal[16] = "virgil03_sal";
const char x3_gXcNameVirgil02Sal[16] = "virgil02_sal";
const char x3_gXcNameVirgil02Anl[16] = "virgil02_anl";
const char x3_gXcNameVirgil04Nol[16] = "virgil04_nol";
const char x3_gXcNameVirgil02Nol[16] = "virgil02_nol";
const char x3_gXcNameVirgil01Nol[16] = "virgil01_nol";
const char x3_gXcNameAlbelt01Arl[16] = "albelt01_arl";
const char x3_gXcNameAlbelt01Jol[16] = "albelt01_jol";
const char x3_gXcNameAlbelt01Anl[16] = "albelt01_anl";
const char x3_gXcNameAlbelt01Nol[16] = "albelt01_nol";
const char x3_gXcNameKebin07Arl[16] = "kebin07_arl";
const char x3_gXcNameKebin04Arl[16] = "kebin04_arl";
const char x3_gXcNameKebin03Arl[16] = "kebin03_arl";
const char x3_gXcNameKebin07Thl[16] = "kebin07_thl";
const char x3_gXcNameKebin06Thl[16] = "kebin06_thl";
const char x3_gXcNameKebin02Thl[16] = "kebin02_thl";
const char x3_gXcNameKebin05Awl[16] = "kebin05_awl";
const char x3_gXcNameKebin03Awl[16] = "kebin03_awl";
const char x3_gXcNameKebin07Sul[16] = "kebin07_sul";
const char x3_gXcNameKebin02Sul[16] = "kebin02_sul";
const char x3_gXcNameKebin07Jol[16] = "kebin07_jol";
const char x3_gXcNameKebin06Jol[16] = "kebin06_jol";
const char x3_gXcNameKebin04Jol[16] = "kebin04_jol";
const char x3_gXcNameKebin02Jol[16] = "kebin02_jol";
const char x3_gXcNameKebin07Sal[16] = "kebin07_sal";
const char x3_gXcNameKebin04Sal[16] = "kebin04_sal";
const char x3_gXcNameKebin02Sal[16] = "kebin02_sal";
const char x3_gXcNameKebin07Anl[16] = "kebin07_anl";
const char x3_gXcNameKebin05Anl[16] = "kebin05_anl";
const char x3_gXcNameKebin03Anl[16] = "kebin03_anl";
const char x3_gXcNameKebin07Nol[16] = "kebin07_nol";
const char x3_gXcNameKebin06Nol[16] = "kebin06_nol";
const char x3_gXcNameKebin04Nol[16] = "kebin04_nol";
const char x3_gXcNameKebin03Nol[16] = "kebin03_nol";
const char x3_gXcNameKebin02Nol[16] = "kebin02_nol";
const char x3_gXcNameKebin01Nol[16] = "kebin01_nol";
const char x3_gXcNameZiggy01Thl[16] = "ziggy01_thl";
const char x3_gXcNameZiggy01Awl[16] = "ziggy01_awl";
const char x3_gXcNameZiggy01Sul[16] = "ziggy01_sul";
const char x3_gXcNameZiggy01Sal[16] = "ziggy01_sal";
const char x3_gXcNameZiggy01Anl[16] = "ziggy01_anl";
const char x3_gXcNameZiggy01Nol[16] = "ziggy01_nol";
const char x3_gXcNameChaos01Thl[16] = "chaos01_thl";
const char x3_gXcNameChaos01Awl[16] = "chaos01_awl";
const char x3_gXcNameChaos01Sul[16] = "chaos01_sul";
const char x3_gXcNameChaos01Jol[16] = "chaos01_jol";
const char x3_gXcNameChaos01Sal[16] = "chaos01_sal";
const char x3_gXcNameChaos01Nol[16] = "chaos01_nol";
const char x3_gXcNameJin01Arl[16] = "jin01_arl";
const char x3_gXcNameJin01Thl[16] = "jin01_thl";
const char x3_gXcNameJin01Awl[16] = "jin01_awl";
const char x3_gXcNameJin01Sul[16] = "jin01_sul";
const char x3_gXcNameJin01Sal[16] = "jin01_sal";
const char x3_gXcNameJin01Anl[16] = "jin01_anl";
const char x3_gXcNameJin03Nol[16] = "jin03_nol";
const char x3_gXcNameJin02Nol[16] = "jin02_nol";
const char x3_gXcNameJin01Nol[16] = "jin01_nol";
const char x3_gXcNameJr01Apl[16] = "jr01_apl";
const char x3_gXcNameJr01Arl[16] = "jr01_arl";
const char x3_gXcNameJr01Awl[16] = "jr01_awl";
const char x3_gXcNameJr01Sul[16] = "jr01_sul";
const char x3_gXcNameJr01Jol[16] = "jr01_jol";
const char x3_gXcNameJr01Sal[16] = "jr01_sal";
const char x3_gXcNameJr01Anl[16] = "jr01_anl";
const char x3_gXcNameJr02Nol[16] = "jr02_nol";
const char x3_gXcNameJr01Nol[16] = "jr01_nol";
const char x3_gXcNameMomo01Thl[16] = "momo01_thl";
const char x3_gXcNameMomo01Awl[16] = "momo01_awl";
const char x3_gXcNameMomo01Sul[16] = "momo01_sul";
const char x3_gXcNameMomo01Jol[16] = "momo01_jol";
const char x3_gXcNameMomo01Sal[16] = "momo01_sal";
const char x3_gXcNameMomo01Anl[16] = "momo01_anl";
const char x3_gXcNameMomo01Nol[16] = "momo01_nol";
const char x3_gXcNameKosmos03Awl[16] = "kosmos03_awl";
const char x3_gXcNameKosmos03Sul[16] = "kosmos03_sul";
const char x3_gXcNameKosmos03Sal[16] = "kosmos03_sal";
const char x3_gXcNameKosmos03Nol[16] = "kosmos03_nol";
const char x3_gXcNameKosmos02Nol[16] = "kosmos02_nol";
const char x3_gXcNameKosmos01Nol[16] = "kosmos01_nol";
const char x3_gXcNameShion08Fal[16] = "shion08_fal";
const char x3_gXcNameShion08Apl[16] = "shion08_apl";
const char x3_gXcNameShion05Apl[16] = "shion05_apl";
const char x3_gXcNameShion08Arl[16] = "shion08_arl";
const char x3_gXcNameShion02Arl[16] = "shion02_arl";
const char x3_gXcNameShion08Thl[16] = "shion08_thl";
const char x3_gXcNameShion07Thl[16] = "shion07_thl";
const char x3_gXcNameShion04Thl[16] = "shion04_thl";
const char x3_gXcNameShion03Thl[16] = "shion03_thl";
const char x3_gXcNameShion02Thl[16] = "shion02_thl";
const char x3_gXcNameShion08Awl[16] = "shion08_awl";
const char x3_gXcNameShion07Awl[16] = "shion07_awl";
const char x3_gXcNameShion06Awl[16] = "shion06_awl";
const char x3_gXcNameShion05Awl[16] = "shion05_awl";
const char x3_gXcNameShion08Sul[16] = "shion08_sul";
const char x3_gXcNameShion06Sul[16] = "shion06_sul";
const char x3_gXcNameShion05Sul[16] = "shion05_sul";
const char x3_gXcNameShion04Sul[16] = "shion04_sul";
const char x3_gXcNameShion01Sul[16] = "shion01_sul";
const char x3_gXcNameShion08Jol[16] = "shion08_jol";
const char x3_gXcNameShion07Jol[16] = "shion07_jol";
const char x3_gXcNameShion06Jol[16] = "shion06_jol";
const char x3_gXcNameShion05Jol[16] = "shion05_jol";
const char x3_gXcNameShion04Jol[16] = "shion04_jol";
const char x3_gXcNameShion02Jol[16] = "shion02_jol";
const char x3_gXcNameShion08Sal[16] = "shion08_sal";
const char x3_gXcNameShion06Sal[16] = "shion06_sal";
const char x3_gXcNameShion05Sal[16] = "shion05_sal";
const char x3_gXcNameShion03Sal[16] = "shion03_sal";
const char x3_gXcNameShion02Sal[16] = "shion02_sal";
const char x3_gXcNameShion08Anl[16] = "shion08_anl";
const char x3_gXcNameShion06Anl[16] = "shion06_anl";
const char x3_gXcNameShion05Anl[16] = "shion05_anl";
const char x3_gXcNameShion08Nol[16] = "shion08_nol";
const char x3_gXcNameShion06Nol[16] = "shion06_nol";
const char x3_gXcNameShion05Nol[16] = "shion05_nol";
const char x3_gXcNameShion03Nol[16] = "shion03_nol";
const char x3_gXcNameShion02Nol[16] = "shion02_nol";
const char x3_gXcNameShion01Nol[16] = "shion01_nol";
const char x3_gXcNameKao[8] = "kao\\";
const char x3_gXcNameMe100110[16] = "me_100110";
const char x3_gXcNameMe094910[16] = "me_094910";
const char x3_gXcNameMe094810[16] = "me_094810";
const char x3_gXcNameMe094300[16] = "me_094300";
const char x3_gXcNameMe094200[16] = "me_094200";
const char x3_gXcNameMe094100[16] = "me_094100";
const char x3_gXcNameMe094000[16] = "me_094000";
const char x3_gXcNameMe093900[16] = "me_093900";
const char x3_gXcNameMe093860[16] = "me_093860";
const char x3_gXcNameMe093850[16] = "me_093850";
const char x3_gXcNameMe093840[16] = "me_093840";
const char x3_gXcNameMe093820[16] = "me_093820";
const char x3_gXcNameMe093810[16] = "me_093810";
const char x3_gXcNameMe093700[16] = "me_093700";
const char x3_gXcNameMe093200[16] = "me_093200";
const char x3_gXcNameMe092800[16] = "me_092800";
const char x3_gXcNameMe092700[16] = "me_092700";
const char x3_gXcNameMe092610[16] = "me_092610";
const char x3_gXcNameMe092500[16] = "me_092500";
const char x3_gXcNameMe092400[16] = "me_092400";
const char x3_gXcNameMe092000[16] = "me_092000";
const char x3_gXcNameMe091900[16] = "me_091900";
const char x3_gXcNameMe091700[16] = "me_091700";
const char x3_gXcNameMe091400[16] = "me_091400";
const char x3_gXcNameMe091300[16] = "me_091300";
const char x3_gXcNameMe091200[16] = "me_091200";
const char x3_gXcNameMe090800[16] = "me_090800";
const char x3_gXcNameMe090610[16] = "me_090610";
const char x3_gXcNameMe090600[16] = "me_090600";
const char x3_gXcNameMe090500[16] = "me_090500";
const char x3_gXcNameMe090420[16] = "me_090420";
const char x3_gXcNameMe090410[16] = "me_090410";
const char x3_gXcNameMe090400[16] = "me_090400";
const char x3_gXcNameMe090300[16] = "me_090300";
const char x3_gXcNameMe090250[16] = "me_090250";
const char x3_gXcNameMe090150[16] = "me_090150";
const char x3_gXcNameMe083700[16] = "me_083700";
const char x3_gXcNameMe083500[16] = "me_083500";
const char x3_gXcNameMe083400[16] = "me_083400";
const char x3_gXcNameMe083310[16] = "me_083310";
const char x3_gXcNameMe083100[16] = "me_083100";
const char x3_gXcNameMe082900[16] = "me_082900";
const char x3_gXcNameMe082700[16] = "me_082700";
const char x3_gXcNameMe082600[16] = "me_082600";
const char x3_gXcNameMe082500[16] = "me_082500";
const char x3_gXcNameMe082400[16] = "me_082400";
const char x3_gXcNameMe082300[16] = "me_082300";
const char x3_gXcNameMe082200[16] = "me_082200";
const char x3_gXcNameMe082100[16] = "me_082100";
const char x3_gXcNameMe082000[16] = "me_082000";
const char x3_gXcNameMe081900[16] = "me_081900";
const char x3_gXcNameMe081760[16] = "me_081760";
const char x3_gXcNameMe081750[16] = "me_081750";
const char x3_gXcNameMe081720[16] = "me_081720";
const char x3_gXcNameMe081710[16] = "me_081710";
const char x3_gXcNameMe081700[16] = "me_081700";
const char x3_gXcNameMe081530[16] = "me_081530";
const char x3_gXcNameMe081510[16] = "me_081510";
const char x3_gXcNameMe081410[16] = "me_081410";
const char x3_gXcNameMe081400[16] = "me_081400";
const char x3_gXcNameMe081350[16] = "me_081350";
const char x3_gXcNameMe081300[16] = "me_081300";
const char x3_gXcNameMe081250[16] = "me_081250";
const char x3_gXcNameMe081200[16] = "me_081200";
const char x3_gXcNameMe081150[16] = "me_081150";
const char x3_gXcNameMe081000[16] = "me_081000";
const char x3_gXcNameMe080810[16] = "me_080810";
const char x3_gXcNameMe080500[16] = "me_080500";
const char x3_gXcNameMe080310[16] = "me_080310";
const char x3_gXcNameMe080300[16] = "me_080300";
const char x3_gXcNameMe080200[16] = "me_080200";
const char x3_gXcNameMe080150[16] = "me_080150";
const char x3_gXcNameMe080100[16] = "me_080100";
const char x3_gXcNameMe080080[16] = "me_080080";
const char x3_gXcNameMe080070[16] = "me_080070";
const char x3_gXcNameMe080060[16] = "me_080060";
const char x3_gXcNameMe080050[16] = "me_080050";
const char x3_gXcNameMe080040[16] = "me_080040";
const char x3_gXcNameMe080020[16] = "me_080020";
const char x3_gXcNameMe073700[16] = "me_073700";
const char x3_gXcNameMe073400[16] = "me_073400";
const char x3_gXcNameMe073110[16] = "me_073110";
const char x3_gXcNameMe073010[16] = "me_073010";
const char x3_gXcNameMe072710[16] = "me_072710";
const char x3_gXcNameMe072500[16] = "me_072500";
const char x3_gXcNameMe072300[16] = "me_072300";
const char x3_gXcNameMe072210[16] = "me_072210";
const char x3_gXcNameMe072200[16] = "me_072200";
const char x3_gXcNameMe072130[16] = "me_072130";
const char x3_gXcNameMe072110[16] = "me_072110";
const char x3_gXcNameMe071900[16] = "me_071900";
const char x3_gXcNameMe071700[16] = "me_071700";
const char x3_gXcNameMe071600[16] = "me_071600";
const char x3_gXcNameMe071300[16] = "me_071300";
const char x3_gXcNameMe071200[16] = "me_071200";
const char x3_gXcNameMe071150[16] = "me_071150";
const char x3_gXcNameMe071100[16] = "me_071100";
const char x3_gXcNameMe070900[16] = "me_070900";
const char x3_gXcNameMe070800[16] = "me_070800";
const char x3_gXcNameMe070700[16] = "me_070700";
const char x3_gXcNameMe070600[16] = "me_070600";
const char x3_gXcNameMe070300[16] = "me_070300";
const char x3_gXcNameMe070210[16] = "me_070210";
const char x3_gXcNameMe070200[16] = "me_070200";
const char x3_gXcNameMe070120[16] = "me_070120";
const char x3_gXcNameMe070115[16] = "me_070115";
const char x3_gXcNameMe070110[16] = "me_070110";
const char x3_gXcNameMe061800[16] = "me_061800";
const char x3_gXcNameMe061500[16] = "me_061500";
const char x3_gXcNameMe061410[16] = "me_061410";
const char x3_gXcNameMe061300[16] = "me_061300";
const char x3_gXcNameMe061250[16] = "me_061250";
const char x3_gXcNameMe061200[16] = "me_061200";
const char x3_gXcNameMe061150[16] = "me_061150";
const char x3_gXcNameMe061100[16] = "me_061100";
const char x3_gXcNameMe061000[16] = "me_061000";
const char x3_gXcNameMe060950[16] = "me_060950";
const char x3_gXcNameMe060900[16] = "me_060900";
const char x3_gXcNameMe060800[16] = "me_060800";
const char x3_gXcNameMe060710[16] = "me_060710";
const char x3_gXcNameMe060310[16] = "me_060310";
const char x3_gXcNameMe060200[16] = "me_060200";
const char x3_gXcNameMe060100[16] = "me_060100";
const char x3_gXcNameMe060010[16] = "me_060010";
const char x3_gXcNameMe051350[16] = "me_051350";
const char x3_gXcNameMe051320[16] = "me_051320";
const char x3_gXcNameMe051300[16] = "me_051300";
const char x3_gXcNameMe051230[16] = "me_051230";
const char x3_gXcNameMe051220[16] = "me_051220";
const char x3_gXcNameMe051210[16] = "me_051210";
const char x3_gXcNameMe051205[16] = "me_051205";
const char x3_gXcNameMe051200[16] = "me_051200";
const char x3_gXcNameMe051100[16] = "me_051100";
const char x3_gXcNameMe051000[16] = "me_051000";
const char x3_gXcNameMe050900[16] = "me_050900";
const char x3_gXcNameMe050810[16] = "me_050810";
const char x3_gXcNameMe050800[16] = "me_050800";
const char x3_gXcNameMe050700[16] = "me_050700";
const char x3_gXcNameMe050600[16] = "me_050600";
const char x3_gXcNameMe050500[16] = "me_050500";
const char x3_gXcNameMe050400[16] = "me_050400";
const char x3_gXcNameMe050300[16] = "me_050300";
const char x3_gXcNameMe050250[16] = "me_050250";
const char x3_gXcNameMe050100[16] = "me_050100";
const char x3_gXcNameMe050010[16] = "me_050010";
const char x3_gXcNameMe041910[16] = "me_041910";
const char x3_gXcNameMe041900[16] = "me_041900";
const char x3_gXcNameMe041800[16] = "me_041800";
const char x3_gXcNameMe041700[16] = "me_041700";
const char x3_gXcNameMe041600[16] = "me_041600";
const char x3_gXcNameMe041500[16] = "me_041500";
const char x3_gXcNameMe041300[16] = "me_041300";
const char x3_gXcNameMe041100[16] = "me_041100";
const char x3_gXcNameMe041000[16] = "me_041000";
const char x3_gXcNameMe040920[16] = "me_040920";
const char x3_gXcNameMe040910[16] = "me_040910";
const char x3_gXcNameMe040900[16] = "me_040900";
const char x3_gXcNameMe040800[16] = "me_040800";
const char x3_gXcNameMe040500[16] = "me_040500";
const char x3_gXcNameMe040410[16] = "me_040410";
const char x3_gXcNameMe040400[16] = "me_040400";
const char x3_gXcNameMe040300[16] = "me_040300";
const char x3_gXcNameMe040200[16] = "me_040200";
const char x3_gXcNameMe040100[16] = "me_040100";
const char x3_gXcNameMe031100[16] = "me_031100";
const char x3_gXcNameMe031000[16] = "me_031000";
const char x3_gXcNameMe030800[16] = "me_030800";
const char x3_gXcNameMe030710[16] = "me_030710";
const char x3_gXcNameMe030500[16] = "me_030500";
const char x3_gXcNameMe030400[16] = "me_030400";
const char x3_gXcNameMe030300[16] = "me_030300";
const char x3_gXcNameMe030200[16] = "me_030200";
const char x3_gXcNameMe025920[16] = "me_025920";
const char x3_gXcNameMe025900[16] = "me_025900";
const char x3_gXcNameMe025500[16] = "me_025500";
const char x3_gXcNameMe025400[16] = "me_025400";
const char x3_gXcNameMe025200[16] = "me_025200";
const char x3_gXcNameMe025050[16] = "me_025050";
const char x3_gXcNameMe025000[16] = "me_025000";
const char x3_gXcNameMe024900[16] = "me_024900";
const char x3_gXcNameMe024800[16] = "me_024800";
const char x3_gXcNameMe024700[16] = "me_024700";
const char x3_gXcNameMe024500[16] = "me_024500";
const char x3_gXcNameMe024400[16] = "me_024400";
const char x3_gXcNameMe024300[16] = "me_024300";
const char x3_gXcNameMe024200[16] = "me_024200";
const char x3_gXcNameMe024100[16] = "me_024100";
const char x3_gXcNameMe024000[16] = "me_024000";
const char x3_gXcNameMe023800[16] = "me_023800";
const char x3_gXcNameMe023400[16] = "me_023400";
const char x3_gXcNameMe023300[16] = "me_023300";
const char x3_gXcNameMe023200[16] = "me_023200";
const char x3_gXcNameMe023100[16] = "me_023100";
const char x3_gXcNameMe023000[16] = "me_023000";
const char x3_gXcNameMe022900[16] = "me_022900";
const char x3_gXcNameMe022700[16] = "me_022700";
const char x3_gXcNameMe022500[16] = "me_022500";
const char x3_gXcNameMe022450[16] = "me_022450";
const char x3_gXcNameMe022400[16] = "me_022400";
const char x3_gXcNameMe022200[16] = "me_022200";
const char x3_gXcNameMe022100[16] = "me_022100";
const char x3_gXcNameMe022000[16] = "me_022000";
const char x3_gXcNameMe021910[16] = "me_021910";
const char x3_gXcNameMe021810[16] = "me_021810";
const char x3_gXcNameMe021700[16] = "me_021700";
const char x3_gXcNameMe021600[16] = "me_021600";
const char x3_gXcNameMe021410[16] = "me_021410";
const char x3_gXcNameMe021400[16] = "me_021400";
const char x3_gXcNameMe021100[16] = "me_021100";
const char x3_gXcNameMe021000[16] = "me_021000";
const char x3_gXcNameMe020900[16] = "me_020900";
const char x3_gXcNameMe020800[16] = "me_020800";
const char x3_gXcNameMe020700[16] = "me_020700";
const char x3_gXcNameMe020600[16] = "me_020600";
const char x3_gXcNameMe020500[16] = "me_020500";
const char x3_gXcNameMe020400[16] = "me_020400";
const char x3_gXcNameMe020300[16] = "me_020300";
const char x3_gXcNameMe020200[16] = "me_020200";
const char x3_gXcNameMe020150[16] = "me_020150";
const char x3_gXcNameMe020100[16] = "me_020100";
const char x3_gXcNameMe020050[16] = "me_020050";
const char x3_gXcNameMe010500[16] = "me_010500";
const char x3_gXcNameMe010400[16] = "me_010400";
const char x3_gXcNameMe010060[16] = "me_010060";
const char x3_gXcNameMe010050[16] = "me_010050";
const char x3_gXcNameMe010010[16] = "me_010010";
const char x3_gXcNameMe001300[16] = "me_001300";
const char x3_gXcNameMe001200[16] = "me_001200";
const char x3_gXcNameMe001100[16] = "me_001100";
const char x3_gXcNameMe001000[16] = "me_001000";
const char x3_gXcNameMe000900[16] = "me_000900";
const char x3_gXcNameMe000800[16] = "me_000800";
const char x3_gXcNameMe000400[16] = "me_000400";
const char x3_gXcNameMe000310[16] = "me_000310";
const char x3_gXcNameMe000200[16] = "me_000200";
const char x3_gXcNameEx100[8] = "ex_100";
const char x3_gXcNameEx099[8] = "ex_099";
const char x3_gXcNameEx098[8] = "ex_098";
const char x3_gXcNameEx097[8] = "ex_097";
const char x3_gXcNameEx096[8] = "ex_096";
const char x3_gXcNameEx095[8] = "ex_095";
const char x3_gXcNameEx094[8] = "ex_094";
const char x3_gXcNameEx093[8] = "ex_093";
const char x3_gXcNameEx092[8] = "ex_092";
const char x3_gXcNameEx091[8] = "ex_091";
const char x3_gXcNameEx090[8] = "ex_090";
const char x3_gXcNameEx089[8] = "ex_089";
const char x3_gXcNameEx088[8] = "ex_088";
const char x3_gXcNameEx087[8] = "ex_087";
const char x3_gXcNameEx086[8] = "ex_086";
const char x3_gXcNameEx085[8] = "ex_085";
const char x3_gXcNameEx084[8] = "ex_084";
const char x3_gXcNameEx083[8] = "ex_083";
const char x3_gXcNameEx082[8] = "ex_082";
const char x3_gXcNameEx081[8] = "ex_081";
const char x3_gXcNameEx080[8] = "ex_080";
const char x3_gXcNameEx079[8] = "ex_079";
const char x3_gXcNameEx078[8] = "ex_078";
const char x3_gXcNameEx077[8] = "ex_077";
const char x3_gXcNameEx076[8] = "ex_076";
const char x3_gXcNameEx075[8] = "ex_075";
const char x3_gXcNameEx074[8] = "ex_074";
const char x3_gXcNameEx073[8] = "ex_073";
const char x3_gXcNameEx072[8] = "ex_072";
const char x3_gXcNameEx071[8] = "ex_071";
const char x3_gXcNameEx070[8] = "ex_070";
const char x3_gXcNameEx069[8] = "ex_069";
const char x3_gXcNameEx068[8] = "ex_068";
const char x3_gXcNameEx067[8] = "ex_067";
const char x3_gXcNameEx066[8] = "ex_066";
const char x3_gXcNameEx065[8] = "ex_065";
const char x3_gXcNameEx064[8] = "ex_064";
const char x3_gXcNameEx063[8] = "ex_063";
const char x3_gXcNameEx062[8] = "ex_062";
const char x3_gXcNameEx061[8] = "ex_061";
const char x3_gXcNameEx060[8] = "ex_060";
const char x3_gXcNameEx059[8] = "ex_059";
const char x3_gXcNameEx058[8] = "ex_058";
const char x3_gXcNameEx057[8] = "ex_057";
const char x3_gXcNameEx056[8] = "ex_056";
const char x3_gXcNameEx055[8] = "ex_055";
const char x3_gXcNameEx054[8] = "ex_054";
const char x3_gXcNameEx053[8] = "ex_053";
const char x3_gXcNameEx052[8] = "ex_052";
const char x3_gXcNameEx051[8] = "ex_051";
const char x3_gXcNameEx050[8] = "ex_050";
const char x3_gXcNameEx049[8] = "ex_049";
const char x3_gXcNameEx048[8] = "ex_048";
const char x3_gXcNameEx047[8] = "ex_047";
const char x3_gXcNameEx046[8] = "ex_046";
const char x3_gXcNameEx045[8] = "ex_045";
const char x3_gXcNameEx044[8] = "ex_044";
const char x3_gXcNameEx043[8] = "ex_043";
const char x3_gXcNameEx042[8] = "ex_042";
const char x3_gXcNameEx041[8] = "ex_041";
const char x3_gXcNameEx040[8] = "ex_040";
const char x3_gXcNameEx039[8] = "ex_039";
const char x3_gXcNameEx038[8] = "ex_038";
const char x3_gXcNameEx037[8] = "ex_037";
const char x3_gXcNameEx036[8] = "ex_036";
const char x3_gXcNameEx035[8] = "ex_035";
const char x3_gXcNameEx034[8] = "ex_034";
const char x3_gXcNameEx033[8] = "ex_033";
const char x3_gXcNameEx032[8] = "ex_032";
const char x3_gXcNameEx031[8] = "ex_031";
const char x3_gXcNameEx030[8] = "ex_030";
const char x3_gXcNameEx029[8] = "ex_029";
const char x3_gXcNameEx028[8] = "ex_028";
const char x3_gXcNameEx027[8] = "ex_027";
const char x3_gXcNameEx026[8] = "ex_026";
const char x3_gXcNameEx025[8] = "ex_025";
const char x3_gXcNameEx024[8] = "ex_024";
const char x3_gXcNameEx023[8] = "ex_023";
const char x3_gXcNameEx022[8] = "ex_022";
const char x3_gXcNameEx021[8] = "ex_021";
const char x3_gXcNameEx020[8] = "ex_020";
const char x3_gXcNameEx019[8] = "ex_019";
const char x3_gXcNameEx018[8] = "ex_018";
const char x3_gXcNameEx017[8] = "ex_017";
const char x3_gXcNameEx016[8] = "ex_016";
const char x3_gXcNameEx015[8] = "ex_015";
const char x3_gXcNameEx014[8] = "ex_014";
const char x3_gXcNameEx013[8] = "ex_013";
const char x3_gXcNameEx012[8] = "ex_012";
const char x3_gXcNameEx011[8] = "ex_011";
const char x3_gXcNameEx010[8] = "ex_010";
const char x3_gXcNameEx009[8] = "ex_009";
const char x3_gXcNameEx008[8] = "ex_008";
const char x3_gXcNameEx007[8] = "ex_007";
const char x3_gXcNameEx006[8] = "ex_006";
const char x3_gXcNameEx005[8] = "ex_005";
const char x3_gXcNameEx004[8] = "ex_004";
const char x3_gXcNameEx003[8] = "ex_003";
const char x3_gXcNameEx002[8] = "ex_002";
const char x3_gXcNameEx001[8] = "ex_001";
const char x3_gXcNameC3Saru[8] = "C3_saru";
const char x3_gXcNameC3Abby[8] = "C3_abby";
const char x3_gXcNameC3Woo[8] = "C3_woo";
const char x3_gXcNameC3Woman[16] = "C3_woman";
const char x3_gXcNameC3Rat[8] = "C3_rat";
const char x3_gXcNameC3Oldm[8] = "C3_oldm";
const char x3_gXcNameC3Oldf[8] = "C3_oldf";
const char x3_gXcNameC3Kitten[16] = "C3_kitten";
const char x3_gXcNameC3Erobo[16] = "C3_erobo";
const char x3_gXcNameC3Dog[8] = "C3_dog";
const char x3_gXcNameC3Cat[8] = "C3_cat";
const char x3_gXcNameC3Soldm[16] = "C3_soldm";
const char x3_gXcNameC3Soldf[16] = "C3_soldf";
const char x3_gXcNameC3Kidm[8] = "C3_kidm";
const char x3_gXcNameC3Kidf[8] = "C3_kidf";
const char x3_gXcNameC3Boy[8] = "C3_boy";
const char x3_gXcNameC3Aizen[16] = "C3_aizen";
const char x3_gXcNameC3Mai[8] = "C3_mai";
const char x3_gXcNameC3Helmer[16] = "C3_helmer";
const char x3_gXcNameC3Yuriev[16] = "C3_yuriev";
const char x3_gXcNameC3Yuri[8] = "C3_yuri";
const char x3_gXcNameC3Virhelm[16] = "C3_virhelm";
const char x3_gXcNameC3Virgil[16] = "C3_virgil";
const char x3_gXcNameC3Tonny[16] = "C3_tonny";
const char x3_gXcNameC3Togashi[16] = "C3_togashi";
const char x3_gXcNameC3Teros[16] = "C3_teros";
const char x3_gXcNameC3Shimam[16] = "C3_shimam";
const char x3_gXcNameC3Shidad[16] = "C3_shidad";
const char x3_gXcNameC3Shelley[16] = "C3_shelley";
const char x3_gXcNameC3Sellers[16] = "C3_sellers";
const char x3_gXcNameC3Scott[16] = "C3_scott";
const char x3_gXcNameC3Sakura[16] = "C3_sakura";
const char x3_gXcNameC3Pelegri[16] = "C3_pelegri";
const char x3_gXcNameC3Nephilim[16] = "C3_nephilim";
const char x3_gXcNameC3Mathews[16] = "C3_mathews";
const char x3_gXcNameC3Mary[8] = "C3_mary";
const char x3_gXcNameC3Maria[16] = "C3_maria";
const char x3_gXcNameC3Marglis[16] = "C3_marglis";
const char x3_gXcNameC3Man[8] = "C3_man";
const char x3_gXcNameC3Voyager[16] = "C3_voyager";
const char x3_gXcNameC3Kebin[16] = "C3_kebin";
const char x3_gXcNameC3Joachim[16] = "C3_joachim";
const char x3_gXcNameC3Hynlin[16] = "C3_hynlin";
const char x3_gXcNameC3Hammer[16] = "C3_hammer";
const char x3_gXcNameC3Hakase[16] = "C3_hakase";
const char x3_gXcNameC3Girl[8] = "C3_girl";
const char x3_gXcNameC3Gaignun[16] = "C3_gaignun";
const char x3_gXcNameC3Febronia[16] = "C3_febronia";
const char x3_gXcNameC3Doctus[16] = "C3_doctus";
const char x3_gXcNameC3Citren[16] = "C3_citren";
const char x3_gXcNameC3Albelt[16] = "C3_albelt";
const char x3_gXcNameC3Abel[8] = "C3_abel";
const char x3_gXcNameM3reuben00[16] = "M3reuben00";
const char x3_gXcNameM3dinah00[16] = "M3dinah00";
const char x3_gXcNameM3zebulun00[16] = "M3zebulun00";
const char x3_gXcNameM3asher00[16] = "M3asher00";
const char x3_gXcNameC3Childshion[16] = "C3_childshion";
const char x3_gXcNamePacCf[8] = "pac\\cf\\";
const char x3_gXcNameItm044[8] = "itm044";
const char x3_gXcNameItm043[8] = "itm043";
const char x3_gXcNameItm042[8] = "itm042";
const char x3_gXcNameItm041[8] = "itm041";
const char x3_gXcNameItm040[8] = "itm040";
const char x3_gXcNameItm039[8] = "itm039";
const char x3_gXcNameItm038[8] = "itm038";
const char x3_gXcNameItm037[8] = "itm037";
const char x3_gXcNameItm036[8] = "itm036";
const char x3_gXcNameItm035[8] = "itm035";
const char x3_gXcNameItm034[8] = "itm034";
const char x3_gXcNameItm033[8] = "itm033";
const char x3_gXcNameItm032[8] = "itm032";
const char x3_gXcNameItm031[8] = "itm031";
const char x3_gXcNameItm030[8] = "itm030";
const char x3_gXcNameItm029[8] = "itm029";
const char x3_gXcNameItm028[8] = "itm028";
const char x3_gXcNameItm027[8] = "itm027";
const char x3_gXcNameItm026[8] = "itm026";
const char x3_gXcNameItm025[8] = "itm025";
const char x3_gXcNameItm024[8] = "itm024";
const char x3_gXcNameItm023[8] = "itm023";
const char x3_gXcNameItm022[8] = "itm022";
const char x3_gXcNameItm021[8] = "itm021";
const char x3_gXcNameItm020[8] = "itm020";
const char x3_gXcNameItm019[8] = "itm019";
const char x3_gXcNameItm018[8] = "itm018";
const char x3_gXcNameItm017[8] = "itm017";
const char x3_gXcNameItm016[8] = "itm016";
const char x3_gXcNameItm015[8] = "itm015";
const char x3_gXcNameItm014[8] = "itm014";
const char x3_gXcNameItm013[8] = "itm013";
const char x3_gXcNameItm012[8] = "itm012";
const char x3_gXcNameItm011[8] = "itm011";
const char x3_gXcNameItm010[8] = "itm010";
const char x3_gXcNameItm009[8] = "itm009";
const char x3_gXcNameItm008[8] = "itm008";
const char x3_gXcNameItm007[8] = "itm007";
const char x3_gXcNameItm006[8] = "itm006";
const char x3_gXcNameItm005[8] = "itm005";
const char x3_gXcNameItm004[8] = "itm004";
const char x3_gXcNameItm003[8] = "itm003";
const char x3_gXcNameItm002[8] = "itm002";
const char x3_gXcNameItm001[8] = "itm001";
const char x3_gXcNameEtl088[8] = "etl088";
const char x3_gXcNameEtl087[8] = "etl087";
const char x3_gXcNameEtl086[8] = "etl086";
const char x3_gXcNameEtl085[8] = "etl085";
const char x3_gXcNameEtl084[8] = "etl084";
const char x3_gXcNameEtl083[8] = "etl083";
const char x3_gXcNameEtl082[8] = "etl082";
const char x3_gXcNameEtl081[8] = "etl081";
const char x3_gXcNameEtl080[8] = "etl080";
const char x3_gXcNameEtl079[8] = "etl079";
const char x3_gXcNameEtl078[8] = "etl078";
const char x3_gXcNameEtl077[8] = "etl077";
const char x3_gXcNameEtl076[8] = "etl076";
const char x3_gXcNameEtl075[8] = "etl075";
const char x3_gXcNameEtl074[8] = "etl074";
const char x3_gXcNameEtl073[8] = "etl073";
const char x3_gXcNameEtl072[8] = "etl072";
const char x3_gXcNameEtl071[8] = "etl071";
const char x3_gXcNameEtl070[8] = "etl070";
const char x3_gXcNameEtl069[8] = "etl069";
const char x3_gXcNameEtl068[8] = "etl068";
const char x3_gXcNameEtl067[8] = "etl067";
const char x3_gXcNameEtl066[8] = "etl066";
const char x3_gXcNameEtl065[8] = "etl065";
const char x3_gXcNameEtl064[8] = "etl064";
const char x3_gXcNameEtl063[8] = "etl063";
const char x3_gXcNameEtl062[8] = "etl062";
const char x3_gXcNameEtl061[8] = "etl061";
const char x3_gXcNameEtl060[8] = "etl060";
const char x3_gXcNameEtl059[8] = "etl059";
const char x3_gXcNameEtl058[8] = "etl058";
const char x3_gXcNameEtl057[8] = "etl057";
const char x3_gXcNameEtl056[8] = "etl056";
const char x3_gXcNameEtl055[8] = "etl055";
const char x3_gXcNameEtl054[8] = "etl054";
const char x3_gXcNameEtl053[8] = "etl053";
const char x3_gXcNameEtl052[8] = "etl052";
const char x3_gXcNameEtl051[8] = "etl051";
const char x3_gXcNameEtl050[8] = "etl050";
const char x3_gXcNameEtl049[8] = "etl049";
const char x3_gXcNameEtl048[8] = "etl048";
const char x3_gXcNameEtl047[8] = "etl047";
const char x3_gXcNameEtl046[8] = "etl046";
const char x3_gXcNameEtl045[8] = "etl045";
const char x3_gXcNameEtl044[8] = "etl044";
const char x3_gXcNameEtl043[8] = "etl043";
const char x3_gXcNameEtl042[8] = "etl042";
const char x3_gXcNameEtl041[8] = "etl041";
const char x3_gXcNameEtl040[8] = "etl040";
const char x3_gXcNameEtl039[8] = "etl039";
const char x3_gXcNameEtl038[8] = "etl038";
const char x3_gXcNameEtl037[8] = "etl037";
const char x3_gXcNameEtl036[8] = "etl036";
const char x3_gXcNameEtl035[8] = "etl035";
const char x3_gXcNameEtl034[8] = "etl034";
const char x3_gXcNameEtl033[8] = "etl033";
const char x3_gXcNameEtl032[8] = "etl032";
const char x3_gXcNameEtl031[8] = "etl031";
const char x3_gXcNameEtl030[8] = "etl030";
const char x3_gXcNameEtl029[8] = "etl029";
const char x3_gXcNameEtl028[8] = "etl028";
const char x3_gXcNameEtl027[8] = "etl027";
const char x3_gXcNameEtl026[8] = "etl026";
const char x3_gXcNameEtl025[8] = "etl025";
const char x3_gXcNameEtl024[8] = "etl024";
const char x3_gXcNameEtl023[8] = "etl023";
const char x3_gXcNameEtl022[8] = "etl022";
const char x3_gXcNameEtl021[8] = "etl021";
const char x3_gXcNameEtl020[8] = "etl020";
const char x3_gXcNameEtl019[8] = "etl019";
const char x3_gXcNameEtl018[8] = "etl018";
const char x3_gXcNameEtl017[8] = "etl017";
const char x3_gXcNameEtl016[8] = "etl016";
const char x3_gXcNameEtl015[8] = "etl015";
const char x3_gXcNameEtl014[8] = "etl014";
const char x3_gXcNameEtl013[8] = "etl013";
const char x3_gXcNameEtl012[8] = "etl012";
const char x3_gXcNameEtl011[8] = "etl011";
const char x3_gXcNameEtl010[8] = "etl010";
const char x3_gXcNameEtl009[8] = "etl009";
const char x3_gXcNameEtl008[8] = "etl008";
const char x3_gXcNameEtl007[8] = "etl007";
const char x3_gXcNameEtl006[8] = "etl006";
const char x3_gXcNameEtl005[8] = "etl005";
const char x3_gXcNameEtl004[8] = "etl004";
const char x3_gXcNameEtl003[8] = "etl003";
const char x3_gXcNameEtl002[8] = "etl002";
const char x3_gXcNameEtl001[8] = "etl001";
const char x3_gXcNameTopDmy4[16] = "top_dmy4";
const char x3_gXcNameTopDmy3[16] = "top_dmy3";
const char x3_gXcNameTopDmy2[16] = "top_dmy2";
const char x3_gXcNameTopDmy1[16] = "top_dmy1";
const char x3_gXcNameTopDmy0[16] = "top_dmy0";
const char x3_gXcNameTop031Sp01a[16] = "top031_sp01a";
const char x3_gXcNameTop029Sp01a[16] = "top029_sp01a";
const char x3_gXcNameTop028Sp01a[16] = "top028_sp01a";
const char x3_gXcNameTop026Sp01a[16] = "top026_sp01a";
const char x3_gXcNameTop025Sp01a[16] = "top025_sp01a";
const char x3_gXcNameTop024Sp01a[16] = "top024_sp01a";
const char x3_gXcNameTop022Sp01a[16] = "top022_sp01a";
const char x3_gXcNameTop021Sp01a[16] = "top021_sp01a";
const char x3_gXcNameTop020Sp01a[16] = "top020_sp01a";
const char x3_gXcNameTop019Sp01a[16] = "top019_sp01a";
const char x3_gXcNameTop011Sp01a[16] = "top011_sp01a";
const char x3_gXcNameTop010Sp01a[16] = "top010_sp01a";
const char x3_gXcNameTop008Sp01a[16] = "top008_sp01a";
const char x3_gXcNameTop005Sp01a[16] = "top005_sp01a";
const char x3_gXcNameTop004Sp01a[16] = "top004_sp01a";
const char x3_gXcNameDinahSp03a[16] = "dinah_sp03a";
const char x3_gXcNameDinahSp02a[16] = "dinah_sp02a";
const char x3_gXcNameZebulunSp03a[16] = "zebulun_sp03a";
const char x3_gXcNameZebulunSp02a[16] = "zebulun_sp02a";
const char x3_gXcNameZebulunSp01a[16] = "zebulun_sp01a";
const char x3_gXcNameJrSp03a[16] = "jr_sp03a";
const char x3_gXcNameJrSp02a[16] = "jr_sp02a";
const char x3_gXcNameJrSp01a[16] = "jr_sp01a";
const char x3_gXcNameChaosSp03a[16] = "chaos_sp03a";
const char x3_gXcNameChaosSp02a[16] = "chaos_sp02a";
const char x3_gXcNameChaosSp01a[16] = "chaos_sp01a";
const char x3_gXcNameKosmosSp03a[16] = "kosmos_sp03a";
const char x3_gXcNameKosmosSp02a[16] = "kosmos_sp02a";
const char x3_gXcNameMomoSp03a[16] = "momo_sp03a";
const char x3_gXcNameMomoSp02a[16] = "momo_sp02a";
const char x3_gXcNameMomoSp01a[16] = "momo_sp01a";
const char x3_gXcNameJinSp02a[16] = "jin_sp02a";
const char x3_gXcNameJinSp01a[16] = "jin_sp01a";
const char x3_gXcNameShionSp03a[16] = "shion_sp03a";
const char x3_gXcNameShionSp02a[16] = "shion_sp02a";
const char x3_gXcNameShionSp01a[16] = "shion_sp01a";
const char x3_gXcNamePacBat[16] = "pac\\bat\\";
const char x3_gXcNameFaceAllFap[16] = "face_all.fap";
const char x3_gXcNameMot[8] = "mot\\";
const char x3_gXcNameCfdefEsp[16] = "cfdef.esp";
const char x3_gXcNameDefaultEsp[16] = "default.esp";
const char x3_gXcNameEfEsp[8] = "ef\\esp\\";
const char x3_gXcNameEfMap[8] = "ef\\map\\";
const char x3_gXcNameSndDat[16] = "snd\\dat\\";
const char x3_gXcNameB01C[8] = "B01C";
const char x3_gXcNameB01B[8] = "B01B";
const char x3_gXcNameC04F[8] = "C04F";
const char x3_gXcNameC04E[8] = "C04E";
const char x3_gXcNameC04D[8] = "C04D";
const char x3_gXcNameC04C[8] = "C04C";
const char x3_gXcNameM14[8] = "M-14";
const char x3_gXcNameM13[8] = "M-13";
const char x3_gXcNameM11[8] = "M-11";
const char x3_gXcNameM08[8] = "M-08";
const char x3_gXcNameM30[8] = "M-30";
const char x3_gXcNameM24[8] = "M-24";
const char x3_gXcNameM55B[8] = "M55B";
const char x3_gXcNameS05C[8] = "S05C";
const char x3_gXcNameS05B[8] = "S05B";
const char x3_gXcNameS05A[8] = "S05A";
const char x3_gXcNameC23B[8] = "C23B";
const char x3_gXcNameC15B[8] = "C15B";
const char x3_gXcNameC11B[8] = "C11B";
const char x3_gXcNameC10B[8] = "C10B";
const char x3_gXcNameC08B[8] = "C08B";
const char x3_gXcNameC05B[8] = "C05B";
const char x3_gXcNameC04B[8] = "C04B";
const char x3_gXcNameC02B[8] = "C02B";
const char x3_gXcNameC01B[8] = "C01B";
const char x3_gXcNameE552[8] = "E55-2";
const char x3_gXcNameE551[8] = "E55-1";
const char x3_gXcNameE55EndingFullsize[24] = "E55-EndingFullsize";
const char x3_gXcNameE512B[8] = "E51-2B";
const char x3_gXcNameE512A[8] = "E51-2A";
const char x3_gXcNameE511B[8] = "E51-1B";
const char x3_gXcNameE511[8] = "E51-1";
const char x3_gXcNameE49B[8] = "E49B";
const char x3_gXcNameE482B[8] = "E48-2B";
const char x3_gXcNameE482[8] = "E48-2";
const char x3_gXcNameE481[8] = "E48-1";
const char x3_gXcNameE47B[8] = "E47B";
const char x3_gXcNameE462[8] = "E46-2";
const char x3_gXcNameE461[8] = "E46-1";
const char x3_gXcNameE413[8] = "E41-3";
const char x3_gXcNameE412[8] = "E41-2";
const char x3_gXcNameE411[8] = "E41-1";
const char x3_gXcNameE402[8] = "E40-2";
const char x3_gXcNameE401[8] = "E40-1";
const char x3_gXcNameE39B[8] = "E39B";
const char x3_gXcNameE38B[8] = "E38B";
const char x3_gXcNameE37B[8] = "E37B";
const char x3_gXcNameE36B[8] = "E36B";
const char x3_gXcNameE36A[8] = "E36A";
const char x3_gXcNameE30C[8] = "E30C";
const char x3_gXcNameE30B[8] = "E30B";
const char x3_gXcNameE292[8] = "E29-2";
const char x3_gXcNameE291[8] = "E29-1";
const char x3_gXcNameE27B[8] = "E27B";
const char x3_gXcNameE26B[8] = "E26B";
const char x3_gXcNameE25B[8] = "E25B";
const char x3_gXcNameE24B[8] = "E24B";
const char x3_gXcNameE24A[8] = "E24A";
const char x3_gXcNameE22B[8] = "E22B";
const char x3_gXcNameE21B[8] = "E21B";
const char x3_gXcNameE192[8] = "E19-2";
const char x3_gXcNameE172[8] = "E17-2";
const char x3_gXcNameE171[8] = "E17-1";
const char x3_gXcNameE12B[8] = "E12B";
const char x3_gXcNameE11B[8] = "E11B";
const char x3_gXcNameE10B[8] = "E10B";
const char x3_gXcNameE03B[8] = "E03B";
const char x3_gXcNameSndAdx[16] = "snd\\adx\\";
const char x3_gXcNameTop032Sp01a[16] = "top032_sp01a";
const char x3_gXcNameTop027Sp01a[16] = "top027_sp01a";
const char x3_gXcNameTop018Sp01a[16] = "top018_sp01a";
const char x3_gXcNameTop013Sp01a[16] = "top013_sp01a";
const char x3_gXcNameTop006Sp01a[16] = "top006_sp01a";
const char x3_gXcNameKosmos2Sp03a[16] = "kosmos2_sp03a";
const char x3_gXcNameKosmos2Sp02a[16] = "kosmos2_sp02a";
const char x3_gXcNameKosmos2Sp01a[16] = "kosmos2_sp01a";
const char x3_gXcNameKosmos1Sp03a[16] = "kosmos1_sp03a";
const char x3_gXcNameKosmos1Sp02a[16] = "kosmos1_sp02a";
const char x3_gXcNameKosmos1Sp01a[16] = "kosmos1_sp01a";
const char x3_gXcNameSndAdxBatVoice[24] = "snd\\adx\\bat_voice\\";
const char x3_gXcNameBatdatBin[16] = "batdat.bin";
const char x3_gXcNameMIKB13Sb[16] = "MIK_B13.sb";
const char x3_gXcNameMIKB12Sb[16] = "MIK_B12.sb";
const char x3_gXcNameMIKB11Sb[16] = "MIK_B11.sb";
const char x3_gXcNameMIKB10Sb[16] = "MIK_B10.sb";
const char x3_gXcNameMIKB09Sb[16] = "MIK_B09.sb";
const char x3_gXcNameMIKB08Sb[16] = "MIK_B08.sb";
const char x3_gXcNameMIKB07Sb[16] = "MIK_B07.sb";
const char x3_gXcNameMIKB06Sb[16] = "MIK_B06.sb";
const char x3_gXcNameMIKB05Sb[16] = "MIK_B05.sb";
const char x3_gXcNameMIKB04Sb[16] = "MIK_B04.sb";
const char x3_gXcNameMIKB03Sb[16] = "MIK_B03.sb";
const char x3_gXcNameMIKB02Sb[16] = "MIK_B02.sb";
const char x3_gXcNameMIKB01Sb[16] = "MIK_B01.sb";
const char x3_gXcNameHAKB13Sb[16] = "HAK_B13.sb";
const char x3_gXcNameHAKB12Sb[16] = "HAK_B12.sb";
const char x3_gXcNameHAKB11Sb[16] = "HAK_B11.sb";
const char x3_gXcNameHAKB10Sb[16] = "HAK_B10.sb";
const char x3_gXcNameHAKB09Sb[16] = "HAK_B09.sb";
const char x3_gXcNameHAKB08Sb[16] = "HAK_B08.sb";
const char x3_gXcNameHAKB07Sb[16] = "HAK_B07.sb";
const char x3_gXcNameHAKB06Sb[16] = "HAK_B06.sb";
const char x3_gXcNameHAKB05Sb[16] = "HAK_B05.sb";
const char x3_gXcNameHAKB04Sb[16] = "HAK_B04.sb";
const char x3_gXcNameHAKB03Sb[16] = "HAK_B03.sb";
const char x3_gXcNameHAKB02Sb[16] = "HAK_B02.sb";
const char x3_gXcNameHAKB01Sb[16] = "HAK_B01.sb";
const char x3_gXcNameDYUB03Sb[16] = "DYU_B03.sb";
const char x3_gXcNameDYUB02Sb[16] = "DYU_B02.sb";
const char x3_gXcNameDYUB01Sb[16] = "DYU_B01.sb";
const char x3_gXcNameMERB03Sb[16] = "MER_B03.sb";
const char x3_gXcNameMERB02Sb[16] = "MER_B02.sb";
const char x3_gXcNameMERB01Sb[16] = "MER_B01.sb";
const char x3_gXcNameRAVB04Sb[16] = "RAV_B04.sb";
const char x3_gXcNameRAVB03Sb[16] = "RAV_B03.sb";
const char x3_gXcNameRAVB02Sb[16] = "RAV_B02.sb";
const char x3_gXcNameRAVB01Sb[16] = "RAV_B01.sb";
const char x3_gXcNameHOSB08Sb[16] = "HOS_B08.sb";
const char x3_gXcNameHOSB07Sb[16] = "HOS_B07.sb";
const char x3_gXcNameHOSB06Sb[16] = "HOS_B06.sb";
const char x3_gXcNameHOSB05Sb[16] = "HOS_B05.sb";
const char x3_gXcNameHOSB04Sb[16] = "HOS_B04.sb";
const char x3_gXcNameHOSB03Sb[16] = "HOS_B03.sb";
const char x3_gXcNameHOSB02Sb[16] = "HOS_B02.sb";
const char x3_gXcNameHOSB01Sb[16] = "HOS_B01.sb";
const char x3_gXcNameCITB01Sb[16] = "CIT_B01.sb";
const char x3_gXcNameDOUB02Sb[16] = "DOU_B02.sb";
const char x3_gXcNameDOUB01Sb[16] = "DOU_B01.sb";
const char x3_gXcNameKYOB02Sb[16] = "KYO_B02.sb";
const char x3_gXcNameKYOB01Sb[16] = "KYO_B01.sb";
const char x3_gXcNameMORB03Sb[16] = "MOR_B03.sb";
const char x3_gXcNameMORB02Sb[16] = "MOR_B02.sb";
const char x3_gXcNameMORB01Sb[16] = "MOR_B01.sb";
const char x3_gXcNameRENB03Sb[16] = "REN_B03.sb";
const char x3_gXcNameRENB02Sb[16] = "REN_B02.sb";
const char x3_gXcNameRENB01Sb[16] = "REN_B01.sb";
const char x3_gXcNameZDAB05Sb[16] = "ZDA_B05.sb";
const char x3_gXcNameZDAB04Sb[16] = "ZDA_B04.sb";
const char x3_gXcNameZDAB03Sb[16] = "ZDA_B03.sb";
const char x3_gXcNameZDAB02Sb[16] = "ZDA_B02.sb";
const char x3_gXcNameZDAB01Sb[16] = "ZDA_B01.sb";
const char x3_gXcNameELSB01Sb[16] = "ELS_B01.sb";
const char x3_gXcNameMUJB01Sb[16] = "MUJ_B01.sb";
const char x3_gXcNameSPCB01Sb[16] = "SPC_B01.sb";
const char x3_gXcNameUMDB04Sb[16] = "UMD_B04.sb";
const char x3_gXcNameUMDB03Sb[16] = "UMD_B03.sb";
const char x3_gXcNameUMDB02Sb[16] = "UMD_B02.sb";
const char x3_gXcNameUMDB01Sb[16] = "UMD_B01.sb";
const char x3_gXcNameBatleBgSb[16] = "batle_bg.sb";
const char x3_gXcNameBat[8] = "bat\\";
const char x3_gXcNameRoboMvsBin[16] = "robo_mvs.bin";
const char x3_gXcNameEvt[8] = "evt\\";
const char x3_gXcNameMov[8] = "mov\\";
const char x3_gXcNameWallJpg[16] = "wall.jpg";
const char x3_gXcNameMVtextBin[16] = "MVtext.bin";
const char x3_gXcNameNjDataTextBin[16] = "njDataText.bin";
const char x3_gXcNameSegmentFileDataBin[24] = "SegmentFileData.bin";
const char x3_gXcNameDBC2Bin[16] = "DBC2.bin";
const char x3_gXcNameDBCBin[8] = "DBC.bin";
const char x3_gXcNameNjDBcommonBin[16] = "njDBcommon.bin";
const char x3_gXcNameNjBtlTextBin[16] = "njBtlText.bin";
const char x3_gXcNameMenutextTxd[16] = "menutext.txd";
const char x3_gXcNameWindow2Xtx[16] = "window2.xtx";
const char x3_gXcNameWindow1Xtx[16] = "window1.xtx";
const char x3_gXcNameWindow0Xtx[16] = "window0.xtx";
const char x3_gXcNameMnu[8] = "mnu\\";
const char x3_gXcNameSegcapXtx[16] = "segcap.xtx";
const char x3_gXcNameItemcapXtx[16] = "itemcap.xtx";
const char x3_gXcNameCtrlXtx[16] = "ctrl.xtx";
const char x3_gXcNameUmnBin[8] = "umn.bin";
const char x3_gXcNameSkillbgBin[16] = "skillbg.bin";
const char x3_gXcNameUmnTxy[8] = "umn.txy";
const char x3_gXcNameUmnPxy[8] = "umn.pxy";
const char x3_gXcNameC3ZiggyHFap[16] = "C3_ziggyH.fap";
const char x3_gXcNameC3VirhelmHFap[16] = "C3_virhelmH.fap";
const char x3_gXcNameC3VirgilHFap[16] = "C3_virgilH.fap";
const char x3_gXcNameC3VirgilH01Fap[24] = "C3_virgilH01.fap";
const char x3_gXcNameC3TerosHFap[16] = "C3_terosH.fap";
const char x3_gXcNameC3ShionHFap[16] = "C3_shionH.fap";
const char x3_gXcNameC3MomoHFap[16] = "C3_momoH.fap";
const char x3_gXcNameC3MarglisHFap[16] = "C3_marglisH.fap";
const char x3_gXcNameC3KosmosoHFap[16] = "C3_kosmosoH.fap";
const char x3_gXcNameC3KebinHFap[16] = "C3_kebinH.fap";
const char x3_gXcNameC3KebinH01Fap[16] = "C3_kebinH01.fap";
const char x3_gXcNameC3JrHFap[16] = "C3_jrH.fap";
const char x3_gXcNameC3JinHFap[16] = "C3_jinH.fap";
const char x3_gXcNameC3GaignunHFap[16] = "C3_gaignunH.fap";
const char x3_gXcNameC3GaignunH02Fap[24] = "C3_gaignunH02.fap";
const char x3_gXcNameC3ChaosHFap[16] = "C3_chaosH.fap";
const char x3_gXcNameC3AllenHFap[16] = "C3_allenH.fap";
const char x3_gXcNameC3AlbeltHFap[16] = "C3_albeltH.fap";
const char x3_gXcNameC3Shion00Fap[16] = "C3_shion00.fap";
const char x3_gXcNameMvTop008Xap[16] = "mv_top008.xap";
const char x3_gXcNameMvTop031Xap[16] = "mv_top031.xap";
const char x3_gXcNameMvErude03Xap[16] = "mv_erude03.xap";
const char x3_gXcNameMvErude02Xap[16] = "mv_erude02.xap";
const char x3_gXcNameMvErude01Xap[16] = "mv_erude01.xap";
const char x3_gXcNameMvM3npdr21Xap[16] = "mv_M3npdr21.xap";
const char x3_gXcNameMvM3npcr20Xap[16] = "mv_M3npcr20.xap";
const char x3_gXcNameMvM3npcr19Xap[16] = "mv_M3npcr19.xap";
const char x3_gXcNameMvM3npcr17Xap[16] = "mv_M3npcr17.xap";
const char x3_gXcNameMvM3npdr15Xap[16] = "mv_M3npdr15.xap";
const char x3_gXcNameMvM3npdr12Xap[16] = "mv_M3npdr12.xap";
const char x3_gXcNameMvC3maria00Xap[24] = "mv_C3maria00.xap";
const char x3_gXcNameMvE3obj223Xap[16] = "mv_E3obj223.xap";
const char x3_gXcNameMvE3obj148Xap[16] = "mv_E3obj148.xap";
const char x3_gXcNameMvE3obj131Xap[16] = "mv_E3obj131.xap";
const char x3_gXcNameMvE3obj074Xap[16] = "mv_E3obj074.xap";
const char x3_gXcNameMvE3obj029Xap[16] = "mv_E3obj029.xap";
const char x3_gXcNameMvE3obj024Xap[16] = "mv_E3obj024.xap";
const char x3_gXcNameMvE3obj023Xap[16] = "mv_E3obj023.xap";
const char x3_gXcNameMvE3obj022Xap[16] = "mv_E3obj022.xap";
const char x3_gXcNameMvE3obj006Xap[16] = "mv_E3obj006.xap";
const char x3_gXcNameMvE3obj005Xap[16] = "mv_E3obj005.xap";
const char x3_gXcNameMvE3obj004Xap[16] = "mv_E3obj004.xap";
const char x3_gXcNameMvE3obj003Xap[16] = "mv_E3obj003.xap";
const char x3_gXcNameMvE3obj002Xap[16] = "mv_E3obj002.xap";
const char x3_gXcNameJpg[8] = "jpg\\";
const char x3_gXcNameMg1[8] = "mg1\\";
const char x3_gXcNameMotionMGshelleySme[24] = "Motion\\MGshelley.sme";
const char x3_gXcNameMotionMGmarySme[24] = "Motion\\MGmary.sme";
const char x3_gXcNameMotionMGcanan00Sme[24] = "Motion\\MGcanan00.sme";
const char x3_gXcNameMotionMGgaignunSme[24] = "Motion\\MGgaignun.sme";
const char x3_gXcNameMotionMGalbeltSme[24] = "Motion\\MGalbelt.sme";
const char x3_gXcNameMotionMGmiyuki00Sme[24] = "Motion\\MGmiyuki00.sme";
const char x3_gXcNameMotionMGscottSme[24] = "Motion\\MGscott.sme";
const char x3_gXcNameMotionMGhakaseSme[24] = "Motion\\MGhakase.sme";
const char x3_gXcNameMotionMGhammerSme[24] = "Motion\\MGhammer.sme";
const char x3_gXcNameMotionMGtonnySme[24] = "Motion\\MGtonny.sme";
const char x3_gXcNameMotionMGmathewsSme[24] = "Motion\\MGmathews.sme";
const char x3_gXcNameMotionMGallen00Sme[24] = "Motion\\MGallen00.sme";
const char x3_gXcNameMotionMGkosmos00Sme[24] = "Motion\\MGkosmos00.sme";
const char x3_gXcNameMotionMGchaos00Sme[24] = "Motion\\MGchaos00.sme";
const char x3_gXcNameMotionMGjin00Sme[24] = "Motion\\MGjin00.sme";
const char x3_gXcNameMotionMGziggy00Sme[24] = "Motion\\MGziggy00.sme";
const char x3_gXcNameMotionMGmomoSme[24] = "Motion\\MGmomo.sme";
const char x3_gXcNameMotionMGjr00Sme[24] = "Motion\\MGjr00.sme";
const char x3_gXcNameMotionMGshion00Sme[24] = "Motion\\MGshion00.sme";
const char x3_gXcNameMg1Com[16] = "mg1\\com\\";
const char x3_gXcNameProg[8] = "_prog\\";
const char x3_gXcNameAdx[8] = ".adx";
const char x3_gXcNameDap[8] = ".dap";
const char x3_gXcNameDat[8] = ".dat";
const char x3_gXcNameEsp[8] = ".esp";
const char x3_gXcNameSme[8] = ".sme";
const char x3_gXcNameXtx[8] = ".xtx";
const char x3_gXcNameWpn[8] = ".wpn";
const char x3_gXcNameChr[8] = ".chr";
const char x3_gXcNameMap[8] = ".map";

/* .data: the character resource table, the weapon model key table and the party costume record. */
CharacterResourceEntry x3_gCharacterResourceTable[194] = {
    {0x2000001, 0x3010001, 0x3000001},
    {0x200001E, 0x3010002, 0x3000005},
    {0x2000018, 0x3010003, 0x3000006},
    {0x2000024, 0x3010004, 0x3000007},
    {0x2000010, 0x3010005, 0x3000008},
    {0x2000021, 0x3010006, 0x300000A},
    {0x200001A, 0x3010007, 0x300000B},
    {0x200002A, 0x3010008, 0x300000F},
    {0x2000029, 0x3010009, 0x300000E},
    {0x2000026, 0x301000A, 0x300000D},
    {0x0, 0x0, 0x0},
    {0x0, 0x0, 0x0},
    {0x2060002, 0x301000B, 0x3000010},
    {0x2060004, 0x301000C, 0x3000011},
    {0x2060001, 0x301000D, 0x3000012},
    {0x2060005, 0x301000E, 0x3000013},
    {0x0, 0x0, 0x0},
    {0x2050001, 0x301000F, 0x3000048},
    {0x2050002, 0x3010010, 0x3000049},
    {0x2050003, 0x3010011, 0x300004A},
    {0x2050004, 0x3010012, 0x300004B},
    {0x2050005, 0x3010013, 0x300004C},
    {0x2050006, 0x3010014, 0x300004D},
    {0x2050007, 0x3010015, 0x300004E},
    {0x2050008, 0x3010016, 0x300004F},
    {0x2050009, 0x3010017, 0x3000050},
    {0x205000A, 0x3010018, 0x3000051},
    {0x205000B, 0x3010019, 0x3000052},
    {0x205000C, 0x301001A, 0x3000053},
    {0x205000D, 0x301001B, 0x3000054},
    {0x205000E, 0x301001C, 0x3000055},
    {0x205000F, 0x301001D, 0x3000056},
    {0x2050010, 0x301001E, 0x3000057},
    {0x2050011, 0x301001F, 0x3000058},
    {0x2050012, 0x3010020, 0x3000059},
    {0x2050013, 0x3010021, 0x300005A},
    {0x2050014, 0x3010022, 0x300005B},
    {0x2050015, 0x3010023, 0x300005C},
    {0x2050016, 0x3010024, 0x300005D},
    {0x2050017, 0x3010025, 0x300005E},
    {0x2050018, 0x3010026, 0x300005F},
    {0x2050019, 0x3010027, 0x3000060},
    {0x205001A, 0x3010028, 0x3000061},
    {0x205001B, 0x3010029, 0x3000062},
    {0x205001C, 0x301002A, 0x3000063},
    {0x205001D, 0x301002B, 0x3000064},
    {0x205001E, 0x301002C, 0x3000065},
    {0x205001F, 0x301002D, 0x3000066},
    {0x2050020, 0x301002E, 0x3000067},
    {0x2050021, 0x301002F, 0x3000068},
    {0x2050022, 0x3010030, 0x3000069},
    {0x0, 0x0, 0x0},
    {0x0, 0x0, 0x0},
    {0x0, 0x0, 0x0},
    {0x0, 0x0, 0x0},
    {0x0, 0x0, 0x0},
    {0x0, 0x0, 0x0},
    {0x0, 0x0, 0x0},
    {0x0, 0x0, 0x0},
    {0x0, 0x0, 0x0},
    {0x0, 0x0, 0x0},
    {0x0, 0x0, 0x0},
    {0x2050023, 0x3010031, 0x300006A},
    {0x2050024, 0x3010032, 0x300006B},
    {0x2050025, 0x3010033, 0x300006C},
    {0x2050026, 0x3010034, 0x300006D},
    {0x2050027, 0x3010035, 0x300006E},
    {0x2050028, 0x3010036, 0x300006F},
    {0x2050029, 0x3010037, 0x3000070},
    {0x205002A, 0x3010038, 0x3000071},
    {0x205002B, 0x3010039, 0x3000072},
    {0x205002C, 0x301003A, 0x3000073},
    {0x205002D, 0x301003B, 0x3000074},
    {0x205002E, 0x301003C, 0x3000075},
    {0x205002F, 0x301003D, 0x3000076},
    {0x2050030, 0x301003E, 0x3000077},
    {0x2050031, 0x301003F, 0x3000078},
    {0x2050032, 0x3010040, 0x3000079},
    {0x2050033, 0x3010041, 0x300007A},
    {0x2050034, 0x3010042, 0x300007B},
    {0x2050035, 0x3010043, 0x300007C},
    {0x2050036, 0x3010044, 0x300007D},
    {0x2050037, 0x3010045, 0x300007E},
    {0x2050038, 0x3010046, 0x300007F},
    {0x2050039, 0x3010047, 0x3000080},
    {0x205003A, 0x3010048, 0x3000081},
    {0x205003B, 0x3010049, 0x3000082},
    {0x205003C, 0x301004A, 0x3000083},
    {0x205003D, 0x301004B, 0x3000084},
    {0x205003E, 0x301004C, 0x3000085},
    {0x205003F, 0x301004D, 0x3000086},
    {0x2050040, 0x301004E, 0x3000087},
    {0x2050041, 0x301004F, 0x3000088},
    {0x2050042, 0x3010050, 0x3000089},
    {0x2050043, 0x3010051, 0x300008A},
    {0x2050044, 0x3010052, 0x300008B},
    {0x2050045, 0x3010053, 0x300008C},
    {0x2050046, 0x3010054, 0x300008D},
    {0x2050047, 0x3010055, 0x300008E},
    {0x2050048, 0x3010056, 0x300008F},
    {0x2050049, 0x3010057, 0x3000090},
    {0x205004A, 0x3010058, 0x3000091},
    {0x205004B, 0x3010059, 0x3000092},
    {0x205004C, 0x301005A, 0x3000093},
    {0x205004D, 0x301005B, 0x3000094},
    {0x205004E, 0x301005C, 0x3000095},
    {0x205004F, 0x301005D, 0x3000096},
    {0x2050050, 0x301005E, 0x3000097},
    {0x2050051, 0x301005F, 0x3000098},
    {0x2050052, 0x3010060, 0x3000099},
    {0x2050053, 0x3010061, 0x300009A},
    {0x2050054, 0x3010062, 0x300009B},
    {0x2050055, 0x3010063, 0x300009C},
    {0x2050056, 0x3010064, 0x300009D},
    {0x2050057, 0x3010065, 0x300009E},
    {0x2050058, 0x3010066, 0x300009F},
    {0x2050059, 0x3010067, 0x30000A0},
    {0x205005A, 0x3010068, 0x30000A1},
    {0x205005B, 0x3010069, 0x30000A2},
    {0x205005C, 0x301006A, 0x30000A3},
    {0x205005D, 0x301006B, 0x30000A4},
    {0x205005E, 0x301006C, 0x30000A5},
    {0x205005F, 0x301006D, 0x30000A6},
    {0x2050060, 0x301006E, 0x30000A7},
    {0x2050061, 0x301006F, 0x30000A8},
    {0x2050062, 0x3010070, 0x30000A9},
    {0x2050063, 0x3010071, 0x30000AA},
    {0x2050064, 0x3010072, 0x30000AB},
    {0x2050065, 0x3010073, 0x30000AC},
    {0x2050066, 0x3010074, 0x30000AD},
    {0x2050067, 0x3010075, 0x30000AE},
    {0x2050068, 0x3010076, 0x30000AF},
    {0x2050069, 0x3010077, 0x30000B0},
    {0x205006A, 0x3010078, 0x30000B1},
    {0x205006B, 0x3010079, 0x30000B2},
    {0x205006C, 0x301007A, 0x30000B3},
    {0x205006D, 0x301007B, 0x30000B4},
    {0x205006E, 0x301007C, 0x30000B5},
    {0x205006F, 0x301007D, 0x30000B6},
    {0x2050070, 0x301007E, 0x30000B7},
    {0x2050071, 0x301007F, 0x30000B8},
    {0x2050072, 0x3010080, 0x30000B9},
    {0x2050073, 0x3010081, 0x30000BA},
    {0x2050074, 0x3010082, 0x30000BB},
    {0x2050075, 0x3010083, 0x30000BC},
    {0x2050076, 0x3010084, 0x30000BD},
    {0x2050077, 0x3010085, 0x30000BE},
    {0x2050078, 0x3010086, 0x30000BF},
    {0x2050079, 0x3010087, 0x30000C0},
    {0x205007A, 0x3010088, 0x30000C1},
    {0x205007B, 0x3010089, 0x30000C2},
    {0x205007C, 0x301008A, 0x30000C3},
    {0x205007D, 0x301008B, 0x30000C4},
    {0x205007E, 0x301008C, 0x30000C5},
    {0x205007F, 0x301008D, 0x30000C6},
    {0x2050080, 0x301008E, 0x30000C7},
    {0x2050081, 0x301008F, 0x30000C8},
    {0x2050082, 0x3010090, 0x30000C9},
    {0x2050083, 0x3010091, 0x30000CA},
    {0x2050084, 0x3010092, 0x30000CB},
    {0x2050085, 0x3010093, 0x30000CC},
    {0x2050086, 0x3010094, 0x30000CD},
    {0x2050087, 0x3010095, 0x30000CE},
    {0x2050088, 0x3010096, 0x30000CF},
    {0x2050089, 0x3010097, 0x30000D0},
    {0x205008A, 0x3010098, 0x30000D1},
    {0x205008B, 0x3010099, 0x30000D2},
    {0x205008C, 0x301009A, 0x30000D3},
    {0x205008D, 0x301009B, 0x30000D4},
    {0x205008E, 0x301009C, 0x30000D5},
    {0x205008F, 0x301009D, 0x30000D6},
    {0x2050090, 0x301009E, 0x30000D7},
    {0x2050091, 0x301009F, 0x30000D8},
    {0x2050092, 0x30100A0, 0x30000D9},
    {0x2050093, 0x30100A1, 0x30000DA},
    {0x2050094, 0x30100A2, 0x30000DB},
    {0x2050095, 0x30100A3, 0x30000DC},
    {0x2050096, 0x30100A4, 0x30000DD},
    {0x2050097, 0x30100A5, 0x30000DE},
    {0x2050098, 0x30100A6, 0x30000DF},
    {0x2050099, 0x30100A7, 0x30000E0},
    {0x205009A, 0x30100A8, 0x30000E1},
    {0x205009B, 0x30100A9, 0x30000E2},
    {0x205009C, 0x30100AA, 0x30000E3},
    {0x205009D, 0x30100AB, 0x30000E4},
    {0x205009E, 0x30100AC, 0x30000E5},
    {0x2080001, 0x3010166, 0x0},
    {0x2080002, 0x3010167, 0x0},
    {0x2080003, 0x3010168, 0x0},
    {0x2080004, 0x3010169, 0x0},
    {0x0, 0x0, 0x0},
    {0x0, 0x0, 0x0},
    {0x0, 0x0, 0x0},
    {0x0, 0x0, 0x0},
};

s32 x3_gWeaponModelKeys[174] = {
    0x2090001, 0x2090002, 0x2090003, 0x2090004, 0x2090005, 0x2090006, 0x2090001, 0x2090003, 0x2090005, 0x2090007,
    0x2090008, 0x2090009, 0x209000D, 0x209000A, 0x209000C, 0x209000E, 0x209000C, 0x209000D, 0x209000B, 0x209000A,
    0x209000E, 0x209000B, 0x209000B, 0x209000F, 0x2090010, 0x2090011, 0x2090012, 0x2090014, 0x2090013, 0x2090015,
    0x2090016, 0x2090012, 0x2090017, 0x2090014, 0x2090016, 0x2090018, 0x2090019, 0x209001A, 0x209001D, 0x209001E,
    0x209001B, 0x209001C, 0x2090021, 0x2090022, 0x209001F, 0x2090020, 0x2090023, 0x2090024, 0x2090025, 0x2090026,
    0x2090027, 0x2090028, 0x2090029, 0x209002A, 0x209002B, 0x209002C, 0x209002D, 0x209002E, 0x209002F, 0x2090028,
    0x209002A, 0x209002C, 0x209002E, 0x2090030, 0x2090031, 0x2090032, 0x2090033, 0x2090034, 0x2090035, 0x2090036,
    0x2090037, 0x2090038, 0x2090039, 0x209003A, 0x209003B, 0x209003C, 0x209003D, 0x209003E, 0x209003F, 0x2090040,
    0x2090047, 0x2090048, 0x2090043, 0x2090044, 0x2090045, 0x2090046, 0x2090041, 0x2090042, 0x2090049, 0x209004A,
    0x2090045, 0x2090046, 0x209004D, 0x209004E, 0x209004B, 0x209004C, 0x209004F, 0x2090050, 0x2090051, 0x209001F,
    0x2090020, 0x2090023, 0x2090024, 0x0,       0x0,       0x0,       0x0,       0x2090052, 0x2090053, 0x2090054,
    0x2090055, 0x2090056, 0x2090057, 0x2090058, 0x2090059, 0x209005A, 0x209005B, 0x2090052, 0x2090053, 0x2090054,
    0x2090056, 0x2090058, 0x209005C, 0x209005D, 0x209005E, 0x209005F, 0x2090060, 0x2090061, 0x2090062, 0x2090063,
    0x2090064, 0x2090065, 0x2090066, 0x2090067, 0x2090068, 0x2090069, 0x209006A, 0x209005F, 0x2090061, 0x2090065,
    0x2090067, 0x209006B, 0x209006C, 0x209006D, 0x209006E, 0x209006F, 0x2090070, 0x2090071, 0x2090072, 0x2090073,
    0x2090074, 0x2090075, 0x209006B, 0x209006C, 0x209006E, 0x2090070, 0x2090076, 0x2090077, 0x2090078, 0x2090079,
    0x209007A, 0x209007B, 0x209007C, 0x209007D, 0x209007E, 0x209007F, 0x2090080, 0x2090081, 0x2090082, 0x2090083,
    0x2090084, 0x2090085, 0x2090052, 0x2090053,
};

int x3_gPartyCostumes[24] = {0};

/* .sdata: the actor pool size other files read (unrelated to the tables above). */
int x3_XenoActorPoolCount = 0x80;

/* .bss, autobss: the uninitialized data of this file, in address order. */
static CharacterResourceEntry sGameOverScratchEntry;
