#!/usr/bin/env python3
"""Patch a copy of the car app MTK_v1.exe (never the original): music screen picture, Bluetooth start page.

    python3 tools/mtkpatch.py MTK_v1.exe MTK_v1_mod.exe --music-art blank
    python3 tools/mtkpatch.py MTK_v1.exe MTK_v1_mod.exe --music-art 2900      # another image from TgaOsd.bin
    python3 tools/mtkpatch.py MTK_v1.exe MTK_v1_mod.exe --music-art blank --bt-start music   # what the Guide makes
    python3 tools/mtkpatch.py MTK_v1.exe --show                                # what is there now

How it works (docs/device.md section 12, "Music screen picture"): the screen builds a picture element with
ddef8(obj, x=190, y=88, w=520, h=239, id) at 0x38288. The id is made one instruction earlier, at 0x38264
(file offset 0x27664): `orr r3, r5, #75` with r5 = 2816, so id = 2891. The program counts images from 1:
id 2891 = TgaOsd.bin image #2890 (osdpack's 2890_520x239.png, the red guitar). Id 0 means "no image"
(the draw routine returns at once; another element on the same screen is built with 0).

Bluetooth start page (--bt-start): opening BT from the menu goes through VA 0x3936c, which picks the page from the
BT state byte: below 7 (no phone) -> page 0 pairing; opened as the music source -> page 4 music; 7 (phone connected,
idle) -> `bls` at VA 0x39398 (file 0x28798) to `mov r0, #0` = pairing; above 7 (call) -> page 5. --bt-start music
re-points that one branch at the existing `mov r0, #4` two instructions earlier, so a connected phone opens on music.
With no phone connected it still opens on pairing (the page switcher 0x351dc forces 0 then anyway).

Only these instructions change. The input must be the known build (sha256 below) unless --force.
The patched file still has to be started instead of the ROM copy: see docs/reverse-engineering.md.
"""
import argparse
import hashlib
import struct
import sys

KNOWN_SHA = '1db33fbb4db792b9d98cb16f798b251c771eda7afc20f6ddbed70ba55b5c5748'   # MTK_v1.exe 3,801,600 bytes, 2017-07-11
ART_OFF = 0x27664                       # VA 0x38264 (.text: VA 0x11000 = file 0x400)
ART_ORIG = bytes.fromhex('4b3085e3')    # orr r3, r5, #75  -> id 2891 (pack image #2890)
BT_OFF = 0x28798                        # VA 0x39398
BT_PAIRING = bytes.fromhex('0700009a')  # bls 0x393bc (mov r0, #0: pairing page)
BT_MUSIC = bytes.fromhex('0500009a')    # bls 0x393b4 (mov r0, #4: music page)
R5 = 2816                               # r5 holds 2816 here (mov r5, #2816 at 0x38260)


def arm_imm(v):
    """ARM data-processing immediate: 8-bit value rotated right by an even amount. Returns the 12-bit field or None."""
    for rot in range(16):
        x = ((v << (2 * rot)) | (v >> (32 - 2 * rot))) & 0xFFFFFFFF if rot else v
        if x < 256:
            return (rot << 8) | x
    return None


def encode_id(pid):
    """Instruction that puts program id `pid` into r3 (cond AL), using only r5 = 2816 or an immediate."""
    imm = arm_imm(pid)
    if imm is not None:
        return 0xE3A03000 | imm                       # mov r3, #pid
    if pid > R5 and arm_imm(pid - R5) is not None:
        return 0xE2853000 | arm_imm(pid - R5)          # add r3, r5, #(pid - 2816)
    if pid < R5 and arm_imm(R5 - pid) is not None:
        return 0xE2453000 | arm_imm(R5 - pid)          # sub r3, r5, #(2816 - pid)
    return None


def decode_id(word):
    op, imm12 = word & 0xFFFFF000, word & 0xFFF
    rot, v = (imm12 >> 8) * 2, imm12 & 0xFF
    val = ((v >> rot) | (v << (32 - rot))) & 0xFFFFFFFF if rot else v
    return {0xE3A03000: val, 0xE3853000: R5 | val, 0xE2853000: R5 + val, 0xE2453000: R5 - val}.get(op)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('src')
    ap.add_argument('dst', nargs='?')
    ap.add_argument('--music-art', help='"blank", "original", or a TgaOsd.bin image number (as osdpack names it)')
    ap.add_argument('--bt-start', choices=('music', 'pairing'), help='page BT opens on when a phone is connected')
    ap.add_argument('--show', action='store_true')
    ap.add_argument('--force', action='store_true', help='patch even if the input is not the known build')
    a = ap.parse_args()

    d = bytearray(open(a.src, 'rb').read())
    sha = hashlib.sha256(d).hexdigest()
    word = struct.unpack_from('<I', d, ART_OFF)[0]
    pid = decode_id(word)
    now = 'unknown instruction %08x' % word if pid is None else 'blank (id 0)' if pid == 0 else 'image #%d' % (pid - 1)
    bt = {BT_PAIRING: 'pairing', BT_MUSIC: 'music'}.get(bytes(d[BT_OFF:BT_OFF + 4]), 'unknown (%s)' % d[BT_OFF:BT_OFF + 4].hex())
    print('%s: %s build, music screen picture = %s, BT with a phone opens on %s' %
          (a.src, 'known' if sha == KNOWN_SHA else 'UNKNOWN', now, bt))
    if a.show or not (a.music_art or a.bt_start):
        return 0
    if sha != KNOWN_SHA and not a.force:
        sys.exit('not the known MTK_v1.exe build (sha256 %s); refusing without --force' % sha)
    if a.music_art and pid is None:
        sys.exit('unexpected instruction at the picture spot; refusing')
    if a.bt_start and bt.startswith('unknown'):
        sys.exit('unexpected instruction at the BT start spot; refusing')
    if not a.dst or a.dst == a.src:
        sys.exit('give an output file name: the original stays untouched')

    if a.bt_start:
        d[BT_OFF:BT_OFF + 4] = BT_MUSIC if a.bt_start == 'music' else BT_PAIRING
        print('BT with a phone connected opens on %s (instruction %s at file offset 0x%x)' %
              (a.bt_start, d[BT_OFF:BT_OFF + 4].hex(), BT_OFF))
    if not a.music_art:
        open(a.dst, 'wb').write(d)
        print('wrote %s' % a.dst)
        return 0
    if a.music_art == 'original':
        new = struct.unpack('<I', ART_ORIG)[0]
    elif a.music_art == 'blank':
        new = 0xE3A03000                                 # mov r3, #0
    else:
        img = int(a.music_art)
        if not 0 <= img < 5104:
            sys.exit('TgaOsd.bin has images 0..5103')
        new = encode_id(img + 1)
        if new is None:
            sys.exit('image #%d cannot be encoded in one instruction here; pick another' % img)
    struct.pack_into('<I', d, ART_OFF, new)
    open(a.dst, 'wb').write(d)
    print('wrote %s: music screen picture = %s (instruction %08x at file offset 0x%x)' %
          (a.dst, 'blank' if new == 0xE3A03000 else 'image #%d' % (decode_id(new) - 1), new, ART_OFF))
    return 0


if __name__ == '__main__':
    sys.exit(main())
