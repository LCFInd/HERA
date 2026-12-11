// SPDX-License-Identifier: GPL-3.0-only
// DUO's editor (web/duo_editor.js): its client against the real firmware, the emulator's build (docs/emu/felucca.wasm, its
// editor through felucca_web.c web_sysex), as the page talks to an FM-1 over USB.
//   node web/test_duo_editor.mjs [docs/emu/felucca.wasm]
import fs from "fs";
import vm from "vm";
import path from "path";
import { fileURLToPath } from "url";

const here = path.dirname(fileURLToPath(import.meta.url));
const wasmPath = process.argv[2] || path.join(here, "../docs/emu/felucca.wasm");
const ctx = { setTimeout, clearTimeout, setInterval, clearInterval, console, Uint8Array, Promise, Error, Math, Array, Object,
              Number, String, JSON, Set };
ctx.globalThis = ctx;
vm.runInNewContext(fs.readFileSync(path.join(here, "duo_editor.js"), "utf8"), ctx);
const { Client, PARAMS, P, DP, seqToMidi, parseMidi, midiToSeq } = ctx.DuoEditor;

const { instance } = await WebAssembly.instantiate(fs.readFileSync(wasmPath), {});
const ex = instance.exports;
ex._initialize(); ex.web_nor_erase(); ex.web_master(700); ex.web_boot_quick();
for (let i = 0; i < 400; i++) ex.web_render(128);

let listener = () => {}, delivered = 0;
function drain() {
  const n = ex.web_sysex_out_n();
  if (!n) return;
  const out = new Uint8Array(ex.memory.buffer, ex.web_sysex_out(), n).slice();
  ex.web_sysex_out_clear();
  for (let i = 0; i < out.length;) {
    const e = out.indexOf(0xF7, i);
    const f = out.slice(i, e + 1);
    i = e + 1;
    delivered++;
    setTimeout(() => listener(f), 0);
  }
}
const transport = {
  send(f) {
    const body = f.subarray(1, f.length - 1), buf = new Uint8Array(ex.memory.buffer, ex.web_sysex_buf(), 640);
    buf.set(body);
    ex.web_sysex(body.length);
    drain();
  },
  listen(f) { listener = f; },
};
const tick = setInterval(() => { ex.web_render(128); ex.web_sysex_poll(); drain(); }, 2);

let bad = 0;
const check = (name, ok) => { console.log(`duo editor: ${name.padEnd(90)} ${ok ? "ok" : "FAIL"}`); if (!ok) bad++; };

// ---- MIDI files (no device): the timing as seq.c plays it, both directions
const S = (note, kind = "note", o = {}) => ({ n: kind === "empty" ? 0 : 1, note, time: kind === "tie" ? 1 : kind === "rest" ? 2 : 0,
                                              accent: false, slide: false, ratchet: 1, vel: 100, ...o });
const phrase = [S(48, "note", { accent: true }), S(48, "tie"), S(48, "rest"), S(52, "note", { slide: true }), S(55),
                S(57, "note", { ratchet: 3 }), S(0, "empty"), S(60)];
{
  const m = parseMidi(seqToMidi(phrase, { gate: 64, swing: 0, bpm: 132 }));
  const at = (n) => m.notes.filter((x) => x.note === n).map((x) => [x.start, x.end, x.vel]);
  check("MIDI export: an SMF, 480 per quarter, the tempo (132 BPM)", m.ppq === 480 && Math.round(m.bpm) === 132);
  check("  ... ACCENT: velocity 127; the TIE: one note through step 2, GATE 64 = half of its last step",
        JSON.stringify(at(48)) === JSON.stringify([[0, 180, 127]]));
  check("  ... SLIDE: held into the next note (legato)", JSON.stringify(at(52)) === JSON.stringify([[360, 495, 100]]));
  check("  ... RATCHET x3: three notes in its 16th, each GATE 64 of a third",
        JSON.stringify(at(57)) === JSON.stringify([[600, 620, 100], [640, 660, 100], [680, 700, 100]]));
  check("  ... the REST and the empty step: nothing; 7 notes in all", m.notes.length === 7 && at(60)[0][0] === 840);
  const sw = parseMidi(seqToMidi(phrase, { gate: 64, swing: 50 }));
  check("  ... SWING 50: the odd steps start 24 ticks late (a 16th x 50/250), the even ones on time",
        sw.notes.find((x) => x.note === 52).start === 384 && sw.notes.find((x) => x.note === 55).start === 480);
  const r4 = parseMidi(seqToMidi(phrase, { repeats: 4 }));
  check("  ... x4: the phrase four times", r4.notes.length === 28 && r4.notes[27].start === 3 * 8 * 120 + 840);
  const back = midiToSeq(seqToMidi(phrase, { gate: 64 }), 16);
  const kinds = (a) => a.slice(0, 8).map((x) => `${x.time === 1 ? "T" : x.time === 2 || !x.n ? "-" : x.note}${x.accent ? "!" : ""}${x.slide ? "~" : ""}${x.ratchet > 1 ? "x" + x.ratchet : ""}`).join(" ");
  check("MIDI import of the export: the same steps (notes, TIE, ACCENT, SLIDE, RATCHET), LENGTH 8 (the file's length)",
        kinds(back.steps) === "48! T - 52~ 55 57x3 - 60" && back.length === 8 && back.steps.slice(8).every((x) => x.time === 2));
  const long = midiToSeq(seqToMidi([...phrase, ...Array.from({ length: 8 }, () => S(0, "rest"))]), 16);
  check("  ... a 16-step pattern ending in rests comes back as 16 steps", long.length === 16);
  // a file from elsewhere: 96 per quarter, running status, note-on velocity 0 as note-off, a chord, a note off the grid
  const ev = [0, 0x90, 40, 100, 0, 43, 120, 0, 47, 80,         // a chord at 0: E2 G2 B2 (G2 the loudest)
              48, 40, 0, 0, 43, 0, 0, 47, 0,                    // all off at 48 (two steps)
              26, 0x90, 50, 90, 20, 50, 0,                      // D3 at 74 (nearest 16th: step 3), short
              /* end */ 0, 0xFF, 0x2F, 0];
  const f = Uint8Array.from([0x4D, 0x54, 0x68, 0x64, 0, 0, 0, 6, 0, 0, 0, 1, 0, 96, 0x4D, 0x54, 0x72, 0x6B, 0, 0, 0, ev.length, ...ev]);
  const g = midiToSeq(f, 16);
  check("MIDI import (another file): the chord's loudest note (accent), its TIE, the off-grid note on its nearest 16th, 2 left out",
        kinds(g.steps).startsWith("43! T - 50 ") && g.dropped === 2 && g.length === 4 && g.bpm === null);
  let threw = false;
  try { midiToSeq(Uint8Array.from([1, 2, 3, 4]), 16); } catch (e) { threw = /not a MIDI file/.test(e.message); }
  check("  ... not a MIDI file: an error", threw);
}

try {
  const c = new Client(transport);
  const pushes = [];
  c.onPush = (cmd, a) => pushes.push([cmd, Array.from(a)]);
  const inf = await c.info();
  check("INFO: DUO's patch commands (44 01 32 12), P_E0 and P_COUNT as the editor knows them",
        inf.duo && inf.nfactory === 12 && inf.pe0 === P.E0 && inf.pcount === P.COUNT);
  const t = await c.selected();
  check("TRACK: track 1 selected, DUO (engine 14)", t.sel === 0 && t.engine === 14);
  const names = await c.factoryNames();
  check("DUO_LIST: D1 SYNC SWEEP .. D12", names.length === 12 && names[0] === "SYNC SWEEP");
  const d = await c.desc(P.E0);
  check("DESC of CUTOFF: a 0..127 control", d.min === 0 && d.max === 127 && d.label.length > 0);
  const voices = await c.desc(P.VOICE);
  check("DESC of VOICES: an enum with names", voices.fmt === 8 && voices.names.length >= 2);
  let dump = await c.dump();
  const patch = await c.patch(0, 0);
  check("DUMP and DUO_GET of the track: D1's patch (SLOT 0)", dump.p[P.E0 + 7] === 0 && patch.length === 32);

  check("  ... D1 plays the DRIVE SOFT, TONE and OUTPUT 64 (format 5: the sound's own)", patch[DP.FMT] === 5 && patch[DP.DTYPE] === 0 &&
        patch[DP.DTONE] === 64 && patch[DP.DOUT] === 64);
  const mine = patch.slice(); mine[DP.LN] = 90; mine[DP.AOCT] = 2; mine[DP.SFE] = 1; mine[DP.DTYPE] = 2; mine[DP.DTONE] = 100; mine[DP.DOUT] = 30;
  const back = await c.putPatch(0, mine);
  dump = await c.dump();
  check("DUO_PUT: the device keeps the bytes (FILTER ENV on WHEEL, DRIVE DIST / 100 / 30, format 5), SLOT OWN (10)", back[DP.LN] === 90 &&
        back[DP.AOCT] === 2 && back[DP.SFE] === 1 && back[DP.FMT] === 5 && back[DP.DTYPE] === 2 && back[DP.DTONE] === 100 &&
        back[DP.DOUT] === 30 && dump.p[P.E0 + 7] === 10);
  const old = patch.slice(); old[DP.FMT] = 3; old[DP.WDST] = 2; old[DP.DDST] = 0; old[DP.SLFO] = 0;
  old[DP.DTYPE] = old[DP.DTONE] = old[DP.DOUT] = 0;
  const conv = await c.putPatch(0, old);
  check("  ... a v0.7 sound file's patch (format 3) converted by the device: the LFO on WHEEL, the DRIVE the shared one (SOFT 64 64)",
        conv[DP.FMT] === 5 && conv[DP.SLFO] === 1 && conv[DP.DTYPE] === 0 && conv[DP.DTONE] === 64 && conv[DP.DOUT] === 64);
  const cut = await c.set(P.E0, 33);
  check("SET of CUTOFF", cut === 33 && (await c.dump()).p[P.E0] === 33);

  await c.preset(3);
  const f3 = await c.patch(1, 3), now = await c.patch(0, 0);
  check("PRESET D4: the track plays factory patch 4", JSON.stringify(f3) === JSON.stringify(now) && (await c.dump()).p[P.E0 + 7] === 3);

  const s = { n: 1, note: 50, time: 0, accent: true, slide: false, ratchet: 2, vel: 100 };
  const w = await c.putStep(0, 17, s);
  const r = await c.step(0, 17);
  check("TRACK_STEP: pattern B's step 2 written and read back (note, accent, ratchet)",
        w.note === 50 && r.note === 50 && r.accent && !r.slide && r.ratchet === 2 && r.time === 0 && r.n === 1);
  const rest = await c.putStep(0, 18, { n: 1, note: 50, time: 2, ratchet: 1 });
  check("  ... a REST", rest.time === 2);

  const slots = await c.userSlots();
  check("UP_LIST: the user slots, all empty on a fresh device", slots.length > 0 && slots.every((u) => !u.used));
  const ok = await c.storeUser(2, "Editor test");
  const after = await c.userSlots();
  const kept = await c.patch(2, 2);
  check("UP_STORE: slot 3 holds the sound (DUO, its name, its patch)", ok && after[2].used && after[2].engine === 14 &&
        after[2].name === "EDITOR TEST" && JSON.stringify(kept) === JSON.stringify(await c.patch(0, 0)));
  await c.preset(0);
  check("UP_LOAD: slot 3 back on the track", (await c.loadUser(2)) && JSON.stringify(await c.patch(0, 0)) === JSON.stringify(kept));

  await c.watch(true);
  pushes.length = 0;
  ex.web_midi(0xB0, 74, 0);                               // (nothing: just a CC the map may not have)
  const before = await c.patch(0, 0);
  // the device's own edit: a factory sound picked on the device is a SLOT change: the patch played changes
  const sl = await c.request(31, [0, P.E0 + 7, ...[(5 + 8192) & 127, (5 + 8192) >> 7]]);   // (TRACK_PARAM: no CHANGED echo)
  await new Promise((res) => setTimeout(res, 120));
  const got = pushes.filter(([cmd]) => cmd === 82);
  check("WATCH: the patch the track now plays is pushed (DUO_GET 0, track, rc 0)", sl && got.length >= 1 &&
        JSON.stringify(got[got.length - 1][1].slice(3, 35)) === JSON.stringify(await c.patch(1, 5)) &&
        JSON.stringify(before) !== JSON.stringify(await c.patch(1, 5)));
  await c.watch(false);
  {   // an imported pattern on the device: written step by step (as the page does) and read back the same
    const imp = midiToSeq(seqToMidi(phrase, { gate: 64 }), 16);
    for (let i = 0; i < 16; i++) await c.putStep(0, i, imp.steps[i]);
    let same = true;
    for (let i = 0; i < 16; i++) {
      const r2 = await c.step(0, i), w2 = imp.steps[i];
      same = same && r2.time === w2.time && r2.accent === w2.accent && r2.slide === w2.slide && r2.ratchet === w2.ratchet &&
             (w2.time !== 0 || r2.note === w2.note);
    }
    check("an imported MIDI pattern written to the device reads back the same", same);
  }
  {   // the FM-1 drops a frame that comes while it is busy (usb.c): every 4th frame lost here, a whole sequence still goes in
    let k = 0;
    const lossy = { send(f) { if (++k % 4) transport.send(f); }, listen(f) { transport.listen(f); } };
    const lc = new Client(lossy);
    lc.request = ((r) => function (cmd, args, match, ms, tries) { return r.call(this, cmd, args, match, 60, tries); })(lc.request);
    let ok64 = true;
    for (let i = 0; i < 64; i++) {
      const s = { n: 1, note: 36 + (i % 24), time: 0, accent: !(i % 3), slide: false, ratchet: 1 + (i & 3), vel: 100 };
      const r2 = await lc.putStep(0, i, s);
      ok64 = ok64 && r2.note === s.note && r2.ratchet === s.ratchet;
    }
    check("a sequence over a link that loses every 4th message: all 64 steps written (sent again)", ok64 && k > 64);
    const dead = new Client({ send() {}, listen() {} });
    dead.request = ((r) => function (cmd, args, match, ms, tries) { return r.call(this, cmd, args, match, 20, tries); })(dead.request);
    let msg = "";
    try { await dead.putStep(0, 16, { n: 1, note: 48, time: 0, ratchet: 1 }); } catch (e) { msg = e.message; }
    check("  ... no reply at all: the error names the command, the step and the tries", /command 30 \(step 17\) after 3 tries/.test(msg));
    transport.listen(c.frame.bind(c));
  }
  {   // (v0.9.2) four tracks: the editor selects one on the device, writes its patch and steps there; steps by their number
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), HOME = 6, PLAY = 10;
    const k1 = await c.selectTrack(1);
    check("TRACK [1]: track 2 selected on the device (DUO's own switch)", k1 === 1 && (await c.selected()).sel === 1);
    const p0 = await c.patch(0, 0), mine = (await c.patch(0, 1)).slice();
    mine[DP.LN] = 77;
    await c.putPatch(1, mine);
    check("  ... DUO_PUT to track 2: its patch; track 1's untouched",
          (await c.patch(0, 1))[DP.LN] === 77 && JSON.stringify(await c.patch(0, 0)) === JSON.stringify(p0));
    const t1s = await c.step(0, 0);
    await c.putStep(1, 0, S(40));
    await c.putStep(1, 32, S(60));
    check("  ... TRACK_STEP to track 2 (steps 1 and 33): there, track 1's step 1 as it was",
          (await c.step(1, 0)).note === 40 && (await c.step(1, 32)).note === 60 && JSON.stringify(await c.step(0, 0)) === JSON.stringify(t1s));
    ex.web_buttons(1 << HOME); await wait(400);          // HOME held + F (the 15th white key): track 2's pattern C, then PLAY
    ex.web_keys(1 << 24); await wait(60); ex.web_keys(0); await wait(60);
    ex.web_buttons(0); await wait(60);
    ex.web_buttons(1 << PLAY); await wait(60); ex.web_buttons(0); await wait(600);
    const s0 = await c.step(1, 0), s32 = await c.step(1, 32);
    check("  ... while track 2 plays pattern C: step 1 reads as written (40), step 33 too (60): by number, not by the pattern playing",
          ex.web_playing() === 1 && s0.note === 40 && s32.note === 60);
    ex.web_buttons(1 << PLAY); await wait(60); ex.web_buttons(0); await wait(200);
    await c.selectTrack(0);
  }
  {   // a gap of more than 3 s in the requests (a tab in the background, a computer asleep): the FM-1 stops pushing its
      // changes (editor.c ed_sync); the client says so (lapsed: the page then catches up), and WATCH again brings them back
    const wait = (ms) => new Promise((r) => setTimeout(r, ms));
    const slot = (s) => c.request(31, [0, P.E0 + 7, (s + 8192) & 127, (s + 8192) >> 7]);   // (TRACK_PARAM: a device-side load)
    const DUO6 = await c.patch(1, 6);
    await c.watch(true);
    c.lapsed = false;
    await c.ping();
    await wait(3600);
    pushes.length = 0;
    await slot(4);
    await wait(150);
    const lost = !pushes.some(([cmd]) => cmd === 82);
    check("a 3.6 s gap: the FM-1 no longer pushes its changes, and the client has noticed (lapsed)", lost && c.lapsed === true);
    await c.watch(true);
    pushes.length = 0;
    await slot(6);
    await wait(150);
    check("  ... WATCH again: the device's change pushed again (the patch it now plays)",
          pushes.some(([cmd, a]) => cmd === 82 && JSON.stringify(Array.from(a.slice(3, 35))) === JSON.stringify(Array.from(DUO6))));
    await c.watch(false);
  }
  {   // (v0.9.8) the whole FM-1 to a file and back (web/fm1backup.js, as the editor's Back up / Restore everything): a step, a
      // saved sound and a project changed after the backup all come back as they were
    const BK = await import("./fm1backup.js");
    const req = ([cmd, args], o = {}) => c.request(cmd, args, null, o.timeout || 1500, (o.retries ?? 0) + 1);
    const projUsed = async (k) => (await c.request(9, [2, k], null, 3000))[2];
    const st0 = { n: 1, note: 61, time: 0, accent: true, slide: false, ratchet: 2, vel: 100 };
    await c.putStep(0, 0, st0);
    await c.storeUser(5, "BKTEST");
    await c.request(9, [1, 2], null, 5000);                     // the music now into P3
    const file = await BK.captureBackup(req, "DUO test", () => {});
    const sized = file.objects.filter((o) => o.size).map((o) => o.id);
    check("backup: the music now, the settings, P3, the saved sounds in the file", [0, 1, 4, 6].every((id) => sized.includes(id)));
    await c.putStep(0, 0, { ...st0, note: 30, accent: false, ratchet: 1 });
    await c.storeUser(5, "OTHER");
    await c.request(9, [1, 3], null, 5000);                     // P4: saved after the backup
    const back = JSON.parse(JSON.stringify(file));              // (as a file read back)
    await BK.restoreBackup(req, back, () => {});
    const s0 = await c.step(0, 0), users = await c.userSlots();
    check("restore: the step back (C#4, accent, x2)", s0.note === 61 && s0.accent && s0.ratchet === 2);
    check("  ... the saved sound's name back (U06 BKTEST)", users[5].used && users[5].name === "BKTEST");
    check("  ... the projects as they were: P3 kept, P4 (saved after) empty again", (await projUsed(2)) === 1 && (await projUsed(3)) === 0);
    let bad2 = 0;
    try { BK.readBackup({ ...back, objects: back.objects.map((o, i) => (i ? o : { ...o, crc: o.crc ^ 1 })) }); } catch (e) { bad2 = 1; }
    check("  ... a damaged file refused before anything is written", bad2 === 1);
  }
  check("every sound parameter the editor shows has a descriptor", (await Promise.all(Object.values(PARAMS).map((id) => c.desc(id)))).every((x) => x.max > x.min));
} catch (e) {
  console.log("duo editor: " + (e && e.stack || e));
  bad++;
}
clearInterval(tick);
console.log(bad ? "DUO EDITOR TEST FAILED" : "duo editor test passed");
process.exit(bad ? 1 : 0);
