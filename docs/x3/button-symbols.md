# Button symbols

Episode III shows the buttons of the console's controller in four ways: as pictures of its menu atlas (the key guide, the help line, the gauges, the tags of the talk windows), as symbols of its font inside texts, as words in texts (the L3 button, the left analog stick), and as painted symbols on the gimmick blocks of the HaKox puzzle game. The setting `input.button_symbols` of the program ([running the program](../guide/running.md)) chooses between the console's set and the Xbox set, or follows the device in use. The code is `games/x3/port/x3_symbols.c`, built on the same parts as Episode II's ([button symbols of Episode II](../x2/button-symbols.md)).

[← Back to the index](README.md)

## What changes

The buttons map by position:

| Console | Xbox | Console | Xbox |
| --- | --- | --- | --- |
| cross | A | L1, R1 | LB, RB |
| circle | B | L2, R2 | LT, RT |
| square | X | L3, R3 | LS, RS |
| triangle | Y | SELECT | BACK |
| START | START | left analog stick | left stick |

The choice is read each time something is drawn, so it can change from one frame to the next. It changes nothing the game keeps or decides: the bytes of the texts, their widths and wrapping, the reveal of a message, the logic, the timing, the saves and the input recordings are the same with either set. With the console's set every frame is the frame of the original.

## Pictures

Every button picture of the main game comes from one row of the menu atlas, `mnu\us\window0.xtx` to `window2.xtx` (the three looks of the windows, palette 0x334): four round buttons of 17 x 17 texels and the four plates L1, L2, R1 and R2 of 22 x 17. Four drawers read that row.

| Drawer | Where it shows |
| --- | --- |
| `x3_xglFontQueueFlaggedRow` (`src/main/xglFontDraw.c`) | The key guide at the foot of the menus, the help line (`%button5` of a system message), the boost gauge, the icons of the database texts |
| `x3_buttonPictureDraw` (`src/main/windowFrame.c`) | The tags of the talk windows and of every other text of the text step: `<○>`, `<×>`, `<△>`, `<□>`, `<L1>`, `<L2>`, `<R1>`, `<R2>`. The pause text of an event is one of them |

`x3_picture_uploaded_image` (`port/x3_picture.c`) notes the atlas with `x3_symbols_note`, and `x3_draw_primitives` (`port/x3_draw.c`) asks `x3_symbols_sprite_image` for each sprite. A sprite that shows a button cell takes its texels from a copy of the atlas in which the cells are painted again, at the same size and in the same places, so no texture coordinate changes. The copy is made the first time a sprite needs it.

- A round button is filled in again from the pixels beside its symbol in each row, and the letter is drawn in the symbol's colours. The symbol is the largest group of pixels whose hue differs from the button's face, so the light and the shade on the rim stay. The letters are small masks in the code with strokes of two texels, as the symbols have. B takes the colours of the circle, A those of the triangle (green), X those of the cross (blue) and Y a yellow mixed from the circle and the triangle.
- A plate has its letters engraved: dark, two texels wide, with a light edge on their right and under them. The plate shades from left to right, so the place of the digit is filled row by row from the columns on both sides of it. The second letter (B or T) is drawn in the darkest colour of the digit, with the light of the plate's own letters beside and under it.

The copy is a twin of its own for the texture replacement: the path of the atlas with `#xbox` after it ([texture replacement](../base/texture-replacement.md)). A mod replaces the Xbox buttons in `textures/mnu/us/window0.xtx#xbox/NN.png` and the console's in `textures/mnu/us/window0.xtx/NN.png`.

### Pictures that are never drawn

`mnu\ctrl.xtx` holds a picture of the controller for a screen that explains the controls (`x3_controllerScreenDraw`, `src/main/controllerScreen.c`). Nothing in the game calls that screen, so the picture is left as it is.

## Font symbols

The font has glyphs for the circle, the cross, the square and the triangle. Most texts never draw them for a button, because the text step turns a tag into a picture. A text that goes to the font as it is can still name a button with one: between angle brackets, between parentheses (HaKox Edit Mode labels such as "Gimmick (○)"), or before the word "button" ("Press the □ button" of the synopsis). `x3_symbols_font_button` tells such a symbol from a mark. A symbol that stands alone stays as it is: the circle, the triangle and the cross of the attribute tables of the database (weak, strong, nullify) are marks.

`x3_xglFontFlushCore` (`src/main/xgl_font.c`) asks for each character of two bytes, and `x3_xglFontFlushSub` then draws the glyph from a small picture of its own instead of the font's sheet. `x3_symbols_font_sheet` makes that picture from the font's bytes and its four colours: the ring of the circle with the letter of the Xbox button inside, at the font's highest level. The ring stands where the circle does. A symbol that stands further right in its cell, as the triangle, has the ring moved under its own middle, so the glyph sits where the symbol sat. The width of the glyph and the advance of the text are those of the symbol. The picture is uploaded as a twin (`mnu\us\font1.bin#xbox`) via `zr_image_update_twin`, so `--dump-textures` and PNG texture replacement work on the Xbox font glyphs, and it is made again when the font or its colours change.

## Words

The texts also name the buttons in words. The pairs of words are the game text entry `button_symbols_xbox_words` of `games/x3/text/main.en.txt`, a list of `from=to` separated by `|`, so that a translation of the game's texts gives its own pairs. A pair matches whole words only, with the case as written. A `to` is never longer than its `from`, so a text never grows. A tag between angle brackets is kept as it is, because the code that draws the talk texts reads the names of the tags.

The words change as the text is drawn, never where it is measured, wrapped or revealed:

- The font module (`x3_xglFontPrintSub`, `x3_xglFontPrintDirectCore`) rewrites the text it has just queued, between its commands. The help lines and the labels of the menus go this way.
- The text step (`x3_stepStateDrawText`, `x3_stepStateLayoutText`, `src/main/textStep.c`) draws the window's text from a copy made by `x3_symbols_words_shown`, which also says how much of the copy shows as much as the reveal has reached. A word shown in part is shown in the same part. The talk windows, the balloons and the messages of the events go this way.

A name that a wrapped text split over two lines keeps a line break in its place, in the form the text wrote it: the character, or the escape of two characters (a backslash and an n) of the talk texts.

A shorter text is drawn shorter. A window keeps the size the game gave it from the original text, and a button picture keeps the place the game measured for it. A picture would so stand apart from its text on a line where a word that changes comes before a tag. The texts of the two discs have two such lines ("R3 button + `<L1><L2>`" and "R3 button + `<R1><R2>`"), both in the puzzle game.

## The puzzle game

The HaKox puzzle game of overlay 4 writes the four button symbols on its gimmick blocks (`mg1\com\ModelExt\gimic01.txy#0` to `gimic04.txy#0`), and Xbox symbols stay enabled in overlay 4 alongside the rest of the game. When the Xbox set is active, `x3_symbols_model_set` builds painted copies of those four model texture sets with `x3_symbols_paint_block`, replacing each console symbol with its anti-aliased Xbox letter (`Y` on `gimic01`, `B` on `gimic02`, `A` on `gimic03`, `X` on `gimic04`) in the block's own original tile colours while preserving the outer border, the dark inner frame and the bright bottom orientation notch untouched. `x3_models.c` caches the painted set beside the original in each texture-set slot and picks between them live through `x3_symbols_xbox`, so switching between the console and Xbox sets updates the blocks on the next frame.

Each painted block set is named with `#xbox` for texture replacement (`mg1\com\ModelExt\gimic01.txy#0#xbox` to `gimic04.txy#0#xbox`), so a mod can replace the Xbox block faces apart from the original ones under `textures/mg1/com/ModelExt/gimic01.txy#0#xbox/00.png`.

## Checks

`tests/test_x3_symbols.c` checks the pairs of the text table on lines of the game's texts (whole words only, tags kept, a text never longer, a name split by a line break in both forms, including `SELECT menu`), the part of a rewritten text that shows during a reveal, the rule that tells a button from a mark (angle brackets, parentheses and the word "button"), the four glyphs made from a synthetic font (the ring, the letter inside, the ring under the triangle's middle), the painting of a synthetic atlas (the four round buttons and the digits of the four plates change and nothing outside them does), and the painting of all four synthetic HaKox block tiles (outer pixels, inner frame and bottom orientation notch untouched, original tile colours preserved, and four distinct letters). With a font file of the game as its second argument the test prints the four glyphs.

Step runs show both sets on screen (`out/x3/shots/sym2/cmp.png` for the key guide and the help line of the options page, `out/x3/shots/pause2/cmp.png` for the pause text of an event).
