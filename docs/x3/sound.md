# Sound

Episode III plays sound effects, voices, music and movie audio through two libraries that ran on the console's secondary processor: the SNDF sound driver, which played DTPK sample and cue banks on the sound chip, and an ADX stream player, which streamed music, spoken lines and event tracks from the disc. The module replaces both on top of the base's software voice bank ([audio](../base/audio.md)). Unlike Episode II, Episode III streams its background music as ADX files rather than MIDI songs, so the SNDF driver handles sound effects, menu sounds, footsteps and ambient loops while the ADX stream players handle music, voices and movie audio.

[← Back to Episode III](README.md)

## The layers

| Layer | Files | What it does |
| --- | --- | --- |
| The game's sound calls | `src/main/sound_driver.c`, `soundCommand.c`, `soundCue.c`, `se_volume.c` | Layout modes, bank slot installs, 63 game channels, music command queue, field ambient and positional cues, volume curve and ramps |
| The sound system | `port/x3_sound.c`, `x3_sound_bank.c`, `x3_sound_seq.c`, `x3_sound_adx.c`, `x3_sound_probe.c` | SNDF driver client reimplementation, DTPK banks, tone and sequence cues, ADX stream players and sound probe, declared in `include/x3_sound.h` |
| The voice bank | `base/`, `zohar/za.h` | 48 voices, 2 MiB of sound memory, per-core reverb, PCM stream inputs, software mix and audio device |

`sound_driver.c` owns `x3_gSoundRecordBlock`, which holds the 63 channel states, the channel-to-cue assignment table, the active layout mode, the effect-return ramp and the four ADX sound slots (`soundSlotRecords[0..3]`). At boot, `x3_soundDriverSetup` initializes the voice bank (`x3_snd_init`), configures the SNDF work budgets (`0x35100` table work bytes, `0x1D9000` sample area bytes), selects layout mode 0, enables channels 1 to 255, sets both cores' mix routing (`0xFF0` on core 0, `0xFCC` on core 1), and `x3_seLoadMasterBank` loads `snd\dat\Master.dap` into bank slot 0. Every frame, `x3_soundApplySettings` steps the slot and effect-return ramps, drains queued SNDF calls (`x3_sndf_drain`), services stream reads (`x3_snd_update`), and advances channel lifetimes.

`soundCommand.c` implements a 32-entry music command ring on ADX slot 0 (`SOUND_CMD_STOP`, `START`, `PAUSE`, `RESUME`, `VOLUME`) with timed volume fades (`x3_musicQueuePlay`, `x3_musicQueueFadeStop`, `x3_musicQueuePause`, `x3_musicQueueResume`). `soundCue.c` manages 64 field cue records (`x3_gSoundCueStorage`) for listener tracking, area-probed ambient loops, volume and pan fades, positional point and line sources, footsteps (`x3_footstepCommand`), and snapshot save/restore around menus and battles. `se_volume.c` provides the 36-point attenuation curve (`x3_seVolumeCurve`, `-999` to `0` tenths of a decibel) and linear ramps (`VolumeRamp`).

## Sound data

| File | Folder | What it holds |
| --- | --- | --- |
| Single DTPK bank (`.dap`, `.dat`) | `snd\dat\`, `mg1\com\Sound\` | Header (`ps2_DTPK`, version `0x4C02`, sizes, optional link id at `+0x20`), table header (`ps2_TBLD`, bank id at `+0x84`, ten table offsets `T0..T9` at `+0x98`), and optional sample area (`ps2_VAGD` + ADPCM blocks) |
| DTPK bank list | Map, character and battle packs | A 4-byte offset-table size followed by bank end offsets and 64-byte-aligned DTPK banks, installed into consecutive slots by `x3_seBankInstall` |
| `.adx` | `snd\adx\` | Streamed music, voices and event tracks in 18-byte ADX frames, plus embedded ADX streams in `mnu\diskchg.bin` and `.sfd` movies |

The driver has 48 bank slots (`0..47`). Five layout modes (`0..4`, `x3_soundLayoutMemoryPairs` in `sound_driver.c`) partition table memory and sound memory among the slots via `x3_sndf_pair_table`, requiring 32-byte alignment for table shares and 64-byte alignment for sample shares. Slot `n`'s sample area lies immediately after the shares of slots `0` to `n - 1`, so slot 0 (`Master.dap`) never moves across layout mode changes. A bank larger than its slot's share is refused with `X3_SNDF_BANK_ERROR`.

Each DTPK bank uses four tables:

- **`T1` (tones).** `0x50`-byte tone records used by sequence cues, holding the in-use byte, sample index, tune in cents against 48 kHz, volume, pan offset and two voice envelope words.
- **`T3` (cues).** Entries grouped by `(kind, group)` pointing to lists of cue items (kind `8` for sequence cues, kind `9` for tone cues). `x3_seBankRegister` maps these entries into `channelAssign`.
- **`T4` (key records).** `0x20`-byte key records used by tone cues, holding sample index, tune, volume, pan offset and both envelope words.
- **`T8` (samples).** 16-byte sample records giving the offset in the `VAGD` sample area, loop word (`4` when looped), sample rate and byte size.

A bank without its own sample area sets bit 31 of the link word (`+0x20`) and names another bank's id. The link is resolved dynamically when a voice starts (`x3_snd_bank_sample_owner`, `x3_snd_bank_program`), allowing a linked sample bank to be loaded after the cue bank that refers to it.

## The SNDF driver client

Game code drives sound effects through `x3_sndf_*` calls on 63 game channels (`1..63`). Channel calls (`x3_sndf_channel_start`, `note_on`, `key_off`, `volume`, `pan`, `centre`, `enable`, and `x3_sndf_command`) are pushed into a 1024-entry queue (`X3_SND_QUEUE`). Once per frame, `x3_sndf_drain` applies up to 128 queued calls in order (`X3_SND_DRAIN_COMMANDS`). Bank registration and release flush the entire queue first so calls before a bank change keep their order.

`x3_sndf_command` handles the `0xA0` command family:

| Command word | Effect |
| --- | --- |
| `0xA0000100` | Stop every channel and release its voices |
| `0xA0001100` | Stop channels playing cues from bank slot `target` |
| `0xA0000500` | Pause playing channels (freeze voices at pitch 0 and volume 0) |
| `0xA0000600` | Resume paused channels |
| `0xA0000800` | Stereo output |
| `0xA0000900` | Mono output |

### From a cue to a sound

Starting a cue on a game channel (`x3_soundCueStart` -> `x3_sndf_channel_start` + `x3_sndf_note_on`) looks up `(slot, kind, group, index)` in `T3` and runs one of two item types (`port/x3_sound_seq.c`):

- **Tone cues (kind 9).** An item begins with `0xC0`, lists layer records `0xDF TT LL XX` (key record `TT` of `T4` at level `LL`) or the silent marker `0xA0 00 80`, and ends with `0xFF`. Each layer starts a voice at reference note 60.
- **Sequence cues (kind 8).** An item begins with a 4-byte head (its first byte gives channel priority, `0x40` in game data), followed by 4-byte program words: `0x00oooooo` plays the event stream at `item + o` and continues, `0x91oooooo` plays the stream and ends (`o = 0` ends immediately), `0x90oooooo` jumps to `item + o` (used for ambient loops), and `0x80A0xxxx` is a parameter word. Event streams carry MIDI-like messages across 16 stream channels (`0x8n` note off, `0x9n` note on with velocity 0 as note off, `0xBn` controllers for volume 7, pan 10, expression 11, RPN 100/101 + data entry 6 for pitch-bend range, and all-sound/notes-off 120/123, `0xCn` program change into `T1`, `0xEn` 1-byte pitch bend, and `0xFF 2F 00` end of stream). Bit 7 on the final data byte suppresses the variable-length millisecond wait that otherwise follows each event. Sequence cues advance on a 5 ms tick (`X3_SND_TICK_FRAMES = 240` output frames at 48 kHz), bounded to 4096 steps per tick.

**Levels, pan, pitch and voices.** The driver's synthesis laws sit in single named functions and constants in `port/x3_sound.c`:

- **Levels.** Voice volume scales `0x3FFF` linearly by `level / 127` for game channel volume, velocity (or tone-cue layer level) and tone volume, plus stream-channel volume and expression for sequence cues (verified against console recordings of `Master.dap` menu cues, field `1010` ambient loops and opening `7000`).
- **Pan.** Game channel pan (or 64 when centred), stream-channel pan offset and tone pan offset sum into `0..127` and split stereo output on a quarter-circle sine/cosine curve (centred in mono).
- **Pitch.** Pitch is `0x1000 * 2^(cents / 1200)`, combining the tone's tune in cents, `(note - 60) * 100` for sequence notes, and 1-byte pitch bend around 64 over the bend range (default 2 semitones).
- **Voices.** All 48 bank voices are shared. When all 48 are active, a new note steals an idle voice first, then prefers released voices over held ones, lowest priority not above the incoming note, and oldest among ties.
- **Reverb.** Both cores use `ZA_REVERB_STUDIO_C` when `x3_snd_core_mix` enables wet routing (`0x300`), with 16-bit effect return depth written by `x3_snd_effect_return_write` (game presets `0x8000..0x8007` map presets 0 to 3 to 15, 40, 100 and 0, scaled by `0x102`).

## ADX streams

An ADX stream (`port/x3_sound_adx.c`) begins with a big-endian header (`0x8000`, copyright offset to `(c)CRI`, encoding 3, 18-byte frames, 4 bits, 1 or 2 channels, sample rate, sample count, high-pass cutoff, version, and loop fields in version 4 headers of at least `0x38` bytes), followed by alternating channel frames of 18 bytes (16-bit scale plus 32 four-bit nibbles) and an `0x8001` end mark. `x3_adx_parse`, `x3_adx_coefficients` and `x3_adx_decode_frame` decode the stream, and the pull callback linearly resamples non-48 kHz streams to the 48 kHz bank output.

The module provides six stream players (`X3_SND_STREAMS = 6`), each feeding its own PCM stream input of the voice bank: four for the game's sound slots (`0..3`), one for story movies, and one spare. Each player reports the original seven states (`STOP`, `DECINFO`, `PREP`, `PLAYING`, `DECEND`, `PLAYEND`, `ERROR`), applies attenuation in tenths of a decibel (`0` full volume, `-960` and below silent), and supports four modes plus three Episode III additions:

- **File streams** (`x3_snd_stream_start_file`). Read asynchronously in 256 KiB chunks via `x3_snd_update`, starting playback after a 128 KiB preroll (or whole file) and looping on header loop points when the loop flag is set.
- **Memory streams** (`x3_snd_stream_start_memory`). Play ADX buffers in place (used for the embedded clips in `mnu\diskchg.bin`). Passing size `0` computes the byte length from the ADX header.
- **Fed streams** (`x3_snd_stream_start_fed` and `x3_snd_stream_start_pcm`). Story movies feed extracted ADX bytes (4 KiB preroll, 64 KiB trim threshold) and replacement movies feed 48 kHz 16-bit stereo PCM frames (`x3_snd_stream_feed`, `x3_snd_stream_feed_end`), see [movies](movies.md#the-player).
- **Seamless playlists** (`x3_snd_stream_playlist_*`, up to 16 files). `x3_soundSlotPlayPlaylist` queues file paths (ending with `"<"` to loop the list). Once the active file is in memory, `playlist_service` pre-reads the next entry whole so the decoder transitions without a gap.
- **Played time** (`x3_snd_stream_time`, `x3_snd_stream_time_hundredths`). Counts output frames actually handed to the bank, converted back to the stream's sample rate (pausing when the stream is paused). Used for event audio sync (`x3_soundSlotPositionFrames`) and battle face cut-in captions (`src/ov02/kaogura.c`).
- **Sample tap** (`x3_snd_stream_set_tap`). Invokes a callback every 8 played left-channel samples (`X3_SND_TAP_SAMPLES`) under the bank mutex. Battle face cut-ins (`ov02/kaogura.c`) attach `x3_faceCutInVoiceLevelSample` to slot 1 to animate portrait speech meters.

## Mix groups

Each sound source is tagged with a `ZaGroup` for the player's mix sliders ([mix groups](../base/audio.md#mix-groups)):

| Source | Group |
| --- | --- |
| All 48 SNDF driver voices (DTPK banks) | `ZA_GROUP_EFFECTS` |
| ADX sound slot 0 (music queue, title theme, narrations) | `ZA_GROUP_MUSIC` |
| ADX sound slot 1 (spoken lines, battle voices, event audio tracks) | `ZA_GROUP_VOICES` |
| ADX sound slots 2 and 3 | `ZA_GROUP_NONE` |
| Movie stream player | `ZA_GROUP_MOVIES` |

## Threads and timing

All state of the sound system is protected by the voice bank's recursive mutex (`za_lock`), so any function may be called from any thread. File opens and reads happen outside the mutex. The SNDF driver tick runs every 5 ms (240 output frames) inside `za_bank_render`, so sequence timing is tied strictly to output frames and stays deterministic when rendered offline. When no audio device can be opened, the game runs silent while the frame loop renders the bank to keep driver time moving.

## Sound as WAV files

DTPK bank samples and ADX streams have editable WAV forms under `sounds/<path>/` ([Sound as WAV files](../base/sound-forms.md)), implemented in `games/x3/convert/x3_sound_forms.cpp` and wired through `ZGameModding` (`convert/x3_modding.cpp`):

| Game file | Forms |
| --- | --- |
| Single DTPK bank (`.dap`, `.dat`, or `DTPK` header) | `NN.wav` (mono, at the sample's rate) and `index.txt` |
| DTPK bank list | `eE-NN.wav` for sample `NN` of entry `E`, and `index.txt` |
| ADX stream (`.adx`) | `sound.wav` with all channels, rate and loop points |

For DTPK banks, `index.txt` records each sample's file name, rate, loop range, available room in bytes (up to the next sample or end of the `VAGD` area), and which `T1` tones or `T4` keys play it. Because tones pitch samples in cents against 48 kHz and do not read the `T8` rate field, an imported WAV must match the original sample's rate and fit within its original byte room. For ADX streams, an import accepts one or two channels at any rate, expands headers without loop fields to `0x40` bytes when a loop is added, preserves unchanged ADX frames byte-for-byte, and maintains 2048-byte sector alignment after the `0x8001` end mark when the original ended on a sector boundary.

## Sound probe

`port/x3_sound_probe.c` provides a command-line probe that runs in place of the title screen when passed a `sound=` game argument:

- `sound=number,N[,MODE[,REPEAT]][,repeat=N][,reverb=N]` selects an optional layout mode (`0..4`), optional reverb return (`reverb=N`), and optional periodic re-trigger (`repeat=N` frames) to play sound number `N`.
- `sound=bank,PATH[,SLOT[,FRAMES]]` installs a DTPK bank or bank list into `SLOT` (default 16) and steps through every assigned sound number belonging to the loaded slots, logging active voice count and peak output amplitude.
- `sound=music,NAME` plays `snd\adx\<NAME>.adx` on slot 0.
- `sound=stream,PATH` plays `PATH` on slot 1.
- `sound=movie,NAME` plays `mov\<NAME>` through the movie player and its audio stream.

## Where the code is

| Path | What it holds |
| --- | --- |
| `include/x3_sound.h` | Public interface and limits of the sound system |
| `port/x3_sound.c` | Start and stop, SNDF call queue, `0xA0` commands, voice laws, reverb and core mix |
| `port/x3_sound_bank.c` | 48 bank slots, pair tables, DTPK parsing, linked banks and file lookup |
| `port/x3_sound_seq.c` | Tone cues (kind 9), sequence cue item programs (kind 8) and event streams |
| `port/x3_sound_adx.c` | ADX decoder, 6 stream players, playlists, played time and sample tap |
| `port/x3_sound_probe.c` | `sound=` probe runner for banks, sound numbers, music and streams |
| `src/main/sound_driver.c`, `soundCommand.c`, `soundCue.c`, `se_volume.c` | Game-side sound layer, music queue, field sound cues and volume curve |
| `convert/x3_sound_forms.cpp` | WAV export and import for DTPK banks, bank lists and ADX streams |

## How it is checked

`tests/test_x3_sound.c` builds a synthetic DTPK bank (with one looping ADPCM sample, a tone cue and a 100 ms sequence cue) and a stereo ADX stream in memory, and renders offline via `za_bank_render` without an audio device. It verifies slot share rejection and registration, tone cue playback, pause/resume and key-off release, automatic completion of sequence cues, 16-bit effect-return register truncation, and in-memory ADX playback with header size inference and hundredths-of-a-second timing. At runtime, `port/x3_detectors.c` tracks `x3.sound.voices` to note any full second with all 48 voices sounding simultaneously.
