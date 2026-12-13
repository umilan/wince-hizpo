/* Home: Media page: CD, AUX, SD, AV sources; BT page dispatch and actions. Part of home.c (a single translation unit: it #includes every part in order). */
/* ---- CD: the car's disc player. Next / previous use the steering-wheel codes (0x442 / 0x542) [unknown for the disc
   source: the disc key handler 0x3B278 is not mapped yet]; the track list stays on the car's own CD screen. ---- */
static void paint_cd(HANDLE dc) {
    int on = g_csrc == 2;
    m_top(dc, L"CD", 0, NULL);
    m_tabs(dc, 4);
    m_big(dc, on ? L"CD" : g_kqn ? L"Switching..." : L"CD is off", 130, 206);
    if (!on) m_sub(dc, g_kqn ? L"to the car's CD player" : L"tap CD above to switch to it", 204, 244);
    m_info(dc, 20, 252, g_sw - 20, 280, on ? L"track list and details: the car's CD screen (middle icon)" : NULL);
    m_icon(dc, A_CDKEY, -1, 100, 345);
    m_icon(dc, A_CMUTE, 0, 300, 345);
    m_icon(dc, A_CARSCR, 4, 500, 345);
    m_icon(dc, A_CDKEY, 1, 700, 345);
    m_volbar(dc);
}
/* ---- AUX: the AUX socket; nothing to control but the volume ---- */
static void paint_aux(HANDLE dc) {
    int on = g_csrc == 8;
    m_top(dc, L"AUX", 0, NULL);
    m_tabs(dc, 6);
    m_big(dc, on ? L"AUX in" : g_kqn || g_auxwant ? L"Switching..." : L"AUX is off", 130, 206);
    if (!on) m_sub(dc, g_kqn || g_auxwant ? L"to the AUX input" : L"tap AUX above to switch to it", 204, 244);
    m_info(dc, 20, 252, g_sw - 20, 280, NULL);
    m_icon(dc, A_CMUTE, 0, 400, 345);
    m_volbar(dc);
}
/* ---- SD: Home's own player (DirectShow), the owner's design (Dec 12). Song big, folder under it, the time, then
   previous / mute / play-pause / list / next. The list icon (or SD again) toggles the song list on the right; the
   player then moves into the left part with small icons. ---- */
#define ML_L 390                                        /* the side list: x from ML_L */
static void paint_sd(HANDLE dc) {
    WCHAR t[MAXP], u[MAXP], a[24], b[24];
    DWORD pos = 0, dur = 0;
    int i, lst = g_mlist;
    __imp_wsprintfW(t, L"%d songs", g_nsong);
    m_top(dc, L"SD card", 0, g_nsong ? t : NULL);
    m_tabs(dc, 2);
    if (lst) {                                          /* the list on the right: tap a song to play it; drag to scroll */
        int rows = music_rows();
        if (!g_nsong) text(dc, g_scanned ? L"NO MUSIC ON THE SD CARD" : L"LOOKING FOR MUSIC...", ML_L, 200, g_sw - 20, 240, f_mtab, T->dim, DT_C);
        for (i = 0; i < rows && g_mscroll + i < g_nsong; i++) {
            int k = g_mscroll + i, y = music_top() + i * MROW, pr = g_press >= 0 && g_btn[g_press].id == A_SONG && g_btn[g_press].arg == k, cur = k == g_cur;
            add_btn(ML_L, y, g_sw - 20, y + MROW, A_SONG, k);
            if (cur || pr) rrect(dc, ML_L + 10, y + 1, g_sw - 28, y + MROW - 1, pr ? b_line : b_btn, 8);
            else if (i && k - 1 != g_cur) fill(dc, ML_L + 22, y, g_sw - 40, y + 1, mb_track);
            song_name(t, k, 80);
            text(dc, t, ML_L + 22, y, g_sw - 130, y + MROW, f_mtab, pr || cur ? T->text : T->light, DT_ONE);
            song_folder(t, k, 60);
            text(dc, t, g_sw - 130, y, g_sw - 40, y + MROW, f_mtime, T->mute, DT_R);
        }
        if (g_nsong > rows) {                           /* where in the list: a thin bar on the right */
            int h = 404 - music_top(), th = h * rows / g_nsong, ty = music_top() + h * g_mscroll / g_nsong;
            fill(dc, g_sw - 14, music_top(), g_sw - 11, 404, mb_track);
            fill(dc, g_sw - 14, ty, g_sw - 11, ty + (th < 12 ? 12 : th), mb_grey);
        }
    } else add_btn(20, 130, g_sw - 20, 250, A_MLIST, 0);   /* the title opens the list too */
    t[0] = 0;
    if (g_cur >= 0) song_name(t, g_cur, 140);
    else wcpy(t, g_nsong ? L"SD card music" : g_scanned ? L"No music" : L"Looking...", MAXP);
    m_upper(u, t, 140);
    if (lst) {                                          /* left part: smaller lines */
        text(dc, u, 10, 186, ML_L - 10, 226, m_width(dc, u, f_artist) > ML_L - 20 ? f_mtab : f_artist, T->text, DT_C);
        if (g_cur >= 0) { song_folder(t, g_cur, 140); m_upper(u, t, 140); text(dc, u, 10, 226, ML_L - 10, 248, f_mtab, T->light, DT_C); }
    } else {
        m_big(dc, t, 140, 218);
        if (g_cur >= 0) { song_folder(t, g_cur, 140); m_sub(dc, t, 212, 254); }
        else if (!g_nsong) m_sub(dc, L"mp3, wma or wav on the SD card", 212, 254);
    }
    t[0] = 0;
    if (g_gb && music_pos(&pos, &dur)) { fmt_secs(a, pos); fmt_secs(b, dur); __imp_wsprintfW(t, L"%s  /  %s", a, b); }
    if (lst) m_info(dc, 10, 248, ML_L - 10, 270, t);
    else m_info(dc, 20, 252, g_sw - 20, 280, t);
    if (lst) {                                          /* five small icons; the list one on a grey square (on) */
        static const int X[5] = { 51, 118, 195, 272, 339 };
        int y = 371;
        g_icon_hw = 33;
        rrect(dc, X[3] - 24, y - 24, X[3] + 24, y + 24, b_btn, 10);
        m_icon(dc, A_MPREV, 0, X[0], y); m_icon(dc, A_CMUTE, 0, X[1], y); m_icon(dc, A_MPLAY, 0, X[2], y);
        m_icon(dc, A_MLIST, 0, X[3], y); m_icon(dc, A_MNEXT, 0, X[4], y);
        g_icon_hw = 62;
    } else {
        m_icon(dc, A_MPREV, 0, 58, 345);
        m_icon(dc, A_CMUTE, 0, 220, 345);
        m_icon(dc, A_MPLAY, 0, 400, 345);
        m_icon(dc, A_MLIST, 0, 580, 345);
        m_icon(dc, A_MNEXT, 0, 742, 345);
    }
    m_volbar(dc);
}
/* ---- AV: the video input (tvd_service). The picture starts by itself in the box on the left; a tap on it goes
   full screen, a tap on the full-screen picture comes back here (and the box starts again). Holding the box 2 s
   tries the next box size. ---- */
static void paint_av(HANDLE dc) {
    WCHAR t[40];
    const DWORD *bx = VBOXES[0];
    int i, on = g_vstate == V_BOX, x0 = 410, h = 50, gap = 6;
    __imp_wsprintfW(t, L"Input %d", g_vport);
    m_top(dc, L"Video in", 0, t);
    {                                                   /* not a player tab any more: just Menu, where the tabs are */
        int pr = g_press >= 0 && g_btn[g_press].id == A_HOME;
        add_btn(0, 72, g_sw / NSRC, 118, A_HOME, 0);
        text(dc, L"MENU", 0, 72, g_sw / NSRC, 116, f_mtab, pr ? T->accent : T->dim, DT_C);
    }
    add_btn(bx[0], bx[1], bx[2], bx[3], A_VBOX, 0);
    if (!on) {                                          /* the overlay draws over this box */
        int busy = g_vstate == V_STARTING || g_vstate == V_QUITTING;
        m_box(dc, bx[0], bx[1], bx[2] - 1, bx[3] - 1, 2);
        text(dc, busy ? L"STARTING..." : L"PICTURE", bx[0], (bx[1] + bx[3]) / 2 - 30, bx[2], (bx[1] + bx[3]) / 2, f_mtab, T->dim, DT_C);
        text(dc, busy ? L"camera / AV-in" : L"tap to show", bx[0], (bx[1] + bx[3]) / 2, bx[2], (bx[1] + bx[3]) / 2 + 26, f_mtime, T->mute, DT_C);
        if (g_vsz) { __imp_wsprintfW(t, L"box %s", VBOX_L[g_vsz]); text(dc, t, bx[0], bx[3] - 34, bx[2], bx[3] - 8, f_mtime, T->mute, DT_C); }
    }
    for (i = 0; i < 5; i++) {                           /* the five inputs, the current one in white */
        int top = bx[1] + i * (h + gap), pr = g_press >= 0 && g_btn[g_press].id == A_VPORT && g_btn[g_press].arg == i;
        __imp_wsprintfW(t, L"Video source %d", i);
        add_btn(x0, top, g_sw - 20, top + h, A_VPORT, i);
        rrect(dc, x0 + 2, top + 2, g_sw - 22, top + h - 2, pr ? b_line : b_btn, 10);
        text(dc, t, x0, top, g_sw - 20, top + h, f_artist, i == g_vport || pr ? T->text : T->mute, DT_C);
    }
    m_volbar(dc);
}
static void paint_bt(HANDLE dc) {                    /* PG_BT: Media page (BT music + sources), PG_PHONE: calls etc. */
    static const WCHAR *const L5[] = { L"Back", L"Calls", L"Contacts", L"Keypad", L"Device" };
    int gap = 10, w = (g_sw - 24 - gap * 4) / 5, y = bar_y(), i;
    if (g_page == PG_BT && g_bst >= 8 && g_bst <= 10) { g_page = PG_PHONE; g_btab = BT_CALLS; }   /* calls live on the Phone page */
    if (g_page == PG_BT) { bt_media(dc); return; }
    if (g_page == PG_PHONE && g_btab == BT_MUSIC) g_btab = BT_CALLS;
    bt_header(dc);
    if (g_page == PG_PHONE && g_btab == BT_KEYPAD) bt_keypad(dc);
    else if (g_bst >= 8 && g_bst <= 10) bt_call(dc);         /* a call takes over both pages */
    else if (g_page == PG_BT) bt_music(dc);
    else if (g_btab == BT_PHONE) bt_phone(dc);
    else bt_list(dc);
    if (g_page == PG_BT) { src_bar(dc, 1); return; }
    button(dc, 12, y, 12 + w, cbot() - 8, L5[0], A_TOOLS, 0, 0);   /* Phone is on the Tools page */
    for (i = 1; i < 5; i++) button(dc, 12 + i * (w + gap), y, i == 4 ? g_sw - 12 : 12 + i * (w + gap) + w, cbot() - 8, L5[i], A_BTAB, i, g_btab == i);
}
static void bt_action(int id, int arg) {
    switch (id) {
    case A_BTAB: g_page = PG_PHONE; g_btab = arg; g_bscroll = 0; g_dial_i = -1; bt_read(__imp_GetTickCount(), 1); break;
    case A_BCLIST: g_clist = arg; g_bscroll = 0; g_dial_i = -1; break;
    case A_BPLAY: if (bt_connected()) bt_cmd(17, NULL); break;
    case A_BPREV: if (bt_connected()) bt_cmd(15, NULL); break;
    case A_BNEXT: if (bt_connected()) bt_cmd(16, NULL); break;
    case A_BCONN:
        if (arg == 5 && bt_connected()) { say(L"The phone is already connected."); break; }
        bt_cmd((DWORD)arg, NULL);
        break;
    case A_BPBSYNC: if (bt_connected() && bt_cmd(18, NULL)) say(L"Asked the phone for its contacts: allow it on the phone if it asks."); break;
    case A_BKEY: {
        int n = wlen(g_dialed);
        if (g_bst == 10 && arg != '+') { WCHAR k[2]; k[0] = (WCHAR)arg; k[1] = 0; bt_cmd(10, k); }   /* tone into the call */
        if (n < 23) { g_dialed[n] = (WCHAR)arg; g_dialed[n + 1] = 0; }
        break;
    }
    case A_BDEL: { int n = wlen(g_dialed); if (n) g_dialed[n - 1] = 0; break; }
    case A_BDIAL:
        if (!bt_connected()) { say(L"No phone connected."); break; }
        if (!g_dialed[0]) { say(L"Enter a number first."); break; }
        if (bt_cmd(9, g_dialed)) say(L"Calling...");
        break;
    case A_BANS: if (g_bst == 9) bt_cmd(8, NULL); break;
    case A_BHANG: if (g_bst >= 8) bt_cmd(11, NULL); break;      /* rejects when ringing, ends otherwise */
    case A_BMIC: if (g_bst >= 8 && bt_cmd(13, NULL)) g_call_mic = !g_call_mic; break;
    case A_BAUDIO: if (g_bst >= 8 && bt_cmd(12, NULL)) say(L"Call audio switched (car <-> phone)."); break;
    case A_BROW: {
        DWORD now = __imp_GetTickCount();
        const WCHAR *num = g_btab == BT_CALLS ? cl_num(g_clist, arg) : pb_num(arg);
        if (!num[0] || !bt_connected()) { g_dial_i = -1; break; }
        if (g_dial_i == arg && now - g_dial_t < 4000) {
            WCHAR d[24];
            int n = 0;
            for (; *num && n < 23; num++) if ((*num >= '0' && *num <= '9') || *num == '+' || *num == '*' || *num == '#') d[n++] = *num;
            d[n] = 0;                                         /* like the car's keypad: digits only, no spaces */
            g_dial_i = -1;
            if (n && bt_cmd(9, d)) say(L"Calling...");
        }
        else { g_dial_i = arg; g_dial_t = now; }                  /* two taps: no calls from a stray touch */
        break;
    }
    }
}

/* ---------------- the bottom strip (owner's designs, Dec 13) ----------------
   Every page outside the Media player. Two styles (Settings > Bottom strip, settings.txt strip=):
   0 Player:  Home | - volume ticks + | previous, now playing (source over artist / song), next.
   1 Compact: Home  -  +  VOL 23%  BT  ARTIST  SONG ... previous next, all on one line.
   Tapping "now playing" opens that source's player tab. What plays: Home's own SD player if it is playing, else the
   car's source (0x31CDD68 +0: 1 radio, 2 disc, 5 BT, 8 AUX). */
static int now_playing(WCHAR *lab, WCHAR *sh, WCHAR *a, WCHAR *b, int *prev, int *parg, int *tab) {   /* 1 = prev / next work */
    *prev = 0; *parg = 0; *tab = 0; a[0] = b[0] = 0;
    if (g_mplaying && g_cur >= 0) {
        WCHAR n[64];
        wcpy(lab, L"SD CARD", 24); wcpy(sh, L"SD", 8); song_name(n, g_cur, 64); m_upper(a, n, 64);
        *prev = A_MPREV; *tab = 2; return 1;
    }
    if (g_carknown && g_csrc == 5) {
        wcpy(lab, L"BLUETOOTH", 24); wcpy(sh, L"BT", 8); *tab = 1;
        if (!bt_connected()) { wcpy(a, L"NO PHONE", 64); return 0; }
        m_upper(a, ID3_STR(0x110), 64); m_upper(b, ID3_STR(0x10), 64);
        if (!a[0]) { wcpy(a, b, 64); b[0] = 0; }
        if (!a[0]) wcpy(a, L"PHONE MUSIC", 64);
        *prev = A_BPREV; return 1;
    }
    if (g_carknown && g_csrc == 1) {
        const DWORD *rec = g_radok ? radio_rec() : NULL;
        WCHAR n[48];
        *tab = 3;
        if (rec && radio_am(rec[0])) { wcpy(lab, L"RADIO AM", 24); wcpy(sh, L"AM", 8); __imp_wsprintfW(a, L"%u KHZ", rec[0]); return 0; }
        wcpy(lab, L"RADIO", 24); wcpy(sh, L"FM", 8);
        if (!rec || !radio_fm(rec[0])) wcpy(a, L"FM", 64);
        else {                                         /* "FUN RÁDIO" + "94.3", or "FM 95.1" for a station not in the list */
            st_name(n, rec[0]); m_upper(a, n, 64);
            if (!(n[0] == 'F' && n[1] == 'M' && n[2] == ' ')) radio_ftext(b, rec[0], 0);
        }
        *prev = A_RST; *parg = 1; return 1;
    }
    if (g_carknown && g_csrc == 2) { wcpy(lab, L"CD", 24); wcpy(sh, L"CD", 8); wcpy(a, L"CAR CD PLAYER", 64); *prev = A_CDKEY; *parg = 1; *tab = 4; return 1; }
    if (g_carknown && g_csrc == 8) { wcpy(lab, L"AUX", 24); wcpy(sh, L"AUX", 8); wcpy(a, L"AUX INPUT", 64); *tab = 6; return 0; }
    wcpy(lab, L"MEDIA", 24); wcpy(sh, L"", 8); wcpy(a, L"NOTHING PLAYING", 64);
    return 0;
}
static WCHAR g_strip_last[136];                        /* what the strip shows: the timer redraws when it changes */
static void strip_sig(WCHAR *o) {
    WCHAR lab[24], sh[8], a[64], b[64];
    int p, g, t;
    now_playing(lab, sh, a, b, &p, &g, &t);
    __imp_wsprintfW(o, L"%s|%s|%d", a, b, g_strip ? (g_vlev >= 0 ? g_vlev : -1) : 0);
}
static void strip_prevnext(HANDLE dc, int pv, int pa, int x1, int x2, int top, int cy) {   /* small bar + triangle icons */
    int k, nid = pv == A_MPREV ? A_MNEXT : pv == A_BPREV ? A_BNEXT : pv, pts[6];
    for (k = 0; k < 2; k++) {
        int cx = k ? x2 : x1, sgn = k ? -1 : 1, id = k ? nid : pv, arg = k ? pa : -pa;
        int pr = g_press >= 0 && g_btn[g_press].id == id && g_btn[g_press].arg == arg;
        add_btn(cx - 28, top, cx + 28, g_sh, id, arg);
        m_seg(dc, cx - sgn * 7, cy - 9, cx - sgn * 7, cy + 9, pr);
        pts[0] = cx + sgn * 8; pts[1] = cy - 9; pts[2] = cx - sgn * 3; pts[3] = cy; pts[4] = cx + sgn * 8; pts[5] = cy + 9;
        m_strokes(dc, pts, 3, 1, pr);
    }
}
static void strip_house(HANDLE dc, int cx, int cy, int col) {
    int pts[10];
    pts[0] = cx - 11; pts[1] = cy - 1; pts[2] = cx; pts[3] = cy - 11; pts[4] = cx + 11; pts[5] = cy - 1; pts[6] = cx + 11; pts[7] = cy + 11;
    pts[8] = cx - 11; pts[9] = cy + 11;
    m_strokes(dc, pts, 5, 1, col);
    pts[0] = cx - 4; pts[1] = cy + 11; pts[2] = cx - 4; pts[3] = cy + 4; pts[4] = cx + 4; pts[5] = cy + 4; pts[6] = cx + 4; pts[7] = cy + 11;
    m_strokes(dc, pts, 4, 0, col);
}
static void strip_back(HANDLE dc, int cx, int cy, int col) {   /* < */
    int pts[6];
    pts[0] = cx + 5; pts[1] = cy - 11; pts[2] = cx - 6; pts[3] = cy; pts[4] = cx + 5; pts[5] = cy + 11;
    m_strokes(dc, pts, 3, 0, col);
}
static void vol_strip(HANDLE dc) {
    int top = cbot(), cy = top + VOL_H / 2, i, shown = g_vwant >= 0 ? g_vwant : g_vlev, pv, pa, tab, nav;
    int ch = g_press >= 0 && g_btn[g_press].id == A_HOME && g_btn[g_press].r.top >= top;
    int cm = g_press >= 0 && g_btn[g_press].id == A_CVOL && g_btn[g_press].arg < 0, cp = g_press >= 0 && g_btn[g_press].id == A_CVOL && g_btn[g_press].arg > 0;
    int np = g_press >= 0 && (g_btn[g_press].id == A_SRC || g_btn[g_press].id == A_MEDIA) && g_btn[g_press].r.top >= top;
    WCHAR lab[24], sh[8], a[64], b[64], line[136];
    fill(dc, 0, top, g_sw, g_sh, b_bg);
    nav = now_playing(lab, sh, a, b, &pv, &pa, &tab);
    strip_sig(g_strip_last);
    if (g_strip) {                                     /* compact: one line, positions from the owner's mock-up */
        int x = 350, w;
        if (g_page == PG_HOME) {
            add_btn(0, top, 74, g_sh, A_MEDIA, 0);
            ch = g_press >= 0 && g_btn[g_press].id == A_MEDIA && g_btn[g_press].r.left == 0;
            strip_back(dc, 42, cy, ch ? 3 : 0);
        } else { add_btn(0, top, 74, g_sh, A_HOME, 0); strip_house(dc, 46, cy, ch ? 3 : 0); }
        add_btn(74, top, 129, g_sh, A_CVOL, -1);
        m_seg(dc, 93, cy, 109, cy, cm);
        add_btn(129, top, 185, g_sh, A_CVOL, 1);
        m_seg(dc, 149, cy, 165, cy, cp); m_seg(dc, 157, cy - 8, 157, cy + 8, cp);
        text(dc, L"VOL", 190, cy - 16, 240, cy + 16, f_mtab, T->dim, DT_C);
        if (shown >= 0 && g_vmax) __imp_wsprintfW(line, L"%d%%", shown * 100 / g_vmax); else wcpy(line, L"--", 8);
        text(dc, line, 240, cy - 16, 292, cy + 16, f_mtab, g_vmute ? T->dim : T->text, DT_C);
        add_btn(296, top, 662, g_sh, tab ? A_SRC : A_MEDIA, tab);   /* now playing: its player tab */
        text(dc, sh, 296, cy - 16, 340, cy + 16, f_mtab, T->dim, DT_C);
        w = m_width(dc, a, f_mtab);
        if (w > (b[0] ? 160 : 310)) w = b[0] ? 160 : 310;
        text(dc, a, x, cy - 16, x + w + 4, cy + 16, f_mtab, np ? T->accent : T->text, DT_ONE);
        if (b[0]) text(dc, b, x + w + 22, cy - 16, 662, cy + 16, f_mtab, np ? T->accent : T->text, DT_ONE);
        if (nav) strip_prevnext(dc, pv, pa, 694, 750, top, cy);
        return;
    }
    if (g_page == PG_HOME) {                           /* on the Menu itself: < back to the Media page (owner, Dec 13) */
        add_btn(0, top, 84, g_sh, A_MEDIA, 0);
        ch = g_press >= 0 && g_btn[g_press].id == A_MEDIA && g_btn[g_press].r.left == 0;
        strip_back(dc, 45, cy, ch ? 3 : 1);
    } else {
        add_btn(0, top, 84, g_sh, A_HOME, 0);           /* player: Home | - ticks + | prev, now playing, next */
        strip_house(dc, 49, cy, ch ? 3 : 1);
    }
    add_btn(84, top, 138, g_sh, A_CVOL, -1);
    m_seg(dc, 102, cy, 118, cy, cm);
    rrect(dc, vs_l(), cy - 6, vs_r(), cy + 7, b_track, 12);
    for (i = 0; i < 32; i++) {
        int xx = vs_l() + 6 + (vs_r() - vs_l() - 12) * i / 31, lit = g_vlev >= 0 && g_vmax && shown > 0 && i * g_vmax <= shown * 31;
        fill(dc, xx, cy - 4, xx + 2, cy + 5, lit ? (g_vmute ? b_icon : b_accent) : b_line);
    }
    add_btn(368, top, 424, g_sh, A_CVOL, 1);
    m_seg(dc, 388, cy, 404, cy, cp); m_seg(dc, 396, cy - 8, 396, cy + 8, cp);
    if (b[0]) __imp_wsprintfW(line, L"%s    %s", a, b); else wcpy(line, a, 136);
    if (g_vdrag || g_vwant >= 0) { wcpy(lab, L"VOLUME", 24); __imp_wsprintfW(line, L"%d", shown); }
    add_btn(486, top, 720, g_sh, tab ? A_SRC : A_MEDIA, tab);
    text(dc, lab, 486, cy - 28, 720, cy - 6, f_mtime, T->dim, DT_C);
    text(dc, line, 486, cy - 8, 720, cy + 22, f_mtab, np ? T->accent : T->text, DT_C);
    if (nav) strip_prevnext(dc, pv, pa, 456, 750, top, cy);
}
