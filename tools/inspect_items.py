#!/usr/bin/env python3
"""Read-only evidence for original wall cabinets and fixed inventory.

Absolute EXE file offsets; data pointers map to file +0x200.
Use --campaign-csv to export all 30 zones. Table A is separate from pickups.
"""
import argparse
import contextlib
import csv
import hashlib
import json
from pathlib import Path
import struct
import sys
from inspect_original_code import disassemble
from inspect_vitals import EXE_SHA256

OUTPUT = Path(__file__).resolve().parents[1] / 'build/items-debug'
RANGES = ((0x10b9c,0x10c19),(0x1117a,0x111ef),(0x16925,0x1698d),
          (0xa567,0xa5ac),(0x937c,0x9399),(0x9434,0x948e),
          (0x95a1,0x95e4),(0x961d,0x9634),(0x1ac94,0x1acbe),
          (0x1afbc,0x1aff2),(0x14399,0x1459a),(0x109a8,0x10a03),
          (0x1c93c,0x1c97a),(0xa608,0xa615),(0x19d3d,0x19d60),
          (0xa508,0xa590),(0x183ce,0x183fc),(0x18f97,0x18fa0),
          (0x19039,0x191a7),(0x8de6,0x8e20),(0x1bd21,0x1bd37),
          (0x1bd59,0x1bd6f),(0x1be19,0x1bf38),(0x14184,0x14379),
          (0x1858b,0x18594),(0x8c0b,0x8c14),(0x193ca,0x1941a))


def catalogue(data, zone=0):
    limit = len(data)
    def words(offset, count):
        if offset < 0 or offset+count*2 > limit:
            raise ValueError('Truncated GAME.LAB')
        return struct.unpack_from('<'+'H'*count,data,offset)
    if words(0,1)[0] != 30 or len(data) < 126:
        raise ValueError('Expected 30-level GAME.LAB')
    if not 0 <= zone < 30:
        raise ValueError('Invalid zone')
    begin,end = struct.unpack_from('<II',data,2+4*zone)
    if not 126 <= begin < end <= len(data):
        raise ValueError('Invalid level bounds')
    limit = end
    count = words(begin+0x12,1)[0]
    panels,entities = [],0
    for s in range(count):
        offset,gx,gy = words(begin+0x14+6*s,3)
        if offset < 0x14+6*count or begin+offset >= end:
            raise ValueError('Invalid sector offset')
        p = begin+offset
        neighbours = words(p,1)[0]; p += 2+2*neighbours
        nv = words(p,1)[0]; p += 2
        vertices = [words(p+4*i,2) for i in range(nv)]; p += 4*nv
        nw = words(p,1)[0]; p += 2
        for w in range(nw):
            a,b,kind,extra = words(p+8*w,4)
            if a >= nv or b >= nv:
                raise ValueError('Invalid wall vertex')
            if (kind & 0xf000) != 0x3000:
                continue
            panels.append(dict(sector=s,wall=w,file_offset=hex(p+8*w),
                               type=hex(kind),contents=hex(extra),
                               kind=extra>>12,amount=extra&0xfff,
                               a=[gx+vertices[a][0],gy+vertices[a][1]],
                               b=[gx+vertices[b][0],gy+vertices[b][1]]))
        p += 8*nw
        entities += words(p,1)[0]
        if p >= end:
            raise ValueError('Sector exceeds level bounds')
    return dict(level=zone+1,table_a_count=entities,wall_panels=panels)


LAB_SHA256 = 'acd5eb522ef45acdded0e062a5c94c6c78b69a93cf7c85d248cb1f7efcb61b2c'
DEVICES = {0x3002: 'lift', 0x3104: 'weapon', 0x3205: 'supply', 0x3308: 'unlock',
           0x3422: 'security', 0x3508: 'enquiry', 0x3606: 'map'}


def describe_panel(device, word, password, pages):
    """Return access, target and port rules separately from the native parameter."""
    if device == 'lift':
        return 'E / route', f'lift {word}', '', word, '', 'travel', 'physical card required'
    if device == 'map':
        return password, 'map', '', '', '', 'transfer', 'zone plan'
    if device == 'enquiry':
        return f'C{word & 255:03}', pages, '', word & 255, '', 'read codes', 'physical card required'
    if device in ('security', 'unlock'):
        prefix, target = ('N', 'security') if device == 'security' else ('C', 'connection')
        return (f'{prefix}{word >> 8:03}', f'{target} {word & 255}', '', word & 255, '',
                'disable', 'global security flag' if prefix == 'N' else 'connection unlocked')
    kind, amount = word >> 12, word & 0xfff
    target = ''
    item_id = kind
    if device == 'weapon':
        item, quantity = 'weapon', f'{amount} rounds'
        operations = 'exchange equipped / take or swap same slot in multi'
    else:
        item = ('battery', 'reserve oxygen', 'injector', 'E card', 'C card', 'N card', 'DAM10')[kind]
        if kind in (3, 4, 5):
            item_id = f'0x{word - 0x3000:04x}'
            target = f'{"ECN"[kind - 3]}{amount:03}'
            quantity, operations = '1 card', 'take / choose card to return'
        elif kind < 2:
            quantity, operations = f'{amount} units = {amount * 160} ticks', 'take / exchange container'
        elif kind == 2:
            quantity, operations = f'{amount} charge (1 dose)', 'take / replace depleted'
        else:
            quantity, operations = '1 bomb (100)', 'take if absent'
    return password, target, item, item_id, quantity, operations, 'exact contents until restart'


def campaign_csv(code, data, destination):
    if hashlib.sha256(code).hexdigest() != EXE_SHA256 or hashlib.sha256(data).hexdigest() != LAB_SHA256:
        raise ValueError('Campaign export requires the audited resources')
    zones = [code[0x60ef+4*i:0x60ef+4*(i+1)].decode('ascii') for i in range(30)]
    passwords = [''.join(chr(65+n) for n in code[0x6167+6*i:0x6167+6*(i+1)]) for i in range(30)]
    writer = csv.writer(destination, lineterminator='\n')
    writer.writerow('level zone sector wall lab_wall_offset wall_type parameter world_mid_x world_mid_y '
                    'device access target_or_card zone_code item id quantity operations persistence when_empty'.split())
    for i, (zone, password) in enumerate(zip(zones, passwords)):
        begin = struct.unpack_from('<I', data, 2+4*i)[0]
        address = begin + struct.unpack_from('<H', data, begin+14)[0]
        checksum, count = struct.unpack_from('<HH', data, address)
        if checksum != sum((ord(c)-65) << n for n, c in enumerate(password)) % 256:
            raise ValueError(f'Zone checksum mismatch: {zone}')
        targets = struct.unpack_from(f'<{count}H', data, address+4)
        pages = ' / '.join(f'{j+1} {zones[j]} {passwords[j]}' for j in targets)
        for panel in catalogue(data, i)['wall_panels']:
            device = DEVICES[int(panel['type'], 16)]
            word = int(panel['contents'], 16)
            access, target, *rules = describe_panel(device, word, password, pages)
            center = [f'{(a+b)/2:g}' for a, b in zip(panel['a'], panel['b'])]
            empty_action = ''
            if device == 'weapon':
                empty_action = 'deposit unequipped weapon in multi'
            elif device == 'supply':
                empty_action = 'deposit carried supply'
                if (zone, panel['sector'], panel['wall']) == ('B101', 2, 25):
                    empty_action += ' / keep last E001 or E009 for lift 2'
            writer.writerow([i+1, zone, panel['sector'], panel['wall'], panel['file_offset'],
                             panel['type'], f'0x{word:04x}', *center, device, access, target, password, *rules,
                             empty_action])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory',type=Path)
    parser.add_argument('--llvm-library',type=Path,default=Path(
        '/Library/Developer/CommandLineTools/usr/lib/libLTO.dylib'))
    parser.add_argument('--campaign-csv', action='store_true', help='Write only the device inventory to stdout')
    args = parser.parse_args()
    try:
        code = (args.directory/'EXTREMIS.EXE').read_bytes()
        if hashlib.sha256(code).hexdigest() != EXE_SHA256:
            raise ValueError('Executable differs from audited reference')
        data = (args.directory/'GAME.LAB').read_bytes()
        if args.campaign_csv:
            campaign_csv(code, data, sys.stdout)
            return
        report = catalogue(data)
        report['exe_sha256'] = EXE_SHA256
        report['security_messages'] = {
            hex(offset): code[offset:code.index(0,offset)].decode('ascii')
            for offset in (0x21aef,0x21d37,0x21d57,0x21b32,0x2193f)}
        report['card_y_words'] = list(struct.unpack_from('<12H',code,0x14379))
        report['injector_y_words'] = list(struct.unpack_from('<4H',code,0x14391))
        OUTPUT.mkdir(parents=True,exist_ok=True)
        (OUTPUT/'manifest.json').write_text(json.dumps(report,indent=2)+'\n')
        with (OUTPUT/'executable-evidence.txt').open('w') as out, contextlib.redirect_stdout(out):
            print('Absolute file offsets; data pointers map to file +0x200; SHA256',EXE_SHA256)
            for start,end in RANGES:
                print(f'\nFile [{start:#x},{end:#x})')
                disassemble(code,start,end,32,args.llvm_library)
        print(f'Original item evidence: {OUTPUT}')
    except (OSError,ValueError,struct.error,AttributeError) as error:
        parser.exit(1,f'Item inspection failed: {error}\n')

if __name__ == '__main__':
    main()
