# Mods

A mod changes a game's files without touching the packs the converter made. It is a folder or a pack whose files mirror the game's file system, with a manifest at its top. The player keeps the mods of each game in one folder, chooses which are active and in which order, and every session mounts them above the game's packs. Above the mods the program mounts a generated layer: the containers it recomposed from the members the mods replace, the files it imported from the mods' editable forms, and the twins of every file the mods change. The layer is built once for a set of mods and kept in a cache folder.

The mod module is `base/include/zohar/zmod.h`, implemented in `base/services/mod/zmod.cpp`. It knows no game: what it needs of a game's files comes from the game's modding hooks (`ZGameModding` in `base/include/zohar/zgame.h`, [the game module interface](game-module.md#the-modding-hooks)). The program's side, the setting of the active mods, `--mod` and the session's mounts, is `app/mods.cpp`, which also holds the model of the launcher's manager: the list of active ids and its edits, the mods a folder holds (with the ones that name another game) and the conflicts of an enabled set with the mods' names. The functions are the same for the program and for tools: `zmod`, the modding tool ([Modding](../guide/modding.md), [Data packs and tools](../guide/data-packs-and-tools.md#zmod)), extracts the game's files in the layout of a mod, makes a mod from an edited copy, checks a mod against the game's files with these functions and packs a mod folder with `zmod_pack_folder`.

[← Back to the index](README.md)

## The layout of a mod

A mod's root holds `mod.toml` and the game's paths below it, with `/` (or the system's separator) between the parts of a path where the game writes `\`. A pack holds the same keys, with the manifest as the entry `mod.toml`.

| Below the root | What it is |
| --- | --- |
| `mod.toml` | The manifest |
| `data/scene/ST0210.evt` | A whole file: it replaces the game file `data\scene\ST0210.evt` |
| `data/scene/ST0210.a#3` | A member: it replaces member 3 (from 0) of the container `data\scene\ST0210.a` |
| `data/chara/kosmos.xtx.edit/03.png` | A picture: image 3 of the twin of `data\chara\kosmos.xtx`. The folder named like a game path with `.edit` added holds the editable forms of that path, beside the file itself |
| `data/scene/ST0210.a#2.edit/01.png` | Image 1 of the twin of member 2 of that archive |
| `data/chara/kosmos.lex#set.edit/00.png` | Image 0 of the texture set embedded in that model file |
| `data/movie/mpeg2/1004_1.pss.edit/movie.mkv` | A movie in the place of the game's movie `data\movie\mpeg2\1004_1.pss`: Matroska or WebM, of any size and rate, with its sound ([movies](video.md#replacement-movies)) |
| `data/scene/ST2510.evt.edit/ST2510.txt` | Another editable form of a path, such as a script as a listing ([script listings](script-forms.md)), a model or a sound |
| `data/sound/sed/BOSS004C.SWD.edit/00.wav` | Sample 0 of a wave bank as a WAV file ([Sound as WAV files](sound-forms.md)) |
| `data/chara/kosmos.lex.edit/model.gltf` | Another editable form of a path: here the model as glTF with its buffer `model.bin` ([models as glTF](model-forms.md)) |
| `text/...` | Text tables, whose entries merge with those below (Episode I, [translations](../x1/translations.md)) |

`zmod extract` writes the game's files in this layout, every member and every editable form beside its file, and `zmod diff` copies the edited ones into a mod at the same paths ([Modding](../guide/modding.md)). A path with `#` names a member only when the game reads that file as a container (`ZGameModding.is_container`); any other path is a whole file. A folder named like a file of the game is not that file: the file system skips folders when it looks a path up in a folder mount ([packs and the file system](files.md#the-mount-stack)).

### The manifest

`mod.toml` is TOML with string values:

| Key | Required | Meaning |
| --- | --- | --- |
| `id` | yes | Lowercase letters, digits and `- _ .` only, at most 63 bytes. The active list names the mod by it |
| `name` | yes | The name shown to the player |
| `version` | yes | Any text. It is part of the generated layer's identity |
| `game` | yes | The id of the game the mod is for, `x1` or `x2`. A mod of another game is refused |
| `author` | no | |
| `description` | no | |

`zmod_parse_manifest` parses the text and `zmod_read` looks at a folder or a pack: a mod is valid when its manifest is there, is sound and names the game. A mod that is not valid carries the reason in plain words (`ZmodInfo.error`) and is never mounted.

## Where mods live and which are active

The mods of a game are the folders and `.zpk` files directly inside `mods/<game id>/` in the user folder (`ZP_PATH_MODS`, [platform](platform.md)). `zmod_discover` lists them in the order of their names. The setting `files.mods.<game id>` holds the ids of the active mods, separated by `,`, the first lowest. `zmod_activate` takes the valid mods the list names, in its order, and reports an id that names no mod, one that names a mod that is not valid, and an id named twice (its first place counts). `--mod PATH` adds a mod for one run above the active ones, and may be repeated, the last one on top.

## The mount stack

```text
 priority      mount                                      holds
 ───────────────────────────────────────────────────────────────────────────────────
 1100          the generated layer (ZMOD_LAYER_PRIORITY)  recomposed containers, imported
                                                          files, twins of changed files
 100 + n       the last mod (--mod ones on top)           the mod's files
 ...
 100           the first active mod (ZFS_OVERRIDE_PRIORITY)
 0             render, main and disc packs                the converter's data
 -1            the project data pack                      the project's text tables
 ───────────────────────────────────────────────────────────────────────────────────
```

`zmod_mount` mounts mod i of the list at `ZFS_OVERRIDE_PRIORITY + i` through `zfs_mount_override`, which verifies a pack whole before it is mounted. Each mod is logged with its number of files; one that cannot be mounted is logged with the reason and left out, and the game runs without it. Without active mods nothing is mounted and nothing is built. A picture of `<path>.edit/NN.png` needs no generated data: the renderer looks it up by that path while the game runs, so the mount order alone gives its priority. A movie's form `<path>.edit/movie.mkv` needs none either: the game opens it in the movie's place while it runs, when its mount is at least as high as the one that holds the movie's own path, so it wins over a whole file at that path in the same mod and loses to one in a higher mod.

## The generated layer

`zmod_layer_prepare` finds or builds the layer of a list of mods. It is the same call in the launcher, which runs it on a thread of its own before a game starts and shows its progress in the game's section, and in a session started from the command line, which runs it before the game when the cache has no layer and logs its progress.

What a layer holds depends on the files of the mods that are members, editable forms, containers or files the twins depend on (`ZGameModding.feeds_twins`). Mods with none of these need no layer. The layer's identity is the XXH3-128 hash of a text that names the layer's format version, the game, the version of the game's hooks, the identities of the game's packs (main, discs, render) and, for each mod in order, its id, its version and the path and content hash of each of those files (the hash an entry of a pack stores, or the hash of a folder's file). The layer is the pack `<identity>.zpk` in `<id>/modcache/` of the user's data folder; when it is there, the session mounts it as it is. The folder keeps the four layers used last and deletes the older ones.

A build reads the game's files through a file system of its own: the game's packs with every disc visible, the valid mods at their priorities. It goes in four steps:

1. **Editable forms.** For each path that has form files in a mod (the pictures and the movies left out), the files of every mod below `<path>.edit/`, for each name the highest mod's, go to the game's `import_forms` with the bytes of the path below the layer (a member split out of its container). New bytes it gives count as a file or a member of the highest mod that has forms of the path: a mod above it that holds the path itself wins. The entries it gives go into the layer and take the place of the twin builder's entries of the same keys.
2. **Containers.** For each container that has members in mods, the members of the highest mod that has each, above the mod that holds the whole container if one does, replace those of the container the view gives (the whole file of the highest mod that has it, or the game's). The game's `split` gives the members and `join` writes the container again, keeping the stored form of every member that did not change. A member past the container's last is left out with a note.
3. **Twins.** The game's `build_twins` builds the twins of the changed paths, the whole files of the mods that feed twins, the imported files and the recomposed containers, with the recomposed containers and the imported files mounted above the mods for it. It builds the twins of the files whose twins depend on a changed one too, and no others ([Episode I](../x1/conversion.md#twins-of-the-files-mods-change), [Episode II](../x2/conversion.md#twins-of-the-files-mods-change)).
4. **The pack.** The imported files, the recomposed containers, the imports' entries, the twins and a `.manifest` entry with the identity's text go into `<identity>.zpk.part`, which is renamed when it is complete. A stopped or failed build leaves no layer behind.

A failed build is logged, and the game runs with the mods but without the layer.

### Build times

For a mod of one texture set file and one model member of a container, on the user's converted data: Episode I 0.44 s (the set, its paired model, the recomposed scene archive and the model member's twin), Episode II 0.24 s (the set and the models of the recomposed title archive).

## Conflicts

`zmod_conflicts` reports, for the valid mods of a list in the order of their paths:

| Kind | When | Which one is used |
| --- | --- | --- |
| `ZMOD_CONFLICT_FILE` | Two mods hold the same file | The higher mod's |
| `ZMOD_CONFLICT_MEMBER` | Two mods replace the same member of a container | The higher mod's |
| `ZMOD_CONFLICT_IMAGE` | Two mods replace the same picture `<path>.edit/NN.png` | The higher mod's |
| `ZMOD_CONFLICT_FILE_AND_MEMBER` | One mod holds a whole container, another a member of it | A member of a mod above the container's is applied to it; a container above the member's hides the member |

Mods that change different members of one container, or different pictures of one file, combine and are no conflict. A session logs each conflict as a warning. The launcher's Mods page ([the guide](../guide/running.md#the-mods-page)) lists the conflicts of the enabled set from the same call, as a count and a line for each, whenever the enabled list changes.

## How it is checked

`test_mods_manager` checks the manager's model on a folder of test mods: the edits of the active list, the mods that name another game or have no sound manifest, and the conflicts with the winner and the loser by name. `test_zmod` checks manifests, discovery, the active list and its order, the files of folders and packs, conflicts, mounting, and the generated layer with a small game of its own hooks: recomposed members over the game's container, a whole file above or below them, an imported form, the cache, the four layers kept and a member past the end. `test_zmod_tool` and `test_zmod_data` check the modding tool over these functions, on a game of the test's own and on the user's packs ([Modding](../guide/modding.md#how-it-is-checked)). `test_mods_data` splits and joins every container of the user's packs of both games byte for byte, replaces a member and splits the result again, and builds the layer of a mod with one texture set file and one model member of each game, then finds their twins by the lookups the games make. It is skipped without the user's data ([automated checks](../guide/checks.md)).
