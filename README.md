# Project Zohar

Project Zohar is an unofficial PC port of the Xenosaga trilogy for the PlayStation 2: *Episode I: Der Wille zur Macht*, *Episode II: Jenseits von Gut und Böse* and *Episode III: Also sprach Zarathustra*. One program, `zohar`, runs each game from data that the player converts from their own disc.

The repository holds no game data. You need your own legally obtained disc of the games.

## Building

Requirements: CMake 3.25 or newer, Ninja, Clang and Git. Python 3 runs the rule checks. On Linux, SDL built from source needs the development packages of the window systems and the audio servers (the list is in `docs/guide/building.md`).

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

The first configure downloads the pinned third-party components. Movies need the movie decoding library, built once with `sh tools/build/build_ffmpeg.sh` before the configure step. The program is then `build/dev/app/zohar` and the converter `build/dev/tools/zconv`.

## Documentation

Start at [docs/README.md](docs/README.md). [From a disc to a running game](docs/guide/getting-started.md) takes a disc to the first picture, and [Building](docs/guide/building.md) covers the build, the presets and the release archive. [CONTRIBUTING.md](CONTRIBUTING.md) holds the rules every contribution follows.

## Layout

| Folder | Contents                                                                       |
| --- |--------------------------------------------------------------------------------|
| `app/` | The program: the launcher, the game session, the settings screens              |
| `base/` | The base that every game module stands on                                      |
| `games/` | One game module per game                                                       |
| `engine/` | Code that several game modules share                                           |
| `tools/` | The converter `zconv`, and development tools |
| `tests/` | The tests                                                      |
| `cmake/` | Dependency pins and the release packaging                                      |
| `licenses/` | License texts of the third-party components                                    |
| `docs/` | The documentation                                                              |

## License

MIT, see `LICENSE`. The third-party components keep their own licenses, listed with their versions in [licenses/README.md](licenses/README.md).
