# A guide to the HERA firmware

HERA turns the M-Vave FM-1 into a six-voice polysynth in the style of the Juno-106. It is DUO (LCFInd's Pro-One-style
firmware) with a new engine and new pages: everything else (the app, the four tracks, the sequencer, SONG, PROJECTS, the
effects, MIDI, USB, storage, the update loader) is DUO's, which is FMini-1's and Felucca's. This page is a map;
[`DEVELOPING.md`](DEVELOPING.md) has the rules, the tests and the methods.

Everything that runs on the keyboard is **C** (integer fixed-point: the chip has no FPU). **Python** in `tools/` makes the
tables and builds the firmware. The **web** folder is HTML and JavaScript.

## 1. What changed from DUO

| File | What |
| --- | --- |
| `firmware/src/eng_hera.c` | **The engine** (new): the patch (`HR_*` bytes), the factory sounds, the DCO, the VCF, the envelope, the VCA, and per track the HPF and the chorus (`hera_post`, called from `fx.c mix_part`) |
| `tools/hera_model.py` → `firmware/src/eng_hera_tables.h` | the numbers: cutoff law, the filter's G and k, envelope rates, the VCA, LFO DELAY, HPF and chorus constants, the pages' graphs. Its header says where each comes from |
| `firmware/src/ui_panel.c` | the pages as tables: CTRL, LFO, DCO, HPF / VCA / CHORUS, VCF, ENV, FX and the four FX pop-ups |
| `firmware/src/duo_app.c` | the drawing of those pages (`da_duo_lower`, `da_contour`, `da_graph`), the buttons, the MIDI CC map (`DA_CTL`), VOICES (MONO / POLY / UNISON) |
| `firmware/src/fx.c` | `mix_part`: a HERA track goes through `hera_post` (HPF, chorus) and is mixed in stereo |
| `firmware/src/engines.c` | `ENG_HERA` at index 14 (DUO's), `eng_duo.c` gone |
| `tools/gen_hera_splash.py` | the power-on picture |
| `tests/hera_test.c`, `tests/hera_screens.c` | the engine against the model; the pages drawn |

The app's names stay DUO's (`duo_app.c`, `duo_cur`, `duo_set_patch`, `DUO_FACTORY`, `ENGI_DUO`, `DUO_VERSION`): `eng_hera.c`
defines them for HERA's patch, so the storage, the projects, the sequencer and the editor's commands work unchanged.

## 2. How a key press becomes sound

1. **Key or MIDI note** → `seq.c` / `midi_*.c` → `trk_note_on()` in `voice.c`, which picks a voice (POLY: six; UNISON: all
   six on the key; MONO: one) and calls **`hera_note_on`**: the envelope attacks from where it is; a key struck with no key
   held restarts the LFO's DELAY.
2. Every block (32 samples) `hera_block` takes the patch the track plays, glides FREQ and RES, moves the DELAY's fade and
   reads the track's LFO (a triangle).
3. **`hera_render`** per voice: the envelope (once a block), the DCO's pitch (RANGE, LFO, TUNE, the voice's few cents), the
   pulse's width; per sample SAW, PULSE (the saw against a threshold), each through its shelf (a corner following the note:
   the measured DCO), SUB (flipped at the saw's reset), NOISE; the cutoff
   (FREQ, ENV +/-, KYBD, LFO, the bender); the IR3109 (four TPT one-poles, the feedback solved without a delay, a tanh at
   the input); the VCA (ENV or GATE, LEVEL).
4. `fx.c mix_part`: the track's sum through DRIVE, then **`hera_post`**: the HPF and the chorus (stereo), then the level, pan
   and sends; the effect buses; the master.

## 3. The patch

32 bytes (`DP_SIZE`; `DP_NUM` used), `HR_FMT` 1. Bytes 0..14 are the 106's sliders in its SysEx order (LFO DELAY, DCO LFO,
PWM, NOISE, VCF FREQ, RES, ENV, LFO, KYBD, VCA LEVEL, A, D, S, R, SUB), then RANGE, PULSE, SAW, CHORUS, PWM mode, VCA mode,
ENV polarity, HPF, TUNE, VCF BEND, the DRIVE's TYPE / TONE / OUTPUT (bytes 25..27, as DUO's) and the format. The LFO's RATE is
the track's (`P_LRATE`, as in DUO: the clock). `hera_from_106` converts a Juno-106 SysEx patch (its 18 bytes); nothing calls it
yet. SLOT (`P_E7`) picks a factory sound (H1..H12) or the track's own patch (OWN), as DUO's.

## 4. The pages and buttons

The screens are drawn as the 106's panel, in the splash's colours: black, white printing; each section's name in white on a red
bar (`da_jbar`, `DA_JRED`), a white line down its sides and a red rule under it (`da_dbox`), the button groups each with their
own bar (RANGE, WAVEFORM, PWM; VCA MODE, CHORUS); the page's tab red over a blue strip (`DA_JSKY`, also the cursor); every
variable control a **fader** (its 0..10 scale, a grey slot, a white cap) except VOLUME and PORTA, the two knobs; every switch a
**button with its red LED**, the caps the 106's colours (cream, blue, orange); the sound's number in the red of the 106's LED
display; the pop-ups' titles on the red bar too. `duo_app.c`: `da_fader`, `da_jknob`, `da_jbtn` (the colours `DA_JCREAM`, `DA_JBLUE`,
`DA_JORANGE`, `DA_LED_ON`). A page's faders come first in its table (`ui_panel.c`): KNOB 1..4 move the first four; SELECT
reaches every fader and button, ALGORITHM moves it (a button: right presses it, left releases one that may be off, CHORUS).

| Page | Faders (knobs) | Buttons |
| --- | --- | --- |
| CTRL | (VOLUME), (PORTA), TUNE, VCF BEND | MONO, POLY, UNISON |
| LFO | RATE, DELAY | (the triangle fading in over DELAY) |
| DCO | LFO, PWM, SUB, NOISE | RANGE 16' 8' 4', PULSE, SAW, PWM LFO / MAN |
| HPF | HPF (four steps), VCA | VCA ENV / GATE, CHORUS I, II (both off: OFF) |
| VCF | FREQ, RES, ENV, LFO, KYBD | ENV + / - (and the response) |
| ENV | A, D, S, R | (the contour and its playhead) |
| FX | REVERB, DELAY, CHORUS (the send), DRIVE | EDIT: their pop-ups (the pop-ups keep DUO's knobs) |

Buttons of the FM-1: **LFO** CTRL ↔ LFO, **SCL** DCO ↔ HPF, **EDIT** VCF, **ENV** ENV, **FX** the effects (again: their pop-ups),
and DUO's SAVE, ARP, SEQ, REC, PLAY, GLO, HOME. **PRESETS** runs H1–H12, then the saved sounds. The MIDI CC map (`DA_CTL`): a
button's CC presses it from 64 (below, releases CHORUS); VOICES' CC 22 picks MONO / POLY / UNISON by thirds.

## 5. Building and testing

On a PC (Linux or macOS, `gcc`, Python 3 with Pillow and numpy), after the tables (`./build.sh`, or its generation alone:
CLAUDE.md):

```
gcc -O2 -w -Ibuild/gen -Ifirmware/src -Itests -o build/host/hera_test tests/hera_test.c -lm
./build/host/hera_test build/wav                     # the engine's checks, a stereo WAV per factory sound
gcc -O1 -w -Ibuild/gen -Ifirmware/src -Itests -o build/host/hera_screens tests/hera_screens.c -lm
./build/host/hera_screens build/scr                  # the seven pages as PPM pictures
```

The firmware image needs the JieLi toolchain ([`BUILDING.md`](BUILDING.md)); the browser emulator needs wasi-sdk.

## 6. The demo

`extras/demo/HERA_EBM_demo.mp3`: 36 bars of EBM at 124 BPM played by the firmware itself on the host, through its own mixer and
effects (`tests/hera_demo.c`: a galloping bass, off-beat stabs with chorus II and a dotted-eighth delay, a PWM pad with chorus I
in the hall, the DRUM engine's TIGHT KIT). To make it again:

```
gcc -O2 -Ibuild/gen -Ifirmware/src -Itests -o build/host/hera_demo tests/hera_demo.c -lm
build/host/hera_demo demo.wav            # SOLO=n: track n alone
ffmpeg -i demo.wav -b:a 256k extras/demo/HERA_EBM_demo.mp3
```

`extras/demo/HERA_futurepop_demo.mp3`: 40 bars at 132 BPM in A minor (Am F C G), in the futurepop manner (the melodic side of
EBM: anthemic leads, chorused pads, sequenced arpeggios), original music (`tests/hera_futurepop.c`): an offbeat 16th bass, a
16th arpeggio with CHORUS II and the ping-pong delay that becomes the lead in the choruses (PORTA, the vibrato fading in by
LFO DELAY), a PWM pad with CHORUS I in a long hall, the DEEP KIT. Built and run as `hera_demo` (`SOLO=n` works too).

