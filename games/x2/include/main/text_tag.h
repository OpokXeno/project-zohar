#ifndef INCLUDE_MAIN_TEXT_TAG_H
#define INCLUDE_MAIN_TEXT_TAG_H

/* Functions of src/main/text_tag.c that other files call. */

struct MsgSlot;

#define TEXT_TAG_COUNT 20 /* entries of the text tag table */

void x2_msgWindowDrawListIcons(struct MsgSlot *window);
void x2_msgWindowLoadBotanXtx(void);
void x2_msgWindowUnloadBotanXtx(void);
void x2_textTagTableClear(void);
int x2_msgWindowStepDirection(int step);
void x2_textTagRemoveKey(const char *key);
/* Name of tag glyph index (1..5) at the start of text: nonzero when it matches. */
int x2_textStartsWithGlyphName(const char *text, int index);
/* text advanced past the name of tag glyph index; other indices leave it unchanged. */
const char *x2_textSkipGlyphName(const char *text, int index);
void x2_textTagAdd(const char *key, const char *position, int x, int y, int kind);
/* Draws the glyphs of the text tags active at text (the revealed end of a text slot), yOffset pixels up. */
void x2_textTagDrawActive(const char *text, int yOffset, struct MsgSlot *slot);

#endif /* INCLUDE_MAIN_TEXT_TAG_H */
