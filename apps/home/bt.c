/* Home: Bluetooth: phone book, calls, the Phone page. Part of home.c (a single translation unit: it #includes every part in order). */
/* ---------------- Bluetooth page ----------------
   Everything the car app knows about the phone, read with ReadProcessMemory from its object at 0x32D508 (in its
   .data, the same in every run; only once the key-handler check above says it is the known car app). Worked out
   from MTK_v1.exe and BtServer.exe (Dec 9 2026, docs/device.md 13):
     +0xB5A98  state block: +1 state (7 connected, above 7 in a call)
     +0xB5B50  phone: +0x48 its name;  +0xB5BD8  this unit: +0x48 name, +0x88 PIN
     +0xB61A4  play info: +4 length ms, +8 position ms, +0xC status (1 playing, 2 paused)
     +0xB61B4  ID3: title / artist / album, WCHAR[128] each at +0x10 / +0x110 / +0x210
     +0x0      phonebook (BtServer's PBAP download): +4 count, up to 3000 records of 0xF8 from +0x58,
               name at +0x58, number at +0xA8 (WCHAR[40] each)
     +0xB65D4  call-list counts (3), lists at +0xB65EC: 30 records of 0x80 each, newest first,
               number at +0, "yyyy/mm/dd hh:mm" at +0x50; list 0 / 1 incoming (0 = still ringing at the end:
               missed [likely]), 2 dialled. The car app keeps them itself (bt.bin).
   Commands go to BtServer like the car app's own (0x125DC): a 60-byte slot at BT_MAP +0x2C {size 60, cmd, tick,
   WCHAR params[24]} written under the map's mutex, only when BtServer took the last one (size back to 0).
   Home opens the map and the mutex only if they already exist (BtServer quits when it finds its mutex). Names and
   numbers are shown, never logged. */
#define CAR_OBJ   0x32D508u
#define BT_NAME   L"BT_MAP_2EB00746-AE23-431b-A241-B6BA8151BD38"
#define PB_MAX    3000
#define PB_REC    0xF8
#define CL_REC    0x80
enum { BT_MUSIC, BT_CALLS, BT_CONTACTS, BT_KEYPAD, BT_PHONE };
static int g_btab, g_clist, g_bscroll, g_bst = -1, g_npb, g_ncall[3], g_dial_i = -1;
static DWORD g_blen, g_bpos, g_bplay, g_bread_t, g_binfo_t, g_dial_t;
static DWORD g_id3w[0x410 / 4], g_phonew[0x88 / 4], g_localw[0xC0 / 4], g_statew[0xB8 / 4], g_call_t0;
static WCHAR g_dialed[32];                             /* the keypad's number */
static int g_call_mic;                                 /* mic muted by us (the car keeps the real state) */
#define CALL_NUM ((WCHAR *)((BYTE *)g_statew + 0x60))
static DWORD g_pbw[PB_MAX * PB_REC / 4], g_clw[3 * 30 * CL_REC / 4];
static HANDLE g_btmap, g_btmtx;
static BYTE *g_btview;
#define ID3_STR(o) ((WCHAR *)((BYTE *)g_id3w + (o)))
static WCHAR *pb_name(int i) { return (WCHAR *)((BYTE *)g_pbw + i * PB_REC + 0x58); }
static WCHAR *pb_num(int i) { return (WCHAR *)((BYTE *)g_pbw + i * PB_REC + 0xA8); }
static WCHAR *cl_num(int l, int i) { return (WCHAR *)((BYTE *)g_clw + (l * 30 + i) * CL_REC); }
static WCHAR *cl_time(int l, int i) { return (WCHAR *)((BYTE *)g_clw + (l * 30 + i) * CL_REC + 0x50); }
static void wterm(WCHAR *s, int n) { s[n - 1] = 0; }
static int bt_connected(void) { return g_bst >= 7; }
static void bt_read(DWORD now, int all) {           /* state + song often, the rest every 2 s (or now) */
    DWORD pl[4], n = 0, cn[3];
    int i, was = g_bst;
    car_open();
    if (!g_carknown) { g_bst = -1; return; }
    if (!car_read(CAR_OBJ + 0xB5A98, g_statew, sizeof g_statew)) { g_bst = -1; return; }
    g_bst = (int)((g_statew[0] >> 8) & 0xFF);              /* 7 connected, 8 calling out, 9 ringing, 10 in a call */
    CALL_NUM[43] = 0;
    if (g_bst == 10 && was != 10) g_call_t0 = now;
    if (g_bst <= 7) g_call_mic = 0;
    if (g_bst <= 7 && was >= 8 && was <= 10) g_dialed[0] = 0;   /* call over: the keypad starts empty (tones were typed into it) */
    if (car_read(CAR_OBJ + 0xB61A4, pl, 16)) { g_blen = pl[1]; g_bpos = pl[2]; g_bplay = pl[3]; }
    if (car_read(CAR_OBJ + 0xB61B4, g_id3w, sizeof g_id3w)) { wterm(ID3_STR(0x10), 128); wterm(ID3_STR(0x110), 128); wterm(ID3_STR(0x210), 128); }
    if (!all && now - g_binfo_t < 2000) return;
    g_binfo_t = now;
    if (car_read(CAR_OBJ + 0xB5B50, g_phonew, sizeof g_phonew)) wterm((WCHAR *)((BYTE *)g_phonew + 0x48), 32);
    if (car_read(CAR_OBJ + 0xB5BD8, g_localw, sizeof g_localw)) { wterm((WCHAR *)((BYTE *)g_localw + 0x48), 32); wterm((WCHAR *)((BYTE *)g_localw + 0x88), 28); }
    if (car_read(CAR_OBJ + 4, &n, 4) && n <= PB_MAX && ((int)n != g_npb || all)) {
        if (!n || car_read(CAR_OBJ + 0x58, g_pbw, n * PB_REC)) {
            g_npb = (int)n;
            for (i = 0; i < g_npb; i++) { wterm(pb_name(i), 40); wterm(pb_num(i), 40); }
            LOG(LV_INFO, L"Bluetooth: %d contacts", g_npb);
        }
    }
    if (car_read(CAR_OBJ + 0xB65D4, cn, 12) && car_read(CAR_OBJ + 0xB65EC, g_clw, sizeof g_clw))
        for (i = 0; i < 3; i++) {
            int k;
            g_ncall[i] = cn[i] <= 30 ? (int)cn[i] : 0;
            for (k = 0; k < 30; k++) { wterm(cl_num(i, k), 40); wterm(cl_time(i, k), 24); }
        }
}
static int digits_tail(const WCHAR *s, WCHAR *o) {     /* last 9 digits of a number, for matching */
    WCHAR d[48];
    int n = 0, k;
    for (; *s && n < 47; s++) if (*s >= '0' && *s <= '9') d[n++] = *s;
    d[n] = 0;
    k = n > 9 ? n - 9 : 0;
    wcpy(o, d + k, 10);
    return n - k;
}
static const WCHAR *pb_lookup(const WCHAR *num) {      /* contact name for a number, or NULL */
    WCHAR a[12], b[12];
    int i, n = digits_tail(num, a);
    if (n < 6) return NULL;
    for (i = 0; i < g_npb; i++) if (digits_tail(pb_num(i), b) == n && !wicmp(a, b) && pb_name(i)[0]) return pb_name(i);
    return NULL;
}
static int bt_open_map(void) {                         /* the car app's BT_MAP and its mutex, never created by us */
    WCHAR m[80];
    if (g_btview && g_btmtx) return 1;
    if (!p_CreateFileMappingW || !p_MapViewOfFile || !p_CreateMutexW || !p_WaitForSingleObject || !p_ReleaseMutex) return 0;
    if (!g_btmap) {
        g_btmap = p_CreateFileMappingW((HANDLE)-1, NULL, 4, 0, 0xB66B0, BT_NAME);
        if (g_btmap && __imp_GetLastError() != 183) { __imp_CloseHandle(g_btmap); g_btmap = NULL; }   /* we made it: not ours */
        if (!g_btmap) return 0;
        g_btview = (BYTE *)p_MapViewOfFile(g_btmap, 2, 0, 0, 0xB66B0);
        if (!g_btview) { __imp_CloseHandle(g_btmap); g_btmap = NULL; return 0; }
    }
    if (!g_btmtx) {
        wcpy(m, BT_NAME, 80);
        wcpy(m + wlen(m), L"_Mutex", 10);
        g_btmtx = p_CreateMutexW(NULL, 0, m);
        if (g_btmtx && __imp_GetLastError() != 183) { __imp_CloseHandle(g_btmtx); g_btmtx = NULL; }
        if (!g_btmtx) return 0;
    }
    return 1;
}
static int bt_cmd(DWORD cmd, const WCHAR *param) {
    DWORD *slot;
    int ok = 0, i;
    if (!g_carknown || !bt_open_map()) { say(L"Bluetooth: the car's Bluetooth service is not running."); return 0; }
    slot = (DWORD *)(g_btview + 0x2C);
    if (p_WaitForSingleObject(g_btmtx, 300) != 0) { say(L"Bluetooth: busy, try again."); return 0; }
    if (!slot[0]) {
        for (i = 1; i < 15; i++) slot[i] = 0;
        slot[1] = cmd;
        slot[2] = __imp_GetTickCount();
        if (param) wcpy((WCHAR *)(slot + 3), param, 24);
        slot[0] = 60;
        ok = 1;
    }
    p_ReleaseMutex(g_btmtx);
    if (ok) LOG(LV_INFO, L"Bluetooth: command %u", cmd);
    else say(L"Bluetooth: the last command is still pending, try again.");
    return ok;
}
#define BT_ROW 54
static int bt_top(void) { return g_btab == BT_CALLS ? HDR_H + 64 : HDR_H + 8; }
static int bt_rows(void) { return (bar_y() - 8 - bt_top()) / BT_ROW; }
static int bt_count(void) { return g_btab == BT_CALLS ? g_ncall[g_clist] : g_btab == BT_CONTACTS ? g_npb : 0; }
static void link_icon(HANDLE dc, int cx, int cy, int on) {   /* two chain links; red and struck through when off */
    HANDLE c = __imp_CreateSolidBrush(on ? RGBc(40, 220, 80) : RGBc(140, 30, 30));
    rrect(dc, cx - 30, cy - 11, cx - 2, cy + 11, c, 22); rrect(dc, cx - 25, cy - 6, cx - 7, cy + 6, b_panel, 12);
    rrect(dc, cx + 2, cy - 11, cx + 30, cy + 11, c, 22); rrect(dc, cx + 7, cy - 6, cx + 25, cy + 6, b_panel, 12);
    if (on) fill(dc, cx - 14, cy - 3, cx + 15, cy + 3, c);
    else for (int i = 0; i < 40; i++) fill(dc, cx - 20 + i, cy - 20 + i, cx - 16 + i, cy - 16 + i, c);
    __imp_DeleteObject(c);
}
static void media_tile(HANDLE dc, int l, int t, int r, int b, int id) {
    int pressed = g_press >= 0 && g_btn[g_press].id == id, cx = (l + r) / 2, cy = (t + b) / 2;
    HANDLE ic = pressed ? b_on : b_text;
    add_btn(l, t, r, b, id, 0);
    if (LINES) grid_cell(dc, l, t, r, b);
    if (!LINES || pressed) box(dc, l, t, r, b, pressed ? b_accent : b_tile, 18);
    if (id == A_BPLAY) {
        if (g_bplay == 1) { fill(dc, cx - 14, cy - 20, cx - 4, cy + 21, ic); fill(dc, cx + 5, cy - 20, cx + 15, cy + 21, ic); }
        else tri_right(dc, cx - 12, cy, 32, 21, ic);
    } else if (id == A_BNEXT) { tri_right(dc, cx - 16, cy, 24, 17, ic); fill(dc, cx + 9, cy - 17, cx + 16, cy + 18, ic); }
    else { tri_left(dc, cx + 16, cy, 24, 17, ic); fill(dc, cx - 16, cy - 17, cx - 9, cy + 18, ic); }
}
static void bt_header(HANDLE dc) {
    WCHAR t[40], u[90];
    const WCHAR *ph = (const WCHAR *)((BYTE *)g_phonew + 0x48), *ln = (const WCHAR *)((BYTE *)g_localw + 0x48), *pin = (const WCHAR *)((BYTE *)g_localw + 0x88);
    /* the Media pages' top line: tick / cross + phone | clock | unit name, PIN; messages replace it */
    (void)t;
    u[0] = 0;
    if (ln[0]) { wcpy(u, ln, 40); if (pin[0]) { wcpy(u + wlen(u), L"   PIN:", 10); wcpy(u + wlen(u), pin, 20); } }
    m_top(dc, !g_carknown ? L"Car app not found" : bt_connected() ? (ph[0] ? ph : L"Phone") : L"No phone", bt_connected() ? 1 : 2, u);
    if (g_banner[0] && (int)(__imp_GetTickCount() - g_banner_until) < 0) {   /* messages go here: nothing to tap up here */
        fill(dc, 0, 0, g_sw, HDR_H, b_bg);
        text(dc, g_banner, 22, 0, g_sw - 22, HDR_H, f_mtab, T->text, DT_ONE);
    }
}
static void bt_music(HANDLE dc) {
    WCHAR t[80], a[24], b[24];
    const WCHAR *ti = ID3_STR(0x10), *ar = ID3_STR(0x110), *al = ID3_STR(0x210);
    int y = HDR_H + 12, w = (g_sw - 24 - 2 * 16) / 3, ty = y + 156, th = bar_y() - 12 - ty, i;   /* tiles fill the space above the bar */
    if (!bt_connected()) {
        text(dc, L"No phone connected", 24, y + 20, g_sw - 24, y + 80, f_clock, T->dim, DT_C);
        text(dc, L"Connect it on the phone, or in Menu: Phone, Device.", 24, y + 90, g_sw - 24, y + 120, f_text, T->dim, DT_C);
        return;
    }
    text(dc, ti[0] ? ti : L"Bluetooth music", 24, y, g_sw - 24, y + 60, f_clock, T->text, DT_C);
    text(dc, ar[0] ? ar : L"", 24, y + 60, g_sw - 24, y + 96, f_title, T->text, DT_C);
    t[0] = 0;
    if (al[0]) { wcpy(t, al, 50); wcpy(t + wlen(t), L"   ", 4); }
    if (g_blen && g_blen < 36000000u) { fmt_secs(a, g_bpos / 1000); fmt_secs(b, g_blen / 1000); __imp_wsprintfW(t + wlen(t), L"%s / %s", a, b); }
    text(dc, t, 24, y + 96, g_sw - 24, y + 122, f_small, T->dim, DT_C);
    if (g_blen && g_blen < 36000000u) {
        int x = 24 + (int)((DWORD)(g_sw - 48) * (g_bpos > g_blen ? g_blen : g_bpos) / g_blen);
        box(dc, 24, y + 128, g_sw - 24, y + 134, LINES ? b_grid : b_btn, 6);
        box(dc, 24, y + 128, x, y + 134, b_dim, 6);
    }
    for (i = 0; i < 3; i++) media_tile(dc, 12 + i * (w + 16), ty, 12 + i * (w + 16) + w, ty + th, i == 0 ? A_BPREV : i == 1 ? A_BPLAY : A_BNEXT);
}
static void bt_list(HANDLE dc) {
    static const WCHAR *const cl[3] = { L"Missed", L"Received", L"Dialled" };
    WCHAR t[80];
    int top = bt_top(), rows = bt_rows(), n = bt_count(), i;
    if (g_btab == BT_CALLS) {
        int w = (g_sw - 24 - 2 * 12) / 3;
        for (i = 0; i < 3; i++) {
            __imp_wsprintfW(t, L"%s (%d)", cl[i], g_ncall[i]);
            button(dc, 12 + i * (w + 12), HDR_H + 8, 12 + i * (w + 12) + w, HDR_H + 56, t, A_BCLIST, i, i == g_clist);
        }
    }
    if (!n) {
        text(dc, g_btab == BT_CALLS ? L"No calls in this list yet (the car keeps calls made while the phone is connected)." :
                 !bt_connected() ? L"Connect the phone to see its contacts." : L"No contacts from the phone yet.",
             24, top, g_sw - 24, top + 40, f_text, T->dim, DT_ONE);
        if (g_btab == BT_CONTACTS && bt_connected())
            button(dc, 24, top + 56, 440, top + 116, L"Download contacts from the phone", A_BPBSYNC, 0, 1);
        return;
    }
    if (g_bscroll > n - 1) g_bscroll = n > rows ? n - rows : 0;
    for (i = 0; i < rows && g_bscroll + i < n; i++) {
        int k = g_bscroll + i, y = top + i * BT_ROW, armed = g_dial_i == k && __imp_GetTickCount() - g_dial_t < 4000;
        int pressed = (g_press >= 0 && g_btn[g_press].id == A_BROW && g_btn[g_press].arg == k) || armed;
        const WCHAR *name, *num, *when = L"";
        if (g_btab == BT_CALLS) { num = cl_num(g_clist, k); name = pb_lookup(num); when = cl_time(g_clist, k); }
        else { num = pb_num(k); name = pb_name(k); }
        add_btn(12, y, g_sw - 12, y + BT_ROW - 6, A_BROW, k);
        if (LINES) grid_cell(dc, 12, y, g_sw - 12, y + BT_ROW - 6);
        if (!LINES || pressed) box(dc, 12, y, g_sw - 12, y + BT_ROW - 6, pressed ? b_accent : b_tile, 12);
        text(dc, name && name[0] ? name : num[0] ? num : L"Unknown number", 28, y, 430, y + BT_ROW - 6, f_bold, pressed ? T->on_accent : T->text, DT_ONE);
        if (armed) wcpy(t, L"tap again to call", 40);
        else if (g_btab == BT_CALLS) wcpy(t, when, 40);
        else wcpy(t, name && name[0] ? num : L"", 40);
        if (g_btab == BT_CALLS && !armed && name && name[0]) { wcpy(t, num, 40); wcpy(t + wlen(t), L"   ", 4); wcpy(t + wlen(t), when, 24); }
        text(dc, t, 430, y, g_sw - 28, y + BT_ROW - 6, f_small, pressed ? T->on_accent : T->dim, DT_R);
    }
    if (n > rows) { __imp_wsprintfW(t, L"%d-%d of %d", g_bscroll + 1, g_bscroll + i, n); text(dc, t, 480, bar_y() - 34, g_sw - 24, bar_y() - 8, f_small, T->dim, DT_R); }
}
static void bt_phone(HANDLE dc) {
    const WCHAR *ph = (const WCHAR *)((BYTE *)g_phonew + 0x48), *ln = (const WCHAR *)((BYTE *)g_localw + 0x48), *pin = (const WCHAR *)((BYTE *)g_localw + 0x88);
    WCHAR t[60];
    int y = HDR_H + 16;
    text(dc, L"Phone", 24, y, 220, y + 34, f_text, T->dim, DT_ONE);
    text(dc, ph[0] ? ph : L"-", 220, y, g_sw - 24, y + 34, f_bold, T->text, DT_ONE);
    y += 38;
    text(dc, L"Status", 24, y, 220, y + 34, f_text, T->dim, DT_ONE);
    __imp_wsprintfW(t, L"%s (state %d)", g_bst < 0 ? L"unknown" : g_bst > 7 ? L"in a call" : g_bst == 7 ? L"connected" : L"not connected", g_bst);
    text(dc, t, 220, y, g_sw - 24, y + 34, f_bold, T->text, DT_ONE);
    y += 38;
    text(dc, L"This unit", 24, y, 220, y + 34, f_text, T->dim, DT_ONE);
    __imp_wsprintfW(t, L"%s   PIN %s", ln[0] ? ln : L"-", pin[0] ? pin : L"-");
    text(dc, t, 220, y, g_sw - 24, y + 34, f_bold, T->text, DT_ONE);
    y += 38;
    __imp_wsprintfW(t, L"Contacts: %d    Calls: %d / %d / %d", g_npb, g_ncall[0], g_ncall[1], g_ncall[2]);
    text(dc, t, 220, y, g_sw - 24, y + 34, f_text, T->dim, DT_ONE);
    y += 46;
    button(dc, 24, y, 254, y + 60, L"Connect", A_BCONN, 5, !bt_connected());
    button(dc, 270, y, 500, y + 60, L"Disconnect", A_BCONN, 6, 0);
    button(dc, 516, y, g_sw - 24, y + 60, L"Download contacts", A_BPBSYNC, 0, 0);
}

static const WCHAR *const KEYS = L"123456789*0#";
static void bt_keypad(HANDLE dc) {                    /* number field, 3 x 4 keys, Call / + / Delete; tones in a call */
    int x0 = 12, y0 = HDR_H + 60, kw = (560 - x0 - 2 * 10) / 3, kh = (bar_y() - 8 - y0 - 3 * 8) / 4, i;
    WCHAR k[2];
    const WCHAR *name = pb_lookup(g_dialed);
    box(dc, 12, HDR_H + 8, g_sw - 12, HDR_H + 52, LINES ? b_bg : b_panel, 12);
    if (LINES) grid_cell(dc, 12, HDR_H + 8, g_sw - 12, HDR_H + 52);
    text(dc, g_dialed[0] ? g_dialed : g_bst == 10 ? L"Keypad tones go to the call" : L"Enter a number", 28, HDR_H + 8, 520, HDR_H + 52, g_dialed[0] ? f_title : f_text, g_dialed[0] ? T->text : T->dim, DT_ONE);
    if (name) text(dc, name, 520, HDR_H + 8, g_sw - 28, HDR_H + 52, f_text, T->dim, DT_R);
    for (i = 0; i < 12; i++) {
        int l = x0 + (i % 3) * (kw + 10), t = y0 + (i / 3) * (kh + 8);
        k[0] = KEYS[i]; k[1] = 0;
        button(dc, l, t, l + kw, t + kh, k, A_BKEY, KEYS[i], 0);
    }
    i = (bar_y() - 8 - y0 - 2 * 8) / 3;
    if (g_bst == 10) button(dc, 572, y0, g_sw - 12, y0 + i, L"Hang up", A_BHANG, 0, 1);
    else button(dc, 572, y0, g_sw - 12, y0 + i, L"Call", A_BDIAL, 0, 1);
    button(dc, 572, y0 + i + 8, g_sw - 12, y0 + 2 * i + 8, L"+", A_BKEY, '+', 0);
    button(dc, 572, y0 + 2 * i + 16, g_sw - 12, bar_y() - 8, L"Delete", A_BDEL, 0, 0);
}
static void bt_call(HANDLE dc) {                      /* ringing / calling / in a call */
    WCHAR t[60];
    const WCHAR *name = pb_lookup(CALL_NUM), *num = CALL_NUM[0] ? CALL_NUM : L"Unknown number";
    int y = HDR_H + 16, w, by = bar_y() - 8 - 96;
    if (g_bst == 9) wcpy(t, L"Incoming call", 60);
    else if (g_bst == 8) wcpy(t, L"Calling...", 60);
    else { DWORD sec = (__imp_GetTickCount() - g_call_t0) / 1000; __imp_wsprintfW(t, L"In a call  %u:%02u", sec / 60, sec % 60); }
    text(dc, t, 24, y, g_sw - 24, y + 32, f_text, T->dim, DT_C);
    text(dc, name ? name : num, 24, y + 34, g_sw - 24, y + 94, f_clock, T->text, DT_C);
    if (name) text(dc, num, 24, y + 94, g_sw - 24, y + 124, f_title, T->dim, DT_C);
    if (g_bst == 9) {
        w = (g_sw - 24 - 16) / 2;
        button(dc, 12, by, 12 + w, by + 96, L"Answer", A_BANS, 0, 1);
        button(dc, 28 + w, by, g_sw - 12, by + 96, L"Reject", A_BHANG, 0, 0);
        return;
    }
    w = (g_sw - 24 - 3 * 12) / 4;
    button(dc, 12, by, 12 + w, by + 96, L"Hang up", A_BHANG, 0, 1);
    button(dc, 24 + w, by, 24 + 2 * w, by + 96, g_call_mic ? L"Mic off" : L"Mute mic", A_BMIC, 0, g_call_mic);
    button(dc, 36 + 2 * w, by, 36 + 3 * w, by + 96, L"Switch audio", A_BAUDIO, 0, 0);
    button(dc, 48 + 3 * w, by, g_sw - 12, by + 96, L"Keypad", A_BTAB, BT_KEYPAD, 0);
}
