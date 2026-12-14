/*
 * carvol.h - the car's volume for our separate apps: Home's bottom volume strip (house | - ticks +), same mechanism.
 *
 * Include after homeapp.h. The car app (window class MtkGps) keeps its volume at 0x31CDD68: +0xA4 level, +0xA8 maximum,
 * +0x88 mute. Changes go in as the car's own volume keys (0x224 down / 0x234 up), one at a time, through its MCU key
 * buffer at 0x31CD770 (+0x13..+0x15, then +0x12 = 1), exactly like the knob (owner's OK for Home, Dec 9 2026). Before
 * anything is written the key handler's literal (0x1D920) must point at that buffer, so another firmware is only read.
 * A volume change shows the car's volume sheet over the bottom of the screen; cv_tick closes it early the way Home's
 * Settings > Volume sheet says (volsheet= in \SDMMC\Home\settings.txt: 0 Normal, 1 Close (default), 2 Minimize).
 * Details and addresses: apps/home/car.c, docs/device.md 12.
 *   cv_tick(now)       from the 100 ms timer: reads the level (1 = what to show changed), sends pending keys,
 *                      closes the sheet early
 *   cv_set(level)      ask for a level (0..cv_max); cv_shown() the level to draw (-1 unknown)
 */
#ifndef CARVOL_H
#define CARVOL_H

#define CV_VOL   0x31CDD68u
#define CV_KEYS  0x31CD770u
#define CV_CHECK 0x1D920u
#define CV_SHOBJ 0xC117D8u
#define CV_SHCUR 0xC61958u
#define CV_SHBASE 0xC11518u
static HANDLE cv_proc;
static DWORD cv_pid, cv_sent, cv_want_t, cv_sh_t, cv_sh_tap;
static int cv_lev = -1, cv_max, cv_mute, cv_ok, cv_want = -1, cv_sheet = -1, cv_sh_ok = -1, cv_sh_up;

static int cv_read(DWORD at, void *out, DWORD n) {
    DWORD got = 0;
    return cv_proc && p_ReadProcessMemory && p_ReadProcessMemory(cv_proc, (const void *)at, out, n, &got) && got == n;
}
static void cv_open(void) {
    HANDLE w = __imp_FindWindowW(L"MtkGps", NULL);
    DWORD pid = 0, lit = 0;
    if (w && p_GetWindowThreadProcessId) p_GetWindowThreadProcessId(w, &pid);
    if (pid == cv_pid && cv_proc) return;
    if (cv_proc) __imp_CloseHandle(cv_proc);
    cv_proc = NULL; cv_pid = pid; cv_ok = 0; cv_want = -1; cv_sh_ok = -1;
    if (!pid || !p_OpenProcess) return;
    cv_proc = p_OpenProcess(0x1F0FFF, 0, pid);
    cv_ok = cv_read(CV_CHECK, &lit, 4) && lit == CV_KEYS && p_WriteProcessMemory;
}
static void cv_sheet_mode(void) {                       /* Home's Settings > Volume sheet */
    char buf[2048];
    DWORD got = 0;
    HANDLE h = fopen_r(L"\\SDMMC\\Home\\settings.txt");
    cv_sheet = 1;
    if (h == INVALID_HANDLE) return;
    __imp_ReadFile(h, buf, sizeof buf - 1, &got, NULL);
    __imp_CloseHandle(h);
    buf[got] = 0;
    for (const char *p = buf; *p; p++)
        if ((p == buf || p[-1] == '\n') && p[0] == 'v' && p[1] == 'o' && p[2] == 'l' && p[3] == 's' && p[4] == 'h'
            && p[5] == 'e' && p[6] == 'e' && p[7] == 't' && p[8] == '=' && p[9] >= '0' && p[9] <= '2') cv_sheet = p[9] - '0';
}
static int cv_shown(void) { return cv_want >= 0 ? cv_want : cv_lev; }
static void cv_step(DWORD now) {                        /* one key toward cv_want once the car took the last one */
    BYTE busy = 1, key[3];
    if (cv_want < 0) return;
    if (!cv_ok || cv_lev < 0 || (cv_want == cv_lev && !cv_mute) || now - cv_want_t > 4000) { cv_want = -1; return; }
    if (now - cv_sent < 90 || !cv_read(CV_KEYS + 0x12, &busy, 1) || busy) return;
    key[0] = cv_want > cv_lev || (cv_mute && cv_want >= cv_lev) ? 0x34 : 0x24;
    key[1] = 0x02; key[2] = 0;
    busy = 1;
    if (p_WriteProcessMemory(cv_proc, (void *)(CV_KEYS + 0x13), key, 3, NULL)
        && p_WriteProcessMemory(cv_proc, (void *)(CV_KEYS + 0x12), &busy, 1, NULL)) cv_sent = now;
    else cv_want = -1;
}
static void cv_set(int want) {
    if (!cv_ok || cv_lev < 0) return;
    if (want < 0) want = 0;
    if (want > cv_max) want = cv_max;
    cv_want = want;
    cv_want_t = __imp_GetTickCount();
    cv_step(cv_want_t);
}
static void cv_sheet_tick(DWORD now) {                  /* as Home's car_sheet_tick */
    DWORD lit[2], so = 0, cur = 0, anim = 1, hiding = 1, cnt = 0;
    if (cv_sheet < 0) cv_sheet_mode();
    if (!cv_sheet || !cv_ok) return;
    if (cv_sh_ok < 0) cv_sh_ok = cv_read(0xD0874u, lit, 8) && lit[0] == CV_SHBASE && lit[1] == CV_SHCUR && cv_read(0xD0734u, &so, 4) && so == CV_SHOBJ;
    if (!cv_sh_ok || !cv_read(CV_SHCUR, &cur, 4)) return;
    if (cur != CV_SHOBJ) { cv_sh_up = 0; return; }
    if (!cv_sh_up) { cv_sh_up = 1; cv_sh_t = now; }
    if (!cv_read(CV_SHBASE + 0x36C, &hiding, 4) || hiding || !cv_read(CV_SHBASE + 0x324, &anim, 4)) return;
    if (anim && now - cv_sh_t < 800) return;
    if (cv_sheet == 1) {
        if (!cv_read(CV_SHBASE + 0x360, &cnt, 4) || cnt >= 50) return;
        cnt = 50;
        if (!p_WriteProcessMemory(cv_proc, (void *)(CV_SHBASE + 0x360), &cnt, 4, NULL)) cv_sheet = 0;
    } else {
        HANDLE w = __imp_FindWindowW(L"MtkGps", NULL);
        if (!w || !p_PostMessageW || now - cv_sh_t < 150 || (int)(now - cv_sh_tap) < 0) return;
        cv_sh_tap = now + 600;
        p_PostMessageW(w, 0x0201, 1, (LPARAM)(426 << 16 | 756));
        p_PostMessageW(w, 0x0202, 0, (LPARAM)(426 << 16 | 756));
    }
}
static int cv_tick(DWORD now) {                         /* 1 when what is shown changed */
    DWORD lev = 0, max = 0, mute = 0;
    int l = -1, m = 0, mu = 0, ch;
    cv_open();
    if (cv_read(CV_VOL + 0xA4, &lev, 4) && cv_read(CV_VOL + 0xA8, &max, 4) && cv_read(CV_VOL + 0x88, &mute, 4)
        && max >= 1 && max <= 100 && lev <= max) { l = (int)lev; m = (int)max; mu = (mute & 0xFF) != 0; }
    ch = l != cv_lev || m != cv_max || mu != cv_mute;
    cv_lev = l; cv_max = m; cv_mute = mu;
    cv_step(now);
    cv_sheet_tick(now);
    return ch;
}

#endif
