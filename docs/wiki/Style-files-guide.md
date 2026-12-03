# Style files guide

A practical guide to the files a style is made of: which formats the menu reads, what sizes work best, the limits, and
how to make and test a style step by step. The full list of keys is in [Styles](Styles); the layout's JavaScript is in
[Style layout.js](Style-layout-js); 3D models are in [Style models](Style-models).

## A style's folder

```
/nx2-flow/styles/my-style/          the folder's name is the style's id
    style.json                      required: the look, the sounds, the rules
    layout.js                       required (unless style.json says "layout": "builtin:<id>")
    preview.png                     optional: the picture the companion shows for the style
    bg.jpg                          pictures, sounds and models: any names, any sub-folders
    buttons/settings.png
    sfx/move.wav
    music/theme.wav
    models/box.obj
```

- Every file a style names is found **relative to the style's folder**: `"file": "buttons/settings.png"` is
  `/nx2-flow/styles/my-style/buttons/settings.png`. Sub-folders are fine.
- The one exception: a `selected` background layer's `images` folder may start with `/` to point anywhere on the card
  (by default `/nx2-flow/backgrounds`).
- Built-in styles have no folder, so they can't have pictures, sounds, music or OBJ models. A copy on the card can.

Files the menu itself uses, outside the style's folder:

| path | what |
|---|---|
| `/nx2-flow/style-log.txt` | why a style failed, and which sound files couldn't be read (appended, one line each) |
| `/nx2-flow/covers/<title id>.jpg` | a game's front cover |
| `/nx2-flow/covers/full/<title id>.jpg` | a game's whole case wrap (back, spine, front) |
| `/nx2-flow/cache/<title id>.jpg` | a game's square icon |
| `/nx2-flow/folders/<folder name>.png` or `.jpg` | a folder's picture |
| `/nx2-flow/backgrounds/<title id or name>/` | a game's own background pictures, for `selected` layers |
| `/nx2-flow/arrange/<style id>@<view>.txt` | where games were placed by hand in an arranged style |

## Pictures

The menu reads **PNG**, **JPEG** and **GIF** (animated GIFs play in background layers). Every picture is decoded to
4 bytes a pixel in memory, whatever its file size. A picture larger than its limit is made smaller by a **whole step**
(half, a third, a quarter...) until its longer side fits: a 1300 px picture with a 1280 limit becomes 650 px, not 1280.
So make pictures at, or just under, the size they are shown, never a little over the limit.

| picture | where | formats | best size | longest side kept | notes |
|---|---|---|---|---|---|
| background (`image` layer) | style folder | PNG, JPEG, GIF | 1280 × 720 | 1920 (still), 1280 (GIF) | the screen is 1280 × 720. A 1280 × 720 picture takes 3.5 MB of memory |
| animated background (GIF) | style folder | GIF | 640 × 360 or less, few frames | 1280 | at most 240 frames are kept; every frame counts in memory (below) |
| tiled pattern (`fit: "tile"`) | style folder | PNG, JPEG | 32 to 256 square | 1920 | repeated across the screen; with `scroll`, it moves seamlessly |
| a game's background (`selected` layer) | `/nx2-flow/backgrounds/...` | PNG, JPEG, GIF | 1280 × 720 | 1920 (still), 1280 (GIF) | read from the card each time the selection changes: keep it small (JPEG, a few hundred KB) |
| panel picture (`panels[].file`) | style folder | PNG, JPEG | the panel's `w` × `h` | 512 | stretched to `w` × `h`. For a picture wider than 512, use a background `image` layer instead |
| button picture (`buttons.items[].file`) | style folder | PNG (with transparency) | 128 × 128 | 512 | drawn inside the button, 14% in from each edge |
| cursor (`cursor.image`) | style folder | PNG (with transparency) | 64 × 64 to 128 × 128 | 256 | drawn with its longer side at `cursor.size` (48 by default). Set `cursor.hotspot` to the tip, in the picture's own pixels |
| `preview.png` | style folder | PNG or JPEG | 640 × 360 or 1280 × 720 | | only for the companion; the menu doesn't read it |
| front cover | `/nx2-flow/covers/` | JPEG, PNG | about 394 × 640 (0.615 wide for 1 tall) | 640 | a 500 × 813 front works, but is kept at half size (250 × 406) |
| whole wrap | `/nx2-flow/covers/full/` | JPEG, PNG | about 1100 × 846 | 1100 | back, spine and front, left to right |
| icon | `/nx2-flow/cache/<title id>.jpg` | JPEG (PNG data also read) | 256 × 256 | 256 | must be square, or it isn't used |
| folder picture | `/nx2-flow/folders/` | PNG, JPEG | 256 × 256 | 256 | must be square, or it isn't used |

Other limits: a picture file is read up to 48 MB. File extensions: use lower case (`.png`, `.jpg`, `.jpeg`, `.gif`);
a GIF is played as an animation only when its name ends in `.gif` or `.GIF`.

### Memory: what pictures cost

A decoded picture takes width × height × 4 bytes:

| picture | memory |
|---|---|
| 256 × 256 icon or button | 0.25 MB |
| 640 × 360 | 0.9 MB |
| 1280 × 720 | 3.5 MB |
| 1920 × 1080 | 7.9 MB |
| animated GIF, 640 × 360, 30 frames | 27 MB |
| animated GIF, 1280 × 720, 60 frames | 211 MB: too much |

An animated GIF is also decoded whole, at its own size, before it is made smaller, so a large GIF can fail to load even
when its kept frames would fit. Prefer a short loop at a small size with `"fit": "cover"` (it is scaled up on screen),
or animate with the menu's own layers (`waves`, `bubbles`, `particles`, `shapes`, `grid`, `checker`, `scroll`), which
cost no memory.

## Text files

| file | limit | notes |
|---|---|---|
| `style.json` | read up to about 1 MB | strict JSON: no comments, no trailing commas, double quotes only |
| `layout.js` | read up to about 1 MB | loaded in 500 ms at most; `layout(ctx)` has 40 ms a frame and 32 MB of memory |
| an OBJ file | read up to about 1 MB, about 20000 faces | a longer file is cut; see [Style models](Style-models#obj-files) |

Save them as UTF-8 text. A file cut at 1 MB fails to parse, so keep them far below that.

## Counts

| what | at most |
|---|---|
| background layers | 32 |
| `count` of bubbles, particles, shapes | 400 per layer |
| panels | 32 |
| your own texts (`text.texts`) | 16 |
| placed buttons (`buttons.items`) | 16 |
| row buttons (`buttons.row.items`) | 10 |
| pills | 12 |
| models | 32 |
| boxes (`parts`) per model | 200 |
| items returned by `layout(ctx)` | 400 |
| label fields per item | 12 |
| arranged pages | `arrange.columns` 1..12, `arrange.rows` 1..8 |

Anything past a limit is left out without an error.

## Models

Two kinds, both in `style.json`'s `"models"` (see [Style models](Style-models)):

- **Boxes** (`parts`): each box is `[x, y, z, w, h, d]` in units of the item's height, with one flat colour, and
  optionally the game's picture on one face. Up to 200 boxes. Work in built-ins too.
- **OBJ files** (`file`): exported from a 3D program, read for `v`, `vt`, `f` and `usemtl` only. Colours come from
  `materials` in `style.json` (a material named `label` shows the game's picture). `.mtl` files and textures are not
  read. Keep it to a few thousand triangles; it is drawn triangle by triangle, slower in software.

## Sounds and music

A style on the card can replace any of the menu's sound effects and add music (keys in
[Styles](Styles#sounds-and-music)). The menu's own effects are synthesized, so a style without `"sounds"` still makes
sounds; there is no music unless a style brings it.

| | effects (`"sounds"`) | music (`"music"`) |
|---|---|---|
| format | WAV | WAV |
| encodings | 16-bit PCM, 8-bit PCM, IMA ADPCM (Microsoft format, code 0x11) | the same |
| channels | mono or stereo | mono or stereo |
| rate | 8000 to 192000 Hz (48000 Hz is played as it is; others are resampled) | the same |
| length | at most 10 s (longer is cut) | any: streamed from the card |
| memory | the whole effect, converted to 48000 Hz stereo 16-bit: about 190 KB a second | a small buffer |
| best choice | 16-bit PCM, 48000 Hz, mono, under 1 s | IMA ADPCM, 32000 or 48000 Hz, stereo |

**Recommended for music: IMA ADPCM WAV.** It is about 4 times smaller than PCM, and sounds fine for background music.

| music encoding | size per minute |
|---|---|
| PCM 16-bit, 48000 Hz, stereo | about 11.5 MB |
| PCM 16-bit, 32000 Hz, stereo | about 7.7 MB |
| IMA ADPCM, 48000 Hz, stereo | about 2.9 MB |
| IMA ADPCM, 32000 Hz, stereo | about 1.9 MB |

MP3, OGG and FLAC are not read: convert them first. Any audio editor that exports WAV works. In Audacity: File >
Export Audio, type WAV, encoding "IMA ADPCM" (music) or "Signed 16-bit PCM" (effects). With ffmpeg:

```
ffmpeg -i in.mp3 -ar 48000 -ac 2 -c:a adpcm_ima_wav music.wav      music: IMA ADPCM, 48000 Hz, stereo
ffmpeg -i in.mp3 -ar 32000 -ac 2 -c:a adpcm_ima_wav music.wav      smaller: 32000 Hz
ffmpeg -i in.wav -ar 48000 -ac 1 -c:a pcm_s16le move.wav           an effect: 16-bit PCM, 48000 Hz, mono
```

Tips:

- Trim the silence at the start of effects: a `move` sound plays at every step.
- For a seamless loop, cut the music on a beat and fade neither end.
- A file the menu can't read is skipped, and the reason is written to `/nx2-flow/style-log.txt`, after the style's id:
  "not a WAV file", "a WAV file with no sound in it", "a WAV file of a kind this doesn't play" (an encoding other than
  those above, such as 24-bit or float), or "a WAV file of more than two channels, or of an odd rate".
- The user's Settings > Sounds and Settings > Music levels apply on top of the style's `volume`.

## Making a style, step by step

### 1. Copy a built-in as a template

1. On the console, open **Settings > Styles**.
2. Select the built-in closest to what you want (a grid, a list, a row, an arranged grid with folders).
3. Press **X**. The menu writes its `style.json` and `layout.js` to `/nx2-flow/styles/<id>-copy/` and says where.

The copy is a normal folder on the card: rename it if you like (the folder's name is the style's id; use lower-case
letters, digits, `-` and `_`).

Another way, to change only the look: make a folder with just a `style.json` that says `"layout": "builtin:grid"` (or
any built-in's id). See the built-ins' list in [Styles](Styles#the-built-in-styles).

### 2. Edit style.json

Open it on a computer (card in a card reader, or over FTP). Start with the parts that show at once:

```json
{
  "name": "My Grid",
  "author": "me",
  "description": "My first style.",
  "theme": "dark",
  "colors": { "accent": "#FF8A3D", "text": "#F0F0F0" },
  "background": [
    { "type": "image", "file": "bg.jpg", "fit": "cover" },
    { "type": "particles", "color": "#FFFFFF", "count": 30, "size": [1, 2.5], "speed": 6, "alpha": 0.5 }
  ]
}
```

- Change `"name"` first: the copy keeps the built-in's name, and two styles of the same name are hard to tell apart.
- Keep the keys you don't change: they hold the built-in's rules (`"arrange"`, `"navigation"`, `"folders"`).
- Add pictures and sounds to the folder and name them by their path in the folder.

### 3. Edit layout.js (optional)

`layout(ctx)` returns one object per game to draw: where (`x`, `y`), how big (`h`), how turned, with a plate, an
outline, a label. Change the numbers at the top of the copied file first (sizes, gaps, columns), then the rest. The API
is in [Style layout.js](Style-layout-js). There is no `console.log`; to see a value, put it in a label for a moment.

### 4. Test it on the console

1. Put the card back (or send the files over FTP).
2. Open **Settings > Styles** and press **Y**: the card's styles are read again. This also clears earlier failures.
3. Select your style and press **A** to use it. **B** back to the shelf.
4. Change a file, then **Y** and **A** again to see the change.

If the style has a problem, the Styles screen says "can't be used" with the reason, or the shelf shows the error at the
bottom and goes back to the last style that worked.

### 5. Read style-log.txt

Each failure adds a line to `/nx2-flow/style-log.txt`:

```
<name> (<id>): <error>
```

For example `My Grid (my-grid): layout(): ReferenceError: tiel is not defined`, followed by the JavaScript stack, which
usually gives the line in `layout.js`. Sound files the menu can't read are listed there too. Delete the file now
and then; it only grows.

### 6. Test on a PC (if you build from source)

The repository's `menu/` folder builds a PC program that draws the menu's screens into pictures, with no console:

1. In `menu/`, run `make preview` (needs a PC `g++` and Python with Pillow). It makes a pretend card in
   `out/preview/card/` and pictures of every screen in `out/preview/` (`54-<id>.png` for several built-ins).
2. Copy `out/preview/card/` to a folder of your own (for example `mycard/`), put your style in
   `mycard/nx2-flow/styles/<id>/`, and set `style=<id>` in `mycard/nx2-flow/menu.cfg`.
3. Run `out/preview/preview mycard myshots` (on Windows `preview.exe`), then
   `python tools/ppm_to_png.py myshots`. `01-shelf.png` shows the shelf in your style; failures go to
   `mycard/nx2-flow/style-log.txt` as on the console.

The preview draws every style through its `layout.js`, as the GPU does.

### 7. Package it for the companion

1. Put the style's folder in a `.zip`, with `style.json` at the top of the zip or one folder inside it.
2. Add a `preview.png` (a screenshot of the style) at the top of the folder: the companion shows it.
3. On the companion's **Styles** page, install from the `.zip` (or the folder). It checks that `style.json` is valid
   JSON and that the layout file exists, and writes everything to `/nx2-flow/styles/<id>/`. The id is the folder's (or
   zip's) name, lower-cased, with characters other than letters, digits, `-` and `_` turned into `-`.

### 8. Share it

The companion's **Share a style** (or the share button on an installed style) checks it, saves it as a `.zip` and opens the page
of [nx2-flow-styles](https://github.com/Olmectron/nx2-flow-styles) to put it on, with your own GitHub account. What it checks:

| what | limit |
|---|---|
| files | 200 |
| one file | 8 MB |
| the whole style | 24 MB |
| file names | letters, digits, spaces, `-`, `_` and `.`; none begins or ends with a dot |
| kinds of file | `.json`, `.js`, `.png`, `.jpg`, `.jpeg`, `.gif`, `.wav`, `.obj`, `.mtl`, `.txt`, `.md` |
| preview | required: `preview.png` or `preview.jpg` at the top of the folder |

Don't put pictures, sounds or fonts in a style that you have no right to share.

## Common mistakes

| mistake | what happens | fix |
|---|---|---|
| a trailing comma, a comment, or single quotes in `style.json` | "style.json isn't JSON", the style can't be used | check it with any JSON validator |
| a missing comma between two entries | the same | |
| a path written from the card's root (`/nx2-flow/styles/x/bg.jpg`) | the picture isn't found, nothing is drawn | paths are relative to the style's folder: `bg.jpg` |
| the case of a file name differs (`BG.JPG` in the folder, `bg.jpg` in style.json) | may work on the console but not in the companion's zip or on a PC | write names exactly as the files are, in lower case |
| a picture a little over its limit (1300 px for 1280) | kept at half size, blurry | make it at, or under, the limit |
| a large animated GIF | slow to load, or not shown at all | small size, few frames, or the menu's own animated layers |
| a sound in MP3 or OGG, or a WAV in 24-bit or float | that sound is skipped, a line in style-log.txt | convert to 16-bit PCM or IMA ADPCM WAV |
| a WAV effect longer than 10 s | cut at 10 s | use `"music"` for long sounds |
| `console.log` in layout.js | ReferenceError: the style fails | write the value in a label instead |
| `layout(ctx)` too slow (more than 40 ms a frame) | 3 slow frames in a row are forgiven, then the style fails | draw only what is on screen, compute once outside `layout`, keep fewer items in software (`ctx.gpu` false) |
| a colour with a typo in `"colors"` | that role becomes black | `"#RRGGBB"`, `"#RRGGBBAA"`, `"#RGB"` or `[r, g, b, a]` |
| `"endless"` left out of a vertical list | the list wraps round from the last game to the first | `"endless": false` (grids and arranged styles are not endless by default) |
| `"folders": true` in a line or vertical style | no folders show | folders need `"navigation": {"type": "grid"}` or `"arrange"` |
| a button `"action"` the pills or the row don't know (`page_next`) | that pill or button is left out | `page_prev`, `page_next`, `prev` and `next` work only in `buttons.items` |
| forgetting to press **Y** after editing | the old version is still shown | Settings > Styles, **Y** |
