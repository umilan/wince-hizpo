/* Home: Tools > Test guide (what to try in the car after a new build, one screen per step, like CE Probe's Guide) and
   Tools > Log (Home's log, newest first). Part of home.c (a single translation unit: it #includes every part in order).
   Works / Problem are written to \SDMMC\Home\tests.txt with the step's automatic check, so the next look at the card
   shows what was tried. Edit GSTEPS for each test run: one step per thing a build changed. */
enum { GA_NONE, GA_START, GA_CAL, GA_RADIO, GA_STRIP, GA_THEME, GA_BT, GA_NAV, GA_APPS, GA_FILES, GA_VSHEET, GA_EXT, GA_DONE };
typedef struct { const WCHAR *title, *line[4]; int open, oarg, check; } GStep;
static const GStep GSTEPS[] = {
    { L"Before you start", { L"1. Engine on, phone connected by Bluetooth, music playing.",
        L"2. Each step: Open takes you there. Try it, come back here",
        L"   (Menu > Tools > Test guide), then tap Works or Problem.",
        L"3. A problem: film it if you can. Results go to Home\\tests.txt." }, 0, 0, GA_START },
    { L"Icons (Phosphor, v0.42)", { L"1. Menu, Tools, Apps: tile icons white, names below dimmed?",
        L"2. BT / Radio / SD players, bottom strip: thin outline icons,",
        L"   grey at rest, white while pressed or on (mute, list)?",
        L"3. Do pages open as fast as before?" }, A_HOME, 0, GA_NONE },
    { L"Touch calibration", { L"1. Open: tap the 5 targets, then Save.",
        L"2. Tools > Touch test: tap along the top and bottom edges.",
        L"3. Do the dots land where your finger was?",
        L"4. Buttons near the top of the strip easier to hit?" }, A_CAL, 0, GA_CAL },
    { L"Radio tuning", { L"1. Open: tap a station in the list (FM).",
        L"2. The car's radio screen shows for ~2 s, then Home is back.",
        L"3. Did the station change (sound and frequency)?",
        L"4. Also try seek >> and the preset arrows." }, A_SRC, 3, GA_RADIO },
    { L"Bottom strip", { L"1. On Tools: - / + change the car volume, the bar follows.",
        L"2. Tap the song in the middle: its player opens.",
        L"3. Previous / next in the strip change the song.",
        L"4. Settings > Bottom strip: Compact, check it, back." }, A_TOOLS, 0, GA_STRIP },
    { L"Colours", { L"1. Open: pick a background tint and an accent colour.",
        L"2. Tint text on and off.",
        L"3. Every page changes at once? Tiles readable?",
        L"4. Navigation and Template show the new colours." }, A_SETTINGS, 0, GA_THEME },
    { L"Bluetooth music", { L"1. Open: previous, play / pause, next, mute.",
        L"2. Song and artist change with the song?",
        L"3. The volume bar - / + work?", NULL }, A_SRC, 1, GA_BT },
    { L"Navigation", { L"1. Open: wait for the GPS (speed shows in the panel).",
        L"2. Drive: turn arrows and distances right?",
        L"3. At home it says ARRIVED (within ~60 m)?",
        L"4. Its Home button brings Home back." }, A_NAV, 0, GA_NAV },
    { L"Apps", { L"1. Open: Navit starts? Template starts?",
        L"2. Their Home button brings Home back?",
        L"3. New icons on the Apps page?", NULL }, A_APPS, 0, GA_APPS },
    { L"Files, Total Commander, video, PDF", { L"1. Apps > Files: scroll by dragging, open folders, Back.",
        L"2. A photo: Prev / Next, swipe. A .txt file: readable?",
        L"3. A video / an MP3 opens the Video player; a PDF the PDF reader?",
        L"4. Apps > Total Commander: starts, shows over the car's screen?" }, A_APPS, 0, GA_FILES },
    { L"Car's volume sheet", { L"1. On a Home page tap volume - / + or turn the knob: the car's",
        L"   volume sheet should slide away at once (Settings: Volume sheet Close).",
        L"2. Still stays? Open: Settings > Volume sheet > Minimize, try again.",
        L"3. Tap Works on the one that works (the check says which is on)." }, A_SETTINGS, 0, GA_VSHEET },
    { L"Other programs over the car (v0.48)", { L"1. Apps > Total Commander (or XnView, Task manager): its window shows?",
        L"2. NAVI brings Home back; MENU the car, and the car's buttons work?",
        L"3. Tap the same tile again: the program comes back (not a second copy)?",
        L"4. Home stays running (no restart) after using them?" }, A_APPS, 0, GA_EXT },
    { L"NAVI key and car screens", { L"1. In a player press MENU (the car's screen), then NAVI:",
        L"   Home comes back, no black screen?",
        L"2. The car's CALL key (BAND / CALL): does BT open?",
        L"3. A phone call while Home is up: the car shows the call?" }, 0, 0, GA_NONE },
    { L"Done", { L"1. Ignition off.",
        L"2. Bring the SD card to the Mac: tests.txt and the logs",
        L"   tell the rest.", NULL }, 0, 0, GA_DONE },
};
#define GN ((int)(sizeof GSTEPS / sizeof GSTEPS[0]))
static int g_gstep, g_glog;                             /* g_glog: Log page scroll (lines from the newest) */
static BYTE g_gres[GN];                                 /* 0 not tried, 1 works, 2 problem */

static int guide_tried(void) { int k, n = 0; for (k = 0; k < GN; k++) n += g_gres[k] != 0; return n; }
static int guide_steps(void) { return GN - 2; }        /* the first and the last step are not tests */
static int log_find(const WCHAR *a, const WCHAR *b, WCHAR *out, int max) {   /* newest log line with a (or b) in it */
    int i, found = 0;
    out[0] = 0;
    __imp_EnterCriticalSection(g_cs);
    for (i = g_log_count - 1; i >= 0 && !found; i--) {
        const WCHAR *s = g_log[(g_log_head + i) % LOGN];
        int k, j;
        for (k = 0; s[k] && !found; k++)
            for (j = 0; j < 2; j++) {
                const WCHAR *p = j ? b : a;
                int m = 0;
                if (!p) continue;
                while (p[m] && s[k + m] == p[m]) m++;
                if (!p[m]) { wcpy(out, s, max); found = 1; break; }
            }
    }
    __imp_LeaveCriticalSection(g_cs);
    return found;
}
static void g_check(int c, WCHAR *t, int max, int *ok) {   /* the step's automatic check: one line, ok 1 good / 0 info / -1 bad */
    WCHAR l[160];
    *ok = 0; t[0] = 0;
    switch (c) {
    case GA_START:
        __imp_wsprintfW(t, L"Home %s. ", VERSION);
        if (g_logf != INVALID_HANDLE) { wcat(t, L"SD card writable: results go to Home\\tests.txt", max); *ok = 1; }
        else { wcat(t, L"Cannot write to the SD card: results not saved", max); *ok = -1; }
        break;
    case GA_CAL:
        if (log_find(L"Touch calibration:", NULL, l, 160)) wcpy(t, l, max);
        else wcpy(t, g_cal ? L"Calibration: on" : L"Calibration: off (not done yet)", max);
        *ok = g_cal ? 1 : 0;
        break;
    case GA_RADIO:
        if (log_find(L"Radio: on ", L"Radio: gave up", l, 160)) { wcpy(t, l, max); *ok = l[9] == 'W' ? -1 : 1; }   /* "hh:mm:ss WRN" */
        else wcpy(t, L"No tuning yet", max);
        break;
    case GA_STRIP:
        __imp_wsprintfW(t, L"Strip: %s.  Car volume: %d of %d", g_strip ? L"Compact" : L"Player", g_vlev, g_vmax);
        *ok = g_vlev >= 0 ? 1 : -1;
        break;
    case GA_THEME: __imp_wsprintfW(t, L"Colours: %s", T->name); break;
    case GA_BT:
        wcpy(t, bt_connected() ? L"Phone connected" : L"No phone connected", max);
        *ok = bt_connected() ? 1 : -1;
        break;
    case GA_NAV:
        if (nav_app() < 0) { wcpy(t, L"The Navigation app is not on the SD card (Apps\\Navigation)", max); *ok = -1; }
        else if (log_find(L"Started app Navigation", NULL, l, 160)) { wcpy(t, l, max); *ok = 1; }
        else wcpy(t, L"Navigation app found, not started yet", max);
        break;
    case GA_APPS:
        __imp_wsprintfW(t, L"%d apps on the SD card", g_nreg);
        if (log_find(L"Started app ", NULL, l, 160)) { wcat(t, L".  Last: ", max); wcat(t, l + 13, max); }
        *ok = g_nreg > 0;
        break;
    case GA_FILES: {
        int i, n = 0;
        for (i = 0; i < g_nreg; i++)
            if (wieq(wbase(g_reg[i].exe), L"Files.exe") || wieq(wbase(g_reg[i].exe), L"cecmd.exe") ||
                wieq(wbase(g_reg[i].exe), L"player.exe") || wieq(wbase(g_reg[i].exe), L"PocketXpdf.exe")) n++;
        __imp_wsprintfW(t, L"%d of 4 (Files, Total Commander, Video, PDF) on the SD card", n);
        if (log_find(L"Started app Files", L"Started app Total Commander", l, 160)) { wcat(t, L".  Last: ", max); wcat(t, l + 13, max); }
        *ok = n == 4 ? 1 : n ? 0 : -1;
        break;
    }
    case GA_EXT:
        if (log_find(L"above the car", L"no visible window", l, 160)) { wcpy(t, l, max); *ok = !!whas_i(l, L"above the car"); }
        else wcpy(t, L"No program started since this build yet.", max);
        if (log_find(L"Asked to close", NULL, l, 160)) { wcat(t, L"  /  ", max); wcat(t, l, max); }
        break;
    case GA_VSHEET:
        __imp_wsprintfW(t, L"Mode: %s", g_vsheet == 2 ? L"Minimize" : g_vsheet ? L"Close" : L"Normal (off)");
        if (log_find(L"Volume sheet: closed early", L"Volume sheet: not the known", l, 160)) { wcat(t, L".  ", max); wcat(t, l + 14, max); *ok = whas_i(l, L"closed early") ? 1 : -1; }
        else wcat(t, L".  Not closed early yet", max);
        break;
    case GA_DONE: {
        int w = 0, p = 0, i;
        for (i = 1; i < GN - 1; i++) { if (g_gres[i] == 1) w++; if (g_gres[i] == 2) p++; }
        __imp_wsprintfW(t, L"%d work, %d with a problem, %d not tried", w, p, GN - 2 - w - p);
        *ok = p ? -1 : w ? 1 : 0;
        break;
    }
    }
}
static void g_record(int res) {                         /* Works / Problem: a line in tests.txt, then the next step */
    WCHAR p[MAXP], t[400], c[200];
    SYSTEMTIME st;
    HANDLE h;
    int ok;
    g_gres[g_gstep] = (BYTE)res;
    g_check(GSTEPS[g_gstep].check, c, 200, &ok);
    __imp_GetLocalTime(&st);
    __imp_wsprintfW(t, L"%04d-%02d-%02d %02d:%02d  Home %s  %s: %s", st.year, st.month, st.day, st.hour, st.minute, VERSION,
                    GSTEPS[g_gstep].title, res == 1 ? L"WORKS" : L"PROBLEM");
    if (c[0]) { wcat(t, L"  (", 400); wcat(t, c, 400); wcat(t, L")", 400); }
    wcpy(p, g_dir, MAXP); wcat(p, L"\\tests.txt", MAXP);
    h = fopen_w(p, 1);
    if (h != INVALID_HANDLE) { fputln(h, t); __imp_CloseHandle(h); }
    LOG(res == 1 ? LV_OK : LV_WARN, L"Test guide: %s: %s", GSTEPS[g_gstep].title, res == 1 ? L"works" : L"problem");
    if (g_gstep < GN - 1) g_gstep++;
}
static void paint_guide(HANDLE dc) {
    static const WCHAR *const L6[] = { L"Tools", L"Back", L"Open", L"Problem", L"Works", L"Next" };
    static const int I6[] = { A_TOOLS, A_GBACK, A_GOPEN, A_GBAD, A_GOK, A_GNEXT };
    const GStep *s = &GSTEPS[g_gstep];
    WCHAR t[200];
    int i, y = HDR_H + 4, ok, last = g_gstep == GN - 1;
    __imp_wsprintfW(t, L"Test guide  %d / %d", g_gstep + 1, GN);
    header(dc, t);
    m_upper(t, s->title, 60);
    text(dc, t, 22, y, g_sw - 22, y + 34, f_mhdr, T->accent, DT_ONE);
    if (g_gres[g_gstep]) text(dc, g_gres[g_gstep] == 1 ? L"WORKS" : L"PROBLEM", 500, y, g_sw - 22, y + 34, f_mtab, g_gres[g_gstep] == 1 ? RGBc(60, 200, 90) : RGBc(235, 60, 60), DT_R);
    y += 40;
    for (i = 0; i < 4; i++) if (s->line[i]) { text(dc, s->line[i], 22, y, g_sw - 22, y + 30, f_mtab, T->text, DT_ONE); y += 32; }
    g_check(s->check, t, 200, &ok);
    if (t[0]) {
        y = bar_y() - 44;
        rrect(dc, 12, y, g_sw - 12, y + 36, b_tile, 8);
        ico(dc, ok > 0 ? ICO_CHECK : ok < 0 ? ICO_CLOSE : ICO_INFO, 24, 34, y + 18, ok > 0 ? RGBc(60, 200, 90) : ok < 0 ? RGBc(235, 60, 60) : T->icon, T->tile);
        text(dc, t, 52, y, g_sw - 22, y + 36, f_mtime, T->light, DT_ONE);
    }
    {                                                   /* the bar: buttons that do nothing on this step are left out */
        const WCHAR *lb[6];
        int id[6], n = 0;
        for (i = 0; i < 6; i++) {
            if (i == 1 && g_gstep == 0) continue;
            if (i == 2 && !s->open) continue;
            if ((i == 3 || i == 4) && (g_gstep == 0 || last)) continue;
            if (i == 5 && last) continue;
            lb[n] = L6[i]; id[n] = I6[i]; n++;
        }
        bar(dc, n, lb, id, -1);
    }
}
static void paint_log(HANDLE dc) {                      /* Home's log, newest on top */
    static const WCHAR *const L4[] = { L"Tools", L"Newer", L"Older", L"Newest" };
    static const int I4[] = { A_TOOLS, A_LOGUP, A_LOGDN, A_LOGTOP };
    int rows = (bar_y() - 8 - HDR_H) / 26, i, y = HDR_H;
    WCHAR t[40];
    __imp_wsprintfW(t, L"Log  (%d lines)", g_log_count);
    header(dc, t);
    if (g_glog > g_log_count - rows) g_glog = g_log_count - rows;
    if (g_glog < 0) g_glog = 0;
    __imp_EnterCriticalSection(g_cs);
    for (i = 0; i < rows && g_glog + i < g_log_count; i++, y += 26) {
        int s = (g_log_head + g_log_count - 1 - g_glog - i) % LOGN, lv = g_loglv[s];
        text(dc, g_log[s], 14, y, g_sw - 14, y + 26, f_small, lv == LV_ERR ? RGBc(235, 60, 60) : lv == LV_WARN ? RGBc(250, 190, 40) : lv == LV_OK ? T->text : T->light, DT_ONE);
    }
    __imp_LeaveCriticalSection(g_cs);
    bar(dc, 4, L4, I4, -1);
}
static void guide_action(int id) {
    int rows = (bar_y() - 8 - HDR_H) / 26;
    switch (id) {
    case A_GUIDE: g_page = PG_GUIDE; break;
    case A_GBACK: if (g_gstep > 0) g_gstep--; break;
    case A_GNEXT: if (g_gstep < GN - 1) g_gstep++; break;
    case A_GOK: g_record(1); break;
    case A_GBAD: g_record(2); break;
    case A_LOG: g_page = PG_LOG; g_glog = 0; break;
    case A_LOGUP: g_glog -= rows - 1; if (g_glog < 0) g_glog = 0; break;
    case A_LOGDN: g_glog += rows - 1; break;
    case A_LOGTOP: g_glog = 0; break;
    }
}
