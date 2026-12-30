"""Checks that a .3dsx can be loaded: an absolute address in it has 28 bits (the top 4 say its kind).
gcc may fold  array - 0x80000000  into one address, which has more: Azahar then says "Generic load error"."""
import struct
import sys


def bad(path):
    d = open(path, 'rb').read()
    if d[:4] != b'3DSX':
        return ['not a 3dsx']
    h = struct.unpack_from('<HHIIIIII', d, 4)
    seg = [h[4], h[5], h[6] - h[7]]
    counts = [struct.unpack_from('<2I', d, h[0] + i * h[1]) for i in range(3)]
    p, start, out = h[0] + 3 * h[1], [], []
    for s in seg:
        start.append(p)
        p += s
    for i in range(3):
        for kind in range(2):
            pos = 0
            for _ in range(counts[i][kind]):
                skip, n = struct.unpack_from('<HH', d, p)
                p += 4
                pos += skip
                for _ in range(n):
                    if pos * 4 >= seg[i]:
                        break
                    v = struct.unpack_from('<I', d, start[i] + pos * 4)[0]
                    if v >> 28 > kind:
                        out.append('segment %d +%X: %08X' % (i, pos * 4, v))
                    pos += 1
    return out


found = bad(sys.argv[1])
if found:
    print('The .3dsx has addresses the loader cannot take:')
    print('\n'.join('  ' + x for x in found))
    sys.exit(1)
print('The .3dsx is all right.')
