# Button symbols

Episode II shows the buttons of the console's controller in three ways: as symbols of its font inside texts, as pictures of its texture sets (the battle's command icons, the round buttons of the windows and menus, the controller screen) and as words in texts (L1, the left analog stick). The setting `input.button_symbols` of the program ([running the program](../guide/running.md)) chooses between the console's set, which the game draws as the original did, and the Xbox set, which shows the Xbox buttons in the same places by position. The base's input module answers which set to show at each moment (`zi_button_symbols`, [input](../base/input.md)). The code is `games/x2/port/x2_symbols.c` with its header `games/x2/include/x2_symbols.h`.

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

A symbol in a colour takes the colour of its Xbox button: A green, B red, X blue, Y yellow, in the shading the original gave the symbol at that place. A symbol in one colour stays in that colour.

The choice is read each time something is drawn, so it can change from one frame to the next, as the player picks up another device. It changes nothing the game keeps or decides: the bytes of the texts, their widths and wrapping, the reveal of a message, the logic, the timing, the saves and the input recordings are the same with either set. With the console's set every frame is the frame of the original drawing.

## Font symbols

The font has glyphs for the circle, the cross, the square and the triangle. The texts that name a button with one of them colour it: `{0c 80 20 20}` before a circle, `{0c 20 20 80}` before a cross, `{0c 20 80 20}` before a triangle. A symbol drawn in the plain grey of the text is a mark and stays: the cross of a quantity (`acquired_count_lead`, "Stock" of the main menu) is one.

With the Xbox set, `x2_xglFontFlushSub` (`games/x2/src/main/xgl_font.c`) asks `x2_symbols_font_glyph` whether the glyph it draws is one of the four, and `x2_symbols_font_names_button` whether its colour names a button. Such a glyph is drawn from a copy of the font sheet (`x2_symbols_font_image`) in which the four cells hold the circle's ring with the letter of the Xbox button inside, made by `x2_symbols_paint_font` from the sheet's own coverage levels. The font's outline and shading treat the copy as they treat the sheet. The cells of the proportional text, 18 rows lower, are painted the same way. The colour of the glyph goes through `x2_symbols_font_color`: the blue of the cross becomes the green of A, the green of the triangle the yellow of Y, and the red of the circle stays the red of B.

## Pictures

The buttons that are pictures are sprites of five texture sets. The places that make an image of a texture set note it with `x2_symbols_note` (`x2_picture_uploaded_image` in `games/x2/port/x2_picture.c`, `fontObjGlyphImage` in `games/x2/src/main/font_obj.c`). The two sprite paths, `x2_draw_primitives` (`games/x2/port/x2_draw.c`) and `x2_grPutSpr` of the battle (`games/x2/src/ov01/gr_gp_init.c`), ask `x2_symbols_sprite_image` for each sprite. When the sprite reads a cell that shows a button, it is drawn from a copy of the picture with the Xbox buttons painted in. Every other sprite, and every sprite with the console's set, is drawn from the picture itself.

| Set | What is painted | How |
| --- | --- | --- |
| `stat.xtx`, palette 0x328 | The command icons of the battle, the coloured row and the grey row | Tiles: each row of a tile has one colour, read beside its frame. The letter is drawn in the colours of the symbol it replaces |
| `omiya\botan.xtx` | The round buttons of the talk windows and the lists, and the R3 plate | Discs: the button is filled in again from the pixels beside the symbol in each row, and the letter is drawn in the symbol's colours. The symbol is the largest group of pixels whose hue differs from the button's face, so the light and the shade on the rim stay as they are, and the letter stands at the height of the button's middle |
| `font.xtx`, palettes 0x340 to 0x34C | The round buttons of the menus, large and small, each drawn with the palette of its colour | Discs, with the colours of each letter taken from the palette of the symbol it stands for |
| `ctrl01.xtx` | The controller screen: the four white buttons, the L1, R1, L2 and R2 plates, the labels | The letters are cut out of the white buttons as the symbols were, and the screen's tint of each button turns to the hue of its Xbox button. The digits of the plates become B and T. The labels are rewritten from letters the picture has: "LT / RT button", "LB / RB button", "BACK button", "Left stick", "Right stick". "BACK" is in capitals as "SELECT" was, with the B of "Back", the A of "START", the C of "SELECT" and a K drawn in the style of the label's letters, which the picture lacks |
| `ctrl_pic.xtx`, palette 0x28C | The face buttons of the controller drawn on the controller screen | Discs |

The letters of the Xbox set are drawn by code from small masks in three weights, so no image file is read. The colours of a letter come from the symbol of the same place on the controller: B takes those of the circle, A those of the triangle (green), X those of the cross (blue), and Y a yellow mixed from the circle and the triangle. A symbol drawn with another palette is read with that palette through `zgs_texture_set_pixels` (`engine/include/engine/zgs_texture_set.h`). The copy is made from the picture's own pixels the first time a button of it is drawn, and forgotten when the set is released. It has the size of the picture, so it follows the internal resolution as the picture does.

### Parts of stat.xtx that are never drawn

`stat.xtx` holds four more pictures of buttons: an "R1 BOOST" label in the fourth cell of the row of the target cursor's labels, an R2 plate below the arrow of the step icons, a set of small round symbols and an R3 plate beside the SC mark. They are left as they are, because no code of the game draws them. Every sprite of `stat.xtx` goes through the four drawing functions of `games/x2/src/ov01/menu_panel.c` (`x2_menuStatSprite`, `x2_menuStatSprite2` and their RGB forms), and the places that call them take their cells from fixed tables: the target cursor takes only the first three label cells (FRONT, SELECT, BACK, `objDispCurSubEn` of `battle_init.c`), and the step icons, the arrow, the SC and boost marks, the key guide and the status icons read other windows. A trace of every `stat.xtx` sprite through a whole battle, once with R1 and R2 held and once with the pilot playing it, met none of the four windows. The BACK of the cursor's labels is the back of a unit, not a button, and stays.

### Texture replacement

The copy is a twin of its own: the path of the picture with `#xbox` after it, with the picture's index and window ([texture replacement](../base/texture-replacement.md)). A mod replaces the Xbox buttons in `textures/<path as folders>#xbox/NN.png` and the console's in `textures/<path as folders>/NN.png`, so each set can have its own pictures. The font's copy is the twin of the font's path with `#xbox`, window `font sheet`. `--dump-textures` writes the copies with the other pictures.

## Words

The texts also name the buttons in words: "Press the R1 button", "the left analog stick", "Set analog controller (DUALSHOCK®2) vibration." The pairs of words are the game text entry `button_symbols_xbox_words` of `games/x2/text/main.en.txt`, a list of `from=to` separated by `|`, so that a translation of the game's texts gives its own pairs ([text](text.md)). A pair matches whole words only, with the case as written, and `*` in a `from` stands for any characters up to the one that follows it. A space of a `from` also matches the line break that wrapping put between two of its words ("left analog" at the end of a line and "stick" at the start of the next), and the `to` keeps a line break in its place: before as many of its last words as followed the break, or in place of the space before it. A `to` longer than its `from` is refused, so a text never grows. START is the same on both controllers and has no pair. A name in capitals keeps its capitals: "SELECT button" becomes "BACK button", as on the controller screen.

The words change as the text is drawn, never where it is measured, wrapped or revealed:

- The font module (`x2_xglFontPrintSub`, `x2_xglFontPrintDirectCore`) rewrites the text it has just queued, between its commands (a line break counts as a character there). The help lines of the menus and the options go this way.
- The talk windows (`x2_talkDrawTextBox`, `games/x2/src/main/talk_text_box.c`) draw a copy of the text with `x2_symbols_words_shown`, which also says how much of the copy shows as much as the reveal has reached. A word shown in part is shown in the same part.
- The messages revealed one token at a time (`x2_msgRangeDrawRevealed`, `games/x2/src/main/menu_draw.c`), the battle's tutorial among them, draw a copy too. The counts of the reveal stay those of the original text and are carried over to the copy.

A shorter text is drawn shorter. A window keeps the size the game gave it from the original text. The talk window places its round buttons (the glyph tags of `games/x2/src/main/text_tag.c`) and its page cursor (`x2_talkWindowCursorPos`) by the width of the original text, so with the Xbox set both move left by what the words before them on their line lost (`x2_textBoxXboxNarrowing`, `games/x2/src/main/msg_text_draw.c`). The revealed messages draw their round buttons inline from the copy, so they follow the words already.

No line that the game centres or right-aligns by its width holds a word that changes. The texts with such words are the talk windows and the revealed messages, which start their lines at the left, and the help lines of the menus, which do too. The centred texts (the pause hints, the save questions, the captions, the cut-scene lines, the labels of the main menu) change only symbols of the font, which keep their width, or nothing. The controller screen's labels are pictures and are centred where the old words were.

## Checks

`tests/test_x2_symbols.c` checks the pairs of the text table on sample lines (whole words only, the symbols of two bytes kept, a text never longer), the part of a rewritten text that shows during a reveal, the four symbol glyphs and the colours, the painting of the font's cells, and the painting of a synthetic `botan.xtx`: the four discs change and nothing outside the cells does.

It also checks a name split by a line break, in both places the break can go.

Step runs show the words and the round buttons on screen (`out/x2/shots/button-symbols/`): the save point's talk window of place 1010, the GS Path and Segment File pages of the main menu with their help lines (their entries come with the flags 231 and 232 of the script flag area, `x2.flag` of the [debug tools](debug-tools.md)), and the same talk window and help line with test texts from a mod that hold the words, a name split over two lines and round buttons after shortened words. Step runs of the title, the options, the controller screen, a battle and its result, with `--picture-hashes` and `--state-hash`, give the same picture hash on every frame with the console's set as the program had before the Xbox set existed, and the same game memory with either set.

## The pause screen of a movie

The pause screen of a movie is drawn when it opens and then stands as a picture while the game waits. The picture under it is kept in a capture slot when it opens (`x2_GamePauseDispKeep`). When the set of symbols changes while the screen stands, the kept picture is drawn back and the screen is drawn again over it, on two frames as when it opened (`x2_GamePauseDispFollow`). The pause screen of an event is drawn on every frame and needs none of this.
