/* The files of the card game (overlay 10).
 *
 * The original read every file of data\carddata to an address written in the code, inside
 * upper memory, and drew from those addresses. Here each file gets an allocation of its own
 * size in one scope that lives while the card game runs, and the code finds the data again by
 * the name it read the file under (the name CardFread is given, without the data\carddata\
 * prefix, for example "game\\mat_fg.xtx"). An address inside a file of the original becomes
 * the data of the file plus the offset inside it. */
#ifndef X1_CARD_FILES_H
#define X1_CARD_FILES_H

/* Reads data\carddata\<name> into an allocation of its own size (rounded up to whole sectors
 * as the file layer reads, 64-byte aligned) and registers the twins the model library draws
 * with: the model of a .lex file, the texture set of a .xtx file and every set of the chain of
 * texture sets a .bin file holds. An earlier load of the same name is replaced. Returns the
 * data, or null when the file cannot be read. */
void *x1_card_file_load(const char *name);
/* The data of the file loaded under name, or null when it is not loaded. */
void *x1_card_file(const char *name);
/* The size in bytes of the file loaded under name, or -1 when it is not loaded. */
int x1_card_file_size(const char *name);
/* Frees the file loaded under name, when it is loaded. */
void x1_card_file_drop(const char *name);
/* Frees every loaded file and removes its twins. Called when the card game ends. */
void x1_card_files_release(void);

/* Whether the card game reproduces the overlapping load of effect\atac_a.bin and
 * effect\atac_b.bin (an original bug, see cgp.c). On by default, as in the original, and off
 * when game.x1.fix.card_attack_palette is on or x1_card_set_atac_overlap(0) was called. */
int x1_card_atac_overlap(void);
void x1_card_set_atac_overlap(int enabled);

#endif
