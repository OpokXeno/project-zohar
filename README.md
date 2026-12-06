# Project Zohar

Project Zohar is an unofficial PC port of the *Xenosaga* trilogy for the PlayStation 2: *Episode I: Der Wille zur Macht*, *Episode II: Jenseits von Gut und Böse*, and *Episode III: Also sprach Zarathustra*. A single program (`zohar`) runs each game natively on Linux, Windows, and macOS from data converted from your own discs.

> **No game data is included in this repository or in any release.** You need your own legally obtained copy of the games. Project Zohar is an independent project and is not affiliated with the games' developers or publishers.

## Features

All enhancements are off by default, so out of the box the games look and play like the originals. Everything below can be configured from the in-game settings menu or the launcher.

### Display and graphics
- Internal resolutions from original (`512x448`) up to `4K` or your native window size.
- Widescreen and ultrawide aspect ratios (`4:3`, `16:10`, `16:9`, `21:9`, `32:9`) with adjustable HUD.
- High frame rates (up to 240 FPS, or unlocked), updating movement, animation, cameras, and input every frame rather than interpolating from 30 FPS.
- Optional visual upgrades: per-pixel lighting, dynamic shadows, ambient occlusion, bounce light, anti-aliasing, mipmaps and anisotropic filtering, and a lot more.

### Gameplay and quality of life
- Periodic autosaves stored in their own slot, plus an optional Save Anywhere setting.
- Fast forward and an automatic battle speed multiplier.
- Separate volume sliders for master, music, sound effects, voices, and movies, plus live audio device switching.
- PS2 save import and export in the launcher (`.mcd`, `.mc2`, `.bin` memory card images, folder memory cards, `.psu`, and `.max`).
- Keyboard, mouse, and gamepad remapping with per-game profiles, button combos, hold/toggle/turbo modes, stick calibration, and automatic PlayStation or Xbox button prompts.

### Modding and tools
- Built-in mod manager.
- Replace textures with PNGs (including HD textures up to 8192px and a texture dumper), 3D models with glTF, audio with WAV, movies with MKV, and text, translations, or game data tables (items, enemies, shops) with CSV files.
- In-game debug overlay (`F1`) with a free camera (`F9`), scene and script inspectors, and render views.

## Getting started

### Requirements
- A GPU or integrated graphics with **Vulkan**, **Direct3D 12**, or **Metal** drivers.
- On Windows, the [Visual C++ Redistributable (x64, 2015–2022)](https://aka.ms/vs/17/release/vc_redist.x64.exe).
- The game uses about 400 MB of RAM, so it's recommended to have more than that.
- Your own disc image(s) of the game you want to play.

### Converting your disc and playing
1. Unpack a release archive (or build from source below) and run `zohar`.
2. In the launcher, pick your disc image and click **Convert**. For Episode II & III, you can convert Disc 1 and Disc 2 in any order, or start playing with Disc 1 and add Disc 2 later.
3. Click **Play**.

In-game shortcuts: `Escape` (or Guide) opens Settings, `Tab` (or Share/Touchpad) toggles or holds fast forward, `F11` cycles fullscreen, and `F1` toggles the debug overlay. See [From a disc to a running game](docs/guide/getting-started.md) for default keyboard controls, save paths on Windows/macOS, and troubleshooting.

## Building from source

Requirements: CMake 3.25+, Ninja, Clang, and Git (Python 3 runs the automated checks). On Linux, building SDL from source requires the windowing and audio development packages listed in [docs/guide/building.md](docs/guide/building.md).

```sh
sh tools/build/build_ffmpeg.sh   # optional: builds FFmpeg once for movie playback
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

The first configure downloads the pinned third-party libraries automatically. Built binaries are placed at `build/dev/app/zohar`, `build/dev/tools/zconv`, and `build/dev/tools/zmod`.

See [docs/guide/building.md](docs/guide/building.md) for other presets (`debug`, `release`, `asan`), Windows and macOS instructions, and building a release archive.

## Documentation

- [From a disc to a running game](docs/guide/getting-started.md): setup, supported discs, controls, and saves
- [Running the program](docs/guide/running.md): settings, display and graphics options, input profiles, and CLI options
- [Modding guide](docs/modding/README.md): installing mods and creating your own
- [Building](docs/guide/building.md): build requirements, presets, platform notes, and packaging
- [Full documentation index](docs/README.md): architecture, base layer, Episode I and II technical docs, and tools
- [CONTRIBUTING.md](CONTRIBUTING.md): contribution guidelines and legal rules

## License

Project Zohar is licensed under the MIT License; see [LICENSE](LICENSE). Third-party components retain their own licenses and are listed in [licenses/README.md](licenses/README.md) (FFmpeg is built as replaceable LGPL shared libraries).
