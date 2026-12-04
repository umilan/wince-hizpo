#!/usr/bin/env python3
"""Extract the head unit's UI image packs to PNG files plus an index.html gallery.

    python3 tools/osdpack.py TgaOsd.bin  out/ui      # \\Windows\\TgaOsd.bin  (car UI graphics)
    python3 tools/osdpack.py MtkStore.bin out/logos  # \\Windows\\MtkStore.bin (boot logos)

Both files come from CE Probe's export of \\Windows (Files > \\Windows > Export folder to SD).
Pure Python, no dependencies. Formats (worked out from the unit's files, Dec 2026):

TgaOsd.bin (31 MB, 5104 images), little-endian:
  header  u32 0, u32 0xFFFFFFFF, u32 count, u32 ~count
  entry   count x 16 bytes: u16 w, u16 ~w, u16 h, u16 ~h, u32 offset, u32 size | type << 24
  data    zlib stream per image. type 0xB4 / 0x30: w*h pixels B,G,R,A.
          type 0xB8 (sparse): per row u16 x0, u16 x1, then (x1 - x0) pixels A,R,G,B;
          an empty row is x0 == x1 == w.

MtkStore.bin (7 MB): "LOGO", u32, u32 first offset, then u32 offset pairs (each repeated twice).
  Every chunk is zlib of RGB565 pixels: 768000 bytes = 800x480 logo, 70688 bytes = 188x188 preview.
"""
import os
import struct
import sys
import zlib


def write_png(path, w, h, rgba):
    raw = b''.join(b'\0' + rgba[y * w * 4:(y + 1) * w * 4] for y in range(h))

    def chunk(tag, body):
        c = tag + body
        return struct.pack('>I', len(body)) + c + struct.pack('>I', zlib.crc32(c) & 0xFFFFFFFF)

    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))


def tgaosd_entries(d):
    n = struct.unpack_from('<I', d, 8)[0]
    if struct.unpack_from('<I', d, 12)[0] != (~n & 0xFFFFFFFF):
        raise ValueError('not a TgaOsd.bin pack')
    for i in range(n):
        w, _, h, _, off, sz = struct.unpack_from('<HHHHII', d, 16 + i * 16)
        yield i, w, h, off, sz >> 24, sz & 0xFFFFFF


def tgaosd_decode(d, w, h, off, typ, size):
    u = zlib.decompress(d[off:off + size])
    out = bytearray(w * h * 4)
    if typ == 0xB8:
        p = 0
        for y in range(h):
            x0, x1 = struct.unpack_from('<HH', u, p)
            p += 4
            if x0 >= x1:
                continue
            seg = u[p:p + (x1 - x0) * 4]
            p += (x1 - x0) * 4
            q0, q1 = (y * w + x0) * 4, (y * w + x1) * 4
            out[q0:q1:4], out[q0 + 1:q1:4], out[q0 + 2:q1:4], out[q0 + 3:q1:4] = seg[1::4], seg[2::4], seg[3::4], seg[0::4]
    else:
        u = u[:w * h * 4]
        out[0::4], out[1::4], out[2::4], out[3::4] = u[2::4], u[1::4], u[0::4], u[3::4]
    return bytes(out)


def mtkstore_chunks(d):
    offs = [struct.unpack_from('<I', d, 8)[0]]
    p = 12
    while p + 8 <= offs[0]:
        a, b = struct.unpack_from('<II', d, p)
        if a != b or a <= offs[-1] or a > len(d):
            break
        offs.append(a)
        p += 8
    for i in range(len(offs) - 1):
        yield i, zlib.decompress(d[offs[i]:offs[i + 1]])


def rgb565_to_rgba(u):
    out = bytearray(len(u) * 2)
    for k in range(len(u) // 2):
        v = u[2 * k] | u[2 * k + 1] << 8
        out[4 * k:4 * k + 4] = bytes(((v >> 11) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31, 255))
    return bytes(out)


def gallery(dst, title, rows):
    with open(os.path.join(dst, 'index.html'), 'w') as f:
        f.write('<!doctype html><meta charset=utf-8><title>%s</title><style>body{background:#333;color:#ddd;'
                'font:12px sans-serif}div{display:inline-block;margin:4px;padding:4px;vertical-align:top;'
                'background:repeating-conic-gradient(#555 0 25%%,#444 0 50%%) 0 0/16px 16px}'
                'img{max-width:400px;max-height:240px;display:block}</style>\n' % title)
        for name, label in rows:
            f.write('<div><img loading=lazy src="%s"><br>%s</div>\n' % (name, label))


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, dst = sys.argv[1], sys.argv[2]
    os.makedirs(dst, exist_ok=True)
    d = open(src, 'rb').read()
    rows = []
    if d[:4] == b'LOGO':
        for i, u in mtkstore_chunks(d):
            w, h = {768000: (800, 480), 70688: (188, 188)}.get(len(u), (0, 0))
            if not w:
                print('skipped chunk %d (%d bytes)' % (i, len(u)))
                continue
            name = 'logo_%03d_%dx%d.png' % (i, w, h)
            write_png(os.path.join(dst, name), w, h, rgb565_to_rgba(u))
            rows.append((name, '#%d %dx%d' % (i, w, h)))
    else:
        for i, w, h, off, typ, size in tgaosd_entries(d):
            name = '%04d_%dx%d.png' % (i, w, h)
            write_png(os.path.join(dst, name), w, h, tgaosd_decode(d, w, h, off, typ, size))
            rows.append((name, '#%d %dx%d' % (i, w, h)))
    gallery(dst, os.path.basename(src), rows)
    print('%d images -> %s (open index.html)' % (len(rows), dst))


if __name__ == '__main__':
    main()
