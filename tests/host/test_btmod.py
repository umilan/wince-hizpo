"""Host test for tools/btmod.py: patch words, the committed btmod.h, and patching synthetic files (no car files needed)."""
import os, struct, subprocess, sys, tempfile, zlib
HERE = os.path.dirname(__file__)
sys.path.insert(0, os.path.join(HERE, '..', '..', 'tools'))
import btmod as m

fails = checks = 0
def check(ok, what):
    global fails, checks
    checks += 1
    if not ok: fails += 1; print('FAIL', what)

# encodings (cross-checked once with llvm-mc; kept here as literals)
check(m.mov(8, 264) == 0xE3A08F42 and m.mov(1, 480) == 0xE3A01E1E and m.orr(1, 2, 118) == 0xE3821076, 'mov/orr encodings')
check(m.CAVE[0] == 0xE59F3044 and m.CAVE[5] == 0xE59F1034 and m.CAVE[6] == 0xE5C12000, 'routine encodings')
check(m.ldr_pc(3, 0x36684, 0x366F8) == 0xE59F306C and m.ldr_pc(3, 0x366C0, 0x366F8) == 0xE59F3030, 'colour loads')
b = [w for off, a, w, _ in m.PATCHES if off == m.file_off(0x35480)][0]
check(0x35480 + 8 + ((b & 0xFFFFFF) << 2) == m.CAVE_VA, 'bl lands on the routine')
br = m.CAVE[18]
off = br & 0xFFFFFF
off -= 1 << 24 if off & 0x800000 else 0
check(br >> 24 == 0xEA and m.CAVE_VA + 72 + 8 + off * 4 == 0x39F50, 'routine ends in b 0x39f50')
for k, w in enumerate(m.CAVE[:19]):                      # every ldr pc-relative reaches a literal of the routine
    if w & 0xFFFF0000 in (0xE59F0000, 0xE59F1000 & 0xFFFF0000, 0xE59F3000 & 0xFFFF0000) and (w >> 16) == 0xE59F:
        check(m.CAVE_VA + 76 <= m.CAVE_VA + 4 * k + 8 + (w & 0xFFF) < m.CAVE_VA + 100, 'ldr %d literal' % k)
check(m.CAVE_END - 0x10000 - 0x1000 == m.TEXT_VSIZE_NEW, 'routine + strings inside the new .text size')
strs = [w for o, a, w, what in m.PATCHES if 'format pointer' in what]
check(len(strs) == 2 and strs[0] == strs[1] == m.CAVE_VA + 100, 'two format pointers to the one "%s"')
check(all(t[1] + t[3] < u[1] for t, u in zip(m.TAB_RECTS, m.TAB_RECTS[1:])) and m.TAB_RECTS[-1][1] + m.TAB_RECTS[-1][3] <= 480
      and m.TAB_RECTS[0][1] >= 72 and all(r[0] + r[2] < min(m.SMALL_X[0], m.TOGGLE[0], m.INFO_BOX[0]) for r in m.TAB_RECTS), 'tabs fit')
check(m.TEXT_VSIZE_NEW <= 0x1A0A00, 'new .text size within its raw data')
check(len({o for o, *_ in m.PATCHES}) == len(m.PATCHES), 'no spot patched twice')
# both layouts fit the screen, below the tap-dead top strip, and don't overlap
check(m.BIG_Y >= 72 and m.BIG_Y + m.BIG_H <= m.SMALL_Y and m.SMALL_Y + m.SMALL_H <= 480, 'rows fit vertically')
check(m.BIG_X[1] == m.TOGGLE[0] and m.BIG_X[0] == m.BIG_X[1] + m.BIG_W and m.BIG_X[0] + m.BIG_W == m.TOGGLE[0] + m.TOGGLE[2]
      and m.BIG_Y == m.TOGGLE[1] and m.BIG_H == m.TOGGLE[3], 'tap areas cover the pill halves')
check(m.INFO_BOX[0] + m.INFO_BOX[2] <= 800 and m.INFO_BOX[1] + m.INFO_BOX[3] <= m.TOGGLE[1], 'header above the pill')
check(all(m.SMALL_X[k] + m.SMALL_W <= m.SMALL_X[k + 1] for k in range(2)) and m.SMALL_X[2] + m.SMALL_W <= 800, 'small buttons fit')

# the committed header matches the tool (the art bytes depend on the Pillow version and the font: skip elsewhere)
import PIL
hdr = open(os.path.join(HERE, '..', '..', 'apps', 'ceprobe', 'btmod.h')).readline()
if 'Pillow %s ' % PIL.__version__ not in hdr or not os.path.exists(m.FONT):
    print('btmod: header check skipped (made with another Pillow or without the font)')
else:
  with tempfile.TemporaryDirectory() as t:
    h = os.path.join(t, 'btmod.h')
    subprocess.run([sys.executable, os.path.join(HERE, '..', '..', 'tools', 'btmod.py'), '--header', h], check=True, capture_output=True)
    check(open(h).read() == open(os.path.join(HERE, '..', '..', 'apps', 'ceprobe', 'btmod.h')).read(), 'apps/ceprobe/btmod.h is up to date')

# synthetic exe: the known words at every spot -> apply -> every word changed, nothing else
pe = 0x80
d = bytearray(0x1A0E00)
struct.pack_into('<I', d, 0x3C, pe); struct.pack_into('<H', d, pe + 20, 0xE0)
struct.pack_into('<I', d, pe + 24 + 0xE0 + 8, m.TEXT_VSIZE_OLD)
d = bytearray(0x2B6000); struct.pack_into('<I', d, 0x3C, pe); struct.pack_into('<H', d, pe + 20, 0xE0)
struct.pack_into('<I', d, pe + 24 + 0xE0 + 8, m.TEXT_VSIZE_OLD)
for o, a, w, _ in m.PATCHES: struct.pack_into('<I', d, o, a)
orig = bytes(d)
out = m.apply_exe(bytearray(d), force=True)
check(all(struct.unpack_from('<I', out, o)[0] == w for o, a, w, _ in m.PATCHES), 'all words written')
check(sum(x != y for x, y in zip(orig, out)) <= 4 * (len(m.PATCHES) + 1), 'only the patch spots change')
bad = bytearray(orig); bad[m.file_off(0x38264)] ^= 1
try: m.apply_exe(bad, force=True); check(False, 'changed exe refused')
except SystemExit: check(True, '')

# synthetic pack with the expected entries
p = bytearray(m.PACK_SIZE)
struct.pack_into('<IIII', p, 0, 0, 0xFFFFFFFF, m.PACK_COUNT, ~m.PACK_COUNT & 0xFFFFFFFF)
for i, (w, hh, off, sz) in m.IMAGE_ORIG.items():
    struct.pack_into('<HHHHII', p, 16 + i * 16, w, w ^ 0xFFFF, hh, hh ^ 0xFFFF, off, sz | 0xB4 << 24)
q = m.apply_pack(bytearray(p))
for i, kind, pressed in m.IMAGES:
    w, nw, hh, nh, off, sz = struct.unpack_from('<HHHHII', q, 16 + i * 16)
    raw = zlib.decompress(q[off:off + (sz & 0xFFFFFF)])
    check(sz >> 24 == 0xB4 and nw == w ^ 0xFFFF and nh == hh ^ 0xFFFF and len(raw) == w * hh * 4, 'image #%d decodes' % i)
check(len(q) == m.PACK_SIZE + sum(struct.unpack_from('<I', q, 16 + i * 16 + 12)[0] & 0xFFFFFF for i in m.IMAGE_ORIG), 'art appended at the end')
print('btmod: %d checks, %d failed' % (checks, fails))
sys.exit(1 if fails else 0)
