/* jobs.c - background jobs: tests, copying, crawling, exports, RE helpers */

/* ---------------- job runner (one background job at a time) ---------------- */
static volatile int g_job_running, g_job_finished;
static WCHAR g_job_name[64];
static WCHAR g_job_status[200];
static void (*g_job_fn)(int);
static int g_job_arg;

static DWORD job_thread(void *p) {
    (void)p;
    g_job_fn(g_job_arg);
    LOG(g_cancel ? LV_WARN : LV_INFO, L"%s: %s", g_job_name, g_cancel ? L"stopped" : L"finished");
    g_job_running = 0;
    g_job_finished = 1;
    return 0;
}
static int start_job(const WCHAR *name, void (*fn)(int), int arg) {
    HANDLE t;
    if (g_job_running) { LOG(LV_WARN, L"Still busy with \"%s\" - wait or press Stop", g_job_name); return 0; }
    wcpy(g_job_name, name, 64);
    g_job_status[0] = 0;
    g_cancel = 0;
    g_job_fn = fn;
    g_job_arg = arg;
    g_job_running = 1;
    t = __imp_CreateThread(NULL, 0x40000, job_thread, NULL, 0x10000 /*STACK_SIZE_PARAM_IS_A_RESERVATION*/, NULL);
    if (!t) { g_job_running = 0; LOGERR(L"CreateThread"); return 0; }
    __imp_CloseHandle(t);
    LOG(LV_INFO, L"Started: %s", name);
    return 1;
}
#define STATUS(...) __imp_wsprintfW(g_job_status, __VA_ARGS__)

/* ---------------- generation into a file (thread-safe) ---------------- */
static void gen_to_file(HANDLE f, void (*gen)(void)) {
    __imp_EnterCriticalSection(g_gencs);
    int old_list = g_emit_list;
    HANDLE old_rep = g_rep;
    g_emit_list = 0;
    g_rep = f;
    gen();
    g_rep = old_rep;
    g_emit_list = old_list;
    __imp_LeaveCriticalSection(g_gencs);
}

/* ---------------- walking & copying ---------------- */
static int skip_name(const WCHAR *n) {
    return (n[0] == '.' && (n[1] == 0 || n[1] == '.' || n[1] == '_')) || wieq(n, L".Trashes") ||
           wieq(n, L".Spotlight-V100") || wieq(n, L".fseventsd");
}
static int in_outdir(const WCHAR *p) { return g_outdir[0] && wstarts_i(p, g_outdir); }
static int g_walked;
typedef void (*WalkFn)(const WCHAR *path, const WIN32_FIND_DATAW *fd);
static void walk(const WCHAR *dir, int depth, WalkFn fn) {
    WIN32_FIND_DATAW fd;
    WCHAR pat[MAXP], p[MAXP];
    HANDLE h;
    if (depth > 18 || g_cancel || in_outdir(dir)) return;
    path_join(pat, dir, L"*");
    h = __imp_FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE) return;
    do {
        if (skip_name(fd.name)) continue;
        if (depth == 0 && wieq(fd.name, L"Network")) continue;
        path_join(p, dir, fd.name);
        if (fd.attr & 0x10) walk(p, depth + 1, fn);
        else {
            fn(p, &fd);
            if (++g_walked % 250 == 0) STATUS(L"%d files checked - %s", g_walked, dir);
        }
    } while (!g_cancel && __imp_FindNextFileW(h, &fd));
    __imp_FindClose(h);
}

static int g_copied, g_copyfail;
static int copy_shared(const WCHAR *src, const WCHAR *dst) {   /* plain read/write copy, sharing read + write + delete */
    static BYTE buf[16384];
    HANDLE in = __imp_CreateFileW(src, GENERIC_READ, 7, NULL, 3 /*OPEN_EXISTING*/, 0, NULL), out;
    DWORD got, put;
    int ok = 1;
    if (in == INVALID_HANDLE) return 0;
    out = fopen_w(dst, 0);
    if (out == INVALID_HANDLE) { __imp_CloseHandle(in); return 0; }
    while (__imp_ReadFile(in, buf, sizeof buf, &got, NULL) && got)
        if (!__imp_WriteFile(out, buf, got, &put, NULL) || put != got) { ok = 0; break; }
    __imp_CloseHandle(in);
    __imp_CloseHandle(out);
    return ok;
}
static int copy_one(const WCHAR *src, const WCHAR *dst) {
    WCHAR dir[MAXP];
    DWORD err;
    wcpy(dir, dst, MAXP);
    path_parent(dir);
    make_dirs(dir);
    /* files from ROM keep their read-only attribute on the SD: clear it so a second run can overwrite them */
    if (p_SetFileAttributesW && exists(dst)) p_SetFileAttributesW(dst, 0x80 /*NORMAL*/);
    if (__imp_CopyFileW(src, dst, 0)) { if (p_SetFileAttributesW) p_SetFileAttributesW(dst, 0x80); g_copied++; return 1; }
    err = __imp_GetLastError();
    if (copy_shared(src, dst)) {                       /* e.g. in use by the car app (errors 32, 87): plain shared read */
        LOG(LV_INFO, L"Copied by a shared read (CopyFile error %u): %s", err, src);
        g_copied++;
        return 1;
    }
    LOG(LV_ERR, L"Copy failed (error %u, shared read error %u): %s", err, __imp_GetLastError(), src);
    g_copyfail++;
    return 0;
}
/* destination for exporting a device path to the SD: <outdir>\<sub>\<path without leading \> */
static void export_dst(WCHAR *dst, const WCHAR *sub, const WCHAR *src) {
    path_join(dst, g_outdir, sub);
    path_join(dst, dst, src[0] == '\\' ? src + 1 : src);
}
static void copy_tree(const WCHAR *src, const WCHAR *dst, int depth) {
    WIN32_FIND_DATAW fd;
    WCHAR pat[MAXP], s[MAXP], d[MAXP];
    HANDLE h;
    if (depth > 18 || g_cancel || in_outdir(src)) return;
    make_dirs(dst);
    path_join(pat, src, L"*");
    h = __imp_FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE) return;
    do {
        if (skip_name(fd.name)) continue;
        path_join(s, src, fd.name);
        path_join(d, dst, fd.name);
        if (fd.attr & 0x10) copy_tree(s, d, depth + 1);
        else { copy_one(s, d); STATUS(L"%d copied, %d failed - %s", g_copied, g_copyfail, fd.name); }
    } while (!g_cancel && __imp_FindNextFileW(h, &fd));
    __imp_FindClose(h);
}

/* clipboard for the file browser */
static WCHAR g_clip[MAXP];
static int g_clip_dir;
static WCHAR g_paste_dst[MAXP];
static int g_paste_replace;

static void job_paste(int arg) {
    WCHAR dst[MAXP], bak[MAXP];
    (void)arg;
    g_copied = g_copyfail = 0;
    path_join(dst, g_paste_dst, wbase(g_clip));
    if (g_clip_dir) {
        copy_tree(g_clip, dst, 0);
        LOG(g_copyfail ? LV_WARN : LV_OK, L"Folder copied: %d files, %d failed -> %s", g_copied, g_copyfail, dst);
        return;
    }
    if (exists(dst) && !g_paste_replace) {           /* never overwrite silently: add _copy */
        WCHAR base[MAXP], *dot;
        wcpy(base, dst, MAXP);
        dot = (WCHAR *)wext(base);
        if (*dot) { dot[-1] = 0; __imp_wsprintfW(dst, L"%s_copy.%s", base, wext(dst)); }
        else wcat(dst, L"_copy", MAXP);
    }
    if (exists(dst) && g_paste_replace) {            /* replace: back up the original first */
        export_dst(bak, L"backup", dst);
        if (!copy_one(dst, bak)) { LOG(LV_ERR, L"Backup failed - original NOT replaced: %s", dst); return; }
        LOG(LV_OK, L"Original backed up to %s", bak);
    }
    if (copy_one(g_clip, dst)) LOG(LV_OK, L"Copied %s -> %s", g_clip, dst);
}
static void job_export_path(int is_dir) {               /* g_clip-independent: uses g_paste_dst as source */
    WCHAR dst[MAXP];
    g_copied = g_copyfail = 0;
    export_dst(dst, L"export", g_paste_dst);
    if (is_dir) copy_tree(g_paste_dst, dst, 0);
    else copy_one(g_paste_dst, dst);
    LOG(g_copyfail ? LV_WARN : LV_OK, L"Exported %d files (%d failed) to %s", g_copied, g_copyfail, dst);
}

/* ---------------- images used by the UI ---------------- */
typedef struct { int off, w, h; DWORD size; } Img;
#define MAXIMG 12000
static Img g_img[MAXIMG];
static int g_nimg;
static WCHAR g_imgpool[1100000];
static int g_imgpp;
static const WCHAR *const img_exts[] = { L"bmp", L"png", L"jpg", L"jpeg", L"gif", L"ico", L"cur", L"tga", L"dib", L"2bp", 0 };
static const WCHAR *const txt_exts[] = { L"txt", L"ini", L"xml", L"cfg", L"log", L"inf", L"reg", L"htm", L"html", L"csv",
                                         L"json", L"lan", L"lua", L"bat", L"conf", L"skin", L"lng", L"js", L"css", 0 };
static const WCHAR *const cfg_exts[] = { L"ini", L"xml", L"cfg", L"txt", L"lan", L"lng", L"skin", L"conf", L"json",
                                         L"csv", L"lua", L"inf", L"reg", L"dat", L"res", L"ui", 0 };

static void img_dims(const WCHAR *path, int *w, int *h) {
    BYTE b[32];
    HANDLE f = fopen_r(path);
    *w = *h = 0;
    if (f == INVALID_HANDLE) return;
    if (read_at(f, 0, b, 32) >= 26) {
        if (b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G') {
            *w = (b[16] << 24) | (b[17] << 16) | (b[18] << 8) | b[19];
            *h = (b[20] << 24) | (b[21] << 16) | (b[22] << 8) | b[23];
        } else if (b[0] == 'B' && b[1] == 'M') {
            *w = b[18] | (b[19] << 8) | (b[20] << 16) | (b[21] << 24);
            *h = b[22] | (b[23] << 8) | (b[24] << 16) | (b[25] << 24);
            if (*h < 0) *h = -*h;
        } else if (b[0] == 'G' && b[1] == 'I' && b[2] == 'F') {
            *w = b[6] | (b[7] << 8); *h = b[8] | (b[9] << 8);
        } else if (b[0] == 0 && b[1] == 0 && b[2] == 1 && b[3] == 0) {
            *w = b[6] ? b[6] : 256; *h = b[7] ? b[7] : 256;
        } else if (b[0] == 0xFF && b[1] == 0xD8) {     /* JPEG: walk segments to the frame header */
            DWORD off = 2;
            int seg;
            for (seg = 0; seg < 60; seg++) {
                BYTE m[9];
                if (read_at(f, off, m, 9) < 9 || m[0] != 0xFF) break;
                if (m[1] >= 0xC0 && m[1] <= 0xCF && m[1] != 0xC4 && m[1] != 0xC8 && m[1] != 0xCC) {
                    *h = (m[5] << 8) | m[6]; *w = (m[7] << 8) | m[8];
                    break;
                }
                off += 2 + ((m[2] << 8) | m[3]);
            }
        }
    }
    __imp_CloseHandle(f);
}
static const WCHAR *img_path(int i) { return g_imgpool + g_img[i].off; }
static void img_found(const WCHAR *path, const WIN32_FIND_DATAW *fd) {
    int n;
    if (!ext_in(path, img_exts) || g_nimg >= MAXIMG) return;
    n = wlen(path);
    if (g_imgpp + n + 1 >= (int)(sizeof g_imgpool / 2)) return;
    wcpy(g_imgpool + g_imgpp, path, n + 1);
    g_img[g_nimg].off = g_imgpp;
    g_img[g_nimg].size = fd->sizeLow;
    img_dims(path, &g_img[g_nimg].w, &g_img[g_nimg].h);
    g_imgpp += n + 1;
    g_nimg++;
}
static void job_scan_images(int arg) {
    WCHAR p[MAXP], line[MAXP + 60];
    HANDLE f;
    (void)arg;
    g_nimg = 0; g_imgpp = 0; g_walked = 0;
    walk(L"\\", 0, img_found);
    path_join(p, g_outdir, L"images.txt");
    f = fopen_w(p, 0);
    for (int i = 0; i < g_nimg; i++) {
        __imp_wsprintfW(line, L"%s\t%dx%d\t%u", img_path(i), g_img[i].w, g_img[i].h, g_img[i].size);
        fputln(f, line);
    }
    if (f != INVALID_HANDLE) __imp_CloseHandle(f);
    LOG(LV_OK, L"Image scan: %d images in %d files checked (list: %s)", g_nimg, g_walked, p);
}
static void html_url(WCHAR *o, const WCHAR *path) {      /* "\a b\c.png" -> "a%20b/c.png" */
    int n = 0;
    if (*path == '\\') path++;
    for (; *path && n < MAXP * 2 - 4; path++) {
        WCHAR c = *path;
        if (c == '\\') o[n++] = '/';
        else if (c == ' ' || c == '#' || c == '%' || c == '?' || c == '"') {
            static const WCHAR hx[] = L"0123456789ABCDEF";
            o[n++] = '%'; o[n++] = hx[c >> 4]; o[n++] = hx[c & 15];
        } else o[n++] = c;
    }
    o[n] = 0;
}
static int g_img_exported;
static void job_export_images(int arg) {
    WCHAR dst[MAXP], p[MAXP], url[MAXP * 2], line[MAXP * 3], sz[32];
    HANDLE f;
    int done = 0;
    (void)arg;
    g_copied = g_copyfail = 0;
    path_join(p, g_outdir, L"ui_images");
    make_dirs(p);
    path_join(p, p, L"gallery.html");
    f = fopen_w(p, 0);
    fput(f, L"<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>UI images</title><style>"
            L"body{background:#16181e;color:#ccd;font:13px -apple-system,Segoe UI,sans-serif;margin:16px}"
            L"h1{font-size:20px;color:#fff}input{font:inherit;padding:8px 10px;width:320px;border-radius:8px;border:1px solid #445;background:#222631;color:#fff;margin-bottom:14px}"
            L".g{display:grid;grid-template-columns:repeat(auto-fill,minmax(190px,1fr));gap:12px}"
            L"figure{margin:0;background:#242832;border-radius:10px;padding:8px}"
            L"img{display:block;width:100%;height:140px;object-fit:contain;border-radius:6px;"
            L"background:repeating-conic-gradient(#3a3d46 0 25%,#2c2f37 0 50%) 0/16px 16px}"
            L"figcaption{word-break:break-all;margin-top:6px}figcaption b{color:#fff;font-weight:600}</style></head><body>\r\n"
            L"<h1>UI images exported by CE Probe</h1><input id=q placeholder=\"Filter by path or size, e.g. 800x480\" "
            L"oninput=\"for(const f of document.querySelectorAll('figure'))f.style.display=f.textContent.toLowerCase().includes(this.value.toLowerCase())?'':'none'\">"
            L"<div class=g>\r\n");
    for (int i = 0; i < g_nimg && !g_cancel; i++) {
        const WCHAR *src = img_path(i);
        if (g_outroot[0] && wstarts_i(src, g_outroot) && src[wlen(g_outroot)] == '\\') continue;  /* already on the SD */
        path_join(dst, g_outdir, L"ui_images");
        path_join(dst, dst, src + 1);
        if (!copy_one(src, dst)) continue;
        done++;
        html_url(url, src);
        fmt_size(sz, g_img[i].size);
        fput(f, L"<figure><a href=\""); fput(f, url); fput(f, L"\"><img loading=lazy src=\""); fput(f, url);
        fput(f, L"\"></a><figcaption><b>"); fput(f, src);
        __imp_wsprintfW(line, L"</b><br>%dx%d &middot; %s</figcaption></figure>", g_img[i].w, g_img[i].h, sz);
        fputln(f, line);
        STATUS(L"%d of %d copied", done, g_nimg);
    }
    fputln(f, L"</div></body></html>");
    if (f != INVALID_HANDLE) __imp_CloseHandle(f);
    g_img_exported = done;
    LOG(g_copyfail ? LV_WARN : LV_OK, L"Exported %d images (%d failed). Open %s on your Mac.", done, g_copyfail, p);
}

/* ---------------- config files ---------------- */
static HANDLE g_cfglist = INVALID_HANDLE;
static int g_ncfg;
static void cfg_found(const WCHAR *path, const WIN32_FIND_DATAW *fd) {
    WCHAR dst[MAXP], line[MAXP + 40];
    if (!ext_in(path, cfg_exts) || fd->sizeLow > 1024 * 1024 || fd->sizeHigh) return;
    __imp_wsprintfW(line, L"%s\t%u", path, fd->sizeLow);
    fputln(g_cfglist, line);
    export_dst(dst, L"configs", path);
    copy_one(path, dst);
    g_ncfg++;
}
static void job_configs(int arg) {
    WCHAR p[MAXP];
    (void)arg;
    g_ncfg = 0; g_walked = 0; g_copied = g_copyfail = 0;
    path_join(p, g_outdir, L"configs");
    make_dirs(p);
    path_join(p, p, L"_list.txt");
    g_cfglist = fopen_w(p, 0);
    walk(L"\\", 0, cfg_found);
    if (g_cfglist != INVALID_HANDLE) __imp_CloseHandle(g_cfglist);
    g_cfglist = INVALID_HANDLE;
    LOG(LV_OK, L"Config files: %d found and copied (%d failed) to %s\\configs", g_ncfg, g_copyfail, g_outdir);
}

/* ---------------- Bluetooth shared memory snapshots (read-only) ----------------
   MTK_v1.exe creates the named mapping BT_MAP_2EB00746-... (0xB66B0 bytes) that BtServer.exe uses for
   connection state, call state and music info (docs/device.md section 13). We open it with a READ view
   only and save a copy at each step while the owner plays music / makes a call on the phone; comparing the
   copies shows where each field lives. The copies hold personal data (phone numbers, names): SD card only. */
#define BTMAP_NAME L"BT_MAP_2EB00746-AE23-431b-A241-B6BA8151BD38"
#define BTMAP_SIZE 0xB66B0u
static int g_btmap_ok;                                 /* all Bluetooth snapshots saved this session (Guide) */
static void job_btmap(int arg) {
    static const WCHAR *const step[] = {
        L"start", L"Play music on the phone (Bluetooth audio)", L"Pause the music", L"Play, then skip to the next track",
        L"Call someone from the phone (e.g. voicemail), let it ring/connect", L"Hang up the call",
        L"Ask someone to call you (incoming call) - or just wait", L"end" };
    static const WCHAR *const tag[] = { L"0_start", L"1_play", L"2_pause", L"3_next", L"4_call_out", L"5_hangup", L"6_call_in", L"7_end" };
    WCHAR st[32], p[MAXP];
    HANDLE m, f;
    const BYTE *v;
    DWORD size, w, t0, hdr;
    int i, n = (int)(sizeof tag / sizeof tag[0]);
    (void)arg;
    if (!p_CreateFileMappingW || !p_MapViewOfFile) { LOG(LV_WARN, L"BT memory: CreateFileMapping / MapViewOfFile not available"); return; }
    /* PAGE_READWRITE is needed to name a page-file mapping; the view itself is FILE_MAP_READ (4) */
    m = p_CreateFileMappingW(INVALID_HANDLE, NULL, 4, 0, BTMAP_SIZE, BTMAP_NAME);
    if (!m) { LOGERR(L"BT memory: open mapping"); return; }
    if (__imp_GetLastError() != 183) {                 /* ERROR_ALREADY_EXISTS: otherwise we just made an empty one */
        LOG(LV_WARN, L"BT memory: %s does not exist (car app not running?)", BTMAP_NAME);
        __imp_CloseHandle(m);
        return;
    }
    v = (const BYTE *)p_MapViewOfFile(m, 4, 0, 0, 0);
    if (!v) { LOGERR(L"BT memory: map view"); __imp_CloseHandle(m); return; }
    hdr = v[4] | v[5] << 8 | v[6] << 16 | (DWORD)v[7] << 24;
    size = hdr == 0xB6670u ? BTMAP_SIZE : 4096;  /* unexpected header: save only the first page */
    if (size != BTMAP_SIZE) LOG(LV_WARN, L"BT memory: header %08x is not the expected 000b6670, saving 4 KB only", hdr);
    stamp(st);
    path_join(p, g_outdir, L"btmap");
    make_dirs(p);
    LOG(LV_INFO, L"BT memory: %d snapshots, 20 s apart, to %s - follow the steps on screen", n, p);
    for (i = 0; i < n && !g_cancel; i++) {
        if (i) {                                       /* give the owner 20 s for this step */
            t0 = __imp_GetTickCount();
            LOG(LV_INFO, L"BT memory step %d/%d: %s", i, n - 2, step[i]);
            while (!g_cancel && __imp_GetTickCount() - t0 < 20000) {
                STATUS(L"Step %d/%d (%u s): %s", i, n - 2, 20 - (__imp_GetTickCount() - t0) / 1000, step[i]);
                __imp_Sleep(250);
            }
            if (g_cancel) break;
        }
        __imp_wsprintfW(p, L"%s\\btmap\\btmap_%s_%s.bin", g_outdir, st, tag[i]);
        f = fopen_w(p, 0);
        if (f == INVALID_HANDLE) { LOGERR(L"BT memory: create file"); break; }
        __imp_WriteFile(f, v, size, &w, NULL);
        __imp_CloseHandle(f);
        LOG(w == size ? LV_OK : LV_WARN, L"BT memory: saved %s (%u bytes)", tag[i], w);
    }
    if (i == n) g_btmap_ok = 1;
    if (p_UnmapViewOfFile) p_UnmapViewOfFile(v);
    __imp_CloseHandle(m);
}

/* ---------------- the car app's own writable files (Guide: next steps for modding the car UI) ---------------- */
#define BACKPIC L"\\APP Disk\\BackPic\\TgaJpg.bin"   /* wallpaper the car UI saves from a picture */
static int g_carfiles_ok, g_nnap;
static void nap_found(const WCHAR *path, const WIN32_FIND_DATAW *fd) {   /* the car's own screenshots: ScreenNap%08d.bmp */
    WCHAR d[MAXP];
    if (!wstarts_i(fd->name, L"ScreenNap")) return;
    path_join(d, g_outdir, L"carfiles\\ScreenNap");
    path_join(d, d, fd->name);
    if (copy_one(path, d)) g_nnap++;
}
static void job_carfiles(int arg) {
    static const WCHAR *const dirs[] = { L"\\APP Disk\\BackPic", L"\\APP Disk\\APP Data", L"\\APP Disk\\Media" };
    WIN32_FIND_DATAW fd;
    WCHAR d[MAXP], p[MAXP];
    HANDLE h;
    int i;
    (void)arg;
    g_copied = g_copyfail = 0; g_nnap = 0;
    for (i = 0; i < 3 && !g_cancel; i++) {             /* read-only: copied to the SD, nothing on the unit changes */
        if (!exists(dirs[i])) { LOG(LV_INFO, L"Car files: %s does not exist", dirs[i]); continue; }
        export_dst(d, L"carfiles", dirs[i]);
        copy_tree(dirs[i], d, 0);
    }
    export_dst(p, L"carfiles", BACKPIC);
    if (!exists(BACKPIC)) LOG(LV_WARN, L"Car files: no TgaJpg.bin - no picture wallpaper set in the car's Setup");
    else LOG(exists(p) ? LV_OK : LV_WARN, exists(p) ? L"Car files: wallpaper file TgaJpg.bin copied"
                                                  : L"Car files: TgaJpg.bin exists but could not be copied (see above)");
    STATUS(L"Looking for the car's screenshots (ScreenNap*.bmp)...");
    h = __imp_FindFirstFileW(L"\\*", &fd);               /* every volume except ROM \Windows */
    if (h != INVALID_HANDLE) {
        do {
            if (!(fd.attr & 0x10) || wieq(fd.name, L"Windows") || skip_name(fd.name)) continue;
            path_join(p, L"\\", fd.name);
            walk(p, 1, nap_found);
        } while (!g_cancel && __imp_FindNextFileW(h, &fd));
        __imp_FindClose(h);
    }
    LOG(g_nnap ? LV_OK : LV_INFO, L"Car files: %d of the car's own screenshots found", g_nnap);
    LOG(g_copyfail ? LV_WARN : LV_OK, L"Car files: %d copied, %d failed, in %s\\carfiles", g_copied, g_copyfail, g_outdir);
    if (!g_cancel) g_carfiles_ok = 1;
}

/* "One BT page" mod (docs/device.md section 12 "Bluetooth pages"; patch list and button art come from
 * tools/btmod.py, generated into btmod.h). A copy of the car app and its image pack runs from <outdir>\mod
 * until the next power-off:
 *   - the BT music tab becomes one page: big PAIR + UNPAIR over a big PREV / PLAY / NEXT row;
 *   - minimal tabs (text tiles) and a one-line title "BLUETOOTH | <name> | PIN: <pin>" (the pairing info box
 *     moved into the title bar) on the pairing and music tabs; the car's status title on the other tabs;
 *   - BT always opens on music (also with no phone); no music picture (the guitar);
 *   - instruction words + the tab rectangle table + a small routine and strings in unused bytes after
 *     .text (whose VirtualSize grows to cover them); 20 pictures replaced in the pack copy (appended).
 * The car app loads TgaOsd.bin and CarBelongData.bin from its own folder (GetModuleFileNameW), so those
 * are copied next to it. MMP.exe / BtServer.exe are NOT copied: the running ones stay, and the copy
 * can't start second instances. Nothing in \Windows or the registry changes: a power cycle starts the
 * original again. */
#include "btmod.h"
#define CAR_ROM   L"\\Windows\\MTK_v1.exe"
#define CAR_PACK  L"\\Windows\\TgaOsd.bin"
#define CAR_SIZE  3801600u
#define CAR_CRC   0xA6E8DD38u               /* known build (2017-07-11) */
#define MOD_CRC   0x8305FD44u               /* the same with all patches (checked with tools/btmod.py) */
#define VSIZE_OFF 0x1F8u                    /* .text VirtualSize in the PE section table */
static int g_mod_ready, g_mod_running;
static DWORD g_crctab[256];
static DWORD crc32_file(const WCHAR *path, DWORD *size) {
    static BYTE buf[16384];
    DWORD c = 0xFFFFFFFFu, got, n = 0, i, k;
    HANDLE f = fopen_r(path);
    if (f == INVALID_HANDLE) return 0;
    if (!g_crctab[1]) for (i = 0; i < 256; i++) { c = i; for (k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; g_crctab[i] = c; }
    c = 0xFFFFFFFFu;
    while (!g_cancel && __imp_ReadFile(f, buf, sizeof buf, &got, NULL) && got) {
        for (i = 0; i < got; i++) c = g_crctab[(c ^ buf[i]) & 0xFF] ^ (c >> 8);
        n += got;
    }
    __imp_CloseHandle(f);
    if (size) *size = n;
    return ~c;
}
static DWORD le32(const BYTE *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((DWORD)p[3] << 24); }
static void put32(BYTE *p, DWORD v) { p[0] = (BYTE)v; p[1] = (BYTE)(v >> 8); p[2] = (BYTE)(v >> 16); p[3] = (BYTE)(v >> 24); }
static void mod_path(WCHAR *o, const WCHAR *name) { path_join(o, g_outdir, L"mod"); if (name) path_join(o, o, name); }
static DWORD file_size(const WCHAR *path) {
    DWORD n = 0xFFFFFFFFu;
    HANDLE f = fopen_r(path);
    if (f != INVALID_HANDLE) { n = __imp_SetFilePointer(f, 0, NULL, 2 /*FILE_END*/); __imp_CloseHandle(f); }
    return n;
}
static int mod_files_ok(void) {                        /* cheap check for the Guide (the job checks the CRC) */
    WCHAR p[MAXP];
    mod_path(p, L"MTK_v1.exe"); if (!exists(p)) return 0;
    mod_path(p, L"TgaOsd.bin"); if (file_size(p) != BTMOD_PACK_SIZE + BTMOD_ART_BYTES) return 0;
    mod_path(p, L"CarBelongData.bin"); return exists(p);
}
static int patch_exe(const WCHAR *path) {              /* check every spot first, then write */
    BYTE b[4];
    DWORD w;
    int i;
    HANDLE f = __imp_CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, 3 /*OPEN_EXISTING*/, 0, NULL);
    if (f == INVALID_HANDLE) { LOGERR(L"BT mod: open the copy"); return 0; }
    for (i = 0; i < BTMOD_NPATCH; i++)
        if (read_at(f, g_btpatch[i].off, b, 4) != 4 || le32(b) != g_btpatch[i].orig) break;
    if (i < BTMOD_NPATCH || read_at(f, VSIZE_OFF, b, 4) != 4 || le32(b) != BTMOD_TEXT_VSIZE_OLD) {
        __imp_CloseHandle(f);
        LOG(LV_ERR, L"BT mod: unexpected bytes in the car app (spot %d): stopped", i + 1);
        return 0;
    }
    for (i = 0; i < BTMOD_NPATCH; i++) {
        put32(b, g_btpatch[i].mod);
        __imp_SetFilePointer(f, (LONG)g_btpatch[i].off, NULL, 0);
        __imp_WriteFile(f, b, 4, &w, NULL);
    }
    put32(b, BTMOD_TEXT_VSIZE_NEW);
    __imp_SetFilePointer(f, (LONG)VSIZE_OFF, NULL, 0);
    __imp_WriteFile(f, b, 4, &w, NULL);
    __imp_CloseHandle(f);
    return 1;
}
static int patch_pack(const WCHAR *path) {             /* new button pictures: data appended, 10 entries re-pointed */
    BYTE e[16];
    DWORD w, end;
    int i;
    HANDLE f = __imp_CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, 3 /*OPEN_EXISTING*/, 0, NULL);
    if (f == INVALID_HANDLE) { LOGERR(L"BT mod: open the image pack copy"); return 0; }
    end = __imp_SetFilePointer(f, 0, NULL, 2 /*FILE_END*/);
    if (end != BTMOD_PACK_SIZE || read_at(f, 8, e, 4) != 4 || le32(e) != BTMOD_PACK_COUNT) {
        __imp_CloseHandle(f); LOG(LV_ERR, L"BT mod: TgaOsd.bin is not the known pack (%u bytes): stopped", end); return 0;
    }
    for (i = 0; i < BTMOD_NIMG; i++)
        if (read_at(f, 16 + g_btimg[i].id * 16u, e, 16) != 16 || (e[0] | e[1] << 8) != g_btimg[i].ow || (e[4] | e[5] << 8) != g_btimg[i].oh ||
            le32(e + 8) != g_btimg[i].ooff || (le32(e + 12) & 0xFFFFFF) != g_btimg[i].osize) {
            __imp_CloseHandle(f); LOG(LV_ERR, L"BT mod: image #%d is not the expected one: stopped", g_btimg[i].id); return 0;
        }
    for (i = 0; i < BTMOD_NIMG; i++) {
        e[0] = (BYTE)g_btimg[i].w; e[1] = (BYTE)(g_btimg[i].w >> 8); e[2] = (BYTE)~e[0]; e[3] = (BYTE)~e[1];
        e[4] = (BYTE)g_btimg[i].h; e[5] = (BYTE)(g_btimg[i].h >> 8); e[6] = (BYTE)~e[4]; e[7] = (BYTE)~e[5];
        put32(e + 8, end); put32(e + 12, g_btimg[i].size | 0xB4000000u);
        __imp_SetFilePointer(f, 0, NULL, 2);
        __imp_WriteFile(f, g_btimg[i].data, g_btimg[i].size, &w, NULL);
        if (w != g_btimg[i].size) { __imp_CloseHandle(f); LOGERR(L"BT mod: write the image pack copy"); return 0; }
        __imp_SetFilePointer(f, 16 + g_btimg[i].id * 16u, NULL, 0);
        __imp_WriteFile(f, e, 16, &w, NULL);
        end += g_btimg[i].size;
    }
    __imp_CloseHandle(f);
    return 1;
}
static void job_makemod(int arg) {
    WCHAR dst[MAXP], d[MAXP];
    DWORD size = 0, crc;
    (void)arg;
    g_mod_ready = 0;
    STATUS(L"Checking the car app...");
    crc = crc32_file(CAR_ROM, &size);
    if (size != CAR_SIZE || crc != CAR_CRC) {
        LOG(LV_ERR, L"BT mod: %s is not the known build (%u bytes, crc %08x): stopped, nothing changed", CAR_ROM, size, crc);
        return;
    }
    mod_path(d, NULL);
    make_dirs(d);
    g_copied = g_copyfail = 0;
    STATUS(L"Copying the car app and its image pack (31 MB)...");
    mod_path(dst, L"TgaOsd.bin");        copy_one(CAR_PACK, dst);
    mod_path(dst, L"CarBelongData.bin"); copy_one(L"\\Windows\\CarBelongData.bin", dst);
    mod_path(dst, L"MTK_v1.exe");        copy_one(CAR_ROM, dst);
    if (g_copyfail || g_cancel) { LOG(LV_ERR, L"BT mod: copying failed"); return; }
    STATUS(L"Changing the copies...");
    if (!patch_exe(dst)) return;
    crc = crc32_file(dst, &size);
    if (crc != MOD_CRC) { LOG(LV_ERR, L"BT mod: the patched copy doesn't check out (crc %08x)", crc); return; }
    mod_path(dst, L"TgaOsd.bin");
    if (!patch_pack(dst) || file_size(dst) != BTMOD_PACK_SIZE + BTMOD_ART_BYTES) { LOG(LV_ERR, L"BT mod: the image pack copy doesn't check out"); return; }
    g_mod_ready = 1;
    LOG(LV_OK, L"BT mod: copy ready in %s (one BT page: %d words changed, %d new pictures)", d, BTMOD_NPATCH, BTMOD_NIMG);
}
static int car_pids(DWORD *pids, int max) {             /* every running MTK_v1.exe */
    static Proc pr[MAXPROC];
    int n = snap_procs(pr, MAXPROC), i, k = 0;
    for (i = 0; i < n && k < max; i++) if (wieq(pr[i].name, L"MTK_v1.exe")) pids[k++] = pr[i].pid;
    return k;
}
/* Read-only look at the car app's Bluetooth start-up (docs/device.md section 12): its step (4 = takes BtServer's posts),
   its BT state byte (7 = connected) and the "new post" flags BtServer sets in BT_MAP (1 = not taken yet). Addresses
   are the car app object 0x32d508 + offsets (no ASLR on CE: the same in the ROM app and the copy). No phone data. */
static void bt_check(HANDLE proc, const WCHAR *who) {
    DWORD step = 0xFFFFFFFFu, mapp = 0, play = 0xFFFFFFFFu, got = 0;
    BYTE st = 0xFF;
    HANDLE m;
    const BYTE *v = NULL;
    if (proc && p_ReadProcessMemory) {
        p_ReadProcessMemory(proc, (const void *)0x3E6948u, &step, 4, &got);   /* +0xb9440 start-up step */
        p_ReadProcessMemory(proc, (const void *)0x3E6950u, &mapp, 4, &got);   /* +0xb9448 its BT_MAP view */
        p_ReadProcessMemory(proc, (const void *)0x3E2FA1u, &st, 1, &got);     /* +0xb5a99 BT state */
        p_ReadProcessMemory(proc, (const void *)0x3E36B8u, &play, 4, &got);   /* +0xb61b0 play status */
    }
    m = p_CreateFileMappingW ? p_CreateFileMappingW(INVALID_HANDLE, NULL, 4, 0, BTMAP_SIZE, BTMAP_NAME) : NULL;
    if (m && __imp_GetLastError() == 183 && p_MapViewOfFile) v = (const BYTE *)p_MapViewOfFile(m, 4, 0, 0, 0);
    if (v) LOG(LV_INFO, L"BT check (%s): step %d, state %d, play %d, view %08x | BT_MAP tick %u, server %u, new: state %d (%d), info %d, play %d (status %d)",
               who, (int)step, st, (int)play, mapp, le32(v + 8), le32(v + 0x1c), v[0xa0], v[0xa1], v[0x158], (int)le32(v + 0xB623C), (int)le32(v + 0xB6248));
    else LOG(LV_INFO, L"BT check (%s): step %d, state %d, play %d, view %08x | BT_MAP not open", who, (int)step, st, (int)play, mapp);
    if (v && p_UnmapViewOfFile) p_UnmapViewOfFile(v);
    if (m) __imp_CloseHandle(m);
}
static void job_switchmod(int to_mod) {                 /* 1: run the copy, 0: back to the original */
    WCHAR exe[MAXP];
    DWORD pids[4], size;
    PROCESS_INFORMATION pi;
    int n, i;
    HANDLE h;
    if (!p_OpenProcess || !p_TerminateProcess) { LOG(LV_ERR, L"BT mod: OpenProcess / TerminateProcess not available"); return; }
    if (to_mod) {
        mod_path(exe, L"MTK_v1.exe");
        STATUS(L"Checking the copy...");
        if (!mod_files_ok() || crc32_file(exe, &size) != MOD_CRC) { LOG(LV_ERR, L"BT mod: the copy is missing or changed - make it again"); g_mod_ready = 0; return; }
    } else wcpy(exe, CAR_ROM, MAXP);
    n = car_pids(pids, 4);
    LOG(LV_INFO, L"BT mod: stopping the car app (%d process%s)", n, n == 1 ? L"" : L"es");
    for (i = 0; i < n; i++) {
        h = p_OpenProcess(0x1F0FFF /*ALL_ACCESS*/, 0, pids[i]);
        if (h) bt_check(h, L"running car app");
        if (!h || !p_TerminateProcess(h, 0)) LOGERR(L"BT mod: stop the car app");
        if (h) __imp_CloseHandle(h);
    }
    STATUS(L"Waiting 3 s...");
    __imp_Sleep(3000);
    if (car_pids(pids, 4)) {                           /* something restarted it: never run two */
        LOG(LV_WARN, L"BT mod: the car app is running again by itself - not starting a second one");
        g_mod_running = 0;
        return;
    }
    memset(&pi, 0, sizeof pi);
    if (!__imp_CreateProcessW(exe, NULL, NULL, NULL, 0, 0, NULL, NULL, NULL, &pi)) {
        LOG(LV_ERR, L"BT mod: start %s failed (error %u) - power the unit off and on", exe, __imp_GetLastError());
        return;
    }
    if (pi.hThread) __imp_CloseHandle(pi.hThread);
    g_mod_running = to_mod;
    LOG(LV_OK, L"BT mod: started %s", exe);
    /* The car UI is drawn on the display's OSD layer, above every window: CE Probe's topmost window would stay
       invisible under it and keep taking every tap (seen on the unit, Dec 7). Hide it and hand the car app the
       foreground; NAVI + the CE Probe tile bring CE Probe back. */
    if (g_hwnd) __imp_ShowWindow(g_hwnd, 0);
    for (i = 0; i < 20; i++) {
        HANDLE w = __imp_FindWindowW(L"MtkGps", NULL);
        if (w) { __imp_SetForegroundWindow(w); break; }
        __imp_Sleep(250);
    }
    LOG(LV_INFO, L"BT mod: CE Probe hidden - NAVI, then the CE Probe tile, to come back");
    /* Two car apps fight over the screen and the touch panel (the car app reads the touch chip itself): screens
       flash between them and taps get lost. If something starts the ROM car app again in the next 90 s, stop ours. */
    for (i = 0; i < 90 && !g_cancel; i++) {
        STATUS(L"Watching for a second car app (%d s)", 90 - i);
        __imp_Sleep(1000);
        if (i % 10 == 9) bt_check(pi.hProcess, to_mod ? L"copy" : L"original");
        n = car_pids(pids, 4);
        if (n > 1) {
            LOG(LV_WARN, L"BT mod: %d car apps running (something restarted the original) - stopping ours", n);
            if (pi.hProcess && !p_TerminateProcess(pi.hProcess, 0)) LOGERR(L"BT mod: stop the copy");
            g_mod_running = 0;
            break;
        }
    }
    if (i == 90) LOG(LV_OK, L"BT mod: one car app running after 90 s");
    if (pi.hProcess) __imp_CloseHandle(pi.hProcess);
}

/* ---------------- registry dump ---------------- */
static void job_registry(int arg) {
    WCHAR p[MAXP], st[32], path[1000];
    HANDLE f;
    (void)arg;
    stamp(st);
    __imp_wsprintfW(p, L"%s\\registry_%s.txt", g_outdir, st);
    f = fopen_w(p, 0);
    if (f == INVALID_HANDLE) { LOGERR(L"Create registry file"); return; }
    g_regkeys = 0;
    path[0] = 0; STATUS(L"HKEY_LOCAL_MACHINE"); reg_dump_key(f, HKLM, L"HKLM", path, 0);
    path[0] = 0; STATUS(L"HKEY_CURRENT_USER"); reg_dump_key(f, HKCU, L"HKCU", path, 0);
    path[0] = 0; STATUS(L"HKEY_CLASSES_ROOT"); reg_dump_key(f, HKCR, L"HKCR", path, 0);
    __imp_CloseHandle(f);
    LOG(LV_OK, L"Registry dump: %d keys -> %s", g_regkeys, p);
}

/* ---------------- app export (reverse engineering) ---------------- */
static WCHAR g_exp_name[64];
static DWORD g_exp_pid;
static WCHAR g_exp_found[8][MAXP];
static int g_nexp_found;
static void exe_found(const WCHAR *path, const WIN32_FIND_DATAW *fd) {
    (void)fd;
    if (g_nexp_found < 8 && wieq(wbase(path), g_exp_name)) wcpy(g_exp_found[g_nexp_found++], path, MAXP);
}
static HANDLE g_modlist = INVALID_HANDLE;
static WCHAR g_exp_folder[MAXP];
static void mod_export_cb(const WCHAR *path, DWORD size, void *ctx) {
    WCHAR dst[MAXP], line[MAXP + 40];
    (void)ctx;
    __imp_wsprintfW(line, L"%s\t%u", path, size);
    fputln(g_modlist, line);
    if (path[0] != '\\' || wstarts_i(path, L"\\Windows\\") || (g_exp_folder[0] && wstarts_i(path, g_exp_folder))) return;
    export_dst(dst, L"apps\\_modules", path);
    copy_one(path, dst);
}
static void export_app_found(void);
static void job_export_app(int arg) {
    (void)arg;
    g_copied = g_copyfail = 0;
    g_nexp_found = 0; g_walked = 0;
    STATUS(L"Looking for %s ...", g_exp_name);
    walk(L"\\", 0, exe_found);
    export_app_found();
}
/* copies the app found in g_exp_found (folder or exe) and the DLLs process g_exp_pid has loaded */
static void export_app_found(void) {
    WCHAR p[MAXP], dst[MAXP];
    int pick = 0, i;
    for (i = 0; i < g_nexp_found; i++) {
        LOG(LV_INFO, L"Found %s", g_exp_found[i]);
        if (!wstarts_i(g_exp_found[i], L"\\Windows\\")) { pick = i; break; }
    }
    g_exp_folder[0] = 0;
    if (!g_nexp_found) LOG(LV_WARN, L"%s not found as a file (it may be inside the ROM image)", g_exp_name);
    else {
        wcpy(g_exp_folder, g_exp_found[pick], MAXP);
        path_parent(g_exp_folder);
        int folder_is_root = wlen(g_exp_folder) <= 1 || wieq(g_exp_folder, L"\\Windows");
        for (i = 1; g_exp_folder[i]; i++) if (g_exp_folder[i] == '\\') break;
        if (!g_exp_folder[i]) folder_is_root = 1;        /* a volume root like \ResidentFlash: copy only the exe */
        if (folder_is_root) {
            export_dst(dst, L"apps", g_exp_found[pick]);
            copy_one(g_exp_found[pick], dst);
            g_exp_folder[0] = 0;
        } else {
            export_dst(dst, L"apps", g_exp_folder);
            LOG(LV_INFO, L"Copying app folder %s", g_exp_folder);
            copy_tree(g_exp_folder, dst, 0);
            wcat(g_exp_folder, L"\\", MAXP);
        }
    }
    __imp_wsprintfW(p, L"%s\\apps\\%s_modules.txt", g_outdir, g_exp_name);
    make_dirs(g_outdir);
    path_join(dst, g_outdir, L"apps");
    make_dirs(dst);
    g_modlist = fopen_w(p, 0);
    fputln(g_modlist, L"Modules (DLLs) loaded by the process: path<TAB>size");
    for_modules(g_exp_pid, mod_export_cb, NULL);
    if (g_modlist != INVALID_HANDLE) __imp_CloseHandle(g_modlist);
    g_modlist = INVALID_HANDLE;
    LOG(g_copyfail ? LV_WARN : LV_OK, L"App export %s: %d files copied, %d failed -> %s\\apps", g_exp_name, g_copied, g_copyfail, g_outdir);
}

/* ---------------- screenshots ---------------- */
static int screenshot(const WCHAR *path) {
    DWORD bmiw[11];
    BYTE *bmi = (BYTE *)bmiw, fh[14];
    void *bits = NULL;
    HANDLE sdc, mdc, dib, old, f;
    int w = __imp_GetSystemMetrics(0), h = __imp_GetSystemMetrics(1);
    DWORD stride = ((DWORD)w * 3 + 3) & ~3u, size = stride * (DWORD)h, wr;
    if (!p_GetDC || !p_CreateDIBSection) return 0;
    sdc = p_GetDC(NULL);
    memset(bmi, 0, sizeof bmiw);
    *(DWORD *)bmi = 40; *(LONG *)(bmi + 4) = w; *(LONG *)(bmi + 8) = h;
    *(WORD *)(bmi + 12) = 1; *(WORD *)(bmi + 14) = 24;
    dib = p_CreateDIBSection(sdc, bmi, 0, &bits, NULL, 0);
    if (!dib || !bits) { if (p_ReleaseDC) p_ReleaseDC(NULL, sdc); return 0; }
    mdc = __imp_CreateCompatibleDC(sdc);
    old = __imp_SelectObject(mdc, dib);
    __imp_BitBlt(mdc, 0, 0, w, h, sdc, 0, 0, 0x00CC0020);
    memset(fh, 0, sizeof fh);
    fh[0] = 'B'; fh[1] = 'M';
    fh[2] = (BYTE)(54 + size); fh[3] = (BYTE)((54 + size) >> 8); fh[4] = (BYTE)((54 + size) >> 16); fh[5] = (BYTE)((54 + size) >> 24);
    fh[10] = 54;
    f = fopen_w(path, 0);
    if (f != INVALID_HANDLE) {
        __imp_WriteFile(f, fh, 14, &wr, NULL);
        __imp_WriteFile(f, bmi, 40, &wr, NULL);
        __imp_WriteFile(f, bits, size, &wr, NULL);
        __imp_CloseHandle(f);
    }
    __imp_SelectObject(mdc, old);
    __imp_DeleteDC(mdc);
    __imp_DeleteObject(dib);
    if (p_ReleaseDC) p_ReleaseDC(NULL, sdc);
    return f != INVALID_HANDLE;
}
#define MAXSHOT 16
static WCHAR g_shot[MAXSHOT][200];                      /* "snap_<stamp>.bmp  <foreground window>" for the RE summary */
static int g_nshot;
static void snap_capture(void) {                        /* called from the UI timer while CE Probe is hidden */
    WCHAR st[32], p[MAXP], line[400];
    HANDLE f;
    stamp(st);
    path_join(p, g_outdir, L"snaps");
    make_dirs(p);
    __imp_wsprintfW(p, L"%s\\snaps\\snap_%s.bmp", g_outdir, st);
    if (screenshot(p)) LOG(LV_OK, L"Screenshot %s", p); else LOG(LV_ERR, L"Screenshot failed");
    __imp_wsprintfW(p, L"%s\\snaps\\snap_%s.txt", g_outdir, st);
    f = fopen_w(p, 0);
    if (f != INVALID_HANDLE) {
        HANDLE fg = p_GetForegroundWindow ? p_GetForegroundWindow() : NULL;
        line[0] = 0;
        if (fg) { g_nproc = snap_procs(g_proc, MAXPROC); if (g_nproc < 0) g_nproc = 0; win_line(fg, line, 400); fput(f, L"Foreground: "); fputln(f, line); }
        if (g_nshot < MAXSHOT) { __imp_wsprintfW(g_shot[g_nshot], L"snap_%s.bmp  ", st); wcat(g_shot[g_nshot], line[0] ? line : L"(no foreground window)", 200); g_nshot++; }
        gen_to_file(f, gen_windows);
        __imp_CloseHandle(f);
    }
}

/* ---------------- full RE pack ----------------
   One tap: screenshot series (UI timer, CE Probe hidden), then this job: windows + processes,
   export of the likely car app(s), registry, config files, images + gallery, and RE_SUMMARY_<date>.txt. */
static void gen_procs_mod(void) { gen_procs(1, K_TEXT); }
static const WCHAR *const sys_procs[] = { L"nk.exe", L"filesys.exe", L"device.exe", L"gwes.exe", L"services.exe",
    L"servicesd.exe", L"udevice.exe", L"shell32.exe", L"explorer.exe", L"connmgr.exe", L"cprog.exe", L"repllog.exe",
    L"rapiclnt.exe", L"srvtrust.exe", L"gotdllhost.exe", L"goce.exe", L"ceprobe.exe", L"servicesstart.exe", NULL };
#define MAXEXE 200
#define MAXAPPS 6
static WCHAR g_exes[MAXEXE][MAXP];                     /* every .exe on the unit (the car app is in ROM: \Windows) */
static int g_nexes, g_nfiles;
static HANDLE g_inv = INVALID_HANDLE;
static void pack_file_found(const WCHAR *path, const WIN32_FIND_DATAW *fd) {   /* inventory + exe list */
    WCHAR sz[16];
    if (g_nexes < MAXEXE && wieq(wext(path), L"exe")) wcpy(g_exes[g_nexes++], path, MAXP);
    if (g_inv != INVALID_HANDLE) { fput(g_inv, path); __imp_wsprintfW(sz, L"\t%u", fd->sizeLow); fputln(g_inv, sz); }
    g_nfiles++;
}
static int g_nmods;
static void count_mod_cb(const WCHAR *path, DWORD size, void *ctx) { (void)path; (void)size; (void)ctx; g_nmods++; }
typedef struct { WCHAR name[64], path[MAXP]; DWORD pid; int mods, copied, failed, res, resimg; } AppRes;
static AppRes g_apps[MAXAPPS];
static int g_napps;
static DWORD g_pack_t0;
static void sum_line(HANDLE f, const WCHAR *fmt, const WCHAR *a, int n) {   /* one path + one number per call */
    WCHAR line[MAXP + 120];
    __imp_wsprintfW(line, fmt, a, n);
    fputln(f, line);
}
static int extract_res(const WCHAR *path);
static int g_nres, g_nresimg;                          /* resources saved by the last extract_res */
static int g_pack_ok;                                  /* a Full RE pack finished this session (Guide) */
static void job_re_pack(int arg) {
    WCHAR p[MAXP], st[32], re[MAXP], reg[MAXP], inv[MAXP], line[MAXP + 120];
    HANDLE f;
    int i, j, k;
    (void)arg;
    stamp(st);

    /* 1. windows + processes with their DLLs */
    __imp_wsprintfW(re, L"%s\\re_%s.txt", g_outdir, st);
    f = fopen_w(re, 0);
    if (f != INVALID_HANDLE) {
        fputln(f, L"CE Probe RE pack - windows, processes and their modules");
        STATUS(L"1/5 Windows & processes");
        gen_to_file(f, gen_windows);
        gen_to_file(f, gen_procs_mod);
        __imp_CloseHandle(f);
        LOG(LV_OK, L"Windows & processes -> %s", re);
    }

    /* 2. every file on the unit (files_<date>.txt) and the car app(s): running programs that are not CE system processes */
    g_napps = 0; g_nexes = 0; g_walked = 0; g_nfiles = 0;
    __imp_wsprintfW(inv, L"%s\\files_%s.txt", g_outdir, st);
    if (!g_cancel) {
        STATUS(L"2/5 File list, finding the car app");
        g_inv = fopen_w(inv, 0);
        fputln(g_inv, L"Every file on the unit (CE Probe's own folder left out): path<TAB>size in bytes");
        walk(L"\\", 0, pack_file_found);
        if (g_inv != INVALID_HANDLE) __imp_CloseHandle(g_inv);
        g_inv = INVALID_HANDLE;
        LOG(LV_OK, L"File list: %d files -> %s", g_nfiles, inv);
        g_nproc = snap_procs(g_proc, MAXPROC);
        if (g_nproc < 0) g_nproc = 0;
        for (i = 0; i < g_nproc && g_napps < MAXAPPS && !g_cancel; i++) {
            int sys = wieq(g_proc[i].name, wbase(g_exe));
            for (j = 0; sys_procs[j]; j++) if (wieq(g_proc[i].name, sys_procs[j])) sys = 1;
            if (sys) continue;
            g_nexp_found = 0;
            for (k = 0; k < g_nexes && g_nexp_found < 8; k++) if (wieq(wbase(g_exes[k]), g_proc[i].name)) wcpy(g_exp_found[g_nexp_found++], g_exes[k], MAXP);
            if (!g_nexp_found) continue;                 /* no file for it: kernel part */
            AppRes *a = &g_apps[g_napps++];
            wcpy(a->name, g_proc[i].name, 64);
            wcpy(a->path, g_exp_found[0], MAXP);
            a->pid = g_proc[i].pid;
            g_nmods = 0; for_modules(a->pid, count_mod_cb, NULL); a->mods = g_nmods;
            STATUS(L"2/5 Exporting %s", a->name);
            wcpy(g_exp_name, a->name, 64);
            g_exp_pid = a->pid;
            g_copied = g_copyfail = 0;
            export_app_found();
            a->copied = g_copied; a->failed = g_copyfail;
            STATUS(L"2/5 Images inside %s", a->name);
            a->res = extract_res(a->path);               /* the car UI's graphics are resources of its ROM programs */
            a->resimg = g_nresimg;
        }
        if (!g_napps) LOG(LV_WARN, L"RE pack: no running non-system program found to export");
    }

    /* 3. registry, 4. config files, 5. images + gallery */
    reg[0] = 0;
    if (!g_cancel) { STATUS(L"3/5 Registry"); job_registry(0); __imp_wsprintfW(reg, L"%s\\registry_%s.txt", g_outdir, st); }
    if (!g_cancel) { STATUS(L"4/5 Config files"); job_configs(0); }
    g_img_exported = 0;
    if (!g_cancel) { STATUS(L"5/5 Images"); job_scan_images(0); }
    if (!g_cancel) job_export_images(0);

    /* summary */
    __imp_wsprintfW(p, L"%s\\RE_SUMMARY_%s.txt", g_outdir, st);
    f = fopen_w(p, 0);
    if (f == INVALID_HANDLE) { LOGERR(L"Create RE summary"); return; }
    fputln(f, L"CE Probe - Full RE pack summary");
    fputln(f, L"===============================");
    { SYSTEMTIME t; __imp_GetLocalTime(&t);
      __imp_wsprintfW(line, L"Date: %04d-%02d-%02d %02d:%02d   Took: %d s   %s", t.year, t.month, t.day, t.hour, t.minute,
                      (int)((__imp_GetTickCount() - g_pack_t0) / 1000), g_cancel ? L"STOPPED before the end" : L"complete");
      fputln(f, line); }
    sum_line(f, L"Ran from: %s", g_exe, 0);
    sum_line(f, L"Output folder: %s  (zip this whole folder and send it)", g_outdir, 0);
    fputln(f, L"");
    __imp_wsprintfW(line, L"[1] Screenshots: %d  (snaps\\*.bmp, window list per shot in snaps\\*.txt)", g_nshot);
    fputln(f, line);
    for (i = 0; i < g_nshot; i++) { fput(f, L"    "); fputln(f, g_shot[i]); }
    fputln(f, L"");
    sum_line(f, L"[2] Windows, processes and their DLLs: %s", re, 0);
    sum_line(f, L"    Every file on the unit: %s  (%d files)", inv, g_nfiles);
    __imp_wsprintfW(line, L"    %d processes running", g_nproc);
    fputln(f, line);
    fputln(f, L"");
    __imp_wsprintfW(line, L"[3] Car app candidates exported to apps\\: %d", g_napps);
    fputln(f, line);
    fputln(f, L"    (running programs that are not CE system processes; programs in ROM (\\Windows) are copied as the .exe only)");
    for (i = 0; i < g_napps; i++) {
        sum_line(f, L"    %s", g_apps[i].name, 0);
        sum_line(f, L"        file: %s", g_apps[i].path, 0);
        __imp_wsprintfW(line, L"        pid %08X, %d DLLs loaded, %d files copied, %d failed", g_apps[i].pid, g_apps[i].mods, g_apps[i].copied, g_apps[i].failed);
        fputln(f, line);
        sum_line(f, L"        DLL list: apps\\%s_modules.txt", g_apps[i].name, 0);
        __imp_wsprintfW(line, L"        resources: %d saved, %d images", g_apps[i].res, g_apps[i].resimg);
        fputln(f, line);
        sum_line(f, L"        -> resources\\%s\\index.html (images), _list.txt (all)", wbase(g_apps[i].path), 0);
    }
    if (!g_napps) fputln(f, L"    none found: pick the car app by hand in RE tools > Processes > Export app");
    fputln(f, L"");
    sum_line(f, L"[4] Registry: %s  (%d keys)", reg[0] ? reg : L"-", g_regkeys);
    __imp_wsprintfW(line, L"[5] Config files (ini, xml, cfg...): %d copied to configs\\  (list: configs\\_list.txt)", g_ncfg);
    fputln(f, line);
    __imp_wsprintfW(line, L"[6] Images: %d found, %d copied to ui_images\\  (open ui_images\\gallery.html; list: images.txt)", g_nimg, g_img_exported);
    fputln(f, line);
    fputln(f, L"");
    fputln(f, L"Also in the folder: report_<date>.txt (system report, saved at every start) and log.txt (everything CE Probe did).");
    fputln(f, L"Next: take the SD card to the Mac, zip the CEProbe folder and send it for analysis.");
    __imp_CloseHandle(f);
    LOG(LV_OK, L"RE summary -> %s", p);
    if (!g_cancel) g_pack_ok = 1;
}

/* ---------------- tests ---------------- */
enum { T_TOUCH, T_KEYS, T_TONE, T_MIC, T_COM, T_SNIFF, T_VIDEO, T_STORAGE, T_COUNT };
static WCHAR g_tres[T_COUNT][120];
#define TRES(t, ...) __imp_wsprintfW(g_tres[t], __VA_ARGS__)

static short g_wave[96000];
static const short g_sine[50] = { 0, 1504, 2984, 4417, 5781, 7053, 8215, 9246, 10132, 10858, 11413, 11787, 11976, 11976,
    11787, 11413, 10858, 10132, 9246, 8215, 7053, 5781, 4417, 2984, 1504, 0, -1504, -2984, -4417, -5781, -7053, -8215,
    -9246, -10132, -10858, -11413, -11787, -11976, -11976, -11787, -11413, -10858, -10132, -9246, -8215, -7053, -5781,
    -4417, -2984, -1504 };
static void wavefmt(BYTE *wf, DWORD rate) {
    memset(wf, 0, 20);
    *(WORD *)wf = 1; *(WORD *)(wf + 2) = 1; *(DWORD *)(wf + 4) = rate; *(DWORD *)(wf + 8) = rate * 2;
    *(WORD *)(wf + 12) = 2; *(WORD *)(wf + 14) = 16;
}
static UINT play(DWORD rate, int samples) {
    DWORD wfw[5];
    BYTE *wf = (BYTE *)wfw;
    DWORD hdr[8];
    HANDLE wo = NULL;
    UINT r;
    int t;
    if (!p_waveOutOpen) return 9999;
    wavefmt(wf, rate);
    r = p_waveOutOpen(&wo, 0xFFFFFFFFu, wf, 0, 0, 0);
    if (r) return r;
    memset(hdr, 0, sizeof hdr);
    hdr[0] = (DWORD)g_wave; hdr[1] = (DWORD)samples * 2;
    r = p_waveOutPrepareHeader(wo, hdr, 32);
    if (!r) r = p_waveOutWrite(wo, hdr, 32);
    for (t = 0; !r && !(hdr[4] & 1) && t < 200; t++) __imp_Sleep(50);  /* WHDR_DONE */
    p_waveOutReset(wo);
    p_waveOutUnprepareHeader(wo, hdr, 32);
    p_waveOutClose(wo);
    return r;
}
static void job_tone(int arg) {
    UINT r;
    (void)arg;
    for (int i = 0; i < 88200; i++) g_wave[i] = g_sine[i % 50];
    r = play(44100, 88200);
    if (r) { TRES(T_TONE, L"failed (code %u)", r); LOG(LV_ERR, L"Audio out test failed, code %u", r); }
    else { TRES(T_TONE, L"played - did you hear an 882 Hz beep?"); LOG(LV_OK, L"Audio out: 2 s tone played"); }
}
static void job_mic(int arg) {
    DWORD wfw[5];
    BYTE *wf = (BYTE *)wfw;
    DWORD hdr[8];
    HANDLE wi = NULL;
    UINT r;
    int t, peak = 0, n;
    (void)arg;
    if (!p_waveInOpen) { TRES(T_MIC, L"no recording API"); return; }
    wavefmt(wf, 16000);
    r = p_waveInOpen(&wi, 0xFFFFFFFFu, wf, 0, 0, 0);
    if (r) { TRES(T_MIC, L"no input device (code %u)", r); LOG(LV_WARN, L"Mic test: waveInOpen code %u", r); return; }
    memset(g_wave, 0, 96000);
    memset(hdr, 0, sizeof hdr);
    hdr[0] = (DWORD)g_wave; hdr[1] = 48000 * 2;
    r = p_waveInPrepareHeader(wi, hdr, 32);
    if (!r) r = p_waveInAddBuffer(wi, hdr, 32);
    if (!r) r = p_waveInStart(wi);
    STATUS(L"Recording 3 s - speak now");
    for (t = 0; !r && !(hdr[4] & 1) && t < 100; t++) __imp_Sleep(50);
    p_waveInReset(wi);
    n = (int)hdr[2] / 2;
    p_waveInUnprepareHeader(wi, hdr, 32);
    p_waveInClose(wi);
    if (r) { TRES(T_MIC, L"recording failed (code %u)", r); return; }
    for (t = 0; t < n; t++) { int v = g_wave[t] < 0 ? -g_wave[t] : g_wave[t]; if (v > peak) peak = v; }
    STATUS(L"Playing back");
    play(16000, n);
    TRES(T_MIC, L"%d samples, peak level %d%% %s", n, peak * 100 / 32768, peak < 300 ? L"(silent?)" : L"");
    LOG(peak < 300 ? LV_WARN : LV_OK, L"Mic test: %d samples recorded, peak %d of 32767", n, peak);
}

static int com_names(WCHAR names[][16], int max) {      /* COM ports from drivers + COM0..COM9 */
    int n = 0, i, j, dup;
    WCHAR t[16];
    for (i = 0; i < g_ndev && n < max; i++)
        if (wstarts_i(g_dev[i].name, L"COM")) wcpy(names[n++], g_dev[i].name, 16);
    for (i = 0; i <= 9 && n < max; i++) {
        __imp_wsprintfW(t, L"COM%d:", i);
        for (j = dup = 0; j < n; j++) if (wieq(names[j], t)) dup = 1;
        if (!dup && exists(t)) wcpy(names[n++], t, 16);
    }
    return n;
}
static void set_probe(const WCHAR *name, const WCHAR *txt) {
    for (int i = 0; i < g_ndev; i++) if (wieq(g_dev[i].name, name)) wcpy(g_dev[i].probe, txt, 64);
}
static void job_com(int arg) {
    WCHAR names[24][16], res[64];
    DWORD dcbw[20];
    BYTE *dcb = (BYTE *)dcbw;
    int n, i, free_ = 0;
    (void)arg;
    n = com_names(names, 24);
    for (i = 0; i < n; i++) {
        HANDLE h = __imp_CreateFileW(names[i], GENERIC_READ | GENERIC_WRITE, 0, NULL, 3, 0, NULL);
        if (h == INVALID_HANDLE) {
            __imp_wsprintfW(res, L"in use or no access (error %u)", __imp_GetLastError());
        } else {
            memset(dcb, 0, sizeof dcbw);
            *(DWORD *)dcb = 28;
            if (p_GetCommState && p_GetCommState(h, dcb)) __imp_wsprintfW(res, L"free, set to %u baud", *(DWORD *)(dcb + 4));
            else wcpy(res, L"free", 64);
            __imp_CloseHandle(h);
            free_++;
        }
        set_probe(names[i], res);
        LOG(LV_INFO, L"%s %s", names[i], res);
    }
    TRES(T_COM, L"%d ports, %d free, %d busy (details in Log / I/O)", n, free_, n - free_);
}
static BYTE g_sniff[8192];
static void job_sniff(int arg) {
    WCHAR names[24][16], p[MAXP], prev[70];
    DWORD dcbw[20];
    BYTE *dcb = (BYTE *)dcbw;
    DWORD to[5], got;
    static const DWORD bauds[4] = { 4800, 9600, 38400, 115200 };
    int n, i, b, total, nmea_ports = 0, data_ports = 0;
    (void)arg;
    n = com_names(names, 24);
    path_join(p, g_outdir, L"serial");
    make_dirs(p);
    for (i = 0; i < n && !g_cancel; i++) {
        HANDLE h = __imp_CreateFileW(names[i], GENERIC_READ, 0, NULL, 3, 0, NULL);
        if (h == INVALID_HANDLE) { LOG(LV_INFO, L"%s busy (used by another program) - skipped", names[i]); continue; }
        to[0] = 0xFFFFFFFFu; to[1] = to[2] = to[3] = to[4] = 0;   /* return immediately with what is there */
        if (p_SetCommTimeouts) p_SetCommTimeouts(h, to);
        total = 0;
        for (b = 0; b < 4 && !g_cancel && total < 64; b++) {
            memset(dcb, 0, sizeof dcbw);
            *(DWORD *)dcb = 28;
            if (p_GetCommState && p_GetCommState(h, dcb) && p_SetCommState) { *(DWORD *)(dcb + 4) = bauds[b]; p_SetCommState(h, dcb); }
            STATUS(L"Listening on %s at %u baud", names[i], bauds[b]);
            total = 0;
            for (int t = 0; t < 30 && total < (int)sizeof g_sniff - 512; t++) {
                got = 0;
                if (__imp_ReadFile(h, g_sniff + total, 512, &got, NULL)) total += (int)got;
                __imp_Sleep(50);
            }
        }
        __imp_CloseHandle(h);
        if (total) {
            HANDLE f;
            int k, nm = 0;
            WCHAR fn[MAXP], clean[16];
            wcpy(clean, names[i], 16);
            if (clean[wlen(clean) - 1] == ':') clean[wlen(clean) - 1] = 0;
            __imp_wsprintfW(fn, L"%s\\serial\\%s_%ubaud.bin", g_outdir, clean, bauds[b - 1]);
            f = fopen_w(fn, 0);
            if (f != INVALID_HANDLE) { __imp_WriteFile(f, g_sniff, total, &got, NULL); __imp_CloseHandle(f); }
            for (k = 0; k + 2 < total; k++) if (g_sniff[k] == '$' && g_sniff[k + 1] == 'G') nm++;
            for (k = 0; k < 60 && k < total; k++) prev[k] = (g_sniff[k] >= 32 && g_sniff[k] < 127) ? g_sniff[k] : '.';
            prev[k] = 0;
            data_ports++;
            if (nm) nmea_ports++;
            LOG(LV_OK, L"%s: %d bytes at %u baud%s  \"%s\"", names[i], total, bauds[b - 1], nm ? L" - GPS NMEA data!" : L"", prev);
            set_probe(names[i], nm ? L"GPS NMEA data seen" : L"data seen (saved to SD)");
        } else LOG(LV_INFO, L"%s: free but silent", names[i]);
    }
    TRES(T_SNIFF, L"%d ports sent data, %d with GPS NMEA (files in serial folder)", data_ports, nmea_ports);
}
static int g_vhint;
static void video_mod_cb(const WCHAR *path, DWORD size, void *ctx) {
    static const WCHAR *const kw[] = { L"cam", L"video", L"tvd", L"avin", L"cvbs", L"capture", L"back", L"rear", L"quartz", L"dshow", L"overlay", L"vin", 0 };
    (void)size;
    for (int i = 0; kw[i]; i++)
        if (whas_i(wbase(path), kw[i])) { LOG(LV_INFO, L"Video hint: %s loads %s", (WCHAR *)ctx, path); g_vhint++; return; }
}
static void job_video(int arg) {
    static const WCHAR *const extra[] = { L"CAM1:", L"CAM2:", L"VIN1:", L"TVD1:", L"CIF1:", L"AVI1:", L"VDI1:", L"CAP1:", 0 };
    WCHAR names[32][24];
    Proc procs[MAXPROC];
    int n = 0, i, open_ok = 0, np, nd;
    (void)arg;
    for (i = 0; i < g_ndev && n < 24; i++) if (g_dev[i].cat == C_VIDEO) wcpy(names[n++], g_dev[i].name, 24);
    nd = n;
    for (i = 0; extra[i] && n < 32; i++) {
        int j, dup = 0;
        for (j = 0; j < n; j++) if (wieq(names[j], extra[i])) dup = 1;   /* already listed as a running driver */
        if (!dup) wcpy(names[n++], extra[i], 24);
    }
    for (i = 0; i < n; i++) {
        HANDLE h = __imp_CreateFileW(names[i], 0, 3, NULL, 3, 0, NULL);   /* no read/write: just ask the driver */
        if (h != INVALID_HANDLE) { __imp_CloseHandle(h); open_ok++; LOG(LV_OK, L"Video candidate %s answers", names[i]); set_probe(names[i], L"driver answers"); }
        else if (i < nd || __imp_GetLastError() != 2) LOG(LV_INFO, L"Video candidate %s: error %u", names[i], __imp_GetLastError());
    }
    g_vhint = 0;
    np = snap_procs(procs, MAXPROC);
    for (i = 0; i < np && !g_cancel; i++) for_modules(procs[i].pid, video_mod_cb, procs[i].name);
    TRES(T_VIDEO, L"%d video drivers answer, %d video DLL hints (see Log)", open_ok, g_vhint);
}
static BYTE g_iobuf[65536];
static void job_storage(int arg) {
    WCHAR p[MAXP];
    DWORD t0, tw, tr, w;
    HANDLE f;
    int i;
    (void)arg;
    path_join(p, g_outdir, L"speedtest.tmp");
    for (i = 0; i < (int)sizeof g_iobuf; i++) g_iobuf[i] = (BYTE)i;
    f = fopen_w(p, 0);
    if (f == INVALID_HANDLE) { TRES(T_STORAGE, L"cannot write to %s", g_outdir); LOGERR(L"Storage test write"); return; }
    t0 = __imp_GetTickCount();
    for (i = 0; i < 64; i++) __imp_WriteFile(f, g_iobuf, sizeof g_iobuf, &w, NULL);   /* 4 MB */
    __imp_CloseHandle(f);
    tw = __imp_GetTickCount() - t0 + 1;
    f = fopen_r(p);
    t0 = __imp_GetTickCount();
    for (i = 0; i < 64 && f != INVALID_HANDLE; i++) __imp_ReadFile(f, g_iobuf, sizeof g_iobuf, &w, NULL);
    if (f != INVALID_HANDLE) __imp_CloseHandle(f);
    tr = __imp_GetTickCount() - t0 + 1;
    __imp_DeleteFileW(p);
    TRES(T_STORAGE, L"SD write %u KB/s, read %u KB/s", 4096u * 1000u / tw, 4096u * 1000u / tr);
    LOG(LV_OK, L"Storage test on %s: write %u KB/s, read %u KB/s", g_outroot, 4096u * 1000u / tw, 4096u * 1000u / tr);
}

/* ---------------- file preview: text, hex and program (PE) info ---------------- */
static void preview_text(const WCHAR *path) {
    HANDLE f = fopen_r(path);
    static BYTE buf[65536];
    WCHAR line[310];
    int n, i, ll = 0, lines = 0, wide;
    if (f == INVALID_HANDLE) { add_line(K_ERR, L"Cannot open file", NULL, 0); return; }
    n = read_at(f, 0, buf, sizeof buf - 2);
    __imp_CloseHandle(f);
    wide = n >= 2 && buf[0] == 0xFF && buf[1] == 0xFE;
    for (i = wide ? 2 : 0; i < n && lines < 1800;) {
        WCHAR c;
        if (wide) { if (i + 1 >= n) break; c = (WCHAR)(buf[i] | (buf[i + 1] << 8)); i += 2; }
        else if (buf[i] < 0x80) c = buf[i++];
        else if ((buf[i] & 0xE0) == 0xC0 && i + 1 < n) { c = (WCHAR)(((buf[i] & 31) << 6) | (buf[i + 1] & 63)); i += 2; }
        else if ((buf[i] & 0xF0) == 0xE0 && i + 2 < n) { c = (WCHAR)(((buf[i] & 15) << 12) | ((buf[i + 1] & 63) << 6) | (buf[i + 2] & 63)); i += 3; }
        else { c = buf[i++]; }                           /* ANSI fallback */
        if (c == '\r') continue;
        if (c == '\n' || ll >= 300) { line[ll] = 0; add_line(K_MONO, line, NULL, 0); lines++; ll = 0; if (c == '\n') continue; }
        line[ll++] = c == '\t' ? ' ' : c;
    }
    if (ll) { line[ll] = 0; add_line(K_MONO, line, NULL, 0); }
    if (n == (int)sizeof buf - 2) add_line(K_DIM, L"(only the first 64 KB shown)", NULL, 0);
}
static void preview_hex(const WCHAR *path, DWORD from) {
    HANDLE f = fopen_r(path);
    static BYTE buf[4096];
    WCHAR line[100], t[8];
    int n, i, j;
    if (f == INVALID_HANDLE) { add_line(K_ERR, L"Cannot open file", NULL, 0); return; }
    n = read_at(f, from, buf, sizeof buf);
    __imp_CloseHandle(f);
    for (i = 0; i < n; i += 16) {
        __imp_wsprintfW(line, L"%08X  ", from + i);
        for (j = 0; j < 16; j++) { if (i + j < n) __imp_wsprintfW(t, L"%02X ", buf[i + j]); else wcpy(t, L"   ", 8); wcat(line, t, 100); }
        wcat(line, L" ", 100);
        for (j = 0; j < 16 && i + j < n; j++) { t[0] = (buf[i + j] >= 32 && buf[i + j] < 127) ? buf[i + j] : '.'; t[1] = 0; wcat(line, t, 100); }
        add_line(K_MONO, line, NULL, 0);
    }
}
static DWORD rd32(const BYTE *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((DWORD)p[3] << 24); }
static WORD rd16(const BYTE *p) { return (WORD)(p[0] | (p[1] << 8)); }
typedef struct { DWORD va, vsize, raw, rawsize; } Sect;
static Sect g_sect[24];
static int g_nsect;
static DWORD rva2off(DWORD rva) {
    for (int i = 0; i < g_nsect; i++) {
        DWORD sz = g_sect[i].vsize > g_sect[i].rawsize ? g_sect[i].vsize : g_sect[i].rawsize;
        if (rva >= g_sect[i].va && rva < g_sect[i].va + sz) return g_sect[i].raw + (rva - g_sect[i].va);
    }
    return rva;
}
static void ascii_w(WCHAR *o, const BYTE *s, int max) { int i; for (i = 0; i < max - 1 && s[i]; i++) o[i] = s[i]; o[i] = 0; }
static void preview_pe(const WCHAR *path) {
    static BYTE h[4096];
    static const WCHAR *const rtn[25] = { L"?", L"cursor", L"BITMAP", L"icon", L"menu", L"DIALOG", L"string", L"fontdir",
        L"font", L"accel", L"rcdata", L"msgtable", L"cursor-group", L"?", L"icon-group", L"?", L"version", L"dlginclude",
        L"?", L"plugplay", L"vxd", L"anicursor", L"aniicon", L"html", L"manifest" };
    HANDLE f = fopen_r(path);
    WCHAR line[400], name[80];
    DWORD pe, opt, nsec, imp, res, total = 0;
    int i;
    if (f == INVALID_HANDLE) return;
    if (read_at(f, 0, h, sizeof h) < 512 || h[0] != 'M' || h[1] != 'Z') { __imp_CloseHandle(f); return; }
    pe = rd32(h + 0x3C);
    if (pe > 3800 || h[pe] != 'P' || h[pe + 1] != 'E') { __imp_CloseHandle(f); return; }
    opt = pe + 24;
    nsec = rd16(h + pe + 6);
    add_line(K_HEAD, L"Program file (PE)", NULL, 0);
    __imp_wsprintfW(line, L"Machine 0x%04X (0x01C0 ARM, 0x01C2 Thumb), subsystem %u (9 = CE GUI), OS %u.%u, image base 0x%08X",
                    rd16(h + pe + 4), rd16(h + opt + 68), rd16(h + opt + 40), rd16(h + opt + 42), rd32(h + opt + 28));
    add_line(K_TEXT, line, NULL, 0);
    g_nsect = 0;
    for (i = 0; i < (int)nsec && i < 24; i++) {
        BYTE *s = h + opt + rd16(h + pe + 20) + i * 40;
        if (s + 40 > h + sizeof h) break;
        g_sect[i].vsize = rd32(s + 8); g_sect[i].va = rd32(s + 12);
        g_sect[i].rawsize = rd32(s + 16); g_sect[i].raw = rd32(s + 20);
        ascii_w(name, s, 9);
        __imp_wsprintfW(line, L"Section %s  rva 0x%X  size %u", name, g_sect[i].va, g_sect[i].vsize);
        add_line(K_DIM, line, NULL, 0);
        g_nsect++;
    }
    imp = rd32(h + opt + 104);
    res = rd32(h + opt + 112);
    if (res) {                                           /* resource summary: bitmaps, dialogs = UI layout */
        BYTE dir[16], ent[8], sub[16];
        DWORD base = rva2off(res);
        if (read_at(f, base, dir, 16) == 16) {
            int ne = rd16(dir + 12) + rd16(dir + 14);
            add_line(K_HEAD, L"Resources inside the file", NULL, 0);
            for (i = 0; i < ne && i < 40; i++) {
                if (read_at(f, base + 16 + i * 8, ent, 8) < 8) break;
                DWORD id = rd32(ent), off = rd32(ent + 4) & 0x7FFFFFFF;
                int cnt = 0;
                if (read_at(f, base + off, sub, 16) == 16) cnt = rd16(sub + 12) + rd16(sub + 14);
                if (id & 0x80000000u) __imp_wsprintfW(line, L"custom type: %d items", cnt);
                else __imp_wsprintfW(line, L"%s: %d items", id < 25 ? rtn[id] : L"type", cnt);
                add_line(id == 2 || id == 5 ? K_OK : K_TEXT, line, NULL, 0);
            }
            add_line(K_DIM, L"BITMAP = images, DIALOG = screens with control positions (both can be modified)", NULL, 0);
            add_line(K_BTN, L"Save resources to SD", L"images, dialogs, texts", 107 /* R_RES */);
        }
    }
    if (imp) {
        BYTE d[20], nb[72];
        DWORD dpos = rva2off(imp);
        add_line(K_HEAD, L"Imported DLLs and functions", NULL, 0);
        for (i = 0; i < 64 && total < 1500; i++) {
            DWORD thunk, tpos, e;
            int k;
            if (read_at(f, dpos + i * 20, d, 20) < 20 || !rd32(d + 12)) break;
            memset(nb, 0, sizeof nb);
            read_at(f, rva2off(rd32(d + 12)), nb, 64);
            ascii_w(name, nb, 64);
            add_line(K_OK, name, NULL, 0);
            thunk = rd32(d) ? rd32(d) : rd32(d + 16);
            tpos = rva2off(thunk);
            line[0] = 0;
            for (k = 0; k < 400; k++) {
                if (read_at(f, tpos + k * 4, &e, 4) < 4 || !e) break;
                if (e & 0x80000000u) __imp_wsprintfW(name, L"#%u", e & 0xFFFF);
                else { memset(nb, 0, sizeof nb); read_at(f, rva2off(e) + 2, nb, 64); ascii_w(name, nb, 64); }
                if (wlen(line) + wlen(name) > 90) { add_line(K_DIM, line, NULL, 0); line[0] = 0; }
                if (line[0]) wcat(line, L", ", 400);
                wcat(line, name, 400);
                total++;
            }
            if (line[0]) add_line(K_DIM, line, NULL, 0);
        }
    }
    __imp_CloseHandle(f);
}

/* ---------------- resources inside a program: images, dialogs (screen layouts), strings ----------------
   Saves every resource of an exe/dll to <outdir>\resources\<file name>\ with _list.txt and index.html.
   1st way: read the file's resource directory. 2nd way (ROM modules that can't be read as files):
   load it as a data file and ask for BITMAP / RCDATA / ICON ids 1..4000. */
static BYTE g_resbuf[65536];
static HANDLE g_reslist = INVALID_HANDLE, g_reshtml = INVALID_HANDLE;
static WCHAR g_resdir[MAXP];
static const WCHAR *res_type_name(DWORD t) {
    switch (t) { case 1: return L"cursor"; case 2: return L"bitmap"; case 3: return L"icon"; case 4: return L"menu";
                 case 5: return L"dialog"; case 6: return L"string"; case 10: return L"rcdata"; case 14: return L"icongroup";
                 case 16: return L"version"; case 23: return L"html"; case 24: return L"manifest"; }
    return NULL;
}
static const WCHAR *res_ext(DWORD type, const BYTE *d, DWORD n) {
    if (type == 2) return L"bmp";
    if (n >= 4 && d[0] == 0x89 && d[1] == 'P' && d[2] == 'N' && d[3] == 'G') return L"png";
    if (n >= 2 && d[0] == 'B' && d[1] == 'M') return L"bmp";
    if (n >= 2 && d[0] == 0xFF && d[1] == 0xD8) return L"jpg";
    if (n >= 3 && d[0] == 'G' && d[1] == 'I' && d[2] == 'F') return L"gif";
    return L"bin";
}
/* opens the output file for one resource; first = its first bytes (for the type and the BMP header) */
static HANDLE res_begin(DWORD type, const WCHAR *tname, const WCHAR *idname, const BYTE *first, DWORD n, DWORD total, WCHAR *fname) {
    WCHAR p[MAXP], line[200], tn[16];
    const WCHAR *ext = res_ext(type, first, n);
    HANDLE f;
    DWORD wr;
    if (!tname) { __imp_wsprintfW(tn, L"type%u", type); tname = tn; }
    __imp_wsprintfW(fname, L"%s_%s.%s", tname, idname, ext);
    path_join(p, g_resdir, fname);
    if (p_SetFileAttributesW && exists(p)) p_SetFileAttributesW(p, 0x80);
    f = fopen_w(p, 0);
    if (f == INVALID_HANDLE) { LOG(LV_ERR, L"Can't write %s", p); return f; }
    if (type == 2 && n >= 40) {                          /* BITMAP resource = BMP file without its 14-byte header */
        BYTE fh[14];
        DWORD bisz = rd32(first), bpp = rd16(first + 14), comp = rd32(first + 16), used = rd32(first + 32);
        DWORD pal = used ? used : (bpp <= 8 ? (1u << bpp) : 0), off = 14 + bisz + pal * 4 + (comp == 3 && bisz == 40 ? 12 : 0);
        memset(fh, 0, sizeof fh);
        fh[0] = 'B'; fh[1] = 'M';
        fh[2] = (BYTE)(total + 14); fh[3] = (BYTE)((total + 14) >> 8); fh[4] = (BYTE)((total + 14) >> 16); fh[5] = (BYTE)((total + 14) >> 24);
        fh[10] = (BYTE)off; fh[11] = (BYTE)(off >> 8);
        __imp_WriteFile(f, fh, 14, &wr, NULL);
    }
    __imp_wsprintfW(line, L"%s\t%u", fname, total);
    fputln(g_reslist, line);
    if (ext[0] != 'b' || ext[1] != 'i') {                /* an image: add it to the gallery */
        fput(g_reshtml, L"<figure><img src=\""); fput(g_reshtml, fname); fput(g_reshtml, L"\"><figcaption>");
        fput(g_reshtml, fname); fputln(g_reshtml, L"</figcaption></figure>");
        g_nresimg++;
    }
    g_nres++;
    return f;
}
static void res_open_outputs(const WCHAR *path) {
    WCHAR p[MAXP];
    path_join(g_resdir, g_outdir, L"resources");
    path_join(g_resdir, g_resdir, wbase(path));
    make_dirs(g_resdir);
    path_join(p, g_resdir, L"_list.txt");
    g_reslist = fopen_w(p, 0);
    fput(g_reslist, L"Resources of "); fputln(g_reslist, path);
    fputln(g_reslist, L"file<TAB>size in bytes   (bitmap/png/jpg/gif = images, dialog = screen layout, string = texts)");
    path_join(p, g_resdir, L"index.html");
    g_reshtml = fopen_w(p, 0);
    fput(g_reshtml, L"<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>Resources</title><style>"
                    L"body{background:#16181e;color:#ccd;font:13px sans-serif;margin:16px}"
                    L"figure{display:inline-block;margin:6px;background:#242832;border-radius:8px;padding:6px;vertical-align:top}"
                    L"img{max-width:360px;max-height:220px;background:repeating-conic-gradient(#3a3d46 0 25%,#2c2f37 0 50%) 0/16px 16px}"
                    L"</style></head><body><h2>Images inside ");
    fput(g_reshtml, path);
    fputln(g_reshtml, L"</h2>");
}
static void res_close_outputs(void) {
    if (g_reshtml != INVALID_HANDLE) { fputln(g_reshtml, L"</body></html>"); __imp_CloseHandle(g_reshtml); }
    if (g_reslist != INVALID_HANDLE) __imp_CloseHandle(g_reslist);
    g_reshtml = g_reslist = INVALID_HANDLE;
}
static int res_from_file(const WCHAR *path) {        /* returns resources saved, -1 if the file can't be read as a PE */
    BYTE h[1024], dir[16], e[8], d2[16], e2[8], d3[16], e3[8], de[16];
    Sect sec[24];
    int nsec = 0, i, j, k, n0 = g_nres;
    DWORD pe, opt, res, base, wr;
    HANDLE f = fopen_r(path);
    if (f == INVALID_HANDLE) return -1;
    if (read_at(f, 0, h, sizeof h) < 512 || h[0] != 'M' || h[1] != 'Z' || (pe = rd32(h + 0x3C)) > 900 || h[pe] != 'P' || h[pe + 1] != 'E') {
        __imp_CloseHandle(f); return -1;
    }
    opt = pe + 24;
    for (i = 0; i < rd16(h + pe + 6) && i < 24; i++) {
        BYTE *s = h + opt + rd16(h + pe + 20) + i * 40;
        if (s + 40 > h + sizeof h) break;
        sec[i].vsize = rd32(s + 8); sec[i].va = rd32(s + 12); sec[i].rawsize = rd32(s + 16); sec[i].raw = rd32(s + 20);
        nsec++;
    }
    #define R2O(rva) ({ DWORD _r = (rva), _o = _r; for (int _i = 0; _i < nsec; _i++) { DWORD _z = sec[_i].vsize > sec[_i].rawsize ? sec[_i].vsize : sec[_i].rawsize; \
                        if (_r >= sec[_i].va && _r < sec[_i].va + _z) { _o = sec[_i].raw + (_r - sec[_i].va); break; } } _o; })
    res = rd32(h + opt + 112);
    if (!res) { __imp_CloseHandle(f); return 0; }
    base = R2O(res);
    if (read_at(f, base, dir, 16) < 16) { __imp_CloseHandle(f); return 0; }
    for (i = 0; i < rd16(dir + 12) + rd16(dir + 14) && i < 64 && !g_cancel; i++) {          /* level 1: type */
        DWORD type, o2;
        if (read_at(f, base + 16 + i * 8, e, 8) < 8) break;
        type = rd32(e); o2 = rd32(e + 4) & 0x7FFFFFFF;
        if (read_at(f, base + o2, d2, 16) < 16) continue;
        for (j = 0; j < rd16(d2 + 12) + rd16(d2 + 14) && j < 5000 && !g_cancel; j++) {    /* level 2: name / id */
            WCHAR idn[40];
            DWORD id, o3;
            if (read_at(f, base + o2 + 16 + j * 8, e2, 8) < 8) break;
            id = rd32(e2); o3 = rd32(e2 + 4) & 0x7FFFFFFF;
            if (id & 0x80000000u) {                     /* named resource: length-prefixed UTF-16 name */
                BYTE nb[66]; int L, c;
                memset(nb, 0, sizeof nb);
                read_at(f, base + (id & 0x7FFFFFFF), nb, 64);
                L = rd16(nb); if (L > 30) L = 30;
                for (c = 0; c < L; c++) { WCHAR ch = rd16(nb + 2 + c * 2); idn[c] = (ch == '\\' || ch == '/' || ch == ':' || ch == '*' || ch == '?' || ch < 32) ? '_' : ch; }
                idn[L] = 0;
            } else __imp_wsprintfW(idn, L"%u", id);
            if (read_at(f, base + o3, d3, 16) < 16) continue;
            for (k = 0; k < rd16(d3 + 12) + rd16(d3 + 14) && k < 4; k++) {                  /* level 3: language */
                DWORD drva, dsz, off, done = 0, got;
                WCHAR fname[80], idl[48];
                HANDLE o;
                if (read_at(f, base + o3 + 16 + k * 8, e3, 8) < 8) break;
                if (read_at(f, base + (rd32(e3 + 4) & 0x7FFFFFFF), de, 16) < 16) continue;
                drva = rd32(de); dsz = rd32(de + 4);
                if (!dsz || dsz > 16u * 1024 * 1024) continue;
                off = R2O(drva);
                got = (DWORD)read_at(f, off, g_resbuf, dsz < sizeof g_resbuf ? dsz : sizeof g_resbuf);
                if (k) __imp_wsprintfW(idl, L"%s_%u", idn, rd32(e3)); else wcpy(idl, idn, 48);
                o = res_begin(type, res_type_name(type), idl, g_resbuf, got, dsz, fname);
                if (o == INVALID_HANDLE) continue;
                while (got && done < dsz) {
                    __imp_WriteFile(o, g_resbuf, got, &wr, NULL);
                    done += got;
                    if (done >= dsz) break;
                    got = (DWORD)read_at(f, off + done, g_resbuf, dsz - done < sizeof g_resbuf ? dsz - done : sizeof g_resbuf);
                }
                __imp_CloseHandle(o);
            }
            if ((g_nres & 31) == 0) STATUS(L"%s: %d resources", wbase(path), g_nres);
        }
    }
    #undef R2O
    __imp_CloseHandle(f);
    return g_nres - n0;
}
static int res_from_module(const WCHAR *path) {      /* fallback: let the loader map it, look up numbered ids */
    static const DWORD types[] = { 2, 10, 3, 5, 0 };
    HANDLE m;
    int n0 = g_nres, t;
    DWORD id, wr;
    if (!p_LoadLibraryExW || !p_FindResourceW || !p_LoadResource || !p_SizeofResource) return 0;
    m = p_LoadLibraryExW(path, NULL, 2 /* LOAD_LIBRARY_AS_DATAFILE */);
    if (!m) { LOG(LV_WARN, L"%s: can't be loaded as data either (error %u)", path, __imp_GetLastError()); return 0; }
    for (t = 0; types[t] && !g_cancel; t++)
        for (id = 1; id <= 4000 && !g_cancel; id++) {
            HANDLE r = p_FindResourceW(m, (const WCHAR *)(DWORD)id, (const WCHAR *)types[t]), g, o;
            DWORD sz;
            const BYTE *d;
            WCHAR idn[16], fname[80];
            if (!r) continue;
            sz = p_SizeofResource(m, r);
            g = p_LoadResource(m, r);
            d = (const BYTE *)g;                          /* on CE, LockResource is the handle itself */
            if (!d || !sz) continue;
            __imp_wsprintfW(idn, L"%u", id);
            o = res_begin(types[t], res_type_name(types[t]), idn, d, sz, sz, fname);
            if (o != INVALID_HANDLE) { __imp_WriteFile(o, (void *)d, sz, &wr, NULL); __imp_CloseHandle(o); }
        }
    if (p_FreeLibrary) p_FreeLibrary(m);
    return g_nres - n0;
}
static int extract_res(const WCHAR *path) {          /* returns resources saved */
    int n, nimg0;
    g_nres = 0; nimg0 = g_nresimg = 0;
    res_open_outputs(path);
    n = res_from_file(path);
    if (n < 0) LOG(LV_INFO, L"%s can't be read as a file (ROM module?) - loading it as data instead", path);
    if (n <= 0) n = res_from_module(path);
    res_close_outputs();
    LOG(n > 0 ? LV_OK : LV_WARN, L"Resources of %s: %d saved (%d images) -> %s", wbase(path), n, g_nresimg - nimg0, g_resdir);
    return n;
}
static WCHAR g_res_path[MAXP];
static void job_extract_res(int arg) { (void)arg; extract_res(g_res_path); }
