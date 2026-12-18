/* Home: Media page: shared icons, tabs, info line, menu sheet; the BT source. Part of home.c (a single translation unit: it #includes every part in order). */
/* ---- Media page, BT source: the owner's design (Dec 10, "BT screen" mock-up, 1816 x 1094 scaled to 800 x 480).
   Black, no tiles: phone + clock + unit name / PIN on top, the source names as a text row, big song / artist, time,
   outline icons (previous, mute, play-pause, Bluetooth settings, next) and the car volume as a tick bar with - / +.
   The tab row sits at y 72..116 instead of the mock-up's ~71: the unit ignores taps above y = 72. */
static int g_icon_hw = 62;
static int g_icon_on;                                  /* the next m_icon sits on a grey square (T->btn), not the page */                              /* half the width an icon takes taps in (narrower in rows of small icons) */
static DWORD m_col(int c) { return c == 1 ? T->text : c == 2 ? T->line : c == 3 ? T->accent : T->icon; }   /* m_strokes' colour codes */
static void m_icon(HANDLE dc, int id, int arg, int cx, int cy) {   /* 48 px icons from the set on the page background */
    int c = g_press >= 0 && g_btn[g_press].id == id && g_btn[g_press].arg == arg ? 1 : 0, k = -1;
    add_btn(cx - g_icon_hw, cy - 40, cx + g_icon_hw, cy + 40, id, arg);
    if (id == A_BPREV || id == A_MPREV) k = ICO_PREV;
    else if (id == A_BNEXT || id == A_MNEXT) k = ICO_NEXT;
    else if (id == A_CDKEY || id == A_RST) k = arg < 0 ? ICO_PREV : ICO_NEXT;
    else if (id == A_CMUTE) { if (g_vmute) c = 1; k = ICO_MUTE; }        /* white while the car is muted */
    else if (id == A_RSEEK) k = arg > 0 ? ICO_FFW : ICO_REW;          /* seek to the next station */
    else if (id == A_RTUNE) k = arg > 0 ? ICO_RIGHT : ICO_LEFT;       /* a small step */
    else if (id == A_RSCAN) k = ICO_PROBE;                            /* scan and store */
    else if (id == A_CARSCR) k = ICO_TV;                              /* the car's own page */
    else if (id == A_MLIST || id == A_RLIST) { if ((id == A_MLIST && g_mlist) || (id == A_RLIST && g_rlist)) c = 1; k = ICO_LIST; }
    else if (id == A_MSHUF) { if (!c) c = g_shuffle ? 1 : 2; k = ICO_SHUFFLE; }
    else if (id == A_MREP) { if (!c) c = g_repeat ? 1 : 2; k = g_repeat == 2 ? ICO_REPEAT1 : ICO_REPEAT; }
    else if (id == A_BPLAY || id == A_MPLAY) k = ICO_PLAYPAUSE;       /* one play-pause icon (owner, Dec 10) */
    else if (id == A_BSET) k = ICO_BTSET;
    if (k >= 0) ico(dc, k, 48, cx, cy, m_col(c), g_icon_on ? T->btn : T->bg);
    g_icon_on = 0;   /* the set draws play-pause small */
}
/* The frame every source page shares (BT, Radio, CD, AUX, SD, AV): black, a top line (nothing to tap up there), the
   source names as a text row (act = the SRC_A value lit), the car volume as a tick bar with - / +. */
static void m_top(HANDLE dc, const WCHAR *left, int mark, const WCHAR *right) {   /* mark 0 none, 1 tick, 2 cross (dim) */
    WCHAR t[20];
    const DWORD grey = T->dim, dimt = T->dim;
    m_brushes();
    fill(dc, 0, 0, g_sw, g_sh, mb_black);
    if (mark) ico(dc, mark == 1 ? ICO_CHECK : ICO_CLOSE, 24, 35, 28, mark == 1 ? T->icon : T->line, T->bg);
    text(dc, left, mark ? 58 : 22, 6, 320, 50, f_mhdr, mark == 2 ? dimt : grey, DT_ONE);
    clock_text(t);
    text(dc, t, 300, 4, 500, 52, f_mclk, T->text, DT_C);
    if (right) text(dc, right, 500, 6, g_sw - 22, 50, f_mhdr, grey, DT_R);
}
static void m_tabs(HANDLE dc, int act) {                 /* the sources only: Menu is the icon at the left of the volume row
                                                           (owner, Dec 18) */
    WCHAR t[12];
    int i, tw = g_sw / (NSRC - 1);
    for (i = 1; i < NSRC; i++) {
        int l = (i - 1) * tw, r = i == NSRC - 1 ? g_sw : l + tw, pr = g_press >= 0 && g_btn[g_press].id == A_SRC && g_btn[g_press].arg == SRC_A[i];
        add_btn(l, 72, r, 118, A_SRC, SRC_A[i]);
        m_upper(t, SRC_L[i], 12);
        text(dc, t, l, 72, r, 116, f_mtab, SRC_A[i] == act || pr ? T->accent : T->dim, DT_C);
    }
}
static void m_volbar(HANDLE dc) { m_volbar_at(dc, 437); }
/* the info line under the big text: a message, the volume while it changes, else def */
static void m_info(HANDLE dc, int l, int t, int r, int b, const WCHAR *def) {
    WCHAR u[24];
    if (g_banner[0] && (int)(__imp_GetTickCount() - g_banner_until) < 0) text(dc, g_banner, l, t, r, b, f_mtime, T->text, DT_C);
    else if (g_vdrag || g_vwant >= 0) { __imp_wsprintfW(u, L"VOLUME %d", g_vwant >= 0 ? g_vwant : g_vlev); text(dc, u, l, t, r, b, f_mtime, T->text, DT_C); }
    else if (def) text(dc, def, l, t, r, b, f_mtime, T->dim, DT_C);
}
static void m_big(HANDLE dc, const WCHAR *s, int t, int b) {   /* the big line (song, frequency...), smaller when too wide */
    WCHAR u[140];
    m_upper(u, s, 140);
    text(dc, u, 20, t, g_sw - 20, b, m_width(dc, u, f_song) > g_sw - 40 ? f_song2 : f_song, T->text, DT_C);
}
static void m_sub(HANDLE dc, const WCHAR *s, int t, int b) {
    WCHAR u[140];
    m_upper(u, s, 140);
    text(dc, u, 20, t, g_sw - 20, b, f_artist, T->light, DT_C);
}
static void m_tbtn(HANDLE dc, int l, int t, int r, int b, const WCHAR *label, int id, int arg, int on) {   /* outlined text button */
    WCHAR u[40];
    int pr = g_press >= 0 && g_btn[g_press].id == id && g_btn[g_press].arg == arg;
    add_btn(l, t, r, b, id, arg);
    rrect(dc, l + 2, t + 2, r - 2, b - 2, pr ? b_line : b_btn, 10);   /* dark grey, no border */
    m_upper(u, label, 40);
    text(dc, u, l, t, r, b, f_mtab, pr || on ? T->text : T->dim, DT_C);
}
/* A menu sheet (the owner's design, Dec 12): the whole screen black, the options as dark grey tiles, one column for up
   to four, two columns for more, and Cancel under them. The rows and Cancel share the height evenly (2 options:
   a third each), from y = 76 (the unit ignores taps above 72) to the bottom. A tap on Cancel or beside the tiles closes it (action id,
   arg 0); a tile is arg 1..n. Tile `check` (0-based, -1 none) has a check box showing g_ta. Nothing above y = 72. */
static void m_sheet(HANDLE dc, const WCHAR *const *opt, int n, int check, int id) {
    int i, cols = n > 4 ? 2 : 1, rows = (n + cols - 1) / cols, l = 43, r = g_sw - 43, gap = 8, t0 = 76;
    int slot = (g_sh - 8 - t0) / (rows + 1), h = slot - gap, cw = (r - l - gap * (cols - 1)) / cols, cb = t0 + rows * slot;
    add_btn(0, 0, g_sw, g_sh, id, 0);
    fill(dc, 0, 0, g_sw, g_sh, b_bg);
    for (i = 0; i < n; i++) {
        int x = l + (i % cols) * (cw + gap), t = t0 + (i / cols) * slot, pr = g_press >= 0 && g_btn[g_press].id == id && g_btn[g_press].arg == i + 1;
        add_btn(x, t, x + cw, t + h, id, i + 1);
        rrect(dc, x, t, x + cw, t + h, pr ? b_line : b_btn, 8);
        if (i == check) {                               /* check box, then the label */
            int w = m_width(dc, opt[i], f_mhdr) + 36, bx = x + (cw - w) / 2, bt = t + h / 2 - 11;
            m_box(dc, bx, bt, bx + 22, bt + 22, pr ? 1 : 0);
            if (g_ta) fill(dc, bx + 5, bt + 5, bx + 18, bt + 18, b_accent);
            text(dc, opt[i], bx + 36, t, x + cw, t + h, f_mhdr, pr || g_ta ? T->text : T->dim, DT_ONE);
        } else text(dc, opt[i], x, t, x + cw, t + h, f_mhdr, pr ? T->text : T->dim, DT_C);
    }
    text(dc, L"Cancel", l, cb, r, cb + h, f_mhdr, T->text, DT_C);
}
static void bt_media(HANDLE dc) {
    WCHAR t[140], u[140], a[24], b[24];
    const WCHAR *ph = (const WCHAR *)((BYTE *)g_phonew + 0x48), *ln = (const WCHAR *)((BYTE *)g_localw + 0x48), *pin = (const WCHAR *)((BYTE *)g_localw + 0x88);
    const WCHAR *ti = ID3_STR(0x10), *ar = ID3_STR(0x110);
    const DWORD white = T->text, grey = T->dim, light = T->light, dimt = T->dim;
    int on = bt_connected();
    (void)grey;
    /* top line (nothing to tap up here): link, phone name | clock | unit name, PIN */
    u[0] = 0;
    if (ln[0]) { wcpy(u, ln, 40); if (pin[0]) { wcpy(u + wlen(u), L"   PIN:", 10); wcpy(u + wlen(u), pin, 20); } }
    m_top(dc, !g_carknown ? L"Car app not found" : on ? (ph[0] ? ph : L"Phone") : L"No phone", on ? 1 : 2, u);
    m_tabs(dc, 1);
    /* song */
    if (!on) {
        text(dc, g_carknown ? L"NO PHONE CONNECTED" : L"CAR APP NOT FOUND", 20, 140, g_sw - 20, 210, f_song2, T->mute, DT_C);
        text(dc, L"Connect it on the phone, or Menu: Phone, Device", 20, 214, g_sw - 20, 250, f_mtab, dimt, DT_C);
    } else {
        m_upper(t, ti[0] ? ti : L"Bluetooth music", 140);
        text(dc, t, 20, 140, g_sw - 20, 218, m_width(dc, t, f_song) > g_sw - 40 ? f_song2 : f_song, white, DT_C);
        m_upper(u, ar, 140);
        text(dc, u, 20, 212, g_sw - 20, 254, f_artist, light, DT_C);
        t[0] = 0;
        if (g_blen && g_blen < 36000000u) { fmt_secs(a, g_bpos / 1000); fmt_secs(b, g_blen / 1000); __imp_wsprintfW(t, L"%s  /  %s", a, b); }
    }
    m_info(dc, 20, 252, g_sw - 20, 280, on ? t : NULL);
    /* controls */
    m_icon(dc, A_BPREV, 0, 58, 345);
    m_icon(dc, A_CMUTE, 0, 220, 345);
    m_icon(dc, A_BPLAY, 0, 400, 345);
    m_icon(dc, A_BSET, 0, 580, 345);
    m_icon(dc, A_BNEXT, 0, 742, 345);
    m_volbar(dc);
    if (g_sheet) {
        static const WCHAR *const opt[2] = { L"Default BT screen", L"Main menu" };
        m_sheet(dc, opt, 2, -1, A_SHEET);
    }
}
