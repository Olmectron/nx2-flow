# Game card backup

nx2-flow can back up the game card that is in the console's slot. The card is only read: nothing is written to it.

> [!IMPORTANT]
> Back up only cards you own. A backup is for the console that owns the card. Keep it for yourself.

## Two ways

| Way | What you get | Needs |
|---|---|---|
| **XCI file** | The whole card in one file, in the games folder. It can be unpacked later, like any XCI. | Room on the SD card. |
| **LayeredFS folder** | The card's game, unpacked straight into a game folder, ready to start. | Your console's keys at `/switch/prod.keys`, and room on the SD card. |

Your console's keys are dumped by yourself (for example with Lockpick_RCM). Without them, only the XCI way is offered.

## Steps

1. Put the game card in the slot.
2. Open **Settings > Back up a game card** and press **A**. (Some styles have a button for it on the shelf.)
3. The menu asks **Back up the game card?** It says how much data the card has, and how much room is free on the SD card.
4. Choose:
   - **A**: XCI file.
   - **X**: LayeredFS folder (only shown when `/switch/prod.keys` is there).
   - **B**: Back. Nothing is done.
5. A bar shows how far it got, the speed and the time left. The console doesn't go to sleep meanwhile.
6. When it ends, the new game is selected on the shelf.
   - XCI file: "Backed up as an XCI file."
   - LayeredFS folder: "Backed up and unpacked: A starts it through LayeredFS."

To stop, press **B**, then **A** (Stop). The part copied is deleted.

## Where it goes

In the games folder (`/nx2-flow/games/` unless you picked another):

```
/nx2-flow/games/<game name>.xci     an XCI file
/nx2-flow/games/<game name>/        a LayeredFS folder
```

- The name is the game's name, read with your keys. Without keys, it is `Game card`.
- If that name is taken, a number in brackets is added.

## Things to know

- **Room.** The backup needs about the card's data size, plus 64 MB. The menu checks first and says so when there isn't
  enough room.
- **Size of the XCI.** Only the card's data is copied, not the unused space after it.
- **A file of 4 GB or more.** An XCI file of that size is made the way the console makes large files, also on a FAT32 card. A
  LayeredFS folder whose game files are 4 GB or more gets its `romfs.bin` in parts on a FAT32 card (kaiHEN 20261201 or later; not tried on a FAT32 card yet).
- **A card of several games.** The LayeredFS way takes the largest game of the card. To choose another, back it up as an XCI
  file instead: unpacking that file asks which game, and the file is kept so that you can unpack the others too.
- **Taking the card out** while it copies stops the backup with an error. Don't do it.
- The question on **B** says "Stop unpacking?", also for a backup. It means the backup.

## After an XCI backup

The XCI file shows on the shelf like any other game. To start it:

1. Select it and press **A**.
2. The menu asks to unpack it for LayeredFS (with your keys). Press **A**.
3. When it is unpacked, the XCI file is deleted (a card of several games keeps it).
4. Press **A** on the new game folder to start it.

See [Using the menu](Using-the-menu#starting-a-game).
