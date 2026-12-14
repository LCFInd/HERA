# HERA
A Juno-106 inspired synth for the FM-1 (Juno is Hera's Roman name, as Jupiter is Zeus')

HERA is firmware for the M-Vave FM-1 that turns it into a six-voice polysynth in the style of the Roland Juno-106: one
DCO a voice, the IR3109 four-pole filter, one envelope, a VCA, the global high pass and the BBD chorus. It is built on
[DUO](https://github.com/LCFInd/DUO), the Pro-One-style firmware, and keeps its app, sequencer, tracks, effects and storage.

<p align="center">
  <img src="assets/hera-splash.png" alt="HERA's power-on screen" width="40%">
</p>

## What HERA has

- **Six voices** (POLY), or MONO, or **UNISON** (every voice on one key, the 106's POLY 1 + 2).
- **DCO**: SAW and PULSE (on / off each, mixed), their shape and levels measured from a Juno-106 emulation the owner
  checked against real ones (each wave's highs a few dB down, the corner following the note), PWM by hand (MAN: 51 % down
  to 3 %) or by the LFO, SUB (a square an
  octave down, in phase with the saw), NOISE, RANGE 16' / 8' / 4'. Band-limited (polyBLEP); each voice a few cents off,
  as six real voices are.
- **VCF**: a model of the 80017A's IR3109, four one-pole sections with resonance up to self-oscillation, solved without
  a delay in the loop; FREQ, RES, ENV (+ / -), LFO, KYBD (1:1 at the top), and the bender (VCF BEND).
- **ENV**: one ADSR as the 106's CPU makes it (a straight attack, exponential decay and release), to the VCF and the VCA.
- **VCA**: ENV or GATE, LEVEL.
- **LFO**: a triangle with the 106's DELAY (it fades in from a key struck with none held), to the DCO, the PWM and the VCF.
  Its RATE is the track's LFO RATE, so CLOCK LFO still clocks the arpeggiator and the sequencer, as in DUO.
- **HPF**: 0 (bass boost), 1 (flat), 2, 3 (high pass), on the voices' sum.
- **CHORUS**: OFF, I, II: a BBD line, the two sides on opposite phases of a triangle (stereo).
- **Twelve factory sounds** (H1 to H12: INIT, a blank sound to start from (one saw, the filter open, SUSTAIN only, MONO,
  no chorus or effects), then STRINGS, SUB BASS, PWM PAD, ORGAN, PLUCK, WHISTLE, WIND, POLY ARP, BASS, SEQ BASS, UNISON
  LEAD; original sounds, not Roland's), and 32 slots to SAVE your own.
- **Screens drawn as the 106's panel**: faders for every variable control but VOLUME and PORTA (knobs), buttons with red LEDs
  for every switch, in the 106's cream, blue and orange.
- From DUO: four tracks, the 16-step sequencer with accent, slide and ratchet, SONG, PROJECTS, the arpeggiator, the
  effects (reverbs, delays, chorus send, a DRIVE per track), the MIXER and master EQ, MIDI and its CC map.

The model's ranges are Roland's published ones (LFO rate and delay); everything else (the HPF, the chorus's depths, the
VCA's) is an estimate still to be measured on a real Juno-106 (the DCO's shape and levels, the filter's FREQ law and
resonance and the envelope are measured from Cherry Audio's DCO-106 meanwhile): `tools/hera_model.py` lists
each number and where it comes from. Nothing here has run on a real FM-1 yet.

## Try it

Open `extras/emulator/HERA.html` in Chrome (straight from the disk) and click once. It starts on H1 INIT; turn
**PRESETS** for H2 to H12 and your saved sounds.

## Where to start

- [`HERA_GUIDE.md`](HERA_GUIDE.md): a map of the firmware, the engine and the pages.
- [`DEVELOPING.md`](DEVELOPING.md): the rules, the tests, the app (DUO's), how the model is built and how to calibrate it.
- [`BUILDING.md`](BUILDING.md): the toolchain and the build.
- [`firmware/src/eng_hera.c`](firmware/src/eng_hera.c): the engine. [`tools/hera_model.py`](tools/hera_model.py): its numbers.

## Credits

HERA is built on [DUO](https://github.com/LCFInd/DUO) by LCFInd, itself built on [FMini-1](https://github.com/ruppert/fmini-1)
by Guilherme Ruppert, a fork of [Felucca](https://github.com/hugelton/Felucca) by Leo Kuroshita, Hügelton Instruments.
Some of the model's estimates (the HPF's corners, the chorus's depths and rates, the PWM's range, the voices' spread) are
the figures of kayrock's KR-106 model. Everything else the firmware uses is credited in [`CREDITS.md`](CREDITS.md).

## Licence

GPL-3.0-only, as DUO, FMini-1 and Felucca (see [`LICENSING.md`](LICENSING.md)). "Juno-106" and "Roland" are trademarks
of Roland Corporation, and "M-VAVE" and "FM-1" of their owners; HERA is an independent project, only inspired by the
Juno-106.
