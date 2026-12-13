#!/usr/bin/env python3
"""cabx.py - unpack a Windows CE install CAB (.cab) into a folder, with the real file names.

Windows CE CABs store their files under short numbered names (000cecmd.002, ...) plus a setup file:
either `_setup.xml` (a wap-provisioning doc: file name -> Source) or the binary `*.000` (MSCE header).
This tool reads the cabinet (stored or MSZIP folders; no LZX), finds the setup info and writes every
file under its install name. Registry entries and shortcuts are listed, not applied.

  python3 tools/cabx.py <file.cab> <out dir>        unpack
  python3 tools/cabx.py --list <file.cab>           list the cabinet's files

Standard library only, so it runs on the Mac without extra installs.
"""
import os
import re
import struct
import sys
import zlib


def cab_files(data):
    """Return {name: bytes} for every file in the cabinet."""
    if data[:4] != b'MSCF':
        raise SystemExit('not a cabinet file')
    coff_files, = struct.unpack_from('<I', data, 16)
    nfold, nfile, flags = struct.unpack_from('<HHH', data, 26)
    off = 36
    cbh = cbf = cbd = 0
    if flags & 4:
        cbh, cbf, cbd = struct.unpack_from('<HBB', data, off)
        off += 4 + cbh
    if flags & 3:
        raise SystemExit('multi-cabinet sets are not supported')
    folders = []
    for _ in range(nfold):
        first, ndata, ctype = struct.unpack_from('<IHH', data, off)
        folders.append((first, ndata, ctype & 0xF))
        off += 8 + cbf
    blobs = []
    for first, ndata, ctype in folders:
        if ctype not in (0, 1):
            raise SystemExit('compression type %d (LZX/Quantum) not supported: use cabextract' % ctype)
        p, out = first, bytearray()
        dic = b''
        for _ in range(ndata):
            _csum, cb, ucb = struct.unpack_from('<IHH', data, p)
            p += 8 + cbd
            blk = data[p:p + cb]
            p += cb
            if ctype == 0:
                out += blk
            else:                                  # MSZIP: 'CK' + raw deflate, the previous 32 KB as dictionary
                if blk[:2] != b'CK':
                    raise SystemExit('bad MSZIP block')
                d = zlib.decompressobj(-15, zdict=dic) if dic else zlib.decompressobj(-15)
                u = d.decompress(blk[2:]) + d.flush()
                if len(u) != ucb:
                    raise SystemExit('MSZIP block size mismatch')
                out += u
                dic = bytes(out[-32768:])
        blobs.append(bytes(out))
    files, p = {}, coff_files
    for _ in range(nfile):
        size, uoff, ifold, _date, _time, _attr = struct.unpack_from('<IIHHHH', data, p)
        p += 16
        e = data.index(b'\0', p)
        name = data[p:e].decode('latin-1')
        p = e + 1
        files[name] = blobs[ifold][uoff:uoff + size]
    return files


def from_xml(files, xml):
    """_setup.xml: <characteristic type="real.name" translation="install"><characteristic type="Extract">
    <parm name="Source" value="SHORT.001"/>"""
    m = re.findall(r'<characteristic type="([^"%]+)" translation="install">\s*<characteristic type="Extract">\s*'
                   r'<parm name="Source" value="([^"]+)"', xml)
    return [(real, src) for real, src in m if src in files]


def from_000(files, setup):
    """Binary MSCE setup (*.000): the file list is a table of (dir, file no, flags, name). Match the names by the
    numeric suffix of the stored files: entry k (1-based) is the file ending in .00k."""
    if setup[:4] != b'MSCE':
        return []
    nfiles, = struct.unpack_from('<H', setup, 0x34)   # MSCE header: file count at 0x34, file table offset at 0x44
    off_files, = struct.unpack_from('<I', setup, 0x44)
    out, p = [], off_files
    by_no = {}
    for n in files:
        mm = re.search(r'\.(\d{3})$', n)
        if mm:
            by_no[int(mm.group(1))] = n
    for _ in range(nfiles):
        fid, _dir, _unk, _flags, nlen = struct.unpack_from('<HHHIH', setup, p)
        name = setup[p + 12:p + 12 + nlen].split(b'\0')[0].decode('latin-1')
        p += 12 + nlen
        if fid in by_no:
            out.append((name, by_no[fid]))
    return out


def main():
    a = sys.argv[1:]
    if len(a) == 2 and a[0] == '--list':
        for n, b in cab_files(open(a[1], 'rb').read()).items():
            print('%9d  %s' % (len(b), n))
        return
    if len(a) != 2:
        raise SystemExit(__doc__)
    files = cab_files(open(a[0], 'rb').read())
    pairs = []
    if '_setup.xml' in files:
        pairs = from_xml(files, files['_setup.xml'].decode('latin-1'))
    if not pairs:
        for n in files:
            if n.endswith('.000'):
                pairs = from_000(files, files[n])
    if not pairs:
        raise SystemExit('no setup info found in the cabinet')
    os.makedirs(a[1], exist_ok=True)
    for real, src in pairs:
        real = os.path.basename(real.replace('\\', '/'))
        with open(os.path.join(a[1], real), 'wb') as f:
            f.write(files[src])
        print('%9d  %s  (%s)' % (len(files[src]), real, src))


if __name__ == '__main__':
    main()
