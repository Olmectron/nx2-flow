#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# The menu's languages (lang/<code>.txt) put in the program: source/lang_builtin.h, which i18n.cpp reads. English has no file: it is
# the menu's own text. Run from menu/:  python3 tools/embed_lang.py
import glob
import os

here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = os.path.join(here, 'source', 'lang_builtin.h')
rows = []
for path in sorted(glob.glob(os.path.join(here, 'lang', '*.txt'))):
    code = os.path.splitext(os.path.basename(path))[0]
    if code in ('en', 'template') or code.startswith('missing'):
        continue
    with open(path, encoding='utf-8') as f:
        rows.append((code, f.read()))


def c_string(text):
    parts = []
    for line in text.splitlines(keepends=True):
        esc = line.replace('\\', '\\\\').replace('"', '\\"').replace('\r', '').replace('\n', '\\n')
        parts.append('"' + esc + '"')
    return '\n        '.join(parts) if parts else '""'


with open(out, 'w', encoding='utf-8') as f:
    f.write('// SPDX-License-Identifier: GPL-2.0-or-later\n// Made by tools/embed_lang.py from lang/*.txt: not to be edited.\n#pragma once\n\n')
    f.write('namespace I18n {\nstruct LangBuiltin {\n    const char* code;\n    const char* text;\n};\n')
    f.write('inline constexpr LangBuiltin kLangBuiltin[] = {\n')
    for code, text in rows:
        f.write('    {"%s",\n        %s},\n' % (code, c_string(text)))
    f.write('};\n}  // namespace I18n\n')
print(out, len(rows), 'language(s)')
