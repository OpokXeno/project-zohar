#ifndef INCLUDE_MAIN_MAP_1_H
#define INCLUDE_MAIN_MAP_1_H

void x1_MapDraw(void);

/* Functions and data used by other translation units. */
void x1_MapChange(int map_id);
char *x1_MapGetName(int map_no);
extern void x1_MapChangeFadeSet(void);
void x1_MapInit(void);
const char *x1_MAP_getPath(void);
extern void x1_MapChange2(int map_id);
extern void x1_MapReset(void);
int x1_MapGetNo(void);

#endif /* INCLUDE_MAIN_MAP_1_H */
