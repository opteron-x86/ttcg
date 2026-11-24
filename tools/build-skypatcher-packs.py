#!/usr/bin/env python3
"""Write the SkyPatcher file that stocks card packs in general-goods merchant chests.

Reads the official masters and keeps the chests Tessera used to find at runtime: a
vendor faction that buys weapons, armour, books and household goods, with a merchant
chest whose base no other kind of vendor uses.
"""
import argparse
import struct
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MASTERS = ('Skyrim.esm', 'Update.esm', 'Dawnguard.esm', 'HearthFires.esm', 'Dragonborn.esm')
DEFAULT_DATA = Path('/mnt/mods/Amaranth/Skyrim Special Edition/Data')
OUTPUT = 'SKSE/Plugins/SkyPatcher/container/Tessera TCG/Tessera TCG.esp.ini'
PACK_ROLL = 'Tessera TCG.esp|880~1'
# VendorItemArmor, VendorItemWeapon, VendorItemBook, VendorItemClutter.
GOODS = [('Skyrim.esm', 0x8F958), ('Skyrim.esm', 0x8F959), ('Skyrim.esm', 0x937A2), ('Skyrim.esm', 0x914E9)]
VENDOR = 1 << 14
COMPRESSED = 0x40000


def fields(data):
    offset = 0
    while offset < len(data):
        kind = data[offset:offset + 4]
        size = struct.unpack_from('<H', data, offset + 4)[0]
        yield kind, data[offset + 6:offset + 6 + size]
        offset += 6 + size


def records(data, offset, end, wanted, refs):
    while offset < end:
        kind = data[offset:offset + 4]
        size = struct.unpack_from('<I', data, offset + 4)[0]
        if kind == b'GRUP':
            yield from records(data, offset + 24, offset + size, wanted, refs)
            offset += size
            continue
        flags, form = struct.unpack_from('<II', data, offset + 8)
        if kind in wanted or (kind == b'REFR' and form in refs):
            body = data[offset + 24:offset + 24 + size]
            if flags & COMPRESSED:
                body = zlib.decompress(body[4:])
            yield kind, form, body
        offset += 24 + size


def read(path):
    data = path.read_bytes()
    header = struct.unpack_from('<I', data, 4)[0]
    masters = [value.rstrip(b'\0').decode() for kind, value in fields(data[24:24 + header]) if kind == b'MAST']
    return data, 24 + header, masters + [path.name]


def resolve(form, names):
    index = form >> 24
    return (names[min(index, len(names) - 1)], form & 0xFFFFFF)


def scan(data_dir):
    factions, lists, containers, bases = {}, {}, {}, {}
    files = [(name, *read(data_dir / name)) for name in MASTERS]
    for _, data, start, names in files:
        for kind, form, body in records(data, start, len(data), {b'FACT', b'FLST', b'CONT'}, ()):
            key, values = resolve(form, names), dict(fields(body))
            if kind == b'FACT':
                factions[key] = {name: values.get(name) for name in (b'EDID', b'DATA', b'VEND', b'VENC', b'VENV')}
                factions[key]['names'] = names
            elif kind == b'FLST':
                lists[key] = {resolve(struct.unpack('<I', value)[0], names)
                              for name, value in fields(body) if name == b'LNAM'}
            else:
                containers[key] = values.get(b'EDID', b'').rstrip(b'\0').decode()
    wanted = {}
    for faction in factions.values():
        if faction[b'VENC']:
            wanted[resolve(struct.unpack('<I', faction[b'VENC'])[0], faction['names'])] = None
    for _, data, start, names in files:
        # A reference can be overridden by a later master; the last one read wins.
        owned = {}
        for plugin, local_id in wanted:
            if plugin in names:
                owned[(names.index(plugin) << 24) | local_id] = (plugin, local_id)
        for kind, form, body in records(data, start, len(data), set(), set(owned)):
            name = dict(fields(body)).get(b'NAME')
            if name:
                bases[owned[form]] = resolve(struct.unpack('<I', name)[0], names)
    return factions, lists, containers, bases


def general_goods(faction, lists):
    flags = struct.unpack_from('<I', faction[b'DATA'])[0] if faction[b'DATA'] else 0
    if not flags & VENDOR or not faction[b'VEND'] or not faction[b'VENC'] or not faction[b'VENV']:
        return None
    names = faction['names']
    goods = lists.get(resolve(struct.unpack('<I', faction[b'VEND'])[0], names))
    if goods is None:
        return None
    inverted = faction[b'VENV'][9] != 0
    return all((keyword in goods) != inverted for keyword in GOODS)


def chests(data_dir):
    factions, lists, containers, bases = scan(data_dir)
    general, other = {}, set()
    for faction in factions.values():
        flags = struct.unpack_from('<I', faction[b'DATA'])[0] if faction[b'DATA'] else 0
        if not flags & VENDOR or not faction[b'VENC']:
            continue
        base = bases.get(resolve(struct.unpack('<I', faction[b'VENC'])[0], faction['names']))
        if base not in containers:
            continue
        is_general = general_goods(faction, lists)
        if is_general is None:
            continue
        if is_general:
            general.setdefault(base, faction[b'EDID'].rstrip(b'\0').decode())
        else:
            other.add(base)
    return {base: containers[base] for base in sorted(general) if base not in other}, sorted(set(general) & other)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--data', type=Path, default=DEFAULT_DATA, help="the game's Data folder")
    parser.add_argument('--output', type=Path, default=ROOT / OUTPUT)
    args = parser.parse_args()
    stocked, shared = chests(args.data)
    lines = ['; Card packs for general-goods merchants. Generated by tools/build-skypatcher-packs.py.',
             '; A mod-added merchant needs a line of its own here, or in a file named after its plugin.']
    for (plugin, form), name in stocked.items():
        lines += [f';{name}', f'filterByContainers={plugin}|{form:X}:addToContainers={PACK_ROLL}']
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text('\n'.join(lines) + '\n', encoding='utf-8', newline='\n')
    print(f'{len(stocked)} chests written to {args.output}')
    for plugin, form in shared:
        print(f'Skipped {plugin}|{form:X}: another kind of vendor uses this chest')


if __name__ == '__main__':
    main()
