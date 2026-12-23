/* base.h - types, tiny runtime, runtime-resolved APIs, strings, files, log, list model */

typedef unsigned short WCHAR;
typedef unsigned short WORD;
typedef unsigned char  BYTE;
typedef unsigned int   DWORD;
typedef unsigned int   UINT;
typedef int            BOOL;
typedef void          *HANDLE;
typedef long           LONG;
typedef UINT           WPARAM;
typedef LONG           LPARAM;
typedef LONG           LRESULT;
typedef unsigned long long U64;
#define NULL ((void *)0)
#define INVALID_HANDLE ((HANDLE)-1)
#define MAXP 260

typedef struct { LONG left, top, right, bottom; } RECT;
typedef struct { HANDLE hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; LONG x, y; } MSG;
typedef struct { HANDLE hdc; BOOL fErase; RECT rcPaint; BOOL fRestore; BOOL fIncUpdate; BYTE reserved[64]; } PAINTSTRUCT;
typedef LRESULT (*WNDPROC)(HANDLE, UINT, WPARAM, LPARAM);
typedef struct { UINT style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HANDLE hInstance, hIcon, hCursor, hbrBackground; const WCHAR *lpszMenuName, *lpszClassName; } WNDCLASSW;
typedef struct { DWORD size, major, minor, build, platform; WCHAR csd[128]; } OSVERSIONINFOW;
typedef struct { DWORD length, load, totalPhys, availPhys, totalPage, availPage, totalVirt, availVirt; } MEMORYSTATUS;
typedef struct { DWORD attr; DWORD ft[6]; DWORD sizeHigh, sizeLow, oid; WCHAR name[260]; } WIN32_FIND_DATAW; /* CE layout */
typedef struct { LONG height, width, esc, orient, weight; BYTE italic, underline, strike, charset, outPrec, clipPrec, quality, pitch; WCHAR face[32]; } LOGFONTW;
typedef struct { HANDLE hProcess, hThread; DWORD pid, tid; } PROCESS_INFORMATION;
typedef struct { WORD year, month, dow, day, hour, minute, second, ms; } SYSTEMTIME;

#define IMP(ret, name, args) extern ret (*__imp_##name) args;
#include "imports.h"
#undef IMP

/* ---------------- tiny runtime (no C library on the device) ---------------- */
void *memset(void *d, int c, unsigned n) { BYTE *p = d; while (n--) *p++ = (BYTE)c; return d; }
void *memcpy(void *d, const void *s, unsigned n) { BYTE *p = d; const BYTE *q = s; while (n--) *p++ = *q++; return d; }
void *memmove(void *d, const void *s, unsigned n) {
    BYTE *p = d; const BYTE *q = s;
    if (p < q) while (n--) *p++ = *q++;
    else { p += n; q += n; while (n--) *--p = *--q; }
    return d;
}
void __aeabi_memset(void *d, unsigned n, int c) { memset(d, c, n); }
void __aeabi_memset4(void *d, unsigned n, int c) { memset(d, c, n); }
void __aeabi_memclr(void *d, unsigned n) { memset(d, 0, n); }
void __aeabi_memclr4(void *d, unsigned n) { memset(d, 0, n); }
void __aeabi_memcpy(void *d, const void *s, unsigned n) { memcpy(d, s, n); }
void __aeabi_memcpy4(void *d, const void *s, unsigned n) { memcpy(d, s, n); }
void __aeabi_memmove(void *d, const void *s, unsigned n) { memmove(d, s, n); }
void __aeabi_memmove4(void *d, const void *s, unsigned n) { memmove(d, s, n); }

static unsigned udiv32(unsigned n, unsigned d, unsigned *rem) {
    unsigned q = 0, bit = 1;
    if (!d) { if (rem) *rem = n; return 0xFFFFFFFFu; }
    while (d < n && !(d & 0x80000000u)) { d <<= 1; bit <<= 1; }
    while (bit) { if (n >= d) { n -= d; q |= bit; } d >>= 1; bit >>= 1; }
    if (rem) *rem = n;
    return q;
}
unsigned __aeabi_uidiv(unsigned n, unsigned d) { return udiv32(n, d, 0); }
U64 __aeabi_uidivmod(unsigned n, unsigned d) { unsigned r, q = udiv32(n, d, &r); return (U64)q | ((U64)r << 32); }
int __aeabi_idiv(int n, int d) {
    unsigned q = udiv32(n < 0 ? 0u - (unsigned)n : (unsigned)n, d < 0 ? 0u - (unsigned)d : (unsigned)d, 0);
    return ((n < 0) ^ (d < 0)) ? -(int)q : (int)q;
}
U64 __aeabi_idivmod(int n, int d) {
    unsigned r, q = udiv32(n < 0 ? 0u - (unsigned)n : (unsigned)n, d < 0 ? 0u - (unsigned)d : (unsigned)d, &r);
    int qi = ((n < 0) ^ (d < 0)) ? -(int)q : (int)q, ri = n < 0 ? -(int)r : (int)r;
    return (U64)(unsigned)qi | ((U64)(unsigned)ri << 32);
}

/* ---------------- runtime-resolved (optional) APIs ---------------- */
#define DLL_CORE 0
#define DLL_TOOLHELP 1
#define DLL_OLE 2
#define DYNLIST \
 X(DLL_CORE, BOOL, KernelIoControl, (DWORD, void *, DWORD, void *, DWORD, DWORD *)) \
 X(DLL_CORE, HANDLE, OpenProcess, (DWORD, BOOL, DWORD)) \
 X(DLL_CORE, BOOL, TerminateProcess, (HANDLE, DWORD)) \
 X(DLL_CORE, BOOL, ReadProcessMemory, (HANDLE, const void *, void *, DWORD, DWORD *)) \
 X(DLL_CORE, BOOL, WriteProcessMemory, (HANDLE, void *, const void *, DWORD, DWORD *)) \
 X(DLL_CORE, HANDLE, CreateMutexW, (void *, BOOL, const WCHAR *)) \
 X(DLL_CORE, void, SetLastError, (DWORD)) \
 X(DLL_CORE, LONG, RegFlushKey, (HANDLE)) \
 X(DLL_CORE, DWORD, WaitForSingleObject, (HANDLE, DWORD)) \
 X(DLL_CORE, BOOL, ReleaseMutex, (HANDLE)) \
 X(DLL_CORE, BOOL, SystemParametersInfoW, (UINT, UINT, void *, UINT)) \
 X(DLL_CORE, void, GetSystemInfo, (void *)) \
 X(DLL_CORE, DWORD, GetSystemPowerStatusEx2, (void *, DWORD, BOOL)) \
 X(DLL_CORE, BOOL, GetDiskFreeSpaceExW, (const WCHAR *, U64 *, U64 *, U64 *)) \
 X(DLL_CORE, int, GetDeviceCaps, (HANDLE, int)) \
 X(DLL_CORE, HANDLE, GetDC, (HANDLE)) \
 X(DLL_CORE, int, ReleaseDC, (HANDLE, HANDLE)) \
 X(DLL_CORE, HANDLE, CreateDIBSection, (HANDLE, const void *, UINT, void **, HANDLE, DWORD)) \
 X(DLL_CORE, BOOL, StretchBlt, (HANDLE, int, int, int, int, HANDLE, int, int, int, int, DWORD)) \
 X(DLL_CORE, int, GetObjectW, (HANDLE, int, void *)) \
 X(DLL_CORE, HANDLE, SHLoadDIBitmap, (const WCHAR *)) \
 X(DLL_CORE, HANDLE, GetDesktopWindow, (void)) \
 X(DLL_CORE, HANDLE, GetWindow, (HANDLE, UINT)) \
 X(DLL_CORE, BOOL, EnumWindows, (BOOL (*)(HANDLE, LPARAM), LPARAM)) \
 X(DLL_CORE, int, GetClassNameW, (HANDLE, WCHAR *, int)) \
 X(DLL_CORE, int, GetWindowTextW, (HANDLE, WCHAR *, int)) \
 X(DLL_CORE, BOOL, GetWindowRect, (HANDLE, RECT *)) \
 X(DLL_CORE, BOOL, IsWindowVisible, (HANDLE)) \
 X(DLL_CORE, BOOL, PostMessageW, (HANDLE, UINT, WPARAM, LPARAM)) \
 X(DLL_CORE, UINT, RegisterWindowMessageW, (const WCHAR *)) \
 X(DLL_CORE, HANDLE, CreateFileMappingW, (HANDLE, void *, DWORD, DWORD, DWORD, const WCHAR *)) \
 X(DLL_CORE, void *, MapViewOfFile, (HANDLE, DWORD, DWORD, DWORD, DWORD)) \
 X(DLL_CORE, BOOL, UnmapViewOfFile, (const void *)) \
 X(DLL_CORE, BOOL, SetFileAttributesW, (const WCHAR *, DWORD)) \
 X(DLL_CORE, BOOL, FlushFileBuffers, (HANDLE)) \
 X(DLL_CORE, DWORD, GetWindowThreadProcessId, (HANDLE, DWORD *)) \
 X(DLL_CORE, LONG, GetWindowLongW, (HANDLE, int)) \
 X(DLL_CORE, HANDLE, GetForegroundWindow, (void)) \
 X(DLL_CORE, BOOL, SetWindowPos, (HANDLE, HANDLE, int, int, int, int, UINT)) \
 X(DLL_CORE, UINT, waveOutGetNumDevs, (void)) \
 X(DLL_CORE, UINT, waveOutGetDevCapsW, (UINT, void *, UINT)) \
 X(DLL_CORE, UINT, waveOutOpen, (HANDLE *, UINT, const void *, DWORD, DWORD, DWORD)) \
 X(DLL_CORE, UINT, waveOutPrepareHeader, (HANDLE, void *, UINT)) \
 X(DLL_CORE, UINT, waveOutWrite, (HANDLE, void *, UINT)) \
 X(DLL_CORE, UINT, waveOutUnprepareHeader, (HANDLE, void *, UINT)) \
 X(DLL_CORE, UINT, waveOutReset, (HANDLE)) \
 X(DLL_CORE, UINT, waveOutClose, (HANDLE)) \
 X(DLL_CORE, UINT, waveInGetNumDevs, (void)) \
 X(DLL_CORE, UINT, waveInGetDevCapsW, (UINT, void *, UINT)) \
 X(DLL_CORE, UINT, waveInOpen, (HANDLE *, UINT, const void *, DWORD, DWORD, DWORD)) \
 X(DLL_CORE, UINT, waveInPrepareHeader, (HANDLE, void *, UINT)) \
 X(DLL_CORE, UINT, waveInAddBuffer, (HANDLE, void *, UINT)) \
 X(DLL_CORE, UINT, waveInStart, (HANDLE)) \
 X(DLL_CORE, UINT, waveInReset, (HANDLE)) \
 X(DLL_CORE, UINT, waveInUnprepareHeader, (HANDLE, void *, UINT)) \
 X(DLL_CORE, UINT, waveInClose, (HANDLE)) \
 X(DLL_CORE, BOOL, GetCommState, (HANDLE, void *)) \
 X(DLL_CORE, BOOL, SetCommTimeouts, (HANDLE, void *)) \
 X(DLL_CORE, BOOL, SetCommState, (HANDLE, void *)) \
 X(DLL_CORE, BOOL, FreeLibrary, (HANDLE)) \
 X(DLL_CORE, HANDLE, LoadLibraryExW, (const WCHAR *, HANDLE, DWORD)) \
 X(DLL_CORE, HANDLE, FindResourceW, (HANDLE, const WCHAR *, const WCHAR *)) \
 X(DLL_CORE, HANDLE, LoadResource, (HANDLE, HANDLE)) \
 X(DLL_CORE, DWORD, SizeofResource, (HANDLE, HANDLE)) \
 X(DLL_CORE, WORD, GetSystemDefaultLangID, (void)) \
 X(DLL_CORE, BOOL, FileTimeToSystemTime, (const DWORD *, SYSTEMTIME *)) \
 X(DLL_TOOLHELP, HANDLE, CreateToolhelp32Snapshot, (DWORD, DWORD)) \
 X(DLL_TOOLHELP, BOOL, CloseToolhelp32Snapshot, (HANDLE)) \
 X(DLL_TOOLHELP, BOOL, Process32First, (HANDLE, void *)) \
 X(DLL_TOOLHELP, BOOL, Process32Next, (HANDLE, void *)) \
 X(DLL_TOOLHELP, BOOL, Module32First, (HANDLE, void *)) \
 X(DLL_TOOLHELP, BOOL, Module32Next, (HANDLE, void *)) \
 X(DLL_OLE, LONG, CoInitializeEx, (void *, DWORD)) \
 X(DLL_OLE, LONG, CoCreateInstance, (const void *, void *, DWORD, const void *, void **))

#define X(dll, ret, name, args) static ret (*p_##name) args;
DYNLIST
#undef X
#define WIDEN2(x) L##x
#define WIDEN(x) WIDEN2(x)
typedef struct { int dll; const WCHAR *name; void **slot; } DynEntry;
static const DynEntry g_dyn[] = {
#define X(dll, ret, name, args) { dll, WIDEN(#name), (void **)&p_##name },
DYNLIST
#undef X
};
#define NDYN ((int)(sizeof g_dyn / sizeof g_dyn[0]))

static void resolve_apis(void) {
    static const WCHAR *dlls[3] = { L"coredll.dll", L"toolhelp.dll", L"ole32.dll" };
    HANDLE h[3];
    WCHAR alt[64];
    int i, j;
    for (i = 0; i < 3; i++) h[i] = __imp_LoadLibraryW(dlls[i]);
    for (i = 0; i < NDYN; i++) {
        void *f = NULL;
        if (h[g_dyn[i].dll]) f = __imp_GetProcAddressW(h[g_dyn[i].dll], g_dyn[i].name);
        if (!f && h[0]) f = __imp_GetProcAddressW(h[0], g_dyn[i].name);      /* some builds keep it in coredll */
        if (!f) {                                                            /* desktop-style W suffix */
            for (j = 0; g_dyn[i].name[j] && j < 60; j++) alt[j] = g_dyn[i].name[j];
            alt[j++] = 'W'; alt[j] = 0;
            if (h[g_dyn[i].dll]) f = __imp_GetProcAddressW(h[g_dyn[i].dll], alt);
            if (!f && h[0]) f = __imp_GetProcAddressW(h[0], alt);
        }
        *g_dyn[i].slot = f;
    }
}

/* ---------------- strings ---------------- */
static int wlen(const WCHAR *s) { int n = 0; while (s[n]) n++; return n; }
static void wcpy(WCHAR *d, const WCHAR *s, int max) { int i = 0; while (s[i] && i < max - 1) { d[i] = s[i]; i++; } d[i] = 0; }
static void wcat(WCHAR *d, const WCHAR *s, int max) { int n = wlen(d); wcpy(d + n, s, max - n); }
/* The system touch calibration: HKLM\HARDWARE\DEVICEMAP\TOUCH, CalibrationData (the standard CE value, a string of
   numbers). The car's Setup > Common > Calibration (the OS tool) changes it for the session; after ignition off it is
   back to the old one (owner, Dec 23). Returns a signature (1..0x7FFFFFFF; 0 none / not readable), txt its text. Read only. */
static int touch_sys(WCHAR *txt, int max) {
    HANDLE k;
    DWORD ty = 0, n = 0;
    WCHAR v[160];
    int i, h = 0;
    if (txt && max > 0) txt[0] = 0;
    if (__imp_RegOpenKeyExW((HANDLE)0x80000002u, L"HARDWARE\\DEVICEMAP\\TOUCH", 0, 0, &k)) return 0;
    n = sizeof v - sizeof(WCHAR);
    if (!__imp_RegQueryValueExW(k, L"CalibrationData", NULL, &ty, v, &n) && (ty == 1 || ty == 2)) {
        n /= sizeof(WCHAR);
        v[n < 159 ? n : 159] = 0;
        for (i = 0; v[i]; i++) h = (int)(((unsigned)h * 31u + v[i]) & 0x7FFFFFFFu);
        if (!h) h = 1;
        if (txt) wcpy(txt, v, max);
    }
    __imp_RegCloseKey(k);
    return h;
}
static WCHAR wlow(WCHAR c) { return (c >= 'A' && c <= 'Z') ? (WCHAR)(c + 32) : c; }
static int wicmp(const WCHAR *a, const WCHAR *b) {
    for (;; a++, b++) { WCHAR x = wlow(*a), y = wlow(*b); if (x != y || !x) return (int)x - (int)y; }
}
static int wieq(const WCHAR *a, const WCHAR *b) { return wicmp(a, b) == 0; }
static int wstarts_i(const WCHAR *s, const WCHAR *p) { while (*p) { if (wlow(*s) != wlow(*p)) return 0; s++; p++; } return 1; }
static int whas_i(const WCHAR *s, const WCHAR *p) { for (; *s; s++) if (wstarts_i(s, p)) return 1; return 0; }
static const WCHAR *wext(const WCHAR *path) {        /* extension without dot, or "" */
    const WCHAR *e = 0;
    for (; *path; path++) { if (*path == '.') e = path + 1; else if (*path == '\\') e = 0; }
    return e ? e : L"";
}
static const WCHAR *wbase(const WCHAR *path) { const WCHAR *b = path; for (; *path; path++) if (*path == '\\') b = path + 1; return b; }
static int ext_in(const WCHAR *path, const WCHAR *const *list) {
    const WCHAR *e = wext(path);
    int i;
    for (i = 0; list[i]; i++) if (wieq(e, list[i])) return 1;
    return 0;
}
static void path_join(WCHAR *d, const WCHAR *dir, const WCHAR *name) {
    wcpy(d, dir, MAXP);
    if (!d[0] || d[wlen(d) - 1] != '\\') wcat(d, L"\\", MAXP);
    wcat(d, name, MAXP);
}
static void path_parent(WCHAR *p) {                   /* "\a\b" -> "\a", "\a" -> "\" */
    int i = wlen(p);
    while (i > 0 && p[i - 1] != '\\') i--;
    if (i <= 1) { p[0] = '\\'; p[1] = 0; } else p[i - 1] = 0;
}
static void fmt_size(WCHAR *o, DWORD bytes) {
    if (bytes < 1024) __imp_wsprintfW(o, L"%u B", bytes);
    else if (bytes < 1024 * 1024) __imp_wsprintfW(o, L"%u KB", (bytes + 512) >> 10);
    else __imp_wsprintfW(o, L"%u.%u MB", bytes >> 20, ((bytes & 0xFFFFF) * 10) >> 20);
}

/* ---------------- files ---------------- */
#define GENERIC_READ  0x80000000u
#define GENERIC_WRITE 0x40000000u
static HANDLE fopen_r(const WCHAR *p) { return __imp_CreateFileW(p, GENERIC_READ, 3 /*share rw*/, NULL, 3 /*OPEN_EXISTING*/, 0, NULL); }
static HANDLE fopen_w(const WCHAR *p, int append) {
    HANDLE h = __imp_CreateFileW(p, GENERIC_WRITE, 1, NULL, append ? 4 /*OPEN_ALWAYS*/ : 2 /*CREATE_ALWAYS*/, 0, NULL);
    if (h != INVALID_HANDLE && append) __imp_SetFilePointer(h, 0, NULL, 2 /*FILE_END*/);
    return h;
}
static int read_at(HANDLE h, DWORD off, void *buf, DWORD n) {
    DWORD got = 0;
    if (__imp_SetFilePointer(h, (LONG)off, NULL, 0) == 0xFFFFFFFFu && __imp_GetLastError()) return 0;
    if (!__imp_ReadFile(h, buf, n, &got, NULL)) return 0;
    return (int)got;
}
/* write UTF-16 text as UTF-8 */
static void fput(HANDLE h, const WCHAR *s) {
    BYTE buf[1024];
    int n = 0;
    DWORD w;
    if (h == INVALID_HANDLE || !h || !s) return;        /* NULL: nothing (the unit faults on address 0) */
    for (; *s; s++) {
        WCHAR c = *s;
        if (n > 1016) { __imp_WriteFile(h, buf, n, &w, NULL); n = 0; }
        if (c < 0x80) buf[n++] = (BYTE)c;
        else if (c < 0x800) { buf[n++] = (BYTE)(0xC0 | (c >> 6)); buf[n++] = (BYTE)(0x80 | (c & 63)); }
        else { buf[n++] = (BYTE)(0xE0 | (c >> 12)); buf[n++] = (BYTE)(0x80 | ((c >> 6) & 63)); buf[n++] = (BYTE)(0x80 | (c & 63)); }
    }
    if (n) __imp_WriteFile(h, buf, n, &w, NULL);
}
static void fputln(HANDLE h, const WCHAR *s) { fput(h, s); fput(h, L"\r\n"); }
static void make_dirs(const WCHAR *path) {            /* create every folder in path */
    WCHAR p[MAXP];
    int i;
    wcpy(p, path, MAXP);
    for (i = 1; p[i]; i++) {
        if (p[i] == '\\') { p[i] = 0; __imp_CreateDirectoryW(p, NULL); p[i] = '\\'; }
    }
    __imp_CreateDirectoryW(p, NULL);
}
static int is_dir(const WCHAR *p) { DWORD a = __imp_GetFileAttributesW(p); return a != 0xFFFFFFFFu && (a & 0x10); }
static int exists(const WCHAR *p) { return __imp_GetFileAttributesW(p) != 0xFFFFFFFFu; }
static void stamp(WCHAR *o) {                          /* 20261203_001700 */
    SYSTEMTIME t;
    __imp_GetLocalTime(&t);
    __imp_wsprintfW(o, L"%04d%02d%02d_%02d%02d%02d", t.year, t.month, t.day, t.hour, t.minute, t.second);
}

/* ---------------- log (ring buffer + log.txt on SD) ---------------- */
#define LV_INFO 0
#define LV_OK 1
#define LV_WARN 2
#define LV_ERR 3
#define LOGN 500
#define LOGW 170
static WCHAR g_log[LOGN][LOGW];
static BYTE g_loglv[LOGN];
static int g_log_head, g_log_count;
static volatile int g_log_dirty;
static DWORD g_cs[16];                                 /* CRITICAL_SECTION (opaque, oversized): log */
static DWORD g_gencs[16];                              /* guards g_emit_list / g_rep while generating */
static HANDLE g_logf = INVALID_HANDLE;
static WCHAR g_outdir[MAXP];                           /* e.g. \SDMMC\CEProbe */
static WCHAR g_outroot[MAXP];                          /* e.g. \SDMMC */

static void logw(int lv, const WCHAR *msg) {
    static const WCHAR *tag[4] = { L"   ", L"OK ", L"WRN", L"ERR" };
    SYSTEMTIME t;
    WCHAR line[760];
    int slot;
    __imp_GetLocalTime(&t);
    __imp_wsprintfW(line, L"%02d:%02d:%02d %s ", t.hour, t.minute, t.second, tag[lv & 3]);
    wcat(line, msg, 760);
    __imp_EnterCriticalSection(g_cs);
    slot = (g_log_head + g_log_count) % LOGN;
    if (g_log_count == LOGN) { g_log_head = (g_log_head + 1) % LOGN; slot = (g_log_head + LOGN - 1) % LOGN; }
    else g_log_count++;
    wcpy(g_log[slot], line, LOGW);
    g_loglv[slot] = (BYTE)lv;
    if (g_logf != INVALID_HANDLE) {                    /* flushed every line: the unit may lose power any time */
        fputln(g_logf, line);
        if (p_FlushFileBuffers) p_FlushFileBuffers(g_logf);
    }
    __imp_LeaveCriticalSection(g_cs);
    g_log_dirty = 1;
}
#define LOG(lv, ...) do { WCHAR _lb[700]; __imp_wsprintfW(_lb, __VA_ARGS__); logw(lv, _lb); } while (0)
#define LOGERR(what) LOG(LV_ERR, L"%s failed (error %u)", what, __imp_GetLastError())
/* The car app draws on the display's OSD layer, above every window. When it takes the foreground over us (MENU key,
   a call, a reverse camera), our window stays topmost underneath, invisible, and keeps getting the taps meant for
   the car screen (seen on the unit, Dec 2026). Returns 1 once when that happens, so the caller hides its window. */
static int car_took_over(HANDLE me, int armed) {    /* armed 0: watch, but don't report (e.g. just shown) */
    static int had;                                    /* we had the foreground at the last check */
    HANDLE fg;
    WCHAR c[16];
    int was = had;
    if (!me || !p_GetForegroundWindow || !p_GetClassNameW || !p_IsWindowVisible || !p_IsWindowVisible(me)) { had = 0; return 0; }
    fg = p_GetForegroundWindow();
    had = fg == me;
    if (!armed || !was || had || !fg) return 0;        /* only the moment the foreground goes from us to the car */
    c[0] = 0;
    return p_GetClassNameW(fg, c, 16) && wieq(c, L"MtkGps");
}

/* ---------------- list model (what the UI shows) + report sink ---------------- */
#define K_TEXT 0
#define K_HEAD 1
#define K_DIM 2
#define K_OK 3
#define K_WARN 4
#define K_ERR 5
#define K_BTN 6
#define K_DIR 7
#define K_FILE 8
#define K_IMG 9
#define K_PROC 10
#define K_DEV 11
#define K_MONO 12
#define K_CAT 13                                       /* I/O summary row: tap for the category's drivers */
typedef struct { const WCHAR *t, *t2; short kind; int data; } Line;
#define MAXL 7000
static Line g_ln[MAXL];
static int g_nl;
static WCHAR g_pool[360000];
static int g_pp;
static int g_scroll, g_sel = -1;

static const WCHAR *pool_add(const WCHAR *s) {
    int n;
    if (!s) return NULL;
    n = wlen(s);
    if (n > 600) n = 600;
    if (g_pp + n + 1 >= (int)(sizeof g_pool / 2)) return L"(out of list memory)";
    memcpy(g_pool + g_pp, s, n * 2);
    g_pool[g_pp + n] = 0;
    g_pp += n + 1;
    return g_pool + g_pp - n - 1;
}
static void list_clear(void) { g_nl = 0; g_pp = 0; g_scroll = 0; g_sel = -1; }
static void add_line(int kind, const WCHAR *t, const WCHAR *t2, int data) {
    if (g_nl >= MAXL) return;
    g_ln[g_nl].t = pool_add(t);
    g_ln[g_nl].t2 = t2 && t2[0] ? pool_add(t2) : NULL;
    g_ln[g_nl].kind = (short)kind;
    g_ln[g_nl].data = data;
    g_nl++;
}

/* emit(): one line of a generated section, to the on-screen list and/or a report file */
static int g_emit_list;
static HANDLE g_rep = INVALID_HANDLE;
static void emit(int kind, const WCHAR *t, const WCHAR *t2, int data) {
    if (g_emit_list) add_line(kind, t, t2, data);
    if (g_rep != INVALID_HANDLE) {
        if (kind == K_HEAD) { fput(g_rep, L"\r\n=== "); fput(g_rep, t); fputln(g_rep, L" ==="); }
        else if (kind == K_BTN) return;
        else {
            fput(g_rep, L"  ");
            fput(g_rep, t);
            if (t2 && t2[0]) { fput(g_rep, L": "); fput(g_rep, t2); }
            fput(g_rep, L"\r\n");
        }
    }
}
#define EM(kind, ...) do { WCHAR _eb[700]; __imp_wsprintfW(_eb, __VA_ARGS__); emit(kind, _eb, NULL, 0); } while (0)
#define KV(key, ...) do { WCHAR _eb[700]; __imp_wsprintfW(_eb, __VA_ARGS__); emit(K_TEXT, key, _eb, 0); } while (0)
#define HEAD(t) emit(K_HEAD, t, NULL, 0)
