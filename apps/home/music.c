/* Home: the SD card player engine (DirectShow). Part of home.c (a single translation unit: it #includes every part in order). */
/* ---------------- music: SD card player (DirectShow) ----------------
   The unit registers quartz.dll's Filter Graph with the MPEG-1 Layer-3 and WMAudio decoders, so
   IGraphBuilder::RenderFile plays MP3 / WMA / WAV through the normal wave output (the speaker test proved that
   output reaches the car's speakers). COM is called through the vtables by slot number. */
typedef struct { DWORD d1; WORD d2, d3; BYTE d4[8]; } GUID;
static const GUID CLSID_FilterGraph = { 0xE436EBB3, 0x524F, 0x11CE, { 0x9F, 0x53, 0x00, 0x20, 0xAF, 0x0B, 0xA7, 0x70 } };
static const GUID IID_IGraphBuilder = { 0x56A868A9, 0x0AD4, 0x11CE, { 0xB0, 0x3A, 0x00, 0x20, 0xAF, 0x0B, 0xA7, 0x70 } };
static const GUID IID_IMediaControl = { 0x56A868B1, 0x0AD4, 0x11CE, { 0xB0, 0x3A, 0x00, 0x20, 0xAF, 0x0B, 0xA7, 0x70 } };
static const GUID IID_IMediaEvent   = { 0x56A868B6, 0x0AD4, 0x11CE, { 0xB0, 0x3A, 0x00, 0x20, 0xAF, 0x0B, 0xA7, 0x70 } };
static const GUID IID_IBasicAudio   = { 0x56A868B3, 0x0AD4, 0x11CE, { 0xB0, 0x3A, 0x00, 0x20, 0xAF, 0x0B, 0xA7, 0x70 } };
static const GUID IID_IMediaSeeking = { 0x36B73880, 0xC2C8, 0x11CF, { 0x8B, 0x46, 0x00, 0x80, 0x5F, 0x6C, 0xEF, 0x60 } };
#define VT(o, i) ((*(void ***)(o))[i])
typedef LONG (*com_qi)(void *, const GUID *, void **);
typedef LONG (*com_0)(void *);
typedef LONG (*com_l)(void *, LONG);
typedef LONG (*com_ll)(void *, U64 *);
typedef LONG (*gb_renderfile)(void *, const WCHAR *, const WCHAR *);
typedef LONG (*me_getevent)(void *, LONG *, LONG *, LONG *, LONG);
typedef LONG (*me_free)(void *, LONG, LONG, LONG);
typedef LONG (*ms_setpos)(void *, U64 *, DWORD, U64 *, DWORD);
static void *g_gb, *g_mc, *g_me, *g_ms, *g_ba;          /* graph and its interfaces, NULL when stopped */
static int g_cur = -1, g_mplaying, g_mscroll, g_com_ok;
static int g_order[MAXSONG], g_opos;                    /* play order (shuffled or not) and where we are in it */
static DWORD g_rand = 12345;
static void com_release(void **o) { if (*o) { ((com_0)VT(*o, 2))(*o); *o = NULL; } }
static void music_stop(void) {
    if (g_mc) ((com_0)VT(g_mc, 9))(g_mc);              /* IMediaControl::Stop */
    com_release(&g_ba); com_release(&g_ms); com_release(&g_me); com_release(&g_mc); com_release(&g_gb);
    g_mplaying = 0;
}
static void song_name(WCHAR *o, int i, int n) {         /* file name without folder and extension */
    int k;
    wcpy(o, wbase(g_songs[i].path), n);
    k = wlen(o);
    if (k > 4 && o[k - 4] == '.') o[k - 4] = 0;
}
static void song_folder(WCHAR *o, int i, int n) {
    wcpy(o, g_songs[i].path, n);
    path_parent(o);
    wcpy(o, wbase(o), n);
}
static void music_volume(void) {                        /* 0..10 -> -40 dB..0 dB, 0 = silent (1/100 dB) */
    if (g_ba) ((com_l)VT(g_ba, 7))(g_ba, g_mvol ? (g_mvol - 10) * 400 : -10000);
}
static void make_order(int first) {
    int i;
    for (i = 0; i < g_nsong; i++) g_order[i] = i;
    if (g_shuffle)
        for (i = g_nsong - 1; i > 0; i--) {
            int j; g_rand = g_rand * 1103515245u + 12345u; j = (int)((g_rand >> 8) % (DWORD)(i + 1));
            { int t = g_order[i]; g_order[i] = g_order[j]; g_order[j] = t; }
        }
    if (!g_shuffle) { g_opos = first >= 0 && first < g_nsong ? first : 0; return; }   /* in order: carry on from the song picked */
    g_opos = 0;
    for (i = 0; i < g_nsong; i++) if (g_order[i] == first) { int t = g_order[0]; g_order[0] = g_order[i]; g_order[i] = t; break; }
}
static int music_play(int i) {
    WCHAR t[MAXP + 60];
    LONG hr;
    music_stop();
    if (i < 0 || i >= g_nsong) return 0;
    g_cur = i;
    if (!g_com_ok) {
        if (p_CoInitializeEx) p_CoInitializeEx(NULL, 0);
        g_com_ok = 1;
    }
    if (!p_CoCreateInstance || (hr = p_CoCreateInstance(&CLSID_FilterGraph, NULL, 1, &IID_IGraphBuilder, &g_gb)) != 0 || !g_gb) {
        g_gb = NULL;
        say(L"This unit has no DirectShow player (quartz.dll): can't play music files.");
        return 0;
    }
    hr = ((gb_renderfile)VT(g_gb, 13))(g_gb, g_songs[i].path, NULL);
    if (hr < 0) {
        __imp_wsprintfW(t, L"Can't play %s (error %x)", wbase(g_songs[i].path), (DWORD)hr);
        say(t);
        music_stop();
        return 0;
    }
    ((com_qi)VT(g_gb, 0))(g_gb, &IID_IMediaControl, &g_mc);
    ((com_qi)VT(g_gb, 0))(g_gb, &IID_IMediaEvent, &g_me);
    ((com_qi)VT(g_gb, 0))(g_gb, &IID_IMediaSeeking, &g_ms);
    ((com_qi)VT(g_gb, 0))(g_gb, &IID_IBasicAudio, &g_ba);
    music_volume();
    if (!g_mc || ((com_0)VT(g_mc, 7))(g_mc) < 0) { say(L"The player did not start."); music_stop(); return 0; }
    g_mplaying = 1;
    if (i < g_mscroll || i >= g_mscroll + 5) g_mscroll = i > 1 ? i - 1 : 0;   /* keep the playing song in view */
    LOG(LV_OK, L"Music: %s", g_songs[i].path);
    return 1;
}
static void music_step(int dir) {                       /* next / previous in the play order; skips files that fail */
    int tries;
    if (!g_nsong) return;
    for (tries = 0; tries < 8 && tries < g_nsong; tries++) {
        g_opos = (g_opos + dir + g_nsong) % g_nsong;
        if (music_play(g_order[g_opos])) return;
    }
}
static void music_toggle(void) {
    if (g_mc && g_mplaying) { ((com_0)VT(g_mc, 8))(g_mc); g_mplaying = 0; }          /* Pause */
    else if (g_mc) { if (((com_0)VT(g_mc, 7))(g_mc) >= 0) g_mplaying = 1; }         /* Run */
    else if (g_nsong) { if (g_cur < 0) make_order(g_shuffle ? (int)(__imp_GetTickCount() % (DWORD)g_nsong) : 0); music_play(g_order[g_opos]); }
}
static DWORD ll_secs(U64 t) { return (DWORD)(t >> 7) / 78125u; }   /* 100 ns units -> s (10^7 = 2^7 * 78125) */
static int music_pos(DWORD *pos, DWORD *dur) {
    U64 a = 0, b = 0;
    *pos = *dur = 0;
    if (!g_ms) return 0;
    if (((com_ll)VT(g_ms, 12))(g_ms, &a) < 0 || ((com_ll)VT(g_ms, 10))(g_ms, &b) < 0) return 0;
    *pos = ll_secs(a); *dur = ll_secs(b);
    return 1;
}
static void music_seek(DWORD secs) {
    U64 t = (U64)secs * 10000000u;
    if (g_ms) ((ms_setpos)VT(g_ms, 14))(g_ms, &t, 1 /* AM_SEEKING_AbsolutePositioning */, NULL, 0);
}
static int music_tick(void) {                           /* 100 ms timer: next song at the end; returns 1 to redraw */
    LONG code, p1, p2;
    int done = 0;
    if (!g_me) return 0;
    while (((me_getevent)VT(g_me, 8))(g_me, &code, &p1, &p2, 0) == 0) {
        ((me_free)VT(g_me, 12))(g_me, code, p1, p2);
        if (code == 1 /* EC_COMPLETE */ || code == 3 /* EC_ERRORABORT */) done = 1;
    }
    if (done) {
        if (g_repeat == 2 && g_cur >= 0) music_play(g_cur);
        else if (g_repeat == 0 && g_opos >= g_nsong - 1) { music_stop(); g_mplaying = 0; }
        else music_step(1);
        return 1;
    }
    if (g_mplaying) {                                   /* redraw when the shown second changes */
        static DWORD last = 0xFFFFFFFF;
        DWORD pos, dur;
        music_pos(&pos, &dur);
        if (pos != last) { last = pos; return 1; }
    }
    return 0;
}
static void fmt_secs(WCHAR *o, DWORD s) { __imp_wsprintfW(o, L"%u:%02u", s / 60, s % 60); }
