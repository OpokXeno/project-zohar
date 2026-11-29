# Movies

A movie of either game can be replaced by any video file in the Matroska format (`.mkv`, or WebM, which is the same format). The new movie may have any size and any frame rate, so you can put in an upscaled version of a cutscene, a re-edited one or a completely new one. The game plays the file as you made it.

[← Back to Modding](README.md)

## Where a movie goes

A movie lives in `movies/`, in the folder of the game path of the movie, always named `movie.mkv`:

| Game | Example |
| --- | --- |
| Episode I | `movies/data/movie/mpeg2/1004_1.pss/movie.mkv` |
| Episode II | `movies/movie/s020100.sfd/movie.mkv` |

`zmod extract` writes each movie there with its sound, in a file that video players and editors open. The video is copied without any loss of quality (it stays MPEG-2 or MPEG-1; the short silent movies, such as logos and the screens on a map, become the lossless FFV1), and the sound is FLAC, also lossless.

## What a new movie may be

| | Works | Not read |
| --- | --- | --- |
| Video | AV1, VP9, FFV1, MPEG-1, MPEG-2, with YUV colour (4:2:0, 4:2:2 or 4:4:4, 8 or 10 bits) | H.264, video stored as RGB (`gbrp`, as FFmpeg calls it) |
| Sound | Opus, Vorbis, FLAC, PCM, any rate, mono or stereo | AAC |
| Size and rate | Any: 1920 x 1080 or 4K, 30 or 60 frames a second | |

A good choice is AV1 or VP9 video with Opus sound, the usual pair of a WebM file.

How it plays:

- A full-screen movie is shown as large as it fits without changing its shape, with black around it. A 16:9 movie fills a wide picture and has black bands in a 4:3 one.
- The movie starts its sound with its first frame and ends when its frames end. In Episode II it also waits for its sound to end, because the sound of a few of its movies is longer than their frames.
- The game shows the captions of its movies at fixed times from the start of the movie. Cut or stretch a movie and its captions no longer line up. Episode II's captions are text tables you can edit ([Text](text.md)).

## Upscaling a movie

With FFmpeg installed, this turns the extracted cutscene into a 1440 x 1080 AV1 movie with Opus sound:

```text
ffmpeg -i my-tree/movies/data/movie/mpeg2/1004_1.pss/movie.mkv -vf scale=1440:1080:flags=lanczos -c:v libsvtav1 -pix_fmt yuv420p -c:a libopus new.mkv
```

This cutscene is 512 x 448 pixels, the size the console drew for a 4:3 television, so its pixels are wider than tall and the game shows it at 4:3. 1440 x 1080 with square pixels is 4:3 too, so it keeps its shape. A video upscaler works too: export its result in one of the formats above. Keep `-pix_fmt yuv420p`: it makes FFmpeg store the colour as YUV, and without it some inputs give RGB video, which the game cannot play.

Then put the result into your mod at the movie's place, under the name `movie.mkv`:

```text
my-mod/movies/data/movie/mpeg2/1004_1.pss/movie.mkv
```

If you put the new file in your extracted folder instead, `zmod diff` copies it into the mod.

## Checking

`zmod check` opens every `movie.mkv` of a mod and reports one whose first frame or sound does not decode:

```text
error: movies/data/movie/mpeg2/1004_1.pss: movie.mkv: its first picture does not decode (-7)
```

Encode the movie again in a format from the table above.

Movies are large. A mod with movies is best shared as a `.zpk` pack ([Sharing a mod](sharing.md)).

## More detail

[Movies](../base/video.md#replacement-movies) describes how a replacement is played and drawn. [Episode I's movies](../x1/movies.md#replacement-movies) and [Episode II's movies](../x2/movies.md#replacement-movies) describe each game's part.
