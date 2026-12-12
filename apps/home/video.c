/* Home: video input (tvd_service). Part of home.c (a single translation unit: it #includes every part in order). */
/* ---------------- video input ----------------
   The unit's ROM has MTK's CVBS-in demo, \Windows\tvd_service.exe (window class "tvd_demo"). It drives
   only the video decoder (TVD1:) and the display overlay, never the audio, so Bluetooth music keeps
   playing (the car's own AV-IN screen switches the audio source too). It takes the registered message
   "tvdctrlmsg": wParam = CHA port << 16 | CHB port, lParam = CHA output << 16 | CHB output
   (output 1 = front screen, 0 = none; port 5 = none); 0xFFFF, 0xFFFF makes it quit. A tap on its
   window stops the picture and hides the window. Worked out from tvd_service.exe and its test GUI
   tvd_tc_vfy.exe (Dec 2026); see docs/device.md. */
#define TVD_EXE L"\\Windows\\tvd_service.exe"
/* Picture in a box: tvd_service shows its overlay with IDirectDrawSurface::UpdateOverlay(NULL, primary, NULL, SHOW)
   (VA 0x12f40, the only call that shows it): no destination rectangle, so full screen. Home keeps a copy on the card,
   \SDMMC\Home\tvd_box.exe, where that `mov r3, #0` (file 0x2340) is `sub r3, pc, #0x1c20`, a pointer to VBOX below,
   stored over the debug string "Release Rear end video Surface Success!" (VA 0x11328, file 0x728; only ever logged).
   The ROM program is never changed; the copy is only made when both original words match. In the box mode Home
   hides tvd's window (its window procedure only reacts to taps, double clicks and "tvdctrlmsg") and keeps the screen
   and the taps; the overlay covers just the box. */
#define TVD_SIZE  17920
#define TVD_INS   0x2340
#define TVD_RECT  0x728
static int g_vmode, g_vwant_mode = -1;                 /* g_vmode: what we started, 0 full screen, 1 box */
static DWORD g_vt0, g_vfound;
static UINT g_tvdmsg;
static DWORD g_tvdw[(TVD_SIZE + 3) / 4];
static HANDLE tvd_window(void) { return __imp_FindWindowW(L"tvd_demo", NULL); }
static void video_quit(HANDLE w) {                     /* let tvd_service release the decoder (the reversing camera needs it) */
    if (w && g_tvdmsg && p_PostMessageW) p_PostMessageW(w, g_tvdmsg, 0xFFFF, 0xFFFF);
}
static DWORD le32(const BYTE *p) { return (DWORD)p[0] | (DWORD)p[1] << 8 | (DWORD)p[2] << 16 | (DWORD)p[3] << 24; }
static int tvd_box_exe(WCHAR *out) {                   /* the patched copy, made (or checked) on the card */
    static const char rel[8] = { 'R', 'e', 'l', 'e', 'a', 's', 'e', ' ' };
    BYTE *b = (BYTE *)g_tvdw;
    DWORD got = 0;
    HANDLE h;
    int i, ok;
    WCHAR nm[40];
    __imp_wsprintfW(nm, L"tvd_box_%d_%d_%d_%d.exe", VBOX[0], VBOX[1], VBOX[2], VBOX[3]);   /* one copy per rectangle */
    path_join(out, g_dir, nm);
    h = fopen_r(out);
    if (h != INVALID_HANDLE) {                         /* already made: use it only if it is ours with this size, never replace it */
        ok = __imp_ReadFile(h, b, TVD_SIZE, &got, NULL) && got == TVD_SIZE && le32(b + TVD_INS) == 0xE24F3D70u;
        for (i = 0; ok && i < 4; i++) ok = le32(b + TVD_RECT + 4 * i) == VBOX[i];
        __imp_CloseHandle(h);
        if (!ok) LOG(LV_WARN, L"Video: %s is not the expected copy: left as it is", out);
        return ok;
    }
    h = fopen_r(TVD_EXE);
    if (h == INVALID_HANDLE) return 0;
    ok = __imp_ReadFile(h, b, TVD_SIZE + 1, &got, NULL) && got == TVD_SIZE;
    __imp_CloseHandle(h);
    if (!ok || le32(b + TVD_INS) != 0xE3A03000u) { LOG(LV_WARN, L"Video: tvd_service.exe is not the known one: no picture in a box"); return 0; }
    for (i = 0; i < 8; i++) if (b[TVD_RECT + 2 * i] != (BYTE)rel[i] || b[TVD_RECT + 2 * i + 1]) { LOG(LV_WARN, L"Video: tvd_service.exe text differs: no box"); return 0; }
    b[TVD_INS] = 0x70; b[TVD_INS + 1] = 0x3D; b[TVD_INS + 2] = 0x4F; b[TVD_INS + 3] = 0xE2;   /* sub r3, pc, #0x1c20 */
    for (i = 0; i < 16; i++) b[TVD_RECT + i] = (BYTE)(VBOX[i / 4] >> (8 * (i % 4)));
    h = fopen_w(out, 0);
    if (h == INVALID_HANDLE) { LOGERR(L"Video: writing tvd_box.exe"); return 0; }
    ok = __imp_WriteFile(h, b, TVD_SIZE, &got, NULL) && got == TVD_SIZE;
    __imp_CloseHandle(h);
    LOG(ok ? LV_OK : LV_ERR, L"Video: made %s (picture in a box)", out);
    return ok;
}
static void video_send(HANDLE w) {
    if (!p_PostMessageW(w, g_tvdmsg, ((DWORD)g_vport << 16) | 5, 1u << 16)) {
        LOGERR(L"Video: sending the start message");
        say(L"The video program did not take the command.");
        g_vstate = V_IDLE;
        return;
    }
    if (g_vmode) LOG(LV_OK, L"Video: input %d in the box %s", g_vport, VBOX_L[g_vsz_run]);
    else LOG(LV_OK, L"Video: input %d on the front screen", g_vport);
    g_banner[0] = 0;
    g_vt0 = __imp_GetTickCount();
    if (g_vmode) {                                     /* box: Home stays in front and gets the taps */
        __imp_ShowWindow(w, 0);
        if (p_SetWindowPos) p_SetWindowPos(g_hwnd, (HANDLE)-1, 0, 0, 0, 0, 0x43);
        __imp_SetForegroundWindow(g_hwnd);
        g_vstate = V_BOX;
        redraw();
        return;
    }
    if (p_SetWindowPos) p_SetWindowPos(w, (HANDLE)-1, 0, 0, 0, 0, 0x43);    /* above the car app, so it gets the tap */
    __imp_SetForegroundWindow(w);
    g_vstate = V_SHOWING;
    hide(0, 2000);
}
static void video_start(int box) {
    PROCESS_INFORMATION pi;
    WCHAR exe[MAXP];
    HANDLE w;
    if (!exists(TVD_EXE)) { say(L"This unit has no \\Windows\\tvd_service.exe: video input is not available."); return; }
    if (!g_tvdmsg && p_RegisterWindowMessageW) g_tvdmsg = p_RegisterWindowMessageW(L"tvdctrlmsg");
    if (!g_tvdmsg || !p_PostMessageW) { say(L"Video input: the system lacks RegisterWindowMessage / PostMessage."); return; }
    save_settings();
    w = tvd_window();
    if (w) {                                           /* running: reuse it if it is the right one, else restart */
        if (g_vstate != V_IDLE && g_vmode == box) { video_send(w); return; }
        video_quit(w);
        g_vwant_mode = box; g_vstate = V_QUITTING; g_vt0 = __imp_GetTickCount();
        return;
    }
    if (box) { if (!tvd_box_exe(exe)) { say(L"Can't make the picture-in-a-box copy (see the log): use Full screen."); return; } }
    else wcpy(exe, TVD_EXE, MAXP);
    memset(&pi, 0, sizeof pi);
    if (!__imp_CreateProcessW(exe, NULL, NULL, NULL, 0, 0, NULL, NULL, NULL, &pi)) {
        WCHAR t[120];
        __imp_wsprintfW(t, L"Could not start the video program (error %u)", __imp_GetLastError());
        say(t);
        return;
    }
    if (pi.hThread) __imp_CloseHandle(pi.hThread);
    if (pi.hProcess) __imp_CloseHandle(pi.hProcess);
    LOG(LV_INFO, L"Video: started %s", exe);
    g_vmode = box;
    g_vsz_run = g_vsz;
    g_vstate = V_STARTING;
    g_vt0 = __imp_GetTickCount();
    g_vfound = 0;
    say(L"Starting the video input...");
}
static void video_stop(void);
static void video_box_off(void) { if (g_vstate == V_BOX) video_stop(); }
static void video_stop(void) {                         /* end the picture (box or full screen) */
    if (g_vstate == V_IDLE) return;
    video_quit(tvd_window());
    g_vstate = V_IDLE;
    g_vwant_mode = -1;
    LOG(LV_INFO, L"Video: stopped");
}
/* Snapshot: the overlay is not in any window, so a screen grab can't see it. tvd_service keeps its frame buffer
   description in .data (the same in tvd_box.exe): 0x152A0 = 60 bytes from the decoder driver, logged as PhyY, VirY,
   PhyC, VirC; 0x15168 = width, height (720 x 576 PAL / 480 NTSC). Home only reads them with ReadProcessMemory
   (passive, no IOCTL) and writes snap_<time>.bmp (colour assumes a Y plane plus interleaved CbCr), the raw planes
   (.yuv) and the descriptor (.txt) to \SDMMC\Home\snapshots, so the colour order can be fixed from a device run. */
#define TVD_DESC 0x152A0u
#define TVD_SIZEV 0x15168u
#define SNAP_W 720
#define SNAP_H 576
static BYTE g_snapy[SNAP_W * SNAP_H], g_snapc[SNAP_W * SNAP_H];
static BYTE clamp8(int v) { return (BYTE)(v < 0 ? 0 : v > 255 ? 255 : v); }
static int snap_read(HANDLE p, DWORD at, BYTE *out, DWORD n) {   /* in 4 KB pieces so one bad page only loses its part */
    DWORD off, got, ok = 0;
    for (off = 0; off < n; off += 4096) {
        DWORD k = n - off < 4096 ? n - off : 4096;
        got = 0;
        if (p_ReadProcessMemory(p, (const void *)(at + off), out + off, k, &got) && got == k) ok += k;
    }
    return ok == n;
}
static void video_snap(void) {
    HANDLE w = tvd_window(), p;
    DWORD pid = 0, d[15], sz[3], i, x, y, ny, nc;
    WCHAR dir[MAXP], base[MAXP], f[MAXP], t[200], st[24];
    HANDLE h;
    int okc;
    if (!w || !p_GetWindowThreadProcessId || !p_OpenProcess || !p_ReadProcessMemory) { say(L"Snapshot: no video running."); return; }
    p_GetWindowThreadProcessId(w, &pid);
    p = pid ? p_OpenProcess(0x1F0FFF, 0, pid) : NULL;
    if (!p) { LOGERR(L"Snapshot: opening tvd_service"); say(L"Snapshot: can't open the video program."); return; }
    if (!snap_read(p, TVD_DESC, (BYTE *)d, 60) || !snap_read(p, TVD_SIZEV, (BYTE *)sz, 12)) {
        __imp_CloseHandle(p); say(L"Snapshot: can't read the video program's frame info."); return;
    }
    if (sz[0] != SNAP_W || (sz[1] != 480 && sz[1] != 576)) { sz[0] = SNAP_W; sz[1] = 480; }
    path_join(dir, g_dir, L"snapshots"); make_dirs(dir);
    stamp(st); __imp_wsprintfW(f, L"snap_%s", st); path_join(base, dir, f);
    wcpy(f, base, MAXP); wcat(f, L".txt", MAXP);
    if ((h = fopen_w(f, 0)) != INVALID_HANDLE) {
        __imp_wsprintfW(t, L"tvd frame info (0x152A0), size %dx%d mode %d", sz[0], sz[1], sz[2]); fputln(h, t);
        for (i = 0; i < 15; i++) { __imp_wsprintfW(t, L"+%02x %08x", i * 4, d[i]); fputln(h, t); }
        __imp_CloseHandle(h);
    }
    ny = sz[0] * sz[1]; nc = ny;                       /* read up to a 4:2:2 chroma plane; 4:2:0 uses half */
    if (!d[1] || !snap_read(p, d[1], g_snapy, ny)) {
        __imp_CloseHandle(p);
        LOG(LV_WARN, L"Snapshot: frame memory at %x not readable", d[1]);
        say(L"Snapshot: frame memory not readable here (info saved in Home\\snapshots)."); return;
    }
    okc = d[3] && snap_read(p, d[3], g_snapc, nc / 2);
    if (okc && !snap_read(p, d[3] + nc / 2, g_snapc + nc / 2, nc / 2)) memset(g_snapc + nc / 2, 128, nc / 2);
    __imp_CloseHandle(p);
    if (!okc) memset(g_snapc, 128, nc);                /* grey picture when the colour plane can't be read */
    wcpy(f, base, MAXP); wcat(f, L".yuv", MAXP);
    if ((h = fopen_w(f, 0)) != INVALID_HANDLE) {
        __imp_WriteFile(h, g_snapy, ny, &x, NULL); __imp_WriteFile(h, g_snapc, nc, &x, NULL); __imp_CloseHandle(h);
    }
    wcpy(f, base, MAXP); wcat(f, L".bmp", MAXP);
    if ((h = fopen_w(f, 0)) == INVALID_HANDLE) { LOGERR(L"Snapshot: writing the picture"); say(L"Snapshot: can't write to the card."); return; }
    {
        DWORD hd[14], row = sz[0] * 3;
        BYTE line[SNAP_W * 3], *b = (BYTE *)hd;
        memset(hd, 0, sizeof hd);
        hd[0] = 0x4D420000u;                           /* "BM" at bytes 2..3 of hd[0]; written from byte 2 */
        hd[1] = 54 + row * sz[1]; hd[3] = 54; hd[4] = 40; hd[5] = sz[0]; hd[6] = sz[1]; hd[7] = 1 | 24 << 16;
        hd[9] = row * sz[1];
        __imp_WriteFile(h, b + 2, 54, &x, NULL);
        for (y = sz[1]; y-- > 0;) {                   /* bottom-up */
            const BYTE *py = g_snapy + y * sz[0], *pc = g_snapc + (y / 2) * sz[0];
            for (x = 0; x < sz[0]; x++) {
                int Y = py[x], U = pc[x & ~1u] - 128, V = pc[x | 1] - 128;
                line[3 * x]     = clamp8(Y + ((454 * U) >> 8));
                line[3 * x + 1] = clamp8(Y - ((88 * U + 183 * V) >> 8));
                line[3 * x + 2] = clamp8(Y + ((359 * V) >> 8));
            }
            __imp_WriteFile(h, line, row, &x, NULL);
        }
        __imp_CloseHandle(h);
    }
    __imp_wsprintfW(t, L"Snapshot saved in Home\\snapshots as snap_%s.bmp%s", st, okc ? L"" : L" (no colour)");
    say(t);
}
static void video_tick(DWORD now) {                    /* 100 ms timer */
    HANDLE w;
    if (g_vstate == V_IDLE) {                          /* AV page just opened: start the picture in the box once */
        if (g_vauto && g_page == PG_VIDEO && p_IsWindowVisible && p_IsWindowVisible(g_hwnd)) { g_vauto = 0; video_start(1); redraw(); }
        return;
    }
    w = tvd_window();
    if (g_vstate == V_QUITTING) {                      /* switching programs: wait until the old one is gone */
        if (!w) { int m = g_vwant_mode; g_vstate = V_IDLE; g_vwant_mode = -1; if (m >= 0) video_start(m); }
        else if (now - g_vt0 > 4000) { g_vstate = V_IDLE; say(L"The video program did not close: try again."); }
        return;
    }
    if (g_vstate == V_STARTING) {
        if (w) {                                       /* it hides its window once while starting: wait a moment */
            if (!g_vfound) g_vfound = now;
            if (now - g_vfound > 800) video_send(w);
        } else if (now - g_vt0 > 6000) { g_vstate = V_IDLE; say(L"The video program did not open a window."); }
        return;
    }
    if (g_vstate == V_BOX) {                           /* the box lives only on the Video page while Home shows */
        if (!w) { g_vstate = V_IDLE; redraw(); return; }
        if (g_page != PG_VIDEO || !(p_IsWindowVisible && p_IsWindowVisible(g_hwnd))) video_stop();
        else if (VBOXES[g_vsz_run][3] > 410 && now - g_vt0 > VBIG_MS) {   /* it covers the buttons: end the test */
            video_stop();
            say(L"Test size ended after 10 s. Did you see a picture?");
        }
        return;
    }
    /* full screen: done when the user tapped the picture (window hidden) or the program ended */
    if (w && now - g_vt0 < 1500) return;               /* give it time to show its window */
    if (w && p_IsWindowVisible && p_IsWindowVisible(w)) return;
    video_quit(w);
    g_vstate = V_IDLE;
    LOG(LV_INFO, L"Video: closed");
    g_page = PG_VIDEO;
    g_away_until = 0;
    show_again();
}
