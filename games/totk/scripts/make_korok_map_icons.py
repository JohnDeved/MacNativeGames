#!/usr/bin/env python3
"""Make a RomFS mod that puts the cave icon's check mark on the map icons of found Koroks (Tears of the Kingdom 1.4.3).

The runtime's Korok map patch (runtime/game_patches_v143.c, patch_korok_map) gives every Korok of the map an icon, found
or not, and picks the frame of the icon's Type animation from the entry: -1 a found seed, 0 a missing one, 1 a missing
Korok pair, 2 a found pair. The game's own animation (anim/PaMapIconKorok_00_Type.bflan) has keys at 0 (one Korok,
MapIconKorok) and 1 (the pair, MapIconKorok_x2) and holds them outside, so without this mod the found Koroks look like
the missing ones. This script edits two members of the common layout archive (UI/LayoutArchive/Common.Product.140):

  blyt/PaMapIconKorok_00.bflyt       the cave icon's check mark and its shadow (pictures P_Kill_00 / P_KillSh_00, their
                                     materials and the textures CaveCheckMark_00^w / CaveCheckMark_01^s, copied from
                                     blyt/PaMapIconCave_00.bflyt of the same archive) as children of the Korok picture, so
                                     they appear (In), scale (Select) and move (Type) with it, and both in the group the
                                     Type animation binds
  anim/PaMapIconKorok_00_Type.bflan  keys at -1, 0, 1 and 2: the Korok picture's texture, size and offset as the game's at
                                     0 / 1 (frame -1 like 0, 2 like 1), the check mark shown at -1 and 2 and placed on the
                                     picture's top right corner (further right on the wider pair picture)

Every value comes from the player's own archive; nothing of the game ships with the project. The archive is the mod
folder's own copy when it has one (the merge keeps a mod's own copy as <name>.mod-original; that one is edited, and
make_mod_manifest.py merges the build's patch of the archive into it again), else the game's. Each member must still be
the game's (or this script's own edit); another mod's edit of them stops the script. The archive grows by about 1 KB, so
the mod's resource size table (System/Resource/ResourceSizeTable.Product.*.rsizetable.zs) gets its entry grown like
make_button_icons.py does, and the manifest is written again.

Format notes (1.4.3, layout version 9.0): sections of 8-byte header + body; txl1 offsets are relative to the offset table,
mat1 offsets to the section; a picture pane is the 0x54-byte pane (translate +0x2c, scale +0x44, size +0x4c), four vertex
colours, the material index (+0x64) and its texture coordinates; grp1 is a 34-byte name, a count and 24-byte pane names.
In the animation (pai1), each entry is a 28-byte name, the tag count, the kind (0 pane, 1 material) and the tags' offsets;
a tag (FLPA, FLTP, FLVI) holds curves of index / target / type (1 step: frame + u16, 2 hermite: frame, value, slope).

usage: make_korok_map_icons.py <mod folder> --app <Tears of the Kingdom.app> [--version v143]
"""
import argparse
import struct
import sys
import zlib
from pathlib import Path

try:
    import compression.zstd as zstd
except ImportError:
    sys.exit('needs Python 3.14 (compression.zstd): run it with python3.14')
import make_mod_manifest
from make_mod_manifest import KEPT, app_image_dir, merge_build_patches, read_index, write_manifest

LAYOUT = 'UI/LayoutArchive/Common.Product.140.Nin_NX_NVN.blarc.zs'
KOROK, CAVE, TYPE = 'blyt/PaMapIconKorok_00.bflyt', 'blyt/PaMapIconCave_00.bflyt', 'anim/PaMapIconKorok_00_Type.bflan'
CHECKS = ('P_KillSh_00', 'P_Kill_00')            # drawn in this order: the shadow under the mark
CHECK_SIZE = 44.0                                # in the Korok picture's units (54 x 54 at scale 0.5): 22 px on the map
CHECK_AT = {False: (16.0, 18.0), True: (25.0, 18.0)}   # on its top right corner: the single picture, the pair (71 x 56)
FRAMES = (-1.0, 0.0, 1.0, 2.0)                   # found seed, missing seed, missing pair, found pair (the runtime's)
PAIR = (False, False, True, True)
FOUND = (True, False, False, True)


def sarc_members(data):
    """name -> (absolute start, end) of every SARC member (as in make_romfs_patches.py)."""
    assert data[:4] == b'SARC' and data[6:8] == b'\xff\xfe'
    header, size, start = struct.unpack_from('<HxxII', data, 4)
    assert size == len(data) and data[header:header + 4] == b'SFAT'
    count = struct.unpack_from('<H', data, header + 6)[0]; names = header + 12 + count * 16
    assert data[names:names + 4] == b'SFNT'; names += 8
    out = {}
    for i in range(count):
        _, attribute, lo, hi = struct.unpack_from('<4I', data, header + 12 + i * 16)
        offset = names + (attribute & 0xffffff) * 4
        out[data[offset:data.index(0, offset, start)].decode()] = (start + lo, start + hi)
    return out


def repack(sarc, replace):
    """The SARC with the members in `replace` (name -> bytes) replaced, every other member byte-identical, in the original
    order and alignment (as make_button_icons.py's repack, for several members)."""
    start = struct.unpack_from('<I', sarc, 12)[0]
    fat = 0x14; count = struct.unpack_from('<H', sarc, fat + 6)[0]
    nodes = [list(struct.unpack_from('<4I', sarc, fat + 12 + i * 16)) for i in range(count)]
    members = sarc_members(sarc); by_range = {(lo, hi): k for k, (lo, hi) in members.items()}
    names = [by_range[(start + n[2], start + n[3])] for n in nodes]
    blobs = [replace.get(k, sarc[start + n[2]:start + n[3]]) for k, n in zip(names, nodes)]

    def alignment(offset):
        a = 1
        while offset % (a * 2) == 0 and a < 0x2000:
            a *= 2
        return a
    data, placed = bytearray(), {}
    for i in sorted(range(count), key=lambda i: nodes[i][2]):
        a = alignment(nodes[i][2]) if nodes[i][2] else 1
        while len(data) % a:
            data += b'\0'
        placed[i] = (len(data), len(data) + len(blobs[i])); data += blobs[i]
    head = bytearray(sarc[:start])
    for i in range(count):
        struct.pack_into('<II', head, fat + 12 + i * 16 + 8, *placed[i])
    out = bytearray(bytes(head) + bytes(data)); struct.pack_into('<I', out, 8, len(out)); out = bytes(out)
    check = sarc_members(out)
    for k, (lo, hi) in members.items():
        assert out[check[k][0]:check[k][1]] == replace.get(k, sarc[lo:hi]), k
    return out


def restbl_offsets(table):
    """CRC32 of a RomFS path without .zs -> offset of its size in the RESTBL `table` (as make_button_icons.py)."""
    assert table[:6] == b'RESTBL'
    count = struct.unpack_from('<I', table, 14)[0]
    return {struct.unpack_from('<I', table, 22 + i * 8)[0]: 22 + i * 8 + 4 for i in range(count)}


def grow_restbl(table, original, path, growth):
    """`table` with the entry of `path` at least its entry in the `original` table plus `growth` bytes."""
    h = zlib.crc32(path.removesuffix('.zs').encode())
    at, base = restbl_offsets(table), restbl_offsets(original)
    out = bytearray(table)
    need = struct.unpack_from('<I', original, base[h])[0] + max(growth, 0)
    struct.pack_into('<I', out, at[h], max(struct.unpack_from('<I', out, at[h])[0], need))
    return bytes(out)


# ---- layout (FLYT) ----
def sections(data, magic):
    assert data[:4] == magic and data[4:6] == b'\xff\xfe', f'not a {magic.decode()} file'
    header, count = struct.unpack_from('<H', data, 6)[0], struct.unpack_from('<H', data, 0x10)[0]
    out, offset = [], header
    for _ in range(count):
        size = struct.unpack_from('<I', data, offset + 4)[0]
        out.append([data[offset:offset + 4], bytearray(data[offset + 8:offset + size])]); offset += size
    assert offset == len(data), f'{magic.decode()}: sections end at {offset:#x}, the file at {len(data):#x}'
    return bytearray(data[:header]), out


def build(head, secs):
    body = b''.join(m + struct.pack('<I', len(s) + 8) + bytes(s) for m, s in secs)
    head = bytearray(head); struct.pack_into('<I', head, 0xc, len(head) + len(body)); struct.pack_into('<H', head, 0x10, len(secs))
    return bytes(head) + body


def cstr(data, offset):
    return data[offset:data.index(0, offset)].decode()


def pad4(b):
    return bytes(b) + b'\0' * (-len(b) % 4)


def textures(body):
    count = struct.unpack_from('<H', body, 0)[0]
    return [cstr(body, 4 + o) for o in struct.unpack_from(f'<{count}I', body, 4)]


def textures_body(names):
    offsets, blob = [], b''
    for n in names:
        offsets.append(4 * len(names) + len(blob)); blob += n.encode() + b'\0'
    return bytearray(pad4(struct.pack('<HH', len(names), 0) + struct.pack(f'<{len(names)}I', *offsets) + blob))


def materials(body):
    """[(name, bytes)] of a mat1 body (offsets are relative to the section, 8 bytes before the body)."""
    count = struct.unpack_from('<H', body, 0)[0]
    offsets = [o - 8 for o in struct.unpack_from(f'<{count}I', body, 4)] + [len(body)]
    return [(cstr(body, offsets[i]), bytes(body[offsets[i]:offsets[i + 1]])) for i in range(count)]


def materials_body(mats):
    head = 4 + 4 * len(mats); offsets, blob = [], b''
    for _, m in mats:
        offsets.append(8 + head + len(blob)); blob += m
    return bytearray(struct.pack('<HH', len(mats), 0) + struct.pack(f'<{len(mats)}I', *offsets) + blob)


def pane_name(body):
    return cstr(body, 4)


def korok_layout(korok, cave):
    """blyt/PaMapIconKorok_00.bflyt with the cave icon's check mark (from blyt/PaMapIconCave_00.bflyt) under P_Korok_00."""
    head, secs = sections(korok, b'FLYT')
    _, cave_secs = sections(cave, b'FLYT')
    find = lambda ss, magic, name=None: next(s for s in ss if s[0] == magic and (name is None or pane_name(s[1]) == name))
    cave_tex = textures(find(cave_secs, b'txl1')[1])
    cave_mats = dict(materials(find(cave_secs, b'mat1')[1]))
    txl, mat = find(secs, b'txl1'), find(secs, b'mat1')
    tex, mats = textures(txl[1]), materials(mat[1])
    if any(n in (m for m, _ in mats) for n in CHECKS):
        raise ValueError(f'{KOROK} already has a check mark')
    assert tex == ['MapIconKorok_x2^w'] and [m for m, _ in mats] == ['P_Korok_00'], (tex, mats)
    for name in CHECKS:                                # each check material: its texture into the Korok layout's list
        m = bytearray(cave_mats[name])
        assert struct.unpack_from('<I', m, 28)[0] & 3 == 1, f'{name}: one texture expected'
        texture = cave_tex[struct.unpack_from('<H', m, 0x2c)[0]]
        if texture not in tex:
            tex.append(texture)
        struct.pack_into('<H', m, 0x2c, tex.index(texture))
        mats.append((name, bytes(m)))
    txl[1], mat[1] = textures_body(tex), materials_body(mats)
    index = {name: i for i, (name, _) in enumerate(mats)}

    korok_pic = next(i for i, s in enumerate(secs) if s[0] == b'pic1' and pane_name(s[1]) == 'P_Korok_00')
    assert secs[korok_pic + 1][0] == b'pae1', 'P_Korok_00 has children or siblings after it'
    children = [[b'pas1', bytearray()]]   # children of P_Korok_00
    x, y = CHECK_AT[False]
    for name in CHECKS:
        pic = bytearray(find(cave_secs, b'pic1', name)[1])
        struct.pack_into('<3f', pic, 0x24, x, y, 0.0)               # translate
        struct.pack_into('<2f', pic, 0x3c, 1.0, 1.0)                # scale
        struct.pack_into('<2f', pic, 0x44, CHECK_SIZE, CHECK_SIZE)  # size
        struct.pack_into('<H', pic, 0x5c, index[name])              # material
        children.append([b'pic1', pic])
    children.append([b'pae1', bytearray()])
    secs[korok_pic + 1:korok_pic + 1] = children

    group = next(s for s in secs if s[0] == b'grp1' and cstr(s[1], 0) == 'Type')
    count = struct.unpack_from('<H', group[1], 34)[0]
    members = [cstr(group[1], 36 + 24 * i) for i in range(count)]
    assert members == ['P_Korok_00'], members
    group[1] = bytearray(group[1][:34] + struct.pack('<H', count + len(CHECKS)) + group[1][36:] +
                         b''.join(n.encode().ljust(24, b'\0') for n in CHECKS))
    return build(head, secs)


# ---- animation (FLAN) ----
def curve(target, kind, keys):
    """One curve of a tag: kind 1 step (frame, u16), 2 hermite (frame, value, slope 0)."""
    body = b''.join(struct.pack('<fHH', f, int(v), 0) if kind == 1 else struct.pack('<fff', f, v, 0.0) for f, v in keys)
    return struct.pack('<BBBxHxxI', 0, target, kind, len(keys), 12) + body


def tag(magic, curves):
    offsets, blob = [], b''
    for c in curves:
        offsets.append(8 + 4 * len(curves) + len(blob)); blob += c
    return magic + struct.pack('<Bxxx', len(curves)) + struct.pack(f'<{len(curves)}I', *offsets) + blob


def entry(name, kind, tags):
    head = 28 + 4 + 4 * len(tags); offsets, blob = [], b''
    for t in tags:
        offsets.append(head + len(blob)); blob += t
    return name.encode().ljust(28, b'\0') + struct.pack('<BBxx', len(tags), kind) + struct.pack(f'<{len(tags)}I', *offsets) + blob


def read_curves(data, start):
    """{(entry name, kind, tag, target): [(frame, value)]} of a pai1 section starting at `start` (its 8-byte header)."""
    count = struct.unpack_from('<H', data, start + 0xe)[0]; table = start + struct.unpack_from('<I', data, start + 0x10)[0]
    out = {}
    for i in range(count):
        e = start + struct.unpack_from('<I', data, table + 4 * i)[0]
        name, ntag, kind = cstr(data, e), data[e + 28], data[e + 29]
        for t in range(ntag):
            tg = e + struct.unpack_from('<I', data, e + 32 + 4 * t)[0]; magic = data[tg:tg + 4].decode()
            for c in range(data[tg + 4]):
                g = tg + struct.unpack_from('<I', data, tg + 8 + 4 * c)[0]
                target, ctype, nkeys, ko = data[g + 1], data[g + 2], struct.unpack_from('<H', data, g + 4)[0], struct.unpack_from('<I', data, g + 8)[0]
                keys = [(struct.unpack_from('<f', data, g + ko + 8 * k)[0], struct.unpack_from('<H', data, g + ko + 8 * k + 4)[0]) if ctype == 1
                        else struct.unpack_from('<ff', data, g + ko + 12 * k) for k in range(nkeys)]
                out[(name, kind, magic, target)] = (ctype, keys)
    return out


def korok_type_anim(anim):
    """anim/PaMapIconKorok_00_Type.bflan with frames -1..2: the game's keys at 0 / 1, the check mark at -1 and 2."""
    head, secs = sections(anim, b'FLAN')
    assert [m for m, _ in secs] == [b'pat1', b'pai1'], [m for m, _ in secs]
    pai = secs[1][1]
    frames, ntex = struct.unpack_from('<H', pai, 0)[0], struct.unpack_from('<H', pai, 4)[0]
    tex = [cstr(pai, 12 + o) for o in struct.unpack_from(f'<{ntex}I', pai, 12)]
    game = read_curves(b'\0' * 8 + bytes(pai), 0)   # offsets in pai1 are relative to the section, 8 bytes before the body
    assert frames == 1 and tex == ['MapIconKorok^w', 'MapIconKorok_x2^w'], (frames, tex)
    if any(k[0] in CHECKS for k in game):
        raise ValueError(f'{TYPE} already shows a check mark')

    def at(key, frame):   # the game's value at frame 0 or 1 (its keys are at those two frames)
        ctype, keys = game[key]
        assert [round(f) for f, _ in keys] == [0, 1], (key, keys)
        return ctype, keys[int(frame)][1]
    pane, texture = [], []
    for target in (0, 1, 8, 9):   # translate x / y, size x / y
        ctype, _ = at(('P_Korok_00', 0, 'FLPA', target), 0)
        pane.append(curve(target, ctype, [(f, at(('P_Korok_00', 0, 'FLPA', target), int(p))[1]) for f, p in zip(FRAMES, PAIR)]))
    ctype, _ = at(('P_Korok_00', 1, 'FLTP', 0), 0)
    texture.append(curve(0, ctype, [(f, at(('P_Korok_00', 1, 'FLTP', 0), int(p))[1]) for f, p in zip(FRAMES, PAIR)]))
    entries = [entry('P_Korok_00', 0, [tag(b'FLPA', pane)]), entry('P_Korok_00', 1, [tag(b'FLTP', texture)])]
    for name in CHECKS:
        place = [curve(0, 2, [(f, CHECK_AT[p][0]) for f, p in zip(FRAMES, PAIR)]),
                 curve(1, 2, [(f, CHECK_AT[p][1]) for f, p in zip(FRAMES, PAIR)])]
        shown = [curve(0, 1, [(f, int(found)) for f, found in zip(FRAMES, FOUND)])]
        entries.append(entry(name, 0, [tag(b'FLPA', place), tag(b'FLVI', shown)]))

    names = b''; offsets = []
    for t in tex:
        offsets.append(4 * len(tex) + len(names)); names += t.encode() + b'\0'
    texblock = pad4(struct.pack(f'<{len(tex)}I', *offsets) + names)
    table_at = 8 + 12 + len(texblock)                  # relative to the section start
    first = table_at + 4 * len(entries); eoffs, blob = [], b''
    for e in entries:
        eoffs.append(first + len(blob)); blob += pad4(e)
    body = struct.pack('<HBxHHI', 2, pai[2], len(tex), len(entries), table_at) + texblock + struct.pack(f'<{len(entries)}I', *eoffs) + blob
    secs[1][1] = bytearray(body)
    out = build(head, secs)
    check = read_curves(out, len(head) + 8 + len(secs[0][1]))   # round trip: the frames and values written
    assert check[('P_Kill_00', 0, 'FLVI', 0)][1] == [(f, int(v)) for f, v in zip(FRAMES, FOUND)]
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('mod', type=Path, help='the mod folder to write into (mods/v143; other files in it are kept and listed too)')
    parser.add_argument('--app', type=Path, required=True, help='the built Tears of the Kingdom.app')
    parser.add_argument('--version', default='v143', choices=['v143'], help='the game version (the runtime patch is 1.4.3 only)')
    args = parser.parse_args()
    romfs = args.app / f'Contents/Resources/totk/extracted/{args.version}/romfs'
    image_dir = romfs if (romfs / 'romfs.bin').exists() else app_image_dir(args.app, args.version)
    make_mod_manifest.IMAGE_DIR = image_dir
    for need in (image_dir / 'romfs.bin', romfs / 'runtime-index.bin'):
        if not need.is_file():
            parser.error(f'{need} not found')
    index = read_index(romfs / 'runtime-index.bin')
    if LAYOUT not in index:
        parser.error(f'{romfs} holds no {LAYOUT}: is this Tears of the Kingdom 1.4.3?')
    restbl = next((p for p in index if p.startswith('System/Resource/ResourceSizeTable.') and p.endswith('.rsizetable.zs')), None)
    with (image_dir / 'romfs.bin').open('rb') as image:
        def read(path):
            offset, size = index[path]; image.seek(offset); data = image.read(size); assert len(data) == size; return data
        pack = zstd.decompress(read('Pack/ZsDic.pack.zs'))
        original_raw, restbl_raw = read(LAYOUT), read(restbl)
    dictionaries = {}
    for lo, hi in sarc_members(pack).values():
        d = zstd.ZstdDict(pack[lo:hi]); dictionaries[d.dict_id] = d

    def unpack(raw):
        info = zstd.get_frame_info(raw)
        return zstd.decompress(raw, zstd_dict=dictionaries[info.dictionary_id]) if info.dictionary_id else zstd.decompress(raw), info.dictionary_id

    original, _ = unpack(original_raw); om = sarc_members(original)
    new = {KOROK: korok_layout(original[slice(*om[KOROK])], original[slice(*om[CAVE])]),
           TYPE: korok_type_anim(original[slice(*om[TYPE])])}

    target, kept = args.mod / LAYOUT, args.mod / (LAYOUT + KEPT)
    source = kept if kept.is_file() else target if target.is_file() else None
    archive, dictionary = unpack(source.read_bytes()) if source else (original, zstd.get_frame_info(original_raw).dictionary_id)
    members = sarc_members(archive)
    for name, blob in new.items():
        mine = archive[slice(*members[name])]
        if mine != original[slice(*om[name])] and mine != blob:
            sys.exit(f'{source}: another mod changed {name}; not edited')
    edited = repack(archive, new)
    data = zstd.compress(edited, level=19, zstd_dict=dictionaries[dictionary]) if dictionary else zstd.compress(edited, level=19)
    assert unpack(data)[0] == edited
    out = source if source else target
    out.parent.mkdir(parents=True, exist_ok=True); out.write_bytes(data)
    print(f'{out}: Korok map icons with a check mark for found Koroks ({len(edited) - len(archive):+d} bytes, {len(data)} compressed)')

    table_path = args.mod / restbl
    table_original = zstd.decompress(restbl_raw)
    table = zstd.decompress(table_path.read_bytes()) if table_path.exists() else table_original
    table_path.parent.mkdir(parents=True, exist_ok=True)
    table_path.write_bytes(zstd.compress(grow_restbl(table, table_original, LAYOUT, len(edited) - len(original)), level=19))
    print(f'{table_path}: {LAYOUT} {len(edited) - len(original):+d} bytes over the game\'s')
    try:
        merged = merge_build_patches(args.mod, romfs, index)
        found = write_manifest(args.mod, romfs, merged=merged)
    except ValueError as error:
        sys.exit(f'manifest not written: {error}')
    for name in merged:
        print(f'{args.mod / name}: merged with the build\'s own patch of it')
    if found.misspelt:
        sys.exit('manifest not written: ' + ', '.join(f'{a} (the RomFS has {b})' for a, b in found.misspelt))
    print(f'{args.mod / "manifest.tsv"}: {len(found.lines)} files ({len(found.lines) - len(found.added)} replaced, {len(found.added)} added)')


if __name__ == '__main__':
    main()
