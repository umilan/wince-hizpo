#!/usr/bin/env python3
"""The "one BT page" mod for the car app (MTK_v1.exe + TgaOsd.bin copies): single source for the patch list and the art.

    python3 tools/btmod.py --header apps/ceprobe/btmod.h     # regenerate the C table + images CE Probe applies on the unit
    python3 tools/btmod.py --preview out.png                 # picture of the new page layout (no car art)
    python3 tools/btmod.py --apply MTK_v1.exe TgaOsd.bin OUTDIR   # same result on a computer (copies, never the originals)

What it does (docs/device.md section 12, "One BT page mod"), the owner's Frame 23 / 24 design:
- BT music tab (page 4) becomes the one page: "BLUETOOTH", name | PIN, a connection pill (green + link when a phone
  is connected, red + broken link when not; tap the right half to connect, the left half to disconnect) over a
  prev / play / next row of dark pills.
- A routine in the unused bytes after .text (VirtualSize grows to cover it) runs after every page switch and sets
  which objects are visible.
- BT always opens on page 4 (also with no phone), and a tab is no longer forced to pairing when no phone is connected.
- No music picture (the guitar). Tabs are plain tiles in a left column.
- The copy skips the start-up step that starts BtServer.exe from its own folder (none there; it waited for good and
  never took the phone state), and the play button shows pause while BtServer reports "playing".
- The pictures are replaced in the TgaOsd.bin copy (same image numbers, new size, data appended at the end), so the
  exe keeps its image ids. They are drawn here, not taken from the car.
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
def b_to(at, to): return 0xEA000000 | (((to - at - 8) >> 2) & 0xFFFFFF)


def file_off(va): return va - TEXT_VA + TEXT_FILE



CAVE_VA = 0x1B1920                           # unused bytes after .text's VirtualSize (0x1a091c) inside its raw data
TEXT_VSIZE_OLD = 0x1A091C                    # .text VirtualSize; the new one covers the routine
CONNECT_OBJ, DISCONNECT_OBJ = 0x5AFC30, 0x5AFB88
STATUS_OBJ, INFO_OBJ, PHONE_OBJ, PAGE_VAR = 0x5AFE70, 0x5AFCD8, 0x5AFDE8, 0x5B0450
PLAY_OBJ, BT_REDRAW = 0x5A7914, 0x62A8F8       # music play button (picture ids at +0x78 / +0x7a); byte +2 = redraw BT screen
PLAY_IDS = 0xB43 | 0xB42 << 16                 # its own pictures (#2883 normal, #2882 pressed: pack slots 2882 / 2881)
PAUSE_IDS = 0xB4B | 0xB4B << 16                # the guitar's id (#2891, no longer drawn): pause picture, pack slot 2890
PLAY_HOOK = 0x1B1920 + 108                     # after the visibility routine and its string (asserted below)

# layout (screen pixels), the owner's Frame 23 / 24 design (936 x 563 scaled to 800 x 480); every value fits one ARM
# instruction (281 does not: 280)
TOGGLE = (340, 144, 280, 96)                 # the phone picture becomes the pill: green + link (connected), red + unlink
BIG_W, BIG_H, BIG_Y = 140, 96, 144           # connect / disconnect: tap areas over the right / left half of the pill
BIG_X = (480, 340)                           # connect (right half), disconnect (left half)
SMALL_W, SMALL_H, SMALL_Y = 178, 84, 252   # above the car's volume popup (y ~342-460, seen on the unit)
SMALL_X = (199, 391, 584)                    # prev, play/pause, next
FONT = '/usr/share/fonts/opentype/inter/Inter-Bold.otf'   # Inter (SIL OFL); pictures only
GREEN, RED, TILE, TILE_SEL, TILE_PRESSED = (52, 199, 89), (255, 59, 48), 27, 74, 48
# header: the pairing info box moved above the pill; its frame picture (#2838) becomes "BLUETOOTH" and the "|"
INFO_BOX = (160, 76, 640, 60)                # x, y, w, h (screen); below the car's title bar (opaque to y ~72 on the unit)
HEAD_CX = 481 - INFO_BOX[0]                  # content centre (x 160..800 minus the margin), in the box
TEXT_SIZE, TEXT_Y = 24, 34                   # car text size (its 32 = "Dev: BT0045" 148 px wide), top of the texts
NAME_W = 64                                  # estimated width of "BT0045" at size 24 (the car can't right-align)
TEXT_X = (HEAD_CX - 16 - NAME_W, HEAD_CX + 15)   # name left of the bar, PIN right of it (337 is not an ARM immediate)
TEXT_GREY = 0x8C8C8C
# tabs: rectangle table (x, y, w, h per tab, in screen order pairing, keypad, contacts, call log, music)
TAB_RECTS_FILE = 0x2B51D8                    # VA 0x2c63d8 in .data (r9 + 588 in the screen builder 0x371d0)
TAB_RECTS_OLD = [(0, 53, 156, 85), (0, 138, 156, 84), (0, 222, 156, 87), (0, 309, 156, 85), (0, 394, 156, 86)]
TAB_RECTS = [(0, 80, 157, 77), (0, 161, 157, 77), (0, 241, 157, 77), (0, 322, 157, 77), (0, 402, 157, 77)]
TAB_NAMES = ('PAIRING', 'KEYPAD', 'CONTACTS', 'CALLS', 'MUSIC')

# (file offset, original word, new word, what)
PATCHES = [(file_off(va), a, b, 'VA 0x%x: %s' % (va, w)) for va, a, b, w in [
    (0x38264, 0xE385304B, mov(3, 0), 'music picture id 2891 -> 0 (no guitar)'),
    (0x393BC, 0xE3A00000, mov(0, 4), 'BT opens on page 4 (music) instead of 0 (pairing)'),
    (0x35200, 0x03A04000, 0x01A04004, 'page switch: no phone no longer forces page 0 (moveq r4,#0 -> moveq r4,r4)'),
    (0x35480, 0xEB0012B2, bl(0x35480, CAVE_VA), 'after every page switch: the visibility routine (it ends in b 0x39f50)'),
    # BT start-up step 3 starts BtServer.exe from the app's own folder; the copy's folder has none, so the copy stayed at
    # step 3 for good and never read the BT state BtServer posts (red pill, no name / PIN). BtServer already runs.
    (0x13C4C, bl(0x13C4C, 0x2971C), mov(0, 1), 'BT start step 3: no second BtServer.exe (r0 = 1, go on to step 4)'),
    (0x138A8, 0xE581300C, b_to(0x138A8, PLAY_HOOK), 'play state taken from BtServer: the play / pause routine'),
    # pairing buttons -> tap areas over the pill halves (r8 = shared height, set once)
    (0x37358, 0xE3A08048, mov(8, BIG_H), 'connect/disconnect height 72 -> %d' % BIG_H),
    (0x37360, 0xE3A03090, mov(3, BIG_W), 'connect width'),
    (0x37364, 0xE38A2041, mov(2, BIG_Y), 'connect y'),
    (0x37368, 0xE38A10C1, mov(1, BIG_X[0]), 'connect x'),
    (0x373A4, 0xE3A03090, mov(3, BIG_W), 'disconnect width'),
    (0x373A8, 0xE38A2041, mov(2, BIG_Y), 'disconnect y'),
    (0x373AC, 0xE38B1059, mov(1, BIG_X[1]), 'disconnect x'),
    # phone picture (0x5afde8; its callback 0x36708 draws #2832 connected / #2833 not) -> the pill
    (0x37424, 0xE3A010FD, mov(1, TOGGLE[0]), 'phone picture x 253'),
    (0x37420, 0xE3A0205B, mov(2, TOGGLE[1]), 'phone picture y 91'),
    (0x3741C, 0xE3A030A2, mov(3, TOGGLE[2]), 'phone picture width 162'),
    (0x37410, 0xE38A5062, mov(5, TOGGLE[3]), 'phone picture height 354 (also the hidden overlay 0x5afd60)'),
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
    # info box -> header (its frame picture #2838 is replaced by "BLUETOOTH" + "|")
    (0x373E8, 0xE3A01F72, mov(1, INFO_BOX[0]), 'info box x 456'),
    (0x373E4, 0xE3A0207E, mov(2, INFO_BOX[1]), 'info box y 126'),
    (0x373E0, 0xE38A3011, mov(3, INFO_BOX[2]), 'info box width 273'),
    (0x373D0, 0xE3A040AC, mov(4, INFO_BOX[3]), 'info box height 172'),
    (0x36660, 0xE59F2090, 0xE1A02002, 'info text 1: no "Dev" (ldr r2 -> nop)'),
    (0x3666C, 0xE0853003, 0xE0852003, 'info text 1: the name goes in r2 (first %s)'),
    (0x366F8, 0x001E0398, TEXT_GREY, 'literal "Dev" -> grey colour for both texts'),
    (0x36684, 0xE3E034FF, ldr_pc(3, 0x36684, 0x366F8), 'text 1 colour white -> grey'),
    (0x366C0, 0xE3E034FF, ldr_pc(3, 0x366C0, 0x366F8), 'text 2 colour white -> grey'),
    (0x36680, 0xE3A09020, mov(9, TEXT_SIZE), 'info texts: size 32'),
    (0x3668C, 0xE3A01028, mov(1, TEXT_X[0]), 'text 1 (name) x'),
    (0x36688, 0xE3A0202D, mov(2, TEXT_Y), 'text 1 y'),
    (0x366C8, 0xE3A01028, mov(1, TEXT_X[1]), 'text 2 (PIN) x'),
    (0x366C4, 0xE3A0205F, mov(2, TEXT_Y), 'text 2 y'),
]]
# the routine and its string, in the unused bytes after .text (zero in the original)
C = CAVE_VA
LIT = C + 76
CAVE = [ldr_pc(3, C, LIT),                   # r3 = &page variable
        0xE5933004,                          # ldr r3, [r3, #4]     current page
        0xE3530004,                          # cmp r3, #4
        0x03A02001, 0x13A02000,              # r2 = (page == 4)
        ldr_pc(1, C + 20, LIT + 4), strb(2, 1),   # connect tap area on the music page only
        ldr_pc(1, C + 28, LIT + 8), strb(2, 1),   # disconnect too
        0xE3530000, 0x03A02001,              # cmp r3, #0; moveq r2, #1   -> r2 = (page == 0 || page == 4)
        ldr_pc(1, C + 44, LIT + 12), strb(2, 1),  # header (info box) on pairing + music
        ldr_pc(1, C + 52, LIT + 16), strb(2, 1),  # the pill (phone picture) too
        0xE2222001,                          # eor r2, r2, #1
        ldr_pc(1, C + 64, LIT + 20), strb(2, 1),  # the car's status title everywhere else
        0xEA000000 | (((0x39F50 - (C + 72) - 8) >> 2) & 0xFFFFFF),   # b 0x39f50 (the call the bl replaced; r0 kept)
        PAGE_VAR, CONNECT_OBJ, DISCONNECT_OBJ, INFO_OBJ, PHONE_OBJ, STATUS_OBJ]
assert len(CAVE) * 4 == LIT + 24 - C
STRINGS = [('%s', 0x366F4, 0x1E03A0), ('%s', 0x366EC, 0x1E03B0)]   # name alone, PIN alone (one copy of "%s")
blob = struct.pack('<%dI' % len(CAVE), *CAVE)
str_va = C + len(blob)
blob += '%s\0'.encode('utf-16-le')
blob += b'\0' * (-len(blob) % 4)
for s, lit_va, old in STRINGS:
    PATCHES.append((file_off(lit_va), old, str_va, 'VA 0x%x: format pointer -> "%s"' % (lit_va, s)))
# play / pause: the BT sync (0x133c4) copies BtServer's play info (map +0xb623c: flag, length, position, AVRCP status
# 0 stop / 1 play / 2 pause...) to the app object; the car app never reads it. Replaces 'str r3, [r1, #0xc]' (status
# into the object); r0, r1, r3 are free here, r2 / r7 / lr are not.
assert len(blob) == PLAY_HOOK - C
H, HL = PLAY_HOOK, PLAY_HOOK + 48
HOOK = [0xE581300C,                          # str r3, [r1, #0xc]       (the replaced instruction)
        ldr_pc(1, H + 4, HL),                # r1 = play button
        0xE3530001,                          # cmp r3, #1               playing?
        ldr_pc(0, H + 12, HL + 4) & 0x0FFFFFFF,            # ldreq r0, =pause ids
        ldr_pc(0, H + 16, HL + 8) & 0x0FFFFFFF | 0x10000000,   # ldrne r0, =play ids
        0xE5913078,                          # ldr r3, [r1, #0x78]      ids now (normal | pressed << 16)
        0xE1530000,                          # cmp r3, r0
        0x15810078,                          # strne r0, [r1, #0x78]
        ldr_pc(1, H + 32, HL + 12) & 0x0FFFFFFF | 0x10000000,  # ldrne r1, =BT screen state
        0x13A03001,                          # movne r3, #1
        0x15C13002,                          # strbne r3, [r1, #2]      redraw the BT screen
        b_to(H + 44, 0x138AC),                  # back
        PLAY_OBJ, PAUSE_IDS, PLAY_IDS, BT_REDRAW]
assert len(HOOK) * 4 == HL + 16 - H
blob += struct.pack('<%dI' % len(HOOK), *HOOK)
CAVE_END = C + len(blob)
for k in range(0, len(blob), 4):
    PATCHES.append((file_off(C + k), 0, struct.unpack_from('<I', blob, k)[0], 'VA 0x%x: routine / string' % (C + k)))
TEXT_VSIZE_NEW = CAVE_END - 0x10000 - 0x1000
assert TEXT_VSIZE_NEW <= 0x1A0A00
for k, (old, new) in enumerate(zip(TAB_RECTS_OLD, TAB_RECTS)):
    o = TAB_RECTS_FILE + 8 * k
    PATCHES.append((o, old[0] | old[1] << 16, new[0] | new[1] << 16, 'tab %d x, y' % k))
    PATCHES.append((o + 4, old[2] | old[3] << 16, new[2] | new[3] << 16, 'tab %d w, h' % k))

# image number in TgaOsd.bin -> picture kind, pressed / selected / connected
IMAGES = [(2832, 'toggle', 1), (2833, 'toggle', 0), (2838, 'header', 0),
          (2834, 'connect', 1), (2835, 'connect', 0), (2836, 'disconnect', 1), (2837, 'disconnect', 0),
          (2881, 'play', 1), (2882, 'play', 0), (2890, 'pause', 0), (2883, 'next', 1), (2884, 'next', 0), (2885, 'prev', 1), (2886, 'prev', 0),
          (2866, 'tab0', 1), (2867, 'tab0', 0), (2868, 'tab1', 1), (2869, 'tab1', 0), (2862, 'tab2', 1), (2863, 'tab2', 0),
          (2876, 'tab3', 1), (2877, 'tab3', 0), (2874, 'tab4', 1), (2875, 'tab4', 0),
          # the car's shared top bar (built at 0x30300, every car screen): home 0,0 / bar 79,0 642x53 / back 721,0
          (3310, 'home', 1), (3311, 'home', 0), (3346, 'bar', 0), (3338, 'back', 1), (3339, 'back', 0)]
IMAGE_ORIG = {2832: (162, 354, 16740428, 41469), 2833: (162, 354, 16781900, 40482), 2838: (273, 172, 16853704, 40589),
              2834: (144, 72, 16822384, 8180), 2835: (144, 72, 16830564, 7512), 2836: (144, 72, 16838076, 8482),
              2837: (144, 72, 16846560, 7143), 2881: (160, 69, 17298492, 7909), 2882: (160, 69, 17306404, 7354),
              2883: (160, 69, 17313760, 8716), 2884: (160, 69, 17322476, 8051), 2885: (160, 69, 17330528, 9027),
              2886: (160, 69, 17339556, 8126), 2890: (520, 239, 17350484, 44235),
              2862: (156, 87, 17191244, 14538), 2863: (156, 87, 17205784, 3453), 2866: (156, 85, 17211816, 16147),
              2867: (156, 85, 17227964, 3950), 2868: (156, 84, 17231916, 15660), 2869: (156, 84, 17247576, 3480),
              2874: (156, 86, 17254944, 15749), 2875: (156, 86, 17270696, 3494), 2876: (156, 85, 17274192, 15876),
              2877: (156, 85, 17290068, 3864),
              3310: (79, 53, 21164728, 10452), 3311: (79, 53, 21175180, 1878), 3346: (642, 53, 21238628, 7518),
              3338: (79, 53, 21221004, 11126), 3339: (79, 53, 21232132, 1665)}


# ---------------------------------------------------------------- art (drawn here, the owner's Frame 23 / 24 style)
S = 4                                                        # supersampling


def _font(px):
    import os
    from PIL import ImageFont
    return ImageFont.truetype(FONT, px) if os.path.exists(FONT) else ImageFont.load_default(px)


def _link(d, cx, cy, col, gap, broken):
    """Chain-link icon (two half-pills + bar); broken: a slash with a gap of colour gap around it."""
    lw = 4 * S

    def seg(p, q, c=col, w=lw):
        d.line([p, q], fill=c, width=w)
        for x, y in (p, q):
            d.ellipse([x - w / 2, y - w / 2, x + w / 2, y + w / 2], fill=c)
    r, half = 9 * S, 22 * S
    for sgn in (-1, 1):
        x0 = cx + sgn * (half - r)
        d.arc([x0 - r, cy - r, x0 + r, cy + r], 90 if sgn < 0 else 270, 270 if sgn < 0 else 90, fill=col, width=lw)
        inner = cx + sgn * 5 * S
        seg((x0, cy - r + lw / 2 - S / 2), (inner, cy - r + lw / 2 - S / 2))
        seg((x0, cy + r - lw / 2 + S / 2), (inner, cy + r - lw / 2 + S / 2))
    seg((cx - 9 * S, cy), (cx + 9 * S, cy))
    if broken:
        a, b = (cx - 17 * S, cy - 17 * S), (cx + 17 * S, cy + 17 * S)
        seg(a, b, gap, lw * 3)
        seg(a, b)


def draw_toggle(connected):
    """The pill: green with the knob right over a link (connected), red with the knob left over a broken link."""
    from PIL import Image, ImageDraw
    W, H = TOGGLE[2], TOGGLE[3]
    img = Image.new('RGBA', (W * S, H * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    col = GREEN if connected else RED
    d.rounded_rectangle([0, 0, W * S - 1, H * S - 1], radius=H * S // 2, fill=col + (255,))
    m = 8 * S
    k = H * S - 2 * m                                        # knob diameter
    x0 = W * S - m - k if connected else m
    d.ellipse([x0, m, x0 + k, m + k], fill=(255, 255, 255, 255))
    _link(d, x0 + k // 2, H * S // 2, col + (255,), (255, 255, 255, 255), not connected)
    return img.resize((W, H), Image.LANCZOS)


def draw_header():
    """Info box frame -> "BLUETOOTH" (bold, white) and the grey bar between the car-drawn name and PIN."""
    from PIL import Image, ImageDraw
    W, H = INFO_BOX[2], INFO_BOX[3]
    img = Image.new('RGBA', (W * S, H * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    f = _font(26 * S)
    tb = d.textbbox((0, 0), 'BLUETOOTH', font=f)
    d.text((HEAD_CX * S - (tb[2] - tb[0]) / 2 - tb[0], 15 * S - (tb[3] - tb[1]) / 2 - tb[1]), 'BLUETOOTH', font=f,
           fill=(255, 255, 255, 255))
    d.rectangle([HEAD_CX * S - S, (TEXT_Y + 2) * S, HEAD_CX * S + S, (TEXT_Y + 22) * S], fill=(140, 140, 140, 255))
    return img.resize((W, H), Image.LANCZOS)


def draw_half(kind, pressed):
    """connect / disconnect: invisible tap areas over the pill (1 x 1 clear); pressed: a light veil over that half."""
    from PIL import Image, ImageDraw
    if not pressed:
        return Image.new('RGBA', (1, 1), (0, 0, 0, 0))
    W, H = BIG_W, BIG_H
    img = Image.new('RGBA', (W * 2 * S, H * S), (0, 0, 0, 0))
    ImageDraw.Draw(img).rounded_rectangle([0, 0, W * 2 * S - 1, H * S - 1], radius=H * S // 2, fill=(255, 255, 255, 60))
    img = img.crop((W * S, 0, 2 * W * S, H * S)) if kind == 'connect' else img.crop((0, 0, W * S, H * S))
    return img.resize((W, H), Image.LANCZOS)


def draw_media(kind, pressed):
    """prev / play / next: dark pill, filled white icon, no label."""
    from PIL import Image, ImageDraw
    W, H = SMALL_W, SMALL_H
    img = Image.new('RGBA', (W * S, H * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    c = TILE_PRESSED if pressed else TILE
    d.rounded_rectangle([0, 0, W * S - 1, H * S - 1], radius=H * S // 2, fill=(c, c, c, 255))
    white = (255, 255, 255, 255)
    cx, cy, s = W * S // 2, H * S // 2, 15 * S
    if kind == 'play':
        d.polygon([(cx - 11 * S, cy - s), (cx + 15 * S, cy), (cx - 11 * S, cy + s)], fill=white)
    elif kind == 'pause':
        for x in (cx - 8 * S, cx + 8 * S):
            d.rounded_rectangle([x - 4 * S, cy - s, x + 4 * S, cy + s], radius=2 * S, fill=white)
    else:
        sg = 1 if kind == 'next' else -1
        d.polygon([(cx - sg * 13 * S, cy - s), (cx + sg * 9 * S, cy), (cx - sg * 13 * S, cy + s)], fill=white)
        x = cx + sg * 11 * S
        d.rounded_rectangle([x - 2 * S, cy - s, x + 2 * S, cy + s], radius=2 * S, fill=white)
    return img.resize((W, H), Image.LANCZOS)


def draw_tab(k, selected):
    """Tab: square-ish tile with its name; the selected tab lighter with white text."""
    from PIL import Image, ImageDraw
    W, H = TAB_RECTS[k][2], TAB_RECTS[k][3]
    img = Image.new('RGBA', (W * S, H * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    c = TILE_SEL if selected else TILE
    d.rounded_rectangle([0, 0, W * S - 1, H * S - 1], radius=6 * S, fill=(c, c, c, 255))
    font = _font(16 * S)
    tb = d.textbbox((0, 0), TAB_NAMES[k], font=font)
    d.text(((W * S - (tb[2] - tb[0])) / 2 - tb[0], (H * S - (tb[3] - tb[1])) / 2 - tb[1]), TAB_NAMES[k], font=font,
           fill=(255, 255, 255, 255) if selected else (140, 140, 140, 255))
    return img.resize((W, H), Image.LANCZOS)


BAR_H, BAR_SIDE_W, BAR_W = 53, 79, 642


def draw_bar_part(kind, pressed):
    """The car's top bar, black instead of grey + red line: plain black bar, white home / back icons; pressed = grey tile."""
    from PIL import Image, ImageDraw
    W, H = (BAR_W if kind == 'bar' else BAR_SIDE_W), BAR_H
    img = Image.new('RGBA', (W * S, H * S), (0, 0, 0, 255))
    d = ImageDraw.Draw(img)
    if kind == 'bar':
        return img.resize((W, H), Image.LANCZOS)
    if pressed:
        d.rounded_rectangle([6 * S, 5 * S, (W - 6) * S, (H - 5) * S], radius=10 * S, fill=(TILE_PRESSED,) * 3 + (255,))
    white, lw, cx, cy = (255, 255, 255, 255), 3 * S, W * S // 2, H * S // 2
    if kind == 'home':
        top, eave, base, half = cy - 13 * S, cy - 2 * S, cy + 12 * S, 13 * S
        d.line([(cx - half - 2 * S, eave + 2 * S), (cx, top), (cx + half + 2 * S, eave + 2 * S)], fill=white, width=lw, joint='curve')
        d.line([(cx - half + 3 * S, eave), (cx - half + 3 * S, base), (cx + half - 3 * S, base), (cx + half - 3 * S, eave)],
               fill=white, width=lw, joint='curve')
        d.rectangle([cx - 4 * S, base - 10 * S, cx + 4 * S, base], fill=white)
    else:                                                   # back: a U-turn arrow pointing left
        ax = cx + 3 * S                                      # arc centre x; top y cy - 8, bottom y cy + 10
        d.arc([ax - 9 * S, cy - 8 * S, ax + 9 * S, cy + 10 * S], 270, 90, fill=white, width=lw)
        d.line([(cx - 9 * S, cy - 8 * S + lw // 2), (ax, cy - 8 * S + lw // 2)], fill=white, width=lw)
        d.line([(cx - 11 * S, cy + 10 * S - lw // 2), (ax, cy + 10 * S - lw // 2)], fill=white, width=lw)
        d.polygon([(cx - 17 * S, cy - 8 * S + lw // 2), (cx - 8 * S, cy - 15 * S), (cx - 8 * S, cy - S)], fill=white)
    return img.resize((W, H), Image.LANCZOS)


def draw_button(kind, pressed):
    if kind in ('home', 'bar', 'back'):
        return draw_bar_part(kind, pressed)
    if kind.startswith('tab'):
        return draw_tab(int(kind[3]), pressed)
    if kind == 'toggle':
        return draw_toggle(pressed)
    if kind == 'header':
        return draw_header()
    if kind in ('connect', 'disconnect'):
        return draw_half(kind, pressed)
    return draw_media(kind, pressed)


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


def screen(connected, pressed=False):
    """One 800 x 480 screen as the patched car app should draw it (car-drawn texts approximated in Liberation Sans)."""
    from PIL import Image, ImageDraw, ImageFont
    imgs = {(kind, p): img for _, kind, p, img in all_images()}
    s = Image.new('RGBA', (800, 480), (0, 0, 0, 255))
    d = ImageDraw.Draw(s)
    s.alpha_composite(imgs[('home', 0)], (0, 0))                              # the car's top bar, restyled
    s.alpha_composite(imgs[('bar', 0)], (BAR_SIDE_W, 0))
    s.alpha_composite(imgs[('back', 0)], (BAR_SIDE_W + BAR_W, 0))
    d.text((92, 18), 'BT (car title)', fill=(110, 110, 110, 255))
    d.rectangle([75, 342, 795, 460], outline=(60, 60, 60, 255))              # where the car's volume popup appears
    d.text((80, 446), "(car's volume popup)", fill=(80, 80, 80, 255))
    for k, r in enumerate(TAB_RECTS):
        s.alpha_composite(imgs[('tab%d' % k, int(k == 4))], r[:2])
    s.alpha_composite(imgs[('header', 0)], INFO_BOX[:2])
    f = ImageFont.truetype('/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf', 19)
    g = ((TEXT_GREY >> 16) & 255, (TEXT_GREY >> 8) & 255, TEXT_GREY & 255, 255)
    for x, t in zip(TEXT_X, ('BT0045', '0000')):
        d.text((INFO_BOX[0] + x, INFO_BOX[1] + TEXT_Y + 2), t, font=f, fill=g)
    s.alpha_composite(imgs[('toggle', int(connected))], TOGGLE[:2])
    if pressed:
        kind = 'disconnect' if connected else 'connect'
        s.alpha_composite(imgs[(kind, 1)], (BIG_X[0 if kind == 'connect' else 1], BIG_Y))
    for x, kind in zip(SMALL_X, ('prev', 'pause' if connected else 'play', 'next')):   # connected: as if playing
        s.alpha_composite(imgs[(kind, int(pressed and kind == 'play'))], (x, SMALL_Y))
    return s


def preview(path):
    from PIL import Image, ImageDraw
    sheet = Image.new('RGBA', (2 * 800 + 10, 480), (60, 60, 66, 255))
    sheet.alpha_composite(screen(True), (0, 0))
    sheet.alpha_composite(screen(False), (810, 0))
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
