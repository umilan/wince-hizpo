/*
 * Host tests for CE Probe: compiles the device code natively (macOS / Linux) with the
 * Windows CE functions replaced by small POSIX-backed stand-ins, then checks the parts
 * that do not need the device: integer division helpers, string/path helpers, image size
 * readers, registry value formatting, text/hex preview, program-file (PE) reader, log ring.
 *
 * Run with:  make test
 * Device paths like \img\a.png map to $CEROOT/img/a.png.
 */
#include "base.h"
#include "info.c"
#include "jobs.c"
#include "stubs.inc"

#include <fcntl.h>
#include <unistd.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
char *strcpy(char *, const char *);
unsigned long strlen(const char *);
char *strchr(const char *, int);
char *strstr(const char *, const char *);

/* ---------------- POSIX-backed stand-ins ---------------- */
static int g_err;
static const char *g_root;
static void native_path(char *o, const WCHAR *w) {
    strcpy(o, g_root);
    o += strlen(o);
    for (; *w; w++) *o++ = *w == '\\' ? '/' : (char)*w;
    *o = 0;
}
static HANDLE h_CreateFileW(const WCHAR *p, DWORD acc, DWORD sh, void *sa, DWORD disp, DWORD fl, HANDLE t) {
    char n[1024];
    int fd;
    native_path(n, p);
    fd = open(n, (acc & GENERIC_WRITE) ? (O_WRONLY | O_CREAT | (disp == 2 ? O_TRUNC : 0)) : O_RDONLY, 0644);
    if (fd < 0) { g_err = 2; return INVALID_HANDLE; }
    return (HANDLE)(long)(fd + 1000);
}
static int fdof(HANDLE h) { return (int)(long)h - 1000; }
static BOOL h_ReadFile(HANDLE h, void *b, DWORD n, DWORD *got, void *o) { long r = read(fdof(h), b, n); if (r < 0) return 0; *got = (DWORD)r; return 1; }
static BOOL h_WriteFile(HANDLE h, const void *b, DWORD n, DWORD *w, void *o) { long r = write(fdof(h), b, n); *w = (DWORD)r; return r >= 0; }
static DWORD h_SetFilePointer(HANDLE h, LONG off, LONG *hi, DWORD m) { g_err = 0; return (DWORD)lseek(fdof(h), off, m == 0 ? SEEK_SET : m == 1 ? SEEK_CUR : SEEK_END); }
static DWORD h_GetFileSize(HANDLE h, DWORD *hi) { off_t c = lseek(fdof(h), 0, SEEK_CUR), e = lseek(fdof(h), 0, SEEK_END); lseek(fdof(h), c, SEEK_SET); return (DWORD)e; }
static BOOL h_CloseHandle(HANDLE h) { return close(fdof(h)) == 0; }
static DWORD h_GetLastError(void) { return g_err; }
static void h_cs(void *p) { (void)p; }
static void h_GetLocalTime(SYSTEMTIME *t) { memset(t, 0, sizeof *t); t->year = 2026; t->month = 12; t->day = 3; }
static HANDLE h_CreateThread(void *a, DWORD b, DWORD (*c)(void *), void *d, DWORD e, DWORD *f) { return 0; }
/* wsprintfW subset used by the app: %s (wide), %d %u %x %X %c with flags/width */
static int h_wsprintfW(WCHAR *o, const WCHAR *f, ...) {
    va_list ap;
    char spec[16], tmp[700];
    int n = 0;
    va_start(ap, f);
    for (; *f; f++) {
        int k = 0;
        if (*f != '%') { o[n++] = *f; continue; }
        spec[k++] = '%';
        f++;
        while (*f && strchr("0123456789-.#", (char)*f)) spec[k++] = (char)*f++;
        if (*f == '%') { o[n++] = '%'; continue; }
        if (*f == 's') { const WCHAR *s = va_arg(ap, const WCHAR *); while (s && *s) o[n++] = *s++; continue; }
        if (*f == 'c') { o[n++] = (WCHAR)va_arg(ap, int); continue; }
        spec[k++] = (char)*f; spec[k] = 0;
        snprintf(tmp, sizeof tmp, spec, va_arg(ap, unsigned));
        for (char *c = tmp; *c; c++) o[n++] = (WCHAR)*c;
    }
    o[n] = 0;
    va_end(ap);
    return n;
}
HANDLE (*__imp_CreateFileW)(const WCHAR *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE) = h_CreateFileW;
BOOL (*__imp_ReadFile)(HANDLE, void *, DWORD, DWORD *, void *) = h_ReadFile;
BOOL (*__imp_WriteFile)(HANDLE, const void *, DWORD, DWORD *, void *) = h_WriteFile;
DWORD (*__imp_SetFilePointer)(HANDLE, LONG, LONG *, DWORD) = h_SetFilePointer;
DWORD (*__imp_GetFileSize)(HANDLE, DWORD *) = h_GetFileSize;
BOOL (*__imp_CloseHandle)(HANDLE) = h_CloseHandle;
DWORD (*__imp_GetLastError)(void) = h_GetLastError;
int (*__imp_wsprintfW)(WCHAR *, const WCHAR *, ...) = h_wsprintfW;
void (*__imp_InitializeCriticalSection)(void *) = h_cs;
void (*__imp_EnterCriticalSection)(void *) = h_cs;
void (*__imp_LeaveCriticalSection)(void *) = h_cs;
void (*__imp_GetLocalTime)(SYSTEMTIME *) = h_GetLocalTime;

/* ---------------- tiny test framework ---------------- */
static int g_checks, g_fails;
static void narrow(char *o, const WCHAR *w, int max) { int i; for (i = 0; w && w[i] && i < max - 1; i++) o[i] = w[i] < 128 ? (char)w[i] : '?'; o[i] = 0; }
#define CHECK(cond, ...) do { g_checks++; if (!(cond)) { g_fails++; printf("FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int weq_a(const WCHAR *w, const char *a) { while (*a) if (*w++ != (BYTE)*a++) return 0; return *w == 0; }
static void W(WCHAR *o, const char *s) { while ((*o++ = (BYTE)*s++)); }
static int list_has(const char *needle) {
    char t[700];
    for (int i = 0; i < g_nl; i++) {
        narrow(t, g_ln[i].t, sizeof t);
        if (strstr(t, needle)) return 1;
    }
    return 0;
}

int main(void) {
    WCHAR p[300], out[800], dir[300], name[40];
    int w, h, i;
    unsigned long bad = 0;
    g_root = getenv("CEROOT");
    if (!g_root) { printf("set CEROOT to the fixture folder\n"); return 2; }

    /* division helpers (the device has no hardware divide) */
    srand(1);
    for (i = 0; i < 1000000; i++) {
        unsigned x = (unsigned)rand() * 2654435761u ^ (unsigned)rand(), y = (i % 3) ? (unsigned)rand() % 1000 + 1 : (unsigned)rand() * 31u + 1;
        U64 qr = __aeabi_uidivmod(x, y);
        int sx = (int)x, sy = (int)(y | 1) * ((i & 1) ? -1 : 1);
        if (__aeabi_uidiv(x, y) != x / y || (unsigned)qr != x / y || (unsigned)(qr >> 32) != x % y) bad++;
        if (sx == (int)0x80000000) continue;
        U64 r = __aeabi_idivmod(sx, sy);
        if (__aeabi_idiv(sx, sy) != sx / sy || (int)(unsigned)r != sx / sy || (int)(unsigned)(r >> 32) != sx % sy) bad++;
    }
    CHECK(bad == 0, "division helpers: %lu mismatches", bad);

    /* strings & paths */
    W(p, "\\SDMMC\\CEProbe\\x.png");
    CHECK(weq_a(wext(p), "png"), "wext");
    CHECK(weq_a(wbase(p), "x.png"), "wbase");
    path_parent(p); CHECK(weq_a(p, "\\SDMMC\\CEProbe"), "parent 1");
    path_parent(p); CHECK(weq_a(p, "\\SDMMC"), "parent 2");
    path_parent(p); CHECK(weq_a(p, "\\"), "parent 3");
    W(dir, "\\"); W(name, "SDMMC"); path_join(p, dir, name); CHECK(weq_a(p, "\\SDMMC"), "join root");
    W(dir, "\\Windows"); W(name, "a.b"); path_join(p, dir, name); CHECK(weq_a(p, "\\Windows\\a.b"), "join");
    W(p, "\\SDMMC"); CHECK(is_removable_name(p), "SDMMC is removable");
    W(p, "\\ResidentFlash"); CHECK(!is_removable_name(p), "ResidentFlash is internal");
    W(p, "\\UI pics\\#1 100%.png"); html_url(out, p);
    CHECK(weq_a(out, "UI%20pics/%231%20100%25.png"), "html_url");

    /* image sizes */
    {
        static const struct { const char *f; int w, h; } im[] = {
            { "a.png", 123, 45 }, { "b.jpg", 640, 480 }, { "c.bmp", 800, 480 }, { "d.gif", 17, 9 }, { "e.ico", 48, 48 }, { "f.bmp", 33, 22 } };
        for (i = 0; i < 6; i++) {
            char t[40];
            sprintf(t, "\\img\\%s", im[i].f);
            W(p, t);
            img_dims(p, &w, &h);
            CHECK(w == im[i].w && h == im[i].h, "%s: got %dx%d", im[i].f, w, h);
        }
    }

    /* registry value formatting */
    {
        BYTE sz[] = { 'A', 0, 'B', 0, 0, 0 }, ms[] = { 'a', 0, 0, 0, 'b', 0, 'c', 0, 0, 0, 0, 0 }, bin[60];
        DWORD dw = 0x1234;
        fmt_reg_value(1, sz, 6, out, 400); CHECK(weq_a(out, "\"AB\""), "REG_SZ");
        fmt_reg_value(4, (BYTE *)&dw, 4, out, 400); CHECK(weq_a(out, "0x00001234 (4660)"), "REG_DWORD");
        fmt_reg_value(7, ms, 12, out, 400); CHECK(weq_a(out, "a | bc"), "REG_MULTI_SZ");
        for (i = 0; i < 60; i++) bin[i] = (BYTE)i;
        fmt_reg_value(3, bin, 60, out, 400); CHECK(wlen(out) > 100 && out[wlen(out) - 1] == '.', "REG_BINARY");
    }

    /* text, hex and program-file previews */
    W(p, "\\t8.ini"); list_clear(); preview_text(p);
    CHECK(g_nl == 3 && list_has("Title=Hello ?ilina"), "UTF-8 text preview (%d lines)", g_nl);
    W(p, "\\t16.txt"); list_clear(); preview_text(p);
    CHECK(g_nl == 2 && list_has("Line one") && g_ln[1].t[0] == 0x010C, "UTF-16 text preview");
    W(p, "\\t8.ini"); list_clear(); preview_hex(p, 0);
    CHECK(g_nl == 3 && list_has("00000000  5B 4D 61 69 6E 5D"), "hex preview");
    W(p, "\\GOCE.exe"); list_clear(); preview_pe(p);
    CHECK(list_has("Machine 0x01C0") && list_has("subsystem 9"), "PE header of our own build");
    CHECK(list_has("COREDLL.dll") && list_has("CreateFileW"), "PE imports of our own build");

    /* log ring buffer wraps correctly */
    for (i = 0; i < LOGN + 20; i++) LOG(LV_INFO, L"line %d", i);
    {
        char t[200];
        narrow(t, g_log[g_log_head], sizeof t);
        CHECK(g_log_count == LOGN && strstr(t, "line 20"), "log ring: count %d, oldest '%s'", g_log_count, t);
    }

    printf("%d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
