# Building DUO

DUO builds as Felucca does (the build scripts, the package format and the loader are Felucca's). The build makes three files in
`build/`:

| File | What |
| --- | --- |
| `felucca.bin` | the firmware app |
| `loader/ota.bin` | the update loader |
| `felucca.fwsc` | the installable package (app + loader) |

## Get the source

```
git clone https://github.com/LCFInd/DUO.git
```

Five engines (`firmware/engines/`, [Felucca-Engines](https://github.com/hugelton/Felucca-Engines), MIT) are included as plain
files, so a plain clone or GitHub's "Download ZIP" holds everything.

## Prerequisites (macOS)

- Python 3 with Pillow and fontTools: `pip3 install Pillow fonttools` (the UI font and icons are
  rasterised at build time)
- Docker Desktop. The JieLi toolchain is Linux x86-64 only; the build runs each tool in a
  `linux/amd64` `debian:bookworm-slim` container (Rosetta on Apple silicon). Keep the source
  tree in a folder Docker can share, e.g. under `/Users`.
- The JieLi Linux toolchain (clang 4.0.1 for pi32v2, from JieLi's package server):

  ```
  tools/get_toolchain.sh            # installs to ~/.jieli/toolchain
  ```

- The JieLi AC79 SDK (Apache-2.0). The package uses three of its files
  (`cpu/wl82/tools/uboot.boot`, `cfg_tool.bin`, `cfg/eq_cfg_hw.bin`); they are not part of this tree.

  ```
  git clone --depth 1 --branch AC79NN_SDK_V1.2.1_2023-12-13 \
      https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git ~/fw-AC79_AIoT_SDK
  ```

- Node.js (optional, for the web tests).
- Emscripten (optional, `emcc`: the browser emulator, `web/emu/`).

On Linux x86-64 the toolchain runs natively and Docker is not needed.

## Build

```
./build.sh
```

`JIELI_TOOLCHAIN` and `AC79_SDK` override the default locations
(`~/.jieli/toolchain`, `~/fw-AC79_AIoT_SDK`).

`./build.sh --release 1.0` makes a release build: the package identity becomes `FM-1_910`
and the version string `v1.0`; the package is `build/felucca-1.0.fwsc`, and
`build/release-1.0/` holds what a release ships: the package, the app
(`felucca-1.0-app.bin`), `SHA256SUMS`, the sample attribution, `LICENSE`, `LICENSING.md` and
`LICENSES/` (the package contains Apache-2.0 SDK files, so the licence texts travel with it).

Build options (environment, `0` or `1`; defaults in `firmware/src/felucca.c`, `core.h` and `icons.c`):

| Flag | Default | |
| --- | --- | --- |
| `FELUCCA_FLASH` | 1 | settings, presets and projects in flash |
| `FELUCCA_OTA` | 1 | update entry (needs `FELUCCA_FLASH`) |
| `FELUCCA_CDC` | 1 | USB serial console |
| `FELUCCA_CDC_DEFAULT` | 1 | `0`: the console is built in but left out of USB from boot (as MENU > USB SERIAL OFF) |
| `FELUCCA_UAC` | 1 | USB audio input (the master output, stereo, 44.1 or 48 kHz) |
| `FELUCCA_UAC_48K` | 1 | `0`: the USB audio input at 44.1 kHz only, as up to 1.0.5.2 (`firmware/src/usb.c`) |
| `FELUCCA_UAC_AS_FIRST` | 1 | the audio control header lists the audio streaming interface before the MIDI one, so the USB audio driver of older macOS (up to 15) finds it; `0`: 1.0 to 1.5's order, byte for byte (`firmware/src/usb.c`) |
| `FELUCCA_CPU2` | 1 | the second core is built in (MENU > SYSTEM > 2ND CORE, OFF by default); `0`: none of it, 1.6's one-core code and RAM (`firmware/hal/fm1_cpu1.h`, `firmware/src/fx.c`) |
| `FELUCCA_UART` | 1 | TRS MIDI IN |
| `FELUCCA_SLICE` | 1 | the SLICE engine |
| `FELUCCA_ICONS` | 1 | parameter icons on the knob cards |
| `FELUCCA_FM4` | 0 | the retired DIGITAL engine (4-operator FM) instead of its FM6 conversion |

`FELUCCA_USB_LAYOUT` (`0` to `3`, default `0`) picks other USB descriptor layouts for testing; see
`firmware/src/usb.c`.

## Samples

The CC0 instrument samples that the SAMPLE engine uses are in `assets/samples-cc0/`
(Versilian Studios, see `ATTRIBUTION.txt` there). `tools/fetch_cc0.py` downloads them
again from the source repositories. Without that folder the build still works, with no
instrument sets in the SAMPLE engine and no PIANO in SLICE (the PIANO set's middle C): they play a plain sine
at the note's pitch instead, and the screen says NO SAMPLE.

## Browser emulator

```
./build.sh
web/emu/build.sh
python3 -m http.server -d build/emu 8790     # open http://localhost:8790/
```

`web/emu/felucca_web.c` builds the firmware's sources as the host tests do, against a simulated FM-1, and
Emscripten compiles it to WebAssembly (`build/emu/felucca.wasm`, with `index.html`, `worklet.js` and the font in `fonts/`). The page
keeps the flash's storage sectors (projects, user presets, settings) in the browser. Not emulated: USB (audio,
MIDI out, the editor, updates), TRS MIDI and the user sample slots. A build of it is on the site:
<https://hugelton.github.io/Felucca/webapp/try/>.

DUO's browser build (`docs/emu/`; firmware = `FELUCCA_DUO_ONLY`) needs no Emscripten:
`WASI_SDK=/path/to/wasi-sdk web/emu/build_wasi.sh` compiles the same `felucca_web.c` with wasi-sdk
(`web/emu/wasi_shim/` stubs the few POSIX headers) into an import-free reactor module.

## Tests

```
tests/run_tests.sh
```

Runs the host tests and, with Node.js, the web page tests (and, with Emscripten too, the browser emulator's). Run it after `./build.sh`
(it uses `build/` and needs `AC79_SDK` set as for the build). The suites cover flash storage,
user presets, projects of every format, backup, the keys and knobs, MIDI (USB, TRS, clock,
control), USB audio, the update entry and loader, the command-line installer, the UI (the real
drawing code against stubs: every screen in every palette is rendered and checked for clipped or
overlapping text; PNGs land in `build/ui_new/`), every engine (DRUM, NOISE, PHYS, FM6, SLICE, the
DIGITAL conversion), the chord keys, the modulation matrix, the FX layer, the reverbs, the SLICER
and swing. With `DAISYSP` pointing at a DaisySP checkout, the PHYS models are also compared with
their floating-point originals; without it that test is skipped. Felucca-Engines' own test
(`firmware/engines/tests/run.sh`) runs too, and its standalone host is built once more with Felucca's tables
against the same golden renders.

The regression suite (`tests/regress.c`) renders every engine and preset and compares a
hash of each render with `tests/golden.txt`; it also checks levels, voices and the CPU
cost (`tests/cpu_baseline.txt`, `tests/target_budget.txt`). After an intended change of
the sound, `GOLDEN_UPDATE=1 sh tests/run_tests.sh` rewrites the hashes; `BUDGET_UPDATE=1`
does the same for the cost files.

## Install

Use the web installer in Chrome or Edge:
<https://hugelton.github.io/Felucca/webapp/installer/>. It installs the released package.

From the command line (needs `pip3 install mido python-rtmidi`):

```
python3 tools/fm1_install.py build/felucca.fwsc
python3 tools/fm1_install.py --info          # identity of the connected FM-1
```

Or, to install your own build from the web installer, make a local copy of the site and open it from `localhost`
(Web MIDI needs a secure context):

```
python3 web/make_site.py build/felucca.fwsc dev /tmp/felucca-site
cd /tmp/felucca-site && python3 -m http.server 8000
# open http://localhost:8000/webapp/installer/
```

Installing firmware is at your own risk. If an install fails and the FM-1 no longer
starts, recovery needs [FM-1-transporter](https://github.com/kurogedelic/FM-1-transporter).

### When the running firmware will not start an update: `fm1_rescue.py`

DUO before v0.8.4 started its updater only on the flash part FMini-1 knew (Puya, JEDEC 856014). On an FM-1 with
another maker's flash it ran RAM-only (nothing saved, GLO > SYSTEM's header UNREAD) and `fm1_install.py` stopped with
"the FM-1 stopped answering after 0 requests; nothing was written". `tools/fm1_rescue.py` goes around the running
firmware, with only the USB cable:

```
pip install pyusb libusb-package mido python-rtmidi
sudo python3 tools/fm1_rescue.py build/felucca.fwsc      # DUO v0.8.6 or later
```

It sends the UBOOT soft key over USB-MIDI (the FM-1 restarts into the mask ROM's USB download mode, a USB disk
"UBOOT1.00", 4C4A:8057), writes DUO's own update loader from the package into RAM through the ROM (0x01C0A800, read
back and compared before it runs), starts it, and then does `fm1_install.py`'s write: the app area only, as always.
Nothing in the flash is written before that write. The loader knows it was started this way (a byte the tool sets,
`ldr_rom_start` in `firmware/loader/loader.c`) and restarts the FM-1 if no installer asks for the update within 60 s,
as it has no update record to come back to. Started that way it also sets up the flash pins itself (the ROM leaves
them as at reset: v0.8.5's loader read nothing, `hal/fm1_flash.h` `fl_rom_pins`) and tests a write on the update staging
sector (0xE0000) before the session. A loader that stops sends the host a report (port D and SPI0 as found, the flash's
id, the pin setting, the reason), which `fm1_install.py` prints; started from the ROM, it then reboots into the app when
nothing of it was erased. A write cut halfway is finished by running the tool again (the soft key
works in the loader too). On a Mac, `sudo` is needed: only root may take a USB disk from macOS. It installed v0.8.6
on an FM-1 on V16 with non-Puya flash (2026-11-07; v0.8.5's loader, without the pin setup, stopped after the header). The ROM's commands and its memory scrambling: [jl-uboot-tool](https://github.com/kagaimiq/jl-uboot-tool)
and FM-1-transporter's `docs/PROTOCOL.md`.

### An FM-1 on official V16

M-VAVE's V16 (`FM-1_016`) moved its DX7 voice bank into the app area (its app partition ends at 0xA9000, V15's at
0x93000) and rebuilt the flash header: new boot code, new power settings (VDDIO, DVDD, DCDC14) and the processor at
**320 MHz** instead of V15's 360 (isd_config `SYS_CLK`). An install writes only the app area [0x4000, 0x93000) and never
the header, so DUO on a V16 FM-1 boots through V16's header and runs at 320 MHz: about 11 % less time for the sound.
Everything else is the same (the chip key, the update protocol, the boot), and DUO's storage starts fresh over V16's
leftovers above its app (a host rehearsal with the real V16 image: the loader's writes, the header kept, every storage
object empty, then saved and read back). DUO does not raise the clock itself: V16 also changed the voltages.

- Both installers read the FM-1's identity first and, on V16, say so before writing (`fm1_install.py`: a note;
  the page: a question).
- On the device, GLO > SYSTEM shows which header it boots through (V15, V16 or OTHER with its boot code's CRC-32), the
  clock that header sets, the clock measured at power-on, and the audio's load, peak, late blocks and shed voices.
- Back to stock: the official **V15** file (the tools accept only it), then V16 with M-VAVE's updater. DUO's loader
  refuses V16's package (its flash.bin is another size) before erasing anything.
