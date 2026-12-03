# Companion app

## ⬇️ [Download nx2-flow companion](https://github.com/Olmectron/nx2-flow-companion/releases/latest)

| System | Download | How to run it |
| --- | --- | --- |
| **Windows** | [**Setup (.exe)**](https://github.com/Olmectron/nx2-flow-companion/releases/latest/download/nx2-flow-companion-windows-setup.exe) | Double-click: installs for your user only (no administrator) and starts it. |
| **Windows**, portable | [**Zip**](https://github.com/Olmectron/nx2-flow-companion/releases/latest/download/nx2-flow-companion-windows-portable.zip) | Unzip it anywhere and open `nx2-flow-companion.exe`. |
| **macOS** | [**App (.zip)**](https://github.com/Olmectron/nx2-flow-companion/releases/latest/download/nx2-flow-companion-macos.zip) | Unzip it and open the app. It isn't signed: the first time, right-click it and choose **Open**. |
| **Linux** | [**AppImage**](https://github.com/Olmectron/nx2-flow-companion/releases/latest/download/nx2-flow-companion-linux-x86_64.AppImage) | Make it executable (`chmod +x`), then double-click it. |
| **Linux**, as a folder | [**.tar.gz**](https://github.com/Olmectron/nx2-flow-companion/releases/latest/download/nx2-flow-companion-linux-x86_64.tar.gz) | Unpack it and run `nx2-flow-companion`. |

**To try: [0.5.0, a pre-release](https://github.com/Olmectron/nx2-flow-companion/releases/tag/v0.5.0)**: [Send a game](#send-a-game-050-pre-release), files
in parts for a FAT32 card, the card's type found by itself, and `prod.keys` sent to the console. Parts of it need a nx2-flow newer
than 0.6.4.

The companion is a program for your computer (Windows, macOS, Linux) that gets the SD card ready for nx2-flow: the games'
pictures, styles, views and settings, and games unpacked for LayeredFS. It works with the card in a reader or over the local
network; the console needs no internet connection. Its source is at
[nx2-flow-companion](https://github.com/Olmectron/nx2-flow-companion). This page is about version 0.4.1, and 0.5.0 (a pre-release) where it says so.

![The styles page](images/companion-styles.png)

| Page | What it does |
| --- | --- |
| [Card](#connecting-to-the-card) | Connects to the SD card, in a reader or over FTP. |
| [Games](#games) | Lists your games and the pictures each one has. |
| [Download art](#download-art-steamgriddb) | Gets pictures from SteamGridDB. |
| [Styles](#styles) | Turns styles on and off, installs, shares and downloads them. |
| [Views](#views-and-folders) | Edits the menu's views and folders, and the folders' pictures. |
| [Menu settings](#menu-settings) | Edits the menu's settings. |
| [Transfers](#transfers) | What is being sent, with its progress. |
| [Send a game](#send-a-game-050-pre-release) | Puts a NUP, NSP, XCI or game folder in the games folder, ready to play (0.5.0). |
| [Unpack (LayeredFS)](#unpack-layeredfs) | Makes a NUP, NSP or XCI into a game folder for LayeredFS. |
| [Compress NUP](#compress-nup) | Repacks a NUP file as LZ4B. |

Unpack and Compress work without connecting on the Card page first. The gear at the top right has the companion's own
settings (your SteamGridDB key, the look, and whether files are sent at once); the sun or moon beside it changes between light
and dark.

## Connecting to the card

![Connected over FTP](images/companion-connect.png)

- **SD card in a reader**: the companion finds the cards that have `nx2-flow/` or `switch/` on them.
- **FTP**: start an FTP program on the console and type its address, for example `192.168.0.100:5000` (anonymous login by
  default). The computer and the console only need to be on the same network.

Close nx2-flow on the console before changing its settings from here: the menu writes `menu.cfg` when it closes, over what was
changed. Pictures and styles can be sent at any time; **Look for games again** in the menu shows new pictures.

## Games

![The games page](images/companion-library.png)

It lists what the menu lists: the games folder (NUP files whole or in parts, NSP, XCI, game folders), `/nx2/`, and the
homebrew in `/switch/`. Title ids come from the menu's `cache/library.txt` or from the files' headers. Each game shows which
pictures it already has: case wrap, cover, icon, background. Click a game to choose its pictures by hand.

## Download art (SteamGridDB)

![Download art](images/companion-steamgriddb.png)

Pictures are downloaded from SteamGridDB, by hand for one game or for all of them. It gets what the styles in your L/R cycle
use, and writes:

| Picture | Where on the SD card |
| --- | --- |
| Full case wrap (back, spine, front) | `/nx2-flow/covers/full/<title id>.jpg` |
| Flat cover | `/nx2-flow/covers/<title id>.jpg` |
| Square icon (256x256 JPEG) | `/nx2-flow/cache/<title id>.jpg` |
| Background | `/nx2-flow/backgrounds/<title id or name>/sgdb-<n>.jpg` (or the folder a style's background layer names) |

A case wrap is GameTDB's real one when `covers/ids.txt` has the game's code; otherwise it is built from SteamGridDB's cover,
background and logo. A game whose title id isn't known gets backgrounds only, by its name. The menu writes a NUP file's own
icon over the one sent when it reads that file again.

You need your own SteamGridDB API key (free: steamgriddb.com > Preferences > API). Put it in the companion's settings (the
gear, top right). It stays on your computer, in the companion's own settings file.

## Styles

**On the console** lists the menu's own styles and the ones on the card:

- Turn each style on or off in the L/R cycle (the menu keeps this as `styles_off` in `menu.cfg`), or **Use** it.
- Each one has a **preview**; click it to see it larger. The menu's own were drawn by the menu itself, with made-up games. An
  installed style's is the `preview.png` (or `.jpg`) in its folder.
- **Install a style** from a `.zip` or a folder: it is copied to `/nx2-flow/styles/<id>/`. The ones you installed can be
  removed.
- A style's WAV sounds and music can be **compressed** (IMA ADPCM, a quarter of 16-bit PCM's size) as it is installed, and made
  48000 Hz, the rate the menu plays without resampling. **Make a WAV smaller for a style** does it to one file. Only WAV files
  are read, not MP3 or OGG.

How to make a style: [Style files guide](Style-files-guide) and [Styles](Styles).

### Shared styles

**Shared by others** lists the styles people share at [nx2-flow-styles](https://github.com/Olmectron/nx2-flow-styles), with
their previews. **Install** downloads one on the computer, checks that each file is the one listed, and puts it on the card.

To share yours, use the share button on an installed style, or **Share a style**: the companion checks it (a preview, the kinds
and sizes of its files), saves it as a `.zip` and opens the GitHub page to put it on, with your own GitHub account. It is public
there, and each style is looked at before it is listed.

> [!IMPORTANT]
> Share only what you made or have the right to share. A style has a program of its own (`layout.js`), which the menu runs
> apart from everything else; install styles from people you trust all the same.

## Views and folders

![The views editor](images/companion-views.png)

Add, reorder and change the views, the games in them and their folders (`views.txt`, see
[Views and folders](Views-and-folders)). A folder's picture can be a picture file, a game's icon or one from SteamGridDB; it is
sent as `/nx2-flow/folders/<folder name>.png`. A folder renamed later needs its picture set again.

## Menu settings

![Menu settings](images/companion-settings.png)

The menu's settings (`menu.cfg`): style, endless shelf, covers, cases, theme, what draws the menu, the levels of sounds and
music, the games folder and how games start. Keys the companion doesn't know are kept as they are. See [Settings](Settings).

## Transfers

Pictures and styles go to the card through a queue with its progress, on the **Transfers** page; a failed file can be sent
again. Games from Unpack show their progress on that page instead.

## Send a game (0.5.0, pre-release)

Puts a game in the menu's games folder as it is, ready to be listed: a NUP, NSP or XCI file (whole, or its parts together, which
are joined), or a game folder already unpacked for LayeredFS. It goes to the same places as [Unpack](#unpack-layeredfs): SD card,
FTP, nx2-flow's Transfer screen or a folder. Nothing on the card is written over, and a send that is stopped or fails leaves
nothing behind.

- **In parts for a FAT32 card.** A FAT32 card takes no file of 4 GB or more, so such a file goes in parts of 4,294,901,760 bytes:
  `Game.nup.001`, `Game.nsp.001`, `Game.xci.001`... A game folder's `romfs.bin` goes as a folder of parts, `romfs.bin/00`, `01`...,
  which kaiHEN reads as one file (Unpack does the same). **As the card needs** cuts them only on a FAT32 card; **Always in parts**
  and **Whole** are there too.
- **The card's type** is found by itself: the computer says it of a card put in it; for the console's card, nx2-flow's Transfer
  screen says it, and over FTP the companion reads `/nx2-flow/cache/card.txt`, which the menu writes each time it starts. Where
  nothing says it, you are asked when it matters.
- **An NSP or XCI** is unpacked by the menu on the console, which needs your console's keys at `/switch/prod.keys`: the page
  offers to send them there (see [your keys](#your-keys)).

Needs a nx2-flow newer than 0.6.4: the card's type from the console, NSP and XCI files in parts, and game folders whose
`romfs.bin` is in parts. NUP files in parts are read by 0.6.4 already.

> [!NOTE]
> On a console, `romfs.bin` in two and three parts was read by kaiHEN and the game ran; a NUP in three parts was read by the game
> loader; NSP and XCI parts were read by the coming nx2-flow. Not tried yet: a real FAT32 card, and games sent to the console by
> the companion itself.

## Unpack (LayeredFS)

![Unpack a game for LayeredFS](images/companion-unpack.png)

Makes the game folder that nx2-flow starts through kaiHEN's LayeredFS, as the menu makes it on the console (see
[Unpacking NUP, NSP and XCI into game folders](Compatibility-and-LayeredFS#unpacking-nup-nsp-and-xci-into-game-folders)), so
that the console doesn't have to. It is **for LayeredFS only**: the game loader runs NUP files as they are.

1. Choose the game: a NUP file (whole, or its parts together), an NSP or an XCI.
2. For an NSP or XCI, choose your own console's `prod.keys`. A NUP file needs no keys. An update's NSP can be added, and a dump
   with several games asks which one.
3. Choose where it goes:

| Where to | What you need |
| --- | --- |
| **SD card** | The card in a reader. The game goes in the menu's games folder. |
| **FTP** | An FTP program running on the console. |
| **nx2-flow's Transfer screen** | The menu's own receiver, open on the console until it ends: the signal button on the shelf, or **Settings > Receive files from a computer**. |
| **A folder** | Any folder of the computer. |

4. Press **Unpack**. The game is sent as it is unpacked, so it takes no room on the computer. **Stop** deletes what was sent.

- The file you give is never changed or deleted (the menu deletes its own once it is unpacked). Added content isn't put in.
- Files of 4 GB or more need an **exFAT** card in 0.4.1. From 0.5.0, a `romfs.bin` that large goes in parts on a FAT32 card.
- A game folder that is already there is never written over: the new one gets the title id after its name.
- A NUP file's contents are checked against the SHA-256 sums it has.
- Not read, as in the menu: sparse RomFS, NCA2, and tickets tied to one console.

### Your keys

> [!IMPORTANT]
> `prod.keys` is read where it is, only its place is remembered, and it is never shown. It is sent nowhere, except, from 0.5.0,
> to your own card or console when you press **Send** beside it: it goes in `/switch/prod.keys`, where nx2-flow reads it to
> unpack an NSP, an XCI or a game card. Other keys there are replaced only if you say so. Use only your own console's keys and
> games you own, and never share keys.

> [!NOTE]
> New in 0.4.0. It was checked against nx2-layered's tools, with real NUP files and with NSP and XCI files made for the tests;
> a real NSP or XCI, and sending a game to a console, haven't been tried yet.

## Compress NUP

![Compress a NUP file](images/companion-compress.png)

Repacks a NUP file as **LZ4B**: files in blocks of 64 KiB, which the game loader (nx2-flow 0.4.1 or later) reads a piece at a
time with little memory. The program's own files (ExeFS), small files and files that don't shrink stay as they are. The source
isn't changed, and the new file can be checked against every file's SHA-256 when it is done.

- NUP files in parts are read as one.
- Files compressed with Zstandard can be kept as they are, so that NUP files that have some can be repacked too.
- A higher level makes a smaller file and takes longer. Many games' large files are compressed already, and those barely shrink.

The LZ4B format and the original repacker, `nup_compress_lz4b.py`, are [hellmew](https://github.com/hellmew)'s work
([pull request #69](https://github.com/Olmectron/nx2-flow/pull/69)). Thank you, hellmew!
