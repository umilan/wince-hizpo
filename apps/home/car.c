/* Home: the car: volume, keys, key queue, sources, radio data. Part of home.c (a single translation unit: it #includes every part in order). */
/* ---------------- car volume ----------------
   The car app (window class MtkGps, \Windows\MTK_v1.exe or CE Probe's copy) keeps its volume at 0x31CDD68:
   +0xA4 level, +0xA8 maximum, +0x88 mute. Its key handler (0x1CDAC, run from its timer) takes a key from the MCU
   buffer at 0x31CD770: +0x13 | +0x15 | +0x14 << 8 once +0x12 is 1, then clears +0x12. Volume down = 0x224,
   up = 0x234: the same keys the knob sends, so the car changes the level, saves it and shows its sheet as usual.
   Home reads the level, and (owner's OK, Dec 9 2026) writes one key at a time into that buffer. All addresses are
   in the app's .data (no ASLR, the same in the copy); before writing anything Home checks that the handler's
   literal pool really points at 0x31CD770, so another firmware is only ever read, never written. docs/device.md 12. */
#define CAR_VOL   0x31CDD68u
#define CAR_KEYS  0x31CD770u
#define CAR_CHECK 0x1D920u                                  /* ldr r5, =0x31CD770 in the key handler */
static HANDLE g_carproc;
static DWORD g_carpid, g_vsent, g_vwant_t;
static int g_vlev = -1, g_vmax, g_vmute, g_vok, g_vwant = -1, g_vdrag, g_carknown;
static int car_read(DWORD at, void *out, DWORD n) {
    DWORD got = 0;
    return g_carproc && p_ReadProcessMemory && p_ReadProcessMemory(g_carproc, (const void *)at, out, n, &got) && got == n;
}
static void car_open(void) {                           /* find the car app, (re)open it when it changed */
    HANDLE w = __imp_FindWindowW(L"MtkGps", NULL);
    DWORD pid = 0, lit = 0;
    if (w && p_GetWindowThreadProcessId) p_GetWindowThreadProcessId(w, &pid);
    if (pid == g_carpid && g_carproc) return;
    if (g_carproc) __imp_CloseHandle(g_carproc);
    g_carproc = NULL; g_carpid = pid; g_vok = 0; g_vwant = -1; g_carknown = 0;
    if (!pid || !p_OpenProcess) return;
    g_carproc = p_OpenProcess(0x1F0FFF, 0, pid);
    if (!g_carproc) { LOGERR(L"Car volume: opening the car app"); return; }
    g_carknown = car_read(CAR_CHECK, &lit, 4) && lit == CAR_KEYS;
    g_vok = g_carknown && p_WriteProcessMemory;
    LOG(LV_INFO, L"Car volume: car app %x found, volume keys %s", pid, g_vok ? L"on" : L"off (not the known car app: level read only)");
}
static int car_vol_read(void) {                         /* 1 when what is shown changed */
    DWORD lev = 0, max = 0, mute = 0;
    int l = -1, m = 0, mu = 0;
    car_open();
    if (car_read(CAR_VOL + 0xA4, &lev, 4) && car_read(CAR_VOL + 0xA8, &max, 4) && car_read(CAR_VOL + 0x88, &mute, 4)
        && max >= 1 && max <= 100 && lev <= max) { l = (int)lev; m = (int)max; mu = (mute & 0xFF) != 0; }
    if (l == g_vlev && m == g_vmax && mu == g_vmute) return 0;
    g_vlev = l; g_vmax = m; g_vmute = mu;
    return 1;
}
static void car_vol_step(DWORD now) {                   /* one key toward g_vwant once the car took the last one */
    BYTE busy = 1, key[3];
    if (g_vwant < 0) return;
    if (!g_vok || g_vlev < 0 || (g_vwant == g_vlev && !g_vmute) || now - g_vwant_t > 4000) { g_vwant = -1; return; }
    if (now - g_vsent < 90 || !car_read(CAR_KEYS + 0x12, &busy, 1) || busy) return;
    key[0] = g_vwant > g_vlev || (g_vmute && g_vwant >= g_vlev) ? 0x34 : 0x24;   /* +0x13: 0x234 up / 0x224 down */
    key[1] = 0x02; key[2] = 0;                                                   /* +0x14, +0x15 */
    busy = 1;
    if (p_WriteProcessMemory(g_carproc, (void *)(CAR_KEYS + 0x13), key, 3, NULL)
        && p_WriteProcessMemory(g_carproc, (void *)(CAR_KEYS + 0x12), &busy, 1, NULL)) g_vsent = now;
    else { LOGERR(L"Car volume: writing the key"); g_vwant = -1; }
}
static void car_vol_set(int want) {
    if (!g_vok || g_vlev < 0) { say(g_carpid ? L"Volume: this car app is not the known one; Home only shows its level." : L"Volume: the car app is not running."); return; }
    if (want < 0) want = 0;
    if (want > g_vmax) want = g_vmax;
    g_vwant = want;
    g_vwant_t = __imp_GetTickCount();
    car_vol_step(g_vwant_t);
}
/* The car's volume sheet [likely, from code, Dec 13; docs/device.md 12, Volume]. Any volume change (knob or our keys)
   shows it: the overlay object 0xC117D8, 800 x 100 at y 376, while the "overlay up" pointer 0xC61958 points at it.
   The car's timer (0xD0740, base 0xC11518) counts ticks in +0x360 while it is up and not hiding (+0x36C = 0); past 50
   it starts the slide-out (0xD0248) and sets +0x36C; a level change resets the count. Its minimize button (object
   0xC11558, x 714..798) runs 0xD0408: the same slide-out. While Home is on screen (owner's OK, Dec 13):
     1 (timer)  once the slide-in is over (+0x324 = 0), write 50 into the count: the car hides it on its next tick,
                exactly as after its own timeout;
     2 (button) post a tap on the minimize button to the car's window (if the car reads its taps from window messages).
   Only for the known car app: the timer routine's literals (0xD0874: 0xC11518, 0xD0878: 0xC61958) and the show
   routine's (0xD0734: 0xC117D8) are checked first, else nothing is written. */
#define SH_OBJ  0xC117D8u
#define SH_CUR  0xC61958u
#define SH_BASE 0xC11518u
static int g_sh_ok = -1;                                /* -1 not checked for this car app, 0 not the known code, 1 ok */
static DWORD g_sh_pid, g_sh_t, g_sh_log_t, g_sh_tap;
static int g_sh_n, g_sh_up;
static const WCHAR *const SH_MODE[] = { L"Normal", L"Close", L"Minimize", L"At once" };
static int g_sh_mode;                                   /* the mode the sheet now up was handled with */
static void car_sheet_tick(DWORD now) {
    DWORD lit[2], so = 0, cur = 0, anim = 1, hiding = 1, cnt = 0;
    if (!g_vsheet || !g_vok) return;
    if (g_sh_pid != g_carpid) { g_sh_pid = g_carpid; g_sh_ok = -1; }
    if (g_sh_ok < 0) {
        g_sh_ok = car_read(0xD0874u, lit, 8) && lit[0] == SH_BASE && lit[1] == SH_CUR && car_read(0xD0734u, &so, 4) && so == SH_OBJ;
        LOG(g_sh_ok ? LV_INFO : LV_WARN, L"Volume sheet: %s", g_sh_ok ? L"car code as expected, closing it early is on" : L"not the known car code: left alone");
    }
    if (!g_sh_ok || !car_read(SH_CUR, &cur, 4)) return;
    if (cur != SH_OBJ) {                                /* not up (or another overlay is) */
        if (g_sh_up && now - g_sh_log_t > 1000) {       /* v0.56 test: how long each mode leaves it on screen */
            g_sh_log_t = now;
            LOG(LV_OK, L"Volume sheet: gone after %u ms (%s)", now - g_sh_t, SH_MODE[g_sh_mode]);
        }
        g_sh_up = 0; return;
    }
    if (!g_sh_up) { g_sh_up = 1; g_sh_t = now; g_sh_mode = g_vsheet; }
    if (!car_read(SH_BASE + 0x36C, &hiding, 4) || hiding || !car_read(SH_BASE + 0x324, &anim, 4)) return;
    if (g_vsheet != 3 && anim && now - g_sh_t < 800) return;   /* let the slide-in finish (should it never clear: act anyway) */
    if (g_vsheet == 1 || g_vsheet == 3) {               /* 3 (v0.56 test): the count at once, during the slide-in */
        if (!car_read(SH_BASE + 0x360, &cnt, 4) || cnt >= 50) return;
        cnt = 50;
        if (!p_WriteProcessMemory(g_carproc, (void *)(SH_BASE + 0x360), &cnt, 4, NULL)) { LOGERR(L"Volume sheet: writing the count"); g_vsheet = 0; return; }
    } else {
        HANDLE w = __imp_FindWindowW(L"MtkGps", NULL);
        if (!w || !p_PostMessageW || now - g_sh_t < 150 || (int)(now - g_sh_tap) < 0) return;
        g_sh_tap = now + 600;                           /* one tap, then wait */
        p_PostMessageW(w, 0x0201, 1, (LPARAM)(426 << 16 | 756));
        p_PostMessageW(w, 0x0202, 0, (LPARAM)(426 << 16 | 756));
    }
    g_sh_n++;
    LOG(LV_INFO, L"Volume sheet: closed early (%s), %d times so far, %u ms after it came up", SH_MODE[g_vsheet], g_sh_n, now - g_sh_t);
}

/* Car sources [likely, from code, Dec 10; docs/device.md 12]. The car app's key handler (0x1cdac) opens screens with
   GotoWin (0x27d7c, window ids 1 Navi, 2 Radio, 3 Disc, 4 USB, 5 USB2, 6 SD, 7 BT, 9 AUX, 10 AV-in) for these MCU key
   codes: 0xC11 Radio, 0xA11 Disc, 0x17FF USB (USB2 when USB is missing), 0x18FF SD, 0x912 MODE (next source that is
   on). 0x31CDD68 +0 holds the current source (1 radio, 2 disc, 3 USB, 4 SD, 5 BT, 6 DTV, 8 AUX, 9 AV-in, 10 iPod,
   15 USB2). AUX has no key: MODE until the source is 8, only if the car's main-icon list (0x31CFA60 +0x10, 30 window
   ids, Factory set: Main icon) has AUX (9). Keys go through the same buffer as the volume keys (only the known car app). */
#define CAR_SRC_CFG 0x31CFA60u
static DWORD g_ckey, g_ckey_t, g_auxt;
static int g_auxwant, g_auxtries;
static int car_key_put(DWORD code) {                    /* 1 written, 0 the car has not taken the last key yet, -1 failed */
    BYTE busy = 1, key[3];
    if (!g_vok || !car_read(CAR_KEYS + 0x12, &busy, 1)) return -1;
    if (busy) return 0;
    key[0] = (BYTE)code; key[1] = (BYTE)(code >> 8); key[2] = 0;
    busy = 1;
    if (p_WriteProcessMemory(g_carproc, (void *)(CAR_KEYS + 0x13), key, 3, NULL)
        && p_WriteProcessMemory(g_carproc, (void *)(CAR_KEYS + 0x12), &busy, 1, NULL)) { g_vsent = __imp_GetTickCount(); return 1; }
    LOGERR(L"Car key: writing");
    return -1;
}
static void car_src_tick(DWORD now);
/* A queue of car keys for the Radio / CD / AUX pages. Besides keys it holds steps: wait until the car's source is n,
   wait some ms, and NAVI. NAVI (0x811) makes the car go to its navigation screen, which starts GOCE.exe: Home
   comes back (WM_COMEBACK) on the page it was on. The car shows its own screen on the OSD layer above every window
   whenever it changes source or band, so those go: hide Home, keys, NAVI. */
#define KQ_WAITSRC 0x10000u                             /* | source: wait until 0x31CDD68 +0 is that (at most 4 s) */
#define KQ_DELAY   0x20000u                             /* | ms */
#define KQ_NAVI    0x30000u
#define KQ_BAND    0x40000u                             /* | 0 FM, 1 AM: band key 0xC11 until the band is that (car radio screen up) */
#define CAR_RADIO 0x31CFFC8u
#define RADIO_LIT 0x1D8D8u
static int g_kq_bands;
static DWORD g_kq[10], g_kq_t;
static int g_kqn;
static void kq_add(DWORD c) {
    if (g_kqn >= 10) return;
    if (!g_kqn) g_kq_t = __imp_GetTickCount();
    g_kq[g_kqn++] = c;
}
static void kq_pop(DWORD now) {
    int i;
    for (i = 1; i < g_kqn; i++) g_kq[i - 1] = g_kq[i];
    if (g_kqn) g_kqn--;
    g_kq_t = now;
}
static void kq_tick(DWORD now) {
    DWORD c, el;
    int r;
    if (!g_kqn || g_ckey || g_auxwant) return;          /* a source key / the AUX MODE steps go first */
    c = g_kq[0]; el = now - g_kq_t;
    if ((c & 0xF0000u) == KQ_WAITSRC) {
        DWORD src = 0;
        car_read(CAR_VOL, &src, 4);
        if (src == (c & 0xFFFF)) kq_pop(now);
        else if (el > 4000) { LOG(LV_WARN, L"Car keys: the source did not become %u (it is %u)", c & 0xFFFF, src); kq_pop(now); }
        return;
    }
    if ((c & 0xF0000u) == KQ_DELAY) { if (el >= (c & 0xFFFF)) kq_pop(now); return; }
    if ((c & 0xF0000u) == KQ_BAND) {                    /* one band key at a time, until FM / AM */
        BYTE b = 0;
        if (!car_read(CAR_RADIO + 0x4E, &b, 1)) { kq_pop(now); return; }
        if ((c & 1) ? b >= 3 : b < 3) { LOG(LV_OK, L"Car keys: band %u after %d band keys", b, g_kq_bands); g_kq_bands = 0; kq_pop(now); return; }
        if (g_kq_bands >= 8) { LOG(LV_WARN, L"Car keys: the band did not become %s (it is %u)", (c & 1) ? L"AM" : L"FM", b); g_kq_bands = 0; kq_pop(now); return; }
        if (el < 900) return;                           /* let the car change the band first */
        if (car_key_put(0xC11) > 0) { g_kq_bands++; g_kq_t = now; }
        return;
    }
    r = car_key_put(c == KQ_NAVI ? 0x811 : c);
    if (r > 0) {
        if (c == KQ_NAVI) { g_away_for_car = 0; LOG(LV_INFO, L"Car keys: NAVI, back to Home"); }
        else LOG(LV_INFO, L"Car key %x", c);
        kq_pop(now);
    } else if (r < 0 || el > 2000) { LOG(LV_WARN, L"Car keys: key %x not taken", c); kq_pop(now); }
}
static int car_source(int which) {                      /* src_bar index 3 Radio, 4 CD, 5 USB, 6 AUX; 1 = the car takes over */
    static const DWORD keys[3] = { 0xC11, 0xA11, 0x17FF };
    car_open();
    if (!g_vok) { say(g_carpid ? L"This car app is not the known one: use Car UI on the Home screen." : L"The car app is not running."); return 0; }
    if (which == 6) {
        BYTE cfg[30];
        DWORD src = 0;
        int k, on = 0;
        if (car_read(CAR_SRC_CFG + 0x10, cfg, 30)) for (k = 0; k < 30; k++) on |= cfg[k] == 9;
        if (!on) { say(L"AUX is off in the car (Factory set, Main icon: AUX)."); return 0; }
        car_read(CAR_VOL, &src, 4);
        LOG(LV_INFO, L"Car source: AUX (now source %d)", src);
        if (src == 8) return 1;                         /* already AUX: just show the car */
        g_auxwant = 1; g_auxtries = 0; g_auxt = 0;
        return 1;
    }
    if (which < 3 || which > 5) return 0;
    g_ckey = keys[which - 3]; g_ckey_t = __imp_GetTickCount(); g_auxwant = 0;
    LOG(LV_INFO, L"Car source: key %x", g_ckey);
    car_src_tick(g_ckey_t);
    return 1;
}
static void tune_tick(DWORD now);
static void car_src_tick(DWORD now) {                   /* 100 ms timer, also while Home is hidden */
    kq_tick(now);
    tune_tick(now);
    if (g_ckey) {
        int r = car_key_put(g_ckey);
        if (r) g_ckey = 0;
        else if (now - g_ckey_t > 2000) { g_ckey = 0; LOG(LV_WARN, L"Car source: the car did not take the key"); }
    }
    if (g_auxwant) {
        DWORD src = 0;
        if (!car_read(CAR_VOL, &src, 4)) { g_auxwant = 0; return; }
        if (src == 8) { g_auxwant = 0; LOG(LV_OK, L"Car source: AUX after %d MODE keys", g_auxtries); return; }
        if (g_auxtries >= 16) { g_auxwant = 0; LOG(LV_WARN, L"Car source: MODE did not reach AUX"); return; }
        if (now - g_auxt < 900) return;                 /* let the car switch before the next MODE */
        if (car_key_put(0x912) > 0) { g_auxtries++; g_auxt = now; }
    }
}
static DWORD g_csrc;                                   /* the car's source as last read (0x31CDD68 +0) */
static int car_go(int which) {                          /* switch the car to Radio (3) / CD (4) / AUX (6), then NAVI back */
    static const int want[7] = { 0, 0, 0, 1, 2, 3, 8 };
    if (!car_source(which)) return 0;
    if (which != 6) kq_add(KQ_WAITSRC | (DWORD)want[which]);
    kq_add(KQ_DELAY | 800);
    kq_add(KQ_NAVI);
    if (g_mplaying) music_toggle();
    hide(0, 0);                                         /* the car's screen is on top until NAVI */
    return 1;
}
/* Radio [likely, from code, Dec 12; docs/device.md 12]: the car app's radio object 0x31CFFC8 (.data, fixed; the key
   handler's literal at 0x1D8D8 must hold it). +0x4E band byte (0..2 FM1..FM3, 3.. AM), +0xA0 record index, records of
   0x20 bytes at +0xA4: [0] frequency (FM in 10 kHz, AM in kHz; the car's own getter 0x1333B0), [1] preset 1..6,
   [2..7] the presets [unknown: checked before use]. Keys (radio handler 0x24F0C, taken while the source is radio):
   presets 0x21FF.. recall / 0x27FF.. save, seek 0x443 / 0x543, tune 0x434 / 0x334, AMS 0x51FF, band = 0xC11 on the
   car's radio screen. */
static DWORD g_rad[0x1A4 / 4], g_rad_t;
static int g_radok, g_rad_dumps;
static void radio_read(DWORD now) {
    DWORD lit = 0;
    if (now - g_rad_t < 400) return;
    g_rad_t = now;
    car_open();
    car_read(CAR_VOL, &g_csrc, 4);
    g_radok = g_carknown && car_read(RADIO_LIT, &lit, 4) && lit == CAR_RADIO && car_read(CAR_RADIO, g_rad, sizeof g_rad);
    if (g_radok && g_rad_dumps < 2 && g_csrc == 1) {    /* first runs: the raw object in the log, to check the fields */
        int i;
        g_rad_dumps++;
        for (i = 0x40 / 4; i < 0x1A4 / 4; i += 8)
            LOG(LV_INFO, L"Radio +%03x: %08x %08x %08x %08x %08x %08x %08x %08x", i * 4, g_rad[i], g_rad[i + 1], g_rad[i + 2], g_rad[i + 3],
                g_rad[i + 4], g_rad[i + 5], i + 6 < 0x1A4 / 4 ? g_rad[i + 6] : 0, i + 7 < 0x1A4 / 4 ? g_rad[i + 7] : 0);
    }
}
static const DWORD *radio_rec(void) { DWORD k = g_rad[0xA0 / 4]; return k < 8 ? &g_rad[(0xA4 + k * 0x20) / 4] : NULL; }
static int radio_fm(DWORD f) { return f >= 6000 && f <= 11000; }
static int radio_am(DWORD f) { return f >= 100 && f < 6000; }
static DWORD radio_now(void) {                         /* the live frequency. Dec 21 car log: the band record's dword 0
                                                          (+0xa4 + band * 0x20) is the stored frequency and stayed 9045
                                                          through 10 seeks; the live one is the display text at +0x49..
                                                          +0x4d, digits backwards ("5409" = 90.45, "58401" = 104.85) */
    const BYTE *b = (const BYTE *)g_rad;
    const DWORD *rec = radio_rec();
    DWORD v = 0, m = 1;
    int i;
    for (i = 0x49; i <= 0x4D && b[i]; i++, m *= 10) {
        if (b[i] < '0' || b[i] > '9') { v = 0; break; }
        v += (DWORD)(b[i] - '0') * m;
    }
    if (radio_fm(v) || radio_am(v)) return v;
    return rec ? rec[0] : 0;                           /* not a number there: the stored one */
}
static void radio_ftext(WCHAR *t, DWORD f, int two) {  /* 10350 -> 103.5 (103.55 with two decimals), 1458 -> 1458 */
    if (radio_fm(f)) {
        if (f % 10 && two) __imp_wsprintfW(t, L"%u.%02u", f / 100, f % 100);
        else __imp_wsprintfW(t, L"%u.%u", f / 100, (f % 100) / 10);
    } else if (radio_am(f)) __imp_wsprintfW(t, L"%u", f);
    else wcpy(t, L"---", 8);
}
static int media_page(void);
static int vs_l(void) { return media_page() ? 158 : g_strip ? -200 : 158; }   /* volume track: the Media page's, the strip's (none in compact) */
static int vs_r(void) { return media_page() ? 686 : g_strip ? -100 : 350; }
#define VS_L vs_l()
static int vol_from_x(int x) { int w = vs_r() - VS_L; x -= VS_L; if (x < 0) x = 0; if (x > w) x = w; return (x * g_vmax + w / 2) / w; }
static void m_volbar_at(HANDLE dc, int cy) {             /* the car volume: - ticks +, centred on cy */
    int i, shown = g_vwant >= 0 ? g_vwant : g_vlev;
    int cm = g_press >= 0 && g_btn[g_press].id == A_CVOL && g_btn[g_press].arg < 0, cp = g_press >= 0 && g_btn[g_press].id == A_CVOL && g_btn[g_press].arg > 0;
    int ch = g_press >= 0 && g_btn[g_press].id == A_HOME && g_btn[g_press].r.top >= cy - 40;
    add_btn(0, cy - 27, 80, cy + 29, A_HOME, 0);        /* Menu, leftmost, as the back arrow on the Menu page (owner, Dec 18) */
    add_btn(80, cy - 27, 142, cy + 29, A_CVOL, -1);
    add_btn(700, cy - 27, 780, cy + 29, A_CVOL, 1);
    ico(dc, ICO_APPS, 48, 45, cy, ch ? T->text : T->icon, T->bg);       /* same colours as the - and + icons */
    ico(dc, ICO_MINUS, 48, 110, cy, cm ? T->text : T->icon, T->bg);
    ico(dc, ICO_PLUS, 48, 739, cy, cp ? T->text : T->icon, T->bg);
    rrect(dc, vs_l(), cy - 6, vs_r(), cy + 7, b_track, 12);
    for (i = 0; i < 64; i++) {
        int x = vs_l() + 6 + (vs_r() - vs_l() - 12) * i / 63, lit = g_vlev >= 0 && g_vmax && shown > 0 && i * g_vmax <= shown * 63;
        fill(dc, x, cy - 3, x + 2, cy + 4, lit ? (g_vmute ? b_icon : b_accent) : b_line);
    }
}
