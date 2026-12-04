#!/usr/bin/env python3
"""The "one BT page" mod for the car app (MTK_v1.exe + TgaOsd.bin copies): single source for the patch list and the art.

    python3 tools/btmod.py --header apps/ceprobe/btmod.h     # regenerate the C table + images CE Probe applies on the unit
    python3 tools/btmod.py --preview out.png                 # picture of the new page layout (no car art)
    python3 tools/btmod.py --apply MTK_v1.exe TgaOsd.bin OUTDIR   # same result on a computer (copies, never the originals)

What it does (docs/device.md section 12, "Bluetooth pages"):
- BT music tab (page 4) becomes the one page: two big buttons, connect and disconnect, over a big prev / play / next row.
  The pairing buttons are shown there by a 9-word routine placed in the 228 unused bytes after .text (VirtualSize grows
  to cover it), called from the page-4 branch of the page switcher (VA 0x35324).
- The pairing tab (page 0) keeps the phone picture and the Dev / PIN box, without the two buttons.
- BT always opens on page 4 (also with no phone), and a tab is no longer forced to pairing when no phone is connected.
- No music picture (the guitar).
- The ten button pictures are replaced in the TgaOsd.bin copy (same image numbers, new size, data appended at the end),
  so the exe keeps its image ids. The pictures are drawn here, not taken from the car.
"""
import argparse
import hashlib
import struct
import sys
import zlib

TEXT_VA, TEXT_FILE = 0x11000, 0x400          # .text: VA 0x11000 = file 0x400 (image base 0x10000, RVA 0x1000)
SECT0_VSIZE_OFF = None                       # found from the PE header at run time (see apply_exe)
KNOWN_EXE_SHA = '1db33fbb4db792b9d98cb16f798b251c771eda7afc20f6ddbed70ba55b5c5748'
PACK_SIZE, PACK_COUNT = 31120225, 5104

CAVE_VA = 0x1B1920                           # unused bytes after .text's VirtualSize (0x1a091c) inside its raw data
TEXT_VSIZE_OLD, TEXT_VSIZE_NEW = 0x1A091C, 0x1A0944
CONNECT_OBJ, DISCONNECT_OBJ = 0x5AFC30, 0x5AFB88

# layout (screen pixels)
# (owner's minimal mockup: tabs end at ~165, gaps 7 px; every value fits one ARM instruction)
BIG_W, BIG_H, BIG_Y = 308, 206, 74
BIG_X = (170, 484)                           # connect, disconnect
SMALL_W, SMALL_H, SMALL_Y = 202, 186, 288
SMALL_X = (170, 379, 588)                    # prev, play/pause, next
FONT = '/usr/share/fonts/opentype/inter/Inter-Bold.otf'   # Inter (SIL OFL); labels only
LABEL = {'connect': 'PAIR', 'disconnect': 'UNPAIR', 'prev': 'PREV', 'play': 'PLAY', 'next': 'NEXT'}


def arm_imm(v):
    for rot in range(16):
        x = ((v << (2 * rot)) | (v >> (32 - 2 * rot))) & 0xFFFFFFFF if rot else v
        if x < 256:
            return (rot << 8) | x
    raise ValueError('%d is not an ARM immediate' % v)


def mov(rd, v): return 0xE3A00000 | rd << 12 | arm_imm(v)
def orr(rd, rn, v): return 0xE3800000 | rn << 16 | rd << 12 | arm_imm(v)
def bl(at, to): return 0xEB000000 | (((to - at - 8) >> 2) & 0xFFFFFF)
def ldr_pc(rd, at, lit): return 0xE59F0000 | rd << 12 | (lit - at - 8)
def strb(rd, rn): return 0xE5C00000 | rn << 16 | rd << 12


def file_off(va): return va - TEXT_VA + TEXT_FILE


# (VA, original word, new word, what)
PATCHES = [
    (0x38264, 0xE385304B, mov(3, 0), 'music picture id 2891 -> 0 (no guitar)'),
    (0x393BC, 0xE3A00000, mov(0, 4), 'BT opens on page 4 (music) instead of 0 (pairing)'),
    (0x35200, 0x03A04000, 0x01A04004, 'page switch: no phone no longer forces page 0 (moveq r4,#0 -> moveq r4,r4)'),
    (0x3544C, 0xE3A09001, mov(9, 0), 'page 0: connect button not shown'),
    (0x3545C, 0xE3A0A001, mov(10, 0), 'page 0: disconnect button not shown'),
    (0x35324, 0xE2850E39, bl(0x35324, CAVE_VA), 'page 4: call the routine that shows connect + disconnect'),
    # pairing buttons -> big buttons (r8 = shared height, set once)
    (0x37358, 0xE3A08048, mov(8, BIG_H), 'connect/disconnect height 72 -> %d' % BIG_H),
    (0x37360, 0xE3A03090, mov(3, BIG_W), 'connect width'),
    (0x37364, 0xE38A2041, mov(2, BIG_Y), 'connect y'),
    (0x37368, 0xE38A10C1, mov(1, BIG_X[0]), 'connect x'),
    (0x373A4, 0xE3A03090, mov(3, BIG_W), 'disconnect width'),
    (0x373A8, 0xE38A2041, mov(2, BIG_Y), 'disconnect y'),
    (0x373AC, 0xE38B1059, mov(1, BIG_X[1]), 'disconnect x'),
    # music buttons (r7 = shared height; r2 = 256 / 512 before the play / next x)
    (0x38298, 0xE3A07045, mov(7, SMALL_H), 'prev/play/next height 69 -> %d' % SMALL_H),
    (0x3829C, 0xE3A030A0, mov(3, SMALL_W), 'prev width'),
    (0x382A0, 0xE3A02F5E, mov(2, SMALL_Y), 'prev y'),
    (0x382A4, 0xE3A010CC, mov(1, SMALL_X[0]), 'prev x'),
    (0x382C8, 0xE3821082, orr(1, 2, SMALL_X[1] - 256), 'play x (r2 = 256)'),
    (0x382DC, 0xE3A030A0, mov(3, SMALL_W), 'play width'),
    (0x382E0, 0xE3A02F5E, mov(2, SMALL_Y), 'play y'),
    (0x38304, 0xE3821037, orr(1, 2, SMALL_X[2] - 512), 'next x (r2 = 512)'),
    (0x38314, 0xE3A030A0, mov(3, SMALL_W), 'next width'),
    (0x38318, 0xE3A02F5E, mov(2, SMALL_Y), 'next y'),
]
C = CAVE_VA
CAVE = [ldr_pc(3, C, C + 28), mov(2, 1), strb(2, 3), ldr_pc(3, C + 12, C + 32), strb(2, 3),
        0xE2850E39,          # add r0, r5, #912 (the instruction the bl replaced)
        0xE1A0F00E,          # mov pc, lr
        CONNECT_OBJ, DISCONNECT_OBJ]
for k, w in enumerate(CAVE):
    PATCHES.append((C + 4 * k, 0, w, 'routine word %d' % k))

# image number in TgaOsd.bin -> (picture kind, original w, h)
IMAGES = [(2834, 'connect', 1), (2835, 'connect', 0), (2836, 'disconnect', 1), (2837, 'disconnect', 0),
          (2881, 'play', 1), (2882, 'play', 0), (2883, 'next', 1), (2884, 'next', 0), (2885, 'prev', 1), (2886, 'prev', 0)]
IMAGE_ORIG = {2834: (144, 72, 16822384, 8180), 2835: (144, 72, 16830564, 7512), 2836: (144, 72, 16838076, 8482),
              2837: (144, 72, 16846560, 7143), 2881: (160, 69, 17298492, 7909), 2882: (160, 69, 17306404, 7354),
              2883: (160, 69, 17313760, 8716), 2884: (160, 69, 17322476, 8051), 2885: (160, 69, 17330528, 9027),
              2886: (160, 69, 17339556, 8126)}


# ---------------------------------------------------------------- art (drawn here; style follows the car's buttons)
def draw_button(kind, pressed):
    """Minimal style: flat dark tile, white line icon, bold label (the owner's mockup)."""
    from PIL import Image, ImageDraw, ImageFont
    big = kind in ('connect', 'disconnect')
    W, H = (BIG_W, BIG_H) if big else (SMALL_W, SMALL_H)
    S = 4
    w, h = W * S, H * S
    tile = Image.new('RGBA', (w, h))
    td = ImageDraw.Draw(tile)
    top = bot = 44 if pressed else 27                      # flat #1b1b1b; pressed lighter, like the selected tab
    for y in range(h):
        c = int(top + (bot - top) * y / h)
        td.line([(0, y), (w, y)], fill=(c, c, c, 255))
    mask = Image.new('L', (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], radius=9 * S, fill=255)
    img = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    img.paste(tile, (0, 0), mask)
    d = ImageDraw.Draw(img)
    white = (255, 255, 255, 255)
    lw = 4 * S                                               # stroke width
    cx, cy = w // 2, int(h * (0.42 if big else 0.41))

    def seg(p, q):                                           # line with round caps
        d.line([p, q], fill=white, width=lw)
        for x, y in (p, q):
            d.ellipse([x - lw / 2, y - lw / 2, x + lw / 2, y + lw / 2], fill=white)

    def poly(pts):                                           # closed outline with round joins
        for k in range(len(pts)):
            seg(pts[k], pts[(k + 1) % len(pts)])

    def link(broken):
        r, half = 9 * S, 22 * S                              # two half-pills facing each other + middle bar
        for sgn in (-1, 1):
            x0 = cx + sgn * (half - r)
            box = [x0 - r, cy - r, x0 + r, cy + r]
            d.arc(box, 90 if sgn < 0 else 270, 270 if sgn < 0 else 90, fill=white, width=lw)
            inner = cx + sgn * 5 * S
            seg((x0, cy - r + lw / 2 - S / 2), (inner, cy - r + lw / 2 - S / 2))
            seg((x0, cy + r - lw / 2 + S / 2), (inner, cy + r - lw / 2 + S / 2))
        seg((cx - 9 * S, cy), (cx + 9 * S, cy))
        if broken:                                           # slash with a dark gap around it
            a, b = (cx - 17 * S, cy - 17 * S), (cx + 17 * S, cy + 17 * S)
            g = Image.new('L', (w, h), 0)
            ImageDraw.Draw(g).line([a, b], fill=255, width=lw * 3)
            img.paste(tile, (0, 0), Image.composite(g, Image.new('L', (w, h), 0), mask))
            seg(a, b)

    s = 14 * S                                               # media icons: half height
    if kind == 'connect':
        link(False)
    elif kind == 'disconnect':
        link(True)
    elif kind == 'play':
        poly([(cx - 11 * S, cy - s), (cx + 14 * S, cy), (cx - 11 * S, cy + s)])
    elif kind == 'next':
        poly([(cx - 12 * S, cy - s), (cx + 8 * S, cy), (cx - 12 * S, cy + s)])
        seg((cx + 12 * S, cy - s), (cx + 12 * S, cy + s))
    else:
        poly([(cx + 12 * S, cy - s), (cx - 8 * S, cy), (cx + 12 * S, cy + s)])
        seg((cx - 12 * S, cy - s), (cx - 12 * S, cy + s))
    import os
    font = ImageFont.truetype(FONT, 20 * S) if os.path.exists(FONT) else ImageFont.load_default(20 * S)
    text = LABEL[kind]
    tb = d.textbbox((0, 0), text, font=font)
    ty = cy + (30 if big else 28) * S
    d.text((cx - (tb[2] - tb[0]) / 2 - tb[0], ty), text, font=font, fill=white)
    return img.resize((W, H), Image.LANCZOS)


def pack_image(img):
    """TgaOsd.bin type 0xB4: zlib of w*h pixels B,G,R,A."""
    r, g, b, a = img.split()
    from PIL import Image
    raw = Image.merge('RGBA', (b, g, r, a)).tobytes()
    return zlib.compress(raw, 9)


def all_images():
    return [(i, kind, pressed, draw_button(kind, pressed)) for i, kind, pressed in IMAGES]


# ---------------------------------------------------------------- outputs
def write_header(path):
    imgs = all_images()
    import PIL
    o = ['/* Generated by tools/btmod.py with Pillow %s - do not edit. The "one BT page" mod (docs/device.md section 12). */' % PIL.__version__,
         '#define BTMOD_NPATCH %d' % len(PATCHES),
         'static const struct { DWORD off, orig, mod; } g_btpatch[BTMOD_NPATCH] = {']
    for va, a, b, what in PATCHES:
        o.append('    { 0x%06xu, 0x%08xu, 0x%08xu },   /* VA 0x%x: %s */' % (file_off(va), a, b, va, what))
    o.append('};')
    o.append('#define BTMOD_TEXT_VSIZE_OLD 0x%xu' % TEXT_VSIZE_OLD)
    o.append('#define BTMOD_TEXT_VSIZE_NEW 0x%xu' % TEXT_VSIZE_NEW)
    o.append('#define BTMOD_PACK_SIZE %du' % PACK_SIZE)
    o.append('#define BTMOD_PACK_COUNT %du' % PACK_COUNT)
    o.append('#define BTMOD_NIMG %d' % len(imgs))
    blobs = []
    o.append('static const struct { WORD id, w, h, ow, oh; DWORD ooff, osize, size; const BYTE *data; } g_btimg[BTMOD_NIMG] = {')
    for k, (i, kind, pressed, img) in enumerate(imgs):
        z = pack_image(img)
        blobs.append(z)
        ow, oh, ooff, osz = IMAGE_ORIG[i]
        o.append('    { %d, %d, %d, %d, %d, %du, %du, %du, g_btimg%d },   /* %s%s */' %
                 (i, img.width, img.height, ow, oh, ooff, osz, len(z), k, kind, ' pressed' if pressed else ''))
    o.append('};')
    body = []
    for k, z in enumerate(blobs):
        body.append('static const BYTE g_btimg%d[%d] = {' % (k, len(z)))
        for p in range(0, len(z), 24):
            body.append('    ' + ','.join(str(x) for x in z[p:p + 24]) + ',')
        body.append('};')
    total = sum(len(z) for z in blobs)
    o.insert(1, '#define BTMOD_ART_BYTES %du   /* appended to the TgaOsd.bin copy */' % total)
    open(path, 'w').write('\n'.join(o[:1] + body + o[1:]) + '\n')
    print('wrote %s: %d patches, %d images, %d bytes of art' % (path, len(PATCHES), len(blobs), total))


def preview(path):
    from PIL import Image, ImageDraw
    scr = Image.new('RGBA', (800, 480), (0, 0, 0, 255))
    d = ImageDraw.Draw(scr)
    d.text((330, 25), 'title bar (car, unchanged)', fill=(110, 110, 110, 255))
    d.text((30, 260), 'tabs (car,', fill=(110, 110, 110, 255)); d.text((30, 274), 'unchanged)', fill=(110, 110, 110, 255))
    imgs = {(kind, pressed): img for _, kind, pressed, img in all_images()}
    sheet = Image.new('RGBA', (800, 2 * 480 + 10), (60, 60, 66, 255))
    for row, pressed in enumerate((0, 1)):
        s = scr.copy()
        for x, kind in zip(BIG_X, ('connect', 'disconnect')):
            s.alpha_composite(imgs[(kind, pressed)], (x, BIG_Y))
        for x, kind in zip(SMALL_X, ('prev', 'play', 'next')):
            s.alpha_composite(imgs[(kind, pressed)], (x, SMALL_Y))
        if pressed:
            ImageDraw.Draw(s).text((20, 440), 'all buttons\npressed', fill=(160, 160, 160, 255))
        sheet.alpha_composite(s, (0, row * 490))
    sheet.convert('RGB').save(path)
    print('wrote', path)


def apply_exe(d, force=False):
    if hashlib.sha256(d).hexdigest() != KNOWN_EXE_SHA and not force:
        raise SystemExit('not the known MTK_v1.exe build; refusing without --force')
    pe = struct.unpack_from('<I', d, 0x3C)[0]
    sect = pe + 24 + struct.unpack_from('<H', d, pe + 20)[0]
    if struct.unpack_from('<I', d, sect + 8)[0] != TEXT_VSIZE_OLD:
        raise SystemExit('unexpected .text size; refusing')
    for va, a, b, what in PATCHES:
        cur = struct.unpack_from('<I', d, file_off(va))[0]
        if cur != a:
            raise SystemExit('unexpected word %08x at VA 0x%x (%s); refusing' % (cur, va, what))
    for va, a, b, what in PATCHES:
        struct.pack_into('<I', d, file_off(va), b)
    struct.pack_into('<I', d, sect + 8, TEXT_VSIZE_NEW)
    return d


def apply_pack(p):
    if len(p) != PACK_SIZE or struct.unpack_from('<I', p, 8)[0] != PACK_COUNT:
        raise SystemExit('not the known TgaOsd.bin (size %d); refusing' % len(p))
    for i, kind, pressed, img in all_images():
        z = pack_image(img)
        e = 16 + i * 16
        w, nw, h, nh, off, sz = struct.unpack_from('<HHHHII', p, e)
        ow, oh, ooff, osz = IMAGE_ORIG[i]
        if (w, h, off, sz & 0xFFFFFF) != (ow, oh, ooff, osz):
            raise SystemExit('image #%d is not the expected one; refusing' % i)
        struct.pack_into('<HHHHII', p, e, img.width, img.width ^ 0xFFFF, img.height, img.height ^ 0xFFFF,
                         len(p), len(z) | 0xB4 << 24)
        p += z
    return p


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--header')
    ap.add_argument('--preview')
    ap.add_argument('--apply', nargs=3, metavar=('EXE', 'PACK', 'OUTDIR'))
    ap.add_argument('--force', action='store_true')
    a = ap.parse_args()
    if a.header:
        write_header(a.header)
    if a.preview:
        preview(a.preview)
    if a.apply:
        import os
        exe = apply_exe(bytearray(open(a.apply[0], 'rb').read()), a.force)
        pack = apply_pack(bytearray(open(a.apply[1], 'rb').read()))
        os.makedirs(a.apply[2], exist_ok=True)
        for name, data in (('MTK_v1.exe', exe), ('TgaOsd.bin', pack)):
            out = os.path.join(a.apply[2], name)
            open(out, 'wb').write(data)
            print('wrote %s (crc32 %08x, %d bytes)' % (out, zlib.crc32(data), len(data)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
