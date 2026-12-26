# Using the menu

## The shelf

![The shelf](images/shelf.png)

| Where | What it shows |
|---|---|
| Top left | `nx2-flow`, the view in use, and the folder open, if any. |
| Top middle | The title the homebrew menu was opened over (the host) and what it has. Yellow when it has little memory. |
| Top right | Which game is selected, of how many ("3 of 8"). |
| Middle | Your games, as the style places them. |
| Under the games | The selected game's name, publisher, version and slot of saved data. |
| Bottom | Buttons: Settings (gear), Receive files (signal), the game's buttons, and Exit (power). |

Some styles move, hide or replace these parts. See [Styles](Styles.md).

## Buttons on the shelf

| Button | What it does |
|---|---|
| D-pad or left stick | Move through the games. Left and right on a shelf; up and down too in a grid or a list. |
| **A** | On a shelf that goes from side to side: bring the selected game forward, with its **Start** and **Options** buttons (below). In a grid, a list or an arranged style: start it. On a folder: open it. On a homebrew program: start it. |
| **B** | Close the folder that is open. When a button is focused: back to the games. |
| **L** / **R** | The previous or next view: all games, Switch 2, Switch 1, installed, homebrew... |
| Left or right stick pressed in | The next style. |
| **ZL** / **ZR** | Jump several games back or forward (a page of a grid, a screenful of a list, five on a shelf). |
| **X** | The selected game's options. On a homebrew program or a folder of the card: what can be done with it. |
| **Y** | Turn the case round: its back shows the version, title id and file. |
| **-** | Settings. |

A style can give **X** and **Y** other work (*Front* opens the options with both). These are the buttons since 0.9.0: before, **Y**
opened the options and **X** turned the case.

Held directions repeat. With **Endless shelf** on (see [Settings](Settings.md)), the first game comes again after the last.

### Arranged styles

Some grid styles keep the games in places on pages, with empty places between them. You can move games there:

1. Hold **A** on a game for half a second. It is picked up.
2. Move to another place.
3. Press **A** to put it there. The game that was there goes to the place it came from. **B** leaves it where it was.

A short press of **A** starts the game. **ZL** and **ZR** go a page back or forward.

In the arranged styles that show folders (Channels, Glass, Pastel):

- **A** on an empty place makes a new folder there. Type its name at once.
- Pick a game up (hold **A**), move onto a folder and press **A**: the game goes into the folder.

See [Views and folders](Views-and-folders.md#making-a-folder-on-the-shelf), and for a folder's picture,
[A folder's picture](Views-and-folders.md#a-folders-picture).

### The buttons on the screen

Receive files, Exit and some others have no button of the pad of their own. You reach every button on the screen with the
D-pad:

1. Move past the last game in a direction (for example, down from the shelf).
2. The focus moves onto the nearest button drawn that way. It lights up.
3. Move with the D-pad between the buttons. Moving back onto a game selects it.
4. Press **A** to use the focused button. **B** brings the focus back to the games.

![The Style button focused](images/focus-buttons.png)

| Button | What it does |
|---|---|
| Play (or Start) | As **A**: brings the selected game forward, or starts it. |
| Flip | As **Y**: turns the case round. Its back shows the version, title id, slot of saved data, file and size. |
| Game settings (or Options) | As **X**: the selected game's options. |
| Style | The next style. |
| Views | The next view. |
| Gear | As **-**: Settings. |
| Signal | Receive files from a computer. |
| Power | Exit nx2-flow. |

![A case turned round with Flip](images/flipped.png)

A style can show other buttons, or fewer. When a style hides the corners, a small gear, info and power button stay at the
top right.

### When there are no games

The shelf says **No games found**, and where it looks for them. Put games in that folder, pick another folder in
[Settings](Settings.md), or receive them from a computer (the signal button). In a view with nothing in it, the shelf says
**Nothing in this view**: press **L** or **R** for another view.

![An empty shelf](images/no-games.png)

## Touch screen

| Gesture | On the shelf | On a screen over the shelf |
|---|---|---|
| Tap | A button: pressed. On a shelf: a game at the side comes to the front, the front one starts. In a grid or a list: the game tapped starts. | Same as **A**. |
| Swipe left or right | Moves the games with the finger. In an arranged style: a page. | Left or right. |
| Swipe up or down | In a list or a grid: moves through the games. | Moves through the rows. |

On a question, only a tap on one of its buttons answers it. A tap anywhere else does nothing.

## Joy-Con 2 as a mouse

Put a Joy-Con 2 on its side on a table, its sensor down, and slide it, as a mouse. A cursor shows on the screen once it
has moved a little. Its R or ZR (L or ZL on a left Joy-Con) is the left click, and its stick is the wheel.

![The pointer as a hand](images/pointer-hand.png)

| Mouse | On the shelf | On a screen over the shelf |
|---|---|---|
| Move | In a grid or a list, the game under the cursor is selected. | - |
| Left click | A button: pressed. On a shelf: a game at the side comes to the front, the front one starts. In a grid or a list: the game under the cursor starts. | Same as **A**. |
| Right click | Close the folder that is open, or stop moving a game. | Same as **B**. |
| Wheel | Move through the games. | Up and down. |

- On a question, a left click answers only on one of its buttons; a right click is **B**.
- The cursor hides after 8 seconds without moving, or when you use the D-pad or A. After 8 seconds still, the Joy-Con
  is a controller again: slide it to have the cursor back.
- While the Joy-Con 2 is a mouse, its shoulder buttons are its clicks and its stick the wheel, not the pad's. The other
  Joy-Con's buttons work as always.
- The style decides the cursor: an arrow, a hand, or a picture of its own, its size and colours
  ([Styles](Styles.md#cursor)).
- **Settings > Look > Show frame rate** also shows what the mouse is doing, under the frame rate: which Joy-Con (L or R),
  *on table* or *in hand*, and where it points.

## Starting a game

Select it and press **A**. On a shelf that goes from side to side (Coverflow, Showroom and the others that move left and
right, but not Front, Home, Showcase, Super and Tiles, which start the game at once), the game comes forward, as in WiiFlow: its case large on the left, what it is and how it starts on the right, and two
buttons under that.

![A game brought forward](images/zoom.png)

| Button | What it does |
|---|---|
| Left / Right | Choose **Start** or **Options**. |
| **A** | Start the game, or open its options. |
| **X** | Its options. **B** there comes back here. |
| **Y** | Turn the case round. |
| Right stick | Turn the case a little, any way. It comes back when you let go. |
| **B** | Back to the shelf. |

A tap or a click works on the buttons too; beside them, it goes back. In a grid, a list or an arranged style, **A** starts the
game at once. A style can choose either way (`navigation.select` in its style.json, see [Styles](Styles.md)).

The start itself shows no screen of settings first: what a game needs is set once in its options (below). What depends on the
way it starts follows from what the game is and from [Settings](Settings.md) > **Starting games**: by default every game starts with the game loader (Switch 2 games too, since 0.9.1). LayeredFS is only needed for
a game that fails with it, and for 32-bit Switch games.

A game you played through LayeredFS before asks **Bring your LayeredFS save?** the first time: see
[here](Compatibility-and-LayeredFS.md#a-game-you-already-played-through-layeredfs).

### A game folder (through LayeredFS)

1. Press **A** on **Start** (or **+** in its options).
2. The menu puts the game in place of the title, and asks the console to start that title. nx2-flow closes.
3. The game runs. When you close it and open nx2-flow again, everything is put back: the game's files, its saves to its
   slot, and the title's own saves, if they were swapped (by default they aren't touched).

If the same game is also on the card as a NUP, NSP or XCI file, the menu asks first whether to delete that file to keep room.
**A** deletes it and starts. **X** keeps it and starts (and doesn't ask again). **B** goes back.

### A NUP, NSP or XCI file (through LayeredFS)

The first time, the menu asks **Prepare for LayeredFS?** (0.9.0). A prepared game isn't unpacked: its files stay in the NUP, NSP or XCI
file and are read from there as it runs.

![The prepare question](images/unpack-question.png)

| Answer | What it does |
|---|---|
| **A**, Prepare | Writes the game's code and a map of its files into a game folder. It is quick and takes little room (a NUP file with Zstandard files in it takes more: those are written again). **Keep the file where it is: moved or deleted, the game can't start.** RomFS mods don't work on a prepared game. |
| **X**, Unpack instead | Writes the whole game into a game folder, for a game with RomFS mods. It needs that much free room, besides the file, which is deleted once the folder is whole (unless **Settings > Library > Extraction** says to keep it). It isn't offered for a 32-bit game, or when the card hasn't the room. |
| **B**, Back | Nothing is done. |

A bar shows how far it got, the speed and the time left; **B** stops it, and what was written is deleted. Then the new game folder is
selected: press **A** to start it.

**DLC:** a NUP file's is taken both ways. **An NSP's or XCI's isn't**: the [companion](Companion-app.md) can add it, or use the game
loader, which reads it from the file.

- An **NSP** or **XCI** needs your console's keys at `/switch/prod.keys`. Without them, the menu says so.
- An **NSP** with its update's NSP beside it (same name, title id ending in 800) takes the update too.
- An **XCI** of several games asks which one. Each takes its own update.
- A file the menu can't prepare (an NSP or XCI in parts) is unpacked: the question is then **Unpack for LayeredFS?**
- To use no game folder at all, set the game's options > **Start with** to *Game loader* (64-bit games).

### With the game loader

Switch games start this way by default, from their NSP, XCI or folder as it is; a Switch 2 game does when you choose it. It is
done by `/switch/nx2-flow/nx2-game.nro`. The first Switch game needs the console's [Switch modules](Switch-modules.md), which
nx2-flow takes out by itself. All about it: [Switch games](Switch-games.md). If a NUP file looks broken, the menu warns first: **A** starts it anyway, **B** goes back.
When the game closes, nx2-flow opens again.

### What can be asked before a start

| Question | What it means |
|---|---|
| The title's save is smaller | The title the game runs in place of has a smaller save than the game asks. The game may close when it saves. **A** starts anyway, **X** enlarges the title's save (it asks again, in red: it can't be undone). |
| The title doesn't allow some services | The game may close when it uses one. **A** starts anyway, **X** opens the game's options on their Start page to choose another title. |
| Is that title a 32-bit game? | The menu couldn't read whether the title is 32-bit. If it is 64-bit, the game closes with an error as it starts. It asks twice. |
| Start it from HOME | The title is on a game card that isn't in. Insert the card and start the title from the HOME menu. **X** opens the game's options on their Start page, to choose another title. |
| Not everything could be put back | Shown when nx2-flow opens, if putting back a LayeredFS start failed. Read what it says. |

[Compatibility and LayeredFS](Compatibility-and-LayeredFS.md) explains these.

## A game's options

**X** on the shelf (or **Options** on a game brought forward) opens them. They are in categories, on the left; the first,
**Start**, begins with how the game starts, since the rest follows from it.

![A game's options](images/options.png)

| Button | What it does |
|---|---|
| Up / Down | Move through the rows. On the categories: the category shown. |
| Left / Right | Change the row. Left on a row that only opens goes to the categories. |
| **L** / **R** | The previous or next category, from anywhere. |
| **A** | Open (Saved data's slots, Advanced, the log, Check file, Views and folders), switch a patch, or Start. On the categories: go into the rows. |
| **+** | Start the game. |
| **X** | Check file (a NUP file), or enlarge the title's save when a warning on the Start page says it is too small. |
| **B** | From the rows to the categories; from the categories, back. |
| **Y** | Back, at once. |

Rows that don't apply to the way the game starts are left out: change **Start with** and they change too. A plugin's game has the
options its plugin gives it, and an installed title only its mods, saves, views and covers.

### Start

| Row | What it does |
|---|---|
| Start with | *Default* (the game loader, since 0.9.1), *LayeredFS* or *Game loader*. Choose LayeredFS if the game fails with the game loader. A 32-bit Switch game only has LayeredFS; a file on a USB drive or a PC only the game loader. |
| Game language | (Game loader) The language this game is told the console has. The game must have it. |
| Add-on content (DLC) | *Off* for a game that doesn't start with its DLC. Not for 32-bit games. |
| In place of | (LayeredFS) The installed title the game runs in place of: *Automatic*, *The title the menu is opened over*, *At random*, or one title. |
| May replace its own copy | (LayeredFS) *Yes*: the game may run in place of its own installed copy, with that copy's update, added content and saves. |
| Service stand-in | (LayeredFS) Covers what the title doesn't allow the game: services, its saves, its DLC. For a 32-bit game: its saves only. On by default. *Off* when the game closes with an error as it starts. See [The service stand-in](Compatibility-and-LayeredFS.md#the-service-stand-in). |
| Whole RomFS | (LayeredFS) *As the menu says*, *On* or *Off*. See [Settings](Settings.md). |
| Start game | Starts it. |

### Performance and Overlay

For a game that starts with the game loader. A 32-bit game has both categories too (0.9.0), with fewer rows: frame rate limit, CPU
boost, console mode and the overlay's panel ([which ones](Overlay.md#32-bit-games)). A 64-bit game that starts through LayeredFS has
neither. Each row is a line of the game's `game.cfg`; the first choice of each is
the default, which leaves the line out. [The overlay](Overlay.md)'s own menu (hold + and - for two seconds in the game) changes most
of them while the game runs, and what is changed there is kept here too.

| Row | What it does |
|---|---|
| Frame rate limit | The most frames a second: *Game's own*, *Unlocked* (as fast as the screen shows frames), *30*, *40*, *60* or *120 fps*. It is a most: a game that holds itself lower by its own clock, or that the console can't draw faster, stays below. *40* and *120* need a 120 Hz screen (see the next row). **Warning:** many games count their time in frames and run too fast or too slow. |
| Screen refresh rate | (Switch games) How often the screen refreshes, not the game's fps: *Automatic* (120 Hz only with a limit of 40 or 120 fps), *60 Hz* or *120 Hz*. A screen that can't do 120 Hz, as most TVs, stays at 60, and the game goes on as before. [120 Hz isn't 120 fps](#120-hz-isnt-120-fps). |
| 3D resolution (EXPERIMENTAL) | The size the game draws its 3D at, *Game's own* or from *360p* to *2160p (4K)*; the picture the TV gets keeps the game's size (1080p docked), so 4K makes the 3D sharper but isn't a 4K picture. More is sharper and slower; less is faster and blurrier. **Completely experimental:** it may crash the game or break its picture. A Switch 2 game gives its own memory for it, and above 720p it may not have enough. Set it back to *Game's own* if anything goes wrong. It is set when the game starts. |
| Force frame rate (EXPERIMENTAL) | *Off*, *60*, *90* or *120 fps*: past the game's own limit, for a game that waits for the screen to hold itself to 30 or 60. Over 60 fps only a 120 Hz screen shows them. **Completely experimental:** a game that counts its time in frames runs much too fast, and a game that holds itself by its own clock isn't changed at all. |
| Over 60 fps (EXPERIMENTAL) | (Switch games) *Off* or *On*. **Off, the default:** a Switch game is shown at most 60 times a second, as it always was, whatever *Frame rate limit* or *Force frame rate* say. **On:** with a limit of *Unlocked* or *120 fps* (or *Force frame rate* at *90* or *120*) and a screen at 120 Hz, it may be shown at up to 120. **Completely experimental:** most Switch games count their time in frames and run too fast above 60, all of them or only parts (characters, camera, effects ahead of the music). Turn it on only for a game known to keep its speed, or with a mod made for it; see [Over 60 fps](#over-60-fps-games-that-run-too-fast). |
| CPU boost | *Always*: the console's CPU load boost all the time, not only while the game loads. The console slows the GPU down while it lasts, so most games **lose** frames with it. Leave it as the game has it unless the CPU is what holds the game back. |
| CPU cores | (Switch games) *Six (wide)* also runs the game's other threads on the Switch 2's cores 3 to 5; its main thread keeps a core to itself. If the game doesn't start or crashes, set it back to *Three*. |
| Console mode | What the game is told: the *Console's*, *Handheld* or *Docked*. **It changes only the picture** (the size and detail the game uses in that mode), **not the console's speeds**: the clocks stay as they are. *Docked* while in handheld gives a larger picture at the handheld speeds, so a heavy game may show fewer frames. For the speeds, see *Docked speeds in handheld*, the only option that changes them to the docked ones. |
| Docked speeds in handheld | (*Handheld boost* before 0.8.0.) In handheld **on a charger**, the game gets the speeds the console itself uses docked: a faster GPU and memory, a slightly slower CPU, and more heat. Without a charger it does nothing: on the battery the console cuts the CPU's speed to less than half for it. It also pauses at 75 degrees, and stops if the CPU slows down all the same. For the docked picture too, set *Console mode* to *Docked*. Docked it changes nothing. It isn't Nintendo's *Handheld Mode Boost*: see [Switch games](Switch-games.md#is-docked-speeds-in-handheld-nintendos-handheld-mode-boost). |
| FSR 1 | (Switch games) AMD's FidelityFX Super Resolution 1 on the finished picture. A game that shows 720p (handheld, or *Console mode: Handheld* on a TV) is made 1080p and sharpened; one that shows 1080p is sharpened only. *On*, or *On, sharper*. It costs some GPU. It keeps 16 MB ready so the overlay can switch it; *Off, no memory kept* gives them to the game. |
| Compat memory | (Switch games) The memory kept for the Switch 2's own code that runs Switch games, mostly its graphics. *Automatic* keeps up to 3072 MB. *2048 MB* or *1536 MB* gives the rest to the game, which may help a heavy texture or model mod that runs out of memory; it doesn't raise the frame rate. **Warning:** with too little, graphics may break or the game may crash, even hours after the start. Save often, and go back to *Automatic* if it happens. It is set when the game starts: changed in the overlay, it waits for the next start. |
| Variable refresh (VRR) | *Unchanged*, *On* or *Off*. Some screens flicker with it when the frame rate jumps. |
| Restore defaults | Puts every performance option of this game back to its default. |
| Overlay | The in-game overlay as a whole. On by default for Switch games, off for Switch 2 games: there it takes about 13 MB of the game's own memory, and one with little to spare may stutter or close. A Switch 2 game can have it on all the same: the warning in red says what the game's last run tells of its memory. The rows below show only while it is on. |
| Frame rate panel | The panel at the top left, shown from the start. |
| Panel on the screen | *Hidden*: the panel stays off, and what it shows is kept. The overlay's *Performance panel* row is this one. |
| Panel opacity | *Solid*, *75%*, *50%* or *25%*. |
| Panel | How much it shows: *Frame rate only*, *Compact*, *Full* or *Graphs*. |
| Panel shows CPU, GPU, memory, resolution, console mode | What it shows besides the frame rate. Memory: what the game has used since it started, of all it can use, and the percentage. Resolution: the size the game draws its 3D at and the size of the picture it shows (*3D 1440x810 > 1920x1080*); the picture's alone when no 3D is being drawn. The size is looked for only while this is shown. *FSR 1* is shown while it is at work. |
| Panel background | *One box*, or *A box under each line*. |
| GPU frame time | *Not measured*: the GPU's time for each frame isn't timed. |

For a start through LayeredFS, the top of the page says what the start will do: a warning in yellow of what may go wrong, or
which title the game runs in place of.

![The Start page](images/start-settings.png)

#### 120 Hz isn't 120 fps

**Hz** is how many times a second the screen refreshes. **fps** is how many pictures the game makes. *Screen refresh rate: 120 Hz*
asks the screen for the first; *Frame rate limit* lifts the game's wait for the screen up to the number chosen. Neither can give a
game more fps than it makes:

- A game that holds itself to 30, 40 or 60 fps by the clock, on its own or with a patch, stays there.
- A game that counts the screen's refreshes instead is told of twice as many: it may make more frames, and run too fast.
- A game without one goes as far as the console can draw it, which is often well under 120.
- The screen must be able to: the console's own in handheld is. A TV at 60 Hz stays at 60: that is normal, and the game goes on.
- At a steady 60 fps it looks much the same as on a 60 Hz screen: each picture is shown twice.
- A Switch game on its own is shown at most 60 times a second by the Switch 2, whatever the screen, and with **Over 60 fps** off
  (the default) it stays so. With **Over 60 fps** on (EXPERIMENTAL), *Frame rate limit* at *Unlocked* or *120 fps* (or *Force frame
  rate* at *90* or *120*) and the screen at 120 Hz, the loader asks the system to show a new picture at each refresh, so the game
  can be seen above 60. The log says so: `[vsync] the game's present interval: 1; the extended one, a picture each refresh, is
  asked for instead`. With the limit past 60 but the switch off, it says `over 60 fps is off`, and the game stays at 60 at most.

#### Over 60 fps: games that run too fast

Showing more pictures is the loader's part; running at the right speed with them is the game's. That is why **Over 60 fps** is a
switch of its own, off unless asked, and EXPERIMENTAL: an untested game may run too fast. Before turning it on for a game, it helps
to know which kind it is:

- **Games that time themselves by the clock** (the time each frame really took) run at the right speed at any rate, and look
  smoother. Nothing else is needed.
- **Games that move a fixed step each frame** (one sixtieth of a second, as most made for a 60 Hz console) run as many times faster
  as they get frames: at 120 fps, twice as fast. Some parts may be fast and others not, when a game keeps its timing on more than
  one clock: in a rhythm game, for example, the notes follow the music's clock and stay right, while the characters, the camera or
  the effects run ahead and jump back at each cut. For these the limit is best left at the game's own, or at *60*.

A game of the second kind needs a mod of its own to go past 60 correctly, one that gives its engine the time each frame really
takes. What it has to change depends on the engine; things to look for:

- the engine's own figure for its frame rate (often a 60 it was built with, and the step it derives from it, 60 / that figure);
- the time the step is measured with: the system tick (`nn::os::GetSystemTick`) together with its frequency
  (`nn::os::GetSystemTickFrequency`). The Switch 2's tick does not run at the Switch's 19.2 MHz, so a fixed 19.2 MHz in a mod gives
  wrong times there;
- every place the step is used, including values a scene keeps from its start (a song, a level) instead of reading them each frame;
- for a test, two recordings of the same scene, one at the game's own rate and one above 60, compared picture by picture at the
  same moment of its music or timer: they should match.

Below 60, as a heavy scene that drops frames, such a game behaves as it always did on the console.

#### Changes that need a restart

Two rows of the overlay's menu change what is only read as the game starts:

- **Patches**: the folders of `exefs_patches` made for this version of the game, each on or off, with one frame rate and one
  resolution patch at a time, as in the menu's own Mods page. The page says which ones wait for the next start.
- **Compat memory**: as the row above.

While any of them waits, the panel says *Restart to apply changes* in red. With the panel off, a small red box says it at the
top left. Close the game from the HOME Menu and open it again; or put the choice back, and the notice goes.

### Mods

Where a mod goes on the card, and what to check when one has no effect: [Mods and patches](Mods-and-patches.md).

| Row | What it does |
|---|---|
| Mods | *Off*: the game starts with its own files only. The mod set is kept. |
| Mod set | `mods/` (default), or one of the folders in `modsets/`, in the game's folder. |
| Mod: (name) | Each folder of `modsets/` checked on or off. Several can be on: where two change the same file, the later in the list is the one used. (The game loader takes several since 0.8.0.) |
| Code mods | (Game loader) Whether the `.nxh` files in the mod set's `Code/` folder are loaded. |
| Patch: (name) | Each folder of the game's `exefs_patches/`: **A** (or Left / Right) turns it on or off. |
| kaiHEN patch: (name) | (LayeredFS) Each folder of `/kaihen/exefs_patches/`, which kaiHEN applies to every title it starts. Only those for this game, when its code can be read from its folder. |

A patch folder holds files named `<build id>.ips` (or `.ips32`). Off renames them to `.ips.off`: the game loader and kaiHEN
take only names that end in `.ips` or `.ips32`, so the folder's own name doesn't matter. A folder with some of each says *Some
on*; **A** turns them all on.

Only one patch of a kind is on at a time: turning on `1440p` turns `1080p` off. The kind comes from the folder's name (`fps`
in it: a frame rate; `720p`, `1080p`, `1440p`, `4k`...: a resolution), or from a file `group.txt` in the folder, whose first
line names it (`none`: no kind). Patches don't follow the **Mods** row: each is switched on its own.

### Saved data

| Row | What it does |
|---|---|
| Saved data | The slot in use: Left and right change it, **A** opens the slots (below). In place of its own copy: *Saves (own copy)*, the console's saves (recommended) or a slot. |
| Saves on the card | (LayeredFS) On by default: the game's saves are read and written in its slot on the card, without touching the title's. Needs the stand-in. Works for 32-bit games too (0.9.0). *Off*: swapped with the title's while the game runs. |

### Troubleshooting

| Row | What it does |
|---|---|
| Detailed log | Writes much more to the game loader's log (the file `debug` in the game's folder). For reports. Slower. |
| View crash log / View last log | Shows `crash.txt` or `log.txt` on the console. Shown when the game has one. |
| Make a report | Writes `/nx2-flow/reports/<title id>-<date>.txt` for a bug report: the game, its version and main's build id, its `game.cfg` and patches on, the menu's and the game loader's versions, how its last crash ended, and of `crash.txt`, `log.txt` and `layered-log.txt` the lines that say what was started, those that say something went wrong (each kind once) and the last 80. Nothing personal is in it. |
| Check file | Checks the NUP file: that it is all there and what it holds. |
| Advanced | (Game loader) Opens the advanced options, after a warning. |
| Graphics memory | (LayeredFS) The game's own, or a number of MB forced. |
| Launch screen | *Skipped*: **A** on this game starts it at once, without its style's screen and intro. |

The bottom of this page shows where the game's things are: its folder, log, crash report, saved data and file.

### Library

| Row | What it does |
|---|---|
| Views and folders | **A** opens the list of your views and of the folders of the view in use: **A** puts the game in or takes it out. See [Views and folders](Views-and-folders.md#putting-things-in-a-view-or-a-folder). |
| Name | The game's name on the shelf (0.9.0). **A** types another; an empty one gives it back its own. |

### Covers

| Row | What it does |
|---|---|
| Cover | What it has now: a whole case, a front, or none (its icon). |
| GameTDB code | The code GameTDB keeps its cover under. *Not known*: it is looked up by the game's name. **A** types it, when the cover found is the wrong one. |
| Download its cover | Gets it when it has none. |
| Download it again | Over the one it has, also one you put there by hand. |

Where covers come from and their size: [Settings](Settings.md#covers).

Every change is written at once to `/nx2-flow/<title id>/game.cfg`.

![Check file: a NUP file that is all there](images/check-file.png)

Check file shows the file's size (and parts), what it holds, whether all its data is there, and how it is packed. **B** goes
back.

### Advanced options

These can keep a game from starting. They are for the game loader.

| Row | Range | What it does |
|---|---|---|
| Memory the game is told of | 2048 to 8992 MB, or Automatic | How much memory the game believes the console has. |
| Room the loader keeps for itself | 128 to 2048 MB, or Automatic (1024 MB) | Memory kept for the loader's own work. |

Left and right change the number. **X** puts it back to Automatic. A game that no longer starts is put right by setting both
back to Automatic.

### Logs on the console

![The crash report on the console](images/log-viewer.png)

Up and down scroll. L, R, ZL, ZR (or left and right) scroll a page. **X** switches between the crash report and the last log,
when both are there. **B** goes back.

## Slots of saved data

Each game can keep several sets of saves, called slots. Open them from a game's options > **Saved data**.

![Slots of saved data](images/slots.png)

| Row | What it does |
|---|---|
| `default`, and your slots | **A** uses the slot. **X** deletes it (it asks first; it can't be undone). |
| New empty slot | Makes a slot with nothing in it. The game begins from nothing there. |
| Duplicate "(slot)" | Makes a copy of the slot in use. |
| Import game loader saves | Through LayeredFS only: copies what the game loader saved into the slot in use, for each user. A save already there is kept as `<user>.before-copy`. |
| Import LayeredFS save: (user) | With the game loader only, when there are any (0.9.1): copies what that user saved through LayeredFS into the slot in use. What the slot had is kept as `save.before-copy`. |
| Copy the console's saved data | Through LayeredFS only: copies each user's saves of this title from the console into a new slot. The console's own are only read. |

**Y** opens the slot's **backups**: **Y** there makes one, with its date; **A** puts one back (the saves it replaces are kept aside);
**X** deletes one.

- A new slot asks for a name with the console's keyboard: letters, digits, spaces, `-`, `_` and `.`, up to 32 characters.
  Not `default`.
- The `default` slot can't be deleted here.
- Deleting the slot in use makes the game use `default` again.

Where the slots are:

| Started | `default` | Other slots |
|---|---|---|
| Through LayeredFS | `/nx2-flow/<title id>/lfs-save/<user>/` | `/nx2-flow/<title id>/lfs-saves/<slot>/<user>/` |
| With the game loader | `/nx2-flow/<title id>/save/` | `/nx2-flow/<title id>/saves/<slot>/` |

The two ways keep their saves apart. Through LayeredFS, each user of the console has a save of their own.

> [!IMPORTANT]
> Back up your saves. By default a game started through LayeredFS saves straight on the card. One with *Saves on the card* off saves
> into the title it runs in place of, and the menu swaps them back the next time it opens. Either way, don't
> play that title as itself before you open nx2-flow again.

## Receiving files from a computer

Press the signal button on the shelf, or **Settings > Transfer > Receive files from a computer**.

![Receiving files](images/transfer.png)

1. The screen shows the console's address and the port, **28302**.
2. On the computer, send files to that address with the [Companion app](Companion-app.md), or with any program that sends to
   Toronja Transfer (same port, same commands).
3. A bar shows each file as it arrives, with its size and speed.
4. Press **B** (or ZL) to leave. If a file is still coming, the menu asks first: leaving deletes what arrived of that file.
5. The games are looked for again when you leave.

- The console must be on a network. If it isn't, the screen says **This console is on no network**.
- The console doesn't go to sleep while this screen is open.
- A file too large for the card's format is written in parts.
- **Settings > Transfer > Transfer speed limit** limits the speed. Some cards are quicker at a steady pace.
- The figures of every large file go to `/nx2-flow/transfer.log`.

## Leaving

Focus the power button and press **A**. nx2-flow saves its settings and closes.
