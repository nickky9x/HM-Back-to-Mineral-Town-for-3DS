#!/usr/bin/env python3
"""The pictures of Back to Mineral Town: the new items' and the cursed, blessed and mythic tools'. They are the
game's own pictures changed, so the repository only has the difference (mod_art.patch), of no use without the
player's own disc: like any ROM hack's patch.

usage: python tools/mod_art.py EXTRACT_DIR OUT_DIR              -> item_art.h, tool_art.h   (run by build.py)
       python tools/mod_art.py --make EXTRACT_DIR item_art.h tools.dat                      -> mod_art.patch
"""
import hashlib, os, struct, sys, zlib

PATCH = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'mod_art.patch')
MAGIC = b'BTMTART1'
PICTURES = 0x3C19000            # in A_FILE.BIN: the items' own pictures, a sector each


def change(data, extract):
    """data <-> its difference from the disc's pictures"""
    with open(os.path.join(extract, 'A_FILE.BIN'), 'rb') as f:
        f.seek(PICTURES)
        base = f.read(len(data))
    if len(base) != len(data):
        sys.exit('mod_art: A_FILE.BIN is too short')
    return bytes(a ^ b for a, b in zip(data, base))


def make(extract, header, tools):
    with open(header, 'rb') as f:
        a = f.read().replace(b'\r\n', b'\n')
    with open(tools, 'rb') as f:
        b = f.read()
    whole = struct.pack('<I', len(a)) + a + b
    with open(PATCH, 'wb') as f:
        f.write(MAGIC + hashlib.sha256(whole).digest() + change(zlib.compress(whole, 9), extract))
    print('made %s: %d bytes' % (PATCH, os.path.getsize(PATCH)))


def write(path, text):
    """only when it changes: what includes it is not compiled again for nothing"""
    if os.path.exists(path):
        with open(path, 'rb') as f:
            if f.read() == text:
                return
    with open(path, 'wb') as f:
        f.write(text)


def main():
    if sys.argv[1:2] == ['--make']:
        return make(*sys.argv[2:5])
    extract, out = sys.argv[1:3]
    with open(PATCH, 'rb') as f:
        patch = f.read()
    try:
        whole = zlib.decompress(change(patch[40:], extract))
    except zlib.error:
        whole = b''
    if patch[:8] != MAGIC or hashlib.sha256(whole).digest() != patch[8:40]:
        sys.exit('mod_art: these are not the files of the USA disc (extract/A_FILE.BIN)')
    n, = struct.unpack_from('<I', whole)
    tools = whole[4 + n:]
    os.makedirs(out, exist_ok=True)
    write(os.path.join(out, 'item_art.h'), whole[4:4 + n])
    half = struct.unpack('<%dH' % (len(tools) // 2), tools)
    rows = ',\n'.join('    ' + ','.join(map(str, half[i:i + 32])) for i in range(0, len(half), 32))
    write(os.path.join(out, 'tool_art.h'), ('/* made by tools/mod_art.py from your disc: the tools\' own colours and pictures (curse.c) */\n'
                                            'static const uint16_t TOOL_ART[] = {\n%s\n};\n' % rows).encode())


if __name__ == '__main__':
    main()
