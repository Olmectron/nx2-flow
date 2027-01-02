# Settings

Press **-** on the shelf to open Settings, or use the gear button: move the focus onto it with the D-pad and press **A**, tap it, or
click it with the pointer.

![Settings](images/settings.png)

The settings are in categories, at the left; the rows of the one chosen are at the right.

| Button | What it does |
|---|---|
| Up / Down | On the categories: the next category. On the rows: the next row (seven show at a time; the rest scroll). |
| **A** or Right | On the categories: go to its rows. On a row: open it, or do what it says. |
| Left / Right | Change a row that has arrows. Left on a row without arrows goes back to the categories. |
| **L** / **R** | The previous or next category, from anywhere in Settings. |
| **Y** | Games from: the next of the SD card, the sources turned on, and All sources (the corner at the top right says which). |
| **B** | From the rows, back to the categories; from the categories, close Settings. **-** closes it at once. The settings are saved. |

The help under the rows says what the focused row does. The bottom shows the host and the game loader's path. The game
loader's line is red when `/switch/nx2-flow/nx2-game.nro` is missing.

The settings are kept in `/nx2-flow/menu.cfg`.

## The rows

### Views

The first category: one row for each view, with its folders of games, its layout and whether it is shown. It has a page of its own:
[Views and folders](Views-and-folders.md#the-views-section-of-settings).

### Library

| Row | Choices | What it does |
|---|---|---|
| Games folder | A folder of the card | Where the games are. **A** opens the folder picker (below). Default: `/nx2-flow/games`. |
| Rescan library | A | Reads the games folder again, from scratch. Use it after you copy games with the card out of the console. |
| Check for duplicates | A | Lists NUP, NSP and XCI files of games that are already unpacked to a game folder. See below. |
| Extraction | A | Every NUP, NSP and XCI file on the card: prepare or unpack it, cut it in parts or join its parts, delete it. See below. |
| Back up a game card | A | Backs up the game card in the slot. See [Game card backup](Game-card-backup.md). |

### USB drive and PC

![Settings: USB drive and PC](images/settings-sources.png)

| Row | Choices | What it does |
|---|---|---|
| USB drive | Off, On | Games may be listed from a USB drive. Off: Games from passes it over. |
| PC on the network | Off, On | Games may be listed from a PC on the same network that serves them with the companion. Off: Games from passes it over. |
| Games from | SD card, those turned on, All sources | All sources lists the SD card and enabled remote sources together. Only when one of the two above is on. **Y** anywhere in Settings does the same. Styles can show a button for it (the `source` action; the Channels style has one). |
| USB drive speed | A | (USB drive on) What the drive was measured at when its games were listed, and what games that is enough for. **A** measures again. |
| PC speed | A | (PC on) The same, for the PC. |
| PC address | Found by itself, or typed | (PC on) The PC that serves games. Left to itself, the console asks the network which PC is serving. **A** types an address (`auto` leaves it to itself again). |

Both are **highly experimental** (from 0.7.0). The game loader reads them with any kaiHEN (0.8.0); LayeredFS needs the nx2
fork's kaiHEN files on the card. See [Games from a USB drive](Games-from-a-USB-drive.md) and
[Games from a PC](Games-from-a-PC.md).

The first time a version with these switches starts, it asks which to turn on (one in use from before is on already):

![Asked as the menu first starts](images/sources-welcome.png)

### Starting games

| Row | Choices | What it does |
|---|---|---|
| Switch 2 games | Game loader (default since 0.9.1), LayeredFS | How Switch 2 games start. Leave it on the game loader: LayeredFS is only needed for a game that fails with it, and a game's options (**X > Start with**) can say so for that game alone. The help says whether this kaiHEN has LayeredFS. |
| Switch games | Game loader (default), LayeredFS | How [Switch games](Switch-games.md) start. 32-bit ones always start through LayeredFS. |
| Game language | System (default), or a language | The language games are told the console has, with the game loader. A game's options can say another. |
| Whole RomFS | On, Off | On (default): writes a mark that a fork of kaiHEN reads, to serve the game's `romfs.bin` as its whole RomFS. A large game (many thousands of files) can then start. Stock kaiHEN ignores it. Recommended on, with the newest fork (from `20261208` it keeps `romfs.bin` open: smoother videos, faster starts). A game's options can say otherwise for one game. |
| Loading screens | On, Off | Progress screens while LayeredFS files are prepared or put back. |
| Overlay buttons | A | The buttons that open the game loader's [overlay](Overlay.md) while a game runs: up to eight combinations, each with its own time to hold. |
| Back here after plugins | Off, On | Only with a plugin on the card. Programs started by a plugin end in the homebrew menu. On: they come back to nx2-flow instead. It puts a small program of nx2-flow's in place of `/hbmenu.nro` and keeps the homebrew menu as `/nx2-flow/hbmenu.nro`; it opens as always the rest of the time. Off puts it back. |

On a Switch 1 (nxflow) the first rows only say how games start there: 64-bit ones with the game loader, 32-bit ones in place of an
installed title, through Atmosphère.

### Covers

![Settings: Covers](images/settings-covers.png)

| Row | Choices | What it does |
|---|---|---|
| Covers | Shown, Hidden | Hidden: every game shows its own icon. |
| Covers as cases | On, Off | Covers stand as cases with a side, or as flat pictures. Each console's case has its real size and colour. |
| Download missing covers | A | Gets from GameTDB the covers the games don't have yet. The row says how many have one. Needs internet access. |
| Download all covers again | A | Every cover again, **over the ones there are, also those you put there by hand**. For covers of the wrong game or region, or to have them in another quality. |
| Find by name | On, Off | On (default): a game whose GameTDB code isn't known is looked up by its name, and the code found is kept in `/nx2-flow/covers/ids.txt`. |
| Cover region | By the game, or a region | The region tried first. |
| Cover kind | Whole case, else front; Front only | The whole case has the back and the spine too, and the shelf can turn it. |
| Cover quality | Low, Medium, High | How large covers and backgrounds are downloaded. A size GameTDB doesn't have: the next smaller. Larger ones take more memory. Default: High on a Switch 2, Medium on a Switch 1. |
| Backgrounds | On, Off | With a game's cover, a picture for the styles that show one behind it. They come from SteamGridDB and need a key (next row). |
| SteamGridDB key | A | Your own key, from steamgriddb.com > Preferences > API. It is kept in `/nx2-flow/menu.cfg`: take it out before you share that file. |

### Transfer

| Row | Choices | What it does |
|---|---|---|
| Receive files from a computer | A | Opens the receiver. See [Using the menu](Using-the-menu.md#receiving-files-from-a-computer). |
| Transfer speed limit | No limit, 0.5 MB/s, 1 to 48 MB/s | Caps the receiver's speed. A card that slows down now and then is often quicker at a steady pace. |

### Look

| Row | Choices | What it does |
|---|---|---|
| Style | The styles | Left and right: the next style (a stick pressed in on the shelf does the same). **A** opens the list of styles. See [Styles](Styles.md). |
| Theme | Dark, Light | The colours of the screens. |
| Colours and fonts | A | The style in use's colours (background, its lower part, accent, text, secondary text, panels and the style's own), its font (the menu's, bold, pixels), the size of its text, a shadow under it, and its glass (on or off, blur, tint). Kept apart from the style in `/nx2-flow/style-looks.json`: a built-in style stays as it is and is updated with the menu, and a background picture or movie is never replaced. Text stays readable over whatever colours are chosen. On a colour, **A** types it (`#RRGGBB`), left and right go through the swatches, **X** gives back the style's own. See [Styles](Styles.md#the-users-colours-and-fonts). |
| Renderer | Automatic, GPU, Software | What draws the menu, from the next time it opens. See below. |
| Show frame rate | Off, On | Shows frames a second, and GPU or software, at the top right. |
| Endless shelf | On, Off | On: after the last game the first comes again, and the shelf goes round. Not in styles where that makes no sense (a pile). |
| Button labels | On, Off | The controller's button badges on the buttons on screen. |

### Sound

| Row | Choices | What it does |
|---|---|---|
| Sounds | Off, Low, Medium, High | The menu's sounds as you use it: moving, choosing, going back. A style may bring its own. Default: Medium. |
| Music | Off, Low, Medium, High | The music of the styles that have one (no built-in style has music). Default: Medium. |

On Sounds and Music, left and right change the level (**A** also steps through them). If the console's audio
output can't be used, the menu stays silent and the help of these rows says why. Styles' sounds and music are described
in [Styles](Styles.md#sounds-and-music).

![Settings: Look](images/settings-more.png)

## Games folder picker

![The folder picker](images/picker.png)

1. In Settings, select **Games folder** and press **A**.
2. The picker shows the folders inside the one you are in, and how many games are there (top right).
3. **A** opens the selected folder. **B** goes up a folder (or closes the picker at the top).
4. **X** uses the folder you are in. The games are looked for again.

Folders inside the games folder are looked into too, three levels deep. nx2-layered's game folders in `/nx2/` are always
listed, whatever the games folder is.

## Renderer

| Choice | What it does |
|---|---|
| Automatic | The console's GPU: smoother, and more games on each side. If the GPU stopped the menu the last time (a hang or a crash), the menu draws in software from then on. |
| GPU | Always tries the GPU, even after a failure. Choosing it forgets the earlier failure. |
| Software | Never the GPU, as earlier versions. |

- The change takes effect the next time nx2-flow opens.
- The row says what draws the menu now: "(GPU now)" or "(software now)". The help says why the GPU isn't used, when it isn't.
- If the GPU can't start, the menu draws in software and says why in a note on the shelf.
- **Show frame rate** helps to compare the two.

## Check for duplicates

When a game is on the card twice (its game folder, and its NUP, NSP or XCI file), the shelf shows it once. The file takes room
that LayeredFS doesn't need.

1. Select **Check for duplicates** and press **A**. The row's value says how many files and how much room.
2. The list shows each file, its size, and the folder it is unpacked in.
3. **A** marks or unmarks a file. **Y** marks them all (or none).
4. **X** deletes the marked files. It asks twice. The second answer is **X** only, so two presses of A can't delete.
5. **B** goes back.

The file a prepared game reads isn't in the list: that game needs it.

The games stay, unpacked, with their saves and settings. Without its NUP file a game can't start with the game loader any
more.

> [!NOTE]
> The list is made from the games of the view in use. To see them all, use a view that shows all games (see
> [Views and folders](Views-and-folders.md)).

## Extraction

Every NUP, NSP and game card (XCI) file on the card, whether it is unpacked for LayeredFS yet, and whether it is in parts. A
style's button can open it too (action `extraction`). The top right says the card's kind (exFAT or FAT32) and its free room.

![The extraction screen](images/23b-extraction.png)

- **The first row** says what happens to a file once its game is unpacked (a prepared game's file is always kept): **Delete the file** (default: it keeps room) or
  **Keep the file** (a NUP can then still start with the game loader). A game card's dump of several games is always kept.
- **The second row** says how a game's files (`romfs.bin`) are written when it is unpacked: **In parts when the card needs it**
  (default: on a FAT32 card, an image of 4 GB or more becomes `romfs.bin/00`, `01`... of 4 GB each) or **Always in parts**. kaiHEN
  20261201 and later reads the parts as one image. Not tried on a FAT32 card yet.
- **A** asks to prepare the selected file, or unpack it (**X** in the question), as [a start through LayeredFS
  does](Using-the-menu.md#a-nup-nsp-or-xci-file-through-layeredfs) (NSP and XCI need your keys).
- **X** cuts a file of more than 4 GB into parts (`Game.nup.001`, `.002`... of 4 GB at most), or joins a file's parts into one.
  - It's done in place: the card only needs room for one part besides the file.
  - It can't be stopped half way. If the console is turned off during it, nx2-flow finishes it the next time it opens; nothing
    of the game is lost.
  - Joining a file of 4 GB or more needs an exFAT card.
- **Y** deletes the file (it asks twice; the second answer is **X**). Its saves and settings stay.

**Files in parts.** nx2-flow and its game loader read a NUP in parts. nx2-flow also reads an NSP or XCI in parts named
`Game.nsp.001`, `Game.nsp.002`... (or `.part1`, `.part2`...): they are listed as one game and unpacked as one file. The
receiver writes a file of 4 GB or more in such parts on a FAT32 card.

## Download covers

1. Connect the console to the internet.
2. Select **Settings > Covers > Download missing covers** and press **A**.
3. The help under the row shows the progress, then how many were downloaded and how many weren't found.

Each game is looked up by its name in GameTDB's list. When the cover is of another game, type the right code in that game's options >
**Covers** > **GameTDB code**, then **Download it again**. The codes are kept in `/nx2-flow/covers/ids.txt`, one line per game:
`<title id>=<GameTDB code>`.

The whole wrap is tried first, then the front. They are saved in `/nx2-flow/covers/full/` and `/nx2-flow/covers/`; backgrounds, in
`/nx2-flow/backgrounds/`.

## menu.cfg

Most settings are written for you: for example `sounds=` and `music=` (`off`, `low`, `medium` or `high`). A few can only
be set by hand in `/nx2-flow/menu.cfg`:

| Key | What it does |
|---|---|
| `transfer_block_kb` | The receiver's write to the card, in KB (64 to 4096; 1024 when absent). |
| `transfer_queue` | How many blocks may wait for the card (2 to 64; 8 when absent). |
| `transfer_rcvbuf_kb` | The network buffer, in KB (64 to 2048; 256 when absent). |
| `split` | MB: a received file larger than this is written in parts of this size. |
| `unpack_keep` | `on`: a NUP, NSP or XCI file is kept once its game is unpacked (the extraction screen's first row sets it). |
| `romfs_parts` | `always`: a game folder's `romfs.bin` is always written in parts; `auto` (default): only when the card needs it. |

The menu also writes `/nx2-flow/cache/card.txt` (`fs=exfat` or `fat32`, `size=`, `free=`, `by=`) for the companion program,
and the receiver's PING says ` fs=exfat` or ` fs=fat32` after its version.

`docs/layout.md` in the repository lists every key.

## Games from a USB drive or a PC (highly experimental)

![Settings: Games from](images/games-from-sd.png)

**Games from**, the second row, says where the games listed are: the SD card, a USB drive, or a PC on the same network
that serves them with the companion. Choose **All sources** to list the SD card and the enabled remote sources together,
with games started from their own device. Copies on different devices are listed separately. Views with their own folders
keep those folders. Games from a drive or a PC are read from there as they run. Both are
**highly experimental and at your own risk** (from 0.7.0), and LayeredFS needs the nx2 fork's kaiHEN files on the card
for them (`/kaihen/bin/hen/main` and `/kaihen/bin/ro/main`, in a zip with the release). Without them their games start with the
game loader (0.8.0).

- [Games from a USB drive](Games-from-a-USB-drive.md): the drive, the game folders on it, the speed it needs.
- [Games from a PC](Games-from-a-PC.md): the companion's Serve games page, a cable or Wi-Fi, the speeds measured.
