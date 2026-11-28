# Script listings

The scripts of the games are compiled code: Episode I's are class files of the Java virtual machine's format in script volumes, Episode II's are images of a script machine of its own with their texts in message libraries. A mod that changes what a scene says or does needs them in a form a person can read and edit, and a way back to the bytes the game loads. Each game's modding hooks give that form: `export_forms` writes a listing of a script as text, `import_forms` assembles an edited listing back into the file ([the game module interface](game-module.md#the-modding-hooks), [mods](mods.md#the-generated-layer)). A listing's name says no kind of the layout of a mod, so `zmod extract --raw` writes the listings below `files/`, as `files/<path>.edit/<listing>.txt` (the key `<path>.edit\<listing>.txt`), and a mod that holds an edited listing at the same place changes the script when its generated layer is built ([modding](../guide/modding.md)).

The listings follow three rules in both games:

- **Nothing is written as an offset.** Code positions are labels, constants are written by their value (a text in quotes, a number, a class and method by name), engine calls by their owner and method. The assembler computes every offset, size, table and padding again, so instructions, methods, texts and entries can be added anywhere.
- **An unedited listing gives the same bytes.** Where the file holds an order the values alone do not give (the constant pool of a class, the order of the engine calls of an image), the listing keeps it, and the assembler builds the file in the layout the game's own files have. The tests export every script of both games and assemble it back byte for byte.
- **A listing is checked before a byte is written.** An unknown instruction or directive, an operand out of range, a jump to a label that does not exist, a call of a method no class has, a stack that runs short and code that runs past its end are refused with the line of the listing. A mod with a refused listing is built without it, and `zmod check` reports the lines.

The game-specific parts are described with each game's machine: [Episode I](../x1/script-machine.md#listings-of-the-classes), [Episode II](../x2/script-machine.md#listings-of-images-and-libraries). This page describes the class listing, which is shared code of the engine (`engine/include/engine/zgc_class_text.h`), and the text syntax both listings use.

[← Back to the index](README.md)

## Text syntax

A listing is a UTF-8 text file with one item per line. Blank lines are free. A word that starts with `;` starts a comment that runs to the end of the line; a `;` inside a word, as in the descriptor `Lxeno/Chr;`, is part of the word. Texts stand in double quotes with these escapes, and every other byte stands as it is:

| Escape | Byte |
| --- | --- |
| `\n`, `\t`, `\r` | new line, tab, carriage return |
| `\"`, `\\` | a quote, a backslash |
| `\xHH` | the byte HH, always two hex digits |

The listings write every byte below 0x20 or from 0x7f as `\xHH`, so a text in the games' own encodings (EUC-JP in Episode I's debug texts, the control bytes of Episode II's message windows) passes through any editor unchanged. A label is letters, digits and `_`, starting with a letter or `_`, and is defined by a line `NAME:`. The listings name positions without a name `L` and the position (`L240`).

## The class listing

`zgc::class_to_text` writes a class file as a listing and `zgc::class_from_text` assembles one. A game gives its dialect (`ClassDialect`): whether the texts of its pool end with a counted zero byte, whether sipush pushes its operand without its sign, and whether the assembler refuses the instructions its machine does not run.

```text
; Episode I script class from data\scene\EXAMPLE.evt, entry 0 (. EXAMPLE.class)

.class super EXAMPLE
.version 45 3
.super xeno/Stage
.source "EXAMPLE.java"

.field private [Ljava/lang/String; message

.method init()V
    .limit stack 3
    .limit locals 1
    .line 12
    aload_0
    iconst_1
    anewarray java/lang/String
    dup
    iconst_0
    ldc "A text of the scene"
    aastore
    putfield EXAMPLE.message [Ljava/lang/String;
    .line 13
    aload_0
    getfield EXAMPLE.message [Ljava/lang/String;
    ifnull L30
    aload_0
    invokevirtual EXAMPLE.show()V
L30:
    return
.end method

.pool
    #1 Class #20
    ...
.end pool
```

| Line | Meaning |
| --- | --- |
| `.class FLAGS NAME` | The class: its access flags (`public`, `final`, `super`, `interface`, `abstract`, or a hex number for other bits) and its name |
| `.version MAJOR MINOR` | The version of the class file |
| `.super NAME` | The super class, `-` for none |
| `.implements NAME` | An interface, one line each |
| `.source "FILE"` | The SourceFile attribute |
| `.inner INNER OUTER NAME FLAGS` | An entry of the InnerClasses attribute, `-` for an index of 0; `.inner none` for the attribute without entries |
| `.field FLAGS DESCRIPTOR NAME [= VALUE] [synthetic]` | A field, with its ConstantValue and Synthetic attributes in the order they are stored |
| `.method FLAGS NAME(ARGUMENTS)RESULT` ... `.end method` | A method. One without code (`native`, `abstract`) has nothing between the two lines |
| `.limit stack N`, `.limit locals N` | The sizes of the method's frame. The assembler raises each to what the code needs, so a listing may give 0 |
| `.line N` | An entry of the line number table at the next instruction; `.lines` alone for a table without entries |
| `.allow unrun` | Lets the method hold instructions the game's machine does not run (written where the game's own classes have them) |
| `.pool` ... `.end pool` | The constant pool as it is stored, `#N KIND VALUE` |
| `.stub HEX` | A class file whose pool is empty, kept as its bytes: the games' volumes hold a few in place of classes |

An instruction is its mnemonic and its operands:

| Operand | Written as | Examples |
| --- | --- | --- |
| A local, a number | the number | `iload 4`, `bipush -3`, `iinc 2 -1` |
| A branch | a label | `ifeq L120`, `goto L8` |
| A constant for ldc | a text, `int N`, `float X` (`float bits 0xHHHHHHHH` for one without a decimal form), `class NAME` | `ldc "Hello"`, `ldc int 100000`, `ldc float 1.5` |
| A field | `OWNER.NAME DESCRIPTOR` | `getfield EXAMPLE.message [Ljava/lang/String;` |
| A method | `OWNER.NAME(ARGUMENTS)RESULT` | `invokestatic xeno/util/Runtime.jumpEvent(I)V` |
| A class | its name | `new xeno/Light`, `anewarray java/lang/String` |
| An array type | its name | `newarray int` |
| A switch | the cases on the lines below, `KEY: LABEL`, then `default: LABEL` | `tableswitch` |

A text constant whose bytes have no counted zero, in a game whose texts have one, is written `raw "..."`.

### The pool

The code says which constant each instruction uses, by its value. The assembler looks the value up in the pool: the first entry that holds it, or a new entry at the end of the pool, with the texts, classes and name-and-type entries it needs. The pool section only keeps the order of the stored pool, so that an unedited listing finds every constant where it was; edits belong in the code above it. When the stored pool holds a value twice, the listing writes `#N` before the value of an instruction that uses the second entry, and an edited value after a `#N` that no longer matches that entry is looked up as any other. A listing without a pool section gets a pool of its own, in the order the class uses its constants.

Editing the text of an `ldc` changes that instruction only: other instructions that load the same text keep the old constant. An `ldc` whose constant lands past entry 255 is written as `ldc_w`. Constants no instruction uses any more stay in the pool; the game does not mind them.

### Checks

Before it writes a class, the assembler checks:

- every mnemonic, operand range, label, constant and descriptor;
- that no label is defined twice and every branch target is an instruction;
- the stack along every path of each method: an instruction that takes more slots than the stack holds, a branch target reached with two different depths, and code that runs past its last instruction are refused. The stack size of the method becomes the deepest point if that is above `.limit stack`, and the locals size covers every local the code uses and the arguments;
- with a finder (`ClassFinder`), that each method and field the code uses exists in its class or one of its super classes, among the classes the game loads with the script.

## How it is checked

`test_script_forms` (`tests/test_script_forms.cpp`) runs on the user's converted data of both games, and exits with 77 without it. It exports every script volume of Episode I (569 volumes, 3,211 class listings) and every script image and message library of Episode II (465 images, 465 libraries), imports each unedited listing and requires the same bytes. It edits a text and adds a method and instructions in a place of each game, assembles them and reads the new file back, and writes the mods that the game runs below. It also feeds listings with an unknown instruction, a jump to a missing label, a call of a missing method, a stack that runs short and code that runs past its end, and requires each to be refused with a line number. A step run of each game with the test's mod shows the edited text in the game's own message window: `scene=cf2510` in Episode I, where the stage's `init` starts a new method that shows an edited message, and `scene=1010` in Episode II, where added instructions show an edited entry of the place's library.
