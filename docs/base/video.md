# Movies

The games show movies: full-screen story scenes, logos at start-up, and small moving pictures placed inside the world, such as screens on a wall. The video module, `zv`, decodes those movies into pictures that the renderer can draw. It also decodes replacement movies, files that a user or a mod puts in place of a game's movie, in modern formats.

The module does no timing and draws nothing. A game asks for the next picture when it wants one, uploads it as an image and draws it, and it decides how a movie's sound reaches the speakers. The header is `base/include/zohar/zv.h`. The implementation is in `base/services/video/`: `zv.cpp` (the general decoder), `zv_pss.cpp` (the decoder of the games' program stream movies) and `zv_pss_reader.cpp` with its internal header `zv_pss_reader.h` (the reader of program stream packs). How Episode I plays, paces and mixes its movies is described in [Movies](../x1/movies.md).

[← Back to the index](README.md)

## The movie decoding library

Video decoding is done by FFmpeg, an open-source library of codecs and container readers. The project builds it as shared libraries, never linked statically into the program, because it is licensed under the LGPL: a user may replace the shared libraries with their own build. The build enables nothing under the GPL, nothing non-free and no network component, and only the small set of readers and decoders the project needs. `tools/build/build_ffmpeg.sh` builds it, with the AV1 decoder dav1d inside it. `cmake/FFmpeg.cmake` finds the result in the dependency cache and defines `ZOHAR_HAVE_FFMPEG`.

The library is optional. When it is absent, every decoding function of the module is a stub: `zv_available` returns false, the openers return null (closing the file they were given) and the picture calls report the end of the movie. The program then runs without movies. `zv_pss_probe`, which only looks at the first bytes of a file, works in both builds.

On Linux and macOS the program finds the libraries through a run path recorded at build time. On Windows they are copied beside every program of the build and beside the program in a release archive.

## Formats

| Format | What it is | Read by |
| --- | --- | --- |
| PSS | The games' full-screen movies: an MPEG-2 program stream in packs of 16 KiB, with one MPEG-2 video stream and one ADPCM sound stream in a private stream | `zv_pss_open`, with the module's own pack reader and the library's MPEG-2 video decoder |
| IPU | The console's picture stream: a sequence of intra-coded MPEG-2 pictures without sound, starting with the text `ipum`. Episode I uses it for short movies such as a logo | `zv_open`, with the library's IPU reader and decoder |
| Matroska or WebM with AV1 or VP9 video | Replacement movies | `zv_open` |
| MPEG-1 or MPEG-2 video, alone or in a program stream | Replacement movies | `zv_open` |

The library is also built with readers for Ogg and FLAC and decoders for Opus, Vorbis and FLAC sound, but the module reads only the video stream of a movie (see [Sound](#sound)).

## Pictures

Both decoders give pictures as a `ZvPicture`: width, height, RGBA bytes and the index of the picture (0 for the first). The bytes are valid until the next call on the movie.

The RGBA pictures are ready to become runtime images of the renderer (see [Rendering](render.md)). Their alpha byte is 128, not 255. The console's blending counts alpha from 0 to 128, with 128 meaning fully opaque, and the renderer keeps that scale so that game code can blend movie pictures exactly as it blended them on the console.

Video arrives as planar YUV, brightness and two colour planes, at full, half or quarter colour resolution (4:4:4, 4:2:2 or 4:2:0). The module converts it to RGB with the matrix of standard-definition video and the studio range of values, or the full range when the picture says it uses it. Any other picture format ends the movie with `Z_ERROR_UNSUPPORTED`.

## The general decoder

The general decoder reads every movie except the games' program streams.

| Function | What it does |
| --- | --- |
| `zv_available` | True when the program was built with the movie decoding library |
| `zv_open(file, params)` | Opens a movie from a file of the virtual file system (see [Packs and the file system](files.md)). It takes the file: `zv_close` closes it |
| `zv_open_memory(data, size, params)` | The same for bytes in memory. The bytes are not copied and must stay valid and unchanged until `zv_close` |
| `zv_info` | Width, height, the frame rate as a fraction and the picture count the container states, or -1 when it does not say |
| `zv_next_picture` | 1 with a picture, -1 at the end, a `ZError` below -1 on damage |
| `zv_close` | Frees the movie and its file |

`ZvOpenParams` holds the kind of movie (`ZV_KIND_AUTO`, `ZV_KIND_PSS`, `ZV_KIND_IPU`) and whether to loop. With `ZV_KIND_AUTO` the first four bytes decide: `ipum` selects the IPU reader, a pack start code (`00 00 01 BA`) the MPEG program stream reader, and anything else is left to the library's own probing. That probing is how a replacement movie in Matroska or WebM opens through the same call. The decoder reads through callbacks on the file or the memory, takes the best video stream, ignores the others, and seeks back to the start at the end of a looping movie.

## The program stream decoder

The games' full-screen movies need more than pictures. Their sound has to reach the game's own sound driver in its original form, and the library's program stream reader does not deliver the private stream that carries it. The module therefore reads these files itself and uses the library only to decode the video.

| Function | What it does |
| --- | --- |
| `zv_pss_probe(file)` | True when the file starts with a pack start code. It leaves the file open |
| `zv_pss_open(file, params)` | Starts the decoding thread and returns once the first picture is decoded, or null when the file is not a movie of this kind. It takes the file, and closes it on failure too. Of the parameters only `loop` is used |
| `zv_pss_info` | Size and frame rate. The picture count is always -1, since a program stream does not state it |
| `zv_pss_next_picture` | The next picture in display order, waiting for the decoding thread when it is not ready |
| `zv_pss_audio_info` | The sound header of the audio stream (`ZvPssAudioInfo`), or `Z_ERROR_NOT_FOUND` when the movie has none |
| `zv_pss_next_audio_block` | The next audio packet's part of the sound body, with its position in the body and its time stamp |
| `zv_pss_read_audio` | Copies up to a given number of sound body bytes in file order |
| `zv_pss_audio_total` | The number of sound body bytes the file really holds |
| `zv_pss_close` | Stops the thread and frees the movie and its file |

A game opens a movie file by first asking `zv_pss_probe`. A program stream goes to `zv_pss_open`, anything else to `zv_open`. Because the probe leaves the file open and either opener takes it, the game does not need to know in advance which kind of file a path holds. This is what lets a replacement movie in another container take the place of a program stream movie at the same path.

### The pack reader

A program stream is a sequence of packs. Each pack starts with a pack header and holds whole PES packets, the units of the MPEG-2 systems standard that carry pieces of one stream with optional time stamps. In the games' movies every pack is 16384 bytes (`ZV_PSS_PACK_SIZE`), and the file ends with the program end code.

`zv_pss::PackReader` walks those packs and returns the next packet of a wanted kind (video streams `0xE0` to `0xEF`, or private stream 1, `0xBD`) with its payload, its presentation and decoding time stamps in 90 kHz ticks and its offset in the file. It is written from the MPEG-2 systems standard. Several readers may share one file, each keeping its own place, which is how pictures and sound are read independently.

`zv_pss::AudioReader` takes the private stream packets whose first four payload bytes are the tag of ADPCM channel 0 (`FF A1 00 00`). The first such packet carries a sound header, which `zv_pss_audio_info` returns:

| Field | Meaning |
| --- | --- |
| `format` | `ZV_PSS_AUDIO_FORMAT_ADPCM` (`0x10`) in the games' movies |
| `sample_rate`, `channels` | As stated by the stream |
| `interleave` | Bytes of one channel before the next channel's bytes |
| `loop_start`, `loop_end` | -1 for none |
| `body_size` | The size the stream announces. A file may hold less, which `zv_pss_audio_total` reports by walking every pack once |

### The decoding thread

Decoding MPEG-2 video takes long enough that a game frame should not wait for it. `zv_pss_open` starts a worker thread that reads the first video stream of the file, cuts it into pictures with the library's MPEG-2 parser and decodes them. The worker stays one picture ahead of the caller: a decoded picture waits in a queue, and the worker holds at most one more. `zv_pss_next_picture` takes the queued picture, waiting only when the worker has fallen behind.

At the end of the stream the worker flushes the parser and the decoder so that the last pictures come out. A picture the decoder rejects is skipped, and the pictures after it still decode. A picture of another size than the first ends the movie with `Z_ERROR_UNSUPPORTED`, because the caller was told one size and has an image of that size.

## Sound

The module decodes no movie sound. It moves sound to whoever can play it, in the form that player expects.

For a program stream movie, the sound is ADPCM in the same 16-byte block layout that the sample data of the audio module uses. `zv_pss_read_audio` and `zv_pss_next_audio_block` hand those bytes out as they are in the file, and the game passes them to its own sound driver. The driver writes them into the voice bank's sound memory and plays them on its stream voices, as it did on the console. Pictures and sound are read independently, so a game may read the sound as far ahead of the pictures as its driver needs. The sound calls run on the caller's thread with their own reader. A looping movie starts both over at their ends, each on its own, and the sound positions start again at 0. A movie without sound ends its sound instead of looping it.

```mermaid
flowchart LR
    F[Movie file in a pack] --> P[zv_pss pack reader]
    P -->|video packets| W[Decoding thread] -->|RGBA pictures| G[Game] --> R[Renderer]
    P -->|ADPCM bytes| G
    G -->|driver calls| B[Voice bank sound memory and stream voices] --> D[Audio device]
```

The voice bank and its stream voices are described in [Audio](audio.md). Because the sound plays on the bank, a game can also let its frame clock follow the bank's mixed frames while the movie runs, so that pictures keep pace with the sound. Episode I does this.

The general decoder reads only the video stream. A replacement movie therefore plays without its own sound track, and an IPU movie has none.

## The sound of Sofdec movies

The full-screen movies of Episode II are MPEG-1 system streams in packs of 2 KiB (Sofdec files, `.sfd`). `zv_open` reads their pictures. Their sound is not decoded by the video library. A movie carries it twice: stream `0xC0` is an ADX file in stereo at 48 kHz and stream `0xC1` is Dolby Digital. `zv_sfd_audio_open` takes a second handle of the file and walks its packets for one stream. `zv_sfd_audio_read` hands out the stream's bytes in file order, which for `0xC0` is the ADX file the game's sound system decodes (the movie player of Episode II feeds it to the stream player of its sound system). The reader keeps its own place in the file, so the sound may run ahead of the pictures. It reads packets with MPEG-1 headers (buffer size field, time stamps, stuffing) and, for files that carry them, MPEG-2 style headers, and takes a packet that the file cuts short as far as it goes. A file that is not an MPEG-1 system stream, or has no such stream, gives null.

## Replacement movies

A replacement movie is a file at the same path as a game's movie in an override, a folder or pack that the file system mounts above the game's data packs for mods and translations (see [Packs and the file system](files.md)). When the game opens the path, the file system gives the override's file. If that file is not a program stream, `zv_pss_probe` says so, the game opens it with `zv_open`, and the library's probing recognises its container. AV1 and VP9 in Matroska or WebM are the formats the build is meant for.

## Things to know before changing it

- Calls on one movie are for one thread. The program stream decoder's own thread touches only the shared queue, under the movie's mutex.
- The openers take ownership of the file, including on failure. A caller must not close a file it has handed to an opener.
- A damaged stream gives `Z_ERROR_CORRUPT` from the next picture or sound call, and a read error of the file is passed on.
- Enabling another format in the library means changing `tools/build/build_ffmpeg.sh`. Every added component must stay outside the GPL and outside non-free code, and its license must be listed with the third-party dependencies.
- The module registers no settings.

## How it is checked

The tests need a build with the decoding library and the user's converted game data, and are skipped without them, because no movie can be part of the repository. One decodes a small IPU movie to its end and checks that a second decode gives the same pictures. The other checks program stream movies against an independent reading of the file in the test: picture counts, the sound header, sound read in odd pieces, looping, and closing in the middle of decoding without hanging. A further test (`test_zv_sfd`) builds an MPEG-1 system stream in memory, reads the wanted audio stream with reads of every size and compares it with what went in. With the user's converted disc 1 of Episode II it also checks the length of a real movie's ADX stream against its header, and is not skipped without the data.
