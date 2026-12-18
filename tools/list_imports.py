"""Lists what a .prx imports and exports (library, NID, name if the SDK knows it)."""
import struct, sys
def main(path):
    d = open(path, 'rb').read()
    shoff, = struct.unpack_from('<I', d, 32); n, sx = struct.unpack_from('<HH', d, 48)
    sh = [struct.unpack_from('<10I', d, shoff + 40 * i) for i in range(n)]
    names = sh[sx][4]
    sec = {d[names + s[0]:d.index(b'\0', names + s[0])].decode(): s for s in sh}
    def at(v):
        for s in sh:
            if s[3] <= v < s[3] + s[5] and s[1] == 1 and s[5]: return s[4] + v - s[3]
    s = sec['.lib.stub']; o = s[4]
    while o < s[4] + s[5]:
        name, ver, attr, ln, nv, nf, nids, stubs = struct.unpack_from('<IHHBBHII', d, o)
        p = at(name); lib = d[p:d.index(b'\0', p)].decode()
        for i in range(nf): print(lib, '0x%08X' % struct.unpack_from('<I', d, at(nids) + 4 * i)[0])
        o += ln * 4
main(sys.argv[1])
