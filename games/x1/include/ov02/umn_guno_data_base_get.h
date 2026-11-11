#ifndef INCLUDE_OV02_UMN_GUNO_DATA_BASE_GET_H
#define INCLUDE_OV02_UMN_GUNO_DATA_BASE_GET_H

/*
 * One Gnosis record of the database, filled by UmnInterface (main/window_tex_load.c) before
 * the U.M.N. starts, one per unit id 0x22 to 0x3E from x1_UmnGunoDataBaseTop on. It is the
 * record main/window_tex_load.h declares as UmnGunoRecord, member for member: that header
 * cannot be included by the overlay (it declares the pad record for its own view), so the
 * layout is repeated here and checked by size.
 */
typedef struct UmnGunoDataBase {
    char unit_name[0x20];
    short current_hp; /* the maximum HP: the window shows current/maximum */
    short max_hp;
    short weakness_flags;
    unsigned char unmodeled_26[2];
    unsigned int tech_points;
    unsigned int ether_points;
    unsigned int skill_points;
    int experience;
    unsigned long long money;
    char item_name[0x12];
    char rare_item_name[0x16];
} UmnGunoDataBase;
_Static_assert(sizeof(UmnGunoDataBase) == 0x68, "the Gnosis record of UmnInterface");

/* Functions and data used by other translation units. */
UmnGunoDataBase *x1_UmnGunoDataBaseGet(int id);
void x1_UmnDataBase(void);

#endif /* INCLUDE_OV02_UMN_GUNO_DATA_BASE_GET_H */
