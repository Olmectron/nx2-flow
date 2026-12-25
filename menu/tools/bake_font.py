#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bakes the menu's font into source/font_baked.h.

The menu draws its text from glyph pictures made here, so that it builds with nothing but the
console's own library: no FreeType on the console, none on the PC that renders the previews.
The face is Aileron Regular (Sora Sagano, CC0 1.0, public domain), the one Pillow carries as its
default; each glyph is rendered once at BASE pixels and scaled to the size asked for when drawn.

    python tools/bake_font.py            (needs Pillow 10.1 or newer)
"""
import os

from PIL import Image, ImageDraw, ImageFont

BASE = 48
RANGES = [(0x20, 0x7E), (0xA1, 0xFF)]
EXTRA = [0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026, 0x2122, 0x20AC, 0x0152, 0x0153, 0x0160, 0x0161, 0x0178, 0x017D, 0x017E]


# Letters the face hasn't, made of its own: the plain letter and a mark above (or a cedilla below), or a sign turned over. Aileron as
# Pillow carries it has the Latin letters without accents, and a menu in Spanish, French, German, Italian or Portuguese needs them.
MARKS = {'acute': ('`', True), 'grave': ('`', False), 'circ': ('^', False), 'tilde': ('~', False), 'uml': ('..', False)}
COMPOSE = {}
for base, kinds in {'a': 'grave acute circ tilde uml', 'e': 'grave acute circ uml', 'i': 'grave acute circ uml', 'o': 'grave acute circ tilde uml',
                    'u': 'grave acute circ uml', 'n': 'tilde', 'y': 'acute uml'}.items():
    for kind in kinds.split():
        low = {'grave': 'GRAVE', 'acute': 'ACUTE', 'circ': 'CIRCUMFLEX', 'tilde': 'TILDE', 'uml': 'DIAERESIS'}[kind]
        for case in (base, base.upper()):
            import unicodedata
            name = 'LATIN %s LETTER %s WITH %s' % ('SMALL' if case.islower() else 'CAPITAL', base.upper(), low)
            try:
                COMPOSE[ord(unicodedata.lookup(name))] = (case, kind)
            except KeyError:
                pass
COMPOSE[0xE7] = ('c', 'cedil')
COMPOSE[0xC7] = ('C', 'cedil')
COMPOSE[0xBF] = ('?', 'turn')
COMPOSE[0xA1] = ('!', 'turn')


def compose(font, cp):
    if cp not in COMPOSE:
        return None
    base, kind = COMPOSE[cp]
    size = BASE * 3
    pen_x, base_y = BASE, BASE * 2
    img = Image.new('L', (size, size), 0)
    d = ImageDraw.Draw(img)
    d.text((pen_x, base_y), base, font=font, fill=255, anchor='ls')
    if kind == 'turn':
        bb = img.getbbox()
        part = img.crop(bb).rotate(180)
        img = Image.new('L', (size, size), 0)
        # (turned over about its middle, then put so that its top is where the sign's top was: it hangs below the line)
        img.paste(part, (bb[0], base_y - (bb[3] - bb[1]) + (bb[3] - base_y) + round(BASE * 0.18)))
    elif kind == 'cedil':
        comma = Image.new('L', (size, size), 0)
        ImageDraw.Draw(comma).text((pen_x, base_y), ',', font=font, fill=255, anchor='ls')
        cb = comma.getbbox()
        mark = comma.crop(cb)
        bb = img.getbbox()
        img.paste(mark, ((bb[0] + bb[2]) // 2 - mark.width // 2, base_y - round(BASE * 0.02)), mark)
    else:
        bb = img.getbbox()
        if base in 'ij':  # (its dot off: the mark takes its place)
            xh = Image.new('L', (size, size), 0)
            ImageDraw.Draw(xh).text((pen_x, base_y), 'x', font=font, fill=255, anchor='ls')
            top = xh.getbbox()[1]
            ImageDraw.Draw(img).rectangle((0, 0, size, top - 1), fill=0)
            bb = img.getbbox()
        sign, flip = MARKS[kind]
        if sign == '..':
            dot = Image.new('L', (size, size), 0)
            ImageDraw.Draw(dot).text((pen_x, base_y), '.', font=font, fill=255, anchor='ls')
            one = dot.crop(dot.getbbox())
            gap = max(2, round(BASE * 0.08))
            mark = Image.new('L', (one.width * 2 + gap, one.height), 0)
            mark.paste(one, (0, 0))
            mark.paste(one, (one.width + gap, 0))
        else:
            m = Image.new('L', (size, size), 0)
            ImageDraw.Draw(m).text((pen_x, base_y), sign, font=font, fill=255, anchor='ls')
            mark = m.crop(m.getbbox())
            if flip:
                mark = mark.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
            if sign in '^~':  # (the caret is a tall sign of its own: as a mark, a small one)
                sx, sy = (0.75, 0.45) if sign == '^' else (0.8, 0.8)
                mark = mark.resize((max(1, round(mark.width * sx)), max(1, round(mark.height * sy))), Image.Resampling.LANCZOS)
        gap = round(BASE * 0.06)
        x = (bb[0] + bb[2]) // 2 - mark.width // 2
        y = bb[1] - gap - mark.height
        img.paste(mark, (x, y), mark)
    bb = img.getbbox()
    out = img.crop(bb)
    advance = round(font.getlength(base))
    return _Mask(out), (bb[0] - pen_x, bb[1] - base_y, bb[2] - pen_x, bb[3] - base_y), advance


class _Mask:  # (as Pillow's own mask is used below: its size and its bytes)
    def __init__(self, im):
        self.im = im
        self.size = im.size

    def __bytes__(self):
        return self.im.tobytes()

    def getbbox(self):
        return self.im.getbbox()


def main():
    font = ImageFont.load_default(BASE)
    missing = font.getmask(chr(0xFFFF)).getbbox(), bytes(font.getmask(chr(0xFFFF)))
    glyphs, blob = [], bytearray()
    for cp in [c for a, b in RANGES for c in range(a, b + 1)] + EXTRA:
        ch = chr(cp)
        advance = round(font.getlength(ch))
        box = font.getbbox(ch, anchor='ls')  # (left, top, right, bottom) from the pen on the baseline
        mask = font.getmask(ch)
        if cp != 0x20 and (mask.getbbox(), bytes(mask)) == missing:
            made = compose(font, cp)  # (an accented letter the face hasn't: its letter and its mark, both the face's own)
            if not made:
                continue  # (the face has no such glyph: it would be the empty box)
            mask, box, advance = made
        w, h = mask.size
        if cp == 0x20 or not w or not h:
            glyphs.append((cp, 0, 0, 0, 0, advance, len(blob)))
            continue
        glyphs.append((cp, w, h, box[0], -box[1], advance, len(blob)))
        blob += bytes(mask)
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'source', 'font_baked.h')
    with open(out, 'w', newline='\n') as f:
        f.write('// SPDX-License-Identifier: CC0-1.0\n')
        f.write('// Made by tools/bake_font.py: not to be edited. The glyphs of Aileron Regular (Sora Sagano, CC0 1.0), and accented\n// letters made of its own letters and marks\n')
        f.write(f'// at {BASE} pixels: for each, its size, where it sits from the pen, how far the pen moves, and its coverage.\n')
        f.write('#pragma once\n#include <cstdint>\nnamespace BakedFont {\n')
        f.write(f'constexpr int kBase = {BASE};\n')
        f.write('struct Glyph { std::uint32_t cp; std::uint8_t w, h; std::int8_t left, top; std::uint8_t advance; std::uint32_t at; };\n')
        f.write(f'constexpr int kCount = {len(glyphs)};\n')
        f.write('inline constexpr Glyph kGlyphs[kCount] = {\n')
        for g in glyphs:
            f.write('    {%d, %d, %d, %d, %d, %d, %d},\n' % g)
        f.write('};\n')
        f.write(f'inline constexpr std::uint8_t kCoverage[{len(blob)}] = {{\n')
        for k in range(0, len(blob), 32):
            f.write('    ' + ','.join(str(b) for b in blob[k:k + 32]) + ',\n')
        f.write('};\n}  // namespace BakedFont\n')
    print(f'{len(glyphs)} glyphs, {len(blob)} bytes of coverage -> {os.path.normpath(out)}')


if __name__ == '__main__':
    main()
