"""Read data from SuperMeatBoy.exe by virtual address.

    python -I tools/peek.py <SuperMeatBoy.exe> <hex VA> [s|w|x N]
      s   = C string (default), w = UTF-16 string, x N = N bytes hex, d N = N dwords
"""
import struct, sys
d = open(sys.argv[1], 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec = struct.unpack_from('<H', d, pe + 6)[0]
optsz = struct.unpack_from('<H', d, pe + 20)[0]
base = struct.unpack_from('<I', d, pe + 24 + 28)[0]
secs = [struct.unpack_from('<8sIIII', d, pe + 24 + optsz + 40 * i) for i in range(nsec)]
def off(va):
    rva = va - base
    for name, vsz, vaddr, rsz, rptr in secs:
        if vaddr <= rva < vaddr + max(vsz, rsz):
            return rptr + rva - vaddr if rva - vaddr < rsz else None
va = int(sys.argv[2], 16); mode = sys.argv[3] if len(sys.argv) > 3 else 's'
o = off(va)
if o is None: sys.exit('VA %x not in file data (bss?)' % va)
if mode == 's': print(repr(d[o:d.index(b'\0', o)].decode('latin-1')))
elif mode == 'w':
    e = o
    while d[e:e+2] != b'\0\0': e += 2
    print(repr(d[o:e].decode('utf-16le')))
elif mode == 'x': print(d[o:o+int(sys.argv[4])].hex(' '))
elif mode == 'd': print([hex(x) for x in struct.unpack_from('<%dI' % int(sys.argv[4]), d, o)])
