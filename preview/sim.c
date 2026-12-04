/*
 * sim.c - browser preview of CE Probe.
 *
 * Compiles the unmodified CE Probe sources (apps/ceprobe/) to WebAssembly. Every Windows CE
 * function the app imports is routed to the JS host (preview/host.js), which simulates the
 * screen (GDI on a canvas), files, registry, processes and windows of the head unit.
 * A few functions are implemented here in C: wsprintfW (varargs), the message loop glue,
 * threads (run on a JS timer), runtime API lookup and a tiny COM imaging factory.
 *
 * Build: python3 tools/build_preview.py  (or: make preview)
 */

/* the device build puts entry() in .text.entry; wasm has no such section */
#define section(x) annotate(x)
#ifdef APP_HOME                                         /* the Home launcher instead of CE Probe */
#include "../home/home.c"
#else
#include "base.h"
#include "info.c"
#include "jobs.c"
#include "ui.c"
#endif
#undef section

#define EXPORT(name) __attribute__((export_name(#name)))
#define JS(name) __attribute__((import_module("ce"), import_name(#name)))

/* ---------------- static COREDLL imports -> JS host ---------------- */
#define IMP(ret, name, args) extern ret js_##name args JS(name);
#include "imports.h"
#undef IMP
#define IMP(ret, name, args) ret (*__imp_##name) args = js_##name;
#include "imports.h"
#undef IMP

/* ---------------- runtime (optional) APIs -> JS host, if the host has them ---------------- */
#define X(dll, ret, name, args) extern ret jsd_##name args JS(name);
DYNLIST
#undef X
extern int js_has_api(const WCHAR *name) JS(has_api);
extern void js_start_thread(int fn, int arg) JS(start_thread);
extern int js_img_open(const WCHAR *path) JS(img_open);
extern int js_img_size(int id, DWORD *w, DWORD *h) JS(img_size);
extern int js_img_draw(int id, HANDLE dc, const RECT *dst) JS(img_draw);
extern void js_img_close(int id) JS(img_close);

/* tiny COM imaging factory (imaging.dll on the device): factory vtbl[4] = CreateImageFromFile,
   image vtbl[2] = Release, [4] = GetImageInfo, [6] = Draw - the slots ui.c uses */
typedef struct { void **vtbl; int id; } SimObj;
static LONG com_nop(void *self) { (void)self; return 0; }
static LONG fac_open(SimObj *self, const WCHAR *path, void **out);
static DWORD img_release(SimObj *self) { js_img_close(self->id); self->id = 0; return 0; }
static LONG img_info(SimObj *self, DWORD *info) {
    DWORD w = 0, h = 0;
    if (!js_img_size(self->id, &w, &h)) return -1;
    info[5] = w; info[6] = h;
    return 0;
}
static LONG img_draw(SimObj *self, HANDLE dc, const RECT *dst, const RECT *src) { (void)src; return js_img_draw(self->id, dc, dst) ? 0 : -1; }
static void *g_fac_vtbl[8] = { (void *)com_nop, (void *)com_nop, (void *)com_nop, (void *)com_nop, (void *)fac_open, (void *)com_nop, (void *)com_nop, (void *)com_nop };
static void *g_img_vtbl[8] = { (void *)com_nop, (void *)com_nop, (void *)img_release, (void *)com_nop, (void *)img_info, (void *)com_nop, (void *)img_draw, (void *)com_nop };
static SimObj g_sim_fac = { g_fac_vtbl, 0 };
static SimObj g_sim_img[8];
static LONG fac_open(SimObj *self, const WCHAR *path, void **out) {
    int id = js_img_open(path), i;
    (void)self;
    *out = NULL;
    if (!id) return -1;
    for (i = 0; i < 8 && g_sim_img[i].id; i++) ;
    if (i == 8) i = 0;
    g_sim_img[i].vtbl = g_img_vtbl; g_sim_img[i].id = id;
    *out = &g_sim_img[i];
    return 0;
}
static LONG sim_CoInitializeEx(void *a, DWORD b) { (void)a; (void)b; return 0; }
static LONG sim_CoCreateInstance(const void *a, void *b, DWORD c, const void *d, void **out) { (void)a; (void)b; (void)c; (void)d; *out = &g_sim_fac; return 0; }

static HANDLE sim_LoadLibraryW(const WCHAR *n) { (void)n; return (HANDLE)0x40000; }
static void *sim_GetProcAddressW(HANDLE h, const WCHAR *name) {
    (void)h;
    if (wieq(name, L"CoInitializeEx")) return (void *)sim_CoInitializeEx;
    if (wieq(name, L"CoCreateInstance")) return (void *)sim_CoCreateInstance;
    if (!js_has_api(name)) return NULL;
#define X(dll, ret, nm, args) if (wieq(name, WIDEN(#nm))) return (void *)jsd_##nm;
    DYNLIST
#undef X
    return NULL;
}

/* ---------------- wsprintfW: %s %c %d %u %x %X with 0 / - flags and width ---------------- */
static int sim_wsprintfW(WCHAR *o, const WCHAR *f, ...) {
    __builtin_va_list ap;
    int n = 0;
    __builtin_va_start(ap, f);
    for (; *f; f++) {
        int zero = 0, left = 0, width = 0, len = 0, i;
        WCHAR tmp[40];
        if (*f != '%') { o[n++] = *f; continue; }
        f++;
        for (; *f == '0' || *f == '-'; f++) { if (*f == '0') zero = 1; else left = 1; }
        while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
        if (*f == 'l' || *f == 'h') f++;
        if (*f == '%') { o[n++] = '%'; continue; }
        if (*f == 's') {
            const WCHAR *s = __builtin_va_arg(ap, const WCHAR *);
            if (!s) s = L"(null)";
            len = wlen(s);
            if (!left) for (i = len; i < width; i++) o[n++] = ' ';
            while (*s) o[n++] = *s++;
            if (left) for (i = len; i < width; i++) o[n++] = ' ';
            continue;
        }
        if (*f == 'c') { o[n++] = (WCHAR)__builtin_va_arg(ap, int); continue; }
        {
            unsigned v = __builtin_va_arg(ap, unsigned), base = (*f == 'x' || *f == 'X') ? 16 : 10;
            int neg = (*f == 'd' || *f == 'i') && (int)v < 0;
            const char *dig = *f == 'x' ? "0123456789abcdef" : "0123456789ABCDEF";
            if (!*f) break;
            if (neg) v = 0u - v;
            do { tmp[len++] = (WCHAR)dig[v % base]; v /= base; } while (v);
            if (neg && zero) o[n++] = '-';
            if (!left) for (i = len + neg; i < width; i++) o[n++] = zero ? '0' : ' ';
            if (neg && !zero) o[n++] = '-';
            while (len) o[n++] = tmp[--len];
            if (left) for (i = n; i < width; i++) o[n++] = ' ';
        }
    }
    o[n] = 0;
    __builtin_va_end(ap);
    return n;
}

/* ---------------- threads, critical sections, window class, message loop ---------------- */
static void sim_cs(void *p) { (void)p; }
static HANDLE sim_CreateThread(void *a, DWORD b, DWORD (*fn)(void *), void *arg, DWORD e, DWORD *f) {
    (void)a; (void)b; (void)e; (void)f;
    js_start_thread((int)fn, (int)arg);        /* runs fn(arg) on a JS timer, after this call returns */
    return (HANDLE)0x7000;
}
static WNDPROC g_sim_proc;
static unsigned short sim_RegisterClassW(const WNDCLASSW *wc) { g_sim_proc = wc->lpfnWndProc; return 1; }
static BOOL sim_GetMessageW(MSG *m, HANDLE h, UINT a, UINT b) { (void)m; (void)h; (void)a; (void)b; return 0; }
static LRESULT sim_DefWindowProcW(HANDLE h, UINT m, WPARAM w, LPARAM l) { (void)h; (void)m; (void)w; (void)l; return 0; }

/* ---------------- exports used by the JS host ---------------- */
EXPORT(sim_start) int sim_start(void) {
    WCHAR p[MAXP];
    __imp_wsprintfW = sim_wsprintfW;
    __imp_InitializeCriticalSection = __imp_EnterCriticalSection = __imp_LeaveCriticalSection = sim_cs;
    __imp_CreateThread = sim_CreateThread;
    __imp_RegisterClassW = sim_RegisterClassW;
    __imp_GetMessageW = sim_GetMessageW;
    __imp_DefWindowProcW = sim_DefWindowProcW;
    __imp_LoadLibraryW = sim_LoadLibraryW;
    __imp_GetProcAddressW = sim_GetProcAddressW;
    /* entry() sets everything up, creates the window, then leaves at once because GetMessageW
       returns 0; from here on the browser's event loop delivers messages through sim_msg(). */
    if (entry((HANDLE)0x10000, NULL, L"", 5) != 0 || !g_hwnd) return 0;
    path_join(p, g_outdir, L"log.txt");                /* entry() closed the log on the way out */
    g_logf = fopen_w(p, 1);
    return 1;
}
EXPORT(sim_msg) int sim_msg(UINT msg, WPARAM wp, LPARAM lp) {
    if (!g_sim_proc || !g_hwnd) return 0;
    return (int)g_sim_proc(g_hwnd, msg, wp, lp);
}
EXPORT(sim_thread) void sim_thread(int fn, int arg) { ((DWORD (*)(void *))fn)((void *)arg); }
EXPORT(sim_running) int sim_running(void) { return g_hwnd != NULL; }
EXPORT(sim_job_running) int sim_job_running(void) { return g_job_running; }

static BYTE g_sim_heap[2 * 1024 * 1024];                /* DIB sections (screenshots): one at a time */
EXPORT(sim_dib_mem) void *sim_dib_mem(void) { return g_sim_heap; }
EXPORT(sim_dib_cap) int sim_dib_cap(void) { return (int)sizeof g_sim_heap; }
