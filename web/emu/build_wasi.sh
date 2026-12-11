#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# HERA in the browser without Emscripten: web/emu/felucca_web.c (FELUCCA_DUO_ONLY) compiled with wasi-sdk
# (https://github.com/WebAssembly/wasi-sdk, a reactor module with no imports) plus the page.
#   WASI_SDK=/path/to/wasi-sdk web/emu/build_wasi.sh   ->  ${OUT:-docs/emu}/{index.html, worklet.js, felucca.wasm, fonts/}
# Run after one ./build.sh (build/gen: the tables, the fonts, the CC0 samples).
set -e
cd "$(dirname "$0")/../.."
: "${WASI_SDK:?set WASI_SDK to a wasi-sdk directory (wasi-sdk-25.0-x86_64-linux)}"
OUT=${OUT:-docs/emu}
[ -f build/gen/felucca_tables.h ] || { echo "emu: run ./build.sh once first (build/gen)"; exit 1; }
VERSION=$(sed -n 's/^#define DUO_VERSION "\([^"]*\)".*/\1/p' firmware/src/duo_app.c | head -n 1)
mkdir -p "$OUT/fonts"
"$WASI_SDK/bin/clang" --sysroot="$WASI_SDK/share/wasi-sysroot" --target=wasm32-wasi -mexec-model=reactor \
    ${EMU_OPT:--O2} -ffp-contract=off -std=gnu99 -w "-DFELUCCA_VERSION=\"$VERSION\"" \
    -Ibuild/gen -Ifirmware/src -Iweb/emu/wasi_shim \
    -Wl,--export-dynamic -Wl,-z,stack-size=1048576 -Wl,--initial-memory=33554432 \
    web/emu/felucca_web.c -o "$OUT/felucca.wasm" -lm
sed -e "s/@VERSION@/HERA $VERSION/g" -e "s/@PREVIEW@//g" web/emu/index.html > "$OUT/index.html"
cp web/emu/worklet.js "$OUT/"
# the editor (its panel on this page; DUO Editor, the FM-1 over USB), a classic script: before it, web/fm1backup.js as one too
# (its exports dropped, root.FM1Backup: the editor's Back up / Restore everything, v0.9.8)
{ echo "// web/fm1backup.js, as a classic script (web/emu/build_wasi.sh): window.FM1Backup"
  echo "(function (root) {"
  sed -e 's/^export //' web/fm1backup.js
  echo "root.FM1Backup = { captureBackup, restoreBackup, readBackup, BACKUP_IDS };"
  echo "})(typeof window !== \"undefined\" ? window : globalThis);"
  cat web/duo_editor.js; } > "$OUT/duo_editor.js"
sed -e "s/@VERSION@/DUO $VERSION/g" web/duo_editor.html > "$OUT/duo_editor.html"
cp web/emu/fonts/DotGothic16-subset.woff web/emu/fonts/OFL.txt "$OUT/fonts/"
echo "emu: $OUT ($(wc -c < "$OUT/felucca.wasm" | tr -d ' ') B wasm, $VERSION)"
