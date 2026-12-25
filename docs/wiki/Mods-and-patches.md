# Mods and patches

A game's mods go in one place on the card, and work the same with the [game loader](Switch-games.md) and through
[LayeredFS](Compatibility-and-LayeredFS.md). The game's own files are never changed: turn everything off and the game is as it was.

**The easy way:** the companion's [Mods page](Companion-app.md#mods) takes a folder, a `.zip` or a patch as it was shared, says what
is in it, and puts it where it belongs.

## Where they go

Everything is in the game's folder, `/nx2-flow/<title id>/`. The title id is the game's 16 letters and digits. nx2-flow makes the
folder the first time the game starts; the game's options > **Troubleshooting** show its path.

```text
/nx2-flow/<title id>/
    modsets/<mod's name>/              files in place of the game's own
        Some/Folder/file.bin
        aoc/0001/Some/file.bin         files in place of its DLC's (add-on content 1)
        exefs/subsdk9                  (game loader) the mod's code modules: subsdk9, or one in place of the game's
    exefs_patches/<patch's name>/      changes to the game's code
        <build id>.ips
```

| You have | Put it in |
|---|---|
| A folder `romfs/` (*RomFS mod*) | `modsets/<a name>/`. With or without the `romfs` folder itself. |
| A file `.ips` or `.ips32` (*ExeFS patch*) | `exefs_patches/<a name>/`. Keep the file's name as it is. |
| A file `.pchtxt` | The companion makes an `.ips` of it. nx2-flow doesn't read it as it is. |
| A file `.nxh` | `modsets/<a name>/Code/`. Game loader only. |
| Files of a DLC's (*add-on content*) | `modsets/<a name>/aoc/<its number, 4 digits>/`: `aoc/0001/` for the first. Its number is the last 3 digits of the DLC's title id, in hexadecimal, written in decimal. Game loader only. |
| A folder `exefs/` with `subsdk9` (or `subsdk1`..`subsdk8`, `main`, `sdk`) (*code mod*) | `modsets/<a name>/exefs/` (beside the mod's other files), or `mods/exefs/`. Game loader only: see [Code modules](#code-modules). Its `.ips` files go in `exefs_patches/<a name>/` as any patch. |

## Turn them on and off

In the game's options > **Mods**, before you start the game:

- **Mods**: off leaves every mod of files out, and keeps your choice for later.
- **Mod: (name)**: check the ones you want. When two change the same file, the one later in the list wins.
- **Patch: (name)**: each patch has its own switch. The **Mods** row doesn't turn patches off.

With the game loader, patches can also be switched from the [overlay](Overlay.md) while you play. They change at the next start.

**One patch of a kind at a time.** Turning on `1440p` turns `1080p` off. nx2-flow knows the kind by the folder's name: `fps` in it is a
frame rate; `720p`, `1080p`, `1440p` or `4k` is a resolution. For any other kind, put a file `group.txt` in the folder with the
kind's name in its first line (`none`: it can be on with any other).

## It has no effect

| Check | |
|---|---|
| The version | A patch is made for one version of one game: its file's name is that version's *build id*. After an update it needs a new one. nx2-flow lists only patches for the code it finds. |
| The folder | `modsets/<name>/` must have the game's folders right inside (or in `romfs/`), not one level deeper. |
| Prepared games | (0.9.0) Through LayeredFS, a game that was *prepared* takes no mods of files, only patches: [unpack it](Compatibility-and-LayeredFS.md#preparing-or-unpacking-nup-nsp-and-xci-files). |
| Loose files | Through LayeredFS, a game unpacked as a `romfs/` folder takes no mods. Unpack it again, to get a `romfs.bin`. |
| A large mod | Textures and models may need more memory: see *Compat memory* in [Performance and Overlay](Using-the-menu.md#performance-and-overlay). |

## Code modules

(Game loader) A file in a mod's `exefs/` folder named as one of the game's modules (`main`, `subsdk0` to `subsdk9`, `sdk`) is loaded in
place of the game's own; one the game doesn't have, as `subsdk9`, is loaded as one more. The file is an NSO, as the mod shares it.
A mod in `modsets/<name>/` keeps its own in `modsets/<name>/exefs/`, and they are loaded while that mod is checked; when two
checked mods have the same module, the one later in the list wins, as with files. With **Mods** or code hooks off (`mods=off` or
`hooks=off` in `game.cfg`) none is loaded.

A module that can't work is left out, the game starts without it, and `log.txt` says why: one in place of the game's that is of
another build of the game (another version), or one more, such as `subsdk9`, when nothing in the game's `main` goes to it: its
`.ips` patch isn't there or isn't for this version, or the mod is of the kind below that doesn't work. `exefs=on` in `game.cfg` loads
them all the same, and `exefs=off` leaves only these modules out.

The patch and the module go together, and either one alone is left out, so turning a mod off in **Mods** is enough:

- **The module without its patch**: not loaded, as said above.
- **The patch without its module** (the mod is off): the game would jump to code that isn't there and close. A patch whose changes lead
  out of the game's `main` is left out when no mod's module is on. The other patches are applied as always.
- **Two mods with the same module** (`subsdk9`, usually): only the later one's is loaded, and the other's patch would lead into the
  wrong mod's code. That patch is left out when it is in a folder of the mod's own name: `exefs_patches/<name>/` for `modsets/<name>/`.
  With other names nx2-flow can't tell whose it is, applies it, and warns in the log that the game may close: turn that patch off.

`log.txt` says what was left out and why, and also when two mods have the same file (the later one's is used) or two patches change the
same place in `main`:

```
[patch] main (...): mymod/....ips left out: it is a mod's static hooks, and that mod's module (modsets/<name>/exefs/) isn't on
[patch] main (...): mymod/....ips left out: its mod's subsdk9 isn't used, sdmc:/nx2-flow/<id>/modsets/other/exefs has it
[mods] two mods have subsdk9: sdmc:/nx2-flow/<id>/modsets/other/exefs's is used, as it is later in the list, and ...'s isn't
[mods] two mods have a file: sdmc:/... is used, as it is later in the list, and sdmc:/... isn't
[mods] sdmc:/nx2-flow/<id>/modsets/other: 16 files in place of other mods', as it is later in the list
```

**Only mods made with static hooks work.** A Switch mod of code (exlaunch, Skyline) usually changes the game's code as it runs, and a
game started by nx2-flow's game loader can't have its code written to. Mods built with exlaunch's `EXL_STATIC_HOOKS` don't: their
`.ips` patch changes `main` before the game starts, and their `subsdk9` holds the rest. nx2-flow loads both and links them as the
Switch would, though the console's loader service puts each module elsewhere.

A game whose `main` reserves gigabytes of memory puts the mod's module beyond a branch's reach: such mods' hooks go through
`adrp`/`add`/`br` bridges, and nx2-flow sends those to the module too.

The game's log (`log.txt`) says what was loaded: `[mods] loaded ExeFS module subsdk9 from ...`, and for a static hooks mod
`rewrote N cross-module static-hook branch(es)` (and, for a module merged with others, `N static-hook target(s) in merged modules filled in`).

## What isn't used

- **Code mods that change the game's code as it runs** (most exlaunch and Skyline mods): see [Code modules](#code-modules).
- **Code modules through LayeredFS**: they need the game loader.
- **Cheats.**
- `.7z` and `.rar` files: unpack them on the computer first.

> [!NOTE]
> If a game stops starting after you add a mod, turn **Mods** and every **Patch** off and start it again. Say which mods you had on if
> you report a problem.
