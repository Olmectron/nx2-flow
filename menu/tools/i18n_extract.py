#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# The menu's texts for a translator: every string in the menu's sources that reads as text shown (a capital letter or a word, not a
# path, a key of menu.cfg or a format), one per line "<English> = ", in lang/template.txt. A text made of pieces shows as the pieces
# the source has; lang/missing-<code>.txt, which the menu writes as it runs in a language, has them whole. Run from menu/:
#   python3 tools/i18n_extract.py [lang/<code>.txt]
#   python3 tools/i18n_extract.py --unused lang/<code>.txt
# With a language file: the lines it hasn't yet, added at its end, empty after the "=" (its own lines are kept as they are).
# --unused: the lines of a language file whose English the source no longer has (a text reworded or gone), with their line
# numbers, to be written again or taken out; nothing is changed. A line is kept as used when its English is in one of the
# source's strings, a sentence of one included, or, for a pattern, when each of its pieces between the {} is in one.
import glob
import os
import re
import sys

here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
files = sorted(glob.glob(os.path.join(here, 'source', '*.cpp')) + glob.glob(os.path.join(here, 'source', 'lfs', '*.c')) +
               [os.path.join(here, 'source', 'ui_views.h')])
literal = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
skip_files = ('font_baked.h', 'styles_builtin.h', 'lang_builtin.h', 'stb_image.h')


def shown(s):
    if len(s) < 2 or not re.search(r'[A-Za-z]{2}', s):
        return False
    if s.startswith(('/', 'sdmc:', 'romfs:', 'usb:', 'net:', '%', '#', '.', '_', 'http')) or '\\x' in s:
        return False
    if re.fullmatch(r'[a-z0-9_.:\-/]+', s):  # (a key, a file's name, an id)
        return False
    if re.fullmatch(r'[A-Z0-9_]+', s):  # (a constant's name)
        return False
    return bool(re.search(r'[A-Z]|\s', s))


seen = []
have = set()
for path in files:
    if os.path.basename(path) in skip_files:
        continue
    with open(path, encoding='utf-8', errors='replace') as f:
        text = f.read()
    # (literals one after another with only spaces between are one string, as the compiler joins them)
    joined = []
    for m in literal.finditer(text):
        if joined and text[joined[-1][1]:m.start()].strip() == '':
            joined[-1] = (joined[-1][0], m.end(), joined[-1][2] + m.group(1))
        else:
            joined.append((m.start(), m.end(), m.group(1)))
    for start, _, raw in joined:
        s = raw.replace('\\"', '"')
        line_start = text.rfind('\n', 0, start) + 1
        line = text[line_start:start]
        if '//' in line or 'nx2_log' in line or 'say(' in line or 'Log(' in line or 'printf' in line or '#include' in line:
            continue  # (a comment, or a log line: logs stay in English)
        # (a help's warning after \x02 (or \x03, in red) is drawn, so translated, apart: DrawHelp)
        for part in re.split(r'\\x0[23]', s):
            if shown(part) and part not in have:
                have.add(part)
                seen.append(part)


def key(s):
    return s.replace('=', '\\=')


def words(s):
    return re.findall(r"[a-z0-9]+(?:'[a-z]+)?", s.replace('\\n', ' ').lower())


def unused(target):
    # (every string of the source, logs and formats too: a piece of a pattern may be in any of them, as the menu puts its texts
    # together)
    every = []
    for path in sorted(set(files + glob.glob(os.path.join(here, 'source', '*.h')))):
        if os.path.basename(path) in ('font_baked.h', 'lang_builtin.h', 'stb_image.h'):  # (a style's own texts are shown too)
            continue
        with open(path, encoding='utf-8', errors='replace') as f:
            text = f.read()
        joined = []
        last_end = None
        for m in literal.finditer(text):
            if joined and text[last_end:m.start()].strip() == '':
                joined[-1] += m.group(1)
            else:
                joined.append(m.group(1))
            last_end = m.end()
        for s in joined:
            every.append(s.replace('\\"', '"'))
    hay = '\x00'.join(every)
    # (a format's pieces are the source's {}: "%d games" has the piece " games")
    fmt = re.compile(r'%[-+ #0]*[0-9*]*(?:\.[0-9*]+)?(?:hh|h|ll|l|z|j|t)?[diouxXeEfgGcsp]')
    hay_words = ' ' + ' | '.join(' '.join(words(fmt.sub(' | ', s))) for s in every) + ' '
    gone = []
    elsewhere = False
    with open(target, encoding='utf-8') as f:
        for number, l in enumerate(f, 1):
            if l.startswith('#'):
                elsewhere = 'not in the source' in l
                continue
            if elsewhere or ' = ' not in l:
                continue
            english = l.split(' = ', 1)[0].strip().replace('\\=', '=')
            if not english:
                continue
            # (its words, three by three, between the {}: the menu puts many texts together from pieces ("View: " + name + " (" +
            # count + " items)", "On" or "Off" + "; patches: "), so a line is used when most of its threes are in the source's
            # strings; a text reworded has new ones. One of under three words: its words. Lines after a note that says "(not in the
            # source)" are left out, up to the next note: the names a system call gives, as weekdays)
            threes = found = 0
            for p in re.split(r'\{(?:#|[0-9]*)\}', english):
                w = words(p)
                if not w:
                    continue
                if len(w) < 3:  # (each word on its own: "On" or "Off" is often a piece of its own)
                    threes += 1
                    found += all((' ' + x + ' ') in hay_words for x in w)
                    continue
                for k in range(len(w) - 2):
                    threes += 1
                    found += (' ' + ' '.join(w[k:k + 3]) + ' ') in hay_words
            if not threes or found >= 0.7 * threes:
                continue
            gone.append((number, english))
    for number, english in gone:
        print('%s:%d: %s' % (target, number, english))
    print(len(gone), 'line(s) whose English the source no longer has', file=sys.stderr)

if len(sys.argv) > 2 and sys.argv[1] == '--unused':
    unused(sys.argv[2])
elif len(sys.argv) > 1:
    target = sys.argv[1]
    existing = set()
    if os.path.exists(target):
        with open(target, encoding='utf-8') as f:
            for l in f:
                if ' = ' in l and not l.startswith('#'):
                    existing.add(l.split(' = ', 1)[0].strip())
    new = [s for s in seen if key(s) not in existing]
    with open(target, 'a', encoding='utf-8') as f:
        if new:
            f.write('\n# --- added by tools/i18n_extract.py: to translate\n')
        for s in new:
            f.write(key(s) + ' = \n')
    print(target, len(new), 'new line(s)')
else:
    out = os.path.join(here, 'lang', 'template.txt')
    with open(out, 'w', encoding='utf-8') as f:
        f.write('# The menu\'s texts: copy to lang/<code>.txt and write each one\'s own after " = ". {} in a line is a piece the menu puts in\n'
                '# ("Some on ({} of {}) = Algunos activados ({} de {})"); lines with nothing after "=" stay in English.\n')
        for s in seen:
            f.write(key(s) + ' = \n')
    print(out, len(seen), 'text(s)')
