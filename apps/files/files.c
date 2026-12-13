/*
 * files.c - Files: a touch file browser with viewers, a separate app Home starts from \SDMMC\Apps\Files\ (docs/apps.md).
 *
 * Big rows (64 px) with Phosphor icons, drag to scroll, folders first. Tap a folder to open it, Back goes up.
 *   images (jpg, png, bmp, gif)   full-screen viewer (Windows imaging.dll), Prev / Next or swipe / tap the sides
 *   text (txt, log, ini, xml...)  word-wrapped text viewer (UTF-8, UTF-16 or Latin-1), drag or Up / Down
 *   video, audio                  \SDMMC\Apps\Video\player.exe (TCPMP, `python3 tools/extras.py`) with the file
 *   pdf                           \SDMMC\Apps\Foxit\FoxitReader.exe (else Apps\PDF\PocketXpdf.exe) with the file
 *   programs (.exe), other files  an info page; a program on the SD card has a Start button
 * Only reads: nothing is written, moved or deleted (Total Commander in Apps does that).
 */
#include "../ceprobe/base.h"
#include "../sdk/homeapp.h"
#include "../sdk/icons.h"                              /* the icon set: Phosphor, regular (tools/icons.txt) */
#include "icons.gen.h"

#define CLS L"FilesAppWnd"
#define VIDEO_EXE L"\\SDMMC\\Apps\\Video\\player.exe"
#define PDF_EXE L"\\SDMMC\\Apps\\PDF\\PocketXpdf.exe"
#define FOXIT_EXE L"\\SDMMC\\Apps\\Foxit\\FoxitReader.exe"   /* preferred for PDFs when it is on the card */

enum { KD_DIR, KD_IMG, KD_TXT, KD_VID, KD_AUD, KD_PDF, KD_ZIP, KD_EXE, KD_OTHER };
enum { PG_LIST, PG_IMG, PG_TXT, PG_INFO };
enum { B_HOME, B_BACK, B_3, B_4, NB };                 /* bottom row: Home, Back, then per page (Up/Down, Prev/Next, Start) */

static const WCHAR *const IMG_EXT[] = { L"jpg", L"jpeg", L"png", L"bmp", L"gif", NULL };
static const WCHAR *const TXT_EXT[] = { L"txt", L"log", L"ini", L"xml", L"htm", L"html", L"csv", L"md", L"c", L"h",
                                        L"cfg", L"inf", L"json", L"reg", L"lst", L"srt", L"m3u", L"nmea", NULL };
static const WCHAR *const VID_EXT[] = { L"avi", L"mp4", L"m4v", L"mkv", L"wmv", L"mpg", L"mpeg", L"3gp", L"flv",
                                        L"mov", L"asf", L"vob", L"ts", NULL };
static const WCHAR *const AUD_EXT[] = { L"mp3", L"wma", L"wav", L"ogg", L"aac", L"m4a", L"flac", L"amr", NULL };
static const WCHAR *const ZIP_EXT[] = { L"zip", L"rar", L"7z", L"cab", L"gz", L"tgz", NULL };

/* ---------------- the folder listing ---------------- */
#define MAXE 2000
#define NPOOL 160000
typedef struct { DWORD name, size, ftl, fth; BYTE kind; } Ent;   /* name: offset into g_np */
static Ent g_e[MAXE];
static int g_ord[MAXE], g_n, g_more;                    /* g_more: the folder had more than MAXE entries */
static WCHAR g_np[NPOOL];
static DWORD g_pn;
static WCHAR g_cwd[MAXP] = L"\\SDMMC";

static int g_w = 800, g_h = 480, g_page = PG_LIST, g_press = -1, g_prow = -1;
static int g_top;                                       /* list: first row shown */
static WCHAR g_msg[160];                                /* info page: a note (e.g. the player is missing) */
static int g_cur = -1;                                  /* the entry (g_ord index) open in a viewer / info page */
static HANDLE f_text;

#define TOP 76
#define ROWH 64
#define BAR_T (g_h - 80)
#define BAR_B (g_h - 12)
static int nrows(void) { return (BAR_T - 4 - TOP) / ROWH; }

static const WCHAR *ename(int i) { return g_np + g_e[g_ord[i]].name; }
static int kind_of(const WCHAR *n, DWORD attr) {
    if (attr & 0x10) return KD_DIR;
    if (ext_in(n, IMG_EXT)) return KD_IMG;
    if (ext_in(n, TXT_EXT)) return KD_TXT;
    if (ext_in(n, VID_EXT)) return KD_VID;
    if (ext_in(n, AUD_EXT)) return KD_AUD;
    if (wieq(wext(n), L"pdf")) return KD_PDF;
    if (ext_in(n, ZIP_EXT)) return KD_ZIP;
    if (wieq(wext(n), L"exe")) return KD_EXE;
    return KD_OTHER;
}
static int ent_less(int a, int b) {                    /* folders first, then by name (case-insensitive) */
    Ent *x = &g_e[a], *y = &g_e[b];
    int dx = x->kind == KD_DIR, dy = y->kind == KD_DIR;
    if (dx != dy) return dx > dy;
    return wicmp(g_np + x->name, g_np + y->name) < 0;
}
static void load_dir(void) {
    WIN32_FIND_DATAW fd;
    WCHAR pat[MAXP];
    HANDLE h;
    int gap, i, j;
    g_n = 0; g_pn = 0; g_more = 0; g_top = 0;
    path_join(pat, g_cwd, L"*");
    h = __imp_FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE) {
        do {
            int len = wlen(fd.name);
            if (fd.name[0] == '.' && (!fd.name[1] || (fd.name[1] == '.' && !fd.name[2]))) continue;
            if (g_n >= MAXE || g_pn + len + 1 > NPOOL) { g_more = 1; break; }
            g_e[g_n].name = g_pn;
            wcpy(g_np + g_pn, fd.name, len + 1);
            g_pn += len + 1;
            g_e[g_n].size = fd.sizeLow;
            g_e[g_n].ftl = fd.ft[4]; g_e[g_n].fth = fd.ft[5];
            g_e[g_n].kind = (BYTE)kind_of(fd.name, fd.attr);
            g_ord[g_n] = g_n;
            g_n++;
        } while (__imp_FindNextFileW(h, &fd));
        __imp_FindClose(h);
    }
    for (gap = g_n / 2; gap > 0; gap /= 2)              /* shell sort of the index */
        for (i = gap; i < g_n; i++) {
            int t = g_ord[i];
            for (j = i; j >= gap && ent_less(t, g_ord[j - gap]); j -= gap) g_ord[j] = g_ord[j - gap];
            g_ord[j] = t;
        }
}
static void cur_path(WCHAR *p) { path_join(p, g_cwd, ename(g_cur)); }

/* ---------------- images (Windows imaging.dll, BMP fallback) ---------------- */
typedef struct { DWORD d1; WORD d2, d3; BYTE d4[8]; } GUID;
static const GUID CLSID_ImagingFactory = { 0x327ABDA8, 0x072B, 0x11D3, { 0x9D, 0x7B, 0x00, 0x00, 0xF8, 0x1E, 0xF3, 0x2E } };
static const GUID IID_IImagingFactory = { 0x327ABDA7, 0x072B, 0x11D3, { 0x9D, 0x7B, 0x00, 0x00, 0xF8, 0x1E, 0xF3, 0x2E } };
static void *g_fac;
static int g_fac_tried;
#define VFN(obj, idx) ((*(void ***)(obj))[idx])
static HANDLE g_ibmp;                                   /* the decoded image, fitted to the screen */
static int g_iw, g_ih, g_iok, g_iload;                  /* g_iload: decode at the next paint */

static void fit(int w, int h, int aw, int ah, int *dw, int *dh) {
    if (w <= aw && h <= ah) { *dw = w; *dh = h; if (w * 2 <= aw && h * 2 <= ah) { *dw = w * 2; *dh = h * 2; } }
    else if (w * ah > h * aw) { *dw = aw; *dh = h * aw / w; }
    else { *dh = ah; *dw = w * ah / h; }
    if (*dw < 1) *dw = 1;
    if (*dh < 1) *dh = 1;
}
static int draw_image_fit(HANDLE mdc, const WCHAR *path, int aw, int ah) {
    int w = 0, h = 0, dw, dh, ok = 0;
    if (!g_fac_tried && p_CoCreateInstance) {
        g_fac_tried = 1;
        if (p_CoInitializeEx) p_CoInitializeEx(NULL, 0);
        if (p_CoCreateInstance(&CLSID_ImagingFactory, NULL, 1, &IID_IImagingFactory, &g_fac) != 0) g_fac = NULL;
    }
    if (g_fac) {
        void *img = NULL;
        if (((LONG (*)(void *, const WCHAR *, void **))VFN(g_fac, 4))(g_fac, path, &img) == 0 && img) {
            DWORD info[16];
            RECT dst;
            memset(info, 0, sizeof info);
            if (((LONG (*)(void *, void *))VFN(img, 4))(img, info) == 0) { w = (int)info[5]; h = (int)info[6]; }
            if (w > 0 && h > 0) {
                fit(w, h, aw, ah, &dw, &dh);
                dst.left = (aw - dw) / 2; dst.top = (ah - dh) / 2; dst.right = dst.left + dw; dst.bottom = dst.top + dh;
                ok = ((LONG (*)(void *, HANDLE, const RECT *, const RECT *))VFN(img, 6))(img, mdc, &dst, NULL) == 0;
            }
            ((DWORD (*)(void *))VFN(img, 2))(img);
        }
    }
    if (!ok && p_SHLoadDIBitmap && wieq(wext(path), L"bmp")) {
        HANDLE hb = p_SHLoadDIBitmap(path);
        if (hb) {
            DWORD bm[6];
            HANDLE sdc = __imp_CreateCompatibleDC(mdc), so;
            memset(bm, 0, sizeof bm);
            if (p_GetObjectW) p_GetObjectW(hb, 24, bm);
            w = (int)bm[1]; h = (int)bm[2];
            so = __imp_SelectObject(sdc, hb);
            if (w > 0 && h > 0) {
                fit(w, h, aw, ah, &dw, &dh);
                if (p_StretchBlt && (dw != w || dh != h)) p_StretchBlt(mdc, (aw - dw) / 2, (ah - dh) / 2, dw, dh, sdc, 0, 0, w, h, 0x00CC0020);
                else __imp_BitBlt(mdc, (aw - w) / 2, (ah - h) / 2, w, h, sdc, 0, 0, 0x00CC0020);
                ok = 1;
            }
            __imp_SelectObject(sdc, so);
            __imp_DeleteDC(sdc);
            __imp_DeleteObject(hb);
        }
    }
    g_iw = w; g_ih = h;
    return ok;
}
static void image_decode(HANDLE dc) {                  /* into g_ibmp, w x BAR_T - 8 */
    WCHAR p[MAXP];
    HANDLE mdc, old;
    int ah = BAR_T - 8;
    g_iload = 0;
    if (g_ibmp) { __imp_DeleteObject(g_ibmp); g_ibmp = NULL; }
    g_ibmp = __imp_CreateCompatibleBitmap(dc, g_w, ah);
    if (!g_ibmp) { g_iok = 0; return; }
    mdc = __imp_CreateCompatibleDC(dc);
    old = __imp_SelectObject(mdc, g_ibmp);
    ha_fill(mdc, 0, 0, g_w, ah, HA.bg);
    cur_path(p);
    g_iok = draw_image_fit(mdc, p, g_w, ah);
    __imp_SelectObject(mdc, old);
    __imp_DeleteDC(mdc);
}
static int step_image(int d) {                         /* the next / previous image of the folder (wraps around) */
    int i = g_cur, k;
    for (k = 0; k < g_n; k++) {
        i = (i + d + g_n) % g_n;
        if (g_e[g_ord[i]].kind == KD_IMG) { g_cur = i; g_iload = 1; return 1; }
    }
    return 0;
}
static void image_pos(int *pos, int *all) {
    int i;
    *pos = *all = 0;
    for (i = 0; i < g_n; i++) if (g_e[g_ord[i]].kind == KD_IMG) { (*all)++; if (i == g_cur) *pos = *all; }
}

/* ---------------- text ---------------- */
#define TMAX 131072                                     /* characters shown (the file's start) */
#define LMAX 12000                                      /* wrapped lines */
#define TLH 28                                          /* line height */
static WCHAR g_t[TMAX + 1];
static int g_tn, g_tcut;                                /* characters; 1: the file is longer */
static int g_ls[LMAX + 1], g_nl, g_wdone, g_ttop;       /* line starts, lines wrapped so far, all wrapped, first line shown */
static DWORD g_rd[TMAX / 2 + 4];                        /* raw bytes (DWORD-aligned buffer) */

static int utf8_ok(const BYTE *b, int n) {
    int i = 0, k;
    while (i < n) {
        BYTE c = b[i];
        if (c < 0x80) { i++; continue; }
        k = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC2 ? 1 : -1;
        if (k < 0) return 0;
        if (i + k >= n) return 1;                       /* cut at the end of the buffer: fine */
        while (k--) if ((b[++i] & 0xC0) != 0x80) return 0;
        i++;
    }
    return 1;
}
static void text_load(void) {
    WCHAR p[MAXP];
    BYTE *b = (BYTE *)g_rd;
    HANDLE h;
    int n = 0, i = 0, o = 0;
    DWORD sz;
    g_tn = 0; g_nl = 0; g_wdone = 0; g_ttop = 0; g_tcut = 0;
    cur_path(p);
    h = fopen_r(p);
    if (h == INVALID_HANDLE) { g_t[0] = 0; return; }
    sz = __imp_GetFileSize(h, NULL);
    n = read_at(h, 0, b, sizeof g_rd - 4);
    __imp_CloseHandle(h);
    if (n < 0) n = 0;
    g_tcut = sz != 0xFFFFFFFFu && sz > (DWORD)n;
    if (n >= 2 && b[0] == 0xFF && b[1] == 0xFE) {        /* UTF-16 LE */
        for (i = 2; i + 1 < n && o < TMAX; i += 2) g_t[o++] = (WCHAR)(b[i] | b[i + 1] << 8);
    } else {
        int u8;
        if (n >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) i = 3;
        u8 = utf8_ok(b + i, n - i);
        while (i < n && o < TMAX) {
            DWORD c = b[i++];
            if (u8 && c >= 0xC0) {
                int k = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
                c &= k == 3 ? 7 : k == 2 ? 15 : 31;
                while (k-- && i < n) c = c << 6 | (b[i++] & 0x3F);
                if (c > 0xFFFF) c = '?';
            }
            g_t[o++] = (WCHAR)c;
        }
    }
    for (i = n = 0; i < o; i++) {                       /* \r\n -> \n, tabs -> space, other controls out */
        WCHAR c = g_t[i];
        if (c == '\r') { if (i + 1 < o && g_t[i + 1] == '\n') continue; c = '\n'; }
        if (c == '\t') c = ' ';
        if (c < 32 && c != '\n') continue;
        g_t[n++] = c;
    }
    g_tn = n;
    g_t[n] = 0;
}
static int text_w(HANDLE dc, const WCHAR *s, int n) {
    RECT rc;
    rc.left = rc.top = 0; rc.right = 4000; rc.bottom = 100;
    __imp_DrawTextW(dc, s, n, &rc, 0x0420 | 0x0800);    /* CALCRECT | SINGLELINE | NOPREFIX */
    return rc.right;
}
static void text_wrap(HANDLE dc, int upto) {           /* wrap more lines until line `upto` exists (or the end) */
    int aw = g_w - 48;
    __imp_SelectObject(dc, f_text);
    if (!g_nl) { g_ls[0] = 0; g_nl = 1; }
    while (!g_wdone && g_nl <= upto && g_nl < LMAX) {
        int s = g_ls[g_nl - 1], e = s, lo, hi, k, nx;
        while (e < g_tn && g_t[e] != '\n') e++;
        if (e == s || text_w(dc, g_t + s, e - s) <= aw) nx = e + 1;
        else {
            lo = 1; hi = e - s;                         /* the most characters that fit */
            while (lo < hi) { int m = (lo + hi + 1) / 2; if (text_w(dc, g_t + s, m) <= aw) lo = m; else hi = m - 1; }
            k = lo;
            while (k > 1 && g_t[s + k] != ' ' && g_t[s + k - 1] != ' ') k--;   /* back to a space */
            if (k <= 1) k = lo;
            nx = s + k;
            while (nx < e && g_t[nx] == ' ') nx++;
        }
        if (nx >= g_tn) { g_wdone = 1; break; }
        g_ls[g_nl++] = nx;
    }
    if (g_nl >= LMAX) g_wdone = 1;
    g_ls[g_nl] = g_tn + 1;
}
static int text_rows(void) { return (BAR_T - 4 - TOP) / TLH; }

/* ---------------- opening things ---------------- */
static int start(const WCHAR *exe, const WCHAR *file) {   /* 1: started (and we stepped aside) */
    PROCESS_INFORMATION pi;
    WCHAR args[MAXP + 4];
    args[0] = 0;
    if (file) { wcpy(args, L"\"", 4); wcat(args, file, MAXP + 2); wcat(args, L"\"", MAXP + 4); }
    memset(&pi, 0, sizeof pi);
    if (!__imp_CreateProcessW(exe, file ? args : NULL, NULL, NULL, 0, 0, NULL, NULL, NULL, &pi)) {
        __imp_wsprintfW(g_msg, L"Could not start it (error %u).", __imp_GetLastError());
        return 0;
    }
    if (pi.hThread) __imp_CloseHandle(pi.hThread);
    if (pi.hProcess) __imp_CloseHandle(pi.hProcess);
    ha_hide();                                          /* its window comes to the front; NAVI brings Home back */
    return 1;
}
static void open_entry(int i) {
    WCHAR p[MAXP];
    int k = g_e[g_ord[i]].kind;
    path_join(p, g_cwd, ename(i));
    g_msg[0] = 0;
    if (k == KD_DIR) { wcpy(g_cwd, p, MAXP); load_dir(); return; }
    g_cur = i;
    if (k == KD_IMG) { g_page = PG_IMG; g_iload = 1; return; }
    if (k == KD_TXT) { g_page = PG_TXT; text_load(); return; }
    if (k == KD_VID || k == KD_AUD || k == KD_PDF) {
        const WCHAR *exe = k == KD_PDF ? (__imp_GetFileAttributesW(FOXIT_EXE) != 0xFFFFFFFFu ? FOXIT_EXE : PDF_EXE) : VIDEO_EXE;
        if (__imp_GetFileAttributesW(exe) == 0xFFFFFFFFu)
            wcpy(g_msg, k == KD_PDF ? L"No PDF reader on the SD card (Apps\\Foxit or Apps\\PDF)."
                                    : L"The video player is not on the SD card (Apps\\Video).", 160);
        else if (start(exe, p)) return;
    }
    g_page = PG_INFO;
}
static void go_back(void) {
    if (g_page != PG_LIST) {
        if (g_ibmp) { __imp_DeleteObject(g_ibmp); g_ibmp = NULL; }
        g_page = PG_LIST;
        if (g_cur >= 0 && (g_cur < g_top || g_cur >= g_top + nrows())) g_top = g_cur;   /* keep it in view */
        return;
    }
    if (g_cwd[0] == '\\' && !g_cwd[1]) return;
    {   /* up one folder, with the folder we came from in view */
        WCHAR from[MAXP];
        int i;
        wcpy(from, wbase(g_cwd), MAXP);
        path_parent(g_cwd);
        load_dir();
        for (i = 0; i < g_n; i++) if (wieq(ename(i), from)) { g_top = i > 1 ? i - 1 : 0; break; }
    }
}

static int on_sd(void) { return wstarts_i(g_cwd, L"\\SDMMC\\") || wieq(g_cwd, L"\\SDMMC"); }   /* the car's own
                                                          programs (\Windows, flash) are never started from here */

/* ---------------- drawing ---------------- */
static int clamp_top(int t, int n, int rows) { if (t > n - rows) t = n - rows; if (t < 0) t = 0; return t; }
static void bar(HANDLE dc, const WCHAR *l3, const WCHAR *l4, const WCHAR *info) {
    static const WCHAR *const L0[2] = { L"Home", L"Back" };
    int i, bw = 150;
    for (i = 0; i < NB; i++) {
        const WCHAR *l = i < 2 ? L0[i] : i == 2 ? l3 : l4;
        if (l) ha_button(dc, 12 + i * (bw + 8), BAR_T, 12 + i * (bw + 8) + bw, BAR_B, l, g_press == i, 0);
    }
    if (info) ha_text(dc, info, 12 + 4 * (bw + 8), BAR_T, g_w - 16, BAR_B, HA_F_SMALL, HA.dim, 0x8826);
}
static int bar_at(int x, int y) {
    int i, bw = 150;
    if (y < BAR_T || y >= BAR_B + 8) return -1;
    for (i = 0; i < NB; i++) if (x >= 12 + i * (bw + 8) && x < 12 + i * (bw + 8) + bw) return i;
    return -1;
}
static int ico_kind(int k) {
    static const int K[] = { ICO_FOLDER, ICO_FIMAGE, ICO_FTEXT, ICO_FVIDEO, ICO_FAUDIO, ICO_FPDF, ICO_FZIP, ICO_FAPP, ICO_FILE };
    return K[k];
}
static void fmt_date(WCHAR *o, DWORD ftl, DWORD fth) {
    SYSTEMTIME st;
    DWORD ft[2];
    ft[0] = ftl; ft[1] = fth;
    o[0] = 0;
    if ((ftl || fth) && p_FileTimeToSystemTime && p_FileTimeToSystemTime(ft, &st)) __imp_wsprintfW(o, L"%d.%d.%d", st.day, st.month, st.year);
}
static void folder_title(WCHAR *t) {
    if (g_cwd[0] == '\\' && !g_cwd[1]) wcpy(t, L"The unit", 48);
    else if (wieq(g_cwd, L"\\SDMMC")) wcpy(t, L"SD card", 48);
    else wcpy(t, wbase(g_cwd), 48);
}
static void paint_list(HANDLE dc) {
    WCHAR t[MAXP], d[40];
    int i, rows = nrows();
    folder_title(t);
    __imp_wsprintfW(d, g_more ? L"%d+ items" : g_n == 1 ? L"%d item" : L"%d items", g_n);
    ha_top(dc, g_w, t, d);
    ha_text(dc, g_cwd, 22, 46, g_w - 22, 72, HA_F_SMALL, HA.mute, HA_DT_L);
    g_top = clamp_top(g_top, g_n, rows);
    if (!g_n) ha_text(dc, L"Empty folder", 0, TOP, g_w, BAR_T, HA_F_HDR, HA.dim, HA_DT_C);
    for (i = 0; i < rows && g_top + i < g_n; i++) {
        int k = g_top + i, y = TOP + i * ROWH, pr = g_prow == k;
        Ent *e = &g_e[g_ord[k]];
        DWORD under = pr ? HA.line : HA.bg;
        if (pr) ha_tile(dc, 8, y + 2, g_w - 8, y + ROWH - 2, HA.line);
        ico(dc, ico_kind(e->kind), 36, 44, y + ROWH / 2, e->kind == KD_DIR ? HA.text : HA.light, under);
        ha_text(dc, ename(k), 80, y, g_w - 230, y + ROWH, HA_F_HDR, HA.text, HA_DT_L);
        fmt_date(d, e->ftl, e->fth);
        if (e->kind != KD_DIR) {
            WCHAR s[24];
            fmt_size(s, e->size);
            wcpy(t, s, 40);
            if (d[0]) { wcat(t, L"  \x00B7  ", 40); wcat(t, d, 40); }
        } else wcpy(t, d, 40);
        ha_text(dc, t, g_w - 230, y, g_w - 24, y + ROWH, HA_F_SMALL, HA.dim, 0x8826);
        if (!pr && i < rows - 1 && k < g_n - 1) ha_fill(dc, 80, y + ROWH - 1, g_w - 16, y + ROWH, HA.track);
    }
    if (g_n > rows) {                                   /* where we are in a long folder */
        int h = BAR_T - 8 - TOP, th = h * rows / g_n, ty = TOP + h * g_top / g_n;
        if (th < 24) th = 24;
        ha_fill(dc, g_w - 6, ty, g_w - 2, ty + th, HA.line);
    }
    bar(dc, L"Up", L"Down", NULL);
}
static void paint_image(HANDLE dc) {
    WCHAR t[40];
    int pos, all;
    if (g_iload) image_decode(dc);
    if (g_ibmp && g_iok) {
        HANDLE mdc = __imp_CreateCompatibleDC(dc), old = __imp_SelectObject(mdc, g_ibmp);
        __imp_BitBlt(dc, 0, 0, g_w, BAR_T - 8, mdc, 0, 0, 0x00CC0020);
        __imp_SelectObject(mdc, old);
        __imp_DeleteDC(mdc);
    } else {
        ha_top(dc, g_w, ename(g_cur), NULL);
        ha_text(dc, L"This picture could not be opened.", 0, TOP, g_w, BAR_T, HA_F_HDR, HA.dim, HA_DT_C);
    }
    image_pos(&pos, &all);
    __imp_wsprintfW(t, L"%d / %d", pos, all);
    bar(dc, all > 1 ? L"Prev" : NULL, all > 1 ? L"Next" : NULL, t);
}
static void paint_text(HANDLE dc) {
    WCHAR t[48];
    int rows = text_rows(), i;
    text_wrap(dc, g_ttop + rows + 1);
    if (g_ttop > g_nl - rows) g_ttop = g_nl - rows;
    if (g_ttop < 0) g_ttop = 0;
    if (g_wdone) __imp_wsprintfW(t, L"line %d / %d", g_ttop + 1, g_nl);
    else __imp_wsprintfW(t, L"line %d", g_ttop + 1);
    ha_top(dc, g_w, ename(g_cur), t);
    if (!g_tn) ha_text(dc, L"Empty file", 0, TOP, g_w, BAR_T, HA_F_HDR, HA.dim, HA_DT_C);
    for (i = 0; i < rows && g_ttop + i < g_nl; i++) {
        int s = g_ls[g_ttop + i], e = g_ls[g_ttop + i + 1];
        RECT rc;
        while (e > s && (e > g_tn || g_t[e - 1] == '\n' || g_t[e - 1] == ' ')) e--;
        rc.left = 24; rc.top = TOP + i * TLH; rc.right = g_w - 20; rc.bottom = rc.top + TLH;
        __imp_SelectObject(dc, f_text);
        __imp_SetBkMode(dc, 1);
        __imp_SetTextColor(dc, HA.light);
        __imp_DrawTextW(dc, g_t + s, e - s, &rc, 0x0824);    /* SINGLELINE | VCENTER | NOPREFIX */
    }
    if (g_wdone && g_ttop + rows >= g_nl && g_tcut)
        ha_text(dc, L"(the rest of this file is not shown: it is too long)", 24, TOP + (g_nl - g_ttop) * TLH, g_w - 20,
                TOP + (g_nl - g_ttop + 1) * TLH, HA_F_SMALL, HA.dim, HA_DT_L);
    bar(dc, L"Up", L"Down", NULL);
}
static void paint_info(HANDLE dc) {
    WCHAR t[MAXP], d[40];
    Ent *e = &g_e[g_ord[g_cur]];
    static const WCHAR *const KN[] = { L"Folder", L"Picture", L"Text", L"Video", L"Audio", L"PDF document", L"Archive",
                                       L"Program", L"File" };
    ha_top(dc, g_w, KN[e->kind], NULL);
    ico(dc, ico_kind(e->kind), 96, g_w / 2, TOP + 56, HA.text, HA.bg);
    ha_text(dc, ename(g_cur), 24, TOP + 112, g_w - 24, TOP + 156, HA_F_SUB, HA.text, HA_DT_C);
    fmt_size(t, e->size);
    fmt_date(d, e->ftl, e->fth);
    if (d[0]) { wcat(t, L"  \x00B7  ", MAXP); wcat(t, d, MAXP); }
    ha_text(dc, t, 24, TOP + 160, g_w - 24, TOP + 190, HA_F_HDR, HA.dim, HA_DT_C);
    cur_path(t);
    ha_text(dc, t, 24, TOP + 194, g_w - 24, TOP + 222, HA_F_SMALL, HA.mute, HA_DT_C);
    if (g_msg[0]) ha_text(dc, g_msg, 24, TOP + 238, g_w - 24, TOP + 272, HA_F_HDR, HA.light, HA_DT_C);
    if (e->kind == KD_EXE && !on_sd()) ha_text(dc, L"Only programs on the SD card start from here.", 24, TOP + 238, g_w - 24,
                                               TOP + 272, HA_F_SMALL, HA.dim, HA_DT_C);
    bar(dc, e->kind == KD_EXE && on_sd() ? L"Start" : NULL, NULL, NULL);
}
static void paint(HANDLE dc) {
    ha_fill(dc, 0, 0, g_w, g_h, HA.bg);
    if (g_page == PG_IMG) paint_image(dc);
    else if (g_page == PG_TXT) paint_text(dc);
    else if (g_page == PG_INFO) paint_info(dc);
    else paint_list(dc);
}

/* ---------------- touch ---------------- */
static int g_dx0, g_dy0, g_drag, g_top0;
static void press_btn(int b) {
    if (b == B_HOME) { ha_home(); return; }
    if (b == B_BACK) { go_back(); return; }
    if (g_page == PG_LIST) { int r = nrows() - 1; g_top = clamp_top(g_top + (b == B_3 ? -r : r), g_n, nrows()); }
    else if (g_page == PG_TXT) {
        int r = text_rows() - 1;
        g_ttop += b == B_3 ? -r : r;
        if (g_ttop < 0) g_ttop = 0;
    } else if (g_page == PG_IMG) step_image(b == B_3 ? -1 : 1);
    else if (g_page == PG_INFO && b == B_3 && g_e[g_ord[g_cur]].kind == KD_EXE && on_sd()) { WCHAR p[MAXP]; cur_path(p); start(p, NULL); }
}
static void on_down(int x, int y) {
    g_dx0 = x; g_dy0 = y; g_drag = 0;
    g_top0 = g_page == PG_TXT ? g_ttop : g_top;
    g_press = bar_at(x, y);
    g_prow = -1;
    if (g_press < 0 && g_page == PG_LIST && y >= TOP && y < TOP + nrows() * ROWH) {
        int k = g_top + (y - TOP) / ROWH;
        if (k < g_n) g_prow = k;
    }
}
static void on_move(int x, int y) {
    int dy = y - g_dy0;
    (void)x;
    if (g_press >= 0) return;
    if (!g_drag && (dy > 14 || dy < -14) && (g_page == PG_LIST || g_page == PG_TXT)) { g_drag = 1; g_prow = -1; }
    if (!g_drag) return;
    if (g_page == PG_LIST) g_top = clamp_top(g_top0 - (dy + (dy > 0 ? ROWH / 2 : -ROWH / 2)) / ROWH, g_n, nrows());
    else { g_ttop = g_top0 - dy / TLH; if (g_ttop < 0) g_ttop = 0; }
}
static void on_up(int x, int y) {
    int b = bar_at(x, y), was = g_press, row = g_prow, dx = x - g_dx0;
    g_press = -1; g_prow = -1;
    if (was >= 0) { if (b == was) press_btn(b); return; }
    if (g_drag) return;
    if (g_page == PG_LIST && row >= 0 && y >= TOP && g_top + (y - TOP) / ROWH == row) { open_entry(row); return; }
    if (g_page == PG_IMG && y < BAR_T) {                /* swipe, or tap the left / right third */
        if (dx < -80) step_image(1);
        else if (dx > 80) step_image(-1);
        else if (x < g_w / 3) step_image(-1);
        else if (x > g_w * 2 / 3) step_image(1);
    }
}

static LRESULT wndproc(HANDLE hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    int x, y;
    ha_touch(lp, &x, &y);
    switch (msg) {
    case 0x000F: {                                      /* WM_PAINT: into a bitmap, then one copy */
        PAINTSTRUCT ps;
        HANDLE dc = __imp_BeginPaint(hwnd, &ps), mdc = __imp_CreateCompatibleDC(dc), bm = __imp_CreateCompatibleBitmap(dc, g_w, g_h), old;
        old = __imp_SelectObject(mdc, bm);
        paint(mdc);
        __imp_BitBlt(dc, 0, 0, g_w, g_h, mdc, 0, 0, 0x00CC0020);
        __imp_SelectObject(mdc, old);
        __imp_DeleteObject(bm);
        __imp_DeleteDC(mdc);
        __imp_EndPaint(hwnd, &ps);
        return 0;
    }
    case 0x0014: return 1;
    case 0x0201: on_down(x, y); __imp_InvalidateRect(hwnd, NULL, 0); return 0;
    case 0x0200: if (wp & 1) { on_move(x, y); __imp_InvalidateRect(hwnd, NULL, 0); } return 0;
    case 0x0202: on_up(x, y); __imp_InvalidateRect(hwnd, NULL, 0); return 0;
    case 0x0113: ha_tick(); return 0;
    case HA_WM_APPSHOW: ha_show(); return 0;
    case 0x0002: __imp_PostQuitMessage(0); return 0;
    }
    return __imp_DefWindowProcW(hwnd, msg, wp, lp);
}

__attribute__((section(".text.entry")))
int entry(HANDLE hInst, HANDLE hPrev, WCHAR *cmdline, int show) {
    MSG m;
    HANDLE inst;
    (void)hPrev; (void)cmdline; (void)show;
    if (!ha_start(CLS)) return 0;
    inst = __imp_GetModuleHandleW(NULL);
    if (!inst) inst = hInst;
    g_w = __imp_GetSystemMetrics(0); g_h = __imp_GetSystemMetrics(1);
    if (g_w < 320) g_w = 800;
    if (g_h < 240) g_h = 480;
    ha_fonts();
    f_text = ha_font(20, 0);
    if (__imp_GetFileAttributesW(g_cwd) == 0xFFFFFFFFu) wcpy(g_cwd, L"\\", MAXP);
    load_dir();
    if (!ha_window(CLS, L"Files", wndproc, inst)) return 1;
    __imp_SetTimer(ha_hwnd, 1, 100, NULL);
    while (__imp_GetMessageW(&m, NULL, 0, 0) > 0) {
        __imp_TranslateMessage(&m);
        __imp_DispatchMessageW(&m);
    }
    return 0;
}
