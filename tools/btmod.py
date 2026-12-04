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
BIG_W, BIG_H, BIG_Y = 308, 264, 92
BIG_X = (164, 480)                           # connect, disconnect
SMALL_W, SMALL_H, SMALL_Y = 202, 108, 364
SMALL_X = (164, 374, 584)                    # prev, play/pause, next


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
    from PIL import Image, ImageDraw, ImageFilter
    big = kind in ('connect', 'disconnect')
    W, H = (BIG_W, BIG_H) if big else (SMALL_W, SMALL_H)
    S = 4
    w, h = W * S, H * S
    img = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    m = 3 * S                                                   # margin: buttons sit apart like the original cells
    # panel: vertical gradient, darker below the upper third
    panel = Image.new('RGBA', (w, h))
    pd = ImageDraw.Draw(panel)
    for y in range(h):
        t = y / h
        c = int(52 - 30 * t) if t < 0.38 else int(24 - 8 * (t - 0.38))
        pd.line([(0, y), (w, y)], fill=(c, c, c + 2, 255))
    mask = Image.new('L', (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([m, m, w - m, h - m], radius=6 * S, fill=255)
    img.paste(panel, (0, 0), mask)
    d.rounded_rectangle([m, m, w - m, h - m], radius=6 * S, outline=(70, 70, 74, 255), width=S)
    # glow along the bottom: red normally, blue when pressed
    glow = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    gc = (40, 130, 255) if pressed else (230, 30, 30)
    ImageDraw.Draw(glow).ellipse([w * 0.2, h - m - 14 * S, w * 0.8, h - m + 10 * S], fill=gc + (200,))
    glow = glow.filter(ImageFilter.GaussianBlur(9 * S))
    gm = Image.new('L', (w, h), 0)
    ImageDraw.Draw(gm).rounded_rectangle([m, m, w - m, h - m], radius=6 * S, fill=255)
    img.paste(Image.alpha_composite(img, glow), (0, 0), gm)
    # icon
    blue = (60, 160, 255, 255)
    col = blue if pressed else {'connect': (60, 200, 70, 255), 'disconnect': (225, 40, 40, 255)}.get(kind, (225, 225, 228, 255))
    ic = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    idr = ImageDraw.Draw(ic)
    cx, cy = w // 2, int(h * 0.46)
    if big:
        L, T, r = 78 * S, 20 * S, 29 * S                       # one chain link: stadium outline
        def link(dx, gap):
            box = [cx - L + dx, cy - r, cx + L * 0.25 + dx, cy + r]
            idr.rounded_rectangle(box, radius=r, outline=col, width=T)
            if gap:                                           # cut the inner end open
                idr.rectangle([box[2] - 30 * S, cy - 6 * S, box[2] + S, cy + 6 * S], fill=(0, 0, 0, 0))
        if kind == 'connect':
            link(-12 * S, False)
            box = [cx - L * 0.25 + 12 * S, cy - r, cx + L + 12 * S, cy + r]
            idr.rounded_rectangle(box, radius=r, outline=col, width=T)
        else:
            link(-30 * S, True)
            box = [cx - L * 0.25 + 30 * S, cy - r, cx + L + 30 * S, cy + r]
            idr.rounded_rectangle(box, radius=r, outline=col, width=T)
            idr.rectangle([box[0] - S, cy - 6 * S, box[0] + 30 * S, cy + 6 * S], fill=(0, 0, 0, 0))
            for a, b in (((-10, -66), (-3, -44)), ((12, -64), (5, -42)), ((-10, 66), (-3, 44)), ((12, 64), (5, 42))):
                idr.line([(cx + a[0] * S, cy + a[1] * S), (cx + b[0] * S, cy + b[1] * S)], fill=col, width=5 * S)
        ic = ic.rotate(35, resample=Image.BICUBIC, center=(cx, cy))
    else:
        s = 15 * S
        def tri(x0, pointing):                                # right- or left-pointing triangle, height 2s
            if pointing > 0:
                idr.polygon([(x0, cy - s), (x0 + 1.6 * s, cy), (x0, cy + s)], fill=col)
            else:
                idr.polygon([(x0 + 1.6 * s, cy - s), (x0, cy), (x0 + 1.6 * s, cy + s)], fill=col)
        bar = 5 * S
        if kind == 'play':
            tri(cx - 2.2 * s, 1)
            for bx in (cx + 0.1 * s, cx + 0.9 * s):
                idr.rectangle([bx, cy - s, bx + bar, cy + s], fill=col)
        elif kind == 'next':
            tri(cx - 2.2 * s, 1); tri(cx - 0.6 * s, 1)
            idr.rectangle([cx + 1.1 * s, cy - s, cx + 1.1 * s + bar, cy + s], fill=col)
        else:
            idr.rectangle([cx - 2.2 * s - bar * 0.2, cy - s, cx - 2.2 * s + bar * 0.8, cy + s], fill=col)
            tri(cx - 2.0 * s, -1); tri(cx - 0.4 * s, -1)
    shadow = ic.filter(ImageFilter.GaussianBlur(4 * S))
    sh = Image.new('RGBA', (w, h), (0, 0, 0, 0)); sh.putalpha(shadow.getchannel('A').point(lambda a: a // 2))
    img = Image.alpha_composite(img, sh)
    img = Image.alpha_composite(img, ic)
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
    o = ['/* Generated by tools/btmod.py - do not edit. The "one BT page" mod (docs/device.md section 12). */',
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
    scr = Image.new('RGBA', (800, 480), (18, 18, 20, 255))
    d = ImageDraw.Draw(scr)
    d.rectangle([0, 0, 800, 52], fill=(30, 30, 32, 255)); d.text((330, 20), 'title bar (car)', fill=(150, 150, 150, 255))
    d.rectangle([0, 52, 148, 480], fill=(28, 28, 30, 255)); d.text((30, 250), 'tabs (car)', fill=(150, 150, 150, 255))
    imgs = {(kind, pressed): img for _, kind, pressed, img in all_images()}
    for x, kind in zip(BIG_X, ('connect', 'disconnect')):
        scr.alpha_composite(imgs[(kind, 0)], (x, BIG_Y))
    for x, kind in zip(SMALL_X, ('prev', 'play', 'next')):
        scr.alpha_composite(imgs[(kind, 0)], (x, SMALL_Y))
    sheet = Image.new('RGBA', (800, 480 + 290), (40, 40, 46, 255))
    sheet.alpha_composite(scr, (0, 0))
    x = 8
    for kind in ('connect', 'disconnect'):
        im = imgs[(kind, 1)].resize((BIG_W // 2, BIG_H // 2), Image.LANCZOS); sheet.alpha_composite(im, (x, 490)); x += BIG_W // 2 + 8
    for kind in ('prev', 'play', 'next'):
        sheet.alpha_composite(imgs[(kind, 1)], (x if x + SMALL_W < 800 else 8, 490 if x + SMALL_W < 800 else 640))
        x = x + SMALL_W + 8 if x + SMALL_W < 800 else 8 + SMALL_W + 8
    ImageDraw.Draw(sheet).text((8, 752), 'pressed states', fill=(200, 200, 200, 255))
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
