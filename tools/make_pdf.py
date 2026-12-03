#!/usr/bin/env python3
"""Render a Markdown doc to PDF: Markdown -> HTML (python-markdown) -> PDF (headless Chrome).

usage: make_pdf.py input.md output.pdf
Needs: pip3 install markdown; Chrome/Chromium (set CHROME=/path/to/chrome if not found).
"""
import os, shutil, subprocess, sys, tempfile
import markdown

CSS = """
@page { size: A4; margin: 16mm 15mm; }
body { font-family: -apple-system, "Segoe UI", Helvetica, Arial, sans-serif; font-size: 10.5pt;
       line-height: 1.45; color: #1a1a1a; }
h1 { font-size: 20pt; margin: 0 0 4pt; color: #0b3d6b; border-bottom: 2pt solid #0b3d6b; padding-bottom: 4pt; }
h2 { font-size: 13.5pt; margin: 16pt 0 6pt; color: #0b3d6b; page-break-after: avoid; }
p, li { margin: 3pt 0; }
table { border-collapse: collapse; width: 100%; margin: 6pt 0; font-size: 9.5pt; page-break-inside: avoid; }
th, td { border: 0.6pt solid #b8c2cc; padding: 4pt 6pt; vertical-align: top; text-align: left; }
th { background: #e8eef4; }
code { font-family: Menlo, Consolas, monospace; font-size: 9pt; background: #f1f3f5; padding: 0 2pt; border-radius: 2pt; }
pre { background: #f1f3f5; padding: 6pt 8pt; border-radius: 3pt; font-size: 8.8pt; page-break-inside: avoid; }
pre code { background: none; padding: 0; }
ol li, ul li { page-break-inside: avoid; }
"""

def find_chrome():
    for c in [os.environ.get("CHROME"), "/opt/pw-browsers/chromium",
              "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
              "/Applications/Chromium.app/Contents/MacOS/Chromium"]:
        if c and os.path.exists(c):
            return c
    for n in ["chromium", "chromium-browser", "google-chrome", "chrome"]:
        if shutil.which(n):
            return shutil.which(n)
    sys.exit("make_pdf: Chrome/Chromium not found; set CHROME=/path/to/chrome")

def main():
    src, dst = sys.argv[1], os.path.abspath(sys.argv[2])
    body = markdown.markdown(open(src, encoding="utf-8").read(), extensions=["tables", "fenced_code"])
    html = f'<!DOCTYPE html><html><head><meta charset="utf-8"><style>{CSS}</style></head><body>{body}</body></html>'
    with tempfile.TemporaryDirectory() as d:
        page = os.path.join(d, "doc.html")
        open(page, "w", encoding="utf-8").write(html)
        subprocess.run([find_chrome(), "--headless", "--no-sandbox", "--disable-gpu",
                        "--no-pdf-header-footer", f"--print-to-pdf={dst}", "file://" + page],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    print(f"wrote {dst}")

if __name__ == "__main__":
    main()
