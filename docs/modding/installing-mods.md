# Installing and using mods

You install, turn on and order mods on the Mods page of the launcher, the window that opens when you start `zohar`, the program, without options. Every change you make there applies the next time a game starts.

[← Back to Modding](README.md)

## Where mods live

Each game has a mods folder inside your user folder (the folder where the program keeps your converted game data, saves and settings): `mods/x1/` for Episode I and `mods/x2/` for Episode II. A mod in it is either a folder or a `.zpk` file (a mod packed into one file), and it always has a `mod.toml`, a small text file that names it ([Sharing a mod](sharing.md#modtoml)).

| System | User folder |
| --- | --- |
| Linux | `~/.local/share/zohar/` (or `$XDG_DATA_HOME/zohar/` when that variable is set) |
| Windows | `%APPDATA%\zohar\` |
| macOS | `~/Library/Application Support/zohar/` |

A file named `portable.txt` beside the program makes the program's folder the user folder, and `--data-dir FOLDER` names another one for a single run ([From a disc to a running game](../guide/getting-started.md#the-user-folder)).

## The Mods page

The page has one tab per game. On each tab are the buttons **Add mod folder...**, **Add mod pack (.zpk)...**, **Open folder** and **Rescan**, the list **Enabled mods** with the conflicts under it, and the list **Other mods**.

## Adding a mod

1. Start `zohar` and open the Mods page.
2. Choose the tab of the game the mod is for.
3. Press **Add mod folder...** for a mod that is a folder, or **Add mod pack (.zpk)...** for a mod that is one `.zpk` file, and choose it.

The launcher reads the mod's `mod.toml` first. It refuses, with a line saying why, a folder or file without a valid `mod.toml` and a mod made for the other game. Then it copies the mod into the game's mods folder, with a progress bar and a Cancel button, so you can delete the file you downloaded afterwards. The new mod is turned on at the end of the enabled list, which means it wins over the mods before it where both change the same thing.

When a mod with the same id (the mod's short name, [Sharing a mod](sharing.md#modtoml)) is already installed, a window shows both versions and says whether the new one is newer, older or the same. **Replace** puts the new one in its place, and it keeps the old one's place in the list.

You can also copy a mod into the mods folder with your file manager. **Open folder** opens that folder. After copying, press **Rescan**, which reads the folder again, then tick the mod's check box under **Other mods**.

## Turning mods on and off

- **Enabled mods** holds the mods that are on, in their order. The check box beside a mod turns it off.
- **Other mods** holds the rest. A tick turns a mod on and puts it at the end of the enabled list.

A greyed mod, shown in grey, cannot be turned on. The line under it says why: its `mod.toml` has an error, or it is made for the other game. A mod that is still in the enabled list after you deleted or moved it out of the mods folder shows greyed, with a **Disable** button that takes it off the list.

## Changing the order

The arrow buttons beside an enabled mod move it one place earlier or later. The first mod is applied first and the last one is applied last, so where two mods change the same thing, the later one wins. Mods that change different things all apply, whatever their order. [How mods combine](combining-mods.md) explains what counts as the same thing.

## Conflicts

Under the enabled mods the page shows how many conflicts they have. Click the heading to open it and see each one: which file, picture, text row or table cell two mods both change, and which mod wins. A conflict is not an error. It tells you that one mod's change hides the other's, and the order decides which one you see.

## Removing a mod

**Remove**, beside each mod, asks for confirmation and then deletes the mod from the mods folder and takes it off the enabled list. This cannot be undone, so keep a copy of a mod you made somewhere else.

## The first start with new mods

The first time a game starts with a new set of mods, the launcher shows "Preparing the mods" while it builds the generated files the mods need (files made from your mods, such as a game file put back together with a mod's parts). That usually takes a moment, and the result is kept: later starts with the same mods do not wait.

## Trying a mod for one run

To try a mod without installing it, start the game with `--mod` and the mod's folder or `.zpk` file:

```text
zohar --game x1 --mod my-mod
```

For that run only, the mod is applied after the enabled ones, so it wins over them. `--mod` may be given more than once, and the last one wins over the others.

## More detail

[Running the program](../guide/running.md#the-mods-page) describes every control of the Mods page. [Mods](../base/mods.md#where-mods-live-and-which-are-active) describes the setting `files.mods.<game id>`, where the launcher keeps the enabled list, in the program's settings file ([Settings](../guide/running.md#the-settings-file)).
