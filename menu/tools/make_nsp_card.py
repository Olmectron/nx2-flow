#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A pretend card of NSP and XCI files, for preview/nsp_scan_test.cpp and loader/tests/nsp_beside_test.c:

    python tools/make_nsp_card.py <card folder>

Every file is made here, with keys made up here (<card>/switch/prod.keys): real in form (encrypted NCAs, content metas, tickets'
names), with nothing of any game's or console's in it. Needs the Python package cryptography.
"""
import os
import struct
import sys

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

HEADER_KEY = bytes(range(0x10, 0x30))
KAEK = bytes(range(0x40, 0x50))
AREA_KEY = bytes(range(0x60, 0x70))
GAME, UPDATE, ADDON = 0x80, 0x81, 0x82
NONE = 0xFFFFFFFF


def pfs0(files):
    table = names = data = b''
    for name, body in files:
        table += struct.pack('<QQII', len(data), len(body), len(names), 0)
        names += name.encode() + b'\0'
        data += body
    return b'PFS0' + struct.pack('<III', len(files), len(names), 0) + table + names + data


def hfs0(files):
    table = names = data = b''
    for name, body in files:
        table += struct.pack('<QQII', len(data), len(body), len(names), 0).ljust(0x40, b'\0')
        names += name.encode() + b'\0'
        data += body
    return b'HFS0' + struct.pack('<III', len(files), len(names), 0) + table + names + data


def nca(content_type, title, body, romfs=False):
    """One section, AES-CTR; its key in the key area (so no ticket is needed)."""
    body = body.ljust((len(body) + 0x1FF) & ~0x1FF, b'\0')
    h = bytearray(0xC00)
    h[0x200:0x204] = b'NCA3'
    h[0x205] = content_type
    struct.pack_into('<Q', h, 0x210, title)
    struct.pack_into('<II', h, 0x240, 0xC00 // 0x200, (0xC00 + len(body)) // 0x200)
    ecb = Cipher(algorithms.AES(KAEK), modes.ECB()).encryptor()
    h[0x320:0x330] = ecb.update(AREA_KEY)
    fh = 0x400
    h[fh + 2], h[fh + 3], h[fh + 4] = (0, 3, 3) if romfs else (1, 2, 3)
    if romfs:
        h[fh + 8:fh + 12] = b'IVFC'
        struct.pack_into('<QQ', h, fh + 8 + 0x10 + 5 * 0x18, 0, len(body))
    else:
        struct.pack_into('<QQ', h, fh + 0x40, 0, len(body))
    ctr = Cipher(algorithms.AES(AREA_KEY), modes.CTR(struct.pack('>QQ', 0, 0xC00 >> 4))).encryptor()
    out = b''
    for sector in range(6):
        xts = Cipher(algorithms.AES(HEADER_KEY), modes.XTS(sector.to_bytes(16, 'big'))).encryptor()
        out += xts.update(bytes(h[sector * 0x200:(sector + 1) * 0x200]))
    return out + ctr.update(body)


count = 0


def title(kind, title_id, version=0, programs=((0, 0x100),)):
    """The NCAs of one title, by their names, its meta's last. programs: the number of each of its programs and its main's size."""
    global count
    files = []
    if kind == ADDON:
        files.append((4, nca(4, title_id, struct.pack('<Q', 0x50).ljust(0x200, b'\0'), romfs=True)))
    else:
        for number, size in programs:
            files.append((0, nca(0, (title_id & ~0xFFF) | number, pfs0([('main', b'NSO0'.ljust(size, b'\0')), ('main.npdm', b'META'.ljust(0x100, b'\1'))]))))
    named, records = [], b''
    for content_type, body in files:
        count += 1
        name = struct.pack('>QQ', 0xABCD, count)
        named.append((name.hex() + '.nca', body))
        records += b'\0' * 0x20 + name + struct.pack('<Q', len(body))[:6] + bytes([{0: 1, 4: 2}[content_type], 0])
    cnmt = struct.pack('<QIBBHHH', title_id, version, kind, 0, 0x10, len(files), 0).ljust(0x20, b'\0') + b'\0' * 0x10 + records
    count += 1
    named.append((struct.pack('>QQ', 0xABCD, count).hex() + '.cnmt.nca', nca(1, title_id, pfs0([('Title.cnmt', cnmt)]))))
    return named


def ticket(title_id):
    return [(f'{title_id:016x}{0:015x}5.tik', b'\0' * 0x2C0)]


def main():
    card = sys.argv[1]
    games = os.path.join(card, 'nx2-flow', 'games')

    def put(name, body, at=games):
        path = os.path.join(at, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'wb') as f:
            f.write(body)

    def cut(names, body):
        size = -(-len(body) // len(names))
        for k, name in enumerate(names):
            put(name, body[k * size:(k + 1) * size])

    def nsp(*titles, more=()):
        return pfs0([f for t in titles for f in t] + list(more))

    keys = f'header_key = {HEADER_KEY.hex()}\nkey_area_key_application_00 = {KAEK.hex()}\n'
    put('prod.keys', keys.encode(), os.path.join(card, 'switch'))
    put('wrong.keys', keys.replace('10', '99').encode(), os.path.join(card, 'switch'))

    def ids(n):
        base = 0x0100_0000_0000_0000 + n * 0x10000
        return base, base + 0x800, base + 0x1001, base + 0x1002

    # 1: nothing of what each is in their names, in one folder; two updates, the newer one the first by name
    g, u, a, b = ids(1)
    put('Plain/one.nsp', nsp(title(GAME, g)))
    put('Plain/a new.nsp', nsp(title(UPDATE, u, 131072)))
    put('Plain/b old.nsp', nsp(title(UPDATE, u, 65536)))
    put('Plain/c.nsp', nsp(title(ADDON, a), title(ADDON, b)))
    # 2: the same in folders of their own
    g, u, a, b = ids(2)
    put('Folders/Base/game.nsp', nsp(title(GAME, g)))
    put('Folders/Update/x.nsp', nsp(title(UPDATE, u, 65536)))
    put('Folders/DLC/1.nsp', nsp(title(ADDON, a)))
    put('Folders/DLC/2.nsp', nsp(title(ADDON, b)))
    # 3: all in one file, whose only ticket is the update's
    g, u, a, b = ids(3)
    put('Whole/All.nsp', nsp(title(GAME, g), title(UPDATE, u, 65536), title(ADDON, a), more=ticket(u)))
    # 4: the update's name has the game's id
    g, u, a, b = ids(4)
    put(f'Named/Game [{g:016X}].nsp', nsp(title(GAME, g)))
    put(f'Named/Game update [{g:016X}].nsp', nsp(title(UPDATE, u, 65536)))
    # 5: in parts, alone in its folder; its update in parts from 00
    g, u, a, b = ids(5)
    cut(['Parts/G.nsp.001', 'Parts/G.nsp.002'], nsp(title(GAME, g)))
    cut(['Parts/U.nsp.00', 'Parts/U.nsp.01'], nsp(title(UPDATE, u, 65536)))
    # 6: a folder of nameless parts
    g, u, a, b = ids(6)
    cut([f'Big 1.0 [{g:016X}].nsp/00', f'Big 1.0 [{g:016X}].nsp/01'], nsp(title(GAME, g)))
    # 7: files that only look like something else beside a game's
    g, u, a, b = ids(7)
    put('Stray/S.nsp', nsp(title(GAME, g)))
    put('Stray/._S.nsp', b'\0\5\x16\7')
    put('Stray/1', b'a note')
    put('Stray/notes.001', b'x')
    put('Stray/notes.002', b'x')
    # 8: a mod's folders beside a game's file
    g, u, a, b = ids(8)
    put('Mod/M.nsp', nsp(title(GAME, g)))
    put('Mod/exefs/main', b'NSO0')
    put('Mod/romfs/a.txt', b'x')
    # 9: a game card's dump with its key area first, and an update beside it
    g, u, a, b = ids(9)
    secure = hfs0([('secure', hfs0(title(GAME, g)))])
    head = (b'\0' * 0x100 + b'HEAD').ljust(0x130, b'\0') + struct.pack('<Q', 0x200)
    put('Card/dump.xci', b'\0' * 0x1000 + head.ljust(0x200, b'\0') + secure)
    put('Card/u.nsp', nsp(title(UPDATE, u, 65536)))
    # 10: an update and add-on content with no game
    g, u, a, b = ids(10)
    put('Alone/u.nsp', nsp(title(UPDATE, u, 65536)))
    put('Alone/a.nsp', nsp(title(ADDON, a)))
    # 11: an unpacked game told by its folder's name alone
    put('Unpacked (01000000000B0000)/exefs/main', b'NSO0')
    put('Unpacked (01000000000B0000)/romfs.bin', b'\x50')

    # 12 to 17: unpacked games with an unpacked update beside them. An update's main.npdm has the game's own id
    def npdm(title_id):
        b = bytearray(0x200)
        b[0:4], b[0xC] = b'META', 1
        struct.pack_into('<II', b, 0x70, 0x80, 0x40)
        b[0x80:0x84] = b'ACI0'
        struct.pack_into('<Q', b, 0x90, title_id)
        return bytes(b)

    def nacp(version):
        b = bytearray(0x4000)
        b[0:7] = b'Its own'
        b[0x3060:0x3060 + len(version)] = version.encode()
        return bytes(b)

    def romfs(name, body):
        """An image with one file at its top."""
        dirs = struct.pack('<IIIIII', 0, NONE, NONE, 0, NONE, 0)
        entry = struct.pack('<IIQQII', 0, NONE, 0, len(body), NONE, len(name)) + name.encode().ljust((len(name) + 3) & ~3, b'\0')
        at = 0x200 + ((len(body) + 15) & ~15)
        head = struct.pack('<10Q', 0x50, at, 4, at + 4, len(dirs), at + 4 + len(dirs), 4, at + 8 + len(dirs), len(entry), 0x200)
        return head.ljust(0x200, b'\0') + body.ljust(at - 0x200, b'\0') + struct.pack('<I', 0) + dirs + struct.pack('<I', 0) + entry

    def unpacked(at, title_id, main=b'NSO0', files=None, image=None, version=None):
        if main:
            put(f'{at}/exefs/main', main)
        if title_id:
            put(f'{at}/exefs/main.npdm', npdm(title_id))
        for name, body in (files or {}).items():
            put(f'{at}/romfs/{name}', body)
        if image:
            put(f'{at}/romfs.bin', romfs(*image))
        if version:
            put(f'{at}/control.nacp', nacp(version))

    # (files loose, in romfs/, the update's folder named by its id)
    g, u, a, b = ids(12)
    unpacked('Loose Game/game', g, files={'a.txt': b'old', 'Code/b.txt': b'kept'})
    unpacked(f'Loose Game/[{u:016X}]', g, b'NSO0 new', files={'a.txt': b'newer', 'c/d.txt': b'more'})
    # (romfs.bin in both; two updates, the later one by its control data)
    g, u, a, b = ids(13)
    unpacked('Image Game/base', g, image=('a.txt', b'old'), version='1.0.0')
    unpacked('Image Game/update 1', g, image=('a.txt', b'new'), version='1.10.0')
    unpacked('Image Game/update 2', g, image=('a.txt', b'mid'), version='1.9.0')
    # (an update of code alone, with no main.npdm; one with no game)
    g, u, a, b = ids(14)
    unpacked('Code Game/Game', g, files={'a.txt': b'old'})
    unpacked('Code Game/Update', None, b'NSO0 new')
    unpacked('No Game/Update', None, b'NSO0 new')
    # (two games of one folder aren't each other's; an update whose game isn't unpacked stays a game)
    unpacked('Two/One [01000000000F0000]', ids(15)[0], files={'a.txt': b'1'})
    unpacked('Two/Two [0100000000100000]', ids(16)[0], files={'a.txt': b'2'})
    unpacked('Whole Update', ids(17)[0], files={'a.txt': b'3'})
    # 18: files packed with nsz (as their names say): told, and no game's update
    g, u, a, b = ids(18)
    put('Packed/Party.nsp', nsp(title(GAME, g)))
    put('Packed/Party update.nsz', nsp(title(UPDATE, u, 65536), more=ticket(u)))
    # 19 to 23: "Game [id]/base/", "Game [id]/updates/" and "Game [id]/dlc/"
    g, u, a, b = ids(19)
    put(f'Kept NSP [{g:016X}]/base/x.nsp', nsp(title(GAME, g)))
    put(f'Kept NSP [{g:016X}]/updates/1.nsp', nsp(title(UPDATE, u, 65536)))
    put(f'Kept NSP [{g:016X}]/updates/2.nsp', nsp(title(UPDATE, u, 131072)))
    put(f'Kept NSP [{g:016X}]/dlc/1.nsp', nsp(title(ADDON, a)))
    put(f'Kept NSP [{g:016X}]/dlc/2.nsp', nsp(title(ADDON, b)))
    g, u, a, b = ids(20)
    unpacked(f'Kept Loose [{g:016X}]/base', g, files={'a.txt': b'old'})
    unpacked(f'Kept Loose [{g:016X}]/updates', g, b'NSO0 new', files={'a.txt': b'new'})
    put(f'Kept Loose [{g:016X}]/dlc/{a:016X}/romfs.bin', romfs('d.txt', b'dlc'))
    put(f'Kept Loose [{g:016X}]/dlc/Two [{b:016X}]/romfs.bin', romfs('d.txt', b'dlc'))
    # (nothing in it says its id but the game's folder; its update a folder further down)
    g, u, a, b = ids(21)
    unpacked(f'Kept Bare [{g:016X}]/base', None, files={'a.txt': b'old'})
    unpacked(f'Kept Bare [{g:016X}]/updates/1.1', None, b'NSO0 new')
    # (files that can't be read: the folders say what each is)
    g, u, a, b = ids(22)
    unread = pfs0([('x.nca', b'\1' * 0x4000)])
    put(f'Kept Unread [{g:016X}]/base/x.nsp', unread)
    put(f'Kept Unread [{g:016X}]/updates/x [{g:016X}].nsp', unread)
    put(f'Kept Unread [{g:016X}]/dlc/x.nsp', unread)
    # (an unpacked game and its update's NSP can't go together, and it is said)
    g, u, a, b = ids(23)
    unpacked(f'Kept Mixed [{g:016X}]/base', g, files={'a.txt': b'old'})
    put(f'Kept Mixed [{g:016X}]/updates/x.nsp', nsp(title(UPDATE, u, 65536)))
    # 24 to 26: everything loose, as a user's card has it: "Game_v1.1.0/base/", "updates/", "dlc/"; the add-on content in a folder
    # named by its title id, in ones named by its number, or in none. Among its files, ones that look like games
    for k, places in ((24, ('dlc/{a:016X}', 'dlc/{b:016X}')), (25, ('dlc/1', 'dlc/0002')), (26, ('dlc',))):
        g, u, a, b = ids(k)
        name = {24: 'LooseById_v1.1.0', 25: 'Loose By Number v2.0', 26: 'Loose ROM'}[k]
        unpacked(f'{name}/base', g, files={'a.txt': b'old'})
        unpacked(f'{name}/updates', g, b'NSO0 new', files={'a.txt': b'new'})
        for place in places:
            put(f'{name}/{place.format(a=a, b=b)}/romfs/data/0', b'dlc')
            put(f'{name}/{place.format(a=a, b=b)}/romfs/data/1', b'dlc')
            put(f'{name}/{place.format(a=a, b=b)}/romfs/x.nsp', b'not a game')
        put(f'{name}/.listing', b'base\n')
    # 27: a collection, of three programs: the largest of the game's isn't the largest of its update's
    g, u, a, b = ids(27)
    put('Collection/G.nsp', nsp(title(GAME, g, programs=((0, 0x100), (1, 0x2000), (3, 0x4000)))))
    put('Collection/U.nsp', nsp(title(UPDATE, u, 65536, programs=((0, 0x100), (1, 0x6000), (3, 0x1000)))))
    print(f'NSP card made in {card}')


if __name__ == '__main__':
    main()
