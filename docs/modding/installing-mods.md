# Installing and using mods

You install, turn on and order mods on the launcher's Mods page. The launcher is the window that opens when you start `zohar` without options. Every change you make there applies the next time a game starts.

[← Back to Modding](README.md)

## Where mods live

Each game has its own mods folder inside your user folder: `mods/x1/` for Episode I and `mods/x2/` for Episode II. A mod in it is either a folder or a `.zpk` file, and it always has a `mod.toml` that names it.

| System | User folder |
| --- | --- |
| Linux | `~/.local/share/zohar/` (or `$XDG_DATA_HOME/zohar/` when that variable is set) |
| Windows | `%APPDATA%\zohar\` |
| macOS | `~/Library/Application Support/zohar/` |

A file named `portable.txt` beside the program makes the program's own folder the user folder, and `--data-dir FOLDER` names another one for a single run ([From a disc to a running game](../guide/getting-started.md#the-user-folder)).

## Adding a mod

1. Start `zohar` and open the Mods page.
2. Choose the tab of the game the mod is for.
3. Press **Add mod folder...** for a mod that is a folder, or **Add mod pack (.zpk)...** for a mod that is one `.zpk` file, and choose it.

The launcher reads the mod's `mod.toml` first. It refuses, with a line saying why, a folder or file without a valid `mod.toml` and a mod made for the other game. Then it copies the mod into the game's mods folder, with a progress bar and a Cancel button, so you can delete the file you downloaded afterwards. The new mod is turned on at the end of the list, which means it wins over the mods before it where both change the same thing.

When a mod with the same id is already installed, a window shows both versions and says whether the new one is newer, older or the same. **Replace** puts the new one in its place, and it keeps the old one's place in the list.

You can also copy a mod into the mods folder yourself. **Open folder** opens it in your file manager. After copying, press **Rescan**, then tick the mod's check box under **Other mods**.

## Turning mods on and off

The page has two lists:

- **Enabled mods** holds the mods that are on, in their order. The check box beside a mod turns it off.
- **Other mods** holds the rest. A tick turns a mod on and puts it at the end of the enabled list.

A greyed mod cannot be turned on. The line under it says why: its `mod.toml` has an error, or it is made for the other game. A mod that is enabled but no longer in the folder shows greyed with a **Disable** button.

## Changing the order

The arrow buttons beside an enabled mod move it one place earlier or later. The first mod is applied first and the last one is applied last, so where two mods change the same thing, the later one wins. Mods that change different things all apply, whatever their order. [How mods combine](combining-mods.md) explains what counts as the same thing.

## Conflicts

Under the enabled mods the page shows how many conflicts they have. Open the heading to see each one: which file, picture, text row or table cell two mods both change, and which mod wins. A conflict is not an error. It only tells you that one mod's change hides the other's, and the order decides which one you see.

## Removing a mod

**Remove**, beside each mod, asks for confirmation and then deletes the mod from the mods folder and takes it off the enabled list. This cannot be undone, so keep a copy of a mod you made yourself somewhere else.

## When the changes apply

A change on the Mods page applies the next time a game starts. The first time a game starts with a new set of mods, the launcher shows "Preparing the mods" while it builds the generated files the mods need. That usually takes a moment, and the result is kept: later starts with the same mods do not wait.

## Trying a mod for one run

To try a mod without installing it, start the game with `--mod` and the mod's folder or `.zpk` file:

```text
zohar --game x1 --mod my-mod
```

The mod lies above the enabled ones for that run only. `--mod` may be given more than once, and the last one is on top.

## More detail

[Running the program](../guide/running.md#the-mods-page) describes every control of the Mods page. [Mods](../base/mods.md#where-mods-live-and-which-are-active) describes the setting `files.mods.<game id>` that holds the enabled list.
