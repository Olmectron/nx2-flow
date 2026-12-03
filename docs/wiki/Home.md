# nx2-flow

> [!WARNING]
> **Experimental. Use it at your own risk.** No warranty: the authors take no responsibility for any damage or loss
> (console, card, saved data, account).

> [!IMPORTANT]
> **Use backups of games you own, made by yourself.** No game, key or console file is part of this project, and none will
> be given.

nx2-flow is a homebrew game menu for the Switch 2. It shows the games on your SD card as a shelf of covers, in the manner of
WiiFlow, and starts them.

![The shelf](images/shelf.png)

*The shelf in its first style. The games in the pictures of this wiki are made up.*

## What it does

- Shows your games as covers or icons, in many styles (a shelf of cases, a grid, a list, and more). L and R change the style.
- Plays sounds as you use it; a style of your own can bring its own sounds and music.
- Keeps games in folders: in the arranged grid styles, make a folder in an empty place and drop games on it.
- Starts a game through **kaiHEN's LayeredFS**: the game runs in place of a title installed on the console, with its own code
  and graphics. This is the default way.
- Can still start a NUP file with its own **game loader** (`nx2-game.nro`), the earlier way.
- Unpacks NUP, NSP and XCI files into game folders for LayeredFS, once, when you first start them.
- Keeps each game's options: mods, slots of saved data, the title it runs in place of, and more.
- Backs up the game card in the slot, to an XCI file or straight to a game folder.
- Receives files from a computer over the local network.
- Shows homebrew programs too, in views of their own, and starts them.
- Works with the buttons, the touch screen, and a Joy-Con 2 used as a mouse.

## What you need

| | |
|---|---|
| Console | A Switch 2 that runs **kaiHEN**. Follow kaiHEN's own pages to set it up. |
| kaiHEN | **20261128.1 or later** to start games through LayeredFS. With an older kaiHEN, only NUP files start (with the game loader). |
| SD card | Room for your games. **exFAT** is best. On FAT32, files of 4 GB or more are kept in parts (kaiHEN 20261201 or later; not tried on a FAT32 card yet). |
| Games | Backups of games you own, made by yourself: NUP, NSP or XCI files, or game folders. |
| Keys (for NSP and XCI only) | Your own console's keys, dumped by yourself (for example with Lockpick_RCM), at `/switch/prod.keys`. |

## Install, in short

1. Download the zip of the [latest release](https://github.com/Olmectron/nx2-flow/releases/latest).
2. Unzip it onto the root of the SD card.
3. Put your games in `/nx2-flow/games/`.
4. Hold **R** while you start a game on the console, to open the homebrew menu.
5. Start **nx2-flow**.

[Installation](Installation) has every step and what goes where on the card.

## Pages

| Page | What it covers |
|---|---|
| [Installation](Installation) | Requirements, putting it on the card, updating, removing it. |
| [Using the menu](Using-the-menu) | The shelf, the buttons, touch, the Joy-Con 2 pointer, starting a game, a game's options, slots of saved data. |
| [Settings](Settings) | Every row of the Settings screen. |
| [Views and folders](Views-and-folders) | What the shelf shows (games, homebrew, both) and folders of games. |
| [Game card backup](Game-card-backup) | Backing up the card in the slot. |
| [Companion app](Companion-app) | The program on the computer. |
| [Styles](Styles) | The styles of the shelf, and every key of a style's `style.json`. |
| [Style files guide](Style-files-guide) | Making your own style: file formats, picture and sound sizes, limits, a step-by-step tutorial and common mistakes. |
| [Style layout.js](Style-layout-js) | The JavaScript that places the games in a style. |
| [Style models](Style-models) | 3D models (boxes or OBJ files) in place of cases. |
| [Compatibility and LayeredFS](Compatibility-and-LayeredFS) | How a game runs in place of another title, and what can go wrong. |
| [FAQ](FAQ) | Common questions and problems. |

## Help and reports

- Issues: <https://github.com/Olmectron/nx2-flow/issues>
- New to this? [`docs/help-with-an-ai.md`](https://github.com/Olmectron/nx2-flow/blob/main/docs/help-with-an-ai.md) takes
  you step by step to a good report.
- No game file, key or console file in an issue, and no link to one.
