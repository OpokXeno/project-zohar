#ifndef INCLUDE_MAIN_GAME_DEFOCUS_H
#define INCLUDE_MAIN_GAME_DEFOCUS_H

/* The screen effects of the field (src/main/game_defocus.c): sixteen layers, each drawn over
 * the picture at the end of every frame while it has a type. */

#define GAME_DEFOCUS_LAYER_COUNT 16
#define GAME_DEFOCUS_LAYER_PARAMETERS 16

/* One layer: the effect type (0 for none), the state of the effect, the layer's own index
 * and sixteen settings whose meaning depends on the type. */
typedef struct DefocusLayer {
    unsigned char type;
    unsigned char state;
    unsigned char index;
    unsigned char unmodeled_03;
    int parameters[GAME_DEFOCUS_LAYER_PARAMETERS];
} DefocusLayer;

extern DefocusLayer x1_GameDefocusParam[GAME_DEFOCUS_LAYER_COUNT];

void x1_GameDefocusCheck(void);
void x1_GameDefocusSet(int index, int type, const int *settings);
void x1_GameDefocusQuickSet(int group_index, int preset, int color, int intensity);

/*
 * Writes one word of a layer as the script native Runtime.setDefocusParam did: the original
 * stored the value at word 1 + layer * 17 + field of the table, so field 0 to 15 is a setting
 * of the layer and field 16 the first word of the next layer (its type, state, index and
 * fourth byte, low byte first). Values outside those ranges are ignored.
 */
void x1_GameDefocusParamSet(int layer, int field, int value);

#endif /* INCLUDE_MAIN_GAME_DEFOCUS_H */
