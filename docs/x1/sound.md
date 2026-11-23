# Sound

Episode I plays its music, sound effects, voice streams and the sound of its cutscene movies through a sound driver of its own. The driver is a sequencer: it reads music and effect data, decides which of the 48 voices of the console's sound chip plays which note, and computes, 500 times per second, the pitch, volume, envelope and loop settings that the chip's registers needed. On the console it ran on a separate processor beside the sound chip, and the game sent it requests by remote calls.

In Project Zohar the driver is ordinary C code of the game module (`games/x1/src/audio/ssd`), built as a unit of its own, and runs on the PC's processor. A thin hardware layer (`games/x1/port/x1_sound_hw.c`) takes the register values the driver computes and hands them to the voice bank of the base's audio module, which mixes 48 voices from a 2 MiB sound memory in the way the console's sound chip did (see [audio](../base/audio.md)). The audio module has that shape because all three games ran on the same console. This page explains the layers from the game down to the voice bank, what each one does, and what changed between the console and the PC.

[← Back to the index](README.md)

## The layers

Four layers sit between a line of game code that wants a sound and the speaker.

| Layer | Files | Role |
| --- | --- | --- |
| Game sound module | `games/x1/src/main/xgl_sound.c` | Loads banks and sequences, keeps 8 sequence channels and 16 effect banks, queues sound effect commands, runs voice streams |
| Script natives | `games/x1/src/main/sound.c` | The `Sound` class of the scripts: effects, music, streams |
| Driver calls | `games/x1/src/main/ssd_init.c`, `ssd_1.c` to `ssd_4.c`, `ssd_set.c` | The `x1_Ssd*` calls, wave uploads, replies and notifications |
| Driver | `games/x1/src/audio/ssd/` | Sequencer, voices, sound memory, streams, reverb |
| Hardware layer | `games/x1/port/x1_sound_hw.c` | The driver's register writes on the base's voice bank |

The battle has its own sound code (`games/x1/src/ov01/snd.c`) for music sets and the sound containers of units and effects. It uses the same game sound module (see [battle](battle.md)).

## Sound data

All sound files are read through the game's file layer from `data\sound\` and its subfolders:

| File | What it holds |
| --- | --- |
| Wave bank (`.SWD`) | Sampled instruments and sounds in the sound chip's compressed format (4-bit ADPCM in blocks of 16 bytes) |
| Effect data (`.SED`) | Sound effects: short sequences that play notes of a wave bank |
| Music sequence (`.SMD`) | A song: tracks of note, volume, pan and tempo events |
| Voice stream (`vda\s<id>.vdm` mono, `.vds` stereo) | Spoken lines, streamed from the file while they play |

`x1_xglSoundSendSwd`, `x1_xglSoundSendSed` and `x1_xglSoundSendSmd2` hand the data to the driver. The driver copies wave data into its 2 MiB sound memory image and keeps a table of where each bank landed.

## The path of a sound

Most sound effects are queued. `x1_xglMakeSePacket` appends a command (play, play with parameters, stop, fade, set parameters, and the variants that name a wave directly) to a queue of at most 64 entries. Once per frame the render thread's loop (`x1_xglRenderEntry` in `src/main/xgl_render.c`) calls `x1_xglSendSePacket`, which runs the whole queue as one driver call and then hands the game the notifications the driver produced since the last frame. Direct calls such as `x1_xglSoundEffectNormalDirect` or `x1_xglSoundSequenceNormal` call the driver at once.

Inside the driver, a play request takes a voice from the range its channel may use, the one of lowest priority, sets its wave, pitch, volume, pan and envelope, and marks it for key on. Key on starts a voice playing from its start address. Key off moves the voice into the release part of its envelope. The envelope is the volume curve of a note over time: an attack that rises, a decay to a sustain level, and a release after key off. Two 16-bit envelope words per voice describe its rates and modes.

The driver's tick, `x1_SsdSeqInterruptProcess` in `src/audio/ssd/ssd_main.c`, runs 500 times per second. It steps the master fades, the music sequences, the MIDI tracks, the envelope levels it reads back, the LFOs (low-frequency oscillators that make vibrato and tremolo), and the voice events, then applies the key on and key off masks and runs the processes other parts registered with it. The register helpers of `ssd_dev.c` pass every value they compute to `x1_sound_hw_*`.

The flow, from the game thread to the device thread:

```mermaid
sequenceDiagram
    participant G as Game thread
    participant D as Driver (under the bank mutex)
    participant B as Voice bank (base)
    participant O as Audio device thread
    G->>D: x1_xglSendSePacket: the frame's queued commands as one call
    D->>B: voice parameters, key on and key off
    O->>B: pull mixed frames
    loop every 96 output frames
        B->>D: the driver's tick
        D->>B: voice parameters, key on and key off
    end
```

## The hardware layer

The console's sound chip had two cores of 24 voices each, 2 MiB of sound memory, a reverb unit per core, a timer that called the driver every 2 ms, an interrupt that fired when a voice reached a given sound memory address, and a looped block input for raw samples. The base's voice bank has the same shape, and `include/x1_sound_hw.h` lists, register by register, where each value the driver writes goes. The principle is that the driver keeps computing exactly what it computed for the chip (pitch in 4.12 fixed point where `0x1000` is one source sample per output sample at 48 kHz, volume words, the two envelope words, byte addresses in sound memory) and the layer passes each value unchanged to the bank.

A few points are worth knowing before changing this layer:

- Voice `v` is voice `v % 24` of core `v / 24`. Key masks, noise, pitch modulation, reverb send and dry masks are per core.
- The chip had separate left and right masks for the reverb send and for the dry mix. The driver always writes the same value to both, so the bank keeps one mask of each.
- The first core's output feeds the second core's direct mix, and the block input also feeds only the second core's direct mix. The bank's routing is fixed to what the driver sets at start-up, and the second core's external input volume sets how loud the first core's output arrives. The chip's routing bits, its digital output mode and the end address and clearing of a reverb work area have no counterpart and are accepted without effect.
- The driver still reserves the two reverb work areas in its map of sound memory, so every wave bank lands at the address it had on the console and the addresses the data names stay valid.
- The address interrupt uses slot 1 of the bank's address callbacks, because the driver used the second core's register. Voice streams and the sampling voices depend on it to know when to refill.
- Raw samples go through stream 0 of the bank, in blocks of 1,024 bytes with 256 left and 256 right samples.

## What the game module changes and why

### Calls are function calls

The console packed each request into a remote call of 32 bytes, sent it to the sound processor and waited for the reply. Here `x1_RssdCallBegin` (`src/main/ssd_init.c`) takes the voice bank's mutex, the driver function runs on the calling thread, and `x1_RssdCallEnd` stores the driver's error code in the reply and releases the mutex. A call is complete when it returns. `x1_SsdGetResultValue` therefore never reports a call as pending, and the callers' wait loops end at their first test.

Wave data is in place in sound memory when the upload call returns. The transfer queue of `ssd_dma.c` copies at once and runs the completion callback inside the call. It keeps the queue only so that a transfer started from inside a callback waits until that callback returns, which keeps the console's order. There is no second module on the sound processor's side: the stream rings it held are in `src/audio/ssd/ssd_strm.c`.

### Notifications wait for the frame

The console delivered the driver's notifications (a stream ran out, a sampling voice finished a transfer or its key off) on a thread of their own. Here they are collected and handed to the game's callbacks once per frame by `x1_RssdDispatchEvents`, right after the frame's queue of effect commands. Game callbacks therefore always run on the game side at a known point, never on the mixing thread.

### The tick is sample time

The console's hardware timer called the driver every 2 ms. Here `x1_SsdInitTimer` asks the bank to run the driver's tick every 96 output frames at 48 kHz (`X1_SOUND_HW_TICK_FRAMES`), inside the mix. The driver's timing is then tied to the sound actually produced, not to the PC's timer, so music tempo and envelope times follow the sound that is produced, whatever the PC's timer does. The driver's own cost per tick is no longer measured, only the passes are counted.

### Heap size

The driver's records hold pointers, which are 8 bytes on a PC, so its records are larger than on the console. `x1_xglSoundInitial` gives the driver a work area of 0x40000 bytes (`SOUND_DRIVER_WORK_BYTES` in `xgl_sound.c`), twice the console's. The work area comes from a process scope of game memory through `x1_sound_hw_alloc`.

### Start-up and silence

`x1_SsdInit` starts the hardware layer with `x1_sound_hw_start`, which creates a bank with 2 MiB of sound memory and 48 voices and opens the output device with `za_dev_open`. When a bank already exists (a test or tool that renders the bank itself) the driver uses it. Without an output device the bank exists and the caller renders it. Without a bank the driver stays off, every later call does nothing and the game runs silent, which keeps a machine without sound usable.

### Bounded streams and packets

Stream calls without a ring buffer or with too many channels are checked in `ssd_strm.c`. `x1_xglMakeSePacket` copies only the argument words a command takes and sets the others to 0, where the console copied four words whatever the command. Both are in the defect register (see [options and defects](options-and-defects.md)).

## Mix groups

The player's volume levels for music, effects, voices and movies ([audio](../base/audio.md#mix-groups)) need each sound tagged with the group it belongs to. The game module tags at the points where the driver starts a source, and the program sets the levels.

| Source | Group |
| --- | --- |
| Music sequences and the MIDI device | Music |
| Effects | Effects |
| Voice streams and the block input | Voices |
| Movie sound | Movies |

Voice streams and movie sound use the same driver stream voices, so the stream's group is set when a stream opens. The movie player sets it (`x1_sound_hw_stream_group`) around its own stream, and a stream opened outside a movie is a voice. The content of the cutscene stereo streams is not separated: whether they carry background music is not known, so they follow their stream's group.

## Threads and timing

The voice bank has one recursive mutex. The tick, the address handler and the block handler run on the thread that renders the bank, with the mutex held. A caller on another thread brackets a group of driver calls with `x1_sound_hw_lock` and `x1_sound_hw_unlock`. Nothing in the hardware layer waits for anything else, so the mixing thread can never be blocked by the game for longer than one driver call.

With a device, the device's thread renders the bank. In a deterministic run (the program option `--step`) the program opens stepped devices and mixes the bank after each logic frame up to the frame clock's time, so the driver's tick advances with the frames and `--audio-out FILE.wav` writes exactly the sound of those frames. See [audio](../base/audio.md) and [automated runs](../guide/automated-runs.md).

The setting `video.field_rate` reaches the sound too. At `console` the game runs at the console's 59.94 fields per second. At `60` the game and its sound run 0.1% faster, and the program raises the device's rate by the same ratio (`za_dev_set_rate`, `app/display.cpp`), so sound and pictures stay together. See [running the program](../guide/running.md).

Movies with sound make the frame clock follow the mixed sound, so that a cutscene's picture and sound cannot drift apart. That mechanism is described in [movies](movies.md).

## Listening to one sound alone

The game argument `sound=SPEC` plays one sound in place of the logos and the title, so that a step run with `--audio-out` records it alone. The sound probe (`games/x1/port/x1_sound_probe.c`) runs after start-up has loaded the resident system bank and touches nothing of the game's state beyond the sound slots it loads.

| Form | Plays |
| --- | --- |
| `effect,BANK,INDEX[,REPEAT]` | One effect of a bank of `data\sound\sed` |
| `battle,FILE,PAIR,INDEX[,REPEAT]` | One effect of a battle sound container |
| `music,PATH[,swd=PATH][,env=BANK][,volume=N]` | One music sequence |
| `stream,ID` | One voice stream, as `Sound.streamPlay` plays it |
| `movie,NAME` | The sound of one movie of `data\movie\mpeg2` |
| `sweep,effect\|battle,NAME+NAME...[,FRAMES]` | Every effect of the named banks or containers in turn, one log line each |

The debug panels (opened with F1, the code calls them the overlay, `zdbg_overlay`) have an "Audio" panel (`games/x1/port/x1_debug_panels.c`) with the peak levels, the frames mixed, the bank's sample streams and a table of the voices, and a tester panel for sound that lists the loaded effect banks and plays their effects. The detectors report a note that starts on a voice still sounding or finds no voice. See [debug tools of Episode I](debug-tools.md).

## Where the code is

| Folder or file | What it holds |
| --- | --- |
| `games/x1/src/main/xgl_sound.c`, `sound.c` | The game's sound module and the script natives |
| `games/x1/src/main/ssd_*.c` | The driver calls |
| `games/x1/src/audio/ssd/` | The driver |
| `games/x1/include/x1_sound_hw.h`, `games/x1/port/x1_sound_hw.c` | The hardware layer and its register map |
| `games/x1/port/x1_sound_probe.c` | The sound probe |

## How it is checked

Tests run the driver on a voice bank over the user's converted sound data: the system wave bank and effects rendered and compared, voice allocation order, a stereo stream fed through the address interrupt, the game's sound module used as at boot, and the battle's sound containers against an independent read. A variant of the battle sweep keeps the sound lines of every battle's log and counts the errors. See [automated checks](../guide/checks.md).
