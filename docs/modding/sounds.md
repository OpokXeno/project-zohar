# Sounds

The sound effects, the instrument samples of the music and the voices of both games are extracted as WAV files that any sound editor opens, such as Audacity. When the game starts, the program turns an edited WAV file back into the game's own sound format, so the game plays it like its own.

[← Back to Modding](README.md)

## Where a sound goes

A sound lives in `sounds/`, in the folder of the game path of its file:

| File | What it is |
| --- | --- |
| `sounds/<path>/NN.wav` | Sample NN of a sound bank, a file that holds many short sounds |
| `sounds/<path>/sound.wav` | A sound stream: one longer sound, such as a voice line |
| `sounds/<path>/index.txt` | What each sample is, its rate, its loop and what plays it |

Some banks have sub-folders, such as `sounds/<path>/bank1/00.wav`. Keep the folders and names as extracted.

Here is the `index.txt` of an Episode I wave bank:

```text
# data\sound\sed\BOSS004C.SWD: wave bank 18720, 5 samples, 37056 bytes of sample data at 0x70000 in sound memory, room for 64704 bytes
# sample  file  rate  loop (start-end in samples)  name  played by
00  00.wav  22053  none  guno001_48719cu  program 0 (keys 48-127)
01  01.wav  22053  none  enemy_foot_big.  -
```

The first line says how much sound memory the bank may use, which matters when you make sounds longer ([Sound memory](#sound-memory)).

## The rules

- **Format.** Save as WAV. 8, 16, 24 and 32-bit and 32-bit float files are all read.
- **Rate.** Any sample rate works for the samples of banks and for Episode II's streams: the game plays the sound at the speed you hear in your editor. Episode I's voice streams always play at 48000 Hz, and a file at another rate is converted to it.
- **Channels.** A sample of a bank is mono. A stream keeps its channels: one or two in Episode II.
- **No change is no change.** A file saved again without changing its sound gives the game its original data.

## Loops

A looping sound keeps its loop points in the WAV file (its `smpl` chunk, which most sound editors read and write).

- A file saved without loop points keeps the original's loop.
- A file with loop information but no loop plays once.
- A loop of a bank sample has to end at the end of the sample, and its length must be a multiple of 28 samples. When it is not, `zmod check` refuses it and gives the two nearest lengths that work.

## Sound memory

The console kept the samples of a bank in a fixed piece of sound memory, and the game still gives each bank the same room. Longer sounds or a higher rate need more of it. When a bank would not fit, `zmod check` says so:

```text
error: sounds/data/sound/sed/BOSS004C.SWD: data\sound\sed\BOSS004C.SWD: the samples of the bank take 115456 bytes of sound memory, more than the 64704 bytes the game gives the banks at 0x70000: shorten the edited sounds or give them a lower rate
```

Shorten the sounds, or save them at a lower rate.

## An example

To make the first sound of that bank quieter:

1. Extract it: `zmod extract --game x1 my-tree data/sound/sed/BOSS004C.SWD`.
2. Open `my-tree/sounds/data/sound/sed/BOSS004C.SWD/00.wav` in your sound editor, lower its volume and export it as WAV at the same place.
3. Run `zmod diff` and `zmod check` as in [Making your first mod](first-mod.md).

## More detail

[Sound as WAV files](../base/sound-forms.md) describes the codecs, how edits are encoded and every reason an import is refused. [Episode I's sound](../x1/sound.md#sound-as-wav-files) and [Episode II's sound](../x2/sound.md#sound-as-wav-files) say which files each game has.
