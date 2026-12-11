# CLAUDE.md

HERA: Juno-106-style firmware for the M-VAVE FM-1 (GPL-3.0-only), by LCFInd. Built on DUO (LCFInd's Pro-One-style firmware,
<https://github.com/LCFInd/DUO>), itself built on FMini-1 by Guilherme Ruppert, a fork of Felucca by Leo Kuroshita
(Hügelton Instruments).

[HERA_GUIDE.md](HERA_GUIDE.md) is the map; [DEVELOPING.md](DEVELOPING.md) is the long guide (architecture, the engine, the model
and how to calibrate it, the app HERA keeps from DUO, tests, release). Read them before changing the engine, the UI or the
tests. [BUILDING.md](BUILDING.md) is the toolchain setup.

## Working with the owner

- The owner writes English: answer in English. Code, comments, commit messages and documents are English.
- Nothing here has been tested on a real FM-1 unless the owner says so. Say it in the closing message of any firmware change.
- The model's numbers are Roland's published ranges and estimates (`tools/hera_model.py` says which): measurements of a real
  Juno-106 replace the estimates there.
- Commit trailers: the ones given in the session's system reminder.
- There is one branch, `main`: commit on it and push it (run `git fetch origin` first: the owner may edit files on GitHub).
- Do not change the project when the owner only asks a question.
- "Juno-106" is Roland's trademark: describe HERA as inspired by it, never name the product after it. The factory sounds are
  original, not Roland's patches.

## Commands (from the repository root)

```
export JIELI_TOOLCHAIN=<dir with pi32v2/bin/clang>   AC79_SDK=<AC79 SDK checkout with cpu/wl82/tools/uboot.boot>
./build.sh                                  # build/felucca.bin, build/loader/ota.bin, build/felucca.fwsc (~30 s)
python3 -c "import sys; sys.path.insert(0, 'tools'); import build; build.generate()"   # build/gen alone (the host tests' tables)
sh tests/run_tests.sh > /tmp/tests.log 2>&1 # the whole host suite, 20-30 minutes; run it in the background
python3 tools/hera_model.py                  # regenerate firmware/src/eng_hera_tables.h (the voice circuit's numbers)
python3 tools/gen_hera_splash.py             # firmware/src/duo_splash.h from assets/hera-splash.png (the owner's picture)
WASI_SDK=<wasi-sdk-25.0 dir> sh web/emu/build_wasi.sh                    # docs/emu (the browser emulator)
python3 extras/build_pages.py docs/emu <pub dir> extras/emulator         # the one-file Chrome page: extras/emulator/HERA.html
python3 web/make_installer.py build/felucca.fwsc OUT.html X.Y.Z          # the install page
```

A single host test is one `cc` line (they are in `tests/run_tests.sh`). HERA's own: `tests/hera_test.c` (the engine against the
model), `tests/hera_screens.c` (the pages drawn); the app's (DUO's, adapted): `tests/app_test.c`, `tests/duo_clock_test.c`,
`tests/duo_seq_test.c`, `tests/duo_tracks_test.c`. The JieLi toolchain's server refuses downloads from Claude's sandbox:
there, build and test on the host and in the browser build only, and say the chip build was not run (the owner can run the
Installer workflow on GitHub, which builds it).

## Rules that are easy to break

- The firmware is integer-only and one compilation unit (`firmware/src/felucca.c` includes the rest; **the order matters**).
  No floating point. Floating point lives in `tools/`.
- The app keeps DUO's names: `duo_app.c`, `duo_cur`, `duo_set_patch`, `DP_SIZE`, `DUO_FACTORY`, `DUO_PRESETS`, `ENGI_DUO`
  (= `ENGI_HERA`), `DUO_VERSION`, `FELUCCA_DUO_ONLY`. `eng_hera.c` defines them for HERA's patch (`HR_*` bytes). Do not use
  `SP_*` names: `fx.c` has `SP_A` (the spring reverb's).
- `firmware/engines/` is Felucca-Engines (MIT), kept as plain files: do not edit it here.
- Engine numbers (`ENGINES[]` in `engines.c`) are stored in projects and presets: append, never reorder. HERA is 14 (DUO's place).
- Generated files are checked in and not edited by hand: `eng_hera_tables.h`, `duo_splash.h` (and `build/gen`, which is not
  checked in). Change the generator, rerun it, commit both.
- Any change of a stored value's meaning (HERA's patch bytes, `HR_FMT`) needs a migration or a note: saved sounds and the
  autosave hold them. The settings carry HERA's tag (0x5A 0x06): DUO's are not read.
- The version is `DUO_VERSION` in `firmware/src/duo_app.c`; the emulator and the installer read it from there.
- New source files carry `SPDX-License-Identifier: GPL-3.0-only`. Credit outside work in `CREDITS.md`.
- New tests are registered in `tests/run_tests.sh`. `tests/target_budget.txt` and `tests/golden.txt` change only on purpose:
  for goldens run `build/host/regress` against a scratch copy with `GOLDEN_UPDATE=1` and merge only the lines you mean to
  change.

## The test suite: what fails and is not HERA's

As DUO's: `tests/golden.txt` has 76 hashes of Felucca's other engines that differ (the engines folder is a newer copy than
the one FMini-1 pinned); the 12 HERA hashes are current. Also failing before HERA: `fm4`, `union_test`, `web pages`, and
`web/emu/emu_test.mjs` (11 FAIL lines, Felucca's checks of a key, PLAY, saving, CC 22: the same on DUO's build). The web
editor (`web/duo_editor.js`) is DUO's and does not know HERA's patch yet: hidden on the emulator page, and its test
(`DUO editor`, `web/test_duo_editor.mjs`) fails (5 FAIL lines). Without `./build.sh`
the steps that need `build/felucca.fwsc` stop the runner: run a copy without them, or the **Tests** workflow on GitHub.

## Before saying a change is done

Build what can be built, run the tests that touch the change (and the whole suite for anything shared), regenerate the
emulator and the one-file Chrome page if the firmware changed, commit with the trailers, push `main`, and send the owner the
Chrome page (`extras/emulator/HERA.html`).
