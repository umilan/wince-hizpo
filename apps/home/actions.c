/* Home: actions, hit testing, window procedure. Part of home.c (a single translation unit: it #includes every part in order). */
/* ---------------- actions ---------------- */
static void action(int id, int arg) {
    DWORD now = __imp_GetTickCount();
    switch (id) {
    case A_HOME: g_page = PG_HOME; break;
    case A_CMUTE:                                       /* the car's mute key 0x712 (toggles, like the panel) */
        car_open();
        if (!g_vok) { say(g_carpid ? L"This car app is not the known one: mute with the knob." : L"The car app is not running."); break; }
        g_ckey = 0x712; g_ckey_t = now; car_src_tick(now);
        break;
    case A_BSET: arg = 1;                               /* BT page: the BT icon goes straight to the car's BT screen, no sheet (owner, Dec 23) */
        /* fall through */
    case A_SHEET:
        g_sheet = 0;
        if (!arg) break;
        car_open();
        if (!g_vok) { say(L"The car app is not the known one (or not running): use Car UI in Tools."); break; }
        /* 1: the car's own BT screen. Its key is not known yet (GotoWin 7 sits in the key path 0x39990, not mapped):
           until then the car's main menu, where BT is one tap. 2: the car's main menu (0x511). */
        kq_add(0x511);
        if (g_mplaying) music_toggle();
        LOG(LV_INFO, L"BT sheet: %s", arg == 1 ? L"car's BT screen (main menu for now)" : L"car's main menu");
        hide(1, 0);
        return;
    case A_CVOL: car_vol_set((g_vwant >= 0 ? g_vwant : g_vlev) + arg); break;
    case A_NAV:
        if (nav_app() >= 0) launch_reg(nav_app());       /* our Navigation app; Navit is on the Apps page */
        else say(L"The Navigation app is not on the SD card: copy the Apps\\Navigation folder onto it.");
        break;
    case A_APPS: g_page = PG_APPS; g_scroll = 0; g_apps_all = 0; break;
    case A_CLOCKS: g_page = PG_CLOCKS; break;
    case A_CTAB: g_ctab = arg; break;
    case A_SETTINGS: g_page = PG_SETTINGS; break;
    case A_VIDEO: g_page = PG_VIDEO; g_vauto = 1; break;
    case A_MUSIC: g_page = PG_MUSIC; break;
    case A_MEDIA: g_page = PG_BT; bt_read(now, 1); break;
    case A_BT: g_page = PG_PHONE; if (g_btab == BT_MUSIC) g_btab = BT_CALLS; g_bscroll = 0; bt_read(now, 1); break;
    case A_MREP: g_repeat = (g_repeat + 1) % 3; save_settings(); break;
    case A_SRC:
        if (arg == 1) { g_page = PG_BT; bt_read(now, 1); }
        else if (arg == 2) { if (g_page == PG_MUSIC) g_mlist = !g_mlist; g_page = PG_MUSIC; }   /* SD again: the song list */
        else if (arg == 7) { g_page = PG_VIDEO; g_vauto = 1; }
        else if (arg == 3 || arg == 4 || arg == 6) {    /* Radio / CD / AUX: our page; switch the car's source if needed */
            static const DWORD want[7] = { 0, 0, 0, 1, 2, 0, 8 };
            g_page = arg == 3 ? PG_RADIO : arg == 4 ? PG_CD : PG_AUX;
            g_rad_t = now - 1000; radio_read(now);
            if (g_kqn) break;                           /* already switching */
            if (g_vok && g_csrc != want[arg] && car_go(arg)) return;
            if (!g_vok) say(g_carpid ? L"This car app is not the known one: use Car UI in Tools." : L"The car app is not running.");
        } else if (car_source(arg)) {                   /* USB: the car's own screen comes up: step aside like Car UI */
            if (g_mplaying) music_toggle();
            hide(1, 0);
            return;
        }
        break;
    case A_RSEEK: case A_RTUNE: case A_RPRE: case A_RSCAN: case A_CDKEY: {   /* car keys, Home stays in front */
        DWORD held = now - g_down_t, k;
        car_open();
        if (!g_vok) { say(L"The car app is not the known one (or not running)."); break; }
        if (id == A_RSCAN && held < 1500) { say(L"Hold the magnifier 2 s: it scans and stores stations over the presets."); break; }
        k = id == A_RSEEK ? (arg > 0 ? 0x443 : 0x543) : id == A_RTUNE ? (arg > 0 ? 0x434 : 0x334)
          : id == A_RPRE ? (held >= 1500 ? 0x27FF : 0x21FF) + 0x100 * (DWORD)(arg - 1) : id == A_RSCAN ? 0x51FF : arg > 0 ? 0x442 : 0x542;
        if (id == A_RPRE && held >= 1500) { WCHAR t[40]; __imp_wsprintfW(t, L"Stored on preset %d", arg); say(t); }
        if (id == A_RSCAN) say(L"Scanning: the presets fill with the stations found.");
        if (id == A_CDKEY || g_tune_scr || g_tune || g_scan) { kq_add(k); break; }   /* CD; or the radio screen is already up */
        kq_add(0xC11); kq_add(KQ_DELAY | 900); kq_add(k);   /* the car acts on radio keys only on its radio screen */
        kq_add(KQ_DELAY | (k == 0x443 || k == 0x543 || k == 0x51FF ? 4000 : 1200)); kq_add(KQ_NAVI);
        hide(0, 0);
        return;
    }
    case A_RST: case A_RROW: {                          /* a station: the next / previous one in the list, or a row */
        const DWORD *rec = g_radok ? radio_rec() : NULL;
        DWORD fq = rec ? radio_now() : 0, want = 0;
        st_ready();
        if (!g_nst) { say(L"The station list is empty: scan or reset it in settings."); break; }
        if (id == A_RROW) { if (arg >= 0 && arg < g_nst) want = g_stf[arg]; }
        else if (arg > 0) { int j; for (j = 0; j < g_nst && g_stf[j] <= fq; j++) {} want = g_stf[j < g_nst ? j : 0]; }
        else { int j; for (j = g_nst - 1; j >= 0 && g_stf[j] >= fq; j--) {} want = g_stf[j >= 0 ? j : g_nst - 1]; }
        if (!want) break;
        g_scan = 0;
        car_open();
        if (!g_vok) { say(L"The car app is not the known one (or not running)."); break; }
        tune_to(want);
        if (g_csrc != 1 && !g_kqn && car_go(3)) return;  /* radio first: the car's screen, then NAVI back */
        if (g_csrc == 1 && rec && radio_am(fq) && !g_kqn) {   /* on AM: the car's band key to FM first (its radio screen) */
            kq_add(0xC11); kq_add(KQ_DELAY | 900); kq_add(KQ_BAND | 0); kq_add(KQ_DELAY | 700);
            g_tune_scr = 1;                             /* the radio screen is up: tune there, then NAVI */
            LOG(LV_INFO, L"Radio: AM -> FM for %u", want);
            hide(0, 0);
            return;
        }
        break;
    }
    case A_RLIST: g_rlist = !g_rlist; break;
    case A_RSHEET:
        if (arg != 4) g_sheet = 0;                      /* the check box row keeps the sheet open */
        if (!arg) break;
        car_open();
        if (!g_vok && arg != 2) { say(L"The car app is not the known one (or not running)."); break; }
        if (arg == 1) { if (g_scan) { scan_end(); } else if (g_csrc == 1) { scan_start(); say(L"Scanning the FM band: the list fills with what is found."); } else say(L"Switch to the radio first."); }
        else if (arg == 2) { g_scan = 0; g_tune = 0; st_default(); g_nst = -1; save_settings(); st_ready(); g_rscroll = 0; say(L"Station list reset to your list."); }
        else if (arg == 3) {                            /* AM / FM: band keys on the car's radio screen, then NAVI */
            const DWORD *rec = g_radok ? radio_rec() : NULL;
            int am = !(rec && radio_am(radio_now()));
            if (g_kqn || g_csrc != 1) { say(L"Switch to the radio first."); break; }
            g_tune = 0; g_scan = 0;
            kq_add(0xC11); kq_add(KQ_DELAY | 900); kq_add(KQ_BAND | (DWORD)am); kq_add(KQ_DELAY | 700); kq_add(KQ_NAVI);
            LOG(LV_INFO, L"Radio: switching to %s", am ? L"AM" : L"FM");
            hide(0, 0);
            return;
        } else if (arg == 4) { g_ta = !g_ta; save_settings(); g_ta_send = g_ta; }
        else if (arg == 5) { if (car_source(3)) { hide(1, 0); return; } }
        break;
    case A_RBAND:                                       /* band: 0xC11 opens the car's radio screen, 0xC11 again = next band */
        car_open();
        if (!g_vok || g_kqn) break;
        kq_add(0xC11); kq_add(KQ_DELAY | 900); kq_add(0xC11); kq_add(KQ_DELAY | 700); kq_add(KQ_NAVI);
        hide(0, 0);
        return;
    case A_CARSCR:                                      /* the car's own screen for this source (CD: track list) */
        if (car_source(arg)) { hide(1, 0); return; }
        break;
    case A_MLIST:
        g_mlist = !g_mlist;
        if (!g_mlist) break;
        if (g_cur >= 0 && (g_cur < g_mscroll || g_cur >= g_mscroll + music_rows())) {
            g_mscroll = g_cur;
            if (g_mscroll > g_nsong - music_rows()) g_mscroll = g_nsong - music_rows();
            if (g_mscroll < 0) g_mscroll = 0;
        }
        break;
    case A_BTAB: case A_BCLIST: case A_BPLAY: case A_BPREV: case A_BNEXT: case A_BCONN: case A_BPBSYNC: case A_BROW:
    case A_BKEY: case A_BDEL: case A_BDIAL: case A_BANS: case A_BHANG: case A_BMIC: case A_BAUDIO: bt_action(id, arg); break;
    case A_SONG: make_order(arg); music_play(arg); break;   /* the side list stays */
    case A_MPLAY: music_toggle(); break;
    case A_MNEXT: if (g_cur < 0) music_toggle(); else music_step(1); break;
    case A_MPREV: {
        DWORD pos, dur;
        if (music_pos(&pos, &dur) && pos > 3) music_seek(0);            /* like every player: restart first */
        else if (g_cur >= 0) music_step(-1);
        break;
    }
    case A_MVOL: g_mvol += arg; if (g_mvol < 0) g_mvol = 0; if (g_mvol > 10) g_mvol = 10; music_volume(); save_settings(); break;
    case A_MSHUF: g_shuffle = !g_shuffle; make_order(g_cur >= 0 ? g_cur : 0); save_settings(); break;
    case A_MSEEK: {
        DWORD pos, dur;
        int w = g_sw - 40 - 470;
        if (music_pos(&pos, &dur) && dur && w > 0) {
            int x = g_tap_x - 484;
            if (x < 0) x = 0;
            if (x > w) x = w;
            music_seek(dur * (DWORD)x / (DWORD)w);
        }
        break;
    }
    case A_MUP: g_mscroll -= music_rows(); if (g_mscroll < 0) g_mscroll = 0; break;
    case A_MDOWN: if (g_mscroll + music_rows() < g_nsong) g_mscroll += music_rows(); break;
    case A_MCAR:
        if (g_mplaying) music_toggle();
        LOG(LV_INFO, L"Music: opening the car's %s", arg == 1 ? L"Bluetooth music" : L"radio");
        hide(1, 0);
        return;
    case A_VPORT:
        g_vport = arg;
        if (g_vstate == V_BOX) { HANDLE w = tvd_window(); if (w) video_send(w); }   /* new input in the running box */
        break;
    case A_VSNAP: video_snap(); break;
    case A_VBOX:                                       /* the box: tap = full screen (or start), hold 2 s = next size */
        if (now - g_down_t >= 2000) { action(A_VSIZE, 0); return; }
        if (g_vstate == V_BOX) video_start(0);
        else if (g_vstate == V_IDLE) video_start(1);
        break;
    case A_VSIZE:
        g_vsz = (g_vsz + 1) % NVBOX;
        LOG(LV_INFO, L"Video: box size %s", VBOX_L[g_vsz]);
        if (g_vstate == V_BOX) {                       /* running: restart it with the new size */
            video_quit(tvd_window());
            g_vwant_mode = 1; g_vstate = V_QUITTING; g_vt0 = __imp_GetTickCount();
        } else if (VBOXES[g_vsz][3] > 410) say(L"This size covers the buttons: it stops by itself after 10 s.");
        redraw();
        break;
    case A_VSHOW: if (arg == 1 && (g_vstate == V_BOX || g_vstate == V_STARTING)) video_stop(); else video_start(arg); break;
    case A_CEPROBE:
        if (g_ceprobe >= 0) launch(g_ceprobe);
        else say(L"CEProbe.exe is not on the SD card: copy it next to GOCE.exe.");
        break;
    case A_TOUCH: touch_clear(); g_page = PG_TOUCH; break;
    case A_WIN: g_page = PG_TOOLS; break;               /* (old Windows tile: now on the Tools page) */
    case A_WSHEET:
        g_sheet = 0;
        if (arg == 1) wince_desktop();
        else if (arg == 2) wince_files();
        break;
    case A_TCLEAR: touch_clear(); break;
    case A_TKEEP: {   /* the car's touch calibration (in the registry, RAM only) to the unit's flash: RegFlushKey (owner's OK, Dec 23) */
        WCHAR ts[160];
        LONG r;
        int s = touch_sys(ts, 160);
        if (!s || s == g_tsys0) { say(L"Run the car's Calibration first (Setup > Common > Calibration)."); break; }
        if (!p_RegFlushKey) { LOG(LV_WARN, L"Touch: RegFlushKey missing, calibration not kept"); say(L"This unit cannot save the registry (no RegFlushKey)."); break; }
        LOG(LV_INFO, L"Touch: keeping the calibration %s (%d); the one before: %d", ts, s, g_tsys0);
        r = p_RegFlushKey((HANDLE)0x80000002u);         /* HKEY_LOCAL_MACHINE: the hive in \Registry\ */
        if (r) { LOG(LV_ERR, L"Touch: RegFlushKey failed (error %d)", (int)r); say(L"Saving the calibration failed (see the log)."); break; }
        g_tkept = s;
        LOG(LV_OK, L"Touch: calibration kept (registry flushed). Check after the next ignition on.");
        say(L"Calibration kept. Check it after the next ignition on.");
        break;
    }
    case A_TOOLS: g_page = PG_TOOLS; break;
    case A_GOPEN:                                       /* Test guide: Open runs the step's action (a page, an app) */
        if (GSTEPS[g_gstep].open) { action(GSTEPS[g_gstep].open, GSTEPS[g_gstep].oarg); return; }
        break;
    case A_GUIDE: case A_GBACK: case A_GNEXT: case A_GOK: case A_GBAD: case A_LOG: case A_LOGUP: case A_LOGDN: case A_LOGTOP:
        guide_action(id); break;
    case A_LAB: case A_LRUN: case A_LYES: case A_LNO: lab_action(id); break;
    case A_WDESK: wince_desktop(); break;               /* Tools: Desktop / Explorer (experimental, wince.c) */
    case A_WFILES: wince_files(); break;
    case A_CAL: cal_start(); break;
    case A_CALSAVE: if (g_cvalid) cal_save(); break;
    case A_CALOFF:
        g_cal = 0; save_settings(); g_page = PG_TOOLS;
        LOG(LV_INFO, L"Touch calibration: off");
        say(L"Touch calibration is off.");
        break;
    case A_CAR:
        LOG(LV_INFO, L"Car UI: hiding");
        hide(1, 0);
        return;
    case A_APP: launch(arg); break;
    case A_RAPP: launch_reg(arg); break;
    case A_APPVIEW: g_apps_all = !g_apps_all; g_scroll = 0; break;
    case A_UP: g_scroll -= apps_grid() ? GRID_N : apps_rows(); if (g_scroll < 0) g_scroll = 0; break;
    case A_DOWN:
        if (apps_grid()) { if (g_scroll + GRID_N < g_nreg) g_scroll += GRID_N; }
        else if (g_scroll + apps_rows() < g_napp) g_scroll += apps_rows();
        break;
    case A_RESCAN: scan_apps(); g_scroll = 0; break;
    case A_SW_GO:
        if (g_sw_run) { g_sw_acc += now - g_sw_t0; g_sw_run = 0; }
        else { g_sw_t0 = now; g_sw_run = 1; }
        break;
    case A_SW_LAP: if (g_sw_run && g_nlap < 60) g_laps[g_nlap++] = sw_ms(); break;
    case A_SW_RESET: g_sw_run = 0; g_sw_acc = 0; g_nlap = 0; break;
    case A_TM_PRESET: g_tm_set = (DWORD)arg * 60; g_tm_left = g_tm_set * 1000; break;
    case A_TM_MINUS: if (g_tm_set > 60) g_tm_set -= 60; g_tm_left = g_tm_set * 1000; break;
    case A_TM_PLUS: if (g_tm_set < 180 * 60) g_tm_set += 60; g_tm_left = g_tm_set * 1000; break;
    case A_TM_GO:
        if (g_tm_alarm) { g_tm_alarm = 0; g_tm_left = g_tm_set * 1000; }
        else if (g_tm_run) { g_tm_left = tm_left(); g_tm_run = 0; }
        else { if (!g_tm_left) g_tm_left = g_tm_set * 1000; g_tm_end = now + g_tm_left; g_tm_run = 1; }
        break;
    case A_TM_RESET: g_tm_run = g_tm_alarm = 0; g_tm_left = g_tm_set * 1000; break;
    case A_TINT: case A_ACCENT: case A_TTEXT:          /* Settings: background tint, accent, tinted text */
        if (id == A_TINT) g_tint = arg; else if (id == A_ACCENT) g_accent = arg; else g_ttext = !g_ttext;
        make_brushes(); save_settings(); write_theme(); LOG(LV_INFO, L"Theme: %s", T->name);
        break;
    case A_CLOCK: g_clock24 = arg; save_settings(); break;
    case A_VSHEET: g_vsheet = arg; save_settings(); LOG(LV_INFO, L"Volume sheet: mode %s", SH_MODE[arg]); break;
    case A_STRIP: g_strip = arg; save_settings(); LOG(LV_INFO, L"Bottom strip: %s", arg ? L"compact" : L"player"); break;
    case A_CLOSE: LOG(LV_INFO, L"Home closed"); __imp_DestroyWindow(g_hwnd); return;
    }
    redraw();
}
static int hit(int x, int y) {
    for (int i = g_nbtn - 1; i >= 0; i--)
        if (x >= g_btn[i].r.left && x < g_btn[i].r.right && y >= g_btn[i].r.top && y < g_btn[i].r.bottom) return i;
    return -1;
}

/* ---------------- window procedure ---------------- */
static int g_down_y, g_down_x, g_down_scroll, g_dragged;
static LRESULT wndproc(HANDLE hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    int x = (short)(lp & 0xFFFF), y = (short)((unsigned)lp >> 16);
    if (cal_active() && g_page != PG_CAL && msg >= 0x0200 && msg <= 0x0202) {   /* touch calibration: where the finger really was */
        x = cal_map(x, g_calx, CAL_SX, g_sw); y = cal_map(y, g_caly, CAL_SY, g_sh);
    }
    switch (msg) {
    case 0x0014: return 1;                                 /* WM_ERASEBKGND */
    case 0x000F: on_paint(hwnd); return 0;                 /* WM_PAINT */
    case 0x0201:                                           /* WM_LBUTTONDOWN */
        __imp_SetCapture(hwnd);
        if (g_page == PG_TOUCH) touch_event(x, y, 0);
        if (g_page == PG_CAL && cal_down(x, y)) { g_press = -1; redraw(); return 0; }
        g_down_t = __imp_GetTickCount();
        g_down_y = y; g_down_x = x; g_down_scroll = g_page == PG_RADIO ? g_rscroll : g_page == PG_MUSIC ? g_mscroll : g_page == PG_PHONE ? g_bscroll : g_scroll; g_dragged = 0;
        if (g_tm_alarm) { action(A_TM_GO, 0); g_press = -1; return 0; }   /* any tap stops the alarm */
        g_press = y >= HDR_H ? hit(x, y) : -1;
        if (!g_sheet && y >= (media_page() ? 410 : cbot()) && x >= VS_L - 16 && x < vs_r() + 16 && g_vlev >= 0) { g_vdrag = 1; g_press = -1; car_vol_set(vol_from_x(x)); }
        redraw();
        return 0;
    case 0x0200:                                           /* WM_MOUSEMOVE: drag the app list, the volume */
        if (g_page == PG_TOUCH) { if (wp & 1) { touch_event(x, y, 1); redraw(); } return 0; }
        if ((wp & 1) && g_vdrag && g_vok) { int v = vol_from_x(x); if (v != g_vwant) { car_vol_set(v); redraw(); } return 0; }
        if ((wp & 1) && g_page == PG_RADIO && g_rlist && !g_sheet && g_down_x >= RL_L && g_down_y >= music_top() && g_down_y < 404) {
            int dy = y - g_down_y, s;
            if (dy > 20 || dy < -20) { g_dragged = 1; g_press = -1; }
            if (g_dragged) {
                s = g_down_scroll - dy / MROW;
                if (s > g_nst - music_rows()) s = g_nst - music_rows();
                if (s < 0) s = 0;
                if (s != g_rscroll) { g_rscroll = s; redraw(); }
            }
        }
        if ((wp & 1) && g_page == PG_MUSIC && g_mlist && g_down_x >= ML_L && g_down_y >= music_top() && g_down_y < 404) {
            int dy = y - g_down_y, s;
            if (dy > 20 || dy < -20) { g_dragged = 1; g_press = -1; }
            if (g_dragged) {
                s = g_down_scroll - dy / MROW;
                if (s > g_nsong - music_rows()) s = g_nsong - music_rows();
                if (s < 0) s = 0;
                if (s != g_mscroll) { g_mscroll = s; redraw(); }
            }
        }
        if ((wp & 1) && g_page == PG_PHONE && (g_btab == BT_CALLS || g_btab == BT_CONTACTS) && g_down_y >= bt_top() && g_down_y < bar_y()) {
            int dy = y - g_down_y, s, n = bt_count();
            if (dy > 20 || dy < -20) { g_dragged = 1; g_press = -1; }
            if (g_dragged) {
                s = g_down_scroll - dy * (n > 200 ? 3 : 1) / BT_ROW;  /* long contact lists scroll faster */
                if (s > n - bt_rows()) s = n - bt_rows();
                if (s < 0) s = 0;
                if (s != g_bscroll) { g_bscroll = s; redraw(); }
            }
        }
        if ((wp & 1) && g_page == PG_APPS && g_down_y < bar_y()) {
            int dy = y - g_down_y, s;
            if (dy > 20 || dy < -20) { g_dragged = 1; g_press = -1; }
            if (g_dragged) {
                s = g_down_scroll - dy / ROW_H;
                if (s > g_napp - apps_rows()) s = g_napp - apps_rows();
                if (s < 0) s = 0;
                if (s != g_scroll) { g_scroll = s; redraw(); }
            }
        }
        return 0;
    case 0x0202: {                                         /* WM_LBUTTONUP */
        int i = g_press;
        __imp_ReleaseCapture();
        g_press = -1;
        if (g_page == PG_TOUCH) touch_event(x, y, 2);
        if (g_vdrag) { g_vdrag = 0; redraw(); return 0; }
        g_tap_x = x;
        if (i >= 0 && !g_dragged && hit(x, y) == i && y >= HDR_H) action(g_btn[i].id, g_btn[i].arg);
        else redraw();
        return 0;
    }
    case WM_HOMESHOW:                                      /* one of our apps: its Home button */
        g_away_until = 0;
        g_away_for_car = 0;
        LOG(LV_INFO, L"Shown again (an app's Home button)");
        g_page = PG_APPS;
        show_again();
        return 0;
    case WM_COMEBACK: {                                    /* NAVI pressed again, or the car app re-launched us */
        DWORD now = __imp_GetTickCount();
        if ((int)(g_away_until - now) > 0) return 0;     /* just started a program: let it have the screen */
        if (g_vstate == V_SHOWING) {                     /* NAVI during the video: close it and come back */
            HANDLE w = tvd_window();
            if (w) __imp_ShowWindow(w, 0);
            video_quit(w);
            g_vstate = V_IDLE;
            g_page = PG_VIDEO;
            LOG(LV_INFO, L"Video: closed by NAVI");
        }
        if (g_away_for_car && now - g_hidden_at < 5000)
            say(L"To reach the car screens, press the car's MENU key.");
        g_away_for_car = 0;
        LOG(LV_INFO, L"Shown again (NAVI)");
        show_again();
        return 0;
    }
    case 0x0113:                                           /* WM_TIMER */
        if (wp == 1) {
            /* Right after NAVI the car brings its own (navi host) screen to the front once, while the copy it started
               is still running; hiding then lost Home 2 s after NAVI (unit, Dec 8 2026). For the first 4 s after
               showing, take the front back instead; later a car screen in front (MENU key, call, camera) means the
               user went to the car: hide, so its taps reach it. */
            DWORD now = __imp_GetTickCount();
            int grace = now - g_shown_at < 4000;
            start_ok_tick(now);
            wince_tick(now);
            if (car_took_over(g_hwnd, !grace)) {             /* car screen in front: get out of the way of its taps */
                LOG(LV_INFO, L"Car screen came to the front - Home hidden");
                hide(1, 0);
                return 0;
            }
            if (grace && p_GetForegroundWindow && p_IsWindowVisible && p_IsWindowVisible(g_hwnd)) {
                HANDLE fg = p_GetForegroundWindow();
                if (fg && fg != g_hwnd) {
                    static DWORD last_log;
                    if (now - last_log > 4000) { last_log = now; LOG(LV_INFO, L"Car screen came to the front right after NAVI - taking it back"); }
                    if (p_SetWindowPos) p_SetWindowPos(g_hwnd, (HANDLE)-1, 0, 0, 0, 0, 0x43);
                    __imp_SetForegroundWindow(g_hwnd);
                }
            }
        }
        if (wp == 1) {
            DWORD now = __imp_GetTickCount();
            static DWORD last_min = 99;
            SYSTEMTIME st;
            video_tick(now);
            ext_tick(now);                             /* a started program's window: above the car, or back under */
            lab_tick(now);                             /* Window lab trial (lab.c) */
            car_src_tick(now);                         /* also while hidden: AUX steps through MODE on the car's screens */
            {   /* the system touch calibration (the car's Setup > Calibration): changed while Home runs? (v0.60) */
                static DWORD tsys_t;
                if (now - tsys_t >= 2000) {
                    WCHAR ts[160];
                    int s;
                    tsys_t = now;
                    s = touch_sys(ts, 160);
                    if (s != g_tsys) {
                        g_tsys = s;
                        LOG(LV_OK, L"Touch: system calibration changed: %s (%d); Home's own correction %s", ts[0] ? ts : L"none", s,
                            !g_cal ? L"not set" : cal_active() ? L"on" : L"off (the system one is new)");
                    }
                }
            }
            if (p_IsWindowVisible && p_IsWindowVisible(hwnd)) {   /* car volume: only while Home is on screen */
                car_vol_step(now);
                if (car_vol_read() || g_vwant >= 0) redraw();
                if ((g_page == PG_BT || g_page == PG_PHONE) && now - g_bread_t >= 500) { g_bread_t = now; bt_read(now, 0); redraw(); }
                if ((g_page == PG_RADIO || g_page == PG_CD || g_page == PG_AUX) && now - g_rad_t >= 500) { radio_read(now); redraw(); }
                if (!media_page() && g_page != PG_TOUCH && g_page != PG_CAL && !g_sheet && now - g_rad_t >= 1000) {   /* the bottom strip's now playing */
                    WCHAR sig[128];
                    radio_read(now);                    /* also the car's source */
                    if (g_csrc == 5 && now - g_bread_t >= 1000) { g_bread_t = now; bt_read(now, 0); }
                    strip_sig(sig);
                    if (!wieq(sig, g_strip_last)) redraw();
                }
            }
            if (music_tick() && (g_page == PG_MUSIC || g_page == PG_HOME) && p_IsWindowVisible && p_IsWindowVisible(hwnd)) redraw();
            if ((int)(g_away_until - now) > 0 && p_IsWindowVisible && p_IsWindowVisible(g_hwnd)) __imp_ShowWindow(g_hwnd, 0);
            if (g_tm_run && !tm_left()) {                  /* timer done: come to the front, flash, beep */
                g_tm_run = 0; g_tm_alarm = 1; g_tm_left = 0; g_tm_alarm_t = now;
                g_page = PG_CLOCKS; g_ctab = 2;
                LOG(LV_OK, L"Timer: %u min done", g_tm_set / 60);
                show_again();
                __imp_CreateThread(NULL, 0, beep_thread, NULL, 0, NULL);
            }
            if (g_tm_alarm && now - g_tm_alarm_t > 60000) g_tm_alarm = 0;
            __imp_GetLocalTime(&st);
            {
                static WORD last_sec = 99;               /* the big clock shows seconds */
                int sec_tick = g_page == PG_CLOCKS && g_ctab == 0 && st.second != last_sec;
                last_sec = st.second;
                if (g_sw_run || g_tm_run || g_tm_alarm || g_banner[0] || st.minute != last_min || sec_tick) redraw();
            }
            last_min = st.minute;
        } else if (wp == 3) {                               /* the car's volume sheet: close it early (Settings) */
            if (p_IsWindowVisible && p_IsWindowVisible(hwnd)) car_sheet_tick(__imp_GetTickCount());
        } else if (wp == 2) {                               /* startup work after the first paint */
            __imp_KillTimer(hwnd, 2);
            scan_apps();
            redraw();
        }
        return 0;
    case 0x0010: {                                         /* WM_CLOSE from another program (Dec 17: Home quit after a task
                                                              manager / XnView start): Home is the launcher, it stays */
        WCHAR c[32];
        HANDLE fg = p_GetForegroundWindow ? p_GetForegroundWindow() : NULL;
        DWORD pid = 0;
        c[0] = 0;
        if (fg && p_GetClassNameW) p_GetClassNameW(fg, c, 32);
        if (fg && p_GetWindowThreadProcessId) p_GetWindowThreadProcessId(fg, &pid);
        LOG(LV_WARN, L"Asked to close (WM_CLOSE) - ignored; foreground: %x \"%s\" (pid %x)", (unsigned)fg, c, (unsigned)pid);
        return 0;
    }
    case 0x0002:                                           /* WM_DESTROY */
        if (g_vstate != V_IDLE) video_quit(tvd_window());
        music_stop();
        g_hwnd = NULL;
        __imp_PostQuitMessage(0);
        return 0;
    }
    return __imp_DefWindowProcW(hwnd, msg, wp, lp);
}
