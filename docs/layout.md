# What is where, and how the programs talk

Two homebrew programs, both in one folder of the card so that the homebrew menu shows one entry:

```
/switch/nx2-flow/nx2-flow.nro      the menu: lists the games, starts one, receives files from a computer
/switch/nx2-flow/nx2-game.nro      the game loader: runs the game of one NUP file. Started by the menu, not by hand
```

On a Switch 1 the menu is called nxflow, and both programs go in `/switch/nxflow/` instead: `/switch/nxflow/nxflow.nro` and `/switch/nxflow/nx2-game.nro`.

## On the card

```
/nx2-flow/menu.cfg                 the menu's settings, lines of key=value
/nx2-flow/games/                   the games (the default; menu.cfg's "games" names another folder): NUP files, NSP files,
                                   and game folders (below)
/nx2-flow/.layered                 while a game is in a title's place through LayeredFS: what was moved, to put it back
/nx2-flow/layered-restore.txt      what putting it back did, the last time
/switch/prod.keys                  the console's keys, to unpack an NSP file (Lockpick_RCM writes them there). Read on the
                                   console only
/nx2-flow/covers/<ID>.jpg|png      a game's front cover;  covers/full/<ID>.jpg|png  the whole wrap
/nx2-flow/covers/ids.txt           lines of <title id>=<GameTDB code>: which code a game's cover is filed under
/nx2-flow/cache/                   the menu's own: what it read of each NUP file (library.txt), what each NSP and XCI file holds
                                   (contents.txt) and the games' icons
/nx2-flow/transfer.log             the menu's own: the figures of every large file received from a computer
/nx2-flow/menu-log.txt             the menu's own: each step of its start, written and flushed as it goes (for when it ends
                                   before drawing); gpu-log.txt and gpu-stderr.txt are what its GPU start and driver said
/nx2-flow/<title id>/              one game's folder, named by its title id (16 hex digits, lower case):
    save/                            its saved data: the slot named "default"
    saves/<slot>/                    its saved data, other slots: one folder each, named by the user
    lfs-save/<user>/                 its saved data when it runs through LayeredFS, one folder for each user of the console
    lfs-saves/<slot>/<user>/         the same, other slots (apart from the game loader's: the two are kept separately)
    lfs-save/device/                 (in any slot, beside the users') the save a game keeps for the whole console
    layered-log.txt                  what the last start through LayeredFS did
    exefs_patches/                   (also copied to sdmc:/kaihen/exefs_patches/nx2-flow/ while it runs through LayeredFS)
    cache/<index>/                   its "cache storage", what a game keeps that it can make again: one folder for each
                                     index (four hex digits), apart from the saved data and the same for every slot
    beside.txt                       the files of its update and DLC, a path a line: written by the menu as it starts an NSP, an
                                     XCI or an unpacked game (its unpacked update's folder) with the game loader, which looks by itself only in the game's own folder
    log.txt  log.prev.txt  crash.txt the loader's log of the last run, of the one before, and a run that ended badly
    mods/                            files laid over the game's own (the default set)
      exefs/                         (game loader) a mod's code modules, NSO files named as the game's (main, subsdk0..9,
                                     sdk): in place of the game's when it is of the same build, or as one more (subsdk9) when
                                     a patch of main goes to it. Not with mods=off, hooks=off or exefs=off;
                                     a mod in modsets/ has its own: modsets/<name>/exefs/, used while the mod is on
    modsets/<name>/                  other sets of such files, one folder each
      (a set's) Code/                not the game's files: mods' code, <name>.nxh (nx2-relink's hook files, made for one
                                     game and one version of it: checked, then mapped and called before the game starts,
                                     at most 4), and the empty switch files such code looks for
    exefs_patches/                   IPS / IPS32 patches for the game's modules, named by NSO Build ID (<build_id>.ips[32],
                                     directly here or one subfolder deep as <mod>/<build_id>.ips[32]). The menu turns a folder off
                                     by renaming its files <build_id>.ips[32].off (the loader and kaiHEN take only names that end
                                     in .ips or .ips32); an optional <mod>/group.txt names its kind ("none": no kind), else its
                                     name does ("fps": frame rate; 720p, 1080p, 1440p, 4k: resolution): one of a kind on at a time
    game.cfg                         the game's settings, lines of key=value
    debug                            an empty file: the detailed log is on
    nvnnative                        an empty file: the game's calls to the graphics driver are not counted by the loader
                                     (the log then has no line of how fast the game runs). For a game that needs it only
    swkbd                            (optional) the inline keyboard of a game run with the compatibility mode, which the loader
                                     starts itself: lines keyboard=inline (the default: the system's, over the game) | full (the
                                     system's, over the whole screen) | auto (none: the file's own line of text is typed) | off
                                     (the game's SDK's own, which the console refuses), wait=N (auto's pictures), and a line of text
```

`<ID>` is the title id, or the code GameTDB names the game's cover by.

## Starting a game through kaiHEN's LayeredFS

kaiHEN 20261128.1 and later serve a game's code and files from the card in place of a title installed on the console (its
LayeredFS: `sdmc:/kaihen/contents/<title's folder>/`). A game started that way runs with its own code, graphics driver and shaders,
as on its own console. Since 0.9.1 the game loader is the default for Switch 2 games too (menu.cfg's `start_switch2`, `loader` or `layered`; it was `start`
before, which is no longer read). A kaiHEN without LayeredFS (its protocol below 13,
or LayeredFS off) starts NUP files with the game loader as before, and says so.

The game is to be a **game folder**:

```
<games folder>/<name>/exefs/          its program: main, sdk, subsdk0.. (or exefs.nsp), and <name>.stub for a module it hasn't
<games folder>/<name>/romfs.bin       its files as one RomFS image (or a romfs/ folder of loose files). Of 4 GB or more: an exFAT card
<games folder>/<name>/info.txt        title_id, kind (1 compatibility mode, 2 native, 3 enhanced edition), title, publisher,
                                      version, save, journal: lines of key=value. Optional (then main.npdm says the title id)
<games folder>/<name>/icon.jpg        its icon (optional); control.nacp, its control data (optional)
```

Since 0.9.0 the menu asks to *prepare* a file first, and to unpack it as the other answer (X). A prepared game's folder has the game's
`exefs/` and, in place of `romfs.bin`, a map of its files in the NUP, NSP or XCI file, which is kept and read as the game runs:
`romfs.map` (64-bit, read by the stand-in module), or `rom32.map` (32-bit, read by a module the menu puts in its code,
`loader/rom32`). A NUP's Zstandard files are written again in LZ4 blocks to `romfs.extra` (and `romfs.extra.1`...).

nx2-layered's game folders (with its direct.txt) are taken as they are. Unpacked, the menu makes one:

- of a **NUP file**, when it is first started this way: it asks first, unpacks it (the game and its updates' files laid over it, and
  its added content in `aoc/`), and deletes the NUP file once the folder is whole;
- of an **NSP file**, with `/switch/prod.keys`, and with its update's
  NSP when it is beside it (its title id ends in 800). Both are deleted once the folder is whole;
- of a **game card's dump (XCI)**, the same way (its "secure" partition's NCAs; an update on the same card is laid over the
  game). A card of several games asks which one; such a dump is kept, so that its other games can be unpacked too.

nx2-layered's game folders (`/nx2/<name>/`) are listed too, read where they are, with nx2-layered's own slots of saves
(`save-lfs/`, `save-lfs-<N>/`: the slot named N). A NUP, NSP or game card's dump of a game whose folder is on the card already is
listed with the folder, as one game: starting it asks whether to delete that file to keep room (X keeps it, and it isn't asked
again: game.cfg's `keep_file=on`); where LayeredFS isn't to be used (a kaiHEN without it, or the game set to the game loader), its
NUP file is what starts.

A 32-bit game runs in place of a 32-bit title with the same address space, else (kaiHEN 20261201 or later) of a 64-bit one whose
main.npdm could be read; a Switch 2 Edition in place of a Switch 2 Edition, else of a 64-bit Switch title. Each title's main.npdm is read through kaiHEN's fsp-ldr clone (a copy kept in `/nx2/.npdm/<id>.npdm`): its
bits, its system resource size (a title that keeps less than the game's main.npdm asks isn't taken, unless Whole RomFS is on),
and its ACI services (one the game uses that the title doesn't allow is warned of before the start).

Its saves through LayeredFS are one for each user, in slots apart from the game loader's (`lfs-save/`, `lfs-saves/<slot>/`): the
slots screen works on these when the game starts this way, and can copy the game loader's saves of a game (earlier versions of
nx2-flow) into the slot in use, for each user. When the title's save is smaller than the game asks, the menu says so: the game
can be started all the same, or the title's save enlarged first (asked in red: it can't be undone; each save is copied to
`/nx2/.donor-saves/<title>/before-enlarge/` first). When the title is a game card's that isn't in, the menu says what to do, and
"Load settings" opens the game's options for its start through LayeredFS alone (+ starts it again).

No screen is shown before it starts. The Start page of the game's options says what the start will do (nx2-layered's
screen's facts): the title it runs in place of, the stand-in, whole RomFS and Start; the slot of saves (in place of itself: the
console's own saves, recommended, or a slot) is on the Saved data page. A warning of the title's save comes first: smaller than
the game's, or the game's size not known (its files have no control data: then it is taken from its saves on the card, or not
known at all); X enlarges the title's save there (asked in red). X on the shelf opens the game's options. A start made without it asks
the same things when it finds them. What it changes is the game's game.cfg, never nx2-layered's donor.cfg.

Starting it (lfs/lfs_run.c, after nx2-layered's launcher, whose code it shares):

1. what an earlier start moved is put back (nx2-flow's `.layered`, and nx2-layered's `/nx2/.layered`);
2. the title to run in place of is picked (game.cfg's `donor`): of the game's kind, the title the menu is opened over first;
3. the game folder's exefs/ and romfs.bin are moved (renamed) into `sdmc:/kaihen/contents/<title's folder>/`, a folder of mods
   the title had there set aside; the game's mod set is **copied** there as `romfs/` (loose files, which kaiHEN takes before
   romfs.bin's; a set with a romfs/ folder in it, as Atmosphère's are, gives that folder; Code/ is the game loader's and isn't
   copied), and its exefs_patches/ to `sdmc:/kaihen/exefs_patches/nx2-flow/`. Before that, an empty `romfs.whole` is made beside
   romfs.bin when the game is to have its whole RomFS (game.cfg's `whole`, else menu.cfg's), and deleted when it isn't; it goes
   in with romfs.bin (and `romfs.layer.bin`, when the folder has one). A fork of kaiHEN serves romfs.bin with that mark as the
   game's whole RomFS, in place of the title's, instead of laying its files over the title's one by one: a game of very many
   files fits that way. Stock kaiHEN ignores the mark. A game whose files are a romfs/ folder never gets it. With it, an empty
   `exefs/main.npdm.srs.<8 hex>` gives the game its own system resource size (its main.npdm's word 0x14), which the fork serves
   in the title's main.npdm; and the folder's `ngc-sdk.nso`, when it has one, goes in as `exefs/sdk` (the game's own kept as
   `sdk.nx2`). Put back takes these out again;
4. the title's saves are copied to the card the first time (`sdmc:/nx2/.donor-saves/`, shared with nx2-layered), and each user's
   is given the game's from `lfs-save/<user>/`;
5. the system is asked to start the title, and the menu ends.

The next start of nx2-flow puts it all back: the game folder's files moved home, the copies deleted, the game's saves copied to
its slot and the title's own put back.

## menu.cfg

| key | meaning |
|---|---|
| `games` | the folder the games are in (`/nx2-flow/games` when absent) |
| `start` | `loader`: Switch 2 games start with the game loader; anything else: through kaiHEN's LayeredFS when it has it |
| `start_switch` | `layered`: Switch games start through LayeredFS; anything else: with the game loader (a 32-bit one always through LayeredFS) |
| `language` | the language games are told the console has, with the game loader (as a game's own `language`, below); not there: the answer of the game it is started over |
| `whole` | `off`: a game started through LayeredFS has its `romfs.bin` laid over the title's files one by one, unless its game.cfg says otherwise (below); anything else: served as its whole RomFS |
| `style` | how the games stand on the shelf, by name (`Showroom` when absent) |
| `covers` | `hidden`: every game shows its own icon; anything else: covers are shown |
| `cases` | `off`: covers are flat pictures; anything else: they stand as cases |
| `theme` | `light`, or dark |
| `transfer_kbps` | the most the menu's file receiver takes from the network, in KB a second; 0 or absent: no limit |
| `transfer_block_kb` | the receiver's one write to the card, in KB (64 to 4096; 1024 when absent) |
| `transfer_queue` | how many such blocks may wait for the card before the network is held back (2 to 64; 8 when absent) |
| `transfer_rcvbuf_kb` | the receiving socket's own buffer, in KB (64 to 2048; 256 when absent) |
| `split` | MB: a file the receiver is sent that is larger than this is written in parts of this size (`Name.001`, `Name.002`, ...). Absent: a file is written whole, and in parts of just under 4 GB only where the card can't take it whole |
| `overlay_keys` | the button combinations that open the game loader's overlay menu (Settings > Overlay buttons), separated by commas: each is button names joined by `+` (`a b x y l r zl zr plus minus up down left right lstick rstick`, two at least), `/`, and the seconds they are held first (0, at once, to 10). Up to 8. Absent or nothing understood: `plus+minus/2,l+up+rstick/0` |

The loader reads only `overlay_keys` of these (a game's own game.cfg `overlay_keys` comes first): the rest are the menu's.

## game.cfg

Written by the menu, read by the loader. A key that is absent or empty means the default.

| key | meaning | default |
|---|---|---|
| `mods` | `off`: nothing of the mod set is used, neither its files nor its code | on |
| `modset` | the folder under `modsets/` to lay over the game | `mods/` |
| `modson` | the folders of `modsets/` checked, a `\|` between their names; they are used together, in place of `modset`, through LayeredFS and, since 0.8.0, with the game loader. Where two have the same file, the one named later gives it; with the game loader the `Code/` of each is loaded | none |
| `standin` | through LayeredFS: `off` leaves the stand-in module out: a service the title doesn't allow is refused, as the console does, the saves are swapped with the title's and the game sees the title's DLC | on |
| `aoc` | through LayeredFS: `off`: the DLC in the game folder's `aoc/` isn't given to the game | given |
| `sdsaves` | through LayeredFS: `off` swaps the slot's saves with the title's while the game runs, as before; on, the game reads and writes them straight on the card | on |
| `hooks` | `off`: the mod set's code (`Code/*.nxh`, below, and the modules of its `exefs/`) is not loaded; its files still are | on |
| `exefs` | a mod's modules (`exefs/`, game loader): `off`: none is loaded; `on`: every one is, also one of another build of the game or that nothing in `main` goes to. By hand: the menu has no row for it | those that can work with the game |
| `save` | the slot of saved data to use: the name of a folder under `saves/` | `save/` (the slot "default") |
| `memory` | MB the game is told of (2048 to 8992). **Advanced** | decided by the loader |
| `compat_memory` | MB (256 to 4094) kept for the Switch 2's own code for Switch games, its graphics most of all (a Switch game's NSP, game loader). Less leaves more to the game; too little may break its graphics or end it, even long after the start. Up to 3072 it is never more than fits beside the game's memory. Read at the start only | as much as fits, up to 3072 |
| `compat_graphics`, `compat_movie`, `compat_audio`, `compat_misc` | 64-bit compatibility control bitmasks (decimal or `0x...` hex) handed to the Switch 2's compatibility modules (`compat1`/`compat2`) at start. By default `compat_movie` sets bit 13 (`0x2000`), restoring Switch 1's 4-buffer `video-frame-count` in `compat2`'s `movie::Decoder` to prevent frame-queue deadlocks; `compat_movie=0` restores `compat2`'s 8-buffer default. **Advanced**, by hand: the menu has no row for them | `0` (`compat_movie`: `0x2000`) |
| `room` | MB the loader keeps for itself while it opens the game (128 to 2048); what the game turns out not to need of it is given back to the game. **Advanced** | 1024 |
| `modules` | `whole`: no module is merged with another; `merge`: all that may be are. **Advanced**, by hand: the menu has no row for it | merged only when the game needs the places |
| `dlc` | `off`: the add-on content the NUP file holds is not given to the game. By hand: the menu has no row for it | given |
| `start` | `layered` or `loader`: how the game starts (a 32-bit Switch game, through LayeredFS only; a file of a USB drive or a PC, with the game loader only). An NSP or an XCI with the game loader is read in place, with its update and add-on content in it or beside it, opened with `/switch/prod.keys` and run through the Switch 2's compatibility modules (`/nx2-flow/compat/compat0-2.nso.zst`): experimental | menu.cfg's |
| `overlay` | `on` or `off`: the game loader's overlay (its menu, opened by the buttons of `overlay_keys`, below and in menu.cfg; the performance panel). Off by default for Switch 2 games: it takes about 13 MB of the game's own memory | on for a Switch game, off for a Switch 2 game |
| `screen` | `full`: a Switch game (game loader) is told the size of the screen as the system says it, 3840x2160 on a 4K one. A Switch never says more than 1080p docked and 720p in handheld, and a game that makes its picture that big runs out of memory. By hand: the menu has no row for it | 1920x1080 docked, 1280x720 in handheld |
| `cores` | `wide`: a Switch game (game loader) also runs on the Switch 2's cores 3 to 5; its main thread keeps core 0 to itself. Needs a loader that knows the key | three cores, as the game was made |
| `overlay_keys` | this game's own combinations for the overlay's menu, as menu.cfg's `overlay_keys` | menu.cfg's |
| `fps`, `show`, `panel`, `panelshown`, `panelback`, `opacity`, `gputime`, `renderres`, `framerate`, `refresh`, `mode`, `handheldboost`, `fsr`, `vrr`, `boost`, `resolution`, `forcefps`, `over60` | the overlay's choices from the start: `fps=on`; `show=cpu,gpu,ram,res,mode,graphs`; `panelshown=off` (the panel hidden, what it shows kept); `panel=fps\|compact\|full\|graphs`; `panelback=lines`; `opacity=75\|50\|25` (a see-through panel); `gputime=off`; `renderres=off` (the size the 3D is drawn at isn't looked for; by hand: the menu has no row for it); `framerate=unlocked\|30\|40\|60\|120` (the most frames a second; `unlocked`: as fast as the screen shows them); `refresh=60\|120` (Switch games: the screen's refresh rate; left out, 120 Hz only with a limit of 40 or 120); `resolution=360\|480\|540\|720\|900\|1080\|1440\|2160` (EXPERIMENTAL: the height the game's 3D is drawn at, read as the game starts; the picture shown keeps its size); `forcefps=60\|90\|120` (EXPERIMENTAL: the screen's waits given as often as that, for a game that holds itself by them); `over60=on` (EXPERIMENTAL, Switch games: may be shown above 60 fps with a limit past 60 and a 120 Hz screen; left out, 60 at most as always, the menu only sets it); `mode=handheld\|docked`; `handheldboost=on` (in handheld on a charger, the docked speeds); `fsr=on\|sharper\|none` (Switch games); `vrr=on\|off`; `boost=always`. The game's options (Performance, Overlay) set them; the overlay's menu changes them while the game runs, and the loader then writes them here (`fps` to `opacity`, `framerate` to `boost`, `resolution`, `forcefps`, `cores` and `compat_memory`: the keys changed only, every other line kept; by way of `game.cfg.new`) | as the game is |
| `compat` | `off`: a Switch game's NSP, or a NUP that holds a Switch program, started with the game loader is run without the compatibility modules | with them |
| `exorder` | `on` or `off`: with the game loader, the exclusive accesses (`ldxr`/`stxr` and their kin) in the game's own modules are given acquire and release ordering, as the SDK's own are. For a game whose locks were written without it, which closes at random with 2168-0002 on a Switch 2. Ordering only takes outcomes away, so it does no harm to a game that doesn't need it. By hand: the menu has no row for it | on on a Switch 2, off on a Switch 1 |
| `logwait` | `off`: with the game loader, the game's threads don't wait for their log lines to be on the card. For a game that fails only because its start is slowed by the log; the last lines before a crash may then be missing. By hand: the menu has no row for it | they wait |
| `language` | the language the game is told the console has, with the game loader: `ja` `en-US` `en-GB` `fr` `fr-CA` `de` `it` `es` `es-419` `nl` `pt` `pt-BR` `ru` `ko` `zh-Hans` `zh-Hant` (also `zh-CN` `zh-TW`); `system`: the answer of the game it is started over. It must be one the game has | menu.cfg's |
| `donor` | the title it runs in place of through LayeredFS: `current` (the title the menu is opened over), `random`, or a title id | automatic |
| `self` | `off`: it never runs in place of its own installed copy | it may |
| `whole` | `on` or `off`: whether its `romfs.bin` is served as the whole RomFS (below) | menu.cfg's |
| `selfsave` | the slot it plays with when it runs in place of itself (its installed copy); empty: the console's own saves, untouched | the console's |
| `ngc` | `off`: the folder's `ngc-sdk.nso` (nx2-layered's name filter stand-in) isn't put in as the game's sdk | put in, when there is one |

The advanced ones are shown behind a warning: a wrong value keeps a game from starting. Removing the key puts it right again.
The detailed log is not a key: it is the file `debug` in the game's folder.

A slot's name, as the menu makes them: letters, digits, spaces, `-`, `_` and `.`, at most 32 characters, never `default` (that
is `save/`). A `save` that names a folder that isn't there is the loader's to make.

## Starting a game

The menu asks the homebrew loader to start `nx2-game.nro` next (`envSetNextLoad`) and exits. The arguments:

```
argv[0]   sdmc:/switch/nx2-flow/nx2-game.nro
argv[1]   the NUP file, as a path of the card: sdmc:/nx2-flow/games/Some Game.nup
argv[2..] menu=sdmc:/switch/nx2-flow/nx2-flow.nro      (optional: what to start again when the game is closed)
          room=<MB>                                    (optional: game.cfg's "room", which the loader must know before it can read files)
          by=<menu name and version>                   (optional: for the log)
```

`argv[1]` may also be an NSP or an XCI of a Switch game (`.nsp`, `.xci`, whole or in parts), or an unpacked folder (`exefs/` and
`romfs.bin`). Of an XCI with several games in it, the one meant is named after the path: `Some Card.xci#<its title id, 16
digits>`. A game on a USB drive or on a PC, a file or a folder, is named as the drive or the PC has it, and the loader reads it
itself (`loader/runtime/remote.c`):

```
argv[1]   usb:/<folder>  or  net:/<folder>              (the folder with romfs.bin, one file or a folder of parts 00, 01, ...)
          usb:/<file>    or  net:/<file>                (a .nup, .nsp or .xci; one file, or a folder of its name with the parts)
argv[2..] home=sdmc:/nx2-flow/usb/<name>              (its folder on the card: info.txt, control.nacp, and exefs/ when the drive has none)
          pc=<address:port>                            (net: only; a private address)
          usb_urb=<bytes>  usb_urbs=<count>            (usb: only; the read form the menu measured, 4096 and 4 when absent)
```

Everything else the loader needs it reads from the NUP file and from the game's folder.

## A NUP file in parts

For a card that takes no file of 4 GB (FAT32) a NUP file may be kept cut in parts, made with any tool that cuts a file in
pieces. `loader/runtime/nupparts.h` is the one place that says which names are one game's parts; the loader and the menu both
use it.

```
Game.nup.001  Game.nup.002           a number as the last ending (from 0 or 1; any number of digits up to four)
Game.nup.part1  Game.nup.part2       "part" and a number
Game.nup.aa  Game.nup.ab             letters, after ".nup" only
Game.nu0  Game.nu1                   the ending's last letter made a number
Game.part1.nup  Game.001.nup         the number before the ending
<folder>/00  <folder>/01             nameless parts: the folder is the game, and may hold other files beside them
```

- One game's parts share the name and the way they are numbered, follow one another from 0 or 1 with none missing, and are at
  least two (a folder of nameless parts may hold one). A name that looks like a part and has no such company is a file of its
  own if it ends `.nup`, and nothing otherwise.
- The parts are the whole file's bytes in order; they may be of any sizes.
- `argv[1]` for a game in parts is its first part (`sdmc:/nx2-flow/games/Game.nup.001`) or, for nameless parts, the folder.
  The loader finds the rest beside it.
- The menu looks into the folders of the games folder: a folder that holds one game's parts and no other game's file is that
  game; any other folder's files are listed as the games they are. What only looks like parts (its first isn't a NUP) hides nothing
  else in its folder.
- An NSP or XCI file may be in parts too: `Game.nsp.001`, `Game.nsp.part1`, or nameless parts in a folder whose name ends `.nsp` or
  `.xci`.
- A folder that the console itself takes for one file (the archive attribute set, as its own tools make them for a file of
  4 GB on such a card) is opened as that file: it needs none of this.

## Receiving files from a computer

The menu has a screen that does what Toronja Transfer does (toronja's `tools/transfer-nx`): it listens on TCP port 28302 and speaks
the same protocol ("TTX1": PING, LIST, PUT, GET, DELETE, HASH, MKDIR), so the same program on the computer sends to either. It
listens while that screen is open, and looks for games again when it is closed.

Nothing is different on the wire. What is different is how a file is received (`menu/source/transfer.h`): the network fills
blocks of one size (`transfer_block_kb`), a second thread writes each to the card with a single write, into a file given its whole
size first, and at most `transfer_queue` blocks wait between the two: when the card falls behind, the menu stops reading the
socket, whose buffer is small (`transfer_rcvbuf_kb`), so the sender is held back by the connection itself. `transfer_kbps` caps the
pace from the first byte. Every file of 8 MB or more leaves three lines in `/nx2-flow/transfer.log`: seconds, MB a second, the
longest time with nothing written, how full the queue got, how long the writes took, and where the time went.
