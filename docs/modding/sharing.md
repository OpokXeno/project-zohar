# Sharing a mod

A mod is shared as its folder or as one `.zpk` file, a pack of the mod's files. Both hold the same mod, and `zohar`, the program, plays either. A `.zpk` is easier to send and to install: one file, which the launcher adds with **Add mod pack (.zpk)...** on its Mods page.

[← Back to Modding](README.md)

## mod.toml

Every mod has a `mod.toml` at its top that names it. `zmod diff` and `zmod new` write one, and you can edit it with any text editor. This is the `mod.toml` of [Making your first mod](first-mod.md), with a description added:

```text
id = "my-first-mod"
name = "My first mod"
version = "1"
game = "x1"
author = "Me"
description = "A new look for KOS-MOS."
```

| Key | Needed | Meaning |
| --- | --- | --- |
| `id` | Yes | The mod's short name. Lowercase letters, digits, `-`, `_` and `.`, at most 63 characters. The installed copy is named by it, and the list of enabled mods remembers the mod by it. Keep it the same in every version of the mod |
| `name` | Yes | The name players see on the Mods page |
| `version` | Yes | Any text, such as `1.0` or `2026-11`. The launcher shows it when a player installs a new version over an old one. Change it with every release |
| `game` | Yes | `x1` for Episode I or `x2` for Episode II. A mod is for one game |
| `author` | No | Your name |
| `description` | No | A line about what the mod does |

Every value is text in double quotes.

## Making the pack

```text
zmod pack --game x1 my-mod
```

writes `my-first-mod.zpk` beside the folder, named by the mod's id, or the file you name after the folder:

```text
zmod pack --game x1 my-mod my-first-mod-1.zpk
```

The pack holds every file of the mod and its `mod.toml`. A stray file that is not part of a mod's layout, such as an editor's backup, is left out and named.

Run `zmod check` on the pack before you send it, as on a folder.

## Before you share

- Put only what you changed in the mod. `zmod diff` does this for you. A mod holds your work, not copies of the game's files, and a small mod combines better with others ([How mods combine](combining-mods.md)).
- A text or table mod is made against your converted data. Say in the description which game release you made it with ([Troubleshooting](troubleshooting.md#does-a-mod-work-with-every-release-of-the-game)).
- Raise `version` for each new release, so players see that they are installing a newer version.

## More detail

[Mods](../base/mods.md#the-manifest) describes the manifest and how the program validates it.
