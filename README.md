# nx2-flow

> [!WARNING]
> **Experimental software. Use at your own risk.** Back up your saves before use. No warranty: the authors take no responsibility for any damage or loss (console, SD card, USB drive, saved data, account).

> [!IMPORTANT]
> **Only use dumps of games you legally own and dumped.** No games, keys, or console files are included or provided.

**nx2-flow** is a visual game launcher and library manager for Nintendo Switch 2 running **kaiHEN**. Drop your game dumps onto your SD card and play them: Switch 2 and Switch games straight from their file with its own game loader, and other consoles' games with the emulators you have installed.

On a **Switch 1 with Atmosphère** the same menu is called **nxflow** (`0.9+`): see [On a Switch 1](#on-a-switch-1-nxflow).

![nx2-flow Modern 1080p Cover Flow](docs/images/modern-coverflow.png)

<sub>Native 1080p Rust GLES2 Modern UI (default on Switch 2). The demo titles and figures shown in the modern screenshots are fictional.</sub>

| | | |
|:-:|:-:|:-:|
| [![Cover Flow](docs/images/thumbs/modern-coverflow.jpg)](docs/images/modern-coverflow.png)<br>Cover Flow (vertical art) | [![Grid](docs/images/thumbs/modern-grid.jpg)](docs/images/modern-grid.png)<br>Grid (6×3 icon wall) | [![Compact](docs/images/thumbs/modern-compact.jpg)](docs/images/modern-compact.png)<br>Compact (6×4 + info sidebar) |
| [![Docket](docs/images/thumbs/modern-docket.jpg)](docs/images/modern-docket.png)<br>Docket (dock + technical inspector) | [![List Detail](docs/images/thumbs/modern-list.jpg)](docs/images/modern-list.png)<br>List Detail (10-row + preview) | [![Appearance Studio](docs/images/thumbs/modern-appearance.jpg)](docs/images/modern-appearance.png)<br>Appearance & Layout Studio |
| [![USB 3.0 MTP Transfer Hub](docs/images/thumbs/modern-transfer-mtp.jpg)](docs/images/modern-transfer-mtp.png)<br>Transfer Hub (USB 3.0 MTP + Wi-Fi) | | |

<details>
<summary>Classic renderer styles (26 built-in styles)</summary>

![nx2-flow default shelf view](docs/shelf.jpg)

| | | |
|:-:|:-:|:-:|
| [![Coverflow](docs/images/thumbs/coverflow.jpg)](docs/images/coverflow.png)<br>Coverflow | [![Channels](docs/images/thumbs/channels.jpg)](docs/images/channels.png)<br>Channels | [![Glass](docs/images/thumbs/glass.jpg)](docs/images/glass.png)<br>Glass |
| [![Boxes](docs/images/thumbs/boxes.jpg)](docs/images/boxes.png)<br>Boxes | [![Cartridges](docs/images/thumbs/cartridges.jpg)](docs/images/cartridges.png)<br>Cartridges | [![Super](docs/images/thumbs/super.jpg)](docs/images/super.png)<br>Super |
| [![Details](docs/images/thumbs/details.jpg)](docs/images/details.png)<br>Details | [![Pastel](docs/images/thumbs/pastel.jpg)](docs/images/pastel.png)<br>Pastel | [![Cards](docs/images/thumbs/cards.jpg)](docs/images/cards.png)<br>Cards |
| [![Open folder](docs/images/thumbs/folder-open.jpg)](docs/images/folder-open.png)<br>Folders | [![Styles menu](docs/images/thumbs/styles-screen.jpg)](docs/images/styles-screen.png)<br>Styles | [![Joy-Con 2 pointer](docs/images/thumbs/pointer.jpg)](docs/images/pointer.png)<br>Joy-Con 2 Pointer |

</details>

> [!IMPORTANT]
> **Since 0.9.1 (pre-release) the game loader is the default for every game, Switch 2 games too.** You only need LayeredFS if a game fails with the game loader: press **X** on it and set **Start with** to *LayeredFS*. Saves made through LayeredFS are kept, and the menu offers to copy them the first time.

**New in 0.9 (pre-release; the latest stable version is [0.8.2](https://github.com/Olmectron/nx2-flow/releases/tag/v0.8.2)):** [plugins](docs/plugins.md) that put GameCube, Wii and 3DS games on the shelf, nxflow for the Switch 1, LayeredFS games prepared instead of unpacked, 32-bit games with the overlay and saves on the card, cases with each console's size and colour, and every style redrawn.

| | |
|:-:|:-:|
| [![The performance panel over a game](docs/wiki/images/overlay-full.jpg)](docs/wiki/Overlay.md#the-panel)<br>The performance panel | [![The overlay's menu](docs/wiki/images/overlay-menu.png)](docs/wiki/Overlay.md#the-options)<br>The overlay's menu |

<sub>The game in the picture doesn't exist, and its figures are made up.</sub>

---

## Quick Start

1. **Install kaiHEN (`20261201` or newer).** For Whole RomFS, or LayeredFS games from a USB drive / PC, also extract `kaihen-nx2-fork-20261208.1.zip`, attached to the [nx2-flow releases](https://github.com/Olmectron/nx2-flow/releases), over [SeanHeuc/kaihen `20261208.1`](https://github.com/SeanHeuc/kaihen/releases/tag/20261208.1) ([direct download](https://github.com/SeanHeuc/kaihen/releases/download/20261208.1/kaiHEN-20261208.1.zip)) (`/kaihen/bin/hen/main` and `/kaihen/bin/ro/main`). Without it the menu and the game loader work; it is for LayeredFS, where smooth videos, quick starts and large games need it.
2. **Install nx2-flow:** Unzip `nx2-flow-<version>.zip`, from the [releases](https://github.com/Olmectron/nx2-flow/releases), to the root of your SD card (**exFAT** recommended for games over 4 GB). When you update, copy all of it: `standin.nso` changes too.
3. **Add games:** Place `.nup`, `.nsp`, `.xci`, or unpacked game folders in `/nx2-flow/games/` (or send them over Wi-Fi via **Settings → Transfer → Receive files from a computer**).
   - Reading `.nsp` or `.xci` files on the console requires your console's keys at `/switch/prod.keys`.
   - **Switch games (`0.8+`)** need three modules of your own console, once. nx2-flow takes them out by itself: open it over any Switch game and start one from it ([step by step](docs/wiki/Switch-modules.md)).
4. **Launch:** Hold **R** while opening an installed game (a Switch 2 one, to play Switch 2 games) to enter `hbmenu`, open **nx2-flow**, and press **A** on any game.

```text
/switch/nx2-flow/nx2-flow.nro    Menu app
/switch/nx2-flow/nx2-game.nro    Game loader
/nx2-flow/standin.nso            Service stand-in for LayeredFS (services, saves, DLC)
/nx2-flow/games/                 Game files (.nup, .nsp, .xci, or folders)
/nx2-flow/compat/                Your console's Switch modules (never share them)
/nx2-flow/movies/                Movies (.mp4, .mkv)
/nx2-flow/covers/                Cover art (<title-id>.jpg), yours or downloaded
/nx2-flow/backgrounds/           Background pictures (<title-id>.jpg or .png)
/nx2-flow/plugins/               Plugins for other programs' games (.ini)
/nx2-flow/themes/                Modern UI theme packs (<id>/theme.json + optional wallpaper)
/nx2-flow/styles/                Classic themes (style.json + layout.js; palette/wallpaper auto-imported)
/nx2-flow/<title-id>/            Per-game saves, modsets, exefs_patches, and logs
```

## Modern UI & Controls (Switch 2 Default)

On Switch 2, `nx2-flow` defaults to the native **1080p Rust GLES2 Modern UI** (switch back anytime under **Settings → Look → Renderer**: `Modern`, `Classic GPU`, or `Software`).

| Input | Action |
|---|---|
| **A** | Launch highlighted game or open folder *(Touch: tap to select, tap selected item again to launch)* |
| **X** / **Y** | Game options / Game info & troubleshooting |
| **L** / **R** | Switch library views (`All games`, `Switch 2`, `Switch 1`, `Homebrew`, `Installed`, `Everything`) |
| **Right Stick (press)** | Cycle modern layouts: **Grid**, **Compact**, **Docket**, **Cover Flow**, **List Detail** |
| **Left Stick (press)** | Open **Appearance & Layout Studio** (`L`/`R` Layouts ↔ Themes, `ZL`/`ZR` Dark/Light, `A` Apply, `X` Export, `Y` Reload) |
| **+** | Open **Transfer Hub** (USB 3.0 MTP + Wi-Fi receiver; press **Y** to toggle USB MTP) |
| **-** | Open **Settings** (top tabs are clickable/tappable) |
| **Touch — drag & flick** | 1:1 finger-tracking drag with edge rubber-banding and inertial momentum coasting: horizontal on **Cover Flow** & **Docket**, vertical on **Grid**, **Compact**, & **List Detail**. Touch down while coasting to stop cleanly without launching. |
| **Touch — horizontal swipe** | On vertical layouts (`Grid`, `Compact`, `List Detail`) switches library views; on **Settings**, **Game Options**, and **Appearance Studio** switches tabs without changing row values. |
| **Joy-Con 2 mouse** | Point, click tiles/tabs/controls, or scroll with the stick |

### Built-in Switch 2 USB 3.0 MTP

Press **+** from the home screen to open **Transfer Hub** and start the built-in Switch 2 USB MTP responder automatically (or press **Y** to stop/restart it). Connect a USB-C cable between the console and your computer to browse the SD card and transfer files directly—including **4 GB+ files** via 64-bit `SendObjectPropList`—with live **Speed**, **Remaining (ETA)**, **Elapsed**, and USB link tier stats. The Wi-Fi receiver stays available right beside it on port `5000`.

### Modern Theme Packs (`/nx2-flow/themes/`)

Six built-in themes ship out of the box: **Default (Cocoon)**, **Midnight Glass**, **Sakura**, **Switch Classic**, **Phosphor**, and **Minimal Matte**.

1. Press **Left Stick** on Home (or open **Settings → Look → Theme pack**) to launch the **Appearance & Layout Studio**.
2. Switch between **Layouts** and **Themes** with **L** / **R**, preview themes live across the UI, and toggle **Dark / Light** with **ZL** / **ZR**.
3. Press **X** on any theme to export a copy to `/nx2-flow/themes/<id>/theme.json`, edit colors, radii, blur/dim/opacity, or add a custom wallpaper, then press **Y** to reload.
4. Legacy themes in `/nx2-flow/styles/` have their palette and wallpaper imported automatically.

### On a Switch 1 (nxflow)

1. You need **Atmosphère**. Unzip `nxflow-<version>-switch1.zip` to the root of your SD card: the menu goes to `/switch/nxflow/nxflow.nro`.
2. Put your games in `/nx2-flow/games/`, and your console's keys at `/switch/prod.keys` for `.nsp` and `.xci` files.
3. Hold **R** while opening an installed game to enter `hbmenu` (not from the album: it doesn't have enough memory there), and open **nxflow**.

It has the same views, styles and plugins, without Switch 2 games. 64-bit games start with the game loader and need no Switch modules; 32-bit ones start in place of an installed title, through Atmosphère. FSR 1, VRR, the screen refresh rate, compat memory and *Docked speeds in handheld* are only on the Switch 2.

---

## How Launching Works

There are two ways to start a game. Each game has its own choice (**X → Start with**), and its options and mods are the same for both.

| | Game loader (recommended) | LayeredFS |
|---|---|---|
| Default for | Every game: Switch 2 (`0.9.1+`) and 64-bit Switch games | 32-bit Switch games only |
| When to use it | Always first | Only if a game fails with the game loader |
| How | The game runs from its own `.nsp`, `.xci`, `.nup` or folder, nothing unpacked | kaiHEN swaps an installed game's code and files with the game's |
| In-game overlay and performance options | Yes | 32-bit games only, a smaller one (`0.9+`) |
| Mods, patches, DLC and save slots | Yes | Yes, but no RomFS mods on a *prepared* game (below) |
| Also needs | Switch 2 games: the homebrew menu opened over a Switch 2 game. Switch games: the [Switch modules](docs/wiki/Switch-modules.md), once | An installed title or game card of the same kind |
| Guide | [Switch games](docs/wiki/Switch-games.md) | [Compatibility & LayeredFS](docs/wiki/Compatibility-and-LayeredFS.md) |

**With LayeredFS:**

- **Choosing a donor title:** Switch 1 games run in place of an installed Switch 1 game, native Switch 2 games run in place of an installed native Switch 2 game, and Switch 2 Editions can use either (64-bit Switch 1 or Switch 2 Edition). Press **X** on a game to pick a specific title or leave it on *Automatic*.
  - *Tip:* *Automatic* prefers the game you held **R** on when compatible, so pick a separate donor title in **X** to keep its folder unlocked when returning to the menu.
- **Prepare or unpack:** The first time, the menu asks to *prepare* a `.nup`, `.nsp` or `.xci` on the SD card (`0.9+`): it writes the game's code and a map of its files, and the game reads them from the dump as it runs. **The dump must then stay where it is:** moved or deleted, the game can't start. A prepared game takes no RomFS mods. For those, press **X** in the same question to *unpack* it whole into a folder (64-bit games); the dump is then deleted, unless you choose to keep it in **Settings → Library → Extraction**.
- **DLC:** A `.nup`'s DLC is taken both ways. That of an `.nsp` or `.xci` isn't: keep a copy of the file if it has any (the Companion App can add it), or use the game loader, which reads it.
- **Service stand-in:** By default, games read and write their saves directly in `/nx2-flow/<title-id>/` on your SD card, leaving the donor game's saves untouched (32-bit games too since `0.9`). For 64-bit games it also gives the game its DLC, answers the services the donor may not use, and takes the console's startup logo off games that don't ([details](docs/wiki/Compatibility-and-LayeredFS.md#the-service-stand-in)). If a game closes with an error on launch, set **Service stand-in** to *Off*. With it or **Saves on the card** set to *Off*, `nx2-flow` swaps saves with the donor and restores everything next time `nx2-flow` opens: do not launch that donor game normally before that. Saves on the card have no journal as the console's have: a game closed in the middle of a save can leave it half written.

**With both:**

- **[Mods & patches](docs/wiki/Mods-and-patches.md):** Mod files in `/nx2-flow/<title-id>/modsets/<name>/`, `<build-id>.ips` / `.ips32` patches in `/nx2-flow/<title-id>/exefs_patches/<name>/`, each turned on or off in the game's options, and (game loader) code modules such as a static-hooks mod's `subsdk9` in a mod's `exefs/` folder (`modsets/<name>/exefs/` or `mods/exefs/`).
- **FAT32 cards:** Archives over 4 GB (`.nup`, `.nsp`, `.xci`) can be split into `<4 GB` numbered parts (`Game.nup.001`, `Game.nup.002`, etc., or sent via **Settings → Transfer → Receive files from a computer** / the Companion App to split automatically). On FAT32, an unpacked `romfs.bin` of 4 GB or more is written as a folder of parts (requires kaiHEN `20261201+`; experimental).

---

## Features

- **[Plugins](docs/plugins.md) (`0.9+`, experimental):** GameCube and Wii games with [dolphin-nx](https://github.com/NaGaa95/dolphin-nx), 3DS games with [Toronja](https://github.com/Olmectron/toronja) or [Toronja Loader](https://github.com/Olmectron/toronja-loader), each in a view of its own with covers, cases and options. Wii and 3DS games show their animated banners. The programs aren't included: a plugin shows up once its program is on the card, and **Settings → Views** says which file is missing. A plugin is one small text file: [write your own](docs/plugins.md).
- **[In-game overlay](docs/wiki/Overlay.md) (`0.8+`):** With the game loader, hold **+** and **-** for two seconds, or hold **L** and **Up** and press the **right stick** in (opens at once): frame rate, CPU, GPU, memory and 3D resolution, and options such as frame rate, console mode, VRR, CPU cores, FSR 1 and patches on or off.
- **Modern 1080p Rust GLES2 UI (`renderer=modern`, default on Switch 2):** Five cohesive layouts (**Grid**, **Compact**, **Docket**, **Cover Flow** with vertical box art, and **List Detail**), per-game dynamic accent extraction, blurred hero backdrops, fluid smartphone-style touch scrolling with inertia, declarative theme packs in `/nx2-flow/themes/`, and the visual **Appearance & Layout Studio**.
- **Built-in Switch 2 USB 3.0 MTP:** Stream files directly over USB-C from **Transfer Hub (`+`)**, including 4 GB+ files via 64-bit `SendObjectPropList`, with live speed, ETA, elapsed time, and USB link stats.
- **26 classic built-in styles + custom themes:** Available via **Settings → Look → Renderer → Classic GPU / Software**. Cycle layouts by pressing a **stick** in (coverflows, grids, 3D cartridges, console-style menus). Change the colours, font and glass of any of them in **Settings → Look → Colours and fonts** (`0.9+`). Open **Settings → Look → Style** and press **X** to export any built-in style to `/nx2-flow/styles/<id>-copy/`, edit `style.json` + `layout.js`, and press **Y** to reload, or install community styles from [`nx2-flow-styles`](https://github.com/Olmectron/nx2-flow-styles).
- **Views:** **L** and **R** go through them: all games, Switch 2, Switch 1, homebrew, each plugin's, and your own. Each can have its own folders of games and its own layout, and can be hidden (`0.9+`). The homebrew view shows the card's `/switch/` folders: star, move, rename or delete from there.
- **Covers (`0.9+`):** Downloaded from GameTDB by the game's name, in low, medium or high quality, and background pictures from SteamGridDB with your own API key. Cases have each console's real size and colour.
- **Gamepad, touch & Joy-Con 2 mouse:** Navigate with standard controls, touch gestures, or slide a Joy-Con 2 as a pointer.
- **Game card backup:** Dump your own physical game cards to `.xci` or directly to an unpacked LayeredFS folder.
- **USB drive & PC streaming (`0.7+`, highly experimental):** Play games directly from a [USB drive](docs/wiki/Games-from-a-USB-drive.md) or over LAN from a [PC](docs/wiki/Games-from-a-PC.md) via **Settings → USB drive and PC**: `.nsp`, `.xci` and `.nup` files with the game loader (`0.8+`), or unpacked folders with LayeredFS (requires the release's `kaihen-nx2-fork` files). Ethernet recommended for PC, best suited to Switch games. **Try it at your own risk:** it was tried on one console, with few games.
- **[Desktop Companion App](https://github.com/Olmectron/nx2-flow-companion/releases/latest):** Optional Windows/macOS/Linux app to batch-download SteamGridDB covers/icons, unpack games for LayeredFS, serve games over LAN (`0.6.0+`), put mods and patches where they belong (`0.7.0+`), repack `.nup` files with LZ4B compression, install shared styles, and send files over SD card, FTP, or Wi-Fi.
- **Performance options (`0.8+`, game loader):** *Docked speeds in handheld* on a charger (the console's own configuration, not an overclock), console mode, CPU cores and more, each with its warning and one **Restore defaults**. *Frame rate limit* (`0.8.1+`: unlocked, 30, 40, 60 or 120) and *Screen refresh rate* (60 or 120 Hz) are two rows; 120 Hz [doesn't make a game run at 120 fps](docs/wiki/Using-the-menu.md#120-hz-isnt-120-fps). **Completely experimental** (`0.8.1+`): the 3D's resolution from 360p to 4K, and a forced frame rate.
- **Also:** saves in slots with dated backups, the game's language, and a small [movie player](docs/wiki/Movies.md) in styles with a Media section.

---

## What Was Tried

On one console (system `23.0.1`, kaiHEN `20261208.1` with the `nx2` fork's files), from the SD card and only up to each game's first screens. Most games are still to be tried: this isn't a compatibility list.

| | Game loader | LayeredFS |
|---|---|---|
| 64-bit Switch games | 9 of 9, over a Switch title and over a Switch 2 title | 7 of 7 |
| Switch 2 games | 6 of 6 | 6 of 6 |

Not part of that round: 32-bit games, plugins, the overlay by touch, and a PC over Wi-Fi. If a game doesn't start: [Switch games](docs/wiki/Switch-games.md#when-a-game-doesnt-start) or the [LayeredFS checklist](docs/wiki/Compatibility-and-LayeredFS.md#compatibility-checklist).

---

## Documentation

Full guides and format references are in [`docs/wiki/`](docs/wiki/Home.md):

| Guide | Topics |
|---|---|
| [Installation](docs/wiki/Installation.md) | SD card setup, kaiHEN requirements, file layout |
| [Using the Menu](docs/wiki/Using-the-menu.md) | Controls, game options, save slots, Wi-Fi file transfer |
| [Switch Games](docs/wiki/Switch-games.md) & [Switch Modules](docs/wiki/Switch-modules.md) | The game loader, performance options and their risks, the modules it needs |
| [The Overlay](docs/wiki/Overlay.md) | Opening it, the performance panel, every option, when it doesn't open |
| [Mods & Patches](docs/wiki/Mods-and-patches.md) | Where a mod goes, turning it on, why one has no effect |
| [Compatibility & LayeredFS](docs/wiki/Compatibility-and-LayeredFS.md) | Donor selection, `standin.nso`, SD saves, troubleshooting logs |
| [Views & Folders](docs/wiki/Views-and-folders.md) & [Settings](docs/wiki/Settings.md) | Library filters, folders, covers, renderer and audio options |
| [Plugins](docs/plugins.md) & [USB/PC games in your emulator](docs/wiki/Emulators-USB-and-PC.md) | Other programs' games on the shelf; for developers, reading them from a USB drive or a PC |
| [USB Drive](docs/wiki/Games-from-a-USB-drive.md) & [PC Streaming](docs/wiki/Games-from-a-PC.md) | Playing games directly from USB or over LAN (experimental) |
| [Game Card Backup](docs/wiki/Game-card-backup.md) & [Companion App](docs/wiki/Companion-app.md) | Dumping cartridges and using the desktop manager |
| [Movies](docs/wiki/Movies.md) | Playing movies of the SD card in the menu |
| [Styles](docs/wiki/Styles.md) · [layout.js](docs/wiki/Style-layout-js.md) · [Assets](docs/wiki/Style-files-guide.md) · [3D Models](docs/wiki/Style-models.md) | Creating custom themes, scripts, audio, and 3D models |
| [FAQ](docs/wiki/FAQ.md) & [Internal Layout](docs/layout.md) | Common questions, `.nup` [LZ4B compression](docs/nup-lz4b.md), and on-card internals |

---

## Repository Structure & Licenses

| Path | Binary | Description | License |
|---|---|---|---|
| `menu/` | `nx2-flow.nro` (Switch 1: `nxflow.nro`) | Main launcher UI, theme engine, unpacker, and Wi-Fi receiver (adapted from [toronja](https://github.com/Olmectron/toronja)) | GPL-2.0-or-later (QuickJS MIT, FFmpeg GPL-2.0-or-later, dav1d BSD) |
| `loader/` | `nx2-game.nro` | Game loader for `.nsp`, `.xci`, `.nup` and folders (began as [nx2-relink](https://github.com/Olmectron/nx2-relink)'s) | MIT (Zstd BSD, FSR 1 MIT; its USB drive reader, from `menu/source/usb/`, is GPL-2.0-or-later) |
| `menu/standin.nso` | `standin.nso` | Service stand-in module for LayeredFS ([source](https://github.com/Olmectron/kaihen/tree/nx2-usb-romfs-autoloader-20261208.1/standin)) | GPL-2.0-only |

### Building

Requires `devkitPro` (`devkitA64`), `ounce-devkit` (`libounce`), Python 3.10+, and **Rust** with the `aarch64-unknown-none` target (for the Modern UI and built-in USB MTP library in `menu/rust/`).

- **Switch 2 menu (Docker helper):** `./scripts/build-switch2.sh` builds `menu/rust` (`libnx2flow_modern.a`) and `menu/out/nx2-flow.nro`.
- **Switch 2 game loader:** `python3 tools/build_loader.py` in `loader/` (`loader/out/nx2-game.nro`).
- **Switch 1 (`nxflow`):** `make CONSOLE=switch1` in `menu/`, and `python3 tools/build_loader.py --target switch` in `loader/`.
- **Rust host unit tests:** `cargo test --manifest-path menu/rust/Cargo.toml`.

See [`menu/README.md`](menu/README.md) and [`loader/README.md`](loader/README.md) for component build steps.

### Contributing

Pull requests and bug reports are welcome. See [`docs/help-with-an-ai.md`](docs/help-with-an-ai.md) for a step-by-step reporting and PR guide:

- Include the game's title ID, donor/host used, docked vs. handheld mode, and relevant lines from `/nx2-flow/<title-id>/layered-log.txt`, `log.txt`, `crash.txt`, or `/nx2-flow/layered-restore.txt`.
- Keep PRs focused on a single change and note any impact on other games.
- **Never** include or link to copyrighted game files, keys, or console dumps.
