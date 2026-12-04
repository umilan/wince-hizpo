"""Round-trip check for tools/osdpack.py on tiny synthetic TgaOsd.bin / MtkStore.bin packs."""
import os, struct, subprocess, sys, tempfile, zlib

def png_pixels(path):
    d = open(path, 'rb').read()
    w, h = struct.unpack('>II', d[16:24])
    p, idat = 8, b''
    while p < len(d):
        n = struct.unpack('>I', d[p:p+4])[0]
        if d[p+4:p+8] == b'IDAT': idat += d[p+8:p+8+n]
        p += 12 + n
    raw = zlib.decompress(idat)
    return w, h, [raw[y*(w*4+1)+1:(y+1)*(w*4+1)] for y in range(h)]

t = tempfile.mkdtemp()
a = zlib.compress(bytes([10, 20, 30, 255]) * 6)                                          # 3x2 B,G,R,A
b = zlib.compress(struct.pack('<HH', 3, 3) + struct.pack('<HH', 1, 2) + bytes([255, 200, 100, 50]))  # sparse
ent = lambda off, n, typ: struct.pack('<HHHHII', 3, 0xFFFC, 2, 0xFFFD, off, n | typ << 24)
open(t + '/TgaOsd.bin', 'wb').write(struct.pack('<IIII', 0, 0xFFFFFFFF, 2, 0xFFFFFFFD) + ent(48, len(a), 0xB4) + ent(48 + len(a), len(b), 0xB8) + a + b)
c = zlib.compress(b'\x00\xf8' * 800 * 480)
open(t + '/MtkStore.bin', 'wb').write(b'LOGO' + struct.pack('<IIII', 0, 20, 20 + len(c), 20 + len(c)) + c)
tool = os.path.join(os.path.dirname(__file__), '..', '..', 'tools', 'osdpack.py')
for f in ('TgaOsd.bin', 'MtkStore.bin'):
    subprocess.run([sys.executable, tool, t + '/' + f, t + '/' + f + '.out'], check=True, stdout=subprocess.DEVNULL)
_, _, r = png_pixels(t + '/TgaOsd.bin.out/0000_3x2.png'); assert r[0][:4] == bytes([30, 20, 10, 255]), r
_, _, r = png_pixels(t + '/TgaOsd.bin.out/0001_3x2.png'); assert r[0] == bytes(12) and r[1][4:8] == bytes([200, 100, 50, 255]), r
w, h, r = png_pixels(t + '/MtkStore.bin.out/logo_000_800x480.png'); assert (w, h) == (800, 480) and r[5][:4] == bytes([255, 0, 0, 255])
print('osdpack: 3 checks, 0 failed')
