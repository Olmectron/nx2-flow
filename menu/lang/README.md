# The menu's languages

Each `<code>.txt` here is a language of the menu (`es.txt`: Spanish), put into the program by `tools/embed_lang.py`
(`source/lang_builtin.h`, made again whenever a file here changes). English has no file: it is the menu's own text.

A line is `English = its own`. Lines starting with `#` are notes. `\n` is a new line, `\=` an `=` in the English.
A line whose English has `{}` is a pattern, for text the menu makes of pieces: `{#}` takes a number only (`{#} games = {} juegos`),
`{}` any text, and `{0}` `{1}` put the pieces in another order. A text with no line of its own is taken sentence by sentence
(a message is often sentences put together as the case is: each needs one line, as a pattern when it has a value in it), and
what has no line is drawn in English.

- `template.txt`: every text in the menu's source, made by `tools/i18n_extract.py`; `tools/i18n_extract.py lang/xx.txt`
  adds to a language the lines it doesn't have yet (with an empty translation: left empty, they stay English).
  `tools/i18n_extract.py --unused lang/xx.txt` lists the lines whose English the source no longer has (a text reworded
  or gone), changing nothing. It goes by words three by three, as many texts are put together from pieces, so a text made of
  very short pieces may be listed though in use: look at the source before taking one out. A note saying "not in the source"
  leaves out the lines after it, up to the next note (the C library's weekdays and months).
- On the card, `/nx2-flow/lang/<code>.txt` is laid over the menu's own lines (to try a translation without building the menu),
  and, when that folder is there,
  the menu writes `/nx2-flow/lang/missing-<code>.txt` as it closes: the texts it drew that the language has no line for
  (make the folder to have it; a card without one is not written to).
- The preview does the same: `PREVIEW_LANG=es out/preview/preview <card> <out>` writes `<out>/missing.txt`.
- The baked font (the one used without FreeType) has the accented Latin letters, made by `tools/bake_font.py` from the face's own.
