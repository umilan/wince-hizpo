#!/usr/bin/env python3
"""mioapps.py - three apps from a MioPocket 4.0 folder for the card's Apps folder (docs/apps.md).

  python3 tools/mioapps.py "<card>/MioPocket 4.0 Release 68" OUT   ->  OUT/Apps/Foxit, OUT/Apps/XnView, OUT/Apps/TaskMgr

  Foxit     Foxit Reader for Windows CE (freeware, 2008): PDF reader. Files opens PDFs with it when it is there.
  XnView    XnView Pocket (freeware): image viewer with zoom and slideshow. Needs aygshel2.dll, ceshell.dll and
            commdlg.dll, which MioPocket keeps in its System folder: they go next to the exe (Windows CE looks in the
            program's own folder first), so only XnView loads them; nothing goes to \\Windows.
  TaskMgr   ITaskMgr (freeware): running programs, close one that hangs.
Nothing is committed: the files come from the owner's own MioPocket copy. Standard library only.
"""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
APPS = [
    ('Foxit', 'foxit.bmp', [('Programs/Foxit Reader/FoxitReader.exe', '')],
     'name=Foxit Reader\ndesc=PDF documents\nexe=FoxitReader.exe\n'),
    ('XnView', 'xnview.bmp', [('Programs/XnView Pocket/xnpocket.exe', ''), ('Programs/XnView Pocket/slide.exe', ''),
                              ('Programs/XnView Pocket/sk.lng', ''), ('Programs/XnView Pocket/cz.lng', ''),
                              ('System/aygshel2.dll', ''), ('System/CE4/ceshell.dll', ''), ('System/CE4/commdlg.dll', '')],
     'name=XnView\ndesc=pictures: zoom, slideshow\nexe=xnpocket.exe\n'),
    ('TaskMgr', 'taskmgr.bmp', [('Programs/ITaskMgr.exe', '')],
     'name=Task manager\ndesc=running programs\nexe=ITaskMgr.exe\n'),
]


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    src = os.path.join(sys.argv[1], 'MioAutoRun')
    if not os.path.isdir(src):
        raise SystemExit('no MioAutoRun folder in ' + sys.argv[1])
    for folder, icon, files, app in APPS:
        dest = os.path.join(sys.argv[2], 'Apps', folder)
        if os.path.isdir(dest):
            shutil.rmtree(dest)
        os.makedirs(dest)
        for f, _ in files:
            shutil.copyfile(os.path.join(src, f), os.path.join(dest, os.path.basename(f)))
        with open(os.path.join(dest, 'app.txt'), 'w', encoding='utf-8', newline='\r\n') as fh:
            fh.write(app)
        shutil.copyfile(os.path.join(HERE, 'extras', icon), os.path.join(dest, 'icon.bmp'))
        print('%-8s %d files  %s' % (folder, len(os.listdir(dest)), dest))


if __name__ == '__main__':
    main()
