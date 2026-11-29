# Movies

Episode II plays two kinds of movie. The story movies are full-screen, with pictures and sound, and the game plays them at fixed points of the story. The event movies are small, silent, and shown on monitors that a cut scene places in its scene. Both are decoded by the base's movie module and drawn through the render services.

The movie player is game code of Episode II in `games/x2/src/main/movie_player.c` (story movies) and `games/x2/src/main/game_movie.c` (the story movie scene), with the module's side in `games/x2/port/x2_movie.c` (event movies) and `x2_picture.c`. The base's module is described in [movies (zv)](../base/video.md).

[← Back to the index](README.md)

## Story movies

A story movie is a file of the movie folder (`.sfd`) that holds an MPEG picture stream and an ADX sound stream of two channels. The resource script of a place can start one with the `;mpeg2` command, and a script can start one with the `mpeg2` call of the `runtime` group ([files and resources](files-and-resources.md#the-resource-script-of-a-place)).

### The scene

`x2_GameMpeg2Play` in `game_movie.c` runs a movie from start to end.

1. It reads the movie's caption file, `<movie folder><language code>/<movie name>.txt`, into a buffer. The language code is the two letters of the caption setting ([files and resources](files-and-resources.md#the-places-script-and-its-library)). A caption entry is a time stamp in minutes, seconds and frames (a leading `+` makes it relative to the previous one) followed by the text. A backslash starts another line of the same entry, and the text may carry ruby, the small annotation above a letter, in the form `[base/ruby]`.
2. It sets up the movie's render buffer (with an extra block when the Dolby Digital option of the save image is on) and starts the movie with `x2_moviePlayerStartFile`.
3. It sets the frame length to one display field, so that the movie's pictures are timed against 59.94 frames a second, and sets an input delay of 32 frames.
4. Each frame it calls `x2_moviePlayerUpdate`, prints the caption whose time has come, and sleeps. The pad can pause the movie, and Triangle skips it, which makes a fade out of one frame.
5. At the end it puts the frame length back to two fields. The movie's closing fade out is skipped on some places that keep the screen as it is, and every other place fades out.

### The player

`MoviePlayer` keeps the open movie (`zv_open` with the automatic kind), its image, its size and rate, the frames played, the pictures taken, the pause and end flags and the sound.

**Pictures.** The game's frames are 59.94 a second, and a movie states its own rate as a ratio. After each frame the picture that is due is `frames × 1000 × rate_num / (rate_den × 59940)`. The player takes pictures from the decoder until the count passes that number, and the last picture taken goes into an image of the render services, drawn over the whole picture (`x2_picture_draw`). A decoder that reports the end ends the movie. An error in the stream stops it with a log line and returns an error to the scene.

**Sound.** A movie file carries its sound twice, as an ADX stream of two channels and as an AC-3 stream of 5.1. The original played the ADX stream through its movie library at the volume of the game's volume curve, and with the Dolby Digital option on it created an extra stream object and set no volume, which sent the AC-3 stream to the console's digital output. The module has no digital output and plays the ADX stream in both cases, at full volume when the option is on. The video module reads the bytes of the stream out of the file (`zv_sfd_audio_read`), and the player feeds them to a stream player of the sound system ([sound](sound.md#adx-streams)) in pieces of 4096 bytes, keeping about 32 KiB (0.6 seconds) of the stream ahead of the output. The sound starts with the first picture, holds with the pause and stops with the close. The movie ends when the pictures and the sound are both done, because the sound of a few movies is longer than their pictures, and at most 240 frames (4 seconds) after the last picture. A movie without a usable sound stream plays silent, with a warning.

The game's two sound slots hold both stream players, and they are stopped while a movie plays, so the movie takes the stream player of slot 1 and gives it back when it ends.

**The clock follows the sound.** On the original, the display and the sound chip kept their ratio; on a PC they do not. While a movie with sound plays, the player asks the base's clock to follow the sound that the voice bank has mixed (`zgs_sound_clock_follow`, `engine/zgs_sound_clock.h`). A frame then lasts until the bank has mixed that many output samples, and picture and sound cannot drift apart. In the deterministic clock mode of automated runs the clock is not used and the session mixes the bank by the logic frame, which gives the same ratio.

The clock's audio mode also keeps the player's speed-up (fast forward and battle speed, see [threads, clock and float mode](../base/runtime.md#game-speed)) from changing a movie with sound: it plays at its own pace, and the fast-forward mark is hidden meanwhile. The silent movies inside scenes speed up with the scene.

The movie's path is the movie folder prefix plus the name with `/` turned into `\`, at most 256 bytes.

### Replacement movies

A mod replaces a story movie with its editable form, `movies/movie/NAME.sfd/movie.mkv` in a mod folder (the key `movie\NAME.sfd.edit\movie.mkv`), in Matroska or WebM ([movies in the base](../base/video.md#replacement-movies)). `x2_moviePlayerStartFile` opens the form in the movie's place when a mod holds one (`zv_movie_form`), through the game's file layer; a file of another kind than a system stream at the movie's own path is a replacement as well. A replacement plays as the movie, through the same scene, captions, pause, skip and end, with these differences:

- **Pictures by their time.** After each frame the player takes the picture due at the frames played times 1001 / 60000 seconds (`zv_picture_at`), so a movie of any rate plays at its own pace, and the pictures end when the last one's time is over. The caption times count in pictures of the game's own movies: the player gives the captions the picture of 30000 / 1001 a second that starts where the shown picture does.
- **The whole picture at its own size.** The image holds the picture at its own size, and the renderer samples it at the output's size. It is drawn as large as it fits the whole picture by its display aspect, in the middle, over a wider picture too, with black around it (`x2_picture_black`). The exports of the game's movies state the 4:3 shape their pictures fill, so they lie where the movies lay.
- **Sound.** The player opens the form's sound track on a second handle (`zv_sound_open`) and feeds its 48 kHz stereo frames to the same stream player of slot 1 that it takes for a movie's ADX stream, started as a stream of frames (`x2_snd_stream_start_pcm`, [sound](sound.md#adx-streams)), about 0.6 seconds ahead of the output in pieces of 1024 frames. The stream plays at the movie's volume in the movies' mix group, starts with the first picture, holds with the pause and stops with the close, and the frame clock follows it, as for the game's movies. The movie ends when its pictures and its sound are both done. A replacement without a sound track plays silent.

An event movie of a monitor, an IPU file, is replaced the same way by `movies/<path>/movie.mkv`, whether the cut scene opens the file or its bytes in memory (the module finds the file's path by the note the file layer kept for those bytes, `zgs_loaded_path`). Its pictures come one a call as the movie's, and its pictures are not copied into the caller's buffer, which has the size of the game's movie. Without a form in any mod (`zfs_has_extension` finds no `.mkv` above the game's packs) nothing is looked up for bytes in memory.

The export of the game's movies (`games/x2/convert/x2_movie_form.cpp`, through `ZGameModding.export_forms`) writes a story movie as Matroska with its MPEG-1 video stream copied and its ADX stream decoded as the stream player decodes it (`adx_decode_stream`, `x2_sound_forms.h`) into FLAC. The Dolby Digital copy of the sound, which the player never plays, is left out. An event movie's pictures are decoded and written again without loss in FFV1, at 30000 / 1001 pictures a second. `zmod extract` writes the export as `<path>.edit/movie.mkv` ([modding: movies](../modding/movies.md)); played back unedited, a story movie's export gives the same picture as the movie at the frames compared, the same end (362 frames for `s020100`) and a sound that `zaudcmp` passes against the game's ([movies in the base](../base/video.md#how-it-is-checked)).

## Event movies

A cut scene can show a movie on a monitor, a quad in the scene that has a movie in its record. The cut scene system keeps 16 monitors ([field](field.md#cut-scenes)) and the movie test of the debug menu has four more. The movies are `ipu` files: a stream of pictures in the console's picture decoder format, without sound.

`port/x2_movie.c` holds what the module adds to the monitor's work record: the open decoder and the image with the current picture, in a table of 20 slots keyed by the address of the work record. The records themselves carry no host objects.

- `x2_movie_open` opens a file (`ZV_KIND_IPU`) or `x2_movie_open_memory` opens bytes in memory that the decoder reads in place, and creates the image.
- `x2_movie_next` decodes the next picture into the image. The two thresholds of the original's decoder decide the transparency: a pixel whose red, green and blue are all below the first threshold becomes transparent black, a pixel whose components are all below the second gets alpha 0x40, and every other pixel keeps alpha 0x80. When the caller gives a buffer, the picture's pixels are also copied there.
- `x2_movie_rewind` opens a fresh decoder on the same file or bytes and keeps the image and its picture.
- `x2_movie_image` returns the image for the monitor's draw (`x2_cfeEntryDrawMovie` in the cut scene evaluator).

A monitor with the rewind flag rewinds its movie before the cut scene system plays it.

## Limits

- The player plays one story movie at a time. The movie player never plays the AC-3 sound.
- A replacement's sound plays only for a story movie; an event movie stays silent, as the game's are.
- Event movies have no sound. At most 20 are open at once.

## How it is checked

The sound system's tests cover the ADX decoder and the stream player that the movie player uses ([sound](sound.md#how-it-is-checked)). The video module is tested with synthetic movies ([movies (zv)](../base/video.md)). With the user's converted packs, the export of every movie is checked against the movie, and the export of a story movie and a movie of 1920 x 1080 pictures at 60 a second are played in its place in step runs ([movies (zv)](../base/video.md#how-it-is-checked)).
