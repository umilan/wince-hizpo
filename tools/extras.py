#!/usr/bin/env python3
"""extras.py - third-party apps for the card's Apps folder: download, check, unpack, add app.txt + icon.

  python3 tools/extras.py OUT          ->  OUT/Apps/TotalCmd, OUT/Apps/Video, OUT/Apps/PDF

Copy the three folders into \\SDMMC\\Apps\\ (add only; Home's Apps page > Rescan shows them).
Nothing here is committed to the repository: the binaries come from their authors' download pages
(or archive.org copies of them), each checked against the SHA-256 below before use.

  TotalCmd  Total Commander for Windows CE 2.51 (C. Ghisler, freeware): two-pane file manager, zip, FTP,
            registry. Stylus-sized, but complete. The Windows CE (HPC) ARM build: COREDLL, commctrl, winsock.
  Video     HPC Media Player 1.05 (HPC:Factor build of TCPMP 0.72 RC1, GPL): video and audio (AVI, MP4, MKV,
            WMV, MPEG, MP3, AAC, OGG...). Files (Apps\\Files) opens videos and audio with it. COREDLL, ole32.
  PDF       PocketXpdf 0.5.0 (GPL, xpdf port): PDF reader. Files opens PDFs with it. COREDLL, aygshell, commctrl.
None of them writes to the registry when started from the card (the CAB installers only add file types /
shortcuts, which are skipped here). Standard library only (tools/cabx.py unpacks the CABs).
"""
import hashlib
import io
import os
import shutil
import sys
import urllib.request
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cabx  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
APPS = [
    {
        'folder': 'TotalCmd', 'icon': 'totalcmd.bmp',
        'url': 'http://www.totalcommander.ch/tcce/251/ce/tcmdwincearm.cab',
        'sha256': '9f4ec83810d5d825b305ebe1181afd8ab2624df89c161c77f3ae92e92006315a',
        'cab': None,
        'app': 'name=Total Commander\ndesc=two panes, copy, zip, FTP\nexe=cecmd.exe\n',
    },
    {
        'folder': 'Video', 'icon': 'video.bmp',
        'url': 'https://archive.org/download/hpcmediaplayer-hpcfactor-v105/HPCMediaPlayerv105.zip',
        'sha256': '51427c56d4f559e5f8e6a067be081d27d887b0242e92de09c48bf4313fdac7aa',
        'cab': 'HPC Media Player/HPC Media Player.arm.cab',
        'app': 'name=Video player\ndesc=TCPMP: video and music files\nexe=player.exe\n',
    },
    {
        'folder': 'PDF', 'icon': 'pdf.bmp',
        'url': 'https://downloads.sourceforge.net/project/pocketxpdf/PocketXpdf/0.5.0/PocketXpdf_0.5.0.zip',
        'sha256': 'cfe1eca3e5d853af28b57b719d740b66025e08868411821a1e7007f78226b3e4',
        'zipdir': 'PocketXpdf/',
        'app': 'name=PDF reader\ndesc=PocketXpdf\nexe=PocketXpdf.exe\n',
    },
]


def fetch(url, cache):
    if os.path.exists(cache):
        return open(cache, 'rb').read()
    req = urllib.request.Request(url, headers={'User-Agent': 'Wget/1.21'})
    with urllib.request.urlopen(req, timeout=180) as r:
        data = r.read()
    open(cache, 'wb').write(data)
    return data


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    out = os.path.abspath(sys.argv[1])
    dl = os.path.join(out, 'downloads')
    os.makedirs(dl, exist_ok=True)
    for a in APPS:
        cache = os.path.join(dl, a['folder'] + '.' + ('cab' if a['url'].endswith('.cab') else 'zip'))
        data = fetch(a['url'], cache)
        got = hashlib.sha256(data).hexdigest()
        if got != a['sha256']:
            os.remove(cache)
            raise SystemExit('%s: SHA-256 %s does not match %s: not used' % (a['folder'], got, a['sha256']))
        dest = os.path.join(out, 'Apps', a['folder'])
        if os.path.isdir(dest):
            shutil.rmtree(dest)
        os.makedirs(dest)
        if a.get('zipdir'):                             # a plain zip of the program folder
            z = zipfile.ZipFile(io.BytesIO(data))
            for n in z.namelist():
                if n.startswith(a['zipdir']) and not n.endswith('/'):
                    open(os.path.join(dest, os.path.basename(n)), 'wb').write(z.read(n))
        else:                                           # a CE install CAB (maybe inside a zip)
            cab = zipfile.ZipFile(io.BytesIO(data)).read(a['cab']) if a.get('cab') else data
            files = cabx.cab_files(cab)
            pairs = cabx.from_xml(files, files['_setup.xml'].decode('latin-1')) if '_setup.xml' in files else []
            if not pairs:
                for n in files:
                    if n.endswith('.000'):
                        pairs = cabx.from_000(files, files[n])
            for real, src in pairs:
                if real.lower().startswith('setup') and real.lower().endswith('.dll'):
                    continue                            # the installer's helper, not needed on the card
                open(os.path.join(dest, os.path.basename(real.replace('\\', '/'))), 'wb').write(files[src])
        with open(os.path.join(dest, 'app.txt'), 'w', encoding='utf-8', newline='\r\n') as f:
            f.write(a['app'])
        shutil.copy(os.path.join(HERE, 'extras', a['icon']), os.path.join(dest, 'icon.bmp'))
        n = len(os.listdir(dest))
        print('%-9s %3d files  %s' % (a['folder'], n, dest))
    print('Copy %s\\* into \\SDMMC\\Apps\\, then Home > Apps > Rescan.' % os.path.join(out, 'Apps'))


if __name__ == '__main__':
    main()
