/* Home: Media page: radio. Part of home.c (a single translation unit: it #includes every part in order). */
/* ---- Radio (the owner's design, Dec 12): Home's own FM station list on the right (tap = tune), the station's logo,
   name and kind on the left, then previous / settings / mute / list / next station. Home tunes the car with its own
   keys and checks the frequency after each one (tune_tick): a preset when the car has the station on one, else seek
   toward it while far, then single steps. The settings sheet scans the band into the list, resets it to the owner's
   list, switches to AM / FM and turns traffic info (RDS) on / off. AM keeps a plain frequency page. ---- */
typedef struct { WORD f; const WCHAR *name, *kind, *logo; int def; } Station;   /* def: in the default list */
static const Station KNOWN[] = {                       /* the owner's list (Bratislava) and Vienna's stations nearby */
    { 8930, L"Rádio_FM", L"alternative / indie / electronic", L"radio_fm", 1 },
    { 8990, L"Radio Wien", L"regional, Vienna", L"radio_wien", 1 },
    { 9200, L"Ö1", L"culture / news / classical", L"oe1", 1 },
    { 9380, L"Rádio Lumen", L"Christian / talk", L"radio_lumen", 1 },
    { 9430, L"Fun Rádio", L"pop / hits", L"fun_radio", 1 },
    { 9660, L"Rádio Slovensko", L"news / talk", L"radio_slovensko", 1 },
    { 9930, L"Rádio Regina Západ", L"regional, western Slovakia", L"radio_regina_zapad", 1 },
    { 9990, L"Hitradio Ö3", L"pop / hits", L"oe3", 1 },
    { 10180, L"Rádio Vlna", L"oldies / hits", L"radio_vlna", 1 },
    { 10380, L"FM4", L"alternative / indie", L"fm4", 1 },
    { 10440, L"Rádio Devín", L"culture / arts / classical", L"radio_devin", 1 },
    { 10480, L"Europa 2", L"hits / dance", L"europa_2", 1 },
    { 10580, L"Kronehit", L"hits", L"kronehit", 1 },
    { 10660, L"Rádio Melody", L"pop / hits", L"radio_melody", 1 },
    { 10760, L"Rádio Expres", L"news / pop / hits", L"radio_expres", 1 },
    /* known names and logos for stations a scan may find (not in the default list) */
    { 9330, L"R\u00e1dio Viva", L"pop / hits", L"radio_viva", 0 },
    { 9490, L"R\u00e1dio Viva", L"pop / hits", L"radio_viva", 0 },
    { 10110, L"R\u00e1dio Viva", L"pop / hits", L"radio_viva", 0 },
};
#define NKNOWN (int)(sizeof KNOWN / sizeof KNOWN[0])
#define RL_L 390                                        /* the station list: x from RL_L */
static HANDLE g_logo[NKNOWN];
static BYTE g_logo_try[NKNOWN];
static int g_rscroll;
static int known_at(DWORD f) { int i; for (i = 0; i < NKNOWN; i++) if (KNOWN[i].f == f) return i; return -1; }
static void st_default(void) { int i; g_nst = 0; for (i = 0; i < NKNOWN; i++) if (KNOWN[i].def) g_stf[g_nst++] = KNOWN[i].f; }
static void st_ready(void) { if (g_nst < 0) st_default(); }
static int st_index(DWORD f) { int i; for (i = 0; i < g_nst; i++) if (g_stf[i] == f) return i; return -1; }
static void st_name(WCHAR *t, DWORD f) {               /* "Fun Rádio", or "FM 95.1" for a station not in KNOWN */
    int k = known_at(f);
    WCHAR fq[16];
    if (k >= 0) { wcpy(t, KNOWN[k].name, 40); return; }
    radio_ftext(fq, f, 1);
    __imp_wsprintfW(t, L"FM %s", fq);
}
static HANDLE logo_get(int k) {                         /* \SDMMC\Home\Radio\<logo>.bmp, loaded once */
    WCHAR p[MAXP], nm[40];
    if (k < 0 || !p_SHLoadDIBitmap) return NULL;
    if (!g_logo_try[k]) {
        g_logo_try[k] = 1;
        __imp_wsprintfW(nm, L"Radio\\%s.bmp", KNOWN[k].logo);
        path_join(p, g_dir, nm);
        if (exists(p)) { g_logo[k] = p_SHLoadDIBitmap(p); if (!g_logo[k]) LOG(LV_WARN, L"Radio: %s is not a BMP Windows CE can read", p); }
    }
    return g_logo[k];
}
static void draw_logo(HANDLE dc, DWORD f, int l, int t, int r, int b) {   /* the logo in a rounded box, else the name */
    HANDLE bm = logo_get(known_at(f));
    BMPINFO_ bi;
    rrect(dc, l, t, r, b, b_line, 14);
    rrect(dc, l + 2, t + 2, r - 2, b - 2, b_bg, 12);
    if (bm && p_GetObjectW && p_StretchBlt && p_GetObjectW(bm, sizeof bi, &bi) && bi.w > 0 && bi.h != 0) {
        int bh = bi.h < 0 ? -bi.h : bi.h, mw = r - l - 4, mh = b - t - 4, w = mw, h = mh;   /* 96 x 96 logos: 1:1 */
        HANDLE mdc = __imp_CreateCompatibleDC(dc), old;
        if (bi.w * mh > bh * mw) h = bh * mw / bi.w; else w = bi.w * mh / bh;   /* fit, keep the shape */
        if (mdc) {
            old = __imp_SelectObject(mdc, bm);
            p_StretchBlt(dc, (l + r - w) / 2, (t + b - h) / 2, w, h, mdc, 0, 0, bi.w, bh, 0x00CC0020);
            __imp_SelectObject(mdc, old);
            __imp_DeleteDC(mdc);
            return;
        }
    }
    {   WCHAR n[40];
        st_name(n, f);
        text(dc, n, l + 6, (t + b) / 2 - 20, r - 6, b - 6, f_mtime, T->dim, 0x0811); }   /* CENTER | WORDBREAK | NOPREFIX: two lines */
}
/* Tuning and scanning with the car's keys, closed loop (100 ms timer, also while Home is hidden). */
static DWORD g_tune, g_tune_t0, g_tune_kt, g_tune_from, g_tune_seen, g_tune_chg, g_tune_step;
static int g_tune_keys, g_tune_wait, g_tune_noseek, g_tune_dir, g_scan, g_scan_wrap, g_ta_send = -1;
static WORD g_scan_f[MAXST];
static int g_scan_n;
static DWORD g_scan_back;
/* The car only acts on its radio keys while its own radio screen is up (device run Dec 13: 80 seek / step keys taken
   with Home in front, the frequency stayed 87.50; the band key, sent on the radio screen, worked). So tuning and
   scanning open the radio screen (0xC11 from the navigation screen behind Home), send the keys there, and NAVI
   brings Home back at the end. g_tune_scr: 1 = we opened it. */
static int g_tune_scr;
static DWORD g_tune_lastk;                             /* the last tuning key sent (for the log) */
static void tune_screen_open(void) {
    if (g_tune_scr) return;
    kq_add(0xC11); kq_add(KQ_DELAY | 900);
    g_tune_scr = 1;
    LOG(LV_INFO, L"Radio: the car's radio screen for the keys");
    hide(0, 0);
}
static void tune_screen_close(void) {                  /* done: NAVI back to Home (after a moment on the result) */
    if (!g_tune_scr) return;
    g_tune_scr = 0;
    kq_add(KQ_DELAY | 1200); kq_add(KQ_NAVI);
}
static void tune_stop(const WCHAR *why) {
    if (why) say(why);
    g_tune = 0; g_scan = 0; g_tune_wait = 0;
    tune_screen_close();
    redraw();
}
static void st_show(DWORD f) {                          /* scroll the station list so f is in view */
    int i = st_index(f), rows = music_rows();
    if (i < 0 || (i >= g_rscroll && i < g_rscroll + rows)) return;
    g_rscroll = i - rows / 2;
    if (g_rscroll > g_nst - rows) g_rscroll = g_nst - rows;
    if (g_rscroll < 0) g_rscroll = 0;
}
static void tune_to(DWORD f) {
    WCHAR n[40];
    st_show(f);
    g_tune = f; g_tune_t0 = __imp_GetTickCount(); g_tune_keys = 0; g_tune_wait = 0; g_tune_noseek = 0; g_tune_dir = 0;
    st_name(n, f);
    LOG(LV_INFO, L"Radio: tuning to %u (%s)", f, n);
}
static void scan_end(void) {
    int i, j;
    for (i = 1; i < g_scan_n; i++) for (j = i; j > 0 && g_scan_f[j - 1] > g_scan_f[j]; j--) { WORD t = g_scan_f[j]; g_scan_f[j] = g_scan_f[j - 1]; g_scan_f[j - 1] = t; }
    g_scan = 0;
    if (g_scan_n) {
        WCHAR t[60];
        for (i = 0; i < g_scan_n; i++) g_stf[i] = g_scan_f[i];
        g_nst = g_scan_n; g_rscroll = 0;
        save_settings();
        __imp_wsprintfW(t, L"Scan: %d stations found", g_scan_n);
        say(t);
        LOG(LV_OK, L"Radio: scan found %d stations", g_scan_n);
    } else say(L"Scan: no stations found; the list stays as it was.");
    if (g_scan_back) tune_to(g_scan_back);             /* the radio screen stays up for it */
    else tune_screen_close();
    redraw();
}
static void tune_tick(DWORD now) {
    const DWORD *rec;
    DWORD f, k = 0;
    int d, i;
    if (!g_tune && !g_scan && g_ta_send < 0) return;
    if (g_kqn || g_ckey || g_auxwant) return;           /* source / band keys still going out */
    g_rad_t = now - 1000; radio_read(now);
    rec = g_radok && g_csrc == 1 ? radio_rec() : NULL;
    if (!rec) { if ((g_tune || g_scan) && now - g_tune_t0 > 10000) tune_stop(L"Radio: the car's radio is not answering."); return; }
    if (g_ta_send >= 0) {                               /* traffic info: RDS on 0x55FF / off 0x56FF */
        if (car_key_put(g_ta_send ? 0x55FF : 0x56FF) > 0) { LOG(LV_INFO, L"Radio: RDS / traffic info %s", g_ta_send ? L"on" : L"off"); g_ta_send = -1; g_tune_kt = now; }
        return;
    }
    f = radio_now();
    if (f != g_tune_seen) { g_tune_seen = f; g_tune_chg = now; if (g_page == PG_RADIO) redraw(); }
    if (g_tune_wait) {                                  /* the last key: a step / preset moves once, a seek settles */
        if (g_tune_wait == 2) { if ((f == g_tune_from || now - g_tune_chg < 700) && now - g_tune_kt < 6000) return; }
        else if (f == g_tune_from && now - g_tune_kt < 900) return;
        if (g_tune_wait == 1 && f != g_tune_from) { DWORD st = f > g_tune_from ? f - g_tune_from : g_tune_from - f; if (st <= 50) g_tune_step = st; }
        if (g_tune_keys <= 40) LOG(LV_INFO, L"Radio: after key %x: %u -> %u (%u ms)", g_tune_lastk, g_tune_from, f,
                                   (unsigned)(now - g_tune_kt));   /* Dec 21: tuning stuck at 87.5, keys not logged */
        g_tune_wait = 0;
        if (g_scan) {                                   /* a seek ended: keep the station, stop after one round */
            if (f == g_tune_from) { scan_end(); return; }
            if (f < g_tune_from) g_scan_wrap = 1;
            if (g_scan_n && (f == g_scan_f[0] || (g_scan_wrap && f >= g_scan_f[0]))) { scan_end(); return; }
            for (i = 0; i < g_scan_n && g_scan_f[i] != f; i++) {}
            if (i == g_scan_n && g_scan_n < MAXST && radio_fm(f)) g_scan_f[g_scan_n++] = (WORD)f;
            if (g_scan_n >= MAXST || now - g_tune_t0 > 180000) { scan_end(); return; }
        }
    }
    if (!radio_fm(f)) {                                 /* AM: a band switch to FM may still be on its way */
        if (g_tune && now - g_tune_t0 < 9000) return;
        tune_stop(L"Radio: switch to FM first (settings)."); return;
    }
    if (g_scan) { k = 0x443; g_tune_wait = 2; }
    else if (g_tune) {
        d = (int)g_tune - (int)f;
        if (!d || (g_tune_step && (d < 0 ? -d : d) < (int)g_tune_step)) {
            LOG(LV_OK, L"Radio: on %u after %d keys", f, g_tune_keys);
            st_show(f);
            g_tune = 0; tune_screen_close(); redraw(); return;
        }
        if (g_tune_keys >= 80 || now - g_tune_t0 > 60000) {
            LOG(LV_WARN, L"Radio: gave up tuning to %u (at %u)", g_tune, f);
            {   /* for the next guess: where we read, the band, the record and the keys' last state */
                BYTE band = 0, busy = 0;
                car_read(CAR_RADIO + 0x4E, &band, 1); car_read(CAR_KEYS + 0x12, &busy, 1);
                LOG(LV_INFO, L"Radio: record %u, band byte %u, source %u, radio screen opened %d, key busy %u, last key %x, step %u",
                    g_rad[0xA0 / 4], band, g_csrc, g_tune_scr, busy, g_tune_lastk, g_tune_step);
                g_rad_dumps = 1;                        /* and one more raw dump of the object */
            }
            tune_stop(L"Radio: could not reach that station."); return;
        }
        if (g_tune_dir && (d > 0) != (g_tune_dir > 0)) g_tune_noseek = 1;   /* passed it: single steps from here */
        g_tune_dir = d > 0 ? 1 : -1;
        if (!g_tune_keys)                               /* on one of this band's presets: one key */
            for (i = 2; i < 8; i++) if (rec[i] == g_tune) { k = 0x21FF + 0x100 * (DWORD)(i - 2); g_tune_wait = 1; break; }
        if (!k) {
            if (!g_tune_noseek && (d > 60 || d < -60)) { k = d > 0 ? 0x443 : 0x543; g_tune_wait = 2; }
            else { k = d > 0 ? 0x434 : 0x334; g_tune_wait = 1; }
        }
    } else return;
    if (!g_tune_scr) {                                  /* keys only work on the car's radio screen: open it first */
        g_tune_wait = 0; tune_screen_open();
        g_tune_t0 = now;                                /* the 60 s budget starts on the radio screen */
        return;
    }
    if (car_key_put(k) <= 0) { g_tune_wait = 0; return; }   /* the car has not taken the last key: next tick */
    g_tune_keys++; g_tune_kt = now; g_tune_from = f; g_tune_chg = now; g_tune_lastk = k;
    if (g_tune_keys <= 40) LOG(LV_INFO, L"Radio: key %x at %u (record %u, source %u)", k, f, g_rad[0xA0 / 4], g_csrc);
}
static void scan_start(void) {
    const DWORD *rec = g_radok ? radio_rec() : NULL;
    g_scan = 1; g_scan_n = 0; g_scan_wrap = 0; g_tune = 0; g_tune_wait = 0; g_tune_keys = 0;
    g_tune_t0 = __imp_GetTickCount();
    g_scan_back = rec && radio_fm(radio_now()) ? radio_now() : 0;
    LOG(LV_INFO, L"Radio: scanning the band");
}
static void paint_radio(HANDLE dc) {
    WCHAR t[60], u[60], f[16];
    const DWORD *rec = g_radok ? radio_rec() : NULL;
    DWORD fq = rec ? radio_now() : 0, pre = rec ? rec[1] : 0;
    int band = g_radok ? ((const BYTE *)g_rad)[0x4E] : 0, fm = radio_fm(fq), i, busy = g_kqn > 0, lst = g_rlist, cur;
    st_ready();
    t[0] = u[0] = 0;
    if (rec && (fm || radio_am(fq))) __imp_wsprintfW(t, fm ? L"FM%d" : L"AM%d", fm ? (band < 3 ? band + 1 : 1) : (band >= 3 ? band - 2 : 1));
    if (rec && pre >= 1 && pre <= 6) __imp_wsprintfW(u, L"PRESET %u", pre);
    m_top(dc, t[0] ? t : L"Radio", 0, u);
    m_tabs(dc, 3);
    if (!lst && !g_carknown) { m_big(dc, L"Car app not found", 130, 206); m_volbar(dc); return; }
    if (!lst && g_csrc != 1) {                          /* list closed and not on radio (yet) */
        m_big(dc, busy ? L"Switching..." : L"Radio is off", 130, 206);
        if (!busy) m_sub(dc, L"tap RADIO above or a station to switch to it", 204, 244);
        m_info(dc, 20, 244, g_sw - 20, 270, NULL);
        m_icon(dc, A_CMUTE, 0, 400, 352);
        m_volbar(dc);
        return;
    }
    if (!lst && g_carknown && g_csrc == 1 && rec && radio_am(fq)) {   /* list closed, AM: the frequency, seeks */
        radio_ftext(f, fq, 0);
        __imp_wsprintfW(t, L"%s kHz", f);
        m_big(dc, t, 140, 218);
        m_info(dc, 20, 252, g_sw - 20, 280, L"AM: seek with the arrows; FM again in settings");
        m_icon(dc, A_RSEEK, -1, 58, 352);
        m_icon(dc, A_BSET, 0, 290, 352);
        m_icon(dc, A_CMUTE, 0, 510, 352);
        m_icon(dc, A_RSEEK, 1, 742, 352);
    } else if (lst) {                                   /* the default radio screen (the owner's design, Dec 13): always this,
                                                           also while the car is on another source: a row switches + tunes */
        int am = g_carknown && g_csrc == 1 && rec && radio_am(fq);   /* the car on AM (seen on the unit, Dec 13) */
        const WCHAR *state = !g_carknown ? L"Car app not found" : g_csrc != 1 ? (busy ? L"Switching to the radio..." : L"Radio is off: tap a station")
                           : !g_radok ? L"No radio data" : am ? L"AM: tap a station for FM" : NULL;
        DWORD show = fm ? fq : 0;
        int cx = 202, k = known_at(show), rows = music_rows();
        cur = show ? st_index(show) : -1;
        for (i = 0; i < rows && g_rscroll + i < g_nst; i++) {   /* the list on the right: tap = tune; drag to scroll */
            int j = g_rscroll + i, y = music_top() + i * MROW, pr = g_press >= 0 && g_btn[g_press].id == A_RROW && g_btn[g_press].arg == j;
            int on = j == cur, go = g_tune && g_tune == g_stf[j];
            add_btn(RL_L, y, g_sw - 20, y + MROW, A_RROW, j);
            if (on || pr || go) rrect(dc, RL_L + 10, y + 1, g_sw - 28, y + MROW - 1, pr || go ? b_line : b_btn, 8);
            st_name(t, g_stf[j]);
            text(dc, t, RL_L + 22, y, g_sw - 150, y + MROW, f_mtab, on || pr ? T->text : T->light, DT_ONE);
            radio_ftext(f, g_stf[j], 1);
            __imp_wsprintfW(u, L"%s MHz", f);
            text(dc, u, g_sw - 155, y, g_sw - 36, y + MROW, f_mtab, on || pr ? T->text : T->dim, DT_R);
        }
        if (g_nst > rows) {
            int h = 404 - music_top(), th = h * rows / g_nst, ty = music_top() + h * g_rscroll / g_nst;
            fill(dc, g_sw - 14, music_top(), g_sw - 11, 404, mb_track);
            fill(dc, g_sw - 14, ty, g_sw - 11, ty + (th < 12 ? 12 : th), mb_grey);
        }
        /* left: the logo box, the big line, the line under it */
        if (show) draw_logo(dc, show, cx - 52, 131, cx + 52, 235);
        else { rrect(dc, cx - 52, 131, cx + 52, 235, b_line, 14); rrect(dc, cx - 50, 133, cx + 50, 233, b_bg, 12); }
        if (show) st_name(t, show);
        else if (am) { radio_ftext(f, fq, 0); __imp_wsprintfW(t, L"AM %s kHz", f); }
        else wcpy(t, L"Radio", 60);
        m_upper(u, t, 60);
        text(dc, u, 8, 250, RL_L - 4, 302, m_width(dc, u, f_song2) <= RL_L - 12 ? f_song2 : m_width(dc, u, f_artist) <= RL_L - 12 ? f_artist : f_mtab, T->text, DT_C);
        if (g_scan) { WCHAR g[16]; radio_ftext(g, g_tune_seen, 1); __imp_wsprintfW(t, L"SCANNING... %s  (%d FOUND)", g, g_scan_n); }
        else if (g_tune) { st_name(u, g_tune); __imp_wsprintfW(t, L"Tuning to %s...", u); }
        else if (state) wcpy(t, state, 60);
        else if (k >= 0) wcpy(t, KNOWN[k].kind, 60);
        else if (show) { radio_ftext(f, show, 1); __imp_wsprintfW(t, L"%s MHz", f); }
        else t[0] = 0;
        m_upper(u, t, 60);
        if ((g_banner[0] && (int)(__imp_GetTickCount() - g_banner_until) < 0) || g_vdrag || g_vwant >= 0) m_info(dc, 8, 298, RL_L - 4, 328, NULL);
        else text(dc, u, 8, 298, RL_L - 4, 328, m_width(dc, u, f_mclk) <= RL_L - 12 ? f_mclk : f_mtab, state || g_scan || g_tune ? T->text : T->light, DT_C);
        {                                               /* five small icons; the list one on a grey square (on) */
            static const int X[5] = { 56, 120, 204, 285, 348 };
            int y = 373;
            g_icon_hw = 33;
            rrect(dc, X[3] - 23, y - 23, X[3] + 23, y + 23, b_btn, 10);
            m_icon(dc, A_RST, -1, X[0], y); m_icon(dc, A_BSET, 0, X[1], y); m_icon(dc, A_CMUTE, 0, X[2], y);
            g_icon_on = 1; m_icon(dc, A_RLIST, 0, X[3], y); m_icon(dc, A_RST, 1, X[4], y);
            g_icon_hw = 62;
        }
    } else {                                            /* list closed: the station big, full width */
        int cx = g_sw / 2, k = known_at(fq);
        if (fm) {
            radio_ftext(f, fq, 1);
            draw_logo(dc, fq, cx - 50, 126, cx + 50, 226);
            st_name(t, fq);
            m_upper(u, t, 60);
            text(dc, u, 20, 228, g_sw - 20, 274, m_width(dc, u, f_song2) > g_sw - 40 ? f_artist : f_song2, T->text, DT_C);
            if (k >= 0) __imp_wsprintfW(t, L"%s MHz  ·  %s", f, KNOWN[k].kind); else __imp_wsprintfW(t, L"%s MHz", f);
            m_upper(u, t, 60);
            text(dc, u, 20, 274, g_sw - 20, 302, f_mtime, T->light, DT_C);
        } else m_big(dc, g_radok ? L"---" : L"No radio data", 140, 218);
        if (g_scan) { WCHAR g[16]; radio_ftext(g, g_tune_seen, 1); __imp_wsprintfW(t, L"SCANNING... %s  (%d FOUND)", g, g_scan_n); text(dc, t, 20, 304, g_sw - 20, 326, f_mtime, T->text, DT_C); }
        else if (g_tune) { st_name(t, g_tune); m_upper(u, t, 60); __imp_wsprintfW(t, L"TUNING TO %s...", u); text(dc, t, 20, 304, g_sw - 20, 326, f_mtime, T->text, DT_C); }
        else m_info(dc, 20, 304, g_sw - 20, 326, NULL);
        m_icon(dc, A_RST, -1, 58, 362);
        m_icon(dc, A_BSET, 0, 220, 362);
        m_icon(dc, A_CMUTE, 0, 400, 362);
        m_icon(dc, A_RLIST, 0, 580, 362);
        m_icon(dc, A_RST, 1, 742, 362);
    }
    m_volbar(dc);
    if (g_sheet) {
        const WCHAR *opt[5];
        opt[0] = g_scan ? L"Stop scan" : L"Scan stations";
        opt[1] = L"Reset to my list";
        opt[2] = rec && radio_am(fq) ? L"Switch to FM" : L"Switch to AM";
        opt[3] = L"Traffic info (RDS)";
        opt[4] = L"Car radio screen";
        m_sheet(dc, opt, 5, 3, A_RSHEET);
    }
}
