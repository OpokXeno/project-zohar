# Movies

Episode III plays full-screen story movies at fixed points of the story and looping background movies on the title screen, both stored as `.sfd` files in `mov\`. Its system library also includes an `ipum` intra-coded picture stream player (`xglMovie*`), kept whole on the video service even though no game screen calls it. All movies are decoded by the base's movie module and drawn through the render services.

The story movie player is game code of Episode III in `games/x3/src/main/moviePlayer.c` and `games/x3/src/main/game_movie.c` (with the developer list in `src/main/movieList.c` and the title background clips in `src/ov01/title.c`). The picture stream player lives in `src/main/xgl_1.c` with the module's side in `games/x3/port/x3_movie.c` and `port/x3_picture.c`. The base's module is described in [movies (zv)](../base/video.md).

[← Back to Episode III](README.md)

## Story movies

A story movie is a `.sfd` file in `mov\` holding an MPEG-1 video stream, a two-channel ADX audio stream (stream `0xC0`), and optionally a 5.1 AC-3 stream. Scripts start a story movie through the `mpeg2` native (`x3_scriptMoviePlay` in `src/main/scriptCommandNatives.c`), which passes the movie name to `x3_moviePlayWithCaptions`. The developer movie viewer (`x3_movieListScreen` in `src/main/movieList.c`) reads `mov/sfd.lst` and plays any chosen entry through the same function, with Square toggling the Dolby Digital flag and L1/R1 adjusting volume (`0..127`).

### The scene

`x3_moviePlayWithCaptions` in `src/main/game_movie.c` runs a story movie from start to end:

1. It waits for pending CD reads, loads font 0, sets the player dimensions to 512 x 320, allocates the caption work buffer (`0x44000` bytes), clears depth, blacks the screen (`x3_movieClearGsMemory`), pauses music slot 0, and appends `.sfd` (`x3_gameMovieSuffix`) to the movie name.
2. It reads and converts the caption script `mov/<language>/<name>.txt` (`x3_captionLoadFile`). Episode III uses two caption formats:
   - **Text scripts** (`x3_caption_convert`, `x3_captionStepText`). Each entry starts with a timestamp in minutes, seconds and frames (a leading `+` makes it relative to the previous entry), followed by text. A backslash continues the caption on another line, and `[base/ruby]` expands into inline ruby annotation tags. Each line is measured and centred, and drawn when `x3_gSaveImage.subtitlesOn` is set.
   - **`"mono"` scripts** (`CAPTION_MAGIC_MONO`, `x3_captionConvertMono`, `x3_captionDrawCues`). Scripts starting with `"mono"` compile into 16-byte cue records holding a start frame, `(x, y)` coordinates, fade-in, hold and fade-out durations, and an offset into the caption buffer. Cues at `(0, 0)` load and decode 512 x 320 PNG caption images (`mov/<language>/<image>.png`, drawn at line 55 by `x3_captionDrawImage`). Cues at other coordinates draw fading text overlays when subtitles are enabled.
3. It sets up `MoviePlayerRecord` at origin `(0, 55)` with the Dolby Digital flag (`x3_gSaveImage.unmodeled_0029[0]`), opens the movie with `x3_moviePlayerStartFile`, switches the display environment, sets the frame length to one display field (`x3_gVsyncsPerFrame = 1`, 59.94 fields a second), and sets a 32-frame input delay.
4. Each frame it calls `x3_moviePlayerFrameStep`, which advances the player, writes depth-zero and black letterbox bands above line 55 and below line 375 whenever a picture is shorter than 321 lines (`moviePlayerFillShortFrame`), and draws active captions (`x3_captionPlayIndex`). Pressing Start pauses the movie with a 32-frame lockout. While paused, Start resumes, Triangle skips, and the soft-reset chord aborts playback. If playback returns an error, the error prompt lets Circle replay (`choice = 1`) or Triangle skip.
5. At the end it releases the player handle, puts `x3_gVsyncsPerFrame` back to 2, restores the display environment, reloads font 1, releases any `"mono"` PNG caption images and pool buffers, and resumes sound slot 0.

### Title background movies

The title screen (`src/ov01/title.c`) drives `moviePlayer.c` directly to play `mov\titlebg1.sfd` through `titlebg3.sfd` behind the 3D title scene. It sets the dimensions to 512 x 448 with `origin_y = 20` and `volume = 0`, starts on clip 1, and whenever `x3_moviePlayerUpdate` reports the clip finished, `x3_titleAdvanceMovie` picks one of the two successor clips randomly from `"231312"` and starts it seamlessly.

### The player

`MoviePlayer` (`src/main/moviePlayer.c`) keeps one active movie (`zv_open` with `ZV_KIND_AUTO`), its runtime `ZrImage`, its size and frame rate, frames elapsed, pictures taken, pause/end/error flags, and sound state. The movie path is `x3_gMoviePathPrefix` (`mov\`) plus the name with `/` converted to `\`, up to 256 bytes.

**Pictures.** Game frames run at 59.94 a second, and each movie declares its own rate as `rate_num / rate_den`. After each frame, the picture due is `frames * 1000 * rate_num / (rate_den * 59940)`. The player pulls pictures from the decoder until `pictures` passes that count, updates its `ZrImage` with the last decoded frame, and draws it at `(origin_x, origin_y)` with `x3_picture_black_sides` keeping the sides black on a wider picture. End of stream marks the pictures ended, and a decode error logs and returns `-1` to the scene.

**Sound.** A story movie carries a two-channel ADX stream on stream `0xC0` and may also carry a 5.1 AC-3 stream. The console sent AC-3 to digital optical output when the Dolby Digital flag was set. The module has no digital output and always plays the ADX stream, at full volume when the Dolby Digital flag is on and through `x3_seVolumeCurve(volume)` otherwise. `zv_sfd_audio_open` and `zv_sfd_audio_read` extract the ADX bytes in 4096-byte pieces, keeping 32 KiB (about 0.6 seconds) ahead of output, and feed them to a dedicated `X3SndStream` acquired from the sound system's six-stream pool (`x3_snd_stream_create`, tagged `ZA_GROUP_MOVIES`, see [sound](sound.md#adx-streams)). Sound starts with the first decoded picture, pauses with the movie, and stops on close. Playback finishes once both pictures and sound are done, waiting at most 240 game frames (4 seconds) after the last picture. A movie without an ADX stream plays silent with a warning.

**The clock follows the sound.** While a movie with sound plays, `moviePlayer.c` instructs the base's frame clock to follow the samples mixed by the voice bank (`zgs_sound_clock_follow(movie, 1, x3_snd_bank)` in `engine/zgs_sound_clock.h`). Picture and sound stay locked on host hardware, and player speed-up is suppressed during voiced movies ([game speed](../base/runtime.md#game-speed)). In deterministic stepped runs, the session mixes the voice bank per logic frame for the same ratio.

### Replacement movies

A mod replaces a movie with its editable Matroska or WebM form, `movies/<path>/movie.mkv` (key `<path>.edit\movie.mkv`), as described in [replacement movies](../base/video.md#replacement-movies). `x3_moviePlayerStartFile` checks `zv_movie_form` through the game's file layer and treats either a found form or any non-MPEG-1-system-stream file at the movie's path as a replacement. Replacements play through the same scene, captions, pause and skip handling with three differences:

- **Pictures by timestamp.** Each frame queries `zv_picture_at` at `frames * 1001000000 / 60000` microseconds, so any frame rate plays at its own pace. Caption timestamps count in `30000 / 1001` fps frames, derived from each picture's presentation time.
- **Fitted at display aspect.** The decoded picture is uploaded at its native resolution and fitted into the movie area across the full wide picture (`x3_frame_picture_extend`) by its display aspect (`zv_fit_picture`), surrounded by black (`x3_picture_black`).
- **Sound.** The replacement's audio track is opened on a second handle (`zv_sound_open`) and fed as 48 kHz 16-bit stereo PCM frames (`x3_snd_stream_start_pcm`) in 1024-frame pieces, keeping 28,800 frames (about 0.6 seconds) ahead of output in `ZA_GROUP_MOVIES`, with the same pause, volume, end and audio-clock rules as ADX. A replacement without a decodable audio track plays silent.

Movie export and import live in `games/x3/convert/x3_movie_form.cpp` (hooked via `ZGameModding` in `convert/x3_modding.cpp`). Exporting a story movie (`00 00 01 BA`) copies its MPEG-1 video stream unchanged (`ZV_EXPORT_COPY`) with a 4:3 display aspect and decodes its `0xC0` ADX stream with `adx_decode_stream` (`convert/x3_sound_forms.cpp`) into FLAC inside `movie.mkv`, omitting AC-3. Exporting an `ipum` picture stream re-encodes its frames losslessly as FFV1 at `30000 / 1001` pictures a second. Importing a mod's `movie.mkv` checks it with `zv_check_movie`, and the game plays the `.mkv` file directly at runtime.

## Picture stream player (`xglMovie*`)

`src/main/xgl_1.c` preserves the system library's `ipum` picture stream player (`x3_xglMovieOpen`, `x3_xglMoviePlay`, `x3_xglMovieRewind`, `x3_xglMovieIpuReset`, `x3_xglMovieInfoInit`), backed by `port/x3_movie.c`. No screen in Episode III calls these functions, because all movies in the game use `moviePlayer.c`, and the code is kept intact alongside the memory-card start-up in `xgl_1.c`.

`port/x3_movie.c` manages a 20-slot table keyed by the address of the caller's work record:

- `x3_movie_open` opens a file (`ZV_KIND_IPU`) and `x3_movie_open_memory` opens an `ipum` buffer in place. When any mod provides `.mkv` overrides (`zfs_has_extension`), memory opens resolve the source path via `zgs_loaded_path` and play a matching `movie.mkv` form in its place.
- `x3_movie_next` decodes the next picture into the slot's `ZrImage`, applies the two dark-pixel alpha thresholds (`0` below `threshold0`, `0x40` below `threshold1`), and optionally copies the pixels to the caller's buffer when not replaced by a resized form.
- `x3_movie_rewind` reopens the decoder while keeping the existing image, `x3_movie_image` returns the current `ZrImage`, and `x3_movie_close` releases the decoder and image.

## Limits

- Only one story or title movie plays at a time.
- AC-3 5.1 streams are never decoded. With Dolby Digital enabled, the stereo ADX stream plays at full volume.
- The `xglMovie*` picture stream table holds at most 20 open slots and produces no sound.

## How it is checked

The base video module and movie form round trips are tested in `tests/test_zv_pss.cpp`, `tests/test_zv_sfd.cpp`, `tests/test_zv_movie_sound.cpp` and `tests/test_movie_forms.cpp` ([movies (zv)](../base/video.md#how-it-is-checked)). The ADX stream decoder and fed stream player used by story movies are covered by `tests/test_x3_sound.c` ([sound](sound.md#how-it-is-checked)).
