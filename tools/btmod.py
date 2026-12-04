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
TEXT_VSIZE_OLD = 0x1A091C                    # .text VirtualSize; the new one covers the routine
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


# title line: the pairing info box (Dev / PIN), moved into the title bar, frame dropped, both texts on one line
TITLE_BOX = (160, 0, 480, 53)                # x, y, w, h (screen); its texts are drawn relative to it
TITLE_SIZE, TITLE_Y = 24, 13                 # the car's text size (its 32 = "Dev: BT0045" 148 px wide) and top
TITLE_X = (70, 288)                          # "BLUETOOTH   |   <name>", "   |   PIN: <pin>" (estimated widths 219 + 121)
# tabs: rectangle table (x, y, w, h per tab, in screen order pairing, keypad, contacts, call log, music)
TAB_RECTS_FILE = 0x2B51D8                    # VA 0x2c63d8 in .data (r9 + 588 in the screen builder 0x371d0)
TAB_RECTS_OLD = [(0, 53, 156, 85), (0, 138, 156, 84), (0, 222, 156, 87), (0, 309, 156, 85), (0, 394, 156, 86)]
TAB_RECTS = [(8, 74, 154, 75), (8, 156, 154, 74), (8, 237, 154, 75), (8, 319, 154, 74), (8, 400, 154, 74)]
TAB_NAMES = ('PAIRING', 'KEYPAD', 'CONTACTS', 'CALLS', 'MUSIC')
STATUS_OBJ, INFO_OBJ, PAGE_VAR = 0x5AFE70, 0x5AFCD8, 0x5B0450

# (file offset, original word, new word, what)
PATCHES = [(file_off(va), a, b, 'VA 0x%x: %s' % (va, w)) for va, a, b, w in [
    (0x38264, 0xE385304B, mov(3, 0), 'music picture id 2891 -> 0 (no guitar)'),
    (0x393BC, 0xE3A00000, mov(0, 4), 'BT opens on page 4 (music) instead of 0 (pairing)'),
    (0x35200, 0x03A04000, 0x01A04004, 'page switch: no phone no longer forces page 0 (moveq r4,#0 -> moveq r4,r4)'),
    (0x35480, 0xEB0012B2, bl(0x35480, CAVE_VA), 'after every page switch: the visibility routine (it ends in b 0x39f50)'),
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
    # info box -> title line
    (0x373E8, 0xE3A01F72, mov(1, TITLE_BOX[0]), 'info box x 456'),
    (0x373E4, 0xE3A0207E, mov(2, TITLE_BOX[1]), 'info box y 126'),
    (0x373E0, 0xE38A3011, mov(3, TITLE_BOX[2]), 'info box width 273'),
    (0x373D0, 0xE3A040AC, mov(4, TITLE_BOX[3]), 'info box height 172'),
    (0x3663C, 0xE3830017, mov(0, 0), 'info box: no frame picture (id 2839 -> 0)'),
    (0x36680, 0xE3A09020, mov(9, TITLE_SIZE), 'info texts: size 32'),
    (0x3668C, 0xE3A01028, mov(1, TITLE_X[0] - 0), 'text 1 x'),
    (0x36688, 0xE3A0202D, mov(2, TITLE_Y), 'text 1 y'),
    (0x366C8, 0xE3A01028, mov(1, TITLE_X[1]), 'text 2 x'),
    (0x366C4, 0xE3A0205F, mov(2, TITLE_Y), 'text 2 y'),
]]
# the routine and its strings, in the unused bytes after .text (zero in the original)
C = CAVE_VA
LIT = C + 68
CAVE = [ldr_pc(3, C, LIT),                   # r3 = &page variable
        0xE5933004,                          # ldr r3, [r3, #4]     current page
        0xE3530004,                          # cmp r3, #4
        0x03A02001, 0x13A02000,              # r2 = (page == 4)
        ldr_pc(1, C + 20, LIT + 4), strb(2, 1),   # connect visible on the music page only
        ldr_pc(1, C + 28, LIT + 8), strb(2, 1),   # disconnect too
        0xE3530000, 0x03A02001,              # cmp r3, #0; moveq r2, #1   -> r2 = (page == 0 || page == 4)
        ldr_pc(1, C + 44, LIT + 12), strb(2, 1),  # title line (info box) on pairing + music
        0xE2222001,                          # eor r2, r2, #1
        ldr_pc(1, C + 56, LIT + 16), strb(2, 1),  # the car's status title everywhere else
        0xEA000000 | (((0x39F50 - (C + 64) - 8) >> 2) & 0xFFFFFF),   # b 0x39f50 (the call the bl replaced; r0 kept)
        PAGE_VAR, CONNECT_OBJ, DISCONNECT_OBJ, INFO_OBJ, STATUS_OBJ]
assert len(CAVE) * 4 == LIT + 20 - C
STRINGS = [('BLUETOOTH', 0x366F8, 0x1E0398), ('%s   |   %s', 0x366F4, 0x1E03A0), ('   |   PIN: %s', 0x366EC, 0x1E03B0)]
blob = struct.pack('<%dI' % len(CAVE), *CAVE)
for s, lit_va, old in STRINGS:
    va = C + len(blob)
    PATCHES.append((file_off(lit_va), old, va, 'VA 0x%x: string pointer -> "%s"' % (lit_va, s)))
    blob += (s + '\0').encode('utf-16-le')
    blob += b'\0' * (-len(blob) % 4)
CAVE_END = C + len(blob)
for k in range(0, len(blob), 4):
    PATCHES.append((file_off(C + k), 0, struct.unpack_from('<I', blob, k)[0], 'VA 0x%x: routine / strings' % (C + k)))
TEXT_VSIZE_NEW = CAVE_END - 0x10000 - 0x1000
assert TEXT_VSIZE_NEW <= 0x1A0A00
for k, (old, new) in enumerate(zip(TAB_RECTS_OLD, TAB_RECTS)):
    o = TAB_RECTS_FILE + 8 * k
    PATCHES.append((o, old[0] | old[1] << 16, new[0] | new[1] << 16, 'tab %d x, y' % k))
    PATCHES.append((o + 4, old[2] | old[3] << 16, new[2] | new[3] << 16, 'tab %d w, h' % k))

# image number in TgaOsd.bin -> picture kind, pressed / selected
IMAGES = [(2834, 'connect', 1), (2835, 'connect', 0), (2836, 'disconnect', 1), (2837, 'disconnect', 0),
          (2881, 'play', 1), (2882, 'play', 0), (2883, 'next', 1), (2884, 'next', 0), (2885, 'prev', 1), (2886, 'prev', 0),
          (2866, 'tab0', 1), (2867, 'tab0', 0), (2868, 'tab1', 1), (2869, 'tab1', 0), (2862, 'tab2', 1), (2863, 'tab2', 0),
          (2876, 'tab3', 1), (2877, 'tab3', 0), (2874, 'tab4', 1), (2875, 'tab4', 0)]
IMAGE_ORIG = {2834: (144, 72, 16822384, 8180), 2835: (144, 72, 16830564, 7512), 2836: (144, 72, 16838076, 8482),
              2837: (144, 72, 16846560, 7143), 2881: (160, 69, 17298492, 7909), 2882: (160, 69, 17306404, 7354),
              2883: (160, 69, 17313760, 8716), 2884: (160, 69, 17322476, 8051), 2885: (160, 69, 17330528, 9027),
              2886: (160, 69, 17339556, 8126),
              2862: (156, 87, 17191244, 14538), 2863: (156, 87, 17205784, 3453), 2866: (156, 85, 17211816, 16147),
              2867: (156, 85, 17227964, 3950), 2868: (156, 84, 17231916, 15660), 2869: (156, 84, 17247576, 3480),
              2874: (156, 86, 17254944, 15749), 2875: (156, 86, 17270696, 3494), 2876: (156, 85, 17274192, 15876),
              2877: (156, 85, 17290068, 3864)}


# ---------------------------------------------------------------- art (drawn here; style follows the car's buttons)
def draw_button(kind, pressed):
    """Minimal style: flat dark tile, white line icon, bold label (the owner's mockup)."""
    from PIL import Image, ImageDraw, ImageFont
    if kind.startswith('tab'):
        return draw_tab(int(kind[3]), pressed)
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


def draw_tab(k, selected):
    """Tab: flat tile with its name; the selected tab lighter with white text (the mockup's left column)."""
    from PIL import Image, ImageDraw, ImageFont
    import os
    W, H = TAB_RECTS[k][2], TAB_RECTS[k][3]
    S = 4
    img = Image.new('RGBA', (W * S, H * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    c = 36 if selected else 27
    d.rounded_rectangle([0, 0, W * S - 1, H * S - 1], radius=9 * S, fill=(c, c, c, 255))
    font = ImageFont.truetype(FONT, 16 * S) if os.path.exists(FONT) else ImageFont.load_default(16 * S)
    tb = d.textbbox((0, 0), TAB_NAMES[k], font=font)
    d.text(((W * S - (tb[2] - tb[0])) / 2 - tb[0], (H * S - (tb[3] - tb[1])) / 2 - tb[1]), TAB_NAMES[k], font=font,
           fill=(255, 255, 255, 255) if selected else (140, 140, 140, 255))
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
    for off, a, b, what in PATCHES:
        o.append('    { 0x%06xu, 0x%08xu, 0x%08xu },   /* %s */' % (off, a, b, what.replace('*/', '* /')))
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
    from PIL import ImageFont
    f = ImageFont.truetype('/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf', 19)
    for x, s in zip(TITLE_X, ('BLUETOOTH   |   BT0045', '   |   PIN: 0000')):   # what the car draws (its font, white)
        d.text((TITLE_BOX[0] + x, TITLE_Y + 4), s, font=f, fill=(255, 255, 255, 255))
    d.text((12, 20), '(home, BT)', fill=(110, 110, 110, 255)); d.text((720, 20), '(back)', fill=(110, 110, 110, 255))
    imgs = {(kind, pressed): img for _, kind, pressed, img in all_images()}
    sheet = Image.new('RGBA', (800, 2 * 480 + 10), (60, 60, 66, 255))
    for row, pressed in enumerate((0, 1)):
        s = scr.copy()
        for k, r in enumerate(TAB_RECTS):
            s.alpha_composite(imgs[('tab%d' % k, int(k == 4))], r[:2])
        for x, kind in zip(BIG_X, ('connect', 'disconnect')):
            s.alpha_composite(imgs[(kind, pressed)], (x, BIG_Y))
        for x, kind in zip(SMALL_X, ('prev', 'play', 'next')):
            s.alpha_composite(imgs[(kind, pressed)], (x, SMALL_Y))
        if pressed:
            ImageDraw.Draw(s).text((600, 20), 'all buttons pressed', fill=(160, 160, 160, 255))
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
    for off, a, b, what in PATCHES:
        cur = struct.unpack_from('<I', d, off)[0]
        if cur != a:
            raise SystemExit('unexpected word %08x at file 0x%x (%s); refusing' % (cur, off, what))
    for off, a, b, what in PATCHES:
        struct.pack_into('<I', d, off, b)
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
