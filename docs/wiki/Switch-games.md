# Switch games with the game loader

From 0.8.0, games of the first Switch start with nx2-flow's own **game loader** unless you choose otherwise. They are read from
their file as it is, with an overlay over the game and options LayeredFS can't give.

> [!NOTE]
> Only **64-bit** games. A 32-bit Switch game always starts through [LayeredFS](Compatibility-and-LayeredFS.md): nx2-flow knows
> which is which, and shows only what works. Since 0.9.0 those have their saves on the card and [an overlay](Overlay.md#32-bit-games) too.

## What you need

1. On a Switch 2, the [Switch modules](Switch-modules.md), taken from your own console once. nx2-flow does it for you.
2. For NSP and XCI files, your console's keys at `/switch/prod.keys`.
3. The game, as any of these:

| Kind | How it is read |
|---|---|
| NSP file | In place. Its update and its DLC can be in the same file, or as other NSP files in the same folder. |
| XCI file (a game card's dump) | In place, with the update and DLC that are on the card, or beside it. A card with several games shows each one by itself, each with its own update and DLC (0.9.0). |
| Unpacked folder (`exefs/` and `romfs.bin`) | In place, with the DLC in its `aoc/` folder (`aoc/<its title id>/romfs.bin`, or `aoc/0001.romfs` as Kanso unpacks it). |
| The same files in parts, for FAT32 | On the card: `Game.nsp.001`, `Game.nsp.002`... The [companion](Companion-app.md) cuts them as it sends them. On a USB drive: [a folder of parts](Games-from-a-USB-drive.md#files-on-the-drive-080). |

What was tried on a console: nine games, from NSP and XCI files and from folders, over a Switch game and over a Switch 2 game, up to
their first screens. It isn't a list of what works: most games are still to be tried.

The same files work from a [USB drive](Games-from-a-USB-drive.md) and from a [PC](Games-from-a-PC.md).

Nothing is unpacked, so a game takes the room of its file and nothing more.

A Switch game is told the screen of a Switch: 1920x1080 docked, 1280x720 in handheld. That is why a resolution patch shows 720p
in handheld: *Console mode: Docked* gives it the docked size there too.

## Game loader or LayeredFS

| | Game loader | LayeredFS |
|---|---|---|
| The game runs | From its own file | In place of a title installed on the console |
| Writes to the card first | No | Yes, once: the game is [prepared or unpacked](Compatibility-and-LayeredFS.md#preparing-or-unpacking-nup-nsp-and-xci-files) |
| Overlay, frame rate, CPU cores, FSR 1 | Yes | No (32-bit games: some of it) |
| Mods, ExeFS patches, slots of saves | Yes | Yes (a prepared game takes no RomFS mods) |
| 32-bit games | No | Yes |
| Default for | Every game (Switch 2 games since 0.9.1) | 32-bit Switch games; for the others, only if the game loader fails |

Each game has its own choice in **Options > Start > Start with**. The default for each console's games is in
**Settings > Starting games**: *Switch games* and *Switch 2 games*.

The same game can be used both ways, with the same options and mods. Its saves are kept apart: in **Saved data**, *Import game loader
saves* copies them to LayeredFS's slots, and *Import LayeredFS save* (0.9.1) the other way.

## The overlay

Hold **+** and **-** for two seconds while you play: frame rate, CPU, GPU and memory, and the options below without leaving the game.
It is on by default for Switch games. How to use it, what each row does and what to do when it doesn't open:
[The overlay](Overlay.md).

## Mods and patches

They go in the game's folder, the same for both ways of starting: see [Mods and patches](Mods-and-patches.md). The companion's
[Mods page](Companion-app.md#mods) puts them there for you.

## Performance options, and what to watch for

![The Performance options, with a warning](images/options-performance.png)

Start with everything at its default. Change **one** option at a time. **Restore defaults**, at the end of the Performance page,
puts them all back.

| Option | Watch for |
|---|---|
| Frame rate limit | Many games count their time in frames and run too fast or too slow. *Unlocked* on a 60 Hz screen stays at 60. |
| Screen refresh rate: *120 Hz* | The screen's: it needs one that takes it (a TV without it stays at 60), and it doesn't make a game run at 120 fps ([why](Using-the-menu.md#120-hz-isnt-120-fps)). |
| 3D resolution, Force frame rate | **Completely experimental**: they may crash the game or break its picture. Set them back if anything goes wrong. |
| CPU boost: *Always* | The GPU slows down for it. Most games lose frames. |
| CPU cores: *Six* | If the game doesn't start or crashes, set it back to *Three*. |
| Console mode: *Docked* in handheld | Only the picture changes, not the console's speeds. The larger picture may cost frames. |
| Docked speeds in handheld | Only on a charger. Docked it changes nothing. |
| Compat memory | Too little may break the graphics, or crash the game hours later. |

### Is *Docked speeds in handheld* Nintendo's Handheld Mode Boost?

No. Nintendo's is a setting of newer system versions that tells a Switch game it is docked, on the battery too. This option asks
for the speeds the console itself uses in the dock. On the battery the console answers by cutting the CPU to half, so nx2-flow
only does it while a charger is connected. To have the docked picture too, set *Console mode* to *Docked*.

It was called *Handheld boost* before 0.8.0. It is the same option, and what you had chosen is kept.

### Experimental duplicate GPU registration recovery

If a Switch game using the loader repeatedly crashes after loading new battles or scenes, and its log shows both translated
GPU CreateGpuMemory calls refused with result `0x200f3` for a range already registered, there is an opt-in test:
in the game's options, open **Troubleshooting > GPU compatibility fix**, set it to **On**, and restart the game.
Set it to **Off** and restart to return to the original GPU translation. No files need to be created by hand.
This does not change graphics memory limits or game saves.

The setting is saved in the game's `game.cfg` as `gpu_shared=on` or `gpu_shared=off`. The old test build's
`gpu_shared` marker is honored only when the setting is absent or empty; choosing Off overrides the marker.

The option is experimental and does not fix every GPU refusal. It only reuses a known live registration of the exact same
range on the same worker and device, after verifying the entire mapped range and the existing event. Logical releases are
reference-counted so the physical release occurs only at the final reference. The `[gpu-share]` lines explain recovered
duplicates and refusals. If the game freezes, crashes or shows visual corruption, stop and set the option to Off.

It is off by default, including for Super Smash Bros. Ultimate; no other game is automatically opted in.

## Language

**Game language** tells the game which language the console has, without changing the console's. Set one for all games in
**Settings > Starting games**, or for one game in its options. The game must have that language.

## DLC

It is found by itself: in the game's file, in other files of the same folder, or in an unpacked game's `aoc/`. **Add-on content
(DLC)** in the game's options turns it off, for a game that doesn't start with it.

## On a Switch 1 (nxflow)

From 0.9.0 the menu and its game loader run on a Switch 1 with Atmosphère too, as **nxflow** ([how to install
it](Installation.md#on-a-switch-1-nxflow)).

- **64-bit games** start with the game loader, from their file or folder. No Switch modules are needed: it is their own console.
- **32-bit games** start in place of an installed title, through Atmosphère. The game is prepared once, and its file must stay where it is.
- **Not there:** Switch 2 games, *Screen refresh rate*, *Docked speeds in handheld*, *FSR 1*, *Compat memory* and *VRR*.

## When a game doesn't start

1. **Options > Performance > Restore defaults**.
2. Turn the mods and patches off (**Options > Mods**).
3. Turn **Add-on content** off.
4. Turn the **Overlay** off.
5. Try **LayeredFS** in *Start with*.
6. Still nothing: **Options > Troubleshooting > View crash log**, and open an issue with `log.txt` and `crash.txt` from
   `/nx2-flow/<title id>/`. See [FAQ](FAQ.md).
