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

The rewrite never makes a text longer. Each text is drawn with the widths of the rewritten text, so a shorter line is drawn shorter. A message window keeps the size the game gave it from the original text, so a line centred in a window by the game's stored widths is a few pixels left of the centre when it was shortened.

The Xbox glyphs are four codes of the font's shape row that the character set leaves unassigned (`X1_BUTTONS_GLYPH_FIRST`). They are drawn by code into one small image of the font's cell size: a ring like the font's circle with the letter inside, with the four coverage levels of the font's sheets, so that the font's outline, shading and colour codes treat them as they treat the shapes. The font module draws them from that image as if it were one more sheet.

A translation keeps the same rules. The rules look for the English words, so a translated "Button" is not recognised, and the shoulder words, SELECT and the stick in such a text stay as the translation wrote them. A shape behind a colour code, after "press" or "the", or in a run of shapes is converted in any language ([translations](translations.md)).

## Pictures

The buttons that are pictures are sprites of three texture sets. With the Xbox set, the drawing code asks `x1_battle_ui_buttons` (`games/x1/port/x1_battle_ui.c`) for the image of each sprite: `print_sprite` of the print module (`games/x1/src/main/end_print.c`) and `menuSprite` of the battle interface (`games/x1/src/ov01/menu.c`). When the sprite reads a part that shows buttons, it is drawn from a copy of the picture with the Xbox buttons painted in. Every other sprite, and every sprite with the console's set, is drawn from the picture itself.

| Set | Picture | What is painted |
| --- | --- | --- |
| `data\endou\cfwin.xtx`, `data\endou\menu01.xtx` | palette block 0x378 | The four face buttons of the windows (print module `pad_uv` 0 to 3): the save and load screens, the settlement, the character pages |
| `data\endou\menu01.xtx` | palette block 0x378 | The tabs R1, L1, R2 and L2 of the menu pages (`others_uv` 16, 18, 20 and 22) |
| `data\endou\menu01.xtx` | palette block 0x37C | The text icons R1, L1, R2 and L2 (`pad2_uv` 12, 13, 18 and 19), shown in texts by the icon code 30 |
| `data\yamamoto\stat\stat.xtx` | every palette, block 0 | The key guide of the battle menus, bright and dim, and L1 and R1 of the boost line under it |

The copy is made by `x1_buttons_paint` from the picture's own pixels the first time a button of it is drawn, and kept with the picture.

- **Face buttons.** The four cells of a row show one button with four shapes. The bare button is what the four cells agree on: a texel of a shape takes the same texel of a cell whose shape does not cover it, and a texel that every shape covers takes the mean of its neighbours. The letter is drawn over the bare button with lines about 1.7 texels wide, in the colour of the shape it replaces turned to the hue of the Xbox button.
- **Shoulder names.** The digit of the name becomes the plate around it, each row filled between the nearest texels of the plate on either side, and the letter B or T is drawn in the digit's place in the colour of the digit's core, with an outline in the colour of the digit's outline, its strokes as wide as those of the letters beside it.

Each part is checked before it is painted: the four shapes must differ from each other, and the digit must be found where the table expects it. A part that fails is left as it is. The painted copy is drawn at the same size as the picture, so it follows the internal resolution as the picture does.

### Texture replacement

The painted copy carries the name of the picture it is made from ([texture replacement](../base/texture-replacement.md)). When a mod replaces that picture, the copy is replaced by the same file, and the mod's buttons are shown with either set. The glyph image of the font is made by code and has no name, so no mod replaces it.

## What is not changed

| Place | Why |
| --- | --- |
| The dim text icons and the SLCT and STRT icons of `data\endou\menu01.xtx` (`pad2_uv` 0, 1, 6, 7, 14, 15, 20, 21) | No English text shows them |
| The window face buttons of `btl_msg_uv2` in `data\endou\cfwin.xtx` | No English text uses their icon codes (27 to 30), and no code draws them |
| The pictures of the help screens of the casino and the card game, and the controller picture of the A.G.W.S. battle game | They are pages of pictures and text drawn as one image, and the words on them are part of the picture |
| The shapes of the battle's 10 by 18 font | The battle prints only names and attributes with that font (`x1_menuFontPut`), and none holds a shape. The ether descriptions that name buttons ("Press △ at AP6") are printed by the main menu's ether page through the font module, which converts them |

## Where the code is

| File | What it holds |
| --- | --- |
| `games/x1/port/x1_buttons.c`, `games/x1/include/x1_buttons.h` | The text rewrite, the glyphs and the painting of the pictures |
| `games/x1/port/x1_battle_ui.c` | `x1_battle_ui_buttons`: the painted copy of a picture, made at its first use |
| `games/x1/src/main/xgl_font.c` | The rewrite of the texts it prints and measures, and the glyph image as a fifth sheet |
| `games/x1/src/main/end_print.c`, `games/x1/src/ov01/menu.c` | The sprites drawn from the painted copy |

## How it is checked

`tests/test_x1_buttons.c` checks the rewrite of the texts (each rule, the texts that must stay, the console's set), the glyph cells and their coverage levels, and the painting of a synthetic row of face buttons: which sprites read a painted part, the colours of the letters, a row of one colour, and pictures that are not painted. The headless runs of the menus, the minigames, the save question and a battle give the same frames as the program before the change with the console's set, and show the Xbox set with `--set input.button_symbols=xbox` ([automated runs](automated-runs.md)).
