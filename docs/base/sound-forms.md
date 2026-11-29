# Sound as WAV files

> A step-by-step guide to editing sounds, in plain words and without the internals, is [Modding: sounds](../modding/sounds.md).

The sound data of both games, the samples of their sound banks and their streams, has an editable form: a WAV file below the folder `sounds/` of an extracted tree or a mod, at the game path of its file (`sounds/data/sound/sed/BOSS004C.SWD/00.wav`, the key `data\sound\sed\BOSS004C.SWD.edit\00.wav`, [the layout of a mod](mods.md#the-layout-of-a-mod)), which a common sound editor opens and saves. The extraction of `zmod` writes these files through the games' `export_forms` hooks, and the generated layer of the mods turns an edited WAV file back into the game's own format through `import_forms` ([Mods](mods.md#the-generated-layer)), so the game's sound code plays the result unchanged. The codecs both games share are in `engine/include/engine/zgc_sound.h` (`engine/convert/zgc_sound.cpp`); what each game's files hold, which files have forms and the limits each game sets are described in [Episode I's sound](../x1/sound.md#sound-as-wav-files) and [Episode II's sound](../x2/sound.md#sound-as-wav-files).

[← Back to the index](README.md)

## The WAV files

An exported form is a 16-bit PCM WAV file at the sample's or the stream's own rate, with as many channels as the data has. A sound that loops has a `smpl` chunk with one forward loop: its first frame and its last, which the chunk counts inclusive. An import reads PCM of 8, 16, 24 and 32 bits and 32-bit float, also in the extensible form of the format chunk, and turns it into 16 bits; a float file is read by rounding each value times 32768, so a 16-bit file saved as float comes back with the same samples.

The loop of an imported file comes from its `smpl` chunk. A `smpl` chunk without a loop makes the sound play once. A file without a `smpl` chunk, as many editors save it, keeps the loop of the original: its start stays, and its end is the new end of the sound, except in a stream whose loop ended before the end of the original and still ends inside the new sound, where it stays.

## The codecs

| Codec | Data | Used by |
| --- | --- | --- |
| The sound chip's ADPCM | Blocks of 16 bytes with 28 samples: a shift and one of five prediction filters in byte 0, flags in byte 1 (end, repeat, loop start), 14 bytes of 4-bit values, the low nibble first | The wave banks and voice streams of Episode I, the sample banks of Episode II |
| ADX | Frames of 18 bytes with 32 samples of one channel: a 16-bit scale and 4-bit values, the high nibble first, with a prediction from the two samples before whose coefficients come from the stream's cutoff and rate | The streams of Episode II |

Both decoders compute what the games' players compute, value for value: the ADPCM decoder is the voice bank's ([audio](audio.md)), the ADX decoder Episode II's stream player's. The encoders choose, block by block or frame by frame, the parameters whose decoded samples lie nearest to the input: for ADPCM every filter with every shift, for ADX scales around the one the largest difference from the prediction asks for, each tried through the decoder.

A sample of a sound bank is its blocks from its start up to the block with the end flag. With the repeat flag too it loops from the last block with the loop start flag before it, else the voice stops at its end. A new sample gets the loop start flag on the block where its loop starts, or, without a loop, on the block where the original had it; its last block gets the end flag, with the repeat flag when it loops. The format loops whole blocks, so:

- the loop ends at the end of the sample: what follows the loop's end in the WAV file is left out;
- a loop that does not start at a multiple of 28 samples is moved there by silence put before the sound, at most 27 samples;
- a loop whose length is no multiple of 28 samples is refused, with the two nearest lengths in the message.

## Unedited forms give the original bytes

Encoding what a decoder gave is lossy, so an import never encodes what did not change. A form whose samples, rate and loop are those the export wrote gives the original file or member back byte for byte. In an edited form every block or frame of the original whose decoded samples equal the new ones at the same place keeps its bytes, and only the others are encoded: an edit of a few seconds of a long stream changes the bytes of those seconds alone. The prediction carries the last samples of an encoded block into the next kept one, so the first samples after an edit differ from the original by the encoder's error, which fades over the samples that follow.

A WAV file saved again by an editor without a change of its samples is therefore no change, whatever its bytes: the import gives the original data. `zmod diff` compares the bytes of the files, so it copies such a file into the mod, where it does nothing.

## Rates

A sample of a sound bank keeps its rate in its record (Episode II) or plays at the rate its pitch sets (Episode I); a WAV file at another rate changes that record or that pitch, so the sample plays at the speed and pitch it had in the editor, and nothing is resampled. A stream of Episode II states its rate in its header, which takes the new rate. The voice streams of Episode I hold no rate: the game plays them at 48000 Hz, and a WAV file at another rate is resampled to 48000 Hz by cubic interpolation (`zgc::resample`) when it is imported.

## Refusals

An import that cannot build the data the game reads gives the reason, which names the form, and the generated layer leaves the path out with that reason in the log: the game runs with the file it had. The reasons are a file that is no WAV file or holds another format, a number of channels the data cannot take, a loop of a length the format cannot hold, a rate a record cannot hold, a sample that shares its data with another one or whose data holds the start of another, and samples that need more sound memory than the game gives their bank. The games' pages give the limits.

## How it is checked

`test_sound_forms` checks the codecs alone (a WAV file with its loop and as float, a tone through each encoder and decoder, the loop rules, a resampling and back) and, on the user's converted data, exports and imports back every sound file and member of both games byte for byte, then edits samples, a battle sound container and streams and reads the result back: the tones come back at 47 to 60 dB, the rest of each file is kept, a rate change reaches the pitch, the refusals name their form, and a mod with such forms gets the rebuilt file in its generated layer ([Automated checks](../guide/checks.md)). It is skipped without the user's data.
