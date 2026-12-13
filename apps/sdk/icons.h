/*
 * icons.h - draws our one icon set (Material Symbols Rounded, outlined, weight 400; Google, Apache-2.0) in every app.
 *
 * Include after "base.h", then the app's generated "icons.gen.h" (tools/icons.js renders tools/icons.txt into it):
 *     #include "../sdk/icons.h"
 *     #include "icons.gen.h"
 *     ico(dc, ICO_HOME, 24, cx, cy, fg, bg);     box size in px (one listed in icons.txt), centre, COLORREFs
 * The icon is a 4-bit alpha mask, mixed from bg to fg and copied as one block: draw it on a plain background of
 * colour bg (a tile, the page). Sizes on the 24-unit grid (24, 48, 72, 96, 120) are the sharpest; the glyph takes
 * about 5/6 of the box. New icon: pick it at https://fonts.google.com/icons (Rounded, fill off, weight 400), put
 * its SVG in third_party/material-symbols/rounded/, add a line to tools/icons.txt, run `make icons`.
 */
#ifndef ICONS_H
#define ICONS_H

typedef struct { unsigned short id, box; unsigned char x, y, w, h; unsigned int off; } IcoEnt;   /* off: first nibble */

static HANDLE (*ico_cdib)(HANDLE, const void *, UINT, void **, HANDLE, DWORD);
static int ico_tried;

static void ico_draw(const IcoEnt *tab, int n, const unsigned char *bits, HANDLE dc, int id, int box, int cx, int cy, DWORD fg, DWORD bg) {
    const IcoEnt *e = 0;
    int i, best = 1 << 30, x0, y0, w, h, x, y;
    unsigned int nb;
    unsigned char pal[16][3];
    for (i = 0; i < n; i++)
        if (tab[i].id == id) { int d = tab[i].box - box; if (d < 0) d = -d; if (d < best) { best = d; e = &tab[i]; } }
    if (!e) return;
    x0 = cx - e->box / 2 + e->x; y0 = cy - e->box / 2 + e->y; w = e->w; h = e->h;
    for (i = 0; i < 16; i++) {                          /* bg .. fg in 16 steps, DIB byte order B, G, R */
        int c;
        for (c = 0; c < 3; c++) {
            int f = (int)(fg >> (8 * c)) & 255, b = (int)(bg >> (8 * c)) & 255;
            pal[i][2 - c] = (unsigned char)((b * (15 - i) + f * i) / 15);
        }
    }
    if (!ico_tried) {                                   /* own lookup: apps that never call resolve_apis() get it too */
        HANDLE m = __imp_GetModuleHandleW(L"coredll.dll");
        ico_tried = 1;
        if (m) ico_cdib = (HANDLE (*)(HANDLE, const void *, UINT, void **, HANDLE, DWORD))__imp_GetProcAddressW(m, L"CreateDIBSection");
    }
    if (ico_cdib) {
        DWORD bi[10];
        void *pv = 0;
        HANDLE bm;
        for (i = 0; i < 10; i++) bi[i] = 0;
        bi[0] = 40; bi[1] = (DWORD)w; bi[2] = (DWORD)-h; bi[3] = 1 | 24 << 16;   /* top-down, 24 bpp, BI_RGB */
        bm = ico_cdib(dc, bi, 0, &pv, 0, 0);
        if (bm && pv) {
            unsigned char *p = (unsigned char *)pv;
            int stride = (w * 3 + 3) & ~3;
            HANDLE mdc, old;
            nb = e->off;
            for (y = 0; y < h; y++) {
                unsigned char *q = p + y * stride;
                for (x = 0; x < w; x++, nb++) {
                    int a = nb & 1 ? bits[nb >> 1] & 15 : bits[nb >> 1] >> 4;
                    q[0] = pal[a][0]; q[1] = pal[a][1]; q[2] = pal[a][2]; q += 3;
                }
            }
            mdc = __imp_CreateCompatibleDC(dc);
            if (mdc) {
                old = __imp_SelectObject(mdc, bm);
                __imp_BitBlt(dc, x0, y0, w, h, mdc, 0, 0, 0x00CC0020);   /* SRCCOPY */
                __imp_SelectObject(mdc, old);
                __imp_DeleteDC(mdc);
                __imp_DeleteObject(bm);
                return;
            }
        }
        if (bm) __imp_DeleteObject(bm);
    }
    {                                                   /* no DIB sections: solid runs where the mask is over half */
        HANDLE br = __imp_CreateSolidBrush(fg);
        RECT rc;
        nb = e->off;
        for (y = 0; y < h; y++) {
            int run = -1;
            for (x = 0; x <= w; x++, nb++) {
                int a = x < w ? (nb & 1 ? bits[nb >> 1] & 15 : bits[nb >> 1] >> 4) : 0;
                if (x == w) nb--;
                if (a >= 8 && run < 0) run = x;
                else if (a < 8 && run >= 0) {
                    rc.left = x0 + run; rc.top = y0 + y; rc.right = x0 + x; rc.bottom = y0 + y + 1;
                    __imp_FillRect(dc, &rc, br);
                    run = -1;
                }
            }
        }
        __imp_DeleteObject(br);
    }
}

#endif
