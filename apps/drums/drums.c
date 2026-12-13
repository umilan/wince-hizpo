/*
 * drums.c - Drums, a separate app (\SDMMC\Apps\Drums\): a 4-track, 16-step drum sequencer.
 *
 * Tracks: BD (bass drum), SD (snare), OH (open hi-hat), CH (closed hi-hat; it cuts an open hat off).
 * Page: title line (no taps above y = 72), then the tempo slider and Clear, the 4 x 16 grid (tap a step to switch it,
 * drag along a row to paint), and the bottom row [Home] [Play / Stop].
 * Sound: the four drums are synthesised once at start (integer maths: sine table, noise, 808-style square cluster for
 * the hats) and mixed by an audio thread that streams 22050 Hz mono through waveOut. The sequencer counts samples, so
 * the timing is exact; the grid's playhead follows the buffer that is playing. Without waveOut (or when it does not
 * open) the playhead still runs from GetTickCount, silent ("no audio" top right).
 * Playback stops when the app hides (car screen, Home). The pattern and tempo are kept in pattern.txt next to the exe.
 * Build: python3 tools/build.py apps/drums/drums.c dist/Drums.exe
 */
#include "../ceprobe/base.h"
#include "../sdk/homeapp.h"
#include "../sdk/icons.h"
#include "icons.gen.h"

#define CLS L"DrumsAppWnd"
#define PATFILE L"\\SDMMC\\Apps\\Drums\\pattern.txt"
#define NT 4                                            /* tracks */
#define NS 16                                           /* steps */
#define RATE 22050
#define BPM_MIN 60
#define BPM_MAX 200

static int g_w = 800, g_h = 480;
static const WCHAR *const TNAME[NT] = { L"BD", L"SD", L"OH", L"CH" };
static volatile BYTE g_pat[NT][NS];
static volatile int g_bpm = 110;
static int g_press = -1;                                /* pressed button (B_*) */
static int g_drag;                                      /* 1 slider, 2 painting steps */
static int g_paint_val, g_paint_row;
static int g_dirty;
static DWORD g_dirty_t;

/* ---------------- sounds ---------------- */
#define L_BD 7718                                       /* 0.35 s */
#define L_SD 4410                                       /* 0.2 s */
#define L_OH 9922                                       /* 0.45 s */
#define L_CH 1764                                       /* 0.08 s */
static short s_bd[L_BD], s_sd[L_SD], s_oh[L_OH], s_ch[L_CH];
static short *const SND[NT] = { s_bd, s_sd, s_oh, s_ch };
static const int SLEN[NT] = { L_BD, L_SD, L_OH, L_CH };
static short g_sin[512];                                /* one period, +-32766 */
static DWORD g_rng = 0x1234567;

static int noise(void) { g_rng = g_rng * 1103515245u + 12345u; return (int)((g_rng >> 16) & 0xFFFF) - 32768; }
static void make_sine(void) {                           /* Bhaskara I: sin(pi t) ~ 16 t (1 - t) / (5 - 4 t (1 - t)) */
    const unsigned N = 256;
    for (unsigned x = 0; x < N; x++) {
        unsigned a = x * (N - x), num = 16 * a, den = 5 * N * N - 4 * a;
        int s = (int)(num * 16383u / den) * 2;
        g_sin[x] = (short)s; g_sin[x + N] = (short)-s;
    }
}
static int decay_k(int tau_ms) { return 65536 - 65536 / (RATE * tau_ms / 1000); }   /* env falls to 1/e in tau */
static short clip(int v) { return (short)(v > 32767 ? 32767 : v < -32767 ? -32767 : v); }
/* env is Q30 (1.0 = 1 << 30); one step: env = env * k / 65536 */
static int env_step(int env, int k) { return (env >> 16) * k; }
static void normalise(short *s, int n, int target) {
    int peak = 1, i, sc;
    for (i = 0; i < n; i++) { int v = s[i] < 0 ? -s[i] : s[i]; if (v > peak) peak = v; }
    sc = target * 256 / peak;
    for (i = 0; i < n; i++) s[i] = (short)(s[i] * sc >> 8);
}
static void make_bd(void) {                             /* sine sweeping 160 -> 50 Hz, a short click on top */
    int env = 1 << 30, sweep = 110 << 8, ke = decay_k(110), ks = decay_k(28), i;
    unsigned ph = 0;
    for (i = 0; i < L_BD; i++) {
        unsigned fq = (50u << 8) + (unsigned)sweep;     /* Hz, Q8 */
        int v = g_sin[(ph >> 12) & 511] * (env >> 15) >> 15;
        if (i < 60) v += noise() * (60 - i) / 240;
        if (i > L_BD - 400) v = v * (L_BD - i) / 400;   /* fade the tail to 0 */
        s_bd[i] = clip(v);
        ph += fq * 8192u / RATE;                        /* phase Q12 of a 512 table: f * 512 * 4096 / RATE */
        env = env_step(env, ke);
        sweep = (int)((unsigned)sweep * (unsigned)ks >> 16);
    }
    normalise(s_bd, L_BD, 27000);
}
static void make_sd(void) {                             /* 190 Hz body + brighter noise */
    int et = 1 << 30, en = 1 << 30, kt = decay_k(45), kn = decay_k(60), i, prev = 0;
    unsigned ph = 0;
    for (i = 0; i < L_SD; i++) {
        int n = noise(), hp = n - prev / 2, v;
        prev = n;
        v = (g_sin[(ph >> 12) & 511] * (et >> 15) >> 15) * 5 / 10 + (hp * (en >> 15) >> 15) * 6 / 10;
        if (i > L_SD - 300) v = v * (L_SD - i) / 300;
        s_sd[i] = clip(v);
        ph += (190u << 8) * 8192u / RATE;
        et = env_step(et, kt); en = env_step(en, kn);
    }
    normalise(s_sd, L_SD, 22000);
}
static void make_hat(short *out, int n, int tau) {      /* six detuned squares (808 hat) + noise, high-passed twice */
    static const unsigned F[6] = { 205, 304, 370, 523, 540, 800 };
    unsigned ph[6] = { 0 }, inc[6];
    int env = 1 << 30, k = decay_k(tau), i, j, x1 = 0, x2 = 0, y1 = 0;
    for (j = 0; j < 6; j++) inc[j] = (F[j] * 2u << 8) * 8192u / RATE;   /* an octave up: brighter */
    for (i = 0; i < n; i++) {
        int sq = 0, x, y, v;
        for (j = 0; j < 6; j++) { sq += (ph[j] >> 20) & 1 ? 3000 : -3000; ph[j] += inc[j]; }
        x = sq + noise() / 3;
        y = x - 2 * x1 + x2;                            /* 2nd difference: keeps the top end */
        x2 = x1; x1 = x;
        y = (y + y1) / 2; y1 = y;                       /* smooth the very top a little */
        v = y * (env >> 15) >> 15;
        if (i > n - 200) v = v * (n - i) / 200;
        out[i] = clip(v / 4);
        env = env_step(env, k);
    }
}
static void make_sounds(void) {
    make_sine();
    make_bd();
    make_sd();
    make_hat(s_oh, L_OH, 150); normalise(s_oh, L_OH, 11000);
    make_hat(s_ch, L_CH, 22);  normalise(s_ch, L_CH, 12000);
}

/* ---------------- audio thread ---------------- */
#define NBUF 4
#define BLEN 1024                                       /* samples a buffer: 46 ms */
static short g_buf[NBUF][BLEN];
static volatile int g_run;                              /* UI: 1 = play */
static volatile int g_alive;                            /* the thread runs */
static volatile int g_shown = -1;                       /* step under the playhead (-1 stopped) */
static volatile int g_noaudio;                          /* waveOut missing or failed: silent clock */
static DWORD g_silent_t0;
static int v_pos[NT];                                   /* voice position, -1 idle */
static int q_step, q_ctr, q_last;                       /* next step, samples to it, last step triggered */

static void seq_reset(void) {
    for (int t = 0; t < NT; t++) v_pos[t] = -1;
    q_step = 0; q_ctr = 0; q_last = -1;
}
static void render(short *o, int n) {
    for (int i = 0; i < n; i++) {
        int mix = 0, t;
        if (q_ctr <= 0) {                               /* the next step starts on this sample */
            for (t = 0; t < NT; t++) if (g_pat[t][q_step]) v_pos[t] = 0;
            if (g_pat[3][q_step]) v_pos[2] = -1;        /* closed hat chokes the open one */
            q_last = q_step;
            q_step = (q_step + 1) & (NS - 1);
            q_ctr += RATE * 15 / g_bpm;                 /* a 16th: 60 / bpm / 4 s */
        }
        q_ctr--;
        for (t = 0; t < NT; t++) {
            if (v_pos[t] < 0) continue;
            mix += SND[t][v_pos[t]];
            if (++v_pos[t] >= SLEN[t]) v_pos[t] = -1;
        }
        o[i] = (short)(mix > 32767 ? 32767 : mix < -32767 ? -32767 : mix);
    }
}
static DWORD audio_thread(void *arg) {
    DWORD wfw[5], hdr[NBUF][8];
    BYTE *wf = (BYTE *)wfw;
    HANDLE wo = NULL;
    int bstep[NBUF], b, ok = 1;
    (void)arg;
    memset(wf, 0, 20);
    *(WORD *)wf = 1; *(WORD *)(wf + 2) = 1; *(DWORD *)(wf + 4) = RATE; *(DWORD *)(wf + 8) = RATE * 2;
    *(WORD *)(wf + 12) = 2; *(WORD *)(wf + 14) = 16;
    if (!p_waveOutOpen || p_waveOutOpen(&wo, 0xFFFFFFFFu, wf, 0, 0, 0)) {
        g_noaudio = 1; g_silent_t0 = __imp_GetTickCount(); g_alive = 0;
        return 0;
    }
    seq_reset();
    memset(hdr, 0, sizeof hdr);
    for (b = 0; b < NBUF && ok; b++) {                  /* prime all buffers */
        bstep[b] = q_last < 0 ? 0 : q_last;
        render(g_buf[b], BLEN);
        if (b == 0) bstep[0] = 0;
        hdr[b][0] = (DWORD)g_buf[b]; hdr[b][1] = BLEN * 2;
        ok = !p_waveOutPrepareHeader(wo, hdr[b], 32) && !p_waveOutWrite(wo, hdr[b], 32);
    }
    g_shown = 0;
    b = 0;
    while (g_run && ok) {
        if (!(hdr[b][4] & 1)) { __imp_Sleep(8); continue; }   /* WHDR_DONE */
        g_shown = bstep[(b + 1) % NBUF];                /* the next buffer is playing now */
        p_waveOutUnprepareHeader(wo, hdr[b], 32);
        bstep[b] = q_last < 0 ? 0 : q_last;
        render(g_buf[b], BLEN);
        hdr[b][4] = 0;
        ok = !p_waveOutPrepareHeader(wo, hdr[b], 32) && !p_waveOutWrite(wo, hdr[b], 32);
        b = (b + 1) % NBUF;
    }
    p_waveOutReset(wo);
    for (b = 0; b < NBUF; b++) p_waveOutUnprepareHeader(wo, hdr[b], 32);
    p_waveOutClose(wo);
    g_shown = -1;
    g_alive = 0;
    return 0;
}
static int playing(void) { return g_run; }
static void play(void) {
    int t;
    if (g_run) return;
    for (t = 0; g_alive && t < 100; t++) __imp_Sleep(10);   /* the last stop is still closing the device */
    g_run = 1;
    if (g_noaudio || !p_waveOutOpen) { g_noaudio = 1; g_silent_t0 = __imp_GetTickCount(); g_shown = 0; return; }
    g_alive = 1;
    if (!__imp_CreateThread(NULL, 0, audio_thread, NULL, 0, NULL)) { g_alive = 0; g_noaudio = 1; g_silent_t0 = __imp_GetTickCount(); }
}
static void stop(void) { g_run = 0; if (g_noaudio) g_shown = -1; }
static int shown_step(void) {
    if (!g_run) return g_alive ? g_shown : -1;
    if (g_noaudio) return (int)(((__imp_GetTickCount() - g_silent_t0) * (DWORD)g_bpm / 15000u) & (NS - 1));
    return g_shown;
}

/* ---------------- pattern file ---------------- */
static void pat_default(void) {                         /* a plain rock beat */
    static const char *const d[NT] = { "x.....x.x.......", "....x.......x...", "..............x.", "x.x.x.x.x.x.x..." };
    for (int t = 0; t < NT; t++) for (int s = 0; s < NS; s++) g_pat[t][s] = d[t][s] == 'x';
    g_bpm = 110;
}
static void pat_load(void) {
    char buf[512];
    DWORD got = 0;
    HANDLE h = fopen_r(PATFILE);
    pat_default();
    if (h == INVALID_HANDLE) return;
    __imp_ReadFile(h, buf, sizeof buf - 1, &got, NULL);
    __imp_CloseHandle(h);
    buf[got] = 0;
    for (char *p = buf; *p; p++) {
        if (p != buf && p[-1] != '\n') continue;
        if (p[0] == 'b' && p[1] == 'p' && p[2] == 'm' && p[3] == '=') {
            int v = 0;
            for (char *q = p + 4; *q >= '0' && *q <= '9'; q++) v = v * 10 + *q - '0';
            if (v >= BPM_MIN && v <= BPM_MAX) g_bpm = v;
        }
        for (int t = 0; t < NT; t++)
            if (p[0] == (char)TNAME[t][0] && p[1] == (char)TNAME[t][1] && p[2] == '=')
                for (int s = 0; s < NS && (p[3 + s] == 'x' || p[3 + s] == '.'); s++) g_pat[t][s] = p[3 + s] == 'x';
    }
}
static void pat_save(void) {
    WCHAR l[40];
    HANDLE h = fopen_w(PATFILE, 0);
    g_dirty = 0;
    if (h == INVALID_HANDLE) return;
    __imp_wsprintfW(l, L"bpm=%d", g_bpm);
    fputln(h, l);
    for (int t = 0; t < NT; t++) {
        l[0] = TNAME[t][0]; l[1] = TNAME[t][1]; l[2] = '=';
        for (int s = 0; s < NS; s++) l[3 + s] = g_pat[t][s] ? 'x' : '.';
        l[3 + NS] = 0;
        fputln(h, l);
    }
    __imp_CloseHandle(h);
}
static void changed(void) { g_dirty = 1; g_dirty_t = __imp_GetTickCount(); }

/* ---------------- layout ---------------- */
enum { B_HOME, B_PLAY, B_CLEAR };
#define TOP_Y 84                                        /* slider tile and Clear: y 84..148 */
#define TOP_B 148
#define SL_R 636                                        /* slider tile x 12..636, Clear 648..788 */
#define TR_L 196                                        /* the slider's track */
#define TR_R 604
#define GRID_Y 164
#define ROW_H 58
#define LBL_R 92
#define CELL_W 41
#define GRP_GAP 6
static int cell_x(int s) { return 104 + s * CELL_W + (s / 4) * GRP_GAP; }
static int bar_t(void) { return g_h - 80; }

static int btn_at(int x, int y) {
    if (y >= bar_t() && y < g_h - 12) {
        if (x >= 12 && x < 212) return B_HOME;
        if (x >= 224 && x < 524) return B_PLAY;
        return -1;
    }
    if (y >= TOP_Y && y < TOP_B && x >= SL_R + 12 && x < 788) return B_CLEAR;
    return -1;
}
static int in_slider(int x, int y) { return y >= TOP_Y - 6 && y < TOP_B + 6 && x >= 12 && x < SL_R; }
static int cell_at(int x, int y, int *row) {            /* step under (x, y) in the grid, -1 none */
    int r, s;
    if (y < GRID_Y || y >= GRID_Y + NT * ROW_H) return -1;
    r = (y - GRID_Y) / ROW_H;
    for (s = 0; s < NS; s++) if (x >= cell_x(s) - GRP_GAP / 2 && x < cell_x(s) + CELL_W + (s % 4 == 3 ? GRP_GAP / 2 : 0)) break;
    if (s == NS) return -1;
    *row = r;
    return s;
}
static void set_bpm_x(int x) {
    int v = BPM_MIN + (x - TR_L) * (BPM_MAX - BPM_MIN) / (TR_R - TR_L);
    v = v < BPM_MIN ? BPM_MIN : v > BPM_MAX ? BPM_MAX : v;
    if (v != g_bpm) { g_bpm = v; changed(); }
}

/* ---------------- painting ---------------- */
static void icon_button(HANDLE dc, int l, int t, int r, int b, int icon, const WCHAR *label, int pressed, int primary) {
    WCHAR u[24];
    DWORD bg = pressed ? HA.line : primary ? HA.accent : HA.btn, fg = primary && !pressed ? HA.on_accent : HA.text;
    int tw;
    RECT m;
    ha_tile(dc, l + 2, t + 2, r - 2, b - 2, bg);
    ha_upper(u, label, 24);
    __imp_SelectObject(dc, HA_F_LABEL);
    m.left = 0; m.top = 0; m.right = 400; m.bottom = 40;
    __imp_DrawTextW(dc, u, -1, &m, 0x420 /* CALCRECT | SINGLELINE */);
    tw = m.right > 0 && m.right < 400 ? m.right : wlen(u) * 12;
    {
        int w = 36 + 10 + tw, x0 = (l + r - w) / 2;
        ico(dc, icon, 36, x0 + 18, (t + b) / 2, fg, bg);
        ha_text(dc, u, x0 + 46, t, r, b, HA_F_LABEL, primary && !pressed ? HA.on_accent : pressed ? HA.text : HA.light, HA_DT_L);
    }
}
static void paint(HANDLE dc) {
    WCHAR t[32];
    int r, s, cur = shown_step(), x;
    ha_fill(dc, 0, 0, g_w, g_h, HA.bg);
    if (g_noaudio) __imp_wsprintfW(t, L"%d BPM   NO AUDIO", g_bpm);
    else __imp_wsprintfW(t, L"%d BPM", g_bpm);
    ha_top(dc, g_w, L"Drums", t);
    /* tempo slider */
    ha_tile(dc, 12, TOP_Y, SL_R, TOP_B, HA.tile);
    ha_text(dc, L"TEMPO", 28, TOP_Y, 120, TOP_Y + 34, HA_F_SMALL, HA.mute, HA_DT_L);
    __imp_wsprintfW(t, L"%d", g_bpm);
    ha_text(dc, t, 28, TOP_Y + 22, 180, TOP_B - 4, HA_F_SUB, HA.text, HA_DT_L);
    {
        int cy = (TOP_Y + TOP_B) / 2, tx = TR_L + (g_bpm - BPM_MIN) * (TR_R - TR_L) / (BPM_MAX - BPM_MIN);
        ha_tile(dc, TR_L, cy - 3, TR_R, cy + 3, HA.line);
        ha_tile(dc, TR_L, cy - 3, tx, cy + 3, g_drag == 1 ? HA.text : HA.light);
        ha_tile(dc, tx - 13, cy - 22, tx + 13, cy + 22, g_drag == 1 ? HA.text : HA.accent);
    }
    icon_button(dc, SL_R + 10, TOP_Y - 2, 790, TOP_B + 2, ICO_TRASH, L"Clear", g_press == B_CLEAR, 0);
    /* grid */
    for (r = 0; r < NT; r++) {
        int y = GRID_Y + r * ROW_H;
        ha_text(dc, TNAME[r], 14, y, LBL_R, y + ROW_H, HA_F_LABEL, HA.dim, HA_DT_L);
        for (s = 0; s < NS; s++) {
            int on = g_pat[r][s];
            DWORD c = on ? (cur < 0 || cur == s ? HA.accent : HA.light) : cur == s ? HA.line : HA.tile;
            x = cell_x(s);
            ha_tile(dc, x + 2, y + 3, x + CELL_W - 2, y + ROW_H - 3, c);
        }
    }
    /* bottom row */
    ha_button(dc, 12, bar_t(), 212, g_h - 12, L"Home", g_press == B_HOME, 0);
    icon_button(dc, 224, bar_t(), 524, g_h - 12, playing() ? ICO_STOP : ICO_PLAY, playing() ? L"Stop" : L"Play", g_press == B_PLAY, 1);
    {
        int n = 0;
        for (r = 0; r < NT; r++) for (s = 0; s < NS; s++) n += g_pat[r][s];
        __imp_wsprintfW(t, L"%d hits, 16 steps", n);
        ha_text(dc, t, 540, bar_t(), g_w - 22, g_h - 12, HA_F_SMALL, HA.mute, 0x8826);
    }
}

static int g_last_shown = -2;
static LRESULT wndproc(HANDLE hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    int x, y, row, s;
    ha_touch(lp, &x, &y);
    switch (msg) {
    case 0x000F: {
        PAINTSTRUCT ps;
        HANDLE dc = __imp_BeginPaint(hwnd, &ps), mdc = __imp_CreateCompatibleDC(dc), bm = __imp_CreateCompatibleBitmap(dc, g_w, g_h), old;
        old = __imp_SelectObject(mdc, bm);
        paint(mdc);
        __imp_BitBlt(dc, 0, 0, g_w, g_h, mdc, 0, 0, 0x00CC0020);
        __imp_SelectObject(mdc, old);
        __imp_DeleteObject(bm);
        __imp_DeleteDC(mdc);
        __imp_EndPaint(hwnd, &ps);
        return 0;
    }
    case 0x0014: return 1;
    case 0x0201:                                        /* down */
        g_press = btn_at(x, y);
        if (g_press < 0 && in_slider(x, y)) { g_drag = 1; set_bpm_x(x); }
        else if (g_press < 0 && (s = cell_at(x, y, &row)) >= 0) {
            g_drag = 2; g_paint_row = row; g_paint_val = !g_pat[row][s];
            g_pat[row][s] = (BYTE)g_paint_val;
            changed();
        }
        __imp_InvalidateRect(hwnd, NULL, 0);
        return 0;
    case 0x0200:                                        /* move */
        if (!(wp & 1)) return 0;                        /* MK_LBUTTON */
        if (g_drag == 1) { set_bpm_x(x); __imp_InvalidateRect(hwnd, NULL, 0); }
        else if (g_drag == 2 && (s = cell_at(x, y, &row)) >= 0 && row == g_paint_row && g_pat[row][s] != g_paint_val) {
            g_pat[row][s] = (BYTE)g_paint_val;
            changed();
            __imp_InvalidateRect(hwnd, NULL, 0);
        }
        return 0;
    case 0x0202: {                                      /* up: buttons act on release */
        int b = btn_at(x, y), was = g_press;
        g_press = -1;
        g_drag = 0;
        if (b >= 0 && b == was) {
            if (b == B_HOME) { stop(); if (g_dirty) pat_save(); ha_home(); }
            else if (b == B_PLAY) { if (playing()) stop(); else play(); }
            else if (b == B_CLEAR) { for (row = 0; row < NT; row++) for (s = 0; s < NS; s++) g_pat[row][s] = 0; changed(); }
        }
        __imp_InvalidateRect(hwnd, NULL, 0);
        return 0;
    }
    case 0x0113:
        if (wp == 2) {                                  /* 25 ms: move the playhead */
            int c = shown_step();
            if (c != g_last_shown) { g_last_shown = c; __imp_InvalidateRect(hwnd, NULL, 0); }
            return 0;
        }
        ha_tick();
        if (playing() && p_IsWindowVisible && !p_IsWindowVisible(ha_hwnd)) stop();   /* hidden: car screen or Home */
        if (g_dirty && __imp_GetTickCount() - g_dirty_t > 1500) pat_save();
        return 0;
    case HA_WM_APPSHOW: ha_show(); return 0;
    case 0x0002: stop(); if (g_dirty) pat_save(); __imp_PostQuitMessage(0); return 0;
    }
    return __imp_DefWindowProcW(hwnd, msg, wp, lp);
}

__attribute__((section(".text.entry")))
int entry(HANDLE hInst, HANDLE hPrev, WCHAR *cmdline, int show) {
    MSG m;
    HANDLE inst;
    (void)hPrev; (void)cmdline; (void)show;
    if (!ha_start(CLS)) return 0;
    inst = __imp_GetModuleHandleW(NULL);
    if (!inst) inst = hInst;
    g_w = __imp_GetSystemMetrics(0); g_h = __imp_GetSystemMetrics(1);
    if (g_w < 320) g_w = 800;
    if (g_h < 240) g_h = 480;
    ha_fonts();
    make_sounds();
    pat_load();
    if (!ha_window(CLS, L"Drums", wndproc, inst)) return 1;
    __imp_SetTimer(ha_hwnd, 1, 100, NULL);
    __imp_SetTimer(ha_hwnd, 2, 25, NULL);
    while (__imp_GetMessageW(&m, NULL, 0, 0) > 0) {
        __imp_TranslateMessage(&m);
        __imp_DispatchMessageW(&m);
    }
    return 0;
}
