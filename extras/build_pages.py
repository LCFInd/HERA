#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""From the emulator build (EMU: index.html worklet.js felucca.wasm fonts/): the published page (PUB/index.html + its files)
and the one-file Chrome page (ONE/HERA.html).  python3 extras/build_pages.py EMU PUB ONE
(EMU: web/emu/build_wasi.sh's output, docs/emu; PUB: a folder for the page with its files beside it; ONE: extras/emulator).
Also ONE/DUO_Editor.html: the editor for the FM-1 over USB (web/duo_editor.html), one file."""
import sys, re, base64, os, shutil

emu, pub, one = sys.argv[1:4]
src = open(f'{emu}/index.html').read()
worklet = open(f'{emu}/worklet.js').read()
editor_js = open(f'{emu}/duo_editor.js').read()
editor_page = open(f'{emu}/duo_editor.html').read()
wasm_bytes = open(f'{emu}/felucca.wasm', 'rb').read()
font = base64.b64encode(open(f'{emu}/fonts/DotGothic16-subset.woff', 'rb').read()).decode()

NOTE = '''<div class="note" id="howto">
  <b>HERA: a test build.</b> This is the real firmware compiled for the browser: a six-voice polysynth in the style of the Juno-106
  (one DCO a voice with SAW, PULSE, SUB and NOISE, the IR3109 four-pole VCF, one envelope, the VCA, the HPF and the chorus I / II).
  Its numbers are Roland's published ranges, the DCO, the filter and the envelope measured from a Juno-106 emulation, and estimates
  still to be measured on a real 106.
  {start} it starts on <b>H1 INIT</b> (a blank sound). Turn the <b>PRESETS</b> knob for H2 STRINGS, H3 SUB BASS, H4 PWM PAD, H5 ORGAN,
  H6 PLUCK, H7 WHISTLE, H8 WIND, <b>H9 POLY ARP</b> (hold a chord), H10 BASS, <b>H11 SEQ BASS</b> (press <span class="k">PLAY</span>:
  its line; play a key to transpose it) and <b>H12 UNISON LEAD</b> (every voice on one key), then your saved sounds.
  The page buttons: <span class="k">LFO</span> CTRL ↔ LFO, <span class="k">SCL</span> DCO ↔ HPF / VCA / CHORUS, <span class="k">EDIT</span> VCF,
  <span class="k">ENV</span> the envelope, <span class="k">FX</span> effects, <span class="k">ARP</span> the arpeggiator on / off,
  <span class="k">SEQ</span> the step sequencer, <span class="k">SAVE</span> stores the sound (twice: write).
  <b>SELECT</b> moves the highlight over every control, <b>ALGORITHM</b> changes it (switches: right = on).
</div>'''


def common(s, start):
    def rep(a, b):
        nonlocal s
        assert s.count(a) == 1, a[:70]
        s = s.replace(a, b)
    rep('<a class="site" href="https://github.com/LCFInd/HERA">HERA on GitHub &rarr;</a>', NOTE.replace('{start}', start))
    s = re.sub(r'<small class="version">(HERA v[^<]*)</small><br>', r'<small class="version">\1 (test build, not yet tried on an FM-1)</small><br>', s)
    rep('<nav><a href="../">Install on the FM-1</a><a href="https://github.com/LCFInd/HERA">Source</a></nav>', '<nav><a href="https://github.com/LCFInd/HERA">Source</a></nav>')
    return s


head_end = src.index('</head>')
style = src[src.index('<style>'):src.index('</style>') + 8]
style = style.replace('url("fonts/DotGothic16-subset.woff") format("woff")', f'url("data:font/woff;base64,{font}") format("woff")')
style = style.replace('</style>', '''.note { max-width: 46em; margin: 0 auto 14px; padding: 12px 16px; border-radius: 10px; background: #1d1d1f; color: #f2f2f0; line-height: 1.55; }
.note b { color: #fff; }
.note .k { font-weight: 700; }
</style>''')
body = src[head_end:]
body = re.sub(r'^</head>\s*<body>\s*', '', body)
body = re.sub(r'\s*</body>\s*</html>\s*$', '\n', body)

# 1. the published page: no document shell (the publish adds it), its files beside it
os.makedirs(f'{pub}/fonts', exist_ok=True)
p = '<title>HERA Emulator</title>\n' + style + '\n' + common(body, 'Press <b>Switch on</b> (click once if there is no sound),')
open(f'{pub}/index.html', 'w').write(p)
shutil.copy(f'{emu}/worklet.js', f'{pub}/worklet.js')
shutil.copy(f'{emu}/duo_editor.js', f'{pub}/duo_editor.js')
shutil.copy(f'{emu}/felucca.wasm', f'{pub}/felucca.wasm')
shutil.copy(f'{emu}/fonts/OFL.txt', f'{pub}/fonts/OFL.txt')

# 2. the one-file page for Chrome from the disk: the worklet's code as a plain script (window.__W), the firmware as base64,
#    a ScriptProcessor in place of the AudioWorklet when opened from file://
s = common(body, 'Open this file in Chrome and click once on the page to start the sound,')
def rep(a, b):
    global s
    assert s.count(a) == 1, a[:70]
    s = s.replace(a, b)
rep('import { midiKnob, KNOB_MODES } from "./worklet.js";', '''// (one file: the worklet's code and the firmware ride in this page, so Chrome can open it straight from the disk)
const WORKLET_URL = URL.createObjectURL(new Blob([document.getElementById("worklet-src").textContent], { type: "text/javascript" }));
const WASM_BYTES = Uint8Array.from(atob(document.getElementById("firmware-b64").textContent.trim()), (c) => c.charCodeAt(0));
const { midiKnob, KNOB_MODES } = window.__W;
const FROM_DISK = location.protocol === "file:";''')
rep('const { FeluccaCore } = await import("./worklet.js");', 'const { FeluccaCore } = window.__W;')
rep('fetch("felucca.wasm").then((r) => { if (!r.ok) throw new Error(`felucca.wasm: ${r.status}`); return r.arrayBuffer(); }),',
    'Promise.resolve(WASM_BYTES.buffer.slice(0)),')
rep('<a href="fonts/OFL.txt">SIL OFL 1.1</a>', '<a href="https://openfontlicense.org">SIL OFL 1.1</a>')
rep('<script src="duo_editor.js"></script>', '<script>\n' + editor_js.replace('</script', '<\\/script') + '\n</script>')
rep('''async function startWorklet(ac, wasm, quick) {         // quick: the handover from startSilent, no second splash
  await ac.audioWorklet.addModule("worklet.js");''', '''// opened from the disk (file://) Chrome will not load an AudioWorklet module: the same firmware then runs on this thread
// and sounds through a ScriptProcessor (a little more latency, the same samples)
async function startScript(ac, wasm, quick) {
  const { FeluccaCore } = window.__W;
  const core = new FeluccaCore();
  const n = { port: { onmessage: null, postMessage: (m) => core.onMessage(m) } };
  core.port = { postMessage: (m) => n.port.onmessage && n.port.onmessage({ data: m }), set onmessage(f) {} };
  await loadNode(n, wasm, { warned: false }, quick);
  const out = [[new Float32Array(128), new Float32Array(128)]];
  const sp = ac.createScriptProcessor(1024, 0, 2);
  sp.onaudioprocess = (e) => {
    const L = e.outputBuffer.getChannelData(0), R = e.outputBuffer.getChannelData(1);
    for (let o = 0; o + 128 <= L.length; o += 128) {
      core.process([], out);
      L.set(out[0][0], o);
      R.set(out[0][1], o);
    }
  };
  sp.connect(ac.destination);
  window.__duoScript = sp;
  node = n;
}
async function startWorklet(ac, wasm, quick) {         // quick: the handover from startSilent, no second splash
  if (FROM_DISK || !ac.audioWorklet) return startScript(ac, wasm, quick);
  try { await ac.audioWorklet.addModule(WORKLET_URL); }
  catch (_) { return startScript(ac, wasm, quick); }''')
plain = re.sub(r'^export (const|function|class) ', r'\1 ', worklet, flags=re.M).replace('const FeluccaCore = globalThis.FeluccaCore;', '')
assert not re.search(r'^\s*export\b', plain, flags=re.M)
doc = ('<!doctype html>\n<html lang="en">\n<head>\n<meta charset="utf-8">\n<meta name="viewport" content="width=device-width, initial-scale=1">\n'
       '<title>HERA Emulator</title>\n' + style + '\n</head>\n<body>\n'
       + f'<script id="worklet-src" type="text/plain">\n{worklet}\n</script>\n'
       + '<script>\n(function () {\n' + plain + '\nwindow.__W = { midiKnob, KNOB_MODES, FeluccaCore: globalThis.FeluccaCore };\n})();\n</script>\n'
       + f'<script id="firmware-b64" type="text/plain">{base64.b64encode(wasm_bytes).decode()}</script>\n'
       + s + '\n</body>\n</html>\n')
os.makedirs(one, exist_ok=True)
open(f'{one}/HERA.html', 'w').write(doc)

# 3. DUO Editor, one file: its script inline
assert editor_page.count('<script src="duo_editor.js"></script>') == 1
ed = editor_page.replace('<script src="duo_editor.js"></script>', '<script>\n' + editor_js.replace('</script', '<\\/script') + '\n</script>')
open(f'{one}/DUO_Editor.html', 'w').write(ed)
print(f'pub {len(p)} B, one-file {len(doc)} B, editor {len(ed)} B')
