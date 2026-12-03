/* info.c - system / hardware / software detection, devices (I/O), processes, windows, registry */

#define HKCR ((HANDLE)0x80000000u)
#define HKCU ((HANDLE)0x80000001u)
#define HKLM ((HANDLE)0x80000002u)

/* ---------------- registry helpers ---------------- */
static void fmt_reg_value(DWORD type, const BYTE *data, DWORD len, WCHAR *out, int max) {
    DWORD i;
    WCHAR tmp[8];
    out[0] = 0;
    if (type == 1 || type == 2) {                      /* REG_SZ / EXPAND_SZ */
        int n = (int)(len / 2);
        if (n > max - 3) n = max - 3;
        out[0] = '"';
        memcpy(out + 1, data, n * 2);
        out[n + 1] = 0;
        out[wlen(out)] = 0;
        wcat(out, L"\"", max);
    } else if (type == 4 && len >= 4) {                /* DWORD */
        DWORD v = *(const DWORD *)data;
        __imp_wsprintfW(out, L"0x%08X (%u)", v, v);
    } else if (type == 7) {                            /* MULTI_SZ */
        const WCHAR *p = (const WCHAR *)data, *end = (const WCHAR *)(data + len);
        while (p < end && *p && wlen(out) < max - 40) {
            if (out[0]) wcat(out, L" | ", max);
            wcat(out, p, max);
            p += wlen(p) + 1;
        }
    } else {                                           /* binary / other: hex */
        __imp_wsprintfW(out, L"(type %u, %u bytes) ", type, len);
        for (i = 0; i < len && i < 48 && wlen(out) < max - 8; i++) { __imp_wsprintfW(tmp, L"%02X ", data[i]); wcat(out, tmp, max); }
        if (len > 48) wcat(out, L"...", max);
    }
}
static int reg_get(HANDLE root, const WCHAR *path, const WCHAR *val, WCHAR *out, int max) {
    HANDLE k;
    DWORD dataw[512];
    BYTE *data = (BYTE *)dataw;
    DWORD type = 0, sz = sizeof dataw - 4;
    out[0] = 0;
    if (__imp_RegOpenKeyExW(root, path, 0, 0, &k) != 0) return 0;
    if (__imp_RegQueryValueExW(k, val, NULL, &type, data, &sz) == 0) {
        data[sz] = 0; data[sz + 1] = 0;
        if (type == 1 || type == 2) wcpy(out, (WCHAR *)data, max);
        else fmt_reg_value(type, data, sz, out, max);
    }
    __imp_RegCloseKey(k);
    return out[0] != 0;
}
static void emit_reg_values(HANDLE root, const WCHAR *path, int kind) {
    HANDLE k;
    DWORD dataw[512];
    BYTE *data = (BYTE *)dataw;
    WCHAR name[128], val[400];
    DWORD i, nl, dl, type;
    if (__imp_RegOpenKeyExW(root, path, 0, 0, &k) != 0) { emit(K_DIM, L"(key not present)", path, 0); return; }
    for (i = 0; i < 300; i++) {
        nl = 128; dl = sizeof dataw - 4; type = 0;
        if (__imp_RegEnumValueW(k, i, name, &nl, NULL, &type, data, &dl) != 0) break;
        data[dl] = 0; data[dl + 1] = 0;
        fmt_reg_value(type, data, dl, val, 400);
        emit(kind, name[0] ? name : L"(default)", val, 0);
    }
    __imp_RegCloseKey(k);
}
static void emit_reg_subkeys(HANDLE root, const WCHAR *path) {
    HANDLE k;
    WCHAR name[128];
    DWORD i, nl;
    if (__imp_RegOpenKeyExW(root, path, 0, 0, &k) != 0) { emit(K_DIM, L"(key not present)", path, 0); return; }
    for (i = 0; i < 300; i++) {
        nl = 128;
        if (__imp_RegEnumKeyExW(k, i, name, &nl, NULL, NULL, NULL, NULL) != 0) break;
        emit(K_TEXT, name, NULL, 0);
    }
    __imp_RegCloseKey(k);
}

/* full recursive registry dump into a file (RE pack) */
static DWORD g_regdataw[1024];
#define g_regdata ((BYTE *)g_regdataw)
static int g_regkeys;
static volatile int g_cancel;
static void reg_dump_key(HANDLE f, HANDLE root, const WCHAR *rootname, WCHAR *path, int depth) {
    HANDLE k;
    WCHAR name[260], val[700], line[1100];
    DWORD i, nl, dl, type;
    int plen;
    if (depth > 24 || g_cancel) return;
    if (!path[0]) k = root;
    else if (__imp_RegOpenKeyExW(root, path, 0, 0, &k) != 0) return;
    g_regkeys++;
    __imp_wsprintfW(line, L"\r\n[%s%s%s]", rootname, path[0] ? L"\\" : L"", path);
    fputln(f, line);
    for (i = 0; i < 2000; i++) {
        nl = 260; dl = sizeof g_regdataw - 4; type = 0;
        if (__imp_RegEnumValueW(k, i, name, &nl, NULL, &type, g_regdata, &dl) != 0) break;
        g_regdata[dl] = 0; g_regdata[dl + 1] = 0;
        fmt_reg_value(type, g_regdata, dl, val, 700);
        __imp_wsprintfW(line, L"  %s = ", name[0] ? name : L"@");
        wcat(line, val, 1100);
        fputln(f, line);
    }
    plen = wlen(path);
    for (i = 0; i < 4000 && !g_cancel; i++) {
        nl = 260;
        if (__imp_RegEnumKeyExW(k, i, name, &nl, NULL, NULL, NULL, NULL) != 0) break;
        if (plen + wlen(name) + 2 >= 900) continue;
        if (plen) { path[plen] = '\\'; wcpy(path + plen + 1, name, 1000 - plen - 1); }
        else wcpy(path, name, 1000);
        reg_dump_key(f, root, rootname, path, depth + 1);
        path[plen] = 0;
    }
    if (k != root) __imp_RegCloseKey(k);
}

/* ---------------- devices (drivers) = inputs & outputs ---------------- */
enum { C_VIDEO, C_GPS, C_BT, C_RADIO, C_DVD, C_AUDIO, C_TOUCH, C_KEYS, C_DISPLAY, C_STORAGE, C_USB,
       C_POWER, C_MCU, C_SERIAL, C_GPIO, C_NET, C_RTC, C_OTHER, C_COUNT };
static const WCHAR *const cat_name[C_COUNT] = {
    L"Video input / camera", L"GPS", L"Bluetooth", L"Radio tuner", L"DVD / disc", L"Audio", L"Touch screen",
    L"Keys / buttons", L"Display / backlight", L"Storage", L"USB", L"Power / battery", L"MCU / vehicle link",
    L"Serial ports", L"GPIO / I2C / SPI / ADC", L"Network", L"Clock (RTC)", L"Other drivers" };
static const WCHAR *const cat_kw[C_COUNT][12] = {
    { L"cam", L"video", L"tvd", L"avin", L"av_in", L"cvbs", L"capture", L"backcar", L"rearview", L"reverse", L"vin1", 0 },
    { L"gps", L"gnss", L"nmea", 0 },
    { L"bth", L"btd", L"blue", L"bt_", L"bt1", 0 },
    { L"radio", L"tuner", L"rds", L"si47", L"tef66", L"fmr", 0 },
    { L"dvd", L"disc", L"cdrom", L"atapi", L"loader", 0 },
    { L"wav", L"audio", L"codec", L"sound", L"i2s", L"ac97", L"amp", 0 },
    { L"tch", L"touch", L"tsp", 0 },
    { L"kbd", L"key", L"btn", L"button", 0 },
    { L"bkl", L"backlight", L"lcd", L"display", L"ddi", L"disp", L"hdmi", L"tvout", 0 },
    { L"dsk", L"sdh", L"sdmmc", L"mmc", L"nand", L"flash", L"store", L"msc", L"disk", L"fmd", 0 },
    { L"usb", L"hcd", L"ohci", L"ehci", L"otg", L"ufn", 0 },
    { L"bat", L"pwr", L"power", L"pmic", 0 },
    { L"mcu", L"canbus", L"can_", L"vehicle", L"carinfo", 0 },
    { L"com", L"uart", L"serial", 0 },
    { L"gio", L"gpio", L"i2c", L"iic", L"spi", L"adc", L"pwm", 0 },
    { L"ndis", L"ether", L"wifi", L"wlan", L"rndis", L"nle", 0 },
    { L"rtc", 0 },
    { 0 } };
typedef struct { WCHAR name[24], key[128], dll[64], friendly[64]; int cat; WCHAR probe[64]; } Dev;
#define MAXDEV 220
static Dev g_dev[MAXDEV];
static int g_ndev;

static int guess_cat(const Dev *d) {
    WCHAR s[300];
    int c, i;
    wcpy(s, d->name, 300); wcat(s, L" ", 300); wcat(s, d->key, 300); wcat(s, L" ", 300);
    wcat(s, d->dll, 300); wcat(s, L" ", 300); wcat(s, d->friendly, 300);
    for (c = 0; c < C_OTHER; c++)
        for (i = 0; cat_kw[c][i]; i++)
            if (whas_i(s, cat_kw[c][i])) return c;
    return C_OTHER;
}
static void scan_devices(void) {
    HANDLE k;
    WCHAR sub[64], path[160];
    DWORD i, nl;
    g_ndev = 0;
    if (__imp_RegOpenKeyExW(HKLM, L"Drivers\\Active", 0, 0, &k) != 0) { LOG(LV_WARN, L"Drivers\\Active not readable"); return; }
    for (i = 0; i < 400 && g_ndev < MAXDEV; i++) {
        Dev *d = &g_dev[g_ndev];
        nl = 64;
        if (__imp_RegEnumKeyExW(k, i, sub, &nl, NULL, NULL, NULL, NULL) != 0) break;
        memset(d, 0, sizeof *d);
        __imp_wsprintfW(path, L"Drivers\\Active\\%s", sub);
        reg_get(HKLM, path, L"Name", d->name, 24);
        reg_get(HKLM, path, L"Key", d->key, 128);
        if (d->key[0]) {
            reg_get(HKLM, d->key, L"Dll", d->dll, 64);
            if (!reg_get(HKLM, d->key, L"FriendlyName", d->friendly, 64))
                reg_get(HKLM, d->key, L"Description", d->friendly, 64);
        }
        if (!d->name[0]) wcpy(d->name, wbase(d->key), 24);
        if (!d->name[0]) continue;
        d->cat = guess_cat(d);
        g_ndev++;
    }
    __imp_RegCloseKey(k);
}
static void dev_detail(int i, WCHAR *out, int max) {     /* full text for the overlay */
    Dev *d = &g_dev[i];
    HANDLE k;
    static DWORD dataw[256];
    BYTE *data = (BYTE *)dataw;
    WCHAR name[96], val[300], line[420];
    DWORD j, nl, dl, type;
    __imp_wsprintfW(out, L"%s\n\nCategory: %s\nDriver DLL: %s\nName: %s\nRegistry: HKLM\\%s\n",
                    d->name, cat_name[d->cat], d->dll[0] ? d->dll : L"-", d->friendly[0] ? d->friendly : L"-", d->key);
    if (d->probe[0]) { wcat(out, L"Probe: ", max); wcat(out, d->probe, max); wcat(out, L"\n", max); }
    wcat(out, L"\nDriver settings:\n", max);
    if (__imp_RegOpenKeyExW(HKLM, d->key, 0, 0, &k) != 0) return;
    for (j = 0; j < 60 && wlen(out) < max - 450; j++) {
        nl = 96; dl = sizeof dataw - 4; type = 0;
        if (__imp_RegEnumValueW(k, j, name, &nl, NULL, &type, data, &dl) != 0) break;
        data[dl] = 0; data[dl + 1] = 0;
        fmt_reg_value(type, data, dl, val, 300);
        __imp_wsprintfW(line, L"  %s = ", name);
        wcat(line, val, 420); wcat(line, L"\n", 420);
        wcat(out, line, max);
    }
    __imp_RegCloseKey(k);
}

/* ---------------- volumes ---------------- */
typedef struct { WCHAR name[64]; DWORD totalMB, freeMB; } Vol;
static Vol g_vol[16];
static int g_nvol;
static void scan_volumes(void) {
    WIN32_FIND_DATAW fd;
    HANDLE h;
    U64 a, t, f;
    g_nvol = 0;
    memset(&g_vol[0], 0, sizeof g_vol[0]);
    wcpy(g_vol[0].name, L"\\", 64);
    g_nvol = 1;
    h = __imp_FindFirstFileW(L"\\*", &fd);
    if (h != INVALID_HANDLE) {
        do {
            if ((fd.attr & 0x110) == 0x110 && g_nvol < 16) {   /* directory + TEMPORARY = mounted volume */
                g_vol[g_nvol].name[0] = '\\';
                wcpy(g_vol[g_nvol].name + 1, fd.name, 63);
                g_nvol++;
            }
        } while (__imp_FindNextFileW(h, &fd));
        __imp_FindClose(h);
    }
    for (int i = 0; i < g_nvol; i++) {
        g_vol[i].totalMB = g_vol[i].freeMB = 0;
        if (p_GetDiskFreeSpaceExW && p_GetDiskFreeSpaceExW(g_vol[i].name, &a, &t, &f)) {
            g_vol[i].totalMB = (DWORD)(t >> 20);
            g_vol[i].freeMB = (DWORD)(a >> 20);
        }
    }
}
static int is_removable_name(const WCHAR *n) {
    return whas_i(n, L"sd") || whas_i(n, L"storage") || whas_i(n, L"mmc") || whas_i(n, L"usb") || whas_i(n, L"card");
}

/* ---------------- processes ---------------- */
typedef struct { DWORD pid, threads; WCHAR name[64]; } Proc;
#define MAXPROC 128
static Proc g_proc[MAXPROC];
static int g_nproc;
static void close_snap(HANDLE s) { if (p_CloseToolhelp32Snapshot) p_CloseToolhelp32Snapshot(s); else __imp_CloseHandle(s); }
static int snap_procs(Proc *out, int max) {
    DWORD pew[150];
    BYTE *pe = (BYTE *)pew;
    HANDLE s;
    int n = 0;
    if (!p_CreateToolhelp32Snapshot || !p_Process32First || !p_Process32Next) return -1;
    s = p_CreateToolhelp32Snapshot(0x40000002u /* SNAPPROCESS | SNAPNOHEAPS */, 0);
    if (s == INVALID_HANDLE || !s) return -1;
    memset(pe, 0, sizeof pew);
    *(DWORD *)pe = 564;
    if (p_Process32First(s, pe)) {
        do {
            if (n >= max) break;
            out[n].pid = *(DWORD *)(pe + 8);
            out[n].threads = *(DWORD *)(pe + 20);
            wcpy(out[n].name, (WCHAR *)(pe + 36), 64);
            n++;
            *(DWORD *)pe = 564;
        } while (p_Process32Next(s, pe));
    }
    close_snap(s);
    return n;
}
static const WCHAR *proc_name(DWORD pid) {
    for (int i = 0; i < g_nproc; i++) if (g_proc[i].pid == pid) return g_proc[i].name;
    return L"?";
}
/* calls fn(path, size) for each module of a process; returns count */
static int for_modules(DWORD pid, void (*fn)(const WCHAR *, DWORD, void *), void *ctx) {
    DWORD mew[275];
    BYTE *me = (BYTE *)mew;
    HANDLE s;
    int n = 0;
    if (!p_CreateToolhelp32Snapshot || !p_Module32First || !p_Module32Next) return -1;
    s = p_CreateToolhelp32Snapshot(0x40000008u /* SNAPMODULE | SNAPNOHEAPS */, pid);
    if (s == INVALID_HANDLE || !s) return -1;
    memset(me, 0, sizeof mew);
    *(DWORD *)me = 1068;
    if (p_Module32First(s, me)) {
        do {
            WCHAR *path = (WCHAR *)(me + 544);
            fn(path[0] ? path : (WCHAR *)(me + 32), *(DWORD *)(me + 24), ctx);
            n++;
            *(DWORD *)me = 1068;
        } while (n < 400 && p_Module32Next(s, me));
    }
    close_snap(s);
    return n;
}
static void emit_module_cb(const WCHAR *path, DWORD size, void *ctx) {
    WCHAR sz[32];
    (void)ctx;
    fmt_size(sz, size);
    emit(K_DIM, path, sz, 0);
}
static void gen_procs(int with_modules, int kind) {
    WCHAR t[120], t2[40];
    g_nproc = snap_procs(g_proc, MAXPROC);
    if (g_nproc < 0) { g_nproc = 0; emit(K_WARN, L"Process list not available (toolhelp.dll missing)", NULL, 0); return; }
    for (int i = 0; i < g_nproc; i++) {
        __imp_wsprintfW(t, L"%s", g_proc[i].name);
        __imp_wsprintfW(t2, L"pid %08X, %u threads", g_proc[i].pid, g_proc[i].threads);
        emit(kind, t, t2, (int)g_proc[i].pid);
        if (with_modules) for_modules(g_proc[i].pid, emit_module_cb, NULL);
    }
}

/* ---------------- windows ---------------- */
static HANDLE g_hwnd;
static int g_nwin;
static void win_line(HANDLE w, WCHAR *out, int max) {
    WCHAR cls[64], title[80];
    RECT r = { 0, 0, 0, 0 };
    DWORD pid = 0;
    cls[0] = title[0] = 0;
    if (p_GetClassNameW) p_GetClassNameW(w, cls, 64);
    if (p_GetWindowTextW) p_GetWindowTextW(w, title, 80);
    if (p_GetWindowRect) p_GetWindowRect(w, &r);
    if (p_GetWindowThreadProcessId) p_GetWindowThreadProcessId(w, &pid);
    __imp_wsprintfW(out, L"[%s] \"%s\"  %d,%d %dx%d  %s  id=%d  style=%08X  %s%s",
                    cls, title, r.left, r.top, r.right - r.left, r.bottom - r.top,
                    (p_IsWindowVisible && p_IsWindowVisible(w)) ? L"visible" : L"hidden",
                    p_GetWindowLongW ? (int)p_GetWindowLongW(w, -12) : 0,
                    p_GetWindowLongW ? (DWORD)p_GetWindowLongW(w, -16) : 0,
                    proc_name(pid), w == g_hwnd ? L" (CE Probe)" : L"");
    (void)max;
}
static void gen_win_rec(HANDLE w, int depth) {
    WCHAR line[400], ind[24];
    int i;
    for (; w && g_nwin < 800; w = p_GetWindow(w, 2 /*GW_HWNDNEXT*/)) {
        for (i = 0; i < depth * 2 && i < 22; i++) ind[i] = ' ';
        ind[i] = 0;
        win_line(w, line + wlen(ind), 380);
        memcpy(line, ind, wlen(ind) * 2);
        emit(depth ? K_DIM : K_TEXT, line, NULL, 0);
        g_nwin++;
        if (depth < 5) gen_win_rec(p_GetWindow(w, 5 /*GW_CHILD*/), depth + 1);
    }
}
static void gen_windows(void) {
    HANDLE fg;
    WCHAR line[400];
    if (!p_GetWindow || !p_GetDesktopWindow) { emit(K_WARN, L"Window functions not available", NULL, 0); return; }
    g_nproc = snap_procs(g_proc, MAXPROC);
    if (g_nproc < 0) g_nproc = 0;
    fg = p_GetForegroundWindow ? p_GetForegroundWindow() : NULL;
    if (fg) { win_line(fg, line, 400); emit(K_OK, L"Foreground window", line, 0); }
    g_nwin = 0;
    gen_win_rec(p_GetWindow(p_GetDesktopWindow(), 5), 0);
    EM(K_DIM, L"%d windows listed (children up to 5 levels deep)", g_nwin);
}

/* ---------------- audio devices ---------------- */
static void emit_audio(void) {
    DWORD capsw[40];
    BYTE *caps = (BYTE *)capsw;
    WCHAR t[80];
    UINT n, i;
    if (!p_waveOutGetNumDevs) { emit(K_WARN, L"Wave audio API not available", NULL, 0); return; }
    n = p_waveOutGetNumDevs();
    EM(n ? K_OK : K_WARN, L"Audio outputs: %u", n);
    for (i = 0; i < n && i < 8; i++) {
        memset(caps, 0, sizeof capsw);
        if (p_waveOutGetDevCapsW && p_waveOutGetDevCapsW(i, caps, 84) == 0) {
            __imp_wsprintfW(t, L"  out %u: %s", i, (WCHAR *)(caps + 8));
            emit(K_TEXT, t, NULL, 0);
        }
    }
    n = p_waveInGetNumDevs ? p_waveInGetNumDevs() : 0;
    EM(n ? K_OK : K_WARN, L"Audio inputs (microphone / line in): %u", n);
    for (i = 0; i < n && i < 8; i++) {
        memset(caps, 0, sizeof capsw);
        if (p_waveInGetDevCapsW && p_waveInGetDevCapsW(i, caps, 80) == 0) {
            __imp_wsprintfW(t, L"  in %u: %s", i, (WCHAR *)(caps + 8));
            emit(K_TEXT, t, NULL, 0);
        }
    }
}

/* ---------------- the big system report ---------------- */
#define VERSION L"v1.0"
static WCHAR g_exe[MAXP];
static void hexstr(WCHAR *o, const BYTE *b, int n) {
    o[0] = 0;
    for (int i = 0; i < n && i < 40; i++) { WCHAR t[4]; __imp_wsprintfW(t, L"%02X", b[i]); wcat(o, t, 100); }
}
static void gen_info(void) {
    OSVERSIONINFOW os;
    MEMORYSTATUS ms;
    DWORD bufw[150];
    BYTE *buf = (BYTE *)bufw;
    WCHAR s[300], s2[300];
    DWORD ret, up;
    HANDLE h;
    WIN32_FIND_DATAW fd;
    int i, n;

    HEAD(L"Device");
    s[0] = 0;
    if (p_SystemParametersInfoW && p_SystemParametersInfoW(258 /*SPI_GETOEMINFO*/, 300, s, 0)) KV(L"OEM info", L"%s", s);
    else emit(K_DIM, L"OEM info", L"not available", 0);
    s[0] = 0;
    if (p_SystemParametersInfoW && p_SystemParametersInfoW(257 /*SPI_GETPLATFORMTYPE*/, 300, s, 0)) KV(L"Platform type", L"%s", s);
    if (p_KernelIoControl) {
        memset(buf, 0, sizeof bufw);
        *(DWORD *)buf = 256;
        if (p_KernelIoControl(0x01010054 /*IOCTL_HAL_GET_DEVICEID*/, NULL, 0, buf, 256, &ret)) {
            DWORD po = *(DWORD *)(buf + 4), pn = *(DWORD *)(buf + 8), lo = *(DWORD *)(buf + 12), ln = *(DWORD *)(buf + 16);
            if (po + pn <= 256) { hexstr(s, buf + po, (int)pn); KV(L"Device ID (preset)", L"%s", s); }
            if (lo + ln <= 256) { hexstr(s, buf + lo, (int)ln); KV(L"Device ID (platform)", L"%s", s); }
        } else emit(K_DIM, L"Device ID", L"not available", 0);
    }

    HEAD(L"Operating system");
    memset(&os, 0, sizeof os); os.size = sizeof os;
    __imp_GetVersionExW(&os);
    KV(L"Windows CE", L"%u.%u build %u (platform %u) %s", os.major, os.minor, os.build, os.platform, os.csd);
    if (p_GetSystemDefaultLangID) KV(L"System language", L"0x%04X", p_GetSystemDefaultLangID());
    up = __imp_GetTickCount() / 1000;
    KV(L"Uptime", L"%u h %u min %u s", up / 3600, (up / 60) % 60, up % 60);
    {
        SYSTEMTIME t;
        __imp_GetLocalTime(&t);
        KV(L"Clock", L"%04d-%02d-%02d %02d:%02d:%02d", t.year, t.month, t.day, t.hour, t.minute, t.second);
    }

    HEAD(L"Processor");
    if (p_GetSystemInfo) {
        memset(buf, 0, 64);
        p_GetSystemInfo(buf);
        KV(L"Architecture", L"%u (5 = ARM)", *(WORD *)buf);
        KV(L"Processor type", L"%u, level %u, revision 0x%04X", *(DWORD *)(buf + 24), *(WORD *)(buf + 32), *(WORD *)(buf + 34));
        KV(L"Cores / page size", L"%u / %u bytes", *(DWORD *)(buf + 20), *(DWORD *)(buf + 4));
    }
    if (p_KernelIoControl) {
        memset(buf, 0, sizeof bufw);
        if (p_KernelIoControl(0x01010064 /*IOCTL_PROCESSOR_INFORMATION*/, NULL, 0, buf, 576, &ret)) {
            KV(L"CPU core", L"%s rev %u", (WCHAR *)(buf + 2), *(WORD *)(buf + 82));
            KV(L"CPU name", L"%s rev %u", (WCHAR *)(buf + 84), *(WORD *)(buf + 164));
            KV(L"CPU vendor", L"%s", (WCHAR *)(buf + 366));
            KV(L"Clock speed", L"%u MHz", *(DWORD *)(buf + 572) > 100000 ? *(DWORD *)(buf + 572) / 1000000 : *(DWORD *)(buf + 572));
            KV(L"Instruction set flags", L"0x%08X", *(DWORD *)(buf + 568));
        } else emit(K_DIM, L"CPU details", L"not reported by this system", 0);
    }

    HEAD(L"Memory");
    memset(&ms, 0, sizeof ms); ms.length = sizeof ms;
    __imp_GlobalMemoryStatus(&ms);
    KV(L"RAM", L"%u MB total, %u MB free (%u%% used)", ms.totalPhys >> 20, ms.availPhys >> 20, ms.load);
    KV(L"Program memory space", L"%u MB, %u MB free", ms.totalVirt >> 20, ms.availVirt >> 20);

    HEAD(L"Display");
    KV(L"Screen", L"%d x %d", __imp_GetSystemMetrics(0), __imp_GetSystemMetrics(1));
    if (p_GetDC && p_GetDeviceCaps) {
        HANDLE dc = p_GetDC(NULL);
        KV(L"Colour depth", L"%d bits per pixel", p_GetDeviceCaps(dc, 12));
        KV(L"DPI", L"%d", p_GetDeviceCaps(dc, 88));
        if (p_ReleaseDC) p_ReleaseDC(NULL, dc);
    }
    if (reg_get(HKCU, L"ControlPanel\\Backlight", L"BattTimeout", s, 100)) KV(L"Backlight timeout (battery)", L"%s", s);
    if (reg_get(HKCU, L"ControlPanel\\Backlight", L"ACTimeout", s, 100)) KV(L"Backlight timeout (AC)", L"%s", s);

    HEAD(L"Power");
    if (p_GetSystemPowerStatusEx2) {
        memset(buf, 0, 64);
        if (p_GetSystemPowerStatusEx2(buf, 56, 1)) {
            KV(L"Mains / car power", L"%s", buf[0] == 1 ? L"connected" : buf[0] == 0 ? L"not connected" : L"unknown");
            KV(L"Battery", L"%u%% (flags 0x%02X)", buf[2] == 255 ? 0 : buf[2], buf[1]);
            if (*(DWORD *)(buf + 24)) KV(L"Battery voltage", L"%u mV", *(DWORD *)(buf + 24));
        }
    } else emit(K_DIM, L"Power status", L"not available", 0);

    HEAD(L"Storage");
    scan_volumes();
    for (i = 0; i < g_nvol; i++)
        KV(g_vol[i].name, L"%u MB total, %u MB free", g_vol[i].totalMB, g_vol[i].freeMB);

    HEAD(L"Startup programs (HKLM\\Init)");
    emit_reg_values(HKLM, L"Init", K_TEXT);

    HEAD(L"Software vendors in registry (HKLM\\Software)");
    emit_reg_subkeys(HKLM, L"Software");

    HEAD(L"Libraries present in \\Windows");
    {
        static const WCHAR *const libs[] = {
            L"ole32.dll", L"oleaut32.dll", L"imaging.dll", L"aygshell.dll", L"toolhelp.dll", L"commctrl.dll",
            L"ws2.dll", L"winsock.dll", L"wininet.dll", L"ddraw.dll", L"d3dm.dll", L"libEGL.dll", L"libGLESv2.dll",
            L"libGLES_CM.dll", L"libOpenVG.dll", L"quartz.dll", L"strmbase.dll", L"wmvdmod.dll", L"gx.dll",
            L"mscoree.dll", L"mscoree2_0.dll", L"mscoree3_5.dll", L"mfc80u.dll", L"msvcr80.dll", L"btdrt.dll",
            L"ril.dll", L"cellcore.dll", L"shdocvw.dll", L"mshtml.dll", L"msxml3.dll", L"sqlcese30.dll", 0 };
        s2[0] = 0;
        for (i = 0, n = 0; libs[i]; i++) {
            path_join(s, L"\\Windows", libs[i]);
            if (exists(s)) { if (s2[0]) wcat(s2, L", ", 300); wcat(s2, libs[i], 300); n++; }
        }
        KV(L"Found", L"%d of %d checked", n, i);
        emit(K_TEXT, s2, NULL, 0);
    }

    HEAD(L"Fonts");
    s2[0] = 0;
    h = __imp_FindFirstFileW(L"\\Windows\\*.tt*", &fd);
    if (h != INVALID_HANDLE) {
        do { if (s2[0]) wcat(s2, L", ", 300); wcat(s2, fd.name, 300); } while (__imp_FindNextFileW(h, &fd));
        __imp_FindClose(h);
    }
    emit(K_TEXT, s2[0] ? s2 : L"(no TrueType fonts found)", NULL, 0);

    HEAD(L"System functions not available");
    s2[0] = 0;
    for (i = 0; i < NDYN; i++) if (!*g_dyn[i].slot) { if (s2[0]) wcat(s2, L", ", 300); wcat(s2, g_dyn[i].name, 300); }
    emit(s2[0] ? K_WARN : K_OK, s2[0] ? s2 : L"All optional functions found", NULL, 0);

    HEAD(L"CE Probe");
    KV(L"Version", L"%s", VERSION);
    KV(L"Running from", L"%s", g_exe);
    KV(L"Output folder", L"%s", g_outdir);
}

/* categories where one driver is expected: the summary shows TRUE/FALSE instead of a count */
static int cat_single(int c) {
    return c == C_VIDEO || c == C_GPS || c == C_BT || c == C_RADIO || c == C_DVD || c == C_TOUCH ||
           c == C_DISPLAY || c == C_POWER || c == C_MCU || c == C_RTC;
}
static void cat_detail(int c, WCHAR *out, int max) {    /* overlay text for a summary row */
    WCHAR line[200];
    int i, n = 0;
    wcpy(out, cat_name[c], max);
    wcat(out, L"\n\n", max);
    for (i = 0; i < g_ndev && wlen(out) < max - 400; i++) {
        Dev *d = &g_dev[i];
        if (d->cat != c) continue;
        n++;
        __imp_wsprintfW(line, L"%s  %s\n", d->name, d->dll[0] ? d->dll : L"-");
        wcat(out, line, max);
        if (d->friendly[0]) { wcat(out, L"    ", max); wcat(out, d->friendly, max); wcat(out, L"\n", max); }
        if (d->probe[0]) { wcat(out, L"    probe: ", max); wcat(out, d->probe, max); wcat(out, L"\n", max); }
    }
    if (!n) wcat(out, L"No running driver matched this category.\n", max);
    else wcat(out, L"\nTap a driver line further down for its registry settings.\n", max);
    if (c == C_VIDEO)
        wcat(out, L"\nLive preview: not available yet. The camera / AV-in picture is switched on by the car app "
                  L"(through the MCU or a vendor DLL); CE Probe does not send commands to them. "
                  L"Run Tests > Video input probe and the Full RE pack: their results show which driver "
                  L"and DLL a safe preview could use.\n", max);
}
static void gen_io(void) {
    WCHAR t[160];
    int c, i, n;
    if (!g_ndev) scan_devices();
    HEAD(L"Summary (from running drivers)");
    for (c = 0; c < C_COUNT; c++) {
        WCHAR v[24];
        for (i = n = 0; i < g_ndev; i++) if (g_dev[i].cat == c) n++;
        if (cat_single(c)) { if (n > 1) __imp_wsprintfW(v, L"TRUE (%d)", n); else wcpy(v, n ? L"TRUE" : L"FALSE", 24); }
        else __imp_wsprintfW(v, L"%d", n);
        emit(K_CAT, cat_name[c], v, c);
    }
    for (c = 0; c < C_COUNT; c++) {
        for (i = n = 0; i < g_ndev; i++) if (g_dev[i].cat == c) n++;
        if (!n) continue;
        HEAD(cat_name[c]);
        for (i = 0; i < g_ndev; i++) {
            Dev *d = &g_dev[i];
            if (d->cat != c) continue;
            __imp_wsprintfW(t, L"%s  %s", d->name, d->friendly);
            emit(K_DEV, t, d->probe[0] ? d->probe : d->dll, i);
        }
    }
    HEAD(L"Audio");
    emit_audio();
    HEAD(L"Storage volumes");
    scan_volumes();
    for (i = 0; i < g_nvol; i++) KV(g_vol[i].name, L"%u MB, %u MB free", g_vol[i].totalMB, g_vol[i].freeMB);
    HEAD(L"Display & touch");
    KV(L"Screen", L"%d x %d", __imp_GetSystemMetrics(0), __imp_GetSystemMetrics(1));
    emit(K_DIM, L"Tap any driver line for its full settings.", NULL, 0);
    emit(K_DIM, L"Video input: the car app usually switches it through the MCU or a vendor DLL - see RE > Processes.", NULL, 0);
}
