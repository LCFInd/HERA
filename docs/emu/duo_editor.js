// web/fm1backup.js, as a classic script (web/emu/build_wasi.sh): window.FM1Backup
(function (root) {
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
// Local, complete musical archives. Requests name whitelisted objects, never flash addresses.
// 8: the FM6 patch bank of 1.0..1.0.2 (listed empty since 1.0.3: a restore of an older archive's bank moves its patches
// into the user presets restored before it); 9: the user presets' FM6 patches (1.0.3)
const BACKUP_IDS = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 32, 33, 34];
const BACKUP_IDS_V2 = BACKUP_IDS.filter((id) => id !== 9);              // 1.0..1.0.2, and their archives
const BACKUP_IDS_V1 = BACKUP_IDS_V2.filter((id) => id !== 8);           // firmware before FM6, and its archives
const idsOf = (n) => [BACKUP_IDS, BACKUP_IDS_V2, BACKUP_IDS_V1].find((ids) => ids.length === n) || null;
const BACKUP_CMD = { LIST: 65, GET: 66, PUT: 67 };
const BACKUP_CHUNK = 256;
const bkU32 = (n) => Array.from({ length: 5 }, (_, i) => (n >>> (i * 7)) & (i === 4 ? 15 : 127));
const bkR32 = (a, off = 0) => {
  if (a.length < off + 5 || a[off + 4] > 15) throw new Error("Invalid archive number");
  return (a[off] | a[off + 1] << 7 | a[off + 2] << 14 | a[off + 3] << 21 | a[off + 4] << 28) >>> 0;
};
function bkPack(bytes) {
  const a = [];
  for (let off = 0; off < bytes.length; off += 7) {
    const chunk = bytes.subarray(off, off + 7);
    a.push(chunk.reduce((m, b, i) => m | (b >>> 7) << i, 0), ...chunk.map((b) => b & 127));
  }
  return a;
}
function bkUnpack(a, size) {
  const out = new Uint8Array(size); let i = 0, j = 0;
  while (j < size) {
    const n = Math.min(7, size - j), mask = a[i++];
    if (mask == null || mask >>> n) throw new Error("Invalid archive bytes");
    for (let k = 0; k < n; k++) {
      if (a[i] == null || a[i] > 127) throw new Error("Short archive chunk");
      out[j++] = a[i++] | (mask >>> k & 1) << 7;
    }
  }
  if (i !== a.length) throw new Error("Trailing archive bytes");
  return out;
}
function bkCrc(bytes) {
  let c = 0xffffffff;
  for (const b of bytes) {
    c ^= b;
    for (let k = 0; k < 8; k++) c = c >>> 1 ^ (c & 1 ? 0xedb88320 : 0);
  }
  return (~c) >>> 0;
}
function bkCheck(rc) {
  if (rc) throw new Error(({ 1: "Invalid archive object", 2: "Archive data failed validation", 3: "Stop playback first", 4: "Flash write failed", 5: "Start a fresh backup" })[rc] || `Archive error ${rc}`);
}
function bkManifest(a) {
  if (a[0] !== 1) throw new Error("Unsupported archive protocol");
  bkCheck(a[1]);
  const ids = idsOf(a[2]);
  if (!ids || a.length !== 3 + a[2] * 11) throw new Error("Incomplete archive manifest");
  return ids.map((id, i) => {
    const p = 3 + i * 11;
    if (a[p] !== id) throw new Error("Unexpected archive object");
    const size = bkR32(a, p + 1), crc = bkR32(a, p + 6);
    if (size > (id >= 32 ? 81920 : 3840) || (!size && crc)) throw new Error("Archive object too large");
    return { id, size, crc };
  });
}
const bkBase64 = (bytes) => { let s = ""; for (const b of bytes) s += String.fromCharCode(b); return btoa(s); };
function readBackup(file) {
  if (typeof file === "string") file = JSON.parse(file);
  const ids = file && Array.isArray(file.objects) ? idsOf(file.objects.length) : null;
  if (!file || file.format !== "felucca-backup" || file.version !== 1 || !ids)
    throw new Error("Not a complete Felucca backup");
  const objects = file.objects.map((o, i) => {
    if (!o || o.id !== ids[i] || !Number.isInteger(o.size) || o.size < 0 || o.size > (o.id >= 32 ? 81920 : 3840) ||
        !Number.isInteger(o.crc) || o.crc < 0 || o.crc > 0xffffffff || typeof o.data !== "string" ||
        o.data.length !== 4 * Math.ceil(o.size / 3) || !/^(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?$/.test(o.data))
      throw new Error("Invalid backup object");
    const bytes = Uint8Array.from(atob(o.data), (c) => c.charCodeAt(0));
    if (bytes.length !== o.size || bkCrc(bytes) !== o.crc) throw new Error("Backup checksum mismatch");
    if (o.id >= 32 && o.size) {
      if (o.size < 512) throw new Error("Short sample backup");
      const view = new DataView(bytes.buffer), length = view.getUint32(16, true), count = bytes[6];
      if (view.getUint32(0, true) !== 0x504d5346 || view.getUint16(4, true) !== 1 || !count || count > 16 ||
          length !== o.size - 512 || bkCrc(bytes.subarray(512)) !== view.getUint32(20, true)) throw new Error("Invalid sample backup");
      for (let z = 0; z < count; z++) {
        const off = 32 + z * 28, start = view.getUint32(off,true), n = view.getUint32(off+4,true),
          ls = view.getUint32(off+8,true), le = view.getUint32(off+12,true), rate = view.getUint32(off+16,true);
        if (!n || start > length || Math.ceil(n/2) > length - start || n > 163840 || ls > le || le >= n ||
            !rate || rate > 262144 || bytes[off+24] > 88 || bytes[off+25] > bytes[off+26]) throw new Error("Invalid sample zone");
      }
    }
    return { ...o, bytes };
  });
  if (!objects[0].size || !objects[1].size) throw new Error("Backup is missing the current music or settings");
  return { ...file, objects };
}
async function captureBackup(request, firmware, onProgress = () => {}) {
  const manifest = bkManifest(await request([BACKUP_CMD.LIST, []], { timeout: 3000, retries: 0 }));
  const objects = [], total = manifest.reduce((n, o) => n + o.size, 0); let done = 0;
  for (const o of manifest) {
    const bytes = new Uint8Array(o.size);
    for (let off = 0; off < o.size; off += BACKUP_CHUNK) {
      const size = Math.min(BACKUP_CHUNK, o.size - off);
      const a = await request([BACKUP_CMD.GET, [o.id, ...bkU32(off), size & 127, size >>> 7]], { timeout: 1000, retries: 1 });
      bkCheck(a[1]);
      if (a[0] !== o.id || bkR32(a, 2) !== off || (a[7] | a[8] << 7) !== size) throw new Error("Unexpected backup reply");
      bytes.set(bkUnpack(a.slice(9), size), off);
      done += size; onProgress(done, total);
    }
    if (bkCrc(bytes) !== o.crc) throw new Error("The device changed during backup. Try again while stopped.");
    objects.push({ ...o, data: bkBase64(bytes) });
  }
  const file = { format: "felucca-backup", version: 1, firmware, created: new Date().toISOString(), objects };
  readBackup(file); return file;
}
async function restoreBackup(request, file, onProgress = () => {}) {
  const archive = readBackup(file); // Validate every byte before the first destructive request.
  const total = archive.objects.reduce((n, o) => n + o.size, 0); let done = 0;
  const ask = async (r, o = {}) => request(r, { timeout: 4000, retries: 0, ...o });
  const put = async (args) => { const a = await ask([BACKUP_CMD.PUT, args]); bkCheck(a[2]); return a; };
  // Restore live music last. Other objects commit individually; a disconnect can leave a partial restore.
  // (an empty sample slot also empty on the device now is left alone: no erase; DUO has no samples, its slots stay empty)
  const now = bkManifest(await ask([BACKUP_CMD.LIST, []], { timeout: 3000 }));
  const emptyNow = (id) => { const m = now.find((x) => x.id === id); return !!m && !m.size; };
  for (const o of [...archive.objects.slice(2), archive.objects[1], archive.objects[0]]) {
    if (o.id >= 32) {
      const slot = o.id - 32;
      const check = (a) => { if (a[0] !== slot) throw new Error("Unexpected sample reply"); bkCheck(a.at(-1)); };
      if (!o.size && emptyNow(o.id)) continue;
      if (!o.size) check(await ask([14, [slot]]));
      else {
        if (o.size < 512) throw new Error("Short sample backup");
        check(await ask([11, [slot]]));
        for (let off = 512; off < o.size; off += BACKUP_CHUNK) {
          const chunk = o.bytes.subarray(off, off + BACKUP_CHUNK);
          check(await ask([12, [slot, off & 127, off >>> 7 & 127, off >>> 14 & 127, ...bkPack(chunk)]]));
          done += chunk.length; onProgress(done, total);
        }
        check(await ask([13, [slot, ...bkPack(o.bytes.subarray(0, 480))]]));
        done += 512; onProgress(done, total);
      }
    } else {
      if (o.id === 9) {                    // firmware before 1.0.3 does not take id 9 (rc 1 at begin, nothing written): skip it
        const a = await ask([BACKUP_CMD.PUT, [0, o.id, ...bkU32(o.size), ...bkU32(o.crc)]]);
        if (a[2] === 1) { done += o.size; onProgress(done, total); continue; }
        bkCheck(a[2]);
      } else await put([0, o.id, ...bkU32(o.size), ...bkU32(o.crc)]);
      try {
        for (let off = 0; off < o.size; off += BACKUP_CHUNK) {
          const chunk = o.bytes.subarray(off, off + BACKUP_CHUNK);
          await put([1, o.id, ...bkU32(off), ...bkPack(chunk)]);
          done += chunk.length; onProgress(done, total);
        }
        await put([2, o.id]);
      } catch (e) { await put([3, o.id]).catch(() => {}); throw e; }
    }
  }
  return archive;
}

// Installer connection: no editor page or watcher owns this input simultaneously.
class BackupConnection {
  constructor(input, output) {
    this.input = input; this.output = output; this.pending = null;
    input.onmidimessage = (e) => {
      const d = e.data;
      if (d.length < 6 || d[0] !== 240 || d[1] !== 125 || d[2] !== 70 || d[3] !== 76 || d.at(-1) !== 247) return;
      if (this.pending?.cmd === d[4]) { const p = this.pending; this.pending = null; clearTimeout(p.timer); p.resolve(Array.from(d.slice(5, -1))); }
    };
  }
  async request([cmd, args], opt = {}) {
    if (this.pending || this.closed || this.input.state === "disconnected" || this.output.state === "disconnected") throw new Error("Backup connection closed or busy");
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => { this.pending = null; reject(new Error("Backup timed out. Keep the FM-1 connected and stopped.")); }, opt.timeout || 1200);
      this.pending = { cmd, timer, resolve, reject };
      try { this.output.send([240, 125, 70, 76, cmd, ...args, 247]); }
      catch (e) { clearTimeout(timer); this.pending = null; reject(e); }
    });
  }
  close() {
    this.closed = true; this.input.onmidimessage = null;
    if (this.pending) { const p = this.pending; this.pending = null; clearTimeout(p.timer); p.reject(new Error("Backup connection closed")); }
  }
}
root.FM1Backup = { captureBackup, restoreBackup, readBackup, BACKUP_IDS };
})(typeof window !== "undefined" ? window : globalThis);
// SPDX-License-Identifier: GPL-3.0-only
// DUO's editor: the sound (the 32-byte patch and the track's parameters) and the sequencer's two patterns, over the editor
// protocol (web/EDITOR_PROTOCOL.md: SysEx F0 7D 46 4C cmd ... F7). One classic script, no modules, so a page opened from the
// disk can use it: window.DuoEditor = { Client, mount, midiTransport, PATCH, PARAMS }.
//   - web/duo_editor.html: the FM-1 over USB-MIDI (Web MIDI, Chrome / Edge)
//   - the emulator page (web/emu/index.html): its firmware, through the worklet (felucca_web.c web_sysex)
// The client (Client) has no DOM: web/test_duo_editor.mjs drives it against the emulator's firmware in node.
(function (root) {
  "use strict";

  const CMD = { INFO: 1, DUMP: 4, DESC: 5, SET: 3, PRESET: 8, UP_LIST: 16, UP_STORE: 19, UP_LOAD: 20, WATCH: 22, CHANGED: 23,
                RELOAD: 24, PING: 25, STEP_CHANGED: 26, TRACK: 27, TRACK_STEP: 30, TRACK_PARAM: 31,
                DUO_GET: 82, DUO_PUT: 83, DUO_LIST: 84 };
  const PUSHES = new Set([CMD.CHANGED, CMD.RELOAD, CMD.STEP_CHANGED, 32]);
  const ENGI_DUO = 14, DP_SIZE = 32, NPAT = 16, NPATS = 4, NTRK = 4, DUO_OWN = 10;   // (v0.9.0: 4 tracks, patterns A..D)
  // the patch's bytes (firmware/src/eng_duo.c DP_*)
  const DP = { AOCT: 0, AWAV: 1, APW: 2, BOCT: 3, BFREQ: 4, BFINE: 5, BWAV: 6, BPW: 7, LA: 8, LB: 9, LN: 10, SW: 11, KBD: 12,
               MFE: 13, MOB: 14, DDST: 15, MLFO: 16, WDST: 17, TUNE: 18, LFOW: 19, AFREQ: 20, FMT: 21,
               SFE: 22, SOB: 23, SLFO: 24,     // (v0.8.0, format 4: the sources' buses, 0 DIRECT 1 WHEEL)
               DTYPE: 25, DTONE: 26, DOUT: 27 };   // (v0.9.5, format 5: the DRIVE's TYPE 0 SOFT 1 TUBE 2 DIST, TONE, OUTPUT, the sound's own)
  const AW = { SAW: 1, PLS: 2 }, BW = { SAW: 1, TRI: 2, PLS: 4 }, DS = { SYNC: 1, BLO: 2, BKBD: 4 };
  const MD = { AF: 1, APW: 2, BF: 4, BPW: 8, FLT: 16 }, LW = { SAW: 1, TRI: 2, SQR: 4, SET: 8 };
  // the track's parameters a DUO sound uses (core.h P_*; INFO's P_E0 and P_COUNT are checked against these at connect)
  const P = { LEVEL: 0, ATK: 1, DEC: 2, SUS: 3, REL: 4, LRATE: 9, SLEN: 29, SSWING: 31, SGATE: 32, DIST: 33, CHOR: 34,
              DLY: 35, REV: 36, VOICE: 37, GLIDE: 38, E0: 103, COUNT: 111 };
  const PARAMS = {        // a sound file's names for them
    LEVEL: P.LEVEL, GLIDE: P.GLIDE, "LFO RATE": P.LRATE, VOICES: P.VOICE,
    CUTOFF: P.E0, RES: P.E0 + 1, "ENV AMT": P.E0 + 2, "F.ATTACK": P.E0 + 3, "F.DECAY": P.E0 + 4, "F.SUSTAIN": P.E0 + 5,
    "F.RELEASE": P.E0 + 6, ATTACK: P.ATK, DECAY: P.DEC, SUSTAIN: P.SUS, RELEASE: P.REL,
    REVERB: P.REV, DELAY: P.DLY, CHORUS: P.CHOR, DRIVE: P.DIST };
  const SEQ_PARAMS = { LENGTH: P.SLEN, GATE: P.SGATE, SWING: P.SSWING };

  const v14 = (v) => [(v + 8192) & 127, ((v + 8192) >> 7) & 127];
  const rv14 = (a, i) => (a[i] | a[i + 1] << 7) - 8192;
  function cstr(a, i) { let s = ""; while (i < a.length && a[i]) s += String.fromCharCode(a[i++]); return [s, i + 1]; }

  // ------------------------------------------------------------------------------------------------- the client ---
  // transport: { send(Uint8Array whole frame F0..F7), listen(fn(Uint8Array frame)) }
  class Client {
    constructor(transport) {
      this.t = transport;
      this.wait = [];            // requests waiting for their reply: { cmd, match, res, rej, timer }
      this.chain = Promise.resolve();
      this.onPush = () => {};
      transport.listen((f) => this.frame(f));
    }
    frame(f) {
      if (f.length < 6 || f[0] !== 0xF0 || f[1] !== 0x7D || f[2] !== 0x46 || f[3] !== 0x4C) return;
      const cmd = f[4], a = f.subarray(5, f[f.length - 1] === 0xF7 ? f.length - 1 : f.length);
      const k = this.wait.findIndex((w) => w.cmd === cmd && (!w.match || w.match(a)));
      if (k >= 0 && !PUSHES.has(cmd)) {
        const w = this.wait.splice(k, 1)[0];
        clearTimeout(w.timer);
        w.res(a);
        if (cmd !== CMD.DUO_GET || !(a[0] === 0 && a[2] === 0)) return;   // (a patch read is news too)
      }
      this.onPush(cmd, a);
    }
    // one request at a time, as the FM-1 takes them; the reply's args (or a timeout). The FM-1 holds one incoming frame
    // and drops one that comes while it is still busy with the last (firmware/src/usb.c sysex_byte), so a request with no
    // reply is sent again, up to `tries` times: every command here is safe to repeat (a write puts the same values)
    request(cmd, args = [], match = null, ms = 1500, tries = 3) {
      const once = () => new Promise((res, rej) => {
        const w = { cmd, match, res, rej }, now = Date.now();
        // the FM-1 stops pushing its changes 3 s after the last request (editor.c ed_sync): a longer gap (a tab in the
        // background, a computer asleep) and the page's copy may be out of date; the editor catches up (lapsed)
        if (this.sentAt && now - this.sentAt > 2500) this.lapsed = true;
        this.sentAt = now;
        w.timer = setTimeout(() => { this.wait.splice(this.wait.indexOf(w), 1); rej(new Error("timeout")); }, ms);
        this.wait.push(w);
        this.t.send(Uint8Array.from([0xF0, 0x7D, 0x46, 0x4C, cmd, ...args, 0xF7]));
      });
      const run = async () => {
        for (let k = 1; ; k++) {
          try { return await once(); } catch (e) {
            if (k >= tries) throw new Error(`no reply to command ${cmd}` + (cmd === CMD.TRACK_STEP ? ` (step ${args[1] + 1})` : "") +
                                            ` after ${tries} tries: is another editor window connected to the FM-1?`);
          }
        }
      };
      const p = this.chain.then(run, run);
      this.chain = p.catch(() => {});
      return p;
    }
    async info() {
      const a = await this.request(CMD.INFO);
      let [version, i] = cstr(a, 0);
      const o = { version, nengines: a[i], pcount: a[i + 1], gcount: a[i + 2], nstep: a[i + 3], pe0: a[i + 4], duo: false };
      for (let k = 0; k + 3 < a.length; k++)
        if (a[k] === 0x44 && a[k + 1] === 1 && a[k + 2] === DP_SIZE && k + 4 === a.length) { o.duo = true; o.nfactory = a[k + 3]; }
      return o;
    }
    async selected() { const a = await this.request(CMD.TRACK); return { sel: a[0], ntrk: a[1], engine: a[2 + 6 * a[0]] }; }
    // select track k on the device (DUO v0.9.2: its own track switch); -> the track selected
    async selectTrack(k) { const a = await this.request(CMD.TRACK, [k & 3]); return a[0]; }
    async dump() {
      const a = await this.request(CMD.DUMP, [], null, 3000);
      const p = [];
      for (let i = 0; i < P.COUNT; i++) p.push(rv14(a, 2 + 2 * i));
      return { engine: a[0], preset: a[1], p };
    }
    async desc(id) {
      const a = await this.request(CMD.DESC, [0, id], (r) => r[0] === 0 && r[1] === id);
      let i = 9, label, unit;
      [label, i] = cstr(a, i);
      [unit, i] = cstr(a, i);
      const o = { fmt: a[2], min: rv14(a, 3), max: rv14(a, 5), def: rv14(a, 7), label, unit, names: [] };
      if (o.fmt === 8) while (i < a.length) { let s; [s, i] = cstr(a, i); o.names.push(s); }
      return o;
    }
    async set(id, v) { const a = await this.request(CMD.SET, [0, id, ...v14(v)], (r) => r[0] === 0 && r[1] === id); return rv14(a, 2); }
    async factoryNames() {
      const a = await this.request(CMD.DUO_LIST);
      const n = [], count = a[1];
      for (let i = 2, k = 0; k < count; k++) { let s; [s, i] = cstr(a, i); n.push(s); }
      return n;
    }
    // target 0 a track's patch, 1 a factory sound, 2 a user preset's: 32 bytes, or null (rc != 0)
    async patch(target, index) {
      const a = await this.request(CMD.DUO_GET, [target, index], (r) => r[0] === target && r[1] === index);
      return a[2] ? null : Array.from(a.subarray(3, 3 + DP_SIZE));
    }
    async putPatch(track, bytes) {
      const a = await this.request(CMD.DUO_PUT, [0, track, ...bytes.map((b) => b & 127)]);
      if (a[2]) throw new Error(`the device refused the patch (rc ${a[2]})`);
      return Array.from(a.subarray(3, 3 + DP_SIZE));
    }
    async preset(n) { await this.request(CMD.PRESET, [ENGI_DUO, n], null, 3000); }
    async step(track, i) {
      const a = await this.request(CMD.TRACK_STEP, [track, i], (r) => r[0] === track && r[1] === i);
      return stepOf(a, 2);
    }
    async putStep(track, i, s) {
      const a = await this.request(CMD.TRACK_STEP, [track, i, ...stepBytes(s)], (r) => r[0] === track && r[1] === i);
      return stepOf(a, 2);
    }
    async userSlots() {
      const out = [];
      for (let start = 0, total = 1; start < total; start += 16) {
        const a = await this.request(CMD.UP_LIST, [start, 16], (r) => r[0] === start, 3000);
        total = a[2];
        let i = 3;
        for (let k = 0; k < a[1]; k++) {
          const used = a[i], engine = a[i + 1];
          let name; [name, i] = cstr(a, i + 2);
          out.push({ slot: start + k, used: !!used, engine, name });
        }
      }
      return out;
    }
    async loadUser(slot) { const a = await this.request(CMD.UP_LOAD, [slot], null, 3000); return a[1] === 0; }
    async storeUser(slot, name) {
      const nm = Array.from(name.toUpperCase().replace(/[^ -~]/g, "").slice(0, 12), (c) => c.charCodeAt(0));
      const a = await this.request(CMD.UP_STORE, [slot, ...nm, 0], null, 5000);
      return a[1] === 0;
    }
    watch(on) { return this.request(CMD.WATCH, [on ? 1 : 0]); }
    ping() { return this.request(CMD.PING); }
  }
  // a step (TRACK_STEP's bytes from i: n, 4 notes, time, flags, vel, 3 hit bytes, chance, ratchet ...)
  const stepOf = (a, i) => ({ n: a[i], note: a[i + 1], time: a[i + 5], accent: !!(a[i + 6] & 1), slide: !!(a[i + 6] & 2),
                              vel: a[i + 7], ratchet: a[i + 12] || 1 });
  const stepBytes = (s) => [s.n ? 1 : 0, s.note & 127, 0, 0, 0, s.time, (s.accent ? 1 : 0) | (s.slide ? 2 : 0), s.vel || 100,
                            0, 0, 0, 100, Math.min(4, Math.max(1, s.ratchet | 0))];

  // ------------------------------------------------------------------------------------- the values, as shown ---
  const dial = (v, lo = 0, hi = 127) => (10 * (v - lo) / (hi - lo)).toFixed(1);
  const freqCents = (b) => { const d = (b & 127) - 64; return Math.trunc((120 * d * 3969 + 1080 * d * d * d) / 250047); };
  const fmtFreq = (b) => { const c = freqCents(b), a = Math.abs(c), s = c > 0 ? "+" : c < 0 ? "-" : "";
                           return a < 100 ? `${s}${a}C` : `${s}${(Math.round(a / 10) / 10).toFixed(1)}ST`; };
  const fmtPW = (b) => { let w = 0.5 + (b - 64) * 5 / 254; w = Math.min(1, Math.max(0x01000000 / 2 ** 32, w)); return `${Math.round(w * 100)}%`; };
  const fmtTune = (b) => { const x = Math.trunc((b - 64) * 100 / 64); return `${x > 0 ? "+" : ""}${x}C`; };
  const NOTE = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
  const noteName = (n) => NOTE[n % 12] + (Math.floor(n / 12) - 1);

  // ----------------------------------------------------------------------------- MIDI files (Standard MIDI File) ---
  // The sequencer as the device plays it (firmware/src/seq.c seq_step): a step a 16th; a note sounds GATE/128 of its step,
  // through the TIEs after it, and into the next note when it SLIDEs; an ACCENT is velocity 127, otherwise the step's own
  // (96 when none); RATCHET x2..x4 splits the step into that many notes; SWING (core.h swing_step_len) makes the even steps
  // longer by SWING/250 of a step and the odd ones as much shorter, so every odd step starts late.
  const PPQ = 480, T16 = PPQ / 4;
  // steps: the phrase's steps (pattern A's first LENGTH, then B's ...); o: { gate, swing, bpm, repeats, name, channel }
  function seqToMidi(steps, o = {}) {
    const gate = o.gate ?? 64, swing = o.swing ?? 0, bpm = o.bpm || 120, reps = Math.max(1, o.repeats | 0 || 1);
    const ch = ((o.channel || 1) - 1) & 15, n = steps.length, ev = [];
    const late = Math.round(T16 * swing / 250);
    const at = (i) => i * T16 + (i & 1 ? late : 0);          // a step's start (odd steps late)
    const dur = (i) => at(i + 1) - at(i);                      // its length
    for (let r = 0; r < reps; r++) {
      const base = r * n * T16;
      for (let i = 0; i < n; i++) {
        const s = steps[i];
        if (!s || s.time !== 0 || !s.n) continue;               // a REST, a TIE (its note's), an empty step
        const vel = s.accent ? 127 : (s.vel || 96), note = s.note & 127;
        let j = i;
        while (j + 1 < n && steps[j + 1] && steps[j + 1].time === 1) j++;   // the TIEs after it
        const hits = j === i ? Math.min(4, Math.max(1, s.ratchet | 0 || 1)) : 1;
        if (hits > 1) {                                        // RATCHET: the step's parts, each its GATE
          for (let k = 0; k < hits; k++) {
            const t0 = at(i) + Math.round(k * dur(i) / hits);
            ev.push([base + t0, 1, note, vel], [base + t0 + Math.max(1, Math.round(dur(i) / hits * gate / 128)), 0, note, 0]);
          }
          continue;
        }
        let end = at(j) + Math.max(1, Math.round(dur(j) * gate / 128));
        const next = steps[j + 1];
        if (steps[j].slide && next && next.time === 0 && next.n) end = Math.max(end, at(j + 1) + Math.round(T16 / 8));  // legato
        ev.push([base + at(i), 1, note, vel], [base + end, 0, note, 0]);
      }
    }
    ev.sort((a, b) => a[0] - b[0] || a[1] - b[1]);             // (at one tick: the note-offs first)
    const trk = [], vlq = (v) => { const b = [v & 127]; while ((v >>= 7)) b.unshift((v & 127) | 128); return b; };
    const meta = (type, data) => trk.push(0, 0xFF, type, ...vlq(data.length), ...data);
    const name = Array.from(String(o.name || "DUO sequence").slice(0, 60), (c) => c.charCodeAt(0) & 127);
    meta(0x03, name);
    const us = Math.round(60e6 / bpm);
    meta(0x51, [us >> 16 & 255, us >> 8 & 255, us & 255]);
    meta(0x58, [4, 2, 24, 8]);                                 // 4/4
    let t = 0;
    for (const [tick, on, note, vel] of ev) {
      trk.push(...vlq(tick - t), (on ? 0x90 : 0x80) | ch, note, on ? vel : 64);
      t = tick;
    }
    trk.push(...vlq(Math.max(0, reps * n * T16 - t)), 0xFF, 0x2F, 0);
    const u32 = (v) => [v >>> 24 & 255, v >>> 16 & 255, v >>> 8 & 255, v & 255];
    return Uint8Array.from([0x4D, 0x54, 0x68, 0x64, 0, 0, 0, 6, 0, 0, 0, 1, PPQ >> 8, PPQ & 255,
                            0x4D, 0x54, 0x72, 0x6B, ...u32(trk.length), ...trk]);
  }

  // a MIDI file's notes (every track, every channel), with its PPQ and first tempo
  function parseMidi(bytes) {
    const b = bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes);
    const str = (i) => String.fromCharCode(b[i], b[i + 1], b[i + 2], b[i + 3]);
    const u32 = (i) => (b[i] << 24 | b[i + 1] << 16 | b[i + 2] << 8 | b[i + 3]) >>> 0;
    if (b.length < 14 || str(0) !== "MThd") throw new Error("not a MIDI file");
    const ntrk = b[10] << 8 | b[11], div = b[12] << 8 | b[13];
    if (div & 0x8000) throw new Error("SMPTE-timed MIDI files are not supported");
    const notes = [];
    let bpm = null, i = 8 + u32(4), endTick = 0;
    for (let k = 0; k < ntrk && i + 8 <= b.length; k++) {
      const len = u32(i + 4), end = Math.min(b.length, i + 8 + len);
      if (str(i) !== "MTrk") { i = end; continue; }
      let p = i + 8, t = 0, run = 0;
      const open = new Map();
      const vlq = () => { let v = 0, c; do { c = b[p++]; v = v << 7 | c & 127; } while (c & 128 && p < end); return v; };
      while (p < end) {
        t += vlq();
        let st = b[p];
        if (st & 0x80) p++; else st = run;                     // (running status)
        if (st === 0xFF) { const type = b[p++], l = vlq();
          if (type === 0x51 && bpm == null && l === 3) bpm = 60e6 / (b[p] << 16 | b[p + 1] << 8 | b[p + 2]);
          p += l; continue; }
        if (st === 0xF0 || st === 0xF7) { p += vlq(); continue; }
        run = st;
        const hi = st & 0xF0, d1 = b[p++], d2 = hi === 0xC0 || hi === 0xD0 ? 0 : b[p++];
        const key = (st & 15) << 7 | d1;
        if (hi === 0x90 && d2 > 0) {
          if (open.has(key)) { const o = open.get(key); notes.push({ ...o, end: t }); }
          open.set(key, { note: d1, vel: d2, start: t });
        } else if (hi === 0x80 || hi === 0x90) {
          const o = open.get(key);
          if (o) { notes.push({ ...o, end: t }); open.delete(key); }
        }
      }
      for (const o of open.values()) notes.push({ ...o, end: t });
      endTick = Math.max(endTick, t);                          // (the track's end: a pattern's silence at its end counts)
      i = end;
    }
    notes.sort((a, b2) => a.start - b2.start || b2.vel - a.vel || b2.note - a.note);
    return { ppq: div, bpm, notes, endTick };
  }

  // a MIDI file onto `count` steps (16: one pattern, 32: A then B): each note onto its nearest 16th; one note a step (the
  // loudest, then the highest); a note longer than its step: TIEs after it (where nothing else starts); a note held into
  // the next: SLIDE; the same note repeated fast in one step: RATCHET (up to 4); velocity >= 112: ACCENT. Steps with
  // nothing: REST. -> { steps, length (the steps the music, or the file, covers: 1..count), bpm, dropped (notes not kept) }
  function midiToSeq(bytes, count = 16) {
    const { ppq, bpm, notes, endTick } = parseMidi(bytes);
    const q = ppq / 4, slots = Array.from({ length: count }, () => []);
    let last = 0, dropped = 0;
    const burst = new Map();                                   // a pitch's last short note: { k, start } (a RATCHET's hits)
    for (const n of notes) {
      const b = burst.get(n.note), short = n.end - n.start < q / 2;
      if (b && short && n.start - b.start < q * 0.9) { slots[b.k].push(n); continue; }   // (a hit of the step's ratchet)
      const k = Math.round(n.start / q);
      if (k >= count) { dropped++; continue; }
      if (short) burst.set(n.note, { k, start: n.start }); else burst.delete(n.note);
      slots[k].push(n);
      last = Math.max(last, Math.min(count, Math.max(k + 1, Math.round(n.end / q))));
    }
    const steps = Array.from({ length: count }, () => ({ n: 0, note: 48, time: 2, accent: false, slide: false, ratchet: 1, vel: 100 }));
    const kept = new Array(count).fill(null);
    for (let k = 0; k < count; k++) {
      const c = slots[k];
      if (!c.length) continue;
      const top = c.reduce((a, b) => (b.vel > a.vel || (b.vel === a.vel && b.note > a.note) ? b : a));
      const same = c.filter((n) => n.note === top.note);
      dropped += c.length - same.length;
      kept[k] = top;
      Object.assign(steps[k], { n: 1, note: top.note, time: 0, accent: top.vel >= 112, vel: Math.max(1, Math.min(127, top.vel)),
                                ratchet: Math.min(4, same.length) });
      if (same.length > 4) dropped += same.length - 4;
    }
    for (let k = 0; k < count; k++) {
      const n = kept[k];
      if (!n || steps[k].ratchet > 1) continue;
      const len = Math.round((n.end - n.start) / q);
      let j = k + 1;
      for (; j < count && j < k + len && !kept[j]; j++) steps[j] = { ...steps[j], n: 1, note: n.note, time: 1 };
      const nx = kept[j];
      if (nx && j < count && n.end > nx.start && steps[j].time === 0) steps[j - 1].slide = true;   // held into it (overlap)
    }
    last = Math.max(last, Math.min(count, Math.round(endTick / q)));   // (the file's own length, when longer)
    return { steps, length: Math.max(1, last), bpm: bpm ? Math.round(bpm * 10) / 10 : null, dropped };
  }

  // ---------------------------------------------------------------------------------------------------- the page ---
  const CSS = `
.duoed { --bg:#111; --panel:#1b1b1a; --silk:#eeeeea; --mu:#8d8d88; --red:#e0362c; --cap:#0c0c0c; --line:#3a3a37;
  color:var(--silk); background:var(--bg); font:13px/1.35 -apple-system,"Helvetica Neue",Arial,sans-serif; padding:14px;
  border-radius:12px; box-sizing:border-box; max-width:1180px; margin:0 auto; }
.duoed * { box-sizing:border-box; }
.duoed button, .duoed select, .duoed input { font:inherit; color:var(--silk); background:#262624; border:1px solid var(--line);
  border-radius:6px; padding:5px 9px; }
.duoed button { cursor:pointer; } .duoed button:hover:not(:disabled) { border-color:var(--silk); }
.duoed button:disabled, .duoed select:disabled { opacity:.45; cursor:default; }
.duoed .bar { display:flex; flex-wrap:wrap; gap:8px; align-items:center; margin-bottom:12px; }
.duoed .bar .grow { flex:1; }
.duoed .status { color:var(--mu); font-size:12px; min-height:1.3em; margin:-4px 0 10px; }
.duoed .status.err { color:#ff7b6e; }
.duoed .grid { display:grid; grid-template-columns:repeat(auto-fill,minmax(250px,1fr)); gap:10px; }
.duoed section { border:1px solid var(--silk); border-radius:6px; padding:16px 8px 8px; position:relative; background:var(--panel); }
.duoed section > h3 { position:absolute; top:-8px; left:50%; transform:translateX(-50%); margin:0; padding:0 6px;
  background:var(--bg); font-size:11px; letter-spacing:.12em; font-weight:700; white-space:nowrap; }
.duoed .row { display:flex; flex-wrap:wrap; justify-content:space-around; gap:4px 2px; }
.duoed .knob { width:56px; text-align:center; user-select:none; touch-action:none; cursor:ns-resize; outline:none; }
.duoed .knob svg { width:46px; height:46px; display:block; margin:0 auto; }
.duoed .knob:focus-visible svg .ring { stroke:var(--red); }
.duoed .knob .lb, .duoed .sw .lb { font-size:10px; font-weight:700; letter-spacing:.05em; margin-top:1px; white-space:nowrap; }
.duoed .knob .val { font-size:10px; color:var(--mu); }
.duoed .sw { width:54px; text-align:center; }
.duoed .rocker { width:22px; height:30px; padding:0; border-radius:3px; background:#2a2a28; border:1px solid #5c5c5a; position:relative; }
.duoed .rocker::after { content:""; position:absolute; left:2px; right:2px; height:12px; background:var(--silk); border-radius:2px; top:15px; }
.duoed .rocker.on::after { top:2px; }
.duoed .rocker.on { border-color:var(--silk); }
.duoed .three { display:flex; flex-direction:column; gap:2px; align-items:center; }
.duoed .three button { width:52px; padding:2px 0; font-size:10px; border-radius:3px; }
.duoed .three button.on { background:var(--silk); color:#111; border-color:var(--silk); font-weight:700; }
.duoed .sw.src { width:64px; } .duoed .sw.src .knob { margin:0 auto 3px; }
.duoed .seq { margin-top:10px; }
.duoed .steps { display:grid; grid-template-columns:repeat(16,minmax(44px,1fr)); gap:3px; overflow-x:auto; padding-bottom:4px; }
.duoed .step { border:1px solid var(--line); border-radius:4px; padding:4px 2px; text-align:center; font-size:11px; min-width:44px; }
.duoed .step.out { opacity:.35; }
.duoed .step .no { color:var(--mu); font-size:10px; }
.duoed .step .nt { font-weight:700; cursor:ns-resize; touch-action:none; user-select:none; padding:3px 0; }
.duoed .step button { display:block; width:100%; margin-top:2px; padding:1px 0; font-size:10px; border-radius:3px; }
.duoed .step button.on { background:var(--silk); color:#111; }
.duoed .step button.red.on { background:var(--red); color:#fff; border-color:var(--red); }
.duoed .tabs button.on { background:var(--silk); color:#111; }
.duoed .hint { color:var(--mu); font-size:11px; margin-top:6px; }
@media (max-width:600px) { .duoed { padding:10px 8px; } .duoed .knob { width:52px; } }
`;
  function h(tag, attrs = {}, ...kids) {
    const e = document.createElement(tag);
    for (const [k, v] of Object.entries(attrs)) {
      if (k === "class") e.className = v; else if (k.startsWith("on")) e.addEventListener(k.slice(2), v);
      else if (v !== false && v != null) e.setAttribute(k, v === true ? "" : v);
    }
    for (const k of kids.flat()) if (k != null) e.append(k.nodeType ? k : String(k));
    return e;
  }
  const SVGNS = "http://www.w3.org/2000/svg";
  const sv = (tag, a) => { const e = document.createElementNS(SVGNS, tag); for (const k in a) e.setAttribute(k, a[k]); return e; };

  // a knob: drag up / down (or a wheel, or the arrow keys); double-click: its default
  function knob(label, get, set, opts) {
    const o = opts || {}, ticks = o.ticks || 11, def = o.def ?? null;
    const lo0 = () => (typeof o.lo === "function" ? o.lo() : o.lo ?? 0), hi0 = () => (typeof o.hi === "function" ? o.hi() : o.hi ?? 127);
    const fmt = o.fmt || ((v) => dial(v, lo0(), hi0()));
    const el = h("div", { class: "knob", tabindex: 0, role: "slider", "aria-label": label });
    const s = sv("svg", { viewBox: "-24 -24 48 48" });
    for (let k = 0; k < ticks; k++) {
      const a = (-135 + 270 * k / (ticks - 1)) * Math.PI / 180, major = ticks === 11 ? k % 5 === 0 : true, r1 = major ? 22 : 20;
      s.append(sv("line", { x1: 17 * Math.sin(a), y1: -17 * Math.cos(a), x2: r1 * Math.sin(a), y2: -r1 * Math.cos(a),
                            stroke: major ? "#eeeeea" : "#8d8d88", "stroke-width": 1.2 }));
    }
    s.append(sv("circle", { class: "ring", r: 14.5, fill: "none", stroke: "transparent", "stroke-width": 2 }));
    s.append(sv("circle", { r: 12, fill: "#0c0c0c", stroke: "#3a3a37" }));
    const ptr = sv("line", { x1: 0, y1: -3, x2: 0, y2: -11, stroke: "#eeeeea", "stroke-width": 2.4, "stroke-linecap": "round" });
    s.append(ptr);
    const val = h("div", { class: "val" });
    el.append(s, h("div", { class: "lb" }, label), val);
    const draw = () => {
      const v = get();
      if (v == null) { val.textContent = "–"; return; }
      const lo = lo0(), hi = hi0();
      ptr.setAttribute("transform", `rotate(${-135 + 270 * (v - lo) / Math.max(1, hi - lo)})`);
      val.textContent = fmt(v);
      el.setAttribute("aria-valuenow", v);
    };
    const put = (v) => { v = Math.max(lo0(), Math.min(hi0(), Math.round(v))); if (v !== get()) { set(v); draw(); } };
    let y0 = 0, v0 = 0, acc = 0;
    el.addEventListener("pointerdown", (e) => { el.setPointerCapture(e.pointerId); y0 = e.clientY; v0 = get() ?? lo0(); acc = 0; el.focus(); e.preventDefault(); });
    el.addEventListener("pointermove", (e) => {
      if (!el.hasPointerCapture(e.pointerId)) return;
      const span = hi0() - lo0(), px = e.shiftKey ? 600 : 160;    // the whole range in 160 px (shift: fine)
      put(v0 + (y0 - e.clientY) * span / px);
    });
    el.addEventListener("wheel", (e) => { e.preventDefault(); acc += -e.deltaY; const st = Math.trunc(acc / 40); if (st) { acc -= st * 40; put((get() ?? lo0()) + st); } }, { passive: false });
    el.addEventListener("keydown", (e) => {
      const st = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1, PageUp: 10, PageDown: -10 }[e.key];
      if (st) { e.preventDefault(); put((get() ?? lo0()) + st); }
    });
    el.addEventListener("dblclick", () => { const d = typeof def === "function" ? def() : def; if (d != null) put(d); });
    el.draw = draw;
    return el;
  }
  function rocker(label, get, set) {
    const b = h("button", { class: "rocker", "aria-label": label, "aria-pressed": "false" });
    const el = h("div", { class: "sw" }, b, h("div", { class: "lb" }, label));
    b.addEventListener("click", () => { set(!get()); el.draw(); });
    el.draw = () => { const on = !!get(); b.classList.toggle("on", on); b.setAttribute("aria-pressed", on); };
    return el;
  }
  // a modulation source with its bus switch under it (v0.8.0): the knob, then DIRECT / WHEEL
  function source(knobEl, get, set) {
    const bs = ["DIRECT", "WHEEL"].map((n, i) => h("button", { onclick: () => { set(i); el.draw(); } }, n));
    const el = h("div", { class: "sw src" }, knobEl, h("div", { class: "three" }, bs));
    el.draw = () => { knobEl.draw(); const p = get(); bs.forEach((b, i) => b.classList.toggle("on", i === p)); };
    return el;
  }
  function three(label, get, set) {               // the MOD destination: DIRECT / OFF / WHEEL
    const names = ["DIRECT", "OFF", "WHEEL"], bs = names.map((n, i) => h("button", { onclick: () => { set(i); el.draw(); } }, n));
    const el = h("div", { class: "sw" }, h("div", { class: "three" }, bs), h("div", { class: "lb" }, label));
    el.draw = () => { const p = get(); bs.forEach((b, i) => b.classList.toggle("on", i === p)); };
    return el;
  }

  function mount(rootEl, opts = {}) {
    if (!document.getElementById("duoed-css")) document.head.append(h("style", { id: "duoed-css" }, CSS));
    const ui = h("div", { class: "duoed" });
    rootEl.append(ui);
    const st = { client: null, track: 0, patch: null, p: null, desc: {}, steps: [], pat: 0, factory: [], users: [], busy: false,
                 pushT: 0, pending: null, paramT: {} };
    const controls = [];
    const say = (t, err) => { status.textContent = t || ""; status.classList.toggle("err", !!err); };

    // ---- the top bar
    const connectBtn = h("button", { onclick: () => opts.connect && doConnect() }, opts.connectLabel || "Connect");
    const presetSel = h("select", { disabled: true, "aria-label": "Sound" });
    const loadFileBtn = h("button", { disabled: true, onclick: () => pickFile(".json,.duo", loadSoundFile) }, "Open sound…");
    const saveFileBtn = h("button", { disabled: true, onclick: saveSoundFile }, "Save sound…");
    const storeBtn = h("button", { disabled: true, onclick: storeToDevice }, "Store in device…");
    const status = h("div", { class: "status" });
    // the track: the device's selected one (HOME + F G A B there, or these buttons here); everything below is that track's
    const trackBtns = Array.from({ length: NTRK }, (_, k) =>
      h("button", { disabled: true, title: `Track ${k + 1}`, onclick: () => pickTrack(k) }, `T${k + 1}`));
    ui.append(h("div", { class: "bar" }, opts.connect ? connectBtn : null, h("span", { class: "tabs" }, trackBtns), presetSel,
                loadFileBtn, saveFileBtn, storeBtn, h("span", { class: "grow" })), status);
    presetSel.addEventListener("change", () => loadSound(presetSel.value));

    // ---- the patch and parameter helpers
    const pb = (i) => st.patch ? st.patch[i] : null;
    const setPb = (i, v) => { if (!st.patch) return; st.patch[i] = v; sendPatch(); };
    const bit = (i, m) => st.patch ? !!(st.patch[i] & m) : false;
    const setBit = (i, m, on) => setPb(i, on ? pb(i) | m : pb(i) & ~m);
    const pv = (id) => st.p ? st.p[id] : null;
    const setPv = (id, v) => { if (!st.p) return; st.p[id] = v; sendParam(id); };
    const range = (id) => st.desc[id] || { min: 0, max: 127, def: 0 };
    const pk = (label, id, o = {}) => knob(label, () => pv(id), (v) => setPv(id, v),
      { lo: () => range(id).min, hi: () => range(id).max, def: () => range(id).def,
        fmt: (v) => dial(v, range(id).min, range(id).max), ...o });
    const bk = (label, i, o = {}) => knob(label, () => pb(i), (v) => setPb(i, v), o);
    const lfow = () => { const b = pb(DP.LFOW); return b ? b & 7 : LW.TRI; };
    const sw3 = (m) => bit(DP.DDST, m) ? 0 : bit(DP.WDST, m) ? 2 : 1;
    const setSw3 = (m, pos) => {
      if (!st.patch) return;
      st.patch[DP.DDST] = pos === 0 ? pb(DP.DDST) | m : pb(DP.DDST) & ~m;
      st.patch[DP.WDST] = pos === 2 ? pb(DP.WDST) | m : pb(DP.WDST) & ~m;
      sendPatch();
    };
    const oct = (i) => bk("OCTAVE", i, { lo: 0, hi: 3, ticks: 4, fmt: (v) => String(v), def: 1 });
    const sec = (title, ...rows) => h("section", {}, h("h3", {}, title), ...rows.map((r) => h("div", { class: "row" }, r)));
    const add = (...cs) => { controls.push(...cs); return cs; };

    const voices = h("select", { "aria-label": "Voices", disabled: true });
    voices.addEventListener("change", () => setPv(P.VOICE, +voices.value));
    voices.draw = () => {
      const d = st.desc[P.VOICE];
      if (d && voices.options.length !== d.names.length) voices.replaceChildren(...d.names.map((n, i) => h("option", { value: d.min + i }, n)));
      if (pv(P.VOICE) != null) voices.value = pv(P.VOICE);
    };
    controls.push(voices);

    const grid = h("div", { class: "grid" },
      sec("CONTROLLERS", add(bk("TUNE", DP.TUNE, { fmt: fmtTune, def: 64 }), pk("GLIDE", P.GLIDE), pk("LFO RATE", P.LRATE), pk("LEVEL", P.LEVEL)),
          [h("div", { class: "sw" }, voices, h("div", { class: "lb" }, "VOICES"))]),
      sec("OSCILLATOR A", add(oct(DP.AOCT), bk("PULSE W", DP.APW, { fmt: fmtPW, def: 64 }), bk("LEVEL", DP.LA), bk("FREQ", DP.AFREQ, { fmt: fmtFreq, def: 64 })),
          add(rocker("SAW", () => bit(DP.AWAV, AW.SAW), (on) => setBit(DP.AWAV, AW.SAW, on)),
              rocker("PULSE", () => bit(DP.AWAV, AW.PLS), (on) => setBit(DP.AWAV, AW.PLS, on)),
              rocker("SYNC", () => bit(DP.SW, DS.SYNC), (on) => setBit(DP.SW, DS.SYNC, on)))),
      sec("OSCILLATOR B", add(oct(DP.BOCT), bk("PULSE W", DP.BPW, { fmt: fmtPW, def: 64 }), bk("LEVEL", DP.LB), bk("FREQ", DP.BFREQ, { fmt: fmtFreq, def: 64 })),
          add(rocker("SAW", () => bit(DP.BWAV, BW.SAW), (on) => setBit(DP.BWAV, BW.SAW, on)),
              rocker("TRI", () => bit(DP.BWAV, BW.TRI), (on) => setBit(DP.BWAV, BW.TRI, on)),
              rocker("PULSE", () => bit(DP.BWAV, BW.PLS), (on) => setBit(DP.BWAV, BW.PLS, on)),
              rocker("LO FREQ", () => bit(DP.SW, DS.BLO), (on) => setBit(DP.SW, DS.BLO, on)),
              rocker("KBD", () => bit(DP.SW, DS.BKBD), (on) => setBit(DP.SW, DS.BKBD, on)))),
      sec("MIXER", add(bk("OSC A", DP.LA), bk("OSC B", DP.LB), bk("NOISE", DP.LN))),
      sec("FILTER", add(pk("CUTOFF", P.E0), pk("RES", P.E0 + 1), pk("ENV AMT", P.E0 + 2), bk("KBD", DP.KBD))),
      sec("FILTER ENVELOPE", add(pk("ATTACK", P.E0 + 3), pk("DECAY", P.E0 + 4), pk("SUSTAIN", P.E0 + 5), pk("RELEASE", P.E0 + 6))),
      sec("AMP ENVELOPE", add(pk("ATTACK", P.ATK), pk("DECAY", P.DEC), pk("SUSTAIN", P.SUS), pk("RELEASE", P.REL))),
      sec("MODULATION", add(...[["F.ENV AMT", DP.MFE, DP.SFE], ["OSC B AMT", DP.MOB, DP.SOB], ["LFO AMT", DP.MLFO, DP.SLFO]].map(([n, a, b]) =>
            source(bk(n, a), () => (pb(b) ? 1 : 0), (v) => setPb(b, v)))),
          add(three("A FRQ", () => sw3(MD.AF), (p) => setSw3(MD.AF, p)), three("A PW", () => sw3(MD.APW), (p) => setSw3(MD.APW, p)),
              three("B FRQ", () => sw3(MD.BF), (p) => setSw3(MD.BF, p)), three("B PW", () => sw3(MD.BPW), (p) => setSw3(MD.BPW, p)),
              three("FILT", () => sw3(MD.FLT), (p) => setSw3(MD.FLT, p))),
          add(...[["LFO SAW", LW.SAW], ["LFO TRI", LW.TRI], ["LFO SQR", LW.SQR]].map(([n, m]) =>
                rocker(n, () => !!(lfow() & m), (on) => setPb(DP.LFOW, LW.SET | (on ? lfow() | m : lfow() & ~m)))))),
      sec("EFFECTS", add(pk("REVERB", P.REV), pk("DELAY", P.DLY), pk("CHORUS", P.CHOR), pk("DRIVE", P.DIST)),
          add(bk("DRV TYPE", DP.DTYPE, { lo: 0, hi: 2, ticks: 3, fmt: (v) => ["SOFT", "TUBE", "DIST"][v] ?? "SOFT", def: 0 }),
              bk("DRV TONE", DP.DTONE, { def: 64 }), bk("DRV OUT", DP.DOUT, { def: 64 }))));
    ui.append(grid);

    // ---- the sequencer
    const tabs = Array.from({ length: NPATS }, (_, k) =>
      h("button", { onclick: () => { st.pat = k; drawSteps(); } }, "PATTERN " + "ABCD"[k]));
    const stepsEl = h("div", { class: "steps" });
    const seqKnobs = add(pk("LENGTH", P.SLEN, { fmt: (v) => String(v) }), pk("GATE", P.SGATE), pk("SWING", P.SSWING));
    const openSeqBtn = h("button", { disabled: true, onclick: () => pickFile(".json", loadSeqFile) }, "Open sequence…");
    const saveSeqBtn = h("button", { disabled: true, onclick: saveSeqFile }, "Save sequence…");
    // MIDI files: which part (A, B, A then B), how many times (export), the tempo written in it
    const midiWhich = h("select", { "aria-label": "MIDI: which pattern" },
      ..."ABCD".split("").map((p) => h("option", { value: p }, "Pattern " + p)),
      h("option", { value: "AB" }, "A then B"), h("option", { value: "ABCD" }, "A, B, C, D"));
    const midiReps = h("select", { "aria-label": "MIDI export: repeats" }, [1, 2, 4, 8].map((r) => h("option", { value: r }, `×${r}`)));
    const midiBpm = h("input", { type: "number", min: 20, max: 300, value: 120, style: "width:5.2em", "aria-label": "MIDI export: tempo (BPM)" });
    try { const v = +localStorage.getItem("duoed.bpm"); if (v >= 20 && v <= 300) midiBpm.value = v; } catch (e) { /* (no storage) */ }
    // (v0.9.7) copy the pattern shown to any track's pattern: its 16 steps (not LENGTH, GATE or SWING: the track's own)
    const cpTrack = h("select", { "aria-label": "Copy to: track" }, [0, 1, 2, 3].map((k) => h("option", { value: k }, "Track " + (k + 1))));
    const cpPat = h("select", { "aria-label": "Copy to: pattern" }, [0, 1, 2, 3].map((k) => h("option", { value: k }, "Pattern " + "ABCD"[k])));
    const cpBtn = h("button", { disabled: true, onclick: () => copyPattern(+cpTrack.value, +cpPat.value) }, "Copy");
    const cpFrom = h("span", { style: "font-size:12px" });
    const midiOutBtn = h("button", { disabled: true, onclick: exportMidi }, "Export MIDI…");
    const midiInBtn = h("button", { disabled: true, onclick: () => pickBinary(".mid,.midi,audio/midi", importMidi) }, "Import MIDI…");
    ui.append(h("section", { class: "seq" }, h("h3", {}, "SEQUENCER"),
      h("div", { class: "bar tabs" }, tabs, h("span", { class: "grow" }), openSeqBtn, saveSeqBtn),
      stepsEl, h("div", { class: "row" }, seqKnobs),
      h("div", { class: "bar copy" }, h("b", { style: "font-size:11px;letter-spacing:.1em" }, "COPY PATTERN"), cpFrom,
        h("span", { style: "color:var(--mu);font-size:11px" }, "to"), cpTrack, cpPat, cpBtn),
      h("div", { class: "bar midi" }, h("b", { style: "font-size:11px;letter-spacing:.1em" }, "MIDI FILE"), midiWhich, midiReps,
        midiBpm, h("span", { style: "color:var(--mu);font-size:11px" }, "BPM"), h("span", { class: "grow" }), midiInBtn, midiOutBtn),
      h("div", { class: "hint" }, "Drag a note up or down (or use the wheel) to change it. NOTE / TIE / REST cycles the step's kind; ACC and SLD are accent and slide; x1–x4 is the ratchet.")));

    // (v0.9.8) the whole FM-1 to a file and back: the music now (four tracks' sounds, every pattern, the SONG, the effects), the
    // projects P1..P4, the 32 saved sounds, the settings (web/fm1backup.js: the editor protocol's archive, checked byte by byte;
    // the emulator's build puts a classic copy of it before this script: root.FM1Backup)
    const bkBtn = h("button", { disabled: true, onclick: backupDevice }, "Back up everything…");
    const rsBtn = h("button", { disabled: true, onclick: () => pickFile(".json,application/json", restoreDevice) }, "Restore everything…");
    ui.append(h("section", { class: "seq" }, h("h3", {}, "DEVICE"),
      h("div", { class: "bar" }, bkBtn, rsBtn, h("span", { class: "grow" })),
      h("div", { class: "hint" }, "One file with everything on the FM-1: the four tracks' sounds and patterns, the SONG, the effects, " +
        "the projects P1–P4, the 32 saved sounds and the settings. Restoring replaces all of it: stop the music first.")));
    // fm1backup.js asks request([cmd, args], { timeout, retries }) for the reply's bytes after cmd: the client's request is that
    const bkRequest = ([cmd, args], o = {}) => st.client.request(cmd, args, null, o.timeout || 1500, (o.retries ?? 0) + 1);
    async function backupDevice() {
      const BK = root.FM1Backup;
      if (!BK) return say("This page has no backup code (open the DUO Editor or the emulator page).", true);
      try {
        const inf = await st.client.info();
        const file = await BK.captureBackup(bkRequest, inf.version.replace(/^FELUCCA /, "DUO "), (d, n) => say(`Backing up… ${Math.round(d * 100 / Math.max(1, n))} %`));
        const d = new Date(), z = (v) => String(v).padStart(2, "0");
        download(`DUO-backup-${d.getFullYear()}-${z(d.getMonth() + 1)}-${z(d.getDate())}.json`, file);
        say(`Backed up: ${file.objects.filter((o) => o.size).length} parts, ${Math.round(file.objects.reduce((n, o) => n + o.size, 0) / 1024)} KB.`);
      } catch (e) { say(`Backup failed: ${e.message}`, true); }
    }
    async function restoreDevice(o) {
      const BK = root.FM1Backup;
      if (!BK) return say("This page has no backup code (open the DUO Editor or the emulator page).", true);
      try { BK.readBackup(o); } catch (e) { return say(`Not a backup this editor can restore: ${e.message}`, true); }
      if (!confirm(`Restore ${o.firmware || "this backup"} from ${(o.created || "").slice(0, 10) || "an unknown date"}?\n\n` +
                   "Everything on the FM-1 is replaced: the music now, the projects P1–P4, the 32 saved sounds and the settings.")) return;
      try {
        await BK.restoreBackup(bkRequest, o, (d, n) => say(`Restoring… ${Math.round(d * 100 / Math.max(1, n))} %`));
        await catchUp();
        say("Restored. The FM-1 has everything from the backup.");
      } catch (e) { say(`Restore failed: ${e.message}`, true); }
    }

    function drawSteps() {
      tabs.forEach((b, k) => b.classList.toggle("on", k === st.pat));
      cpFrom.textContent = `track ${st.track + 1}, pattern ${"ABCD"[st.pat]}`;
      const len = pv(P.SLEN) ?? 16;
      stepsEl.replaceChildren(...Array.from({ length: NPAT }, (_, j) => {
        const i = st.pat * NPAT + j, s = st.steps[i];
        if (!s) return h("div", { class: "step" }, "–");
        const kind = s.time === 2 ? "REST" : s.time === 1 ? "TIE" : s.n ? "NOTE" : "—";
        const nt = h("div", { class: "nt", title: "drag or wheel: the note" }, s.time === 0 && s.n ? noteName(s.note) : s.time === 1 ? "~" : "·");
        let y0 = 0, n0 = 0;
        nt.addEventListener("pointerdown", (e) => { nt.setPointerCapture(e.pointerId); y0 = e.clientY; n0 = s.note; e.preventDefault(); });
        nt.addEventListener("pointermove", (e) => {
          if (!nt.hasPointerCapture(e.pointerId)) return;
          const n = Math.max(0, Math.min(127, n0 + Math.round((y0 - e.clientY) / 8)));
          if (n !== s.note) { s.note = n; s.n = 1; if (s.time !== 0) s.time = 0; nt.textContent = noteName(n); queueStep(i); }
        });
        nt.addEventListener("pointerup", () => drawSteps());
        nt.addEventListener("wheel", (e) => { e.preventDefault(); s.note = Math.max(0, Math.min(127, s.note + (e.deltaY < 0 ? 1 : -1))); s.n = 1; s.time = 0; queueStep(i); drawSteps(); }, { passive: false });
        const btn = (t, on, f, cls = "") => h("button", { class: (on ? "on " : "") + cls, onclick: () => { f(); queueStep(i); drawSteps(); } }, t);
        return h("div", { class: "step" + (j >= len ? " out" : "") }, h("div", { class: "no" }, j + 1), nt,
          btn(kind, false, () => { if (s.time === 2 || (!s.n && s.time === 0)) { s.time = 0; s.n = 1; if (!s.note) s.note = 48; } else if (s.time === 0) s.time = 1; else s.time = 2; }),
          btn("ACC", s.accent, () => { s.accent = !s.accent; }, "red"),
          btn("SLD", s.slide, () => { s.slide = !s.slide; }),
          btn("x" + (s.ratchet || 1), false, () => { s.ratchet = (s.ratchet % 4) + 1; }));
      }));
    }

    // ---- sending: a patch byte, a parameter, a step (each coalesced: a drag sends its latest value)
    function sendPatch() {
      if (st.pendingPatch) return;
      st.pendingPatch = setTimeout(async () => {
        st.pendingPatch = null;
        try {
          await st.client.putPatch(st.track, st.patch.slice());
          if (st.slot !== DUO_OWN) { st.slot = DUO_OWN; showSlot(); }   // (the device's SLOT: its own patch now)
        } catch (e) { say(e.message, true); }
      }, 25);
    }
    function sendParam(id) {
      if (st.paramT[id]) return;
      st.paramT[id] = setTimeout(async () => {
        st.paramT[id] = null;
        try { st.p[id] = await st.client.set(id, st.p[id]); if (id === P.SLEN) drawSteps(); } catch (e) { say(e.message, true); }
      }, 25);
    }
    const stepT = {};
    function queueStep(i) {
      clearTimeout(stepT[i]);
      stepT[i] = setTimeout(async () => {
        stepT[i] = null;
        try {
          const r = await st.client.putStep(st.track, i, { ...st.steps[i] });
          if (!stepT[i]) Object.assign(st.steps[i], r);   // (the same object: the page's buttons hold it; a newer edit wins)
        } catch (e) { say(e.message, true); }
      }, 60);
    }

    function drawAll() { controls.forEach((c) => c.draw && c.draw()); drawSteps(); }
    function enable(on) {
      [presetSel, loadFileBtn, saveFileBtn, storeBtn, openSeqBtn, saveSeqBtn, cpBtn, bkBtn, rsBtn, voices, midiOutBtn, midiInBtn, ...trackBtns].forEach((e) => { e.disabled = !on; });
    }

    // ---- reading everything
    async function readSound() {
      const c = st.client, d = await c.dump();
      st.p = d.p;
      st.slot = d.p[P.E0 + 7];
      st.patch = await c.patch(0, st.track);
      if (!st.patch) throw new Error("the selected track does not play DUO");
      drawAll();
      showSlot();
    }
    async function readSteps() {
      for (let i = 0; i < NPATS * NPAT; i++) st.steps[i] = await st.client.step(st.track, i);
      drawSteps();
    }
    function showTrack() { trackBtns.forEach((b, k) => b.classList.toggle("on", k === st.track)); }
    // a track: the device switches to it, and the page reads its sound and steps
    async function useTrack(k) {
      st.track = k;
      showTrack();
      say(`Reading track ${k + 1}…`);
      await readSound();
      await readSteps();
      say(`Track ${k + 1}.`);
    }
    async function pickTrack(k) {
      if (!st.client || k === st.track || st.following) return;
      st.following = true;                               // (the device's push of the new track's patch: no second read)
      try { await useTrack(await st.client.selectTrack(k)); } catch (e) { say(e.message, true); } finally { st.following = false; }
    }
    function fillPresets() {
      const opt = (v, t) => h("option", { value: v }, t);
      presetSel.replaceChildren(opt("", "— sound —"),
        h("optgroup", { label: "Factory" }, st.factory.map((n, k) => opt("f" + k, `D${k + 1} ${n}`))),
        h("optgroup", { label: "Stored in the device" }, st.users.filter((u) => u.used && u.engine === ENGI_DUO).map((u) => opt("u" + u.slot, `${u.slot + 1}: ${u.name}`))));
      showSlot();
    }
    function showSlot() {
      const s = st.slot, f = s != null && s !== DUO_OWN ? (s < 10 ? s : s - 1) : -1;
      presetSel.value = f >= 0 && f < st.factory.length ? "f" + f : "";
      if (presetSel.options[0]) presetSel.options[0].textContent = s === DUO_OWN ? "OWN (edited)" : "— sound —";
    }
    async function loadSound(v) {
      if (!v) return;
      try {
        if (v[0] === "f") await st.client.preset(+v.slice(1));
        else if (!(await st.client.loadUser(+v.slice(1)))) throw new Error("that slot is empty");
        await readSound();
        say("Loaded.");
      } catch (e) { say(e.message, true); }
    }

    // ---- pushes: the device's own changes
    function onPush(cmd, a) {
      if (cmd === CMD.DUO_GET && a[0] === 0 && a[1] !== st.track && a[1] < NTRK && !a[2]) {
        if (!st.following) {                             // another track selected on the device (HOME + key): follow it
          st.following = true;
          useTrack(a[1]).catch((e) => say(e.message, true)).finally(() => { st.following = false; });
        }
      } else if (cmd === CMD.DUO_GET && a[0] === 0 && a[1] === st.track && !a[2]) {
        if (st.pendingPatch) return;                     // (ours wins: it is on its way)
        st.patch = Array.from(a.subarray(3, 3 + DP_SIZE));
        controls.forEach((c) => c.draw && c.draw());
      } else if (cmd === CMD.CHANGED && a[0] === 0 && st.p) {
        const id = a[1];
        if (st.paramT[id]) return;
        st.p[id] = rv14(a, 2);
        if (id === P.E0 + 7) { st.slot = st.p[id]; showSlot(); }
        controls.forEach((c) => c.draw && c.draw());
        if (id === P.SLEN) drawSteps();
      } else if (cmd === CMD.RELOAD) {
        readSound().catch((e) => say(e.message, true));
      } else if (cmd === CMD.STEP_CHANGED && a[a.length - 1] === st.track) {
        const i = a[0];
        if (i < NPATS * NPAT) st.client.step(st.track, i).then((s) => { st.steps[i] = s; drawSteps(); }).catch(() => {});
      }
    }

    // ---- connecting
    async function attach(client) {
      st.client = client;
      client.onPush = onPush;
      say("Reading the device…");
      try {
        const inf = await client.info();
        if (!inf.duo) throw new Error(`this firmware (${inf.version}) has no DUO patch commands: install DUO v0.7.0 or later`);
        if (inf.pe0 !== P.E0 || inf.pcount !== P.COUNT) throw new Error(`unexpected firmware layout (${inf.version}): update the editor`);
        const t = await client.selected();
        st.track = t.sel;
        showTrack();
        for (const id of [...Object.values(PARAMS), ...Object.values(SEQ_PARAMS)]) st.desc[id] = await client.desc(id);
        st.factory = await client.factoryNames();
        await readSound();
        await readSteps();
        st.users = await client.userSlots();
        fillPresets();
        await client.watch(true);
        clearInterval(st.ping);
        client.lapsed = false;
        st.ping = setInterval(() => client.ping().then(() => { if (client.lapsed) catchUp(); }).catch(() => {}), 1000);
        enable(true);
        say(`Connected: ${inf.version.replace(/^FELUCCA /, "DUO ")}.`);
        if (opts.onConnected) opts.onConnected(inf);
      } catch (e) {
        enable(false);
        say(e.message, true);
        throw e;
      }
    }
    // after a gap in the requests the FM-1 stopped pushing its changes: watch again and read everything again
    async function catchUp() {
      const c = st.client;
      if (!c || st.catching) return;
      st.catching = true;
      c.lapsed = false;
      try {
        await c.watch(true);
        await readSound();
        await readSteps();
        st.users = await c.userSlots();
        fillPresets();
      } catch (e) { say(e.message, true); } finally { st.catching = false; }
    }
    async function doConnect() {
      try { const c = await opts.connect(); if (c) await attach(c); } catch (e) { say(e.message || String(e), true); }
    }

    // ---- files: a sound (its patch and its parameters), a sequence (the 32 steps and LENGTH GATE SWING)
    function download(name, obj) {
      const url = URL.createObjectURL(new Blob([JSON.stringify(obj, null, 1)], { type: "application/json" }));
      const a = h("a", { href: url, download: name });
      document.body.append(a); a.click(); a.remove();
      setTimeout(() => URL.revokeObjectURL(url), 1000);
    }
    function pickFile(accept, then) {
      const i = h("input", { type: "file", accept });
      i.addEventListener("change", async () => {
        const f = i.files[0];
        if (!f) return;
        try { await then(JSON.parse(await f.text()), f.name); } catch (e) { say(`${f.name}: ${e.message}`, true); }
      });
      i.click();
    }
    const fileName = (s) => (s || "sound").trim().replace(/[^\w\- ]+/g, "").replace(/\s+/g, "_") || "sound";
    async function saveSoundFile() {
      try { await readSound(); } catch (e) { say(e.message, true); return; }   // (the device's sound as it is now)
      const name = prompt("Name of the sound", presetSel.selectedOptions[0] && presetSel.value ? presetSel.selectedOptions[0].text.replace(/^D?\d+:? /, "") : "MY SOUND");
      if (name == null) return;
      const params = {};                                     // (v0.9.9: LEVEL is the track's, the mixer's: not the sound's)
      for (const [k, id] of Object.entries(PARAMS)) if (id !== P.LEVEL) params[k] = st.p[id];
      download(fileName(name) + ".duo.json", { format: "duo-sound", version: 1, name: name.toUpperCase().slice(0, 12), patch: st.patch.slice(), params });
    }
    async function loadSoundFile(o) {
      if (o.format !== "duo-sound" || !Array.isArray(o.patch) || o.patch.length !== DP_SIZE) throw new Error("not a DUO sound file");
      st.patch = await st.client.putPatch(st.track, o.patch.map((b) => b | 0));
      for (const [k, id] of Object.entries(PARAMS))         // (a file's LEVEL, of before v0.9.9, left: the track keeps its own)
        if (id !== P.LEVEL && Number.isFinite(o.params?.[k])) st.p[id] = await st.client.set(id, o.params[k] | 0);
      st.slot = DUO_OWN;
      drawAll(); showSlot();
      say(`Loaded ${o.name || "the sound"} (not stored in the device until you store it).`);
    }
    async function saveSeqFile() {
      say(`Reading track ${st.track + 1}'s sequence…`);
      try { await readSound(); await readSteps(); } catch (e) { say(e.message, true); return; }   // (as the device has it now)
      say("");
      const name = prompt("Name of the sequence", "MY SEQUENCE");
      if (name == null) return;
      const seq = {};
      for (const [k, id] of Object.entries(SEQ_PARAMS)) seq[k] = st.p[id];
      download(fileName(name) + ".duoseq.json", { format: "duo-sequence", version: 2, name, ...seq,   // (v2: A..D; v1 held A, B)
        patterns: Array.from({ length: NPATS }, (_, k) => k).map((k) => st.steps.slice(k * NPAT, k * NPAT + NPAT).map((s) =>
          ({ note: s.note, kind: s.time === 2 ? "rest" : s.time === 1 ? "tie" : s.n ? "note" : "empty", accent: s.accent, slide: s.slide, ratchet: s.ratchet, vel: s.vel }))) });
    }
    // the pattern shown (track st.track, st.pat) into track t's pattern p, as the device has it now
    async function copyPattern(t, p) {
      const from = st.track, fp = st.pat;
      if (t === from && p === fp) return say("That is the same pattern.");
      try {
        const src = [], dst = [];
        for (let j = 0; j < NPAT; j++) src.push(await st.client.step(from, fp * NPAT + j));
        for (let j = 0; j < NPAT; j++) dst.push(await st.client.step(t, p * NPAT + j));
        if (dst.some((s) => s.n || s.time) &&
            !confirm(`Replace track ${t + 1}'s pattern ${"ABCD"[p]} with track ${from + 1}'s pattern ${"ABCD"[fp]}?`)) return;
        say(`Copying to track ${t + 1}, pattern ${"ABCD"[p]}…`);
        for (let j = 0; j < NPAT; j++) {
          const r = await st.client.putStep(t, p * NPAT + j, src[j]);
          if (t === st.track) st.steps[p * NPAT + j] = r;
        }
        drawSteps();
        say(`Copied track ${from + 1}'s pattern ${"ABCD"[fp]} to track ${t + 1}'s pattern ${"ABCD"[p]}.`);
      } catch (e) { say(e.message, true); }
    }
    async function loadSeqFile(o) {
      if (o.format !== "duo-sequence" || !Array.isArray(o.patterns)) throw new Error("not a DUO sequence file");
      say(`Writing the sequence to track ${st.track + 1}…`);
      const np = Math.max(1, Math.min(NPATS, o.patterns.length));   // (a v1 file: A and B; the others kept)
      for (let k = 0; k < np; k++)
        for (let j = 0; j < NPAT; j++) {
          const s = (o.patterns[k] || [])[j] || { kind: "empty" }, i = k * NPAT + j;
          const step = { n: s.kind === "empty" ? 0 : 1, note: Math.max(0, Math.min(127, s.note | 0 || 48)),
                         time: s.kind === "tie" ? 1 : s.kind === "rest" ? 2 : 0, accent: !!s.accent, slide: !!s.slide,
                         ratchet: s.ratchet || 1, vel: s.vel || 100 };
          st.steps[i] = await st.client.putStep(st.track, i, step);
        }
      for (const [k, id] of Object.entries(SEQ_PARAMS))
        if (Number.isFinite(o[k])) st.p[id] = await st.client.set(id, o[k] | 0);
      drawAll();
      say(`Loaded the sequence ${o.name || ""}.`);
    }
    // ---- MIDI files
    function pickBinary(accept, then) {
      const i = h("input", { type: "file", accept });
      i.addEventListener("change", async () => {
        const f = i.files[0];
        if (!f) return;
        try { await then(new Uint8Array(await f.arrayBuffer()), f.name); } catch (e) { say(`${f.name}: ${e.message}`, true); }
      });
      i.click();
    }
    const patsOf = (which) => which.split("").map((c) => "ABCD".indexOf(c)).filter((k) => k >= 0);
    function phrase(which) {                         // the steps that play: each pattern's first LENGTH
      const len = Math.max(1, Math.min(NPAT, pv(P.SLEN) ?? 16)), pats = patsOf(which);
      return pats.flatMap((k) => st.steps.slice(k * NPAT, k * NPAT + len));
    }
    function exportMidi() {
      const which = midiWhich.value, bpm = Math.max(20, Math.min(300, +midiBpm.value || 120));
      try { localStorage.setItem("duoed.bpm", String(bpm)); } catch (e) { /* (no storage) */ }
      const name = prompt("Name of the MIDI file", `DUO T${st.track + 1} ${which.split("").join("+")}`);
      if (name == null) return;
      const bytes = seqToMidi(phrase(which), { gate: pv(P.SGATE), swing: pv(P.SSWING), bpm, repeats: +midiReps.value, name });
      const url = URL.createObjectURL(new Blob([bytes], { type: "audio/midi" }));
      const a = h("a", { href: url, download: fileName(name) + ".mid" });
      document.body.append(a); a.click(); a.remove();
      setTimeout(() => URL.revokeObjectURL(url), 1000);
      say(`Exported track ${st.track + 1}'s ${which.length > 1 ? "patterns " + which.split("").join(", ") : "pattern " + which} at ${bpm} BPM.`);
    }
    async function importMidi(bytes, fname) {
      const which = midiWhich.value, pats = patsOf(which), count = pats.length * NPAT, first = pats[0] * NPAT;   // (A, B / AB / ABCD: in a row)
      const r = midiToSeq(bytes, count);
      if (!r.steps.some((s) => s.n && s.time === 0)) throw new Error("no notes in its first " + count + " sixteenths");
      say("Writing the pattern…");
      for (let k = 0; k < count; k++) st.steps[first + k] = await st.client.putStep(st.track, first + k, r.steps[k]);
      const len = Math.max(1, Math.min(NPAT, r.length));   // (LENGTH is both patterns')
      st.p[P.SLEN] = await st.client.set(P.SLEN, len);
      if (r.bpm) midiBpm.value = Math.round(r.bpm);
      drawAll();
      say(`Imported ${fname} into track ${st.track + 1}'s ${which.length > 1 ? "patterns " + which.split("").join(", ") : "pattern " + which} (LENGTH ${len}` +
          (r.bpm ? `, the file's tempo ${r.bpm} BPM` : "") + (r.dropped ? `; ${r.dropped} note${r.dropped > 1 ? "s" : ""} left out: one note a step, the first ${count} sixteenths` : "") + ").");
    }

    async function storeToDevice() {
      try {
        st.users = await st.client.userSlots();
        const free = st.users.find((u) => !u.used), list = st.users.map((u) => `${u.slot + 1}: ${u.used ? u.name : "(empty)"}`).join("\n");
        const ans = prompt(`Store the sound in which slot?\n${list}`, free ? String(free.slot + 1) : "1");
        if (ans == null) return;
        const slot = (+ans | 0) - 1, u = st.users[slot];
        if (!u) throw new Error("no such slot");
        if (u.used && !confirm(`Slot ${slot + 1} holds ${u.name}. Replace it?`)) return;
        const name = prompt("Its name (12 letters)", u.used ? u.name : "MY SOUND");
        if (name == null) return;
        if (!(await st.client.storeUser(slot, name))) throw new Error("the device could not store it");
        st.users = await st.client.userSlots();
        fillPresets();
        say(`Stored in slot ${slot + 1}.`);
      } catch (e) { say(e.message, true); }
    }

    enable(false);
    drawAll();
    say(opts.idle || "");
    return { attach, connect: doConnect, state: st };
  }

  // ----------------------------------------------------------------------------- Web MIDI: the FM-1 over USB ---
  async function midiTransport(pick) {
    if (!navigator.requestMIDIAccess) throw new Error("this browser has no Web MIDI: use Chrome or Edge");
    const access = await navigator.requestMIDIAccess({ sysex: true });
    const outs = [...access.outputs.values()], ins = [...access.inputs.values()];
    if (!outs.length) throw new Error("no MIDI device found: connect the FM-1 with its USB cable");
    const out = pick ? await pick(outs) : outs.find((o) => /fm-?1|m-?vave|duo|felucca/i.test(o.name)) || outs[0];
    if (!out) return null;
    const input = ins.find((i) => i.name === out.name) || ins.find((i) => /fm-?1|m-?vave|duo|felucca/i.test(i.name)) || ins[0];
    let fn = () => {};
    if (input) input.onmidimessage = (e) => { if (e.data[0] === 0xF0) fn(e.data); };
    return { name: out.name, send: (f) => out.send(f), listen: (f) => { fn = f; } };
  }

  root.DuoEditor = { Client, mount, midiTransport, PARAMS, SEQ_PARAMS, P, DP, CMD, stepBytes, stepOf, seqToMidi, parseMidi, midiToSeq };
})(typeof window !== "undefined" ? window : globalThis);
