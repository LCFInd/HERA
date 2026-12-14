# Credits

**HERA** (LCFInd) is built on **DUO** (LCFInd, https://github.com/LCFInd/DUO, GPL-3.0-only): its app, sequencer, tracks, effects
and storage. The HERA engine is new (`firmware/src/eng_hera.c`, `tools/hera_model.py`); some of its estimates (the HPF's corners,
the chorus's centre delay, depths and rates, the PWM's range, the voices' spread) are the published figures of kayrock's
KR-106 model (https://kayrock.org/kr106/), used as numbers only. The DCO's shape and levels, the VCF's FREQ law and resonance and the envelope are measured from the owner's
recordings of Cherry Audio's DCO-106 (https://cherryaudio.com), numbers only (no code or data of theirs). The panel's ranges
are Roland's published Juno-106 specifications. Juno-106 is a trademark of Roland Corporation; HERA is not affiliated with Roland.

DUO's credits follow.

# Credits

DUO is LCFInd's, built on [FMini-1](https://github.com/ruppert/fmini-1) by Guilherme Ruppert (the single-instrument app, its
effects, arpeggiator, sequencer, battery and MIDI settings), which is a fork of Felucca. DUO's own work: the DUO engine and its
CEM 3320 / CEM 3310 models (`firmware/src/eng_duo.c`, `tools/duo_filter.py`, after the Curtis datasheets and the Pro-One's
service manual, schematic SD112), the Pro-One-style screens and the splash.

Felucca is Leo Kuroshita's ([@kurogedelic](https://github.com/kurogedelic), [Hügelton Instruments](https://hugelton.com)). It uses and
thanks the work below; each keeps its own licence (see [LICENSE](LICENSE), [LICENSING.md](LICENSING.md) and [LICENSES/](LICENSES/)).

- **[Hügelton Instruments](https://hugelton.com)** (Leo Kuroshita, [@kurogedelic](https://github.com/kurogedelic)):
  Felucca itself; the PHASE engine's waveforms (a C port of the oscillator of
  [CrispyZebra](https://github.com/hugelton/CrispyZebra), GPL-3.0); the DRUM voices and kits; the Hügelton Sample
  Pack (the drum samples, GPL-3.0-only, not CC0); the [Fukiai](https://github.com/hugelton/Fukiai) icon
  font ([MIT](LICENSES/MIT-Fukiai.txt)); the ANALOG, LOFI, TRIO, WHEEL and NOISE engines
  ([Felucca-Engines](https://github.com/hugelton/Felucca-Engines), [MIT](LICENSES/MIT-Felucca-Engines.txt))
- Fonts: [Inter Tight](https://github.com/rsms/inter-tight) by The Inter Project Authors, [SIL OFL 1.1](LICENSES/OFL-InterTight.txt);
  the browser emulator's labels: [DotGothic16](https://github.com/fontworks-fonts/DotGothic16) by The DotGothic16 Project Authors, [SIL OFL 1.1](LICENSES/OFL-DotGothic16.txt)
- Samples: [Versilian Studios](https://versilian-studios.com/) [VSCO-2 Community Edition](https://github.com/sgossner/VSCO-2-CE) and [VCSL](https://github.com/sgossner/VCSL), CC0 1.0: the SAMPLE sets, also SLICE's PIANO and PIANO HD ([attribution](assets/samples-cc0/ATTRIBUTION.txt))
- VOICE engine: after [klattsch](https://github.com/tgies/klattsch) by Tony Gies (MIT); formant data from Klatt (1980) and Hillenbrand et al. (1995)
- PHYS engine: models ported from [DaisySP](https://github.com/electro-smith/DaisySP) by Electrosmith and Emilie Gillet ([MIT](LICENSES/MIT-DaisySP.txt)) and from Emilie Gillet's [eurorack](https://github.com/pichenettes/eurorack) code ([MIT](LICENSES/MIT-Rings.txt))
- FM6 engine: msfa from [Dexed](https://github.com/asb2m10/dexed) by Google Inc. and Pascal Gauthier ([Apache-2.0](LICENSES/Apache-2.0-msfa.txt))
- [FMini-1](https://github.com/ruppert/fmini-1) by Guilherme Ruppert (GPL-3.0-only): the app DUO's interface grew from (`duo_app.c`,
  `ui_panel.c`), the FX types, the arpeggiator and sequencer pop-ups, GLO's MIDI settings, the zero-delay filter structure DUO's CEM 3320 uses
- Second core: its start, mailbox and guards from [X0X](https://github.com/charlesvestal/fm1-x0x) by [charlesvestal](https://github.com/charlesvestal)
  with the dual-core findings of [Melodee](https://github.com/keremimo/melodee) by [keremimo](https://github.com/keremimo); its audio split,
  measurements and hardening after [Jangada](https://github.com/zednaked/jangada) by [zednaked](https://github.com/zednaked) (all GPL-3.0)
- Browser emulator: after [X0X](https://github.com/charlesvestal/fm1-x0x) by [charlesvestal](https://github.com/charlesvestal) (GPL-3.0), a Felucca fork whose browser build showed the way
- DRIVE > DIST (v0.8.8, `fx.c track_rat`): the circuit values of the classic black op-amp distortion pedal as given in
  ElectroSmash's analysis (electrosmash.com/proco-rat); the model and its code are DUO's
- USB download mode (`tools/fm1_rescue.py`): the mask ROM's commands and memory scrambling as documented by kagaimiq's
  [jl-uboot-tool](https://github.com/kagaimiq/jl-uboot-tool) and Leo Kuroshita's
  [FM-1-transporter](https://github.com/kurogedelic/FM-1-transporter) (`docs/PROTOCOL.md`); no code of theirs is copied
- Package format and boot files: [JieLi AC79 SDK](https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK) ([Apache-2.0](LICENSES/Apache-2.0.txt); three of its files are in every package, none in this tree)
- Contributions: [keremimo](https://github.com/keremimo) (white-key scales, #2), [ChanceTheMaker](https://github.com/ChanceTheMaker)
  (TRS MIDI, bend, sustain and clock, palettes, favourites, editor display settings: #8, #10, #11, #12),
  [andreahaku](https://github.com/andreahaku) (sample recording and trim, #29; SLICE manual slices and tests, #27, #22),
  [spinkham](https://github.com/spinkham) (the boot fix for 0.9 projects, #111; the emulator's MIDI knobs, #182),
  [ugai](https://github.com/ugai) (the Try page's horizontal knob drag, #240),
  [zednaked](https://github.com/zednaked) (ratchets, #100),
  [jasonpersinger](https://github.com/jasonpersinger) (the ROOM reverb click fix, #121),
  [renebohne](https://github.com/renebohne) (MIDI Program Change, #179),
  [gospodindilly-ops](https://github.com/gospodindilly-ops) (the second core, #247)
