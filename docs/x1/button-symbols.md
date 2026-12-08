# Button symbols

Episode I shows the buttons of the console's controller in three ways: as shapes of its font inside texts, as pictures of its window textures and of the battle's status sheet, and as words in texts (L1, START, Left Analog Stick). The setting `input.button_symbols` of the program ([running the program](../guide/running.md)) chooses between the console's set, which the game draws as the original did, and the Xbox set, which shows the Xbox buttons in the same places by position. The base's input module answers which set to show at each moment (`zi_button_symbols`, [input](../base/input.md)).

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

A shape in a colour takes the colour of its Xbox button: A green, B red, X blue, Y yellow. The new colour keeps the brightness and saturation the original gave the shape at that place, so the save question, the card game and the card game's help each keep their own shades. A shape drawn in one colour, as the dim row of the battle's key guide is, keeps that colour.

The choice is read each time something is drawn, so it can change from one frame to the next, as the player picks up another device. It changes nothing the game keeps or decides: the bytes of the texts, their wrapping, the logic, the timing, the saves and the input recordings are the same with either set. With the console's set every frame is the frame of the original drawing.

## Texts

The font module (`games/x1/src/main/xgl_font.c`) passes every text it prints or measures through `x1_buttons_text` (`games/x1/port/x1_buttons.c`), with the arguments of its `%s` formats. With the console's set it returns the text as it is. With the Xbox set it returns a rewritten copy:

- A face button shape becomes a glyph of the Xbox set when it names a button: when a colour code is just before it, when the word before it is "press" or "the", when the word "Button" or "Buttons" follows it (after other button names joined by "/", ",", "&", "and" or "or"), or when it is one of a run of two or more different shapes. The game also writes the shapes as names left out of a line ("I'm ○○○.") and as the mark of a quantity, and those stay.
- The colour code before a converted shape gets the Xbox colour, made from the highest and lowest of its three values.
- The full-width X that one line writes for the cross becomes A when "Button" follows it.
- L1 to R3 become LB, RB, LT, RT, LS and RS when they name a button: when "Button" follows them or they end a text.
- SELECT becomes BACK, in the same case, when "Button" follows it.
- "Analog " goes before "Stick" or "Sticks", and "Directional Button" or "Directional Buttons" becomes "Directional Pad".

The message windows store the English letters of a text as two-byte codes of the font (`ascii2euc` in `xgl_font.c`), and they print a line while they type it. The rules read those codes as the letters, digits, spaces and signs they stand for, and write a new name in the same form. A line that ends inside "Button", or inside a list of names, counts as followed by the word, so a name does not change from the console's to the Xbox one while its line is typed.

The rewrite never makes a text longer. Each text is drawn with the widths of the rewritten text, so a shorter line is drawn shorter. A message window keeps the size the game gave it from the original text. Where a window centres its lines by the widths it stored (`ew_sprt_set_cursor_uv.c`) and puts the cursor at the end of a line (`twsys_init.c`), `x1_xglFontButtonsWidthChange` gives the difference between the shown and the stored text, so a shortened line stays centred and the cursor follows its end. With the console's set the difference is 0.

The Xbox glyphs are four codes of the font's shape row that the character set leaves unassigned (`X1_BUTTONS_GLYPH_FIRST`). They are drawn by code into one small image of the font's cell size: a ring like the font's circle with the letter inside, with the four coverage levels of the font's sheets, so that the font's outline, shading and colour codes treat them as they treat the shapes. The font module draws them from that image as if it were one more sheet.

A translation keeps the same rules. The rules look for the English words, so a translated "Button" is not recognised, and the shoulder words, SELECT and the stick in such a text stay as the translation wrote them. A shape behind a colour code, after "press" or "the", or in a run of shapes is converted in any language ([translations](translations.md)).

## Pictures

The buttons that are pictures are sprites of three texture sets. With the Xbox set, the drawing code asks `x1_battle_ui_buttons` (`games/x1/port/x1_battle_ui.c`) for the image of each sprite: `print_sprite` of the print module (`games/x1/src/main/end_print.c`) and `menuSprite` of the battle interface (`games/x1/src/ov01/menu.c`). When the sprite reads a part that shows buttons, it is drawn from a copy of the picture with the Xbox buttons painted in. Every other sprite, and every sprite with the console's set, is drawn from the picture itself.

| Set | Picture | What is painted |
| --- | --- | --- |
| `data\endou\cfwin.xtx`, `data\endou\menu01.xtx` | palette block 0x378 | The four face buttons of the windows (print module `pad_uv` 0 to 3): the save and load screens, the settlement, the character pages, the icons of the texts (icon codes 0 to 3) |
| `data\endou\cfwin.xtx`, `data\endou\menu01.xtx` | palette block 0x378 | The dim row under them, which a text's icon shows when its colour code is not white (`e_message.c` sets the sprite's row), as the sort hint of the items page does |
| `data\endou\menu01.xtx` | palette block 0x378 | The tabs R1, L1, R2 and L2 of the menu pages (`others_uv` 16, 18, 20 and 22) |
| `data\endou\menu01.xtx` | palette block 0x37C | The text icons R1, L1, R2 and L2 (`pad2_uv` 12, 13, 18 and 19), shown in texts by the icon code 30 |
| `data\endou\menu01.xtx` | palette block 0x37C | The dim text icons R1, L1, R2 and L2 (`pad2_uv` 14, 15, 20 and 21), and SLCT and its dim icon (`pad2_uv` 0 and 6), which become BACK. STRT is the Xbox name already |
| `data\endou\cfwin.xtx` | palette block 0x35C | The four face buttons of `btl_msg_uv2`, shown in texts by the icon codes 27 to 30 |
| `data\yamamoto\stat\stat.xtx` | every palette, block 0 | The key guide of the battle menus, bright and dim, and L1 and R1 of the boost line under it. Its letters stand where the shapes stood and are drawn in lines as broad as theirs, and those of the bright row all take the strongest colour of the row, with the blue X made paler against the blue button |
| `data\tanaka\help_all.xtx` | palette block 0x1FC | The round circle and cross buttons of the casino's help pages (`mini_g.c` `SlHelpMode`, `NgHelpMode`) |
| `data\nisimori\help.npr`, member at 6368064 | palette block 0x83 | The names L1, L2, R1, R2, L3, R3 and "Left Analog Stick", "Right Analog Stick" of the A.G.W.S. battle's controller page |
| `data\nisimori\help.npr`, member at 9550656 | palette block 0x558 | The face buttons of the controller drawn on that page |
| `data\carddata\help\help2.xtx`, `data\carddata\tuto\Tutorial.xtx` | palette block 0x90 | The card game's button pictures, the same in both sets: the four face buttons, L1, R1 and SELECT, under the help pages and on the bar of the tutorial |
| `data\carddata\deckmake\deck_gra.bin`, set 0 | palette block 0x260 | The card game's deck screen and card list: the side labels L1, R1, L2 and R2, the four square face buttons and SELECT of HELP. START of EXIT stays, as it is the Xbox name |
| `data\tanaka\dataviewer.xtx` | palette block 0x3F4 | The triangle of ZOOM and the cross of EXIT of the casino's data viewer |
| `data\nisimori\select.bxx`, member at 6256 | palette block 0x718 | The circle and the cross of OK, Confirm and Cancel in the A.G.W.S. battle's weapon screens, a picture each |

The copy is made by `x1_buttons_paint` from the picture's own pixels the first time a button of it is drawn, and kept with the picture. The pictures reach the screen in four ways, and each asks for the copy where it takes the picture:

- the sprites of the print module and the battle interface, through `x1_battle_ui_buttons`,
- the casino's sprites, through `x1_texture_set_buttons` (`games/x1/port/x1_battle_ui.c`),
- the picture archives of the A.G.W.S. battle, in `x1_bxx_picture_image` (`games/x1/port/x1_bxx_pictures.c`),
- the models of the card game, which draw the images of their texture sets themselves. `games/x1/port/x1_nml.c` paints the pictures of an open set once and, at each frame flip, gives the set's images the painted pixels while the Xbox set is chosen and the twin's pixels again when the console's set is chosen.

- **Face buttons.** The four cells of a row show one button with four shapes. The bare button is what the four cells agree on: a texel of a shape takes the same texel of a cell whose shape does not cover it, and a texel that every shape covers takes the mean of its neighbours. The letter is drawn over the bare button with lines about 1.7 texels wide, in the colour of the shape it replaces turned to the hue of the Xbox button.
- **Dark shapes of one colour.** In the dim row the four dark shapes overlap where their corners meet, so the cells cannot tell the shapes apart there. The bare button is the brightest of the four cells at each texel, a texel that all four keep dark near the letter takes the mean of the brighter texels around it, and the letter is drawn in the dark colour of the shapes.
- **Face buttons placed one by one.** The help pages place their buttons apart, on backgrounds that differ. The same rule takes the bare button from the cells of the other buttons, inside a circle around each cell's centre only. Cells of one button are not compared with each other.
- **Light shapes on buttons shaded each its own way.** On the deck screen, the data viewer and the A.G.W.S. weapon screens every button has a shading of its own, or stands alone in its picture. A shape is a texel with some colour that is brighter than the middle brightness of its cell by more than a set difference, or more coloured than that, as the grey rim of the button is neither. Each shape, grown by one texel for its soft edge, is filled from the opaque texels of its own cell around it, along its row and its column, each end weighed by its nearness, and then smoothed. A button alone in its picture takes the colour of its Xbox button.
- **Shoulder names.** The digit of the name becomes the plate around it, each row filled between the nearest texels of the plate on either side, and the letter B, T or S is drawn in the digit's place in the colour of the digit's core, with an outline in the colour of the digit's outline, its strokes as wide as those of the letters beside it. Names written on a clear layer (the A.G.W.S. page) have no outline, and only the digit's texels are cleared. Where the letters beside it have soft edges or a lettering of their own (the A.G.W.S. page, the card game's L1 and R1 plates, the side labels of the deck screen), the letter is drawn from a small template made in that lettering, the share of the letter at each texel, with the stroke and corners of the page's own letters. The side labels of the deck screen drop a shadow down and left, which the letter drops too.
- **Names written in full.** SLCT and SELECT become BACK in letters of the same height and stroke, at the same centre. On the deck screen the letters lie on a shaded plate: the box is filled row by row from the plate on either side, and the row under the letters takes their soft edge.
- **A word taken out.** "Analog " is cut out of "Left Analog Stick" and "Right Analog Stick", and the two sides close up around the same centre.

Each part is checked before it is painted: the shapes must differ from each other, the digit or the word must be found where the table expects it, and the gaps around a word to take out must be clear. A part that fails is left as it is. The painted copy is drawn at the same size as the picture, so it follows the internal resolution as the picture does.

### Texture replacement

The painted copy is a twin of its own ([texture replacement](../base/texture-replacement.md)): the path of the picture it is made from with `#xbox` after it, and the picture's index. A mod that replaces the console's picture does not touch the Xbox copy, so the console's buttons of the mod are not shown with the Xbox set, and a mod replaces the Xbox copy apart with `textures/<path as folders>#xbox/NN.png`, for instance `textures/data/endou/menu01.xtx#xbox/02.png`. The glyph image of the font is the twin `<font path>#xbox`, index 0, window "button glyphs". `--dump-textures` writes the copies that a run draws beside the pictures, with these names.

## What is not changed

| Place | Why |
| --- | --- |
| The controller drawn on the card game's help page on its controls (`data\carddata\help\help5.xtx`, image 12) | Its face buttons are about 10 texels across. The shapes' fills stay behind the letters, and letters of 5 texels cannot be read, so the page keeps the console's shapes |
| The shape of the controllers drawn on the help pages | They are drawings of the console's controller. Only the buttons and their names on them are changed |
| The sentences of the card game's tutorial pages that name buttons: "Press the SELECT Button" (`data\carddata\tuto\Tu_001.xtx` and `Tu_046.xtx`) and "pressing the △ Button" (`Tu_012.xtx`, `Tu_013.xtx` and `Tu_020.xtx`) | The words are part of the page pictures, in a proportional lettering with soft edges. BACK needs letters that these pages do not hold, and the line would have to be laid out again |
| The A.G.W.S. weapon slots L, R and L+R (`data\nisimori\select.bxx`, member at 6256) | They name the robot's left and right weapons as well as the buttons that fire them |
| SELECT under the direction buttons of the casino's data viewer | It names what the direction buttons do (select a picture), not the button |
| The shapes of the battle's 10 by 18 font | The battle prints only names and attributes with that font (`x1_menuFontPut`), and none holds a shape. The ether descriptions that name buttons ("Press △ at AP6") are printed by the main menu's ether page through the font module, which converts them |

## Where the code is

| File | What it holds |
| --- | --- |
| `games/x1/port/x1_buttons.c`, `games/x1/include/x1_buttons.h` | The text rewrite, the glyphs and the painting of the pictures |
| `games/x1/port/x1_battle_ui.c` | `x1_battle_ui_buttons` and `x1_texture_set_buttons`: the painted copy of a picture, made at its first use |
| `games/x1/port/x1_bxx_pictures.c`, `games/x1/port/x1_nml.c` | The painted copies of the A.G.W.S. pictures and of the pictures of the models' texture sets |
| `games/x1/src/ov11/mini_g.c` | The casino's sprites drawn from the painted copy |
| `games/x1/src/main/ew_sprt_set_cursor_uv.c`, `games/x1/src/main/twsys_init.c` | The centring and the cursor of the message windows by the shown text |
| `games/x1/src/main/xgl_font.c` | The rewrite of the texts it prints and measures, and the glyph image as a fifth sheet |
| `games/x1/src/main/end_print.c`, `games/x1/src/ov01/menu.c` | The sprites drawn from the painted copy |

## How it is checked

`tests/test_x1_buttons.c` checks the rewrite of the texts (each rule, the texts that must stay, texts stored as two-byte codes, lines cut off while they are typed, the console's set), the glyph cells and their coverage levels, and the painting of a synthetic row of face buttons: which sprites read a painted part (also for a part that names two files), the colours of the letters, a row of one colour, and pictures that are not painted. The headless runs of the menus, the minigames (with the card game's deck screen and tutorial, the casino's data viewer and the A.G.W.S. weapon screens), the save question and a battle give the same frames as the program before the change with the console's set, and show the Xbox set with `--set input.button_symbols=xbox` ([automated runs](automated-runs.md)).

## Pause screens that stand as a picture

The pause screen of an event or a movie is drawn when it opens and then stands as a picture while the game waits. The picture under it is kept in a capture slot when it opens (`x1_GamePauseDispKeep`). When the set of symbols changes while the screen stands, the kept picture is drawn back and the screen is drawn again over it, on two frames as when it opened (`x1_GamePauseDispFollow`).
