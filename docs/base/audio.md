# Audio

The audio module, `za`, makes the sound of a game. It has two parts. The voice bank (header `base/include/zohar/za.h`) is a software sample player: it holds sample data in a memory of its own, plays up to 48 voices from it with pitch, volume and envelope, sends them through reverb and mixes everything to one 48 kHz stereo signal. The audio device (header `base/include/zohar/za_dev.h`) hands that signal to the system's sound output, and is a clock while sound plays.

The voice bank has the shape of the console's sound chip: two cores of 24 voices, sample data in a 4-bit compressed format, envelopes and volumes described by the chip's own register words, reverb rooms, and two inputs for sound that is already mixed. The shape is deliberate: all three games drove that chip through a sound driver of their own, and each game module keeps its driver. A bank that behaves like the chip lets every driver run unchanged on top of it, setting the same values and reading back the same two things it read on the console: the level of each voice's envelope and which voices reached the end of their sample.

The implementation is in `base/audio/`: `za_voice_bank.cpp` (voices, mixing, inputs), `za_reverb.cpp` with its internal header `za_reverb.h` (the reverb unit), and `za_dev.cpp` (the device). How Episode I's sound driver uses the bank is described in [Sound](../x1/sound.md).

[← Back to the index](README.md)

## The voice bank

A bank (`ZaBank`) is made by `za_bank_create(sound_memory_size, voice_count)` and holds:

- a **sound memory**, an array of bytes of the given size (a multiple of 16). `ZA_SOUND_MEMORY_SIZE` is 2 MiB, the size of the chip's memory, and Episode I's driver uses it. The driver writes sample data into it with `za_bank_write` and may read it back with `za_bank_read`. Addresses are byte offsets and wrap at the end, as they did on the chip.
- up to 48 **voices**, each a player that reads one sample from the sound memory.
- two **cores**, groups of 24 voices with their own switches, master volume and reverb. Voice v belongs to core v / 24 and is bit v % 24 in that core's switch masks.
- eight **PCM streams** (`ZA_PCM_STREAMS`), inputs for sound that is already mixed.
- callbacks the driver installs: two address callbacks and a tick.

A new bank has every voice idle, master volumes at full, every voice in its core's dry mix, and noise, pitch modulation, reverb sends and reverb off.

### Sample data

Samples are stored as ADPCM, a compressed form of sound in which each sample is a 4-bit difference from a prediction made from the two samples before it. A block of 16 bytes holds 28 samples (`ZA_BLOCK_BYTES`, `ZA_BLOCK_SAMPLES`). Its first byte chooses one of five prediction filters and a scale, its second byte holds flags, and the other 14 bytes hold the samples. Values outside the defined ranges are decoded the way the chip decodes them: the three unused scale values act as scale 9, and an undefined filter number decodes without prediction.

The flags of a block steer playback without the driver's help, which is how sounds loop on the chip:

| Flag | Effect |
| --- | --- |
| `ZA_BLOCK_LOOP_START` | When the voice reaches this block, the block's address becomes the voice's loop address |
| `ZA_BLOCK_END` | After this block the voice continues at its loop address and sets its end flag |
| `ZA_BLOCK_END` without `ZA_BLOCK_REPEAT` | After this block the voice is muted and stops |

### Pitch and interpolation

A voice's pitch is a 4.12 fixed-point step: `ZA_PITCH_UNITY` (`0x1000`) consumes one source sample per output frame, so a sample recorded at 48 kHz plays at its natural speed, and one recorded at 44.1 kHz needs `0x0EB3`. A step above `0x3FFF` plays at `0x4000`, which is the chip's limit.

Between source samples, the voice interpolates through four neighbouring samples with a table of 512 weights shaped like a bell (`za_bank_set_interpolation` with `ZA_INTERPOLATION_TABLE`, the default). The table holds the chip's measured weights, taken from public documentation of the hardware, and each product is scaled before the sum as the chip does. Four weights sum to slightly less than one, as on the chip. `ZA_INTERPOLATION_NONE` takes the most recent decoded sample instead, for tests and debugging.

### Envelopes and volumes

Every voice has an **envelope**, the curve that shapes its loudness over time: a rise when it starts (attack), a fall to a held level (decay to sustain) and a fade when it is released (release). The envelope is described by two 16-bit words in the chip's layout, which choose for each phase a rate, whether it moves linearly or exponentially, and the sustain level. The header writes out the layout of both words and the rate law in full: for each rate, how many output frames pass between level changes and by how much the level moves. Within one output frame a voice is mixed with its current level first, and the envelope advances after that.

Each voice also has a left and a right volume word, and each core a master volume pair. A volume word is either a fixed level (a signed 15-bit value, negative values invert the phase) or a sweep that moves the level up or down at a rate, by the same rate law as the envelope. Volume sweeps advance once per output frame.

### Playing a voice

`za_voice_set(bank, voice, params, dirty_mask)` sets the fields of `ZaVoiceParams` that the `ZA_VOICE_` bits name: sample start, loop start, pitch, the two volumes and the two envelope words. A driver sets only what it changed, as it wrote only the changed registers on the chip.

`za_voice_key(bank, key_on_mask, key_off_mask)` starts and releases voices by 64-bit masks, bit v for voice v. **Key on** restarts a voice at its sample start with envelope level 0 in the attack phase and clears its end flag. The voice is heard from the next mixed frame. **Key off** moves a playing voice to its release phase. When a voice is in both masks, key on is applied first.

The loop address follows the chip's rule. Key on sets it to the sample start, a block with the loop start flag sets it when the voice reaches that block, and a loop start written with `za_voice_set` sets it at once. Whichever came last is used at the next end block.

The driver reads back `za_voice_envelope`, the current envelope level (0 for an idle voice), and `za_voice_end_flags`, the voices that finished a block with the end flag since key on or since `za_voice_end_clear`. Those are the two values the drivers read from the chip, to tell when a voice is free again. `za_voice_info` fills a `ZaVoiceInfo` with the whole play state of a voice for tests and for the debug panels, the windows shown with F1, which the code calls the overlay (`zdbg_overlay`, `--overlay`).

### Core switches

`za_core_switches(bank, core, noise, pitch_mod, reverb_send, dry)` sets four masks for the voices of a core:

| Mask | A voice with its bit set |
| --- | --- |
| `noise` | Plays the core's noise source instead of its sample. `za_core_noise_clock` sets how fast the noise changes |
| `pitch_mod` | Has its pitch step scaled by the previous voice's output: `step * (output + 0x8000) >> 15`. Voice 0 of a core is never modulated |
| `reverb_send` | Feeds the core's reverb |
| `dry` | Feeds the core's direct mix |

## The signal path

The two cores are chained, as on the chip. Core 0's output is the external input of core 1, and core 1's output is the output of the bank. The PCM streams enter core 1 too.

```mermaid
flowchart LR
    V0[Voices 0 to 23] -->|dry| D0[Core 0 dry sum]
    V0 -->|send| R0[Core 0 reverb]
    D0 --> S0((sum, saturate))
    R0 -->|depth| S0
    S0 -->|master volume| O0[Core 0 output]
    O0 -->|input volume| D1[Core 1 dry sum]
    P[PCM streams] -->|stream volumes| D1
    V1[Voices 24 to 47] -->|dry| D1
    V1 -->|send| R1[Core 1 reverb]
    D1 --> S1((sum, saturate))
    R1 -->|depth| S1
    S1 -->|master volume| OUT[Bank output, 48 kHz stereo]
```

For each output frame, each core in turn does this. It adds its external input scaled by its input volume (core 1 only) and the PCM streams scaled by their volumes (core 1 only). Then for each voice it advances the volume sweeps, takes the noise or the interpolated sample, applies the envelope and the volumes, adds the result to the dry sum and the reverb send as the masks say, and advances the envelope and the play position. It saturates the dry sum to 16 bits, adds the reverb output scaled by the reverb depth, saturates again, and applies its master volume.

So a voice of core 0 passes core 0's master volume, core 1's input volume and core 1's master volume. Neither the external input nor the streams feed core 1's reverb: the reverb takes only the core's own voices. `za_core_input_volume` sets a core's input volume as a plain signed 16-bit value. A new bank has `0x7FFF` on core 1 and 0 on core 0, which has nothing connected to its input. Drivers that set this value on the chip set it on the bank too.

`za_bank_take_peak` reports the largest absolute output sample of each side since its last call, for a level meter.

## Reverb

Each core has a reverb unit, which simulates the reflections of a room. `za_reverb_set(bank, core, params)` selects one of ten room types (`ZaReverbType`) and the output depth of each side. The types are numbered in the order of the console's reverb modes:

| Value | Type |
| --- | --- |
| 0 | Off |
| 1 | Room |
| 2, 3, 4 | Small, medium and large studio |
| 5 | Hall |
| 6 | Space echo |
| 7 | Echo with feedback |
| 8 | Single delay |
| 9 | Pipe (half echo) |

For the echo and delay types, `delay` and `feedback` from 1 to 127 replace the room's own echo time (127 is the room's own, about 0.74 s) and feedback amount. Any other value keeps the room's own. The unit's work buffer is cleared when the type, delay or feedback changes, and kept when only the depth changes, so a fade of the depth does not cut the tail.

`za_reverb_enable` switches the unit's input and its buffer updates. A disabled reverb takes no new input and leaves its buffer alone, but its output keeps reading the buffer, as on the chip. A core's reverb starts disabled.

### How the unit works

The unit (`za::Reverb`) is a network of four reflection filters, four comb taps and two all-pass filters per side, all reading and writing one circular work buffer. A room is a fixed set of buffer positions and gains. The network runs at half the output rate, 24 kHz, as on the chip, and uses each room's positions as they are, in samples of that rate. The input is brought down to 24 kHz and the output back up to 48 kHz through a 39-tap half-band filter with the chip's coefficients, also from public documentation of the hardware.

### The settled shortcut

Running the network costs time on every frame even when nothing plays. When a reverb's input history is silent and the network has gone a whole turn of its work buffer without changing a single sample, every later turn reads the same samples at the same positions and computes the same results. The unit then keeps the results of the last turn per position and gives them back, until an input or the configuration changes. The output is the same sample for sample. A cleared buffer is in that state from the start.

The network does not always settle after a sound. Its shifts round toward minus infinity, so small negative values can stay in the buffer and keep moving from turn to turn, and in most rooms the network then runs on.

The shortcut is on in a new bank. `za_bank_set_reverb_shortcut` turns it off and on, and the environment variable `ZOHAR_AUDIO_REVERB_SHORTCUT=0` turns it off for every bank, so that a developer can check that the output is the same. `za_bank_reverb_settled_frames` counts the frames it gave.

## Inputs for mixed sound

The PCM streams take sound that a program has already mixed. The chip has one such input for each core. The bank has eight, so that a game with several music and voice players at once, as Episode III with its four stream slots and the movie sound, gives each player a stream with its own volume and mix group. They are 48 kHz stereo 16-bit signals added to core 1's dry sum, so core 1's master volume applies to them and the reverb does not.

A stream is fed in one of two ways. A caller can push frames into its ring buffer of 32768 frames (`ZA_PCM_STREAM_CAPACITY`) with `za_pcm_stream_write`, which returns how many it took. Or the caller sets a pull callback with `za_pcm_stream_set_pull`, which the mixer calls for the frames it needs. While a pull callback is set the ring buffer is not played. A stream without data is silent. `za_pcm_stream_set_volume` takes -0x8000 to 0x8000, with `ZA_PCM_VOLUME_UNITY` (0x8000) passing samples unchanged. `za_pcm_stream_queued`, `za_pcm_stream_clear` and `za_pcm_stream_info` serve the caller and the debug panels.

As an example, Episode I's driver uses the first stream for its block input, fed by a pull callback, and leaves the second free.

## Mix groups

A player wants separate volumes for music, sound effects, voices and movies, and the games mix them all in one bank. The bank therefore knows five groups (`ZaGroup`): none, music, effects, voices and movies. A game tags what it plays: `za_voice_set_group` tags a voice, and the tag holds across key on until it is changed, and `za_pcm_stream_set_group` tags a PCM stream. The program sets the levels: `za_mix_set_group_level(group, level)` for a group and `za_mix_set_master_level(level)` for the whole mix, each 0.0 to 1.0. The levels are process-wide and apply to every bank, also those made later. A voice or stream without a tag follows the master level only.

Each tagged voice is scaled before it enters its core's sums, the reverb send included, and the master level scales the final output of the bank. The driver's own volumes are not touched: they and the group levels multiply. A change of level ramps over about 10 ms from silence to full, counted in output frames, so it is heard without a click and a rendered file does not depend on the wall clock. A group at level 1 and a master at level 1 leave the mix bit-identical: the scaling code is not run at all.

## Callbacks: address and tick

A sound driver on the console reacted to two kinds of events: the chip reaching a given address in sound memory, and a timer. The bank offers both.

`za_bank_set_address_callback(bank, slot, address, callback, user)` calls the callback each time a voice starts to read the 16-byte block that contains the address. There are two slots (`ZA_ADDRESS_SLOTS`), one for each core of the chip, and voices of both cores trigger every slot. The callback runs after the frame in which the block was entered, before the next frame is mixed. A block entered by key on is reported in the next mixed frame. A driver that streams long sounds through a small loop in sound memory uses this to refill the half that was just played.

`za_bank_set_tick(bank, frames_per_tick, tick, user)` calls the tick every `frames_per_tick` output frames, counted in sample time, before the first frame of each period. A driver runs its sequencer on this tick, as it ran on a timer on the console. Because the tick counts mixed frames and not wall time, the driver's music stays in step with the sound it produces, whatever the device does.

## Threads and the driver lock

The bank is used from at least two threads: the game's thread, which runs the driver's calls, and the device's thread, which mixes. Every bank function takes the bank's mutex for its own duration, so any function may be called from any thread. The mutex is recursive.

A driver call on the console was often several register writes that had to take effect together. `za_lock` and `za_unlock` hold the mutex across a group of calls, which makes one driver call, or one tick, atomic against the mixer.

Callbacks (tick, address, stream pull) run on the thread that calls `za_bank_render`, with the mutex held. They may call any bank function except `za_bank_destroy` and `za_bank_render`.

`za_bank_render(bank, out, frames)` is for one thread at a time, normally the device's. It mixes in short pieces and never across a tick boundary, taking the mutex for each piece, so driver calls from the game's thread get in between ticks.

Mixing is pulled and deterministic. The bank has no clock and starts no thread: its output depends only on its state and the calls made, and `za_bank_frames_rendered` counts what it has produced. `za_bank_create` returns null on a bad argument. The other bank functions return no errors.

## The audio device

`za_dev_open(bank)` opens the system's default sound output through SDL3 at 48 kHz stereo 16-bit (`ZA_DEV_SAMPLE_RATE`) and starts pulling. The system's audio thread asks for sound, the device renders the requested frames from the bank, applies its output volume (`za_dev_set_volume`, 0.0 to 1.0) and hands them over. When the system has no usable output, `za_dev_open` returns null and logs a warning. The game then runs silent, and the caller renders the bank itself so that the driver's time, which counts mixed frames, keeps moving.

`za_dev_played_ns` is the time of sound handed to the system so far, minus what the system still holds queued: the time the listener has actually heard. `za_dev_clock_source` gives the same in the form the frame clock takes (`zrt_clock_set_audio_source`, see [Threads, clock and float mode](runtime.md)). A game can let its frame clock follow the sound while a long stream or a movie plays, so that picture and sound cannot drift apart. Episode I does so for its movies, with a source of its own built on the bank's frame count.

The system's default device is what the outputs play on, and they follow it when the system changes it. A named device can be chosen instead, also while sound plays: `za_dev_list_outputs` lists the playback devices by the system's names, and `za_dev_set_output(name)` chooses one (an empty name is the default and follows it). The output then moves to the device without restarting the game, and the few hundredths of a second of sound the old device still held are dropped. A name that no device has is kept: the default plays meanwhile and the choice is taken up when the device appears. When the chosen device goes away the output falls back to the default device, and returns to the chosen one when it is back. Each move is an event (`ZA_DEV_EVENT_FELL_BACK`, `ZA_DEV_EVENT_RETURNED`, `ZA_DEV_EVENT_FAILED`) that `za_dev_poll_event` hands out, for the program to show. The program calls `za_dev_service` a few times a second to notice devices that come and go, and `za_dev_active_output` gives the name of the device the first output plays on. `za_dev_set_latency` sets the size of the output's buffer: `ZA_DEV_LATENCY_NORMAL` leaves it to the platform library, low asks for 512 frames and high for 4096. A change opens the outputs again.

The stream the games give is always 48 kHz stereo, and SDL converts it to what the device takes: a device of another sample rate is resampled, and a device with more than two channels (5.1 or 7.1) gets the mix on its front left and right channels with the other channels silent. Stepped and silent outputs have no choice of device, so sound written to a file never depends on it, or on the buffer size.

### Speed, pause and late output

The calls below act on every system output at once, including outputs opened later.

`za_dev_set_rate(ratio)` plays the sound faster or slower by a ratio from 0.5 to 2, pitch and tempo together. The program sets it from its display options in `app/display.cpp`: a game made for a 59.94 Hz console played at 60 Hz needs its sound 1.001 times faster. Because the played time is the sound's own time, a frame clock that follows it keeps picture and sound together at the new speed.

`za_dev_pause_outputs(paused)` stops handing sound to the system, and the played time stands still. The program pauses the outputs while the window is unfocused (when that option is on) and while the debug panels hold the game.

`za_dev_output_counters` gives running totals of how the outputs kept up: how many times the system asked for sound, how many of those were mixed more slowly than the sound plays (the output ran dry and played a gap), and by how much in sum. A detector of the debug panels reads them to report gaps in the sound (see [Problems, detectors, stand-ins and the run report](problems-and-reports.md)).

### Silent and stepped output

Automated runs need sound that does not reach the speakers, and deterministic runs need sound that does not depend on the wall clock. Both are chosen before the first device opens.

`za_dev_set_silent(true)` makes the outputs open on the platform library's null output, whatever the environment asks for. The sound is consumed at the real rate, in blocks, exactly like a played output, but heard nowhere. The program uses it for hidden runs (`--hidden`).

`za_dev_set_stepped(true, wav_path)` makes the devices open no system output at all. Their banks are mixed only when the program calls `za_dev_step_to(time_ns)`, which mixes every stepped device up to that point of program time. A device opened at time t has then mixed `(time_ns - t) * 48000 / 10^9` frames, rounded down and computed from the total so that no rounding error builds up. A paused device lets the time go by without mixing. The program uses this in its step mode (`--step`), in which the frame clock advances by a fixed step per logic frame. The sound, and every driver tick timed by it, then advances with the frames and not with the machine's speed.

When `wav_path` is given (`--audio-out` in the program), the first stepped device writes its sound to that 16-bit stereo WAV file. The header's sizes are rewritten after every step, so the file is valid even when the process ends without closing the device. Stepped devices ignore the rate and the global pause. How the program combines these modes is described in [Automated runs](../guide/automated-runs.md).

## ADPCM blocks

`za_adpcm_decode_block(block, out, &previous1, &previous2)` decodes one block of 16 bytes into 28 samples exactly as a voice decodes it, the two previous samples carried from block to block. `za_adpcm_encode_block(in, flags, block, &previous1, &previous2)` writes 28 samples into one block with the given flag byte: of the five filters and the thirteen shifts it keeps the pair whose decoded samples lie nearest to the samples, by the sum of the squared differences, and it advances the history as the decoder will on the block it wrote. A tone encoded and decoded again keeps 57 dB of signal over the difference. They serve code that turns sound into blocks or back, such as the export of a movie's sound and the sound of a replacement movie that a game hands to its driver.

## Movie sound

The audio module decodes no format other than its ADPCM blocks. Sound reaches it in two ways: as ADPCM data that a driver writes into sound memory and plays on voices, or as mixed 16-bit frames through a PCM stream. The movies of the games carry their sound as ADPCM in the same block layout, so a game's driver can play it on its stream voices directly. A replacement movie's sound, decoded by the video module, is encoded into those blocks by Episode I and fed to a PCM stream by Episode II. How the movie decoder hands that sound out is described in [Movies](video.md).

## Things to know before changing it

- The drivers of the games depend on exact behaviour: when a key on is heard, when an end flag is set, how an envelope steps. Every such rule is written in `za.h`. A change of timing changes what a driver reads back and can change which voices it reuses.
- The bank's output must stay a function of its state and the calls made. Deterministic runs compare recorded sound and state across runs, so nothing in the mix may depend on time or on the thread that renders.
- `za_bank_destroy` requires that no other thread is inside a function of the bank. Close the device first.
- The bank reads no files and registers no settings. The only file the module writes is the WAV file of stepped output.

## How it is checked

Unit tests build ADPCM blocks themselves and check decoding against a reference decoder in the test, loop flags, pitch, every envelope phase and rate, volumes, interpolation, key order, address callbacks, PCM streams, the tick, noise and pitch modulation, the reverb rooms and the lock against a mixing thread. The group tests check that each group's level silences only its own sources, that the master halves the peak at 50 percent, that a level change ramps and that the defaults leave the mix unchanged. The device tests open outputs on the platform library's null driver, so they run on machines without sound hardware.
