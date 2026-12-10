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
| **A** | Start the selected game. On a folder: open it. On a homebrew program: start it. |
| **B** | Close the folder that is open. When a button is focused: back to the games. |
| **L** / **R** | The previous or next style. |
| **ZL** / **ZR** | Jump several games back or forward (a page of a grid, a screenful of a list, five on a shelf). |
| **X** / **Y** | Jump to the next or previous first letter. |
| Left stick pressed in | The next view (see [Views and folders](Views-and-folders.md)). |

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

Settings, Options, Start settings, Exit and the others have no button of the pad of their own. You reach them with the
D-pad:

1. Move past the last game in a direction (for example, down from the shelf).
2. The focus moves onto the nearest button drawn that way. It lights up.
3. Move with the D-pad between the buttons. Moving back onto a game selects it.
4. Press **A** to use the focused button. **B** brings the focus back to the games.

![The Style button focused](images/focus-buttons.png)

| Button | What it does |
|---|---|
| Play (or Start) | Starts the selected game. |
| Flip | Turns the case round: its back shows the version, title id, slot of saved data, file and size. |
| Options | The selected game's options. On a homebrew program: its views and folders. |
| Start settings | The screen before a start through LayeredFS (below), even when it was set not to show. |
| Style | The next style. |
| Views | The next view. |
| Gear | Settings. |
| Signal | Receive files from a computer. |
| Power | Exit nx2-flow. |

![A case turned round with Flip](images/flipped.png)

A style can show other buttons, or fewer. When a style hides the corners, a small gear, info and power button stay at the
top right.

### When there are no games

The shelf says **No games here yet**, and where it looks for them. Put games in that folder, pick another folder in
[Settings](Settings.md), or receive them from a computer (the signal button). In a view with nothing in it, the shelf says
**Nothing in this view**: press the left stick in for the next view.

![An empty shelf](images/no-games.png)

## Touch screen

| Gesture | On the shelf | On a screen over the shelf |
|---|---|---|
| Tap | A button: pressed. On a shelf: a game at the side comes to the front, the front one starts. In a grid or a list: the game tapped starts. | Same as **A**. |
| Swipe left or right | Moves the games with the finger. In an arranged style: a page. | Left or right. |
| Swipe up or down | In a list or a grid: moves through the games. | Moves through the rows. |

On a question, only a tap on one of its buttons answers it. A tap anywhere else does nothing.

## Joy-Con 2 as a mouse

Slide a Joy-Con 2 on a table, as a mouse. A cursor shows on the screen.

![The pointer as a hand](images/pointer-hand.png)

| Mouse | On the shelf | On a screen over the shelf |
|---|---|---|
| Move | In a grid or a list, the game under the cursor is selected. | - |
| Left click | A button: pressed. On a shelf: a game at the side comes to the front, the front one starts. In a grid or a list: the game under the cursor starts. | Same as **A**. |
| Right click | Close the folder that is open, or stop moving a game. | Same as **B**. |
| Wheel | Move through the games. | Up and down. |

- On a question, a left click answers only on one of its buttons; a right click is **B**.
- The cursor hides after 8 seconds without moving, or when you use the D-pad or A.
- While the Joy-Con 2 is a mouse, its L, ZL, R and ZR are its clicks, not the pad's buttons.
- The style decides the cursor: an arrow, or a hand.

## Starting a game

Select it and press **A**. What happens depends on the game and on [Settings](Settings.md) > **Start games**.

### A game folder (through LayeredFS)

1. The **Start settings** screen shows what the start will do (below).
2. Press **+**, or **A** on **Start**.
3. The menu puts the game in place of the title, and asks the console to start that title. nx2-flow closes.
4. The game runs. When you close it and open nx2-flow again, everything is put back: the game's files, its saves to its
   slot, and the title's own saves.

If the same game is also on the card as a NUP, NSP or XCI file, the menu asks first whether to delete that file to keep room.
**A** deletes it and starts. **X** keeps it and starts (and doesn't ask again). **B** goes back.

### A NUP, NSP or XCI file (through LayeredFS)

The first time, the menu asks **Unpack it for LayeredFS?**

![The unpack question](images/unpack-question.png)

1. It says how much room the game folder takes. It needs that much free, besides the file.
2. **A** (Unpack) starts. A bar shows how far it got, the speed, and the time left. **B** stops it (what was unpacked is
   deleted, the file stays).
3. When the folder is whole, the file is deleted. For a NUP file, its added content is unpacked into the folder's `aoc/` first,
   and is served from the card. A dump of a card with
   several games is kept.
4. The new game folder is selected. Press **A** to start it.

- An **NSP** or **XCI** needs your console's keys at `/switch/prod.keys`. Without them, the menu says so.
- An **NSP** with its update's NSP beside it (same name, title id ending in 800) is unpacked with the update laid over it.
- An **XCI** of several games asks which one to unpack.
- To keep a NUP file as it is, set its options > **Start** to *With the game loader*.

### With the game loader

A NUP file set to start with the game loader (or any NUP file, when kaiHEN has no LayeredFS) starts with
`/switch/nx2-flow/nx2-game.nro`. If the file looks broken, the menu warns first: **A** starts it anyway, **B** goes back.
When the game closes, nx2-flow opens again.

### What can be asked before a start

| Question | What it means |
|---|---|
| The title's save is smaller | The title the game runs in place of has a smaller save than the game asks. The game may close when it saves. **A** starts anyway, **X** enlarges the title's save (it asks again, in red: it can't be undone). |
| The title doesn't allow some services | The game may close when it uses one. **A** starts anyway, **X** opens the start settings to choose another title. |
| Is that title a 32-bit game? | A 32-bit game needs a 32-bit title, and this console can't tell. It asks twice. |
| Start it from HOME | The title is on a game card that isn't in. Insert the card and start the title from the HOME menu. **X** opens the start settings, to choose another title. |
| Not everything could be put back | Shown when nx2-flow opens, if putting back a LayeredFS start failed. Read what it says. |

[Compatibility and LayeredFS](Compatibility-and-LayeredFS.md) explains these.

## Start settings

The screen before a start through LayeredFS. It opens when you press **A** on a game that starts this way, or with the
**Start settings** button at any time.

![Start settings](images/start-settings.png)

| Row | What it does |
|---|---|
| In place of | The installed title the game runs in place of: *Automatic*, *The title the menu is opened over*, *At random*, or one title. |
| Saved data | Which slot of saves the game plays with. Left and right change it. **A** opens the slots. |
| Saves (in place of itself) | Shown instead when the game runs in place of its own installed copy. *The console's saves* (recommended), or a slot. |
| Whole RomFS | *As the menu says*, *On* or *Off*. See [Settings](Settings.md). |
| Don't show this again | *Yes*: **A** on the game starts it at once. The Start settings button still opens this screen. |
| Start (game name) | Starts the game. |

| Button | What it does |
|---|---|
| Left / Right | Change the row. |
| **A** | Open (Saved data) or Start. |
| **+** | Start. |
| **Y** | Enlarge the title's save, when a warning says it is too small. |
| **B** | Back to the shelf. Nothing starts. |

A warning in yellow at the top says what may go wrong. Otherwise, a line says which title the game runs in place of.

## A game's options

Focus **Options** and press **A**.

![A game's options](images/options.png)

| Row | What it does |
|---|---|
| Detailed log | Writes much more to the game loader's log (the file `debug` in the game's folder). For reports. Slower. |
| Mods | *Off*: the game starts with its own files only. The mod set is kept. |
| Mod set | `mods/` (default), or one of the folders in `modsets/`, in the game's folder. |
| Code mods | Whether the `.nxh` files in the mod set's `Code/` folder are loaded (game loader only). |
| Saved data | The slot in use. **A** opens the slots (below). |
| Start | *As the menu says*, *Through LayeredFS*, or *With the game loader*. Only for a NUP file: other games start through LayeredFS only. |
| In place of | The title it runs in place of (through LayeredFS only). Same choices as in Start settings. |
| May replace its own copy | *Yes*: the game may run in place of its own installed copy, with that copy's update, added content and saves. |
| Whole RomFS | *As the menu says*, *On* or *Off*. |
| Advanced | Opens the advanced options, after a warning. |
| View crash log / View last log | Shows `crash.txt` or `log.txt` on the console. Shown when the game has one. |
| Views and folders | **A** opens the list of your views and of the folders of the view in use: **A** puts the game in or takes it out. See [Views and folders](Views-and-folders.md#putting-things-in-a-view-or-a-folder). |

| Button | What it does |
|---|---|
| Left / Right | Change the row. |
| **A** | Open (Saved data, Advanced, the log, Views and folders). |
| **X** | Check file: checks the NUP file, that it is all there and what it holds. |
| **B** | Back. |

The bottom of the screen shows where the game's things are: its folder, log, crash report, saved data and file.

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
| Copy "(slot)" into a new slot | Makes a copy of the slot in use. |
| Use the game loader's saves | Through LayeredFS only: copies what the game loader saved (earlier versions of nx2-flow) into the slot in use, for each user. A save already there is kept as `<user>.before-copy`. |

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
> Back up your saves. Through LayeredFS the game saves into the title it runs in place of, and the menu swaps them back
> the next time it opens. Don't play that title as itself before you open nx2-flow again.

## Receiving files from a computer

Press the signal button on the shelf, or **Settings > Receive files from a computer**.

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
- **Settings > Most the receiver takes** limits the speed. Some cards are quicker at a steady pace.
- The figures of every large file go to `/nx2-flow/transfer.log`.

## Leaving

Focus the power button and press **A**. nx2-flow saves its settings and closes.
