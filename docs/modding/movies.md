# Movies

A movie of either game can be replaced by any video file in the Matroska format (`.mkv`, or WebM, which is the same format). The new movie may have any size and any frame rate, so you can put in an upscaled version of a cutscene, a re-edited one or a completely new one. The game plays your file itself. Nothing is converted back to the game's format.

[← Back to Modding](README.md)

## Where a movie goes

A movie lives in `movies/`, in the folder of the game path of the movie, always named `movie.mkv`:

| Game | Example |
| --- | --- |
| Episode I | `movies/data/movie/mpeg2/1004_1.pss/movie.mkv` |
| Episode II | `movies/movie/s020100.sfd/movie.mkv` |

`zmod extract` writes each movie there with its sound, which video players and editors open. The pictures are kept exactly as the game has them (MPEG-2 or MPEG-1, or the lossless FFV1 for some pictures) and the sound as FLAC, also lossless.

## What a new movie may be

| | Works | Not read |
| --- | --- | --- |
| Video | AV1, VP9, FFV1, MPEG-1, MPEG-2, with YUV colour (4:2:0, 4:2:2 or 4:4:4, 8 or 10 bits) | H.264, video stored as RGB (`gbrp`) |
| Sound | Opus, Vorbis, FLAC, PCM, any rate, mono or stereo | AAC |
| Size and rate | Any: 1920 x 1080 or 4K, 30 or 60 frames a second | |

A good choice is AV1 or VP9 video with Opus sound, the usual pair of a WebM file.

How it plays:

- A full-screen movie is shown as large as it fits without changing its shape, with black around it. A 16:9 movie fills a wide picture and has black bands in a 4:3 one.
- The movie starts its sound with its first picture and ends when its pictures end (in Episode II, when its sound has ended too).
- Captions of the game's movies keep their times, counted from the start of the movie. Cut or stretch a movie and its captions no longer line up. Episode II's captions are text tables you can edit ([Text](text.md)).

## Upscaling a movie

With FFmpeg installed, this turns the extracted cutscene into a 1440 x 1080 AV1 movie with Opus sound:

```text
ffmpeg -i my-tree/movies/data/movie/mpeg2/1004_1.pss/movie.mkv -vf scale=1440:1080:flags=lanczos -c:v libsvtav1 -pix_fmt yuv420p -c:a libopus new.mkv
```

This cutscene is 512 x 448 pixels shown at 4:3, so 1440 x 1080 keeps its shape. A video upscaler works too: export its result in one of the formats above. Keep `-pix_fmt yuv420p`: without it FFmpeg may store VP9 video as RGB for some inputs, which the game cannot play.

Then put the result into your mod at the movie's place, under the name `movie.mkv`:

```text
my-mod/movies/data/movie/mpeg2/1004_1.pss/movie.mkv
```

`zmod diff` copies it there too, if you replace the file in your extracted folder instead.

## Checking

`zmod check` opens every `movie.mkv` of a mod and reports one whose first picture or sound does not decode:

```text
error: movies/data/movie/mpeg2/1004_1.pss: movie.mkv: its first picture does not decode (-7)
```

Movies are large. A mod with movies is best shared as a `.zpk` pack ([Sharing a mod](sharing.md)), and the launcher copies even a large mod without blocking.

## More detail

[Movies](../base/video.md#replacement-movies) describes how a replacement is played and drawn. [Episode I's movies](../x1/movies.md#replacement-movies) and [Episode II's movies](../x2/movies.md#replacement-movies) describe each game's part.
