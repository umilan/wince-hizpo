/*
 * host.js - simulated Windows CE 6.0 head unit for the CE Probe browser preview.
 *
 * The wasm module (preview/sim.c) is the real CE Probe code. Everything it asks Windows CE for
 * is answered here: GDI drawing on a canvas, files (an in-memory file system with sample
 * content), registry, processes, windows, timers and threads. Hardware data is SAMPLE data,
 * not read from the car. When CE Probe is hidden or closed, a stand-in "car UI" is shown; it
 * draws its images from the simulated flash, so replacing an image with CE Probe changes it.
 */
"use strict";
const CEPreview = (() => {
  const S = 2;                       // render scale (crisp on retina); app coordinates stay 800x480
  const W = 800, H = 480;
  const APP_HWND = 0x1000, DESKTOP = 0x10;
  const INVALID = -1;
  const enc = new TextEncoder();

  let shell = {};                    // callbacks into the page: toast(msg), state(), fsChanged()
  let wasmModule = null, M = null;   // M = current app instance { exports, memory }
  let display, dctx;                 // on-screen canvas
  let appCanvas;                     // CE Probe's window surface
  let lastError = 0, sleepOff = 37 * 60000;          // the unit has been on for a while

  /* ================= memory helpers ================= */
  const dv = () => new DataView(M.memory.buffer);
  const u8 = () => new Uint8Array(M.memory.buffer);
  const rd32 = (p) => dv().getUint32(p, true);
  const rdi32 = (p) => dv().getInt32(p, true);
  const wr32 = (p, v) => { if (p) dv().setUint32(p, v >>> 0, true); };
  const wr16 = (p, v) => { if (p) dv().setUint16(p, v & 0xffff, true); };
  function wstr(p, n = -1) {
    if (!p) return "";
    const m = dv(); let s = "";
    for (let i = 0; n < 0 || i < n; i++) { const c = m.getUint16(p + i * 2, true); if (!c) break; s += String.fromCharCode(c); }
    return s;
  }
  function putw(p, s, max) {         // write s (truncated to max-1 chars) + NUL; returns chars written
    if (!p || max <= 0) return 0;
    const n = Math.min(s.length, max - 1), m = dv();
    for (let i = 0; i < n; i++) m.setUint16(p + i * 2, s.charCodeAt(i), true);
    m.setUint16(p + n * 2, 0, true);
    return n;
  }
  const rgb = (c) => `rgb(${c & 255},${(c >> 8) & 255},${(c >> 16) & 255})`;
  const fail = (e) => { lastError = e; return 0; };

  /* ================= file system ================= */
  // node: { name, dir, attr, kids: Map(lower -> node), data: Uint8Array, size, mtime, ro }
  const mkdirNode = (name, attr = 0x10) => ({ name, dir: true, attr, kids: new Map(), mtime: Date.now() });
  let root = mkdirNode("", 0x10);
  const images = new Map();          // node -> ImageBitmap (decoded image files)

  const split = (p) => p.replace(/\//g, "\\").split("\\").filter((x) => x && x !== ".");
  function lookup(p) {
    let n = root;
    for (const part of split(p)) {
      if (part === "..") return null;
      if (!n.dir) return null;
      n = n.kids.get(part.toLowerCase());
      if (!n) return null;
    }
    return n;
  }
  function parentOf(p) { const s = split(p); const name = s.pop(); return { dir: lookup("\\" + s.join("\\")), name }; }
  function readOnly(p) { const s = split(p); return s.length > 0 && s[0].toLowerCase() === "windows"; }
  function mkdirs(p) {
    let n = root;
    for (const part of split(p)) {
      let k = n.kids.get(part.toLowerCase());
      if (!k) { k = mkdirNode(part); n.kids.set(part.toLowerCase(), k); }
      n = k;
    }
    return n;
  }
  function putFile(p, data, opts = {}) {
    const { dir, name } = (() => { const s = split(p); const nm = s.pop(); return { dir: mkdirs("\\" + s.join("\\")), name: nm }; })();
    const bytes = typeof data === "string" ? enc.encode(data) : data;
    const node = { name, dir: false, attr: opts.attr || 0x20, data: bytes, size: bytes.length, mtime: opts.mtime || Date.now() };
    dir.kids.set(name.toLowerCase(), node);
    return node;
  }
  const fileBytes = (n) => n.data.subarray(0, n.size);
  const isImageName = (n) => /\.(png|jpe?g|gif|bmp|ico)$/i.test(n);
  async function decodeNode(node) {
    try {
      const bmp = await createImageBitmap(new Blob([fileBytes(node)]));
      images.set(node, bmp);
      return bmp;
    } catch (e) { images.delete(node); return null; }
  }
  function fsChanged() { if (shell.fsChanged) shell.fsChanged(); if (!appVisible()) present(); }

  const handles = new Map();
  let nextHandle = 0x100;
  const newHandle = (o) => { const h = nextHandle++; handles.set(h, o); return h; };

  // FILETIME helpers (100 ns since 1601)
  const EPOCH_DIFF = 11644473600000n;
  function writeFT(p, ms) { const t = (BigInt(Math.floor(ms)) + EPOCH_DIFF) * 10000n; wr32(p, Number(t & 0xffffffffn)); wr32(p + 4, Number(t >> 32n)); }
  function writeST(p, d) {
    [d.getFullYear(), d.getMonth() + 1, d.getDay(), d.getDate(), d.getHours(), d.getMinutes(), d.getSeconds(), d.getMilliseconds()]
      .forEach((v, i) => wr16(p + i * 2, v));
  }

  // serial ports: COM1 (car MCU) and COM3 (Bluetooth) are held by the car app; COM2 is GPS
  const COM = { "com1:": "busy", "com2:": "gps", "com3:": "busy" };
  // simulated GPS: a fixed point, or a drive along gps.track ([[lat, lon], ...] at gps.kmh); 1 fix a second
  const gps = { lat: 48.221733, lon: 17.114567, kmh: 0, course: 0, track: null, t0: 0 };
  function gpsNow() {
    const tr = gps.track;
    if (!tr || tr.length < 2) return gps;
    if (!gps.t0) gps.t0 = Date.now();
    const kx = 111320 * Math.cos(tr[0][0] * Math.PI / 180), ky = 111320, kmh = gps.kmh || 50;
    let left = (Date.now() - gps.t0) / 1000 * kmh / 3.6;
    for (let i = 0; i + 1 < tr.length; i++) {
      const dx = (tr[i + 1][1] - tr[i][1]) * kx, dy = (tr[i + 1][0] - tr[i][0]) * ky, L = Math.hypot(dx, dy);
      if (left <= L || i + 2 === tr.length) {
        const t = L ? Math.min(1, left / L) : 1;
        return { lat: tr[i][0] + (tr[i + 1][0] - tr[i][0]) * t, lon: tr[i][1] + (tr[i + 1][1] - tr[i][1]) * t,
                 kmh: t >= 1 ? 0 : kmh, course: (Math.atan2(dx, dy) * 180 / Math.PI + 360) % 360 };
      }
      left -= L;
    }
    return gps;
  }
  function nmea() {
    const d = new Date(), p = gpsNow(), hh = String(d.getUTCHours()).padStart(2, "0"), mm = String(d.getUTCMinutes()).padStart(2, "0"), ss = String(d.getUTCSeconds()).padStart(2, "0");
    const dm = (v, w) => { const a = Math.abs(v), g = Math.floor(a), m = (a - g) * 60; return String(g).padStart(w, "0") + m.toFixed(4).padStart(7, "0"); };
    const ck = (b) => { let c = 0; for (const ch of b) c ^= ch.charCodeAt(0); return "$" + b + "*" + c.toString(16).toUpperCase().padStart(2, "0") + "\r\n"; };
    const pos = `${dm(p.lat, 2)},${p.lat < 0 ? "S" : "N"},${dm(p.lon, 3)},${p.lon < 0 ? "W" : "E"}`;
    return ck(`GPRMC,${hh}${mm}${ss}.000,A,${pos},${(p.kmh / 1.852).toFixed(2)},${p.course.toFixed(2)},031226,,,A`) +
           ck(`GPGGA,${hh}${mm}${ss}.000,${pos},1,07,1.2,140.0,M,43.0,M,,`);
  }

  const FS = {
    CreateFileW(pp, acc, share, sa, disp, flags, tmpl) {
      const p = wstr(pp), lower = p.toLowerCase();
      if (/^[a-z]{3}\d:$/i.test(p)) {                        // stream drivers (COM1: ...)
        const c = COM[lower];
        if (!c) return lastError = 55, INVALID;
        if (c === "busy") return lastError = 32, INVALID;    // sharing violation: in use
        return newHandle({ com: c, baud: 4800 });
      }
      const write = (acc & 0x40000000) !== 0;
      let node = lookup(p);
      if (!write) {
        if (!node || node.dir) return lastError = 2, INVALID;
        return newHandle({ node, pos: 0 });
      }
      if (readOnly(p)) return lastError = 5, INVALID;
      if (node && node.dir) return lastError = 5, INVALID;
      if (node && disp === 1) return lastError = 80, INVALID;
      if (!node && disp === 3) return lastError = 2, INVALID;
      if (!node) {
        const { dir, name } = parentOf(p);
        if (!dir || !dir.dir) return lastError = 3, INVALID;
        node = { name, dir: false, attr: 0x20, data: new Uint8Array(256), size: 0, mtime: Date.now() };
        dir.kids.set(name.toLowerCase(), node);
      } else if (disp === 2 || disp === 5) node.size = 0;
      lastError = 0;
      return newHandle({ node, pos: 0, write: true });
    },
    ReadFile(h, buf, n, pgot) {
      const f = handles.get(h);
      if (!f) return fail(6);
      if (f.com) {                                           // GPS port answers with NMEA
        const due = f.com === "gps" && Date.now() - (f.last || 0) >= 1000;
        if (due) f.last = Date.now();
        const b = due ? enc.encode(nmea()).subarray(0, n) : new Uint8Array(0);
        u8().set(b, buf); wr32(pgot, b.length); return 1;
      }
      const avail = Math.max(0, Math.min(n, f.node.size - f.pos));
      u8().set(f.node.data.subarray(f.pos, f.pos + avail), buf);
      f.pos += avail; wr32(pgot, avail);
      return 1;
    },
    WriteFile(h, buf, n, pw) {
      const f = handles.get(h);
      if (!f || !f.write) return fail(5);
      const nd = f.node, end = f.pos + n;
      if (end > nd.data.length) { const g = new Uint8Array(Math.max(end, nd.data.length * 2)); g.set(nd.data.subarray(0, nd.size)); nd.data = g; }
      nd.data.set(u8().subarray(buf, buf + n), f.pos);
      f.pos = end; if (end > nd.size) nd.size = end;
      nd.mtime = Date.now(); f.dirty = true;
      wr32(pw, n); return 1;
    },
    SetFilePointer(h, off, phi, method) {
      const f = handles.get(h);
      if (!f || !f.node) return lastError = 6, 0xffffffff;
      const base = method === 0 ? 0 : method === 1 ? f.pos : f.node.size;
      f.pos = Math.max(0, base + off); lastError = 0;
      return f.pos;
    },
    GetFileSize(h) { const f = handles.get(h); return f && f.node ? f.node.size : 0xffffffff; },
    CloseHandle(h) {
      const f = handles.get(h);
      if (f) {
        handles.delete(h);
        if (f.dirty) { if (isImageName(f.node.name)) decodeNode(f.node); fsChanged(); }
      }
      return 1;
    },
    FindFirstFileW(pp, fd) {
      const p = wstr(pp), s = split(p), mask = s.pop() || "*";
      const dir = lookup("\\" + s.join("\\"));
      if (!dir || !dir.dir) return lastError = 3, INVALID;
      const re = new RegExp("^" + mask.replace(/[.+^${}()|[\]\\]/g, "\\$&").replace(/\*/g, ".*").replace(/\?/g, ".") + "$", "i");
      const list = [...dir.kids.values()].filter((k) => re.test(k.name));
      if (!list.length) return lastError = 18, INVALID;
      const h = newHandle({ find: list, i: 0 });
      writeFind(fd, list[0]);
      return h;
    },
    FindNextFileW(h, fd) {
      const f = handles.get(h);
      if (!f || !f.find) return fail(6);
      if (++f.i >= f.find.length) return fail(18);
      writeFind(fd, f.find[f.i]);
      return 1;
    },
    FindClose(h) { handles.delete(h); return 1; },
    CreateDirectoryW(pp) {
      const p = wstr(pp);
      if (lookup(p)) return fail(183);
      if (readOnly(p)) return fail(5);
      const { dir, name } = parentOf(p);
      if (!dir || !dir.dir) return fail(3);
      dir.kids.set(name.toLowerCase(), mkdirNode(name));
      return 1;
    },
    CopyFileW(ps, pd, failIfExists) {
      const s = lookup(wstr(ps)), d = wstr(pd);
      if (!s || s.dir) return fail(2);
      if (readOnly(d)) return fail(5);
      const old = lookup(d);
      if (old && failIfExists) return fail(80);
      if (old && old.dir) return fail(5);
      const { dir } = parentOf(d);
      if (!dir || !dir.dir) return fail(3);
      const n = putFile(d, fileBytes(s).slice(), { attr: s.attr & ~1, mtime: s.mtime });
      if (images.has(s)) images.set(n, images.get(s));
      fsChanged();
      return 1;
    },
    DeleteFileW(pp) {
      const p = wstr(pp), n = lookup(p);
      if (!n || n.dir) return fail(2);
      if (readOnly(p)) return fail(5);
      parentOf(p).dir.kids.delete(n.name.toLowerCase());
      images.delete(n); fsChanged();
      return 1;
    },
    FlushFileBuffers() { return 1; },
    SetFileAttributesW(pp) { return lookup(wstr(pp)) ? 1 : fail(2); },
    GetFileAttributesW(pp) {
      const n = lookup(wstr(pp));
      if (!n) return lastError = 2, 0xffffffff;
      return n.attr | (readOnly(wstr(pp)) && !n.dir ? 1 : 0);
    },
  };
  function writeFind(fd, n) {
    const m = dv();
    for (let i = 0; i < 40 + 520; i += 4) m.setUint32(fd + i, 0);
    wr32(fd, n.attr);
    writeFT(fd + 4, n.mtime); writeFT(fd + 12, n.mtime); writeFT(fd + 20, n.mtime);
    wr32(fd + 32, n.dir ? 0 : n.size);
    putw(fd + 40, n.name, 260);
  }

  /* ================= registry ================= */
  const mkKey = (name) => ({ name, kids: new Map(), vals: [] });
  const ROOTS = { 0x80000000: mkKey("HKCR"), 0x80000001: mkKey("HKCU"), 0x80000002: mkKey("HKLM"), 0x80000003: mkKey("HKU") };
  function regKey(rootKey, path, create) {
    let k = rootKey;
    for (const part of split(path || "")) {
      let c = k.kids.get(part.toLowerCase());
      if (!c) { if (!create) return null; c = mkKey(part); k.kids.set(part.toLowerCase(), c); }
      k = c;
    }
    return k;
  }
  function regSet(path, values, rootId = 0x80000002) {
    const k = regKey(ROOTS[rootId], path, true);
    for (const [name, v] of Object.entries(values || {})) {
      let type, data;
      if (typeof v === "number") { type = 4; data = new Uint8Array(4); new DataView(data.buffer).setUint32(0, v, true); }
      else if (Array.isArray(v)) { type = 7; data = utf16(v.join("\0") + "\0\0"); }
      else if (v && v.bin) { type = 3; data = new Uint8Array(v.bin); }
      else { type = 1; data = utf16(String(v) + "\0"); }
      k.vals = k.vals.filter((x) => x.name.toLowerCase() !== name.toLowerCase());
      k.vals.push({ name, type, data });
    }
  }
  function utf16(s) { const b = new Uint8Array(s.length * 2); for (let i = 0; i < s.length; i++) { b[i * 2] = s.charCodeAt(i) & 255; b[i * 2 + 1] = s.charCodeAt(i) >> 8; } return b; }
  const keyOf = (h) => ROOTS[h >>> 0] || (handles.get(h) || {}).key;
  const REG = {
    RegOpenKeyExW(hroot, psub, opt, sam, phk) {
      const base = keyOf(hroot);
      if (!base) return 6;
      const k = regKey(base, wstr(psub), false);
      if (!k) return 2;
      wr32(phk, newHandle({ key: k }));
      return 0;
    },
    RegCloseKey(h) { if (!ROOTS[h >>> 0]) handles.delete(h); return 0; },
    RegEnumKeyExW(h, i, pname, pnl) {
      const k = keyOf(h); if (!k) return 6;
      const kids = [...k.kids.values()];
      if (i >= kids.length) return 259;
      const max = rd32(pnl), nm = kids[i].name;
      if (nm.length + 1 > max) return 234;
      putw(pname, nm, max); wr32(pnl, nm.length);
      return 0;
    },
    RegEnumValueW(h, i, pname, pnl, res, ptype, pdata, pdl) {
      const k = keyOf(h); if (!k) return 6;
      if (i >= k.vals.length) return 259;
      const v = k.vals[i], max = rd32(pnl);
      if (v.name.length + 1 > max) return 234;
      putw(pname, v.name, max); wr32(pnl, v.name.length);
      return putVal(v, ptype, pdata, pdl);
    },
    RegQueryValueExW(h, pname, res, ptype, pdata, pdl) {
      const k = keyOf(h); if (!k) return 6;
      const nm = wstr(pname).toLowerCase(), v = k.vals.find((x) => x.name.toLowerCase() === nm);
      if (!v) return 2;
      return putVal(v, ptype, pdata, pdl);
    },
  };
  function putVal(v, ptype, pdata, pdl) {
    if (ptype) wr32(ptype, v.type);
    if (pdl) {
      const max = rd32(pdl);
      wr32(pdl, v.data.length);
      if (pdata) { if (v.data.length > max) return 234; u8().set(v.data, pdata); }
    }
    return 0;
  }

  /* ================= processes & windows ================= */
  const PROCS = [
    { pid: 0x00000042, th: 2, name: "NK.EXE", mods: [] },
    { pid: 0x01FF0002, th: 9, name: "filesys.exe", mods: ["\\Windows\\coredll.dll", "\\Windows\\fsdmgr.dll"] },
    { pid: 0x03FE0002, th: 21, name: "device.exe", mods: ["\\Windows\\coredll.dll", "\\Windows\\serial.dll", "\\Windows\\touch.dll", "\\Windows\\wavedev.dll", "\\Windows\\tvin.dll"] },
    { pid: 0x05FD0002, th: 11, name: "gwes.exe", mods: ["\\Windows\\coredll.dll", "\\Windows\\gwes.dll", "\\Windows\\ddi.dll"] },
    { pid: 0x07FC0002, th: 6, name: "services.exe", mods: ["\\Windows\\coredll.dll"] },
    { pid: 0x09FB0002, th: 14, name: "CarHMI.exe", mods: ["\\ResidentFlash\\CarHMI\\CarHMI.exe", "\\Windows\\coredll.dll", "\\ResidentFlash\\CarHMI\\UiSkin.dll", "\\ResidentFlash\\CarHMI\\McuLink.dll", "\\ResidentFlash\\CarHMI\\BtPhone.dll", "\\ResidentFlash\\CarHMI\\RearCam.dll", "\\Windows\\imaging.dll", "\\Windows\\ole32.dll"] },
    { pid: 0x0BFA0002, th: 3, name: "GpsServer.exe", mods: ["\\ResidentFlash\\GpsServer.exe", "\\Windows\\coredll.dll"] },
  ];
  const GOCE_PROC = { pid: 0x0DF90002, th: 3, name: "GOCE.exe", mods: ["\\SDMMC\\GOCE.exe", "\\Windows\\coredll.dll", "\\Windows\\toolhelp.dll", "\\Windows\\imaging.dll", "\\Windows\\ole32.dll"] };
  const procs = () => (app.exists ? PROCS.concat([GOCE_PROC]) : PROCS);
  const CAR_PID = 0x09FB0002;
  const carWins = () => [
    { h: 0x2000, cls: "CarHMI_MainWnd", title: car.title(), pid: CAR_PID, rc: [0, 0, W, H], vis: true, style: 0x90000000, ex: 0x8 },
    { h: 0x2010, cls: "CarHMI_VolumeOsd", title: "", pid: CAR_PID, rc: [250, 380, 550, 440], vis: false, style: 0x80000000, ex: 0x8 },
    { h: 0x2020, cls: "McuMsgWnd", title: "MCU", pid: CAR_PID, rc: [0, 0, 1, 1], vis: false, style: 0x80000000, ex: 0 },
    { h: 0x2030, cls: "GpsNotify", title: "", pid: 0x0BFA0002, rc: [0, 0, 1, 1], vis: false, style: 0x80000000, ex: 0 },
  ];
  function topWins() {
    const l = carWins();
    if (app.exists) {
      const me = { h: APP_HWND, cls: app.cls, title: app.title, pid: GOCE_PROC.pid, rc: [0, 0, W, H], vis: app.visible, style: 0x90000000, ex: 0x8 };
      if (app.visible) l.unshift(me); else l.push(me);
    }
    return l;
  }
  const win = (h) => topWins().find((w) => w.h === (h >>> 0));
  const CAR_PROC = 0x3001, carVol = { level: 14, max: 30, mute: 0, src: 5 }, carKeys = new Uint8Array(0x20);
  function carMem(a) {
    const le = (v, o) => (v >>> (8 * o)) & 0xff;
    if (a >= 0x31CDD68 + 0xA4 && a < 0x31CDD68 + 0xA8) return le(carVol.level, a - 0x31CDE0C);
    if (a >= 0x31CDD68 + 0xA8 && a < 0x31CDD68 + 0xAC) return le(carVol.max, a - 0x31CDE10);
    if (a >= 0x31CDD68 + 0x88 && a < 0x31CDD68 + 0x8C) return le(carVol.mute, a - 0x31CDDF0);
    if (a >= 0x31CDD68 && a < 0x31CDD6C) return le(carVol.src, a - 0x31CDD68);       // current source (5 = BT)
    if (a >= 0x31CFA70 && a < 0x31CFA8E) return [1, 2, 3, 4, 6, 7, 9, 10, 11][a - 0x31CFA70] || 0;   // main icons: AUX (9) on
    if (a >= 0x1D920 && a < 0x1D924) return le(0x31CD770, a - 0x1D920);
    if (a >= 0x1D8D8 && a < 0x1D8DC) return le(0x31CFFC8, a - 0x1D8D8);                // radio object literal
    if (a >= 0x31CFFC8 && a < 0x31CFFC8 + 0x1A4) return radObj[a - 0x31CFFC8];
    if (a >= 0x31CD770 && a < 0x31CD790) return carKeys[a - 0x31CD770];
    if (a >= 0x32D508 && a < 0x32D508 + carObj.length) { btTick(); return carObj[a - 0x32D508]; }
    return 0;
  }
  // The car app's radio (object 0x31CFFC8; docs/device.md 12): +0x4E band, +0xA0 record, records of 8 dwords at +0xA4
  // (frequency in 10 kHz for FM / kHz for AM, preset 1..6, the six presets). Stations are made up.
  const radObj = new Uint8Array(0x1A4), rdv = new DataView(radObj.buffer), STATIONS = [8930, 8990, 9200, 9380, 9430, 9510, 9660, 9930, 9990, 10180, 10380, 10440, 10480, 10580, 10660, 10760];   // Bratislava-ish, 95.1 unnamed
  const rad = { band: 0, onScreen: false };
  const recAt = (b) => 0xA4 + b * 0x20;
  function radSet(b) { rad.band = b; radObj[0x4E] = b; rdv.setUint32(0xA0, b, true); }
  (function radInit() {
    const fm = [[8930, 9430, 9660, 10180, 10480, 10760], [8890, 9500, 9700, 10000, 10200, 10600], [8750, 8750, 8750, 8750, 8750, 8750]], am = [[531, 693, 1017, 1215, 1458, 1602], [531, 531, 531, 531, 531, 531]];
    [...fm, ...am].forEach((ps, b) => { const r = recAt(b); rdv.setUint32(r, ps[1], true); rdv.setUint32(r + 4, 2, true); ps.forEach((f, i) => rdv.setUint32(r + 8 + 4 * i, f, true)); });
    radSet(0);
  })();
  function radKey(code) {                                  // like the radio key handler 0x24F0C
    const r = recAt(rad.band), f = rdv.getUint32(r, true), fm = rad.band < 3, put = (v, p) => { rdv.setUint32(r, v, true); rdv.setUint32(r + 4, p, true); };
    if (code >= 0x21FF && code <= 0x26FF && (code & 0xFF) === 0xFF) { const n = (code >> 8) - 0x20; put(rdv.getUint32(r + 4 + 4 * n, true), n); return "preset " + n; }
    if (code >= 0x27FF && code <= 0x2CFF && (code & 0xFF) === 0xFF) { const n = (code >> 8) - 0x26; rdv.setUint32(r + 4 + 4 * n, f, true); put(f, n); return "store preset " + n; }
    if (code === 0x443 || code === 0x543) {
      const list = fm ? STATIONS : [531, 693, 1017, 1215, 1458, 1602], up = code === 0x443;
      const nx = up ? list.find((v) => v > f) || list[0] : [...list].reverse().find((v) => v < f) || list[list.length - 1];
      put(nx, 0); return "seek " + (up ? "up" : "down");
    }
    if (code === 0x434 || code === 0x334) { const st = fm ? 10 : 9; put(f + (code === 0x434 ? st : -st), 0); return "tune " + (code === 0x434 ? "up" : "down"); }
    if (code === 0x55FF || code === 0x56FF) return "RDS " + (code === 0x55FF ? "on" : "off");
    if (code === 0x51FF) { const ps = fm ? STATIONS.slice(0, 6) : [531, 693, 1017, 1215, 1458, 1602]; ps.forEach((v, i) => rdv.setUint32(r + 8 + 4 * i, v, true)); put(ps[0], 1); return "AMS: presets stored"; }
    return null;
  }
  // The car app's Bluetooth data (object 0x32D508; docs/device.md 13). Names and numbers are made up.
  const carObj = new Uint8Array(0xB9400), cdv = new DataView(carObj.buffer);
  const cput = (o, s, n) => { for (let i = 0; i < n; i++) cdv.setUint16(o + 2 * i, i < s.length ? s.charCodeAt(i) : 0, true); };
  const bt = { state: 7, track: 0, playing: 1, t0: Date.now(), pos0: 61000 };
  const SONGS = [["Morning Drive", "The Examples", "Sample Album", 215000], ["Night Road", "Placeholder Band", "Demo Tapes", 187000], ["Slow Sunday", "Test Pattern", "Chill", 242000]];
  const PEOPLE = ["Adam Sample", "Bea Example", "Cyril Demo", "Dana Test", "Eva Preview", "Filip Mock", "Gita Stub", "Hugo Fake", "Ida Dummy", "Jan Placeholder", "Klara Sample", "Leo Example", "Mia Demo", "Noah Test", "Olga Preview"];
  function btSong() {
    const [t, a, al, len] = SONGS[bt.track % SONGS.length];
    cput(0xB61B4 + 0x10, t, 128); cput(0xB61B4 + 0x110, a, 128); cput(0xB61B4 + 0x210, al, 128);
    cdv.setUint32(0xB61A4 + 4, len, true);
  }
  function btTick() {
    carObj[0xB5A98 + 1] = bt.state;
    const len = cdv.getUint32(0xB61A4 + 4, true), pos = bt.playing ? bt.pos0 + Date.now() - bt.t0 : bt.pos0;
    if (pos > len) { bt.track++; bt.pos0 = 0; bt.t0 = Date.now(); btSong(); }
    cdv.setUint32(0xB61A4 + 8, Math.min(pos, len), true); cdv.setUint32(0xB61A4 + 12, bt.playing ? 1 : 2, true);
  }
  (function btInit() {
    cput(0xB5B50 + 0x48, "Pixel Example", 32); cput(0xB5BD8 + 0x48, "BT0045", 32); cput(0xB5BD8 + 0x88, "0000", 28);
    btSong();
    const nums = PEOPLE.map((_, i) => "+421 900 " + String(100000 + i * 7919).slice(-6));
    cdv.setUint32(4, PEOPLE.length, true);
    PEOPLE.forEach((n, i) => { cput(0x58 + i * 0xF8 + 0x58, n, 40); cput(0x58 + i * 0xF8 + 0xA8, nums[i], 40); });
    const calls = [[nums[3], "+421 2 5555 0101"], [nums[0], nums[5], nums[0]], [nums[7], nums[2], "0800 123 456", nums[9]]];
    calls.forEach((l, k) => {
      cdv.setUint32(0xB65D4 + 4 * k, l.length, true);
      l.forEach((num, i) => { const r = 0xB65EC + (k * 30 + i) * 0x80; cput(r, num, 40); cput(r + 0x50, "2026/12/0" + (9 - i) + " 1" + (k + i) + ":2" + i, 24); });
    });
  })();
  function btServer() {                                    // BtServer: takes the command slot at BT_MAP +0x2C
    if (!M || !M.exports.sim_btmap) return;
    const m = M.exports.sim_btmap(), d = dv();
    if (d.getUint32(m + 0x2C, true) !== 60) return;
    const cmd = d.getUint32(m + 0x30, true);
    const par = []; for (let i = 0; i < 23; i++) { const c = d.getUint16(m + 0x38 + 2 * i, true); if (!c) break; par.push(String.fromCharCode(c)); }
    bt.param = par.join("");
    for (let i = 0; i < 60; i++) u8()[m + 0x2C + i] = 0;
    const pos = bt.playing ? bt.pos0 + Date.now() - bt.t0 : bt.pos0;
    if (cmd === 17) { bt.pos0 = pos; bt.t0 = Date.now(); bt.playing ^= 1; }
    if (cmd === 15 || cmd === 16) { bt.track = (bt.track + (cmd === 16 ? 1 : SONGS.length - 1)) % SONGS.length; bt.pos0 = 0; bt.t0 = Date.now(); btSong(); }
    if (cmd === 9) { cput(0xB5A98 + 0x60, bt.param, 44); bt.state = 8; setTimeout(() => { if (bt.state === 8) bt.state = 10; }, 2500); }
    if (cmd === 8 && bt.state === 9) bt.state = 10;
    if (cmd === 11 && bt.state >= 8) { bt.state = 7; cput(0xB5A98 + 0x60, "", 44); }
    if (cmd === 6) bt.state = 2;
    if (cmd === 5) bt.state = 7;
    if (shell.toast) shell.toast("BtServer got command " + cmd + (bt.param ? " (" + bt.param + ")" : ""));
  }
  setInterval(btServer, 100);
  // Playwright / console: simCall("+421 900 107919") rings like an incoming call
  if (typeof window !== "undefined") window.simFile = (p) => { const n = lookup(p); return n && !n.dir ? Array.from(n.data.subarray(0, n.size)) : null; };   // tests: read a file the app wrote
  if (typeof window !== "undefined") window.simCall = (num) => { cput(0xB5A98 + 0x60, num || "", 44); bt.state = 9; };
  function carKey() {                                      // like the car's key handler 0x1CDAC: 0x224 down, 0x234 up
    if (!carKeys[0x12]) return;
    const code = (carKeys[0x13] | carKeys[0x15]) | (carKeys[0x14] << 8);
    carKeys[0x12] = 0;
    if (code === 0x234) { carVol.level = Math.min(carVol.max, carVol.level + 1); carVol.mute = 0; }
    if (code === 0x224) { carVol.level = Math.max(0, carVol.level - 1); carVol.mute = carVol.level === 0 ? 1 : 0; }
    if (code === 0x712) { carVol.mute = carVol.mute ? 0 : 1; if (shell.toast) shell.toast("Car: mute key -> " + (carVol.mute ? "muted" : "sound on")); }
    const SRC = { 0xC11: [1, "Radio"], 0xA11: [2, "Disc"], 0x17FF: [3, "USB"], 0x18FF: [4, "SD"] }, NAMES = { 1: "Radio", 2: "Disc", 3: "USB", 4: "SD", 5: "BT", 8: "AUX", 9: "AV-in" };
    if (code === 0x511) { rad.onScreen = false; if (shell.toast) shell.toast("Car: main menu key"); return; }
    if (code === 0x811) { rad.onScreen = false; if (shell.toast) shell.toast("Car: NAVI -> starts GOCE.exe"); setTimeout(navi, 300); return; }
    if (code === 0xC11 && carVol.src === 1 && rad.onScreen) { radSet((rad.band + 1) % 5); if (shell.toast) shell.toast("Car: band -> " + (rad.band < 3 ? "FM" + (rad.band + 1) : "AM" + (rad.band - 2))); return; }
    if (code === 0xC11) rad.onScreen = true;
    if (carVol.src === 1 && rad.onScreen) { const r = radKey(code); if (r) { if (shell.toast) shell.toast("Car radio: " + r); return; } }   // device, Dec 13: radio keys act only on the radio screen
    if (carVol.src === 2 && (code === 0x442 || code === 0x542)) { if (shell.toast) shell.toast("Car CD: " + (code === 0x442 ? "next" : "previous") + " track"); return; }
    if (SRC[code]) { carVol.src = SRC[code][0]; if (shell.toast) shell.toast("Car: key " + code.toString(16) + " -> " + SRC[code][1] + " screen"); }
    if (code === 0x912) {                                  // MODE: next source that is on (radio, disc, USB, SD, BT, AUX, AV-in)
      const ring = [1, 2, 3, 4, 5, 8, 9], i = ring.indexOf(carVol.src);
      carVol.src = ring[(i + 1) % ring.length];
      if (shell.toast) shell.toast("Car: MODE -> " + NAMES[carVol.src]);
    }
  }
  function writeModule(me, path, pid) {
    const node = lookup(path), name = path.split("\\").pop();
    for (let i = 4; i < 1068; i += 4) wr32(me + i, 0);
    wr32(me + 8, pid); wr32(me + 24, node ? node.size : 65536); wr32(me + 20, 0x10000);
    putw(me + 32, name, 256); putw(me + 544, path, 260);
  }

  const API = {
    GetSystemInfo(p) { for (let i = 0; i < 36; i += 4) wr32(p + i, 0); wr16(p, 5); wr32(p + 4, 4096); wr32(p + 8, 0x10000); wr32(p + 12, 0x7fffffff); wr32(p + 16, 1); wr32(p + 20, 1); },
    GetDiskFreeSpaceExW(pp, pa, pt, pf) {
      const v = split(wstr(pp))[0] || "", MB = 1024 * 1024;
      const sizes = { sdmmc: [7580, 6120], residentflash: [256, 41], residentflash2: [64, 22], nandflash: [1024, 610], staticstore: [16, 9] }[v.toLowerCase()] || [48, 21];
      const w64 = (p, mb) => { const b = BigInt(mb) * BigInt(MB); wr32(p, Number(b & 0xffffffffn)); wr32(p + 4, Number(b >> 32n)); };
      if (pa) w64(pa, sizes[1]); if (pt) w64(pt, sizes[0]); if (pf) w64(pf, sizes[1]);
      return 1;
    },
    GetDeviceCaps(dc, i) { return { 4: 154, 6: 86, 8: W, 10: H, 12: 16, 14: 1, 88: 96, 90: 96 }[i] || 0; },
    GetDC() { return screenDC(); },
    ReleaseDC() { return 1; },
    GetDesktopWindow() { return DESKTOP; },
    GetWindow(h, cmd) {
      const l = topWins();
      if (cmd === 5) return h === DESKTOP && l.length ? l[0].h : 0;
      if (cmd === 2) { const i = l.findIndex((w) => w.h === h); return i >= 0 && i + 1 < l.length ? l[i + 1].h : 0; }
      return 0;
    },
    GetClassNameW(h, p, n) { const w = win(h); return w ? putw(p, w.cls, n) : 0; },
    GetWindowTextW(h, p, n) { const w = win(h); return w ? putw(p, w.title, n) : 0; },
    GetWindowRect(h, p) { const w = win(h); if (!w) return 0; w.rc.forEach((v, i) => wr32(p + i * 4, v)); return 1; },
    IsWindowVisible(h) { if (h === TVD_HWND) return tvd.running && tvd.vis ? 1 : 0; const w = win(h); return w && w.vis ? 1 : 0; },
    // The car app's volume (Home's volume strip): level / max / mute at 0x31CDD68 +0xA4 / +0xA8 / +0x88, the MCU key
    // buffer at 0x31CD770 (+0x12 flag, +0x13..+0x15 key) and the key handler's literal 0x31CD770 at 0x1D920.
    OpenProcess(acc, inh, pid) { return (pid >>> 0) === CAR_PID ? CAR_PROC : (pid >>> 0) === TVD_PID && tvd.running ? TVD_PROC : 0; },
    ReadProcessMemory(h, at, out, n, pgot) {
      if (h === TVD_PROC) {                              // tvd_service: frame info at 0x152A0 / 0x15168, a test picture
        for (let i = 0; i < n; i++) { const b = tvdMem((at >>> 0) + i); if (b < 0) return 0; u8()[out + i] = b; }
        if (pgot) wr32(pgot, n);
        return 1;
      }
      if (h !== CAR_PROC) return 0;
      for (let i = 0; i < n; i++) u8()[out + i] = carMem((at >>> 0) + i);
      if (pgot) wr32(pgot, n);
      return 1;
    },
    WriteProcessMemory(h, at, src, n, pgot) {
      if (h !== CAR_PROC) return 0;
      for (let i = 0; i < n; i++) carKeys[(at >>> 0) + i - 0x31CD770] = u8()[src + i];
      if (pgot) wr32(pgot, n);
      if (carKeys[0x12]) setTimeout(carKey, 60);         // the car's timer takes the key a moment later
      return 1;
    },
    GetWindowThreadProcessId(h, ppid) { if (h === TVD_HWND && tvd.running) { wr32(ppid, TVD_PID); return 1; } const w = win(h); if (!w) return 0; wr32(ppid, w.pid); return w.pid + 4; },
    GetWindowLongW(h, i) { const w = win(h); return !w ? 0 : i === -16 ? w.style : i === -20 ? w.ex : 0; },
    GetForegroundWindow() { return app.exists && app.visible ? APP_HWND : 0x2000; },
    SetWindowPos() { return 1; },
    PostMessageW(h, msg, wp, lp) { if (h === TVD_HWND) return tvdMsg(msg, wp >>> 0, lp >>> 0); if (h !== APP_HWND || !app.exists) return 0; setTimeout(() => post(msg, wp, lp), 0); return 1; },
    GetSystemDefaultLangID() { return 0x0409; },
    FileTimeToSystemTime(pft, pst) {
      const t = (BigInt(rd32(pft + 4)) << 32n) | BigInt(rd32(pft));
      writeST(pst, new Date(Number(t / 10000n - EPOCH_DIFF))); return 1;
    },
    FreeLibrary() { return 1; },
    CreateToolhelp32Snapshot(flags, pid) {
      if (flags & 2) return newHandle({ snap: procs(), i: 0, kind: "p" });
      if (flags & 8) { const p = procs().find((x) => x.pid === pid >>> 0); return p ? newHandle({ snap: p.mods, i: 0, kind: "m", pid: p.pid }) : INVALID; }
      return INVALID;
    },
    CloseToolhelp32Snapshot(h) { handles.delete(h); return 1; },
    Process32First(h, pe) { const s = handles.get(h); if (!s) return 0; s.i = 0; return writeProc(s, pe); },
    Process32Next(h, pe) { const s = handles.get(h); if (!s) return 0; s.i++; return writeProc(s, pe); },
    Module32First(h, me) { const s = handles.get(h); if (!s || !s.snap.length) return fail(18); s.i = 0; writeModule(me, s.snap[0], s.pid); return 1; },
    Module32Next(h, me) { const s = handles.get(h); if (!s || ++s.i >= s.snap.length) return fail(18); writeModule(me, s.snap[s.i], s.pid); return 1; },
    GetCommState(h, dcb) { const f = handles.get(h); if (!f || !f.com) return 0; wr32(dcb + 4, f.baud); return 1; },
    SetCommState(h, dcb) { const f = handles.get(h); if (!f || !f.com) return 0; f.baud = rd32(dcb + 4); return 1; },
    SetCommTimeouts(h) { const f = handles.get(h); return f && f.com ? 1 : 0; },
  };
  function writeProc(s, pe) {
    if (s.i >= s.snap.length) return fail(18);
    const p = s.snap[s.i];
    for (let i = 4; i < 564; i += 4) wr32(pe + i, 0);
    wr32(pe + 8, p.pid); wr32(pe + 20, p.th); putw(pe + 36, p.name, 260);
    return 1;
  }

  /* ================= GDI ================= */
  const gdi = new Map();
  let nextGdi = 0x5000;
  const newGdi = (o) => { const h = nextGdi++; gdi.set(h, o); return h; };
  function surface(w, h, scale) {
    const c = document.createElement("canvas");
    c.width = Math.max(1, w * scale); c.height = Math.max(1, h * scale);
    const x = c.getContext("2d", { willReadFrequently: false });
    x.setTransform(scale, 0, 0, scale, 0, 0);
    return { type: "bmp", canvas: c, ctx: x, w, h, scale };
  }
  const STOCK = {};
  function resetGdi() {
    gdi.clear(); nextGdi = 0x5000;
    STOCK[0] = newGdi({ type: "brush", color: 0xffffff });
    STOCK[4] = newGdi({ type: "brush", color: 0 });
    STOCK[5] = newGdi({ type: "brush", none: true });
    STOCK[6] = newGdi({ type: "pen", color: 0xffffff });
    STOCK[7] = newGdi({ type: "pen", color: 0 });
    STOCK[8] = newGdi({ type: "pen", none: true });
    STOCK[17] = newGdi({ type: "font", css: fontCss(13, 400) });
  }
  function newDC(bmp, kind) {
    return newGdi({ type: "dc", kind, bmp, font: gdi.get(STOCK[17]), brush: gdi.get(STOCK[0]), pen: gdi.get(STOCK[7]), text: 0, bk: 2 });
  }
  let windowDC = 0, screenDCh = 0;
  function screenDC() {                                      // what is on the display right now
    if (!screenDCh) screenDCh = newDC({ type: "bmp", canvas: display, ctx: dctx, w: W, h: H, scale: S }, "screen");
    present();
    return screenDCh;
  }
  const fontCss = (px, weight) => `${weight >= 600 ? "bold" : "normal"} ${px}px Tahoma, Verdana, "DejaVu Sans", Arial, sans-serif`;
  const dcOf = (h) => { const d = gdi.get(h); return d && d.type === "dc" ? d : null; };
  function syncDib(dc) {                                     // DIB section: copy pixels to wasm memory (BGR, bottom-up)
    const b = dc.bmp;
    if (!b.dib) return;
    const img = b.ctx.getImageData(0, 0, b.w, b.h).data, mem = u8(), stride = (b.w * 3 + 3) & ~3;
    for (let y = 0; y < b.h; y++) {
      let o = b.dib + (b.topDown ? y : b.h - 1 - y) * stride, i = y * b.w * 4;
      for (let x = 0; x < b.w; x++, i += 4) { mem[o++] = img[i + 2]; mem[o++] = img[i + 1]; mem[o++] = img[i]; }
    }
  }
  function dibToCanvas(b) {                                   // the app drew into the DIB's memory: show those pixels
    const img = b.ctx.createImageData(b.w, b.h), px = img.data, mem = u8(), stride = (b.w * 3 + 3) & ~3;
    for (let y = 0; y < b.h; y++) {
      let o = b.dib + (b.topDown ? y : b.h - 1 - y) * stride, i = y * b.w * 4;
      for (let x = 0; x < b.w; x++, i += 4, o += 3) { px[i] = mem[o + 2]; px[i + 1] = mem[o + 1]; px[i + 2] = mem[o]; px[i + 3] = 255; }
    }
    b.ctx.putImageData(img, 0, 0);
  }
  function blit(dst, x, y, w, h, src, sx, sy, sw, sh) {
    const d = dcOf(dst), s = dcOf(src);
    if (!d || !s || w <= 0 || h <= 0) return 0;
    const sb = s.bmp, ctx = d.bmp.ctx;
    if (sb.dib && sb.scale === 1) dibToCanvas(sb);
    ctx.imageSmoothingEnabled = sw !== w || sh !== h || sb.scale !== d.bmp.scale;
    ctx.imageSmoothingQuality = "high";
    ctx.drawImage(sb.canvas, sx * sb.scale, sy * sb.scale, sw * sb.scale, sh * sb.scale, x, y, w, h);
    syncDib(d);
    if (d.kind === "screen") presentLater();
    return 1;
  }

  const GDI = {
    CreateFontIndirectW(lf) { const h = Math.abs(rdi32(lf)) || 16, wgt = rdi32(lf + 16); return newGdi({ type: "font", css: fontCss(h, wgt), px: h }); },
    GetStockObject(i) { return STOCK[i] || 0; },
    CreateSolidBrush(c) { return newGdi({ type: "brush", color: c }); },
    SelectObject(hdc, ho) {
      const d = dcOf(hdc), o = gdi.get(ho);
      if (!d || !o) return 0;
      const slot = { bmp: "bmp", font: "font", brush: "brush", pen: "pen" }[o.type];
      if (!slot) return 0;
      const prev = d[slot];
      d[slot] = o;
      for (const [k, v] of gdi) if (v === prev) return k;
      return 0;
    },
    DeleteObject(h) { gdi.delete(h); return 1; },
    DeleteDC(h) { gdi.delete(h); return 1; },
    CreateCompatibleDC() { return newDC(surface(1, 1, S), "mem"); },
    CreateCompatibleBitmap(hdc, w, h) { return newGdi(surface(w, h, S)); },
    SetBkMode(hdc, m) { const d = dcOf(hdc); if (!d) return 0; const o = d.bk; d.bk = m; return o; },
    SetTextColor(hdc, c) { const d = dcOf(hdc); if (!d) return 0; const o = d.text; d.text = c; return o; },
    FillRect(hdc, prc, hbr) {
      const d = dcOf(hdc), b = gdi.get(hbr);
      if (!d) return 0;
      const l = rdi32(prc), t = rdi32(prc + 4), r = rdi32(prc + 8), bt = rdi32(prc + 12);
      d.bmp.ctx.fillStyle = b && b.type === "brush" ? rgb(b.color) : "#808080";
      if (!b || !b.none) d.bmp.ctx.fillRect(l, t, r - l, bt - t);
      if (d.kind === "screen") presentLater();
      return 1;
    },
    RoundRect(hdc, l, t, r, b, ew, eh) {
      const d = dcOf(hdc);
      if (!d) return 0;
      const c = d.bmp.ctx;
      c.beginPath();
      if (c.roundRect) c.roundRect(l, t, r - l, b - t, Math.min(ew, eh) / 2); else c.rect(l, t, r - l, b - t);
      if (!d.brush.none) { c.fillStyle = rgb(d.brush.color); c.fill(); }
      if (!d.pen.none) { c.strokeStyle = rgb(d.pen.color); c.lineWidth = 1; c.stroke(); }
      return 1;
    },
    DrawTextW(hdc, ps, n, prc, fmt) {
      const d = dcOf(hdc);
      if (!d) return 0;
      const s = wstr(ps, n < 0 ? -1 : n), c = d.bmp.ctx;
      const l = rdi32(prc), t = rdi32(prc + 4), r = rdi32(prc + 8), b = rdi32(prc + 12);
      const font = d.font || gdi.get(STOCK[17]), px = font.px || 13, lh = Math.round(px * 1.25);
      if (fmt & 0x400) {                                    // CALCRECT: measure only (single line), draw nothing
        c.save(); c.font = font.css; const w = Math.ceil(c.measureText(s.replace(/[\r\n]+/g, " ")).width); c.restore();
        wr32(prc + 8, l + w); wr32(prc + 12, t + lh);
        return lh;
      }
      c.save();
      c.font = font.css; c.fillStyle = rgb(d.text);
      c.beginPath(); c.rect(l, t, r - l, b - t); c.clip();
      const align = fmt & 1 ? "center" : fmt & 2 ? "right" : "left", ax = fmt & 1 ? (l + r) / 2 : fmt & 2 ? r : l;
      c.textAlign = align;
      let lines;
      if (fmt & 0x20) {                                     // SINGLELINE
        let line = s.replace(/[\r\n]+/g, " ");
        if (fmt & 0x8000 && c.measureText(line).width > r - l) {
          let lo = 0, hi = line.length;
          while (lo < hi) { const m = (lo + hi + 1) >> 1; if (c.measureText(line.slice(0, m) + "…").width <= r - l) lo = m; else hi = m - 1; }
          line = line.slice(0, lo) + "…";
        }
        lines = [line];
      } else {
        lines = [];
        for (const para of s.split(/\r?\n/)) {
          if (!(fmt & 0x10)) { lines.push(para); continue; }  // WORDBREAK
          let cur = "";
          for (const word of para.split(/(\s+)/)) {
            const tryl = cur + word;
            if (cur && c.measureText(tryl).width > r - l) { lines.push(cur.trimEnd()); cur = word.trimStart(); }
            else cur = tryl;
          }
          lines.push(cur);
        }
      }
      if (fmt & 0x20 && fmt & 4) { c.textBaseline = "middle"; c.fillText(lines[0], ax, (t + b) / 2 + 1); }
      else { c.textBaseline = "top"; lines.forEach((ln, i) => c.fillText(ln, ax, t + i * lh + 1)); }
      c.restore();
      if (d.kind === "screen") presentLater();
      return lines.length * lh;
    },
    BitBlt(dst, x, y, w, h, src, sx, sy) { return blit(dst, x, y, w, h, src, sx, sy, w, h); },
    StretchBlt(dst, x, y, w, h, src, sx, sy, sw, sh) { return blit(dst, x, y, w, h, src, sx, sy, sw, sh); },
    CreateDIBSection(hdc, bmi, usage, ppbits) {
      const w = rdi32(bmi + 4), hh = rdi32(bmi + 8), bpp = dv().getUint16(bmi + 14, true);
      const h = Math.abs(hh), stride = (w * 3 + 3) & ~3;
      if (bpp !== 24 || stride * h > M.exports.sim_dib_cap()) return 0;
      const b = surface(w, h, 1);
      b.dib = M.exports.sim_dib_mem(); b.topDown = hh < 0;
      u8().fill(0, b.dib, b.dib + stride * h);
      wr32(ppbits, b.dib);
      return newGdi(b);
    },
    GetObjectW(h, n, p) {
      const o = gdi.get(h);
      if (!o || o.type !== "bmp" || n < 24) return 0;
      wr32(p, 0); wr32(p + 4, o.w); wr32(p + 8, o.h); wr32(p + 12, o.w * 3); wr16(p + 16, 1); wr16(p + 18, 24); wr32(p + 20, 0);
      return 24;
    },
    SHLoadDIBitmap(pp) {
      const n = lookup(wstr(pp)), img = n && images.get(n);
      if (!img) return 0;
      const b = surface(img.width, img.height, 1);
      b.ctx.drawImage(img, 0, 0);
      return newGdi(b);
    },
  };

  // imaging.dll stand-in (used by ui.c's image preview through a COM factory in sim.c)
  const openImgs = new Map();
  let nextImg = 1;
  const IMG = {
    img_open(pp) { const n = lookup(wstr(pp)), img = n && images.get(n); if (!img) return 0; const id = nextImg++; openImgs.set(id, img); return id; },
    img_size(id, pw, ph) { const i = openImgs.get(id); if (!i) return 0; wr32(pw, i.width); wr32(ph, i.height); return 1; },
    img_draw(id, hdc, prc) {
      const i = openImgs.get(id), d = dcOf(hdc);
      if (!i || !d) return 0;
      const l = rdi32(prc), t = rdi32(prc + 4), r = rdi32(prc + 8), b = rdi32(prc + 12);
      d.bmp.ctx.imageSmoothingEnabled = !(r - l >= i.width && (r - l) % i.width === 0);
      d.bmp.ctx.drawImage(i, l, t, r - l, b - t);
      return 1;
    },
    img_close(id) { openImgs.delete(id); },
  };

  /* ================= windows, messages, timers, threads ================= */
  const app = { exists: false, visible: false, timers: new Map(), paintPending: false, busy: false };
  const appVisible = () => app.exists && app.visible;
  function post(msg, wp, lp) {
    if (!app.exists || !M) return 0;
    try { return M.exports.sim_msg(msg, wp, lp); }
    catch (e) { crash(e); return 0; }
  }
  function schedulePaint() {
    if (app.paintPending) return;
    app.paintPending = true;
    requestAnimationFrame(() => { app.paintPending = false; if (appVisible()) post(0x000f, 0, 0); else present(); });
  }
  let presentPending = false;
  function presentLater() { if (!presentPending) { presentPending = true; requestAnimationFrame(() => { presentPending = false; }); } }
  /* stand-in for the unit's \Windows\tvd_service.exe (MTK CVBS-in demo): window "tvd_demo", message "tvdctrlmsg" */
  const TVD_PID = 0x7d0, TVD_PROC = 0x3301, TVD_Y = 0x40000000, TVD_C = 0x40100000;
  function tvdMem(a) {                                   // 720x480, Y plane + interleaved CbCr (4:2:0): colour bars
    const le = (v, k) => (v >>> (8 * k)) & 255, W = 720, H = 480;
    const bars = [[235, 128, 128], [210, 16, 146], [170, 166, 16], [145, 54, 34], [106, 202, 222], [81, 90, 240], [41, 240, 110], [16, 128, 128]];
    if (a >= 0x152A0 && a < 0x152A0 + 60) { const d = [0x3000000, TVD_Y, 0x3100000, TVD_C]; return le(d[(a - 0x152A0) >> 2] || 0, a & 3); }
    if (a >= 0x15168 && a < 0x15174) return le([W, H, 2][(a - 0x15168) >> 2], a & 3);
    if (a >= TVD_Y && a < TVD_Y + W * H) { const o = a - TVD_Y; return bars[((o % W) * 8 / W) | 0][0]; }
    if (a >= TVD_C && a < TVD_C + W * H) { const o = a - TVD_C, b = bars[((o % W) * 8 / W) | 0]; return b[1 + (o & 1)]; }
    return -1;
  }
  const TVD_HWND = 0x2040, TVD_MSG = 0xC0DE, tvd = { running: false, vis: false, on: false, box: false, port: 0, rect: [16, 80, 384, 352] };
  function tvdMsg(msg, wp, lp) {
    if (!tvd.running || msg !== TVD_MSG) return 0;
    if (wp === 0xffff && lp === 0xffff) { setTimeout(() => { tvd.running = tvd.vis = tvd.on = false; present(); }, 300); return 1; }  // quit
    if ((wp & 0xffff) === 0x41) { tvd.on = false; present(); return 1; }                       // 'A': stop channel A
    tvd.port = wp >>> 16; tvd.vis = tvd.on = true; setTimeout(present, 0); return 1;           // start: CHA port << 16 | CHB port
  }
  // the overlay: full screen from the ROM program, the box RECT stored in Home's patched copies tvd_box*.exe
  function drawVideo() {
    const c = dctx, bars = ["#c0c0c0", "#c0c000", "#00c0c0", "#00c000", "#c000c0", "#c00000", "#0000c0"];
    const [l, t, r, b] = tvd.box ? tvd.rect : [0, 0, W, H], w = r - l, h = b - t, cx = (l + r) / 2, cy = (t + b) / 2;
    c.setTransform(S, 0, 0, S, 0, 0);
    bars.forEach((bc, i) => { c.fillStyle = bc; c.fillRect(l + i * w / 7, t, w / 7 + 1, h); });
    c.fillStyle = "rgba(0,0,0,.7)"; c.fillRect(cx - w * 0.31, cy - 50, w * 0.62, 100);
    c.fillStyle = "#fff"; c.textAlign = "center"; c.textBaseline = "middle"; c.font = fontCss(tvd.box ? 18 : 22, 700);
    c.fillText("Simulated video input " + tvd.port, cx, cy - 18);
    c.font = fontCss(tvd.box ? 12 : 16, 400); c.fillText(tvd.box ? "(tvd_box.exe overlay)" : "(tvd_service.exe on the unit) - tap to go back", cx, cy + 18);
  }
  function present() {
    if (tvd.on && !tvd.box && tvd.vis) { drawVideo(); if (shell.state) shell.state(); return; }
    if (appVisible()) { dctx.setTransform(1, 0, 0, 1, 0, 0); dctx.drawImage(appCanvas.canvas, 0, 0); dctx.setTransform(S, 0, 0, S, 0, 0); }
    else car.draw();
    if (tvd.on && tvd.box) drawVideo();                     // a hardware overlay: above every window
    if (shell.state) shell.state();
  }
  function crash(e) {
    console.error(e);
    stopApp();
    if (shell.toast) shell.toast("CE Probe crashed in the simulator: " + e.message + " (see the browser console)");
  }
  function stopApp() {
    for (const t of app.timers.values()) clearInterval(t);
    app.timers.clear();
    app.exists = app.visible = false;
    M = M && { ...M, dead: true };
    present();
  }

  const WIN = {
    GetModuleHandleW() { return 0x10000; },
    GetModuleFileNameW(h, p, n) { return putw(p, "\\SDMMC\\GOCE.exe", n); },
    GetVersionExW(p) { wr32(p + 4, 6); wr32(p + 8, 0); wr32(p + 12, 0); wr32(p + 16, 3); putw(p + 20, "", 128); return 1; },
    GlobalMemoryStatus(p) {
      const K = 1024;
      [32, 36, 143120 * K, 92076 * K, 0, 0, 32 * K * K, 23 * K * K].forEach((v, i) => wr32(p + i * 4, v));
    },
    GetSystemMetrics(i) { return i === 0 ? W : i === 1 ? H : 0; },
    GetLastError() { return lastError; },
    GetTickCount() { return (Math.floor(performance.now()) + sleepOff) >>> 0; },
    GetLocalTime(p) { writeST(p, new Date()); },
    Sleep(ms) { sleepOff += ms; },
    CreateProcessW(papp, pcmd) {
      const p = wstr(papp) || wstr(pcmd);
      if (!lookup(p)) return fail(2);
      if (/tvd_(service|box[\d_]*)\.exe$/i.test(p)) {
        if (tvd.running) { if (shell.toast) shell.toast("tvd_service.exe is already running!"); return 1; }   // its one-instance box
        tvd.box = /tvd_box[\d_]*\.exe$/i.test(p);
        if (tvd.box) {                                     // check Home's patch like the unit would run it
          const f = lookup(p), d = f && f.data, w = (o) => d[o] | d[o + 1] << 8 | d[o + 2] << 16 | (d[o + 3] << 24 >>> 0);
          if (!d || (w(0x2340) >>> 0) !== 0xE24F3D70 || w(0x734) <= w(0x72c) || w(0x734) > H) { if (shell.toast) shell.toast("tvd_box.exe is not patched as expected"); return 1; }
          tvd.rect = [w(0x728), w(0x72c), w(0x730), w(0x734)];
        }
        setTimeout(() => { tvd.running = true; }, 400); return 1;
      }
      if (shell.toast) shell.toast("Simulator: the unit would now start " + p + " (other programs can't run in the preview). Press NAVI to come back.");
      return 1;
    },
    CreateWindowExW(ex, cls, title, style) {
      appCanvas = surface(W, H, S);
      windowDC = newDC(appCanvas, "window");
      app.exists = true; app.visible = (style & 0x10000000) !== 0;
      app.cls = wstr(cls); app.title = wstr(title);
      return APP_HWND;
    },
    CreateFileMappingW(hf, sa, prot, hi, lo, pname) {
      if (pname && wstr(pname).startsWith("BT_MAP_")) { lastError = 183; return 0x3201; }
      return 0;
    },
    MapViewOfFile(h) { return h === 0x3201 && M.exports.sim_btmap ? M.exports.sim_btmap() : 0; },
    CreateMutexW(sa, own, pname) { lastError = 183; return 0x3202; },
    WaitForSingleObject() { return 0; },
    ReleaseMutex() { return 1; },
    FindWindowW(pcls) { const c = wstr(pcls); return c === "MtkGps" ? 0x2000 : c === "tvd_demo" ? (tvd.running ? TVD_HWND : 0) : app.exists && c === app.cls ? APP_HWND : 0; },
    RegisterWindowMessageW(p) { return wstr(p) === "tvdctrlmsg" ? TVD_MSG : 0xC100; },
    DestroyWindow(h) {
      if (h !== APP_HWND || !app.exists) return 0;
      post(0x0002, 0, 0);                                    // WM_DESTROY -> PostQuitMessage
      stopApp();
      return 1;
    },
    ShowWindow(h, cmd) { if (h === TVD_HWND) { tvd.vis = tvd.running && cmd !== 0; present(); return 1; } if (h === APP_HWND && app.exists) { app.visible = cmd !== 0; if (app.visible) schedulePaint(); else present(); } return 1; },
    UpdateWindow() { schedulePaint(); return 1; },
    SetForegroundWindow() { return 1; },
    InvalidateRect() { schedulePaint(); return 1; },
    BeginPaint(h, ps) { wr32(ps, windowDC); wr32(ps + 4, 0); wr32(ps + 8, 0); wr32(ps + 12, 0); wr32(ps + 16, W); wr32(ps + 20, H); return windowDC; },
    EndPaint() { present(); return 1; },
    SetCapture() { return 0; },
    ReleaseCapture() { return 1; },
    SetTimer(h, id, ms) {
      if (app.timers.has(id)) clearInterval(app.timers.get(id));
      app.timers.set(id, setInterval(() => { if (!app.busy) post(0x0113, id, 0); }, ms));
      return id;
    },
    KillTimer(h, id) { clearInterval(app.timers.get(id)); app.timers.delete(id); return 1; },
    PostQuitMessage() { },
    start_thread(fn, arg) {
      const inst = M;
      app.busy = true;
      if (shell.state) shell.state();
      setTimeout(() => {                                   // let the "working..." frame paint first
        if (inst !== M || inst.dead) return;
        try { M.exports.sim_thread(fn, arg); } catch (e) { crash(e); return; }
        app.busy = false;
        if (shell.state) shell.state();
        schedulePaint();
      }, 80);
    },
  };

  const HAS = new Set(Object.keys(API).concat(["GetDC", "ReleaseDC", "StretchBlt", "GetObjectW", "SHLoadDIBitmap", "CreateDIBSection", "SetFileAttributesW", "RegisterWindowMessageW", "CreateFileMappingW", "MapViewOfFile", "CreateMutexW", "WaitForSingleObject", "ReleaseMutex"]));
  const IMPORTS = Object.assign({}, FS, REG, API, GDI, IMG, WIN, {
    has_api(p) { return HAS.has(wstr(p)) ? 1 : 0; },
  });

  /* ================= stand-in car UI (shown when CE Probe is hidden or closed) ================= */
  const car = {
    screen: "home", toast: "", toastUntil: 0,
    tiles: [["Radio", "icon_radio.png", "radio"], ["Media", "icon_media.png", "media"], ["Bluetooth", "icon_bt.png", "bt"],
            ["NAVI", "icon_navi.png", "navi"], ["AV-in", "icon_avin.png", "avin"], ["Settings", "icon_settings.png", "settings"]],
    title() { return { home: "Home", bt: "Bluetooth", radio: "Radio", media: "Media", avin: "AV-IN", settings: "Settings" }[this.screen] || "Home"; },
    img(name) { const n = lookup("\\ResidentFlash\\CarHMI\\skin\\" + name); return n && images.get(n); },
    tileRect(i) { const c = i % 3, r = (i / 3) | 0; return [110 + c * 200, 90 + r * 170, 180, 150]; },
    draw() {
      const c = dctx;
      c.setTransform(S, 0, 0, S, 0, 0);
      const bg = this.img(this.screen === "bt" ? "bt\\bt_bg.png" : this.screen === "radio" ? "radio\\radio_bg.png" : "main\\bg.png");
      if (bg) c.drawImage(bg, 0, 0, W, H); else { c.fillStyle = "#101828"; c.fillRect(0, 0, W, H); }
      c.fillStyle = "rgba(0,0,0,.45)"; c.fillRect(0, 0, W, 44);
      c.fillStyle = "#e8eef8"; c.font = fontCss(20, 700); c.textBaseline = "middle"; c.textAlign = "left";
      c.fillText(this.screen === "home" ? "RAV4" : "‹  " + this.title(), 16, 22);
      c.textAlign = "right"; const d = new Date(); c.fillText(String(d.getHours()).padStart(2, "0") + ":" + String(d.getMinutes()).padStart(2, "0"), W - 16, 22);
      c.font = fontCss(12, 400); c.fillStyle = "rgba(232,238,248,.55)"; c.fillText("stand-in car UI (simulated)", W - 90, 22);
      c.textAlign = "center";
      if (this.screen === "home") {
        this.tiles.forEach(([label, icon], i) => {
          const [x, y, w, h] = this.tileRect(i), im = this.img("main\\" + icon);
          if (im) c.drawImage(im, x + (w - 96) / 2, y + 8, 96, 96); else { c.fillStyle = "#334"; c.fillRect(x + 42, y + 8, 96, 96); }
          c.fillStyle = "#fff"; c.font = fontCss(18, 700); c.fillText(label, x + w / 2, y + 128);
        });
      } else if (this.screen === "bt") {
        const keys = "123456789*0#";
        c.font = fontCss(28, 700);
        for (let i = 0; i < 12; i++) {
          const x = 70 + (i % 3) * 110, y = 70 + ((i / 3) | 0) * 85;
          c.fillStyle = "rgba(255,255,255,.12)"; c.beginPath(); c.roundRect ? c.roundRect(x, y, 96, 72, 12) : c.rect(x, y, 96, 72); c.fill();
          c.fillStyle = "#fff"; c.fillText(keys[i], x + 48, y + 38);
        }
        const call = this.img("bt\\btn_call.png"), end = this.img("bt\\btn_hangup.png");
        if (call) c.drawImage(call, 470, 150); if (end) c.drawImage(end, 620, 150);
        c.fillStyle = "#cfe0ff"; c.font = fontCss(18, 400); c.fillText("Phone not connected", 600, 270); c.fillText("BT CE:39:F2:09:E0:6C", 600, 295);
      } else {
        c.fillStyle = "rgba(0,0,0,.35)"; c.fillRect(120, 140, 560, 200);
        c.fillStyle = "#fff"; c.font = fontCss(26, 700); c.fillText(this.title(), W / 2, 210);
        c.font = fontCss(16, 400); c.fillText(this.screen === "radio" ? "FM 101.1 MHz (simulated)" : "This screen is a placeholder in the preview", W / 2, 260);
      }
      if (Date.now() < this.toastUntil) {
        c.fillStyle = "rgba(0,0,0,.75)"; c.fillRect(150, 400, 500, 50);
        c.fillStyle = "#ffcf70"; c.font = fontCss(16, 700); c.fillText(this.toast, W / 2, 425);
      }
    },
    tap(x, y) {
      if (this.screen !== "home") { if (y < 44 && x < 220) this.screen = "home"; present(); return; }
      this.tiles.forEach(([, , id], i) => {
        const [tx, ty, w, h] = this.tileRect(i);
        if (x >= tx && x < tx + w && y >= ty && y < ty + h) { if (id === "navi") navi(); else this.screen = id; }
      });
      present();
    },
    say(msg) { this.toast = msg; this.toastUntil = Date.now() + 4000; present(); setTimeout(present, 4100); },
  };

  /* ================= app lifecycle & input ================= */
  async function launch() {
    if (app.exists) {                                               // NAVI again: a second GOCE.exe asks the running one to come back
      M.exports.sim_msg(0x8001, 0, 0); schedulePaint(); present(); return;
    }
    const exe = lookup("\\SDMMC\\GOCE.exe");
    if (!exe) { car.say("NAVI: \\SDMMC\\GOCE.exe not found"); return; }
    handles.clear(); resetGdi(); screenDCh = 0;
    const inst = await WebAssembly.instantiate(wasmModule, { ce: importsFor(wasmModule) });
    M = { exports: inst.exports, memory: inst.exports.memory };
    try { if (!M.exports.sim_start()) throw new Error("CE Probe did not start"); }
    catch (e) { crash(e); return; }
    schedulePaint();
  }
  function navi() { launch(); }
  function importsFor(mod) {
    const o = {};
    for (const imp of WebAssembly.Module.imports(mod)) o[imp.name] = IMPORTS[imp.name] || (() => 0);
    return o;
  }
  let down = false;
  function pointer(kind, x, y) {
    x = Math.max(0, Math.min(W - 1, Math.round(x))); y = Math.max(0, Math.min(H - 1, Math.round(y)));
    if (tvd.vis && tvd.on && !tvd.box) { if (kind === "up") { tvd.vis = tvd.on = false; present(); } return; }   // tvd_service: a tap hides the video
    if (!appVisible()) { if (kind === "down") car.tap(x, y); return; }
    if (app.busy) return;
    const lp = ((y & 0xffff) << 16) | (x & 0xffff);
    if (kind === "down") { down = true; post(0x0201, 1, lp); }
    else if (kind === "move" && down) post(0x0200, 1, lp);
    else if (kind === "up" && down) { down = false; post(0x0202, 0, lp); }
  }
  function key(vk, isDown, scan = 0) {
    if (!appVisible() || app.busy) return;
    post(isDown ? 0x0100 : 0x0101, vk, ((scan & 0xff) << 16) | 1);
  }

  /* ================= sample content ================= */
  async function canvasPng(w, h, paint) {
    const c = document.createElement("canvas"); c.width = w; c.height = h;
    const x = c.getContext("2d"); paint(x, w, h);
    const blob = await new Promise((r) => c.toBlob(r, "image/png"));
    return new Uint8Array(await blob.arrayBuffer());
  }
  function canvasBmp(w, h, paint) {
    const c = document.createElement("canvas"); c.width = w; c.height = h;
    const x = c.getContext("2d"); paint(x, w, h);
    const px = x.getImageData(0, 0, w, h).data, stride = (w * 3 + 3) & ~3, size = 54 + stride * h, b = new Uint8Array(size), v = new DataView(b.buffer);
    b[0] = 66; b[1] = 77; v.setUint32(2, size, true); v.setUint32(10, 54, true); v.setUint32(14, 40, true);
    v.setInt32(18, w, true); v.setInt32(22, h, true); v.setUint16(26, 1, true); v.setUint16(28, 24, true); v.setUint32(34, stride * h, true);
    for (let y = 0; y < h; y++) for (let i = 0; i < w; i++) { const s = (y * w + i) * 4, o = 54 + (h - 1 - y) * stride + i * 3; b[o] = px[s + 2]; b[o + 1] = px[s + 1]; b[o + 2] = px[s]; }
    return b;
  }
  /* a real (tiny) ARM PE file whose only section holds resources: res = [{ type, id (number or name), data }] */
  function makePE(res) {
    const RVA = 0x1000, RAW = 0x200, types = [...new Set(res.map((r) => r.type))].sort((a, b) => a - b);
    const parts = [], strs = [], datas = [];
    // layout: root dir, type dirs, name dirs (one language each), data entries, names, data
    const dirSize = (n) => 16 + n * 8;
    let off = dirSize(types.length);
    const typeDir = new Map(); types.forEach((t) => { const items = res.filter((r) => r.type === t); typeDir.set(t, { off, items }); off += dirSize(items.length); });
    const langDir = new Map(); res.forEach((r) => { langDir.set(r, off); off += dirSize(1); });
    const dataEnt = new Map(); res.forEach((r) => { dataEnt.set(r, off); off += 16; });
    const nameOff = new Map(); res.filter((r) => typeof r.id === "string").forEach((r) => { nameOff.set(r, off); off += 2 + r.id.length * 2; });
    off = (off + 15) & ~15;
    const dataOff = new Map(); res.forEach((r) => { dataOff.set(r, off); off = (off + r.data.length + 15) & ~15; });
    const rsrc = new Uint8Array(off), v = new DataView(rsrc.buffer);
    const dir = (at, named, ids) => { v.setUint16(at + 12, named, true); v.setUint16(at + 14, ids, true); };
    dir(0, 0, types.length);
    types.forEach((t, i) => { v.setUint32(16 + i * 8, t, true); v.setUint32(20 + i * 8, (typeDir.get(t).off | 0x80000000) >>> 0, true); });
    for (const [, { off: to, items }] of typeDir) {
      const sorted = items.filter((r) => typeof r.id === "string").concat(items.filter((r) => typeof r.id !== "string"));
      dir(to, sorted.filter((r) => typeof r.id === "string").length, sorted.filter((r) => typeof r.id !== "string").length);
      sorted.forEach((r, i) => {
        v.setUint32(to + 16 + i * 8, typeof r.id === "string" ? (nameOff.get(r) | 0x80000000) >>> 0 : r.id, true);
        v.setUint32(to + 20 + i * 8, (langDir.get(r) | 0x80000000) >>> 0, true);
      });
    }
    res.forEach((r) => {
      const lo = langDir.get(r); dir(lo, 0, 1); v.setUint32(lo + 16, 0x409, true); v.setUint32(lo + 20, dataEnt.get(r), true);
      const de = dataEnt.get(r); v.setUint32(de, RVA + dataOff.get(r), true); v.setUint32(de + 4, r.data.length, true);
      if (typeof r.id === "string") { const no = nameOff.get(r); v.setUint16(no, r.id.length, true); for (let i = 0; i < r.id.length; i++) v.setUint16(no + 2 + i * 2, r.id.charCodeAt(i), true); }
      rsrc.set(r.data, dataOff.get(r));
    });
    const file = new Uint8Array(RAW + rsrc.length), f = new DataView(file.buffer);
    file[0] = 77; file[1] = 90; f.setUint32(0x3c, 0x40, true);
    file.set([80, 69, 0, 0], 0x40);
    f.setUint16(0x44, 0x01c0, true); f.setUint16(0x46, 1, true); f.setUint16(0x54, 224, true); f.setUint16(0x56, 0x0102, true);
    const o = 0x58;
    f.setUint16(o, 0x10b, true); f.setUint32(o + 28, 0x10000, true); f.setUint32(o + 32, 0x1000, true); f.setUint32(o + 36, 0x200, true);
    f.setUint16(o + 40, 6, true); f.setUint16(o + 48, 6, true); f.setUint32(o + 56, RVA + ((rsrc.length + 0xfff) & ~0xfff), true);
    f.setUint32(o + 60, RAW, true); f.setUint16(o + 68, 9, true); f.setUint32(o + 92, 16, true);
    f.setUint32(o + 112, RVA, true); f.setUint32(o + 116, rsrc.length, true);
    const sec = o + 224; file.set([46, 114, 115, 114, 99], sec);
    f.setUint32(sec + 8, rsrc.length, true); f.setUint32(sec + 12, RVA, true); f.setUint32(sec + 16, rsrc.length, true); f.setUint32(sec + 20, RAW, true);
    f.setUint32(sec + 36, 0x40000040, true);
    file.set(rsrc, RAW);
    return file;
  }
  const sampleMark = (x, w, h) => { x.font = "10px sans-serif"; x.fillStyle = "rgba(255,255,255,.35)"; x.textAlign = "right"; x.fillText("sample", w - 4, h - 4); };
  function bgPaint(c1, c2, label) {
    return (x, w, h) => {
      const g = x.createLinearGradient(0, 0, w, h); g.addColorStop(0, c1); g.addColorStop(1, c2);
      x.fillStyle = g; x.fillRect(0, 0, w, h);
      x.strokeStyle = "rgba(255,255,255,.05)";
      for (let i = -h; i < w; i += 28) { x.beginPath(); x.moveTo(i, h); x.lineTo(i + h, 0); x.stroke(); }
      if (label) { x.font = "bold 140px sans-serif"; x.fillStyle = "rgba(255,255,255,.05)"; x.textAlign = "center"; x.textBaseline = "middle"; x.fillText(label, w / 2, h / 2 + 30); }
      sampleMark(x, w, h);
    };
  }
  function iconPaint(color, glyph) {
    return (x, w, h) => {
      x.fillStyle = color; x.beginPath(); x.roundRect ? x.roundRect(4, 4, w - 8, h - 8, 22) : x.rect(4, 4, w - 8, h - 8); x.fill();
      x.fillStyle = "rgba(255,255,255,.18)"; x.fillRect(4, 4, w - 8, (h - 8) / 2);
      x.fillStyle = "#fff"; x.font = `bold ${glyph.length > 2 ? 30 : 44}px sans-serif`; x.textAlign = "center"; x.textBaseline = "middle"; x.fillText(glyph, w / 2, h / 2 + 2);
      sampleMark(x, w, h);
    };
  }
  function buttonPaint(color, label) {
    return (x, w, h) => {
      x.fillStyle = color; x.beginPath(); x.roundRect ? x.roundRect(0, 0, w, h, 16) : x.rect(0, 0, w, h); x.fill();
      x.fillStyle = "#fff"; x.font = "bold 24px sans-serif"; x.textAlign = "center"; x.textBaseline = "middle"; x.fillText(label, w / 2, h / 2);
    };
  }
  const junk = (n, label) => { const b = new Uint8Array(n); b.set(enc.encode("SAMPLE FILE (browser preview): " + label + "\n")); return b; };

  function tvdRom() {                                     // the two places Home's box patch checks, as on the unit
    const d = junk(17920, "ROM module tvd_service.exe");
    [0x00, 0x30, 0xA0, 0xE3].forEach((b, i) => { d[0x2340 + i] = b; });                     // mov r3, #0
    [..."Release Rear end video Surface Success!"].forEach((ch, i) => { d[0x728 + 2 * i] = ch.charCodeAt(0); d[0x729 + 2 * i] = 0; });
    return d;
  }
  async function buildSample(goceBytes) {
    root = mkdirNode("", 0x10);
    images.clear();
    const vol = (n) => { const d = mkdirNode(n, 0x110); root.kids.set(n.toLowerCase(), d); return d; };
    root.kids.set("windows", mkdirNode("Windows", 0x10));
    ["SDMMC", "ResidentFlash", "ResidentFlash2", "NandFlash", "StaticStore"].forEach(vol);
    mkdirs("\\Temp"); mkdirs("\\My Documents"); mkdirs("\\Program Files");
    const ROM = { attr: 0x1 | 0x4 | 0x40 };
    for (const [n, sz] of [["coredll.dll", 520000], ["gwes.dll", 610000], ["imaging.dll", 140000], ["toolhelp.dll", 9000], ["ole32.dll", 230000],
      ["serial.dll", 24000], ["touch.dll", 18000], ["wavedev.dll", 61000], ["tvin.dll", 33000], ["ddi.dll", 98000], ["fsdmgr.dll", 77000], ["tahoma.ttf", 260000], ["tvd_service.exe", 17920]])
      putFile("\\Windows\\" + n, n === "tvd_service.exe" ? tvdRom() : junk(sz, "ROM module " + n), ROM);
    putFile("\\Windows\\wince.nls", junk(4096, "locale"), ROM);

    const hmi = "\\ResidentFlash\\CarHMI\\";
    putFile(hmi + "CarHMI.exe", junk(1480000, "car UI program (the real name is still unknown)"));
    for (const n of ["UiSkin.dll", "McuLink.dll", "RearCam.dll"]) putFile(hmi + n, junk(180000, n));
    // BtPhone.dll: a real PE whose resources are BT screen images (like ROM programs on the unit), for CE Probe's Extract
    putFile(hmi + "BtPhone.dll", makePE([
      { type: 2, id: 101, data: canvasBmp(400, 240, bgPaint("#300000", "#000000", "BT bg")).slice(14) },
      { type: 2, id: 102, data: canvasBmp(96, 96, iconPaint("#c0392b", "BT")).slice(14) },
      { type: 10, id: 201, data: await canvasPng(120, 80, buttonPaint("#27ae60", "Link")) },
      { type: 10, id: 202, data: await canvasPng(120, 80, buttonPaint("#c0392b", "Unlink")) },
      { type: 10, id: "BT_PHONE", data: await canvasPng(160, 240, iconPaint("#eeeeee", "📱")) },
      { type: 6, id: 1, data: new Uint8Array([3, 0, 66, 0, 84, 0, 33, 0]) },
    ]));
    putFile(hmi + "config.ini", "; SAMPLE config (browser preview)\r\n[Main]\r\nSkin=skin\\main\r\nLanguage=EN\r\nNaviPath=\\SDMMC\\GOCE.exe\r\n\r\n[Bluetooth]\r\nBg=skin\\bt\\bt_bg.png\r\nCallBtn=skin\\bt\\btn_call.png,470,150\r\nHangupBtn=skin\\bt\\btn_hangup.png,620,150\r\n");
    putFile(hmi + "layout.xml", '<?xml version="1.0" encoding="utf-8"?>\r\n<!-- SAMPLE layout (browser preview) -->\r\n<screen name="bt" bg="skin\\bt\\bt_bg.png">\r\n  <button id="call" img="skin\\bt\\btn_call.png" x="470" y="150"/>\r\n  <button id="hangup" img="skin\\bt\\btn_hangup.png" x="620" y="150"/>\r\n</screen>\r\n');
    putFile("\\ResidentFlash\\GpsServer.exe", junk(90000, "GPS server"));
    putFile("\\ResidentFlash2\\MCU\\YC801.151211.bin", junk(65536, "MCU firmware image"));
    putFile("\\NandFlash\\Settings\\carsetting.xml", '<?xml version="1.0"?>\r\n<!-- SAMPLE -->\r\n<settings volume="18" brightness="7" naviPath="\\SDMMC\\GOCE.exe" btName="CAR-KIT"/>\r\n');
    mkdirs("\\NandFlash\\Music");
    putFile("\\StaticStore\\boot.hv", junk(32768, "registry hive"));
    putFile("\\SDMMC\\GOCE.exe", goceBytes);
    putFile("\\SDMMC\\CEProbe.exe", goceBytes);              // the SD card ships Home as GOCE.exe and CE Probe next to it
    putFile("\\SDMMC\\ARCHIVE\\navit-wince-v0.5.8\\navit.exe", junk(2400000, "Navit for Windows CE (sample)"));
    putFile("\\SDMMC\\Games\\Doom\\WinDoom.exe", junk(600000, "Doom port (sample)"));
    putFile("\\SDMMC\\Games\\Solitaire.exe", junk(120000, "Solitaire (sample)"));
    putFile("\\SDMMC\\Apps\\TotalCmd\\cecmd.exe", junk(300000, "Total Commander (sample)"));   // a third-party app (Window lab)
    putFile("\\SDMMC\\Apps\\TotalCmd\\app.txt", "name=Total Commander\r\ndesc=file manager (sample)\r\nexe=cecmd.exe\r\n");
    for (const [f, kb] of [["Music\\Road Trip\\01 Open Highway.mp3", 3800], ["Music\\Road Trip\\02 Night Drive.mp3", 4200], ["Music\\Road Trip\\03 Coastline.mp3", 3100],
      ["Music\\Road Trip\\04 Mountain Pass.mp3", 5100], ["Music\\Chill\\Morning Coffee.wma", 2900], ["Music\\Chill\\Rain on the Roof.mp3", 3600],
      ["Music\\Chill\\Slow Sunday.mp3", 4000], ["Podcasts\\Episode 12 - Engines.mp3", 22000]])
      putFile("\\SDMMC\\" + f, junk(kb * 1024, "sample song (silent in the preview)"));
    putFile("\\SDMMC\\Navi\\readme.txt", "SAMPLE: the real nav SD card may have map files here. Never delete them.\r\n");

    const pngs = [
      ["main\\bg.png", 800, 480, bgPaint("#0d2342", "#03060d", "")],
      ["main\\icon_radio.png", 110, 110, iconPaint("#d9534f", "FM")],
      ["main\\icon_media.png", 110, 110, iconPaint("#8e44ad", "♪")],
      ["main\\icon_bt.png", 110, 110, iconPaint("#1e88e5", "BT")],
      ["main\\icon_navi.png", 110, 110, iconPaint("#2e9d55", "GPS")],
      ["main\\icon_avin.png", 110, 110, iconPaint("#f39c12", "AV")],
      ["main\\icon_settings.png", 110, 110, iconPaint("#5d6d7e", "⚙")],
      ["bt\\bt_bg.png", 800, 480, bgPaint("#0a1f3a", "#000000", "BT")],
      ["bt\\btn_call.png", 130, 80, buttonPaint("#27ae60", "Call")],
      ["bt\\btn_hangup.png", 130, 80, buttonPaint("#c0392b", "End")],
      ["radio\\radio_bg.png", 800, 480, bgPaint("#3a0d0d", "#050000", "FM")],
    ];
    await Promise.all(pngs.map(async ([n, w, h, p]) => decodeNode(putFile(hmi + "skin\\" + n, await canvasPng(w, h, p)))));
    // sample station logos (plain text marks, not the stations' real logos) for Home's Radio page
    for (const [n, t, c] of [["radio_fm", "RÁDIO_FM", "#e53935"], ["fun_radio", "FUN", "#ffb300"], ["fm4", "FM4", "#fdd835"], ["europa_2", "EUROPA 2", "#e91e63"], ["oe3", "Ö3", "#ff5722"]])
      await decodeNode(putFile("\\SDMMC\\Home\\Radio\\" + n + ".bmp", canvasBmp(120, 120, (x, w, h) => {
        x.fillStyle = "#000"; x.fillRect(0, 0, w, h); x.fillStyle = c; x.font = `bold ${t.length > 4 ? 20 : 40}px sans-serif`;
        x.textAlign = "center"; x.textBaseline = "middle"; x.fillText(t, w / 2, h / 2); sampleMark(x, w, h);
      })));
    await decodeNode(putFile("\\ResidentFlash\\logo.bmp", canvasBmp(800, 480, bgPaint("#1b1b1b", "#000", "RAV4"))));
    await decodeNode(putFile("\\Windows\\wallpaper.bmp", canvasBmp(64, 48, bgPaint("#204060", "#102030", "")), ROM));

    // registry (sample: the real values come from CE Probe's first run on the unit)
    for (const k of Object.values(ROOTS)) { k.kids.clear(); k.vals = []; }
    const drv = [
      ["COM1:", "Serial1", "serial.dll", "Serial port 1 (car MCU link)"], ["COM2:", "Serial2", "serial.dll", "Serial port 2 (GPS receiver)"],
      ["COM3:", "Serial3", "serial.dll", "Serial port 3 (Bluetooth module)"], ["TCH1:", "Touch", "touch.dll", "Resistive touch panel"],
      ["KEY1:", "Keypad", "keypad.dll", "Panel buttons"], ["BKL1:", "Backlight", "backlight.dll", "LCD backlight"],
      ["WAV1:", "Audio", "wavedev.dll", "Audio codec"], ["DSK1:", "SDMMC", "sdmemory.dll", "SD card (SDMMC)"],
      ["DSK2:", "NandFlash", "nandfmd.dll", "Internal NAND flash"], ["HCD1:", "EHCI", "ehci.dll", "USB host controller"],
      ["CAM1:", "TVIN", "tvin.dll", "Video input (reversing camera / AV-in)"], ["FMR1:", "Radio", "radio_tef.dll", "FM/AM tuner"],
      ["GIO1:", "GPIO", "gpio.dll", "GPIO / I2C"], ["PWR1:", "Battery", "battdrvr.dll", "Power manager"], ["RTC1:", "RTC", "rtc.dll", "Real-time clock"],
    ];
    drv.forEach(([name, key, dll, friendly], i) => {
      regSet(`Drivers\\Active\\${String(i + 1).padStart(2, "0")}`, { Name: name, Key: `Drivers\\BuiltIn\\${key}`, Hnd: 0x10000 + i * 0x100 });
      regSet(`Drivers\\BuiltIn\\${key}`, { Dll: dll, Prefix: name.slice(0, 3), Index: Number(name[3]), FriendlyName: friendly, Order: 10 + i });
    });
    regSet("Drivers\\BuiltIn\\Serial1", { BaudRate: 115200 });
    regSet("Drivers\\BuiltIn\\Serial2", { BaudRate: 4800 });
    regSet("Init", { Launch10: "shell.exe", Launch20: "device.dll", Launch30: "gwes.dll", Depend30: { bin: [0x14, 0] }, Launch50: "\\ResidentFlash\\CarHMI\\CarHMI.exe", Depend50: { bin: [0x14, 0, 0x1e, 0] } });
    regSet("Software\\Microsoft\\Shell", { ShowTitleBars: 0 });
    regSet("Software\\MTK\\Platform", { Board: "MTK (unknown model)", Version: "A10.2.0" });
    regSet("Software\\CarHMI", { HMI: "ZYC010.1.1 18.10.16.13.36", MCU: "YC801.151211(86)", NaviPath: "\\SDMMC\\GOCE.exe" });
    regSet("System\\GDI\\Rotation", { Angle: 0 });
    regSet("Ident", { Name: "HIZPO-RAV4", Desc: "WinCE head unit (sample)" });
    regSet("ControlPanel\\Volume", { Volume: 0xcccccccc }, 0x80000001);
    regSet(".png", { "": "pngfile" }, 0x80000000);
  }

  /* ================= public ================= */
  return {
    W, H, S,
    async boot(opts) {
      shell = opts.shell || {};
      display = opts.canvas;
      display.width = W * S; display.height = H * S;
      dctx = display.getContext("2d", { willReadFrequently: true });
      dctx.setTransform(S, 0, 0, S, 0, 0);
      wasmModule = await WebAssembly.compile(opts.wasm);
      await buildSample(opts.goce);
      for (const [p, b] of opts.extra || []) putFile(p, b);
      setInterval(() => { if (!appVisible()) present(); }, 1000);
      present();
      await launch();
    },
    navi, pointer, key, gps,
    home() { if (!appVisible()) { car.screen = "home"; present(); } },
    running: () => app.exists, visible: appVisible, busy: () => app.busy,
    // files
    list(dir) { const n = lookup(dir); return n && n.dir ? [...n.kids.values()] : []; },
    lookup, fileBytes,
    async addFile(path, bytes) { const n = putFile(path, bytes); if (isImageName(path)) await decodeNode(n); fsChanged(); },
    walk(dir, fn, prefix = "") { for (const k of this.list(dir)) { const p = dir.replace(/\\$/, "") + "\\" + k.name; if (k.dir) this.walk(p, fn); else fn(p, k); } },
    async reset(goce) { stopApp(); await buildSample(goce); fsChanged(); await launch(); },
  };
})();
