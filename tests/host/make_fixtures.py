#!/usr/bin/env python3
"""Create test files (images, text) under the fixture root given as argv[1]."""
import os, sys
from PIL import Image
root = sys.argv[1]
os.makedirs(f"{root}/img", exist_ok=True)
Image.new("RGBA", (123, 45)).save(f"{root}/img/a.png")
Image.new("RGB", (640, 480)).save(f"{root}/img/b.jpg", progressive=True)
Image.new("RGB", (800, 480)).save(f"{root}/img/c.bmp")
Image.new("P", (17, 9)).save(f"{root}/img/d.gif")
Image.new("RGBA", (48, 48)).save(f"{root}/img/e.ico", sizes=[(48, 48)])
Image.new("RGB", (33, 22)).save(f"{root}/img/f.bmp")
open(f"{root}/t8.ini", "w", encoding="utf-8").write("[Main]\r\nTitle=Hello Žilina\r\nX=12\tY=30\r\n")
open(f"{root}/t16.txt", "wb").write("﻿Line one\r\nČeský řádek 2\r\n".encode("utf-16-le"))
