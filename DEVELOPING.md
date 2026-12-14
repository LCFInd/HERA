# Developing HERA

The guide for whoever (person or Claude) changes this firmware. [`HERA_GUIDE.md`](HERA_GUIDE.md) is the map;
[`CLAUDE.md`](CLAUDE.md) is the short list of rules and commands; [`BUILDING.md`](BUILDING.md) installs the toolchain. When a
file and this guide disagree, the file wins.

## 1. What this is

HERA is firmware for the M-VAVE FM-1 that turns it into a six-voice polysynth in the style of the Roland Juno-106: one DCO a
voice (SAW, PULSE with PWM, SUB, NOISE), a model of the 80017A's IR3109 four-pole low pass, one envelope, a VCA (ENV or GATE),
an LFO with the 106's DELAY, the global HPF and the BBD chorus I / II; twelve factory sounds.

Its history: Felucca (Leo Kuroshita, Hügelton Instruments) is a multi-engine firmware for the FM-1; FMini-1 (Guilherme Ruppert)
forked it into one instrument with its own interface and effects; DUO (LCFInd) made that a Pro-One-style monosynth with four
tracks, a sequencer, SONG, PROJECTS, a mixer; HERA replaces DUO's engine and pages and keeps the rest. **Sections 6 to 9 below
are DUO's** (the app, stored values, tests, release, gotchas): they hold for HERA with these differences: the engine is
`eng_hera.c` (not `eng_duo.c`), the pages are HERA's (`HERA_GUIDE.md`), `tests/duo_test.c`, `duo_cem_test.c` and `duo_app_test.c`
are gone (`hera_test.c`, `hera_screens.c`), the settings carry HERA's own tag, and the factory sounds are H1..H12.

The hardware, as the sources use it: a JieLi AC79 chip (pi32v2 core, clang 4.0.1; an optional second core), an I2S codec, a
240 x 240 RGB565 LCD, 14 labelled buttons (`panel.c`: FX SCL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC OCT- OCT+), seven
encoders (SELECT, ALGORITHM, PRESETS, KNOB 1..4), the keys, a MASTER pot, USB (MIDI, audio, a serial console), TRS MIDI IN.
Sample rate 44.1 kHz; the audio interrupt renders 128 frames (2.9 ms) in blocks of `CTL` = 32 samples. `./build.sh` prints
the image's size and RAM use and fails when they do not fit.

## 2. Repository map

| Path | What |
| --- | --- |
| `firmware/src/` | the firmware, one compilation unit: `felucca.c` includes everything, in an order that matters |
| `firmware/src/eng_hera.c` | the HERA engine: the DCO, the IR3109, the envelope, the VCA, HPF and chorus, the 32-byte patch, the factory sounds |
| `firmware/src/eng_hera_tables.h` | **generated** by `tools/hera_model.py`: the model's tables (do not edit) |
| `firmware/src/duo_splash.h` | **generated** by `tools/gen_hera_splash.py`: the power-on picture (do not edit) |
| `firmware/src/duo_app.c`, `ui_panel.c` | DUO's whole UI: pages, knobs, graphs, dialogs (`da_*`, `pnl_*`) |
| `firmware/src/voice.c`, `fx.c`, `audio.c`, `mod.c` | voices; the FX buses and the part mixer; the audio ISR; the modulation matrix |
| `firmware/src/editor*.c`, `up_fm6.c`, `upreset.c`, `project.c`, `storage.c` | USB editor commands; user presets; projects; flash |
| `firmware/engines/` | Felucca-Engines (MIT): ANALOG LOFI TRIO WHEEL NOISE and the shared DSP, as plain files. Not edited here |
| `firmware/hal/`, `firmware/loader/` | register access (only here); the update loader |
| `tools/` | Python generators and tools (floating point lives here); `build.py` is what `build.sh` runs |
| `tests/` | host tests (`run_tests.sh`), the render harness `hostsim.c`, goldens, budgets |
| `web/` | `installer.html` + `make_installer.py` (the install page), `emu/` (browser emulator), Felucca's `editor.html` |
| `docs/emu/` | the browser emulator as built (`web/emu/build_wasi.sh`) |
| `extras/` | the one-file Chrome emulator (`extras/build_pages.py` makes it), audio demos, screen pictures |
| `.github/workflows/installer.yml` | builds the firmware and publishes the install page (run by hand) |

## 3. How the firmware is put together

**One translation unit.** `felucca.c` includes the HAL (header-only), then the sources in dependency order. `engines.c`
includes the engines and defines `ENGINES[]`; `duo_app.c` is included near the end, before `main.c`. A host test includes the
same files (`tests/hostsim.c`, `tests/ui_test.c`), so what runs on the host is what runs on the chip, compiled by a different
compiler. Tables that `build.py` generates (`build/gen/*.h`: sine, envelopes, fonts, icons, samples) exist only after one
`./build.sh`; host tests need them.

**Audio.** `audio.c` (the I2S interrupt) calls `mix_block` (`fx.c`) per block: events, then each synth part (`voice.c`
renders its voices through the engine's `render`), per-part DIST / INSERT, level and pan, sends into three buses (chorus,
delay, reverb), the master, USB audio. The main loop runs the UI and MIDI; the interrupt must never wait for it. Data the
main loop changes for the interrupt is published with a generation counter (`duo_set_patch`: copy, `RING_PUBLISH()`, bump
`duo_pgen`; the interrupt takes `duo_eff[]` at a block's start).

**Engines.** `engine_t` (`firmware/engines/src/felucca_engine.h`): a name, eight EDIT parameters (`P_E0..P_E7`), presets,
and function pointers: `note_on`, `render(track, voice, out, n, vmod)`, `block` (once per block and part, also with no voice
sounding), `done`, and flags such as `ownenv` (DUO renders its own loudness envelope). `voice_t` has `s[8]` of free engine
state and three phases; `keep` is the mask of `s[]` slots a retrigger preserves. Engine numbers are stored in projects and
presets: **append, never reorder**; `NENGINES` is in `core.h`. DUO is engine 14 (13 without SLICE).

**Number formats.** Signals are +-32768 (Q15 range as `int32_t`); `mulq15`, `mulq16` and `duo_mulr` (rounded) are the
multiplies. Per-sample loops should use 32-bit integers; 64-bit products belong in once-per-block work (the instruction cost on
the chip is measured, section 7). The CEM 3320's per-sample loop still has a few 64-bit products: a candidate for the first
hardware profile.

## 4. The HERA engine

`firmware/src/eng_hera.c`. Per voice: the DCO (dsp.c's band-limited `osc_saw`; the pulse is the saw minus the saw shifted by
the width, so it is band-limited and has no DC; the sub is a square at half the rate whose phase is the saw's with a
flip-flop on top, so it flips at the saw's reset; noise is the track's one source), the mixer (SUB up to 0.5, NOISE up to
0.4; with no NOISE a hiss at -78 dB lets the filter sing), the VCF, the VCA. Per track, `hera_post`: the HPF and the chorus.

**The DCO's shape and levels are measured** (December 2026), from the owner's recordings of Cherry Audio's DCO-106 (a software
Juno-106 the owner compared with real ones), C1 .. C5 with the VCF open: `tools/hera_dco_fit.py SAW.wav PULSE.wav MIX.wav`
prints the numbers `tools/hera_model.py` takes. Each wave goes through a shelf whose corner follows the note (a TPT one-pole,
its G from `HERA_SHG_SAW` / `HERA_SHG_PUL` by the DCO's note, once a block; the voice's `s[6]`, `s[7]`): the saw's highs
-6.6 dB above 2.14 x the note, the pulse's -8.8 dB above 3.07 x. The levels (`HERA_GS_*`, `HERA_GP_*`): SAW alone, PULSE alone
and both on are three different balances (both on is not the sum: the saw 4 dB over the pulse), scaled so that SAW alone
is as loud as before. The DCO falls 0.94 dB an octave up (`HERA_DCO_LVL`, 0 dB at middle C), and PWM 0 is a 50.84 % pulse.
`hera_test` checks all of this at the mixer, before the VCF (the test's `HERA_DCO_TAP`: nothing in the firmware): the VCF's
input tanh is an estimate, and squeezes the louder SAW + PULSE a little (DCO-106 stays linear there: a thing to measure).
With both waves on the three factory sounds that use them (STRINGS, SEQ BASS, UNISON LEAD) were 2 to 4 dB quieter: their
VCA LEVEL went up to match (84 -> 106, 108 -> 120, 100 -> 120). Sounds saved before v0.2.0 with both waves on play quieter by
as much (their bytes mean the same; the DCO changed).

**The VCF's FREQ law is measured** too (v0.3.0), from the owner's recording of noise through DCO-106 at RES 0, FREQ 0, 25,
50, 75, 100 %: `tools/hera_vcf_fit.py NOISE.wav` fits a four-pole low pass to each (0.7 .. 1.1 dB of residual; at 0 and 25 %
the slope is 4.03 poles) and prints the five cutoffs, 25.7 Hz, 50.5 Hz, 775 Hz, 5.29 kHz, 21.8 kHz. `hera_model.py`'s
`cut_hz` joins them with a monotone cubic on the octaves (between the points the curve is a guess) into `HERA_CUT`. The law is
an S: one octave over the first quarter, then fast. The recording's top end (about 6 poles at 16 kHz at every setting:
the plugin's sampling, likely) is left out. The factory sounds' FREQ moved to keep their cutoffs (within half a semitone),
and a saved sound of the old format (`HR_FMT` 1: v0.1.0, v0.2.0) gets the same in `duo_sanitize` (`HERA_FREQ_V1`) as it
loads: its cutoff stays, its FREQ byte moves, and it is format 2 from then on. The demos (`tests/hera_demo.c`,
`hera_futurepop.c`) set FREQ on the old law: rendered again they are darker at low FREQ and brighter in the middle.

**RESONANCE is measured** too (v0.4.0), from the owner's recording of noise through DCO-106 at FREQ about 50 %, RES 100, 75,
50, 25, 0 %: `tools/hera_res_fit.py NOISE_RES.wav` fits the four-pole ladder with feedback k to each and prints three
curves, each joined by a monotone cubic in `hera_model.py`: k (`HERA_K`: 1.38, 2.37, 3.20 at 25, 50, 75 %; at 100 % it sings,
so k is 4 or more: 4.25, a guess, which sings from RESONANCE 120), the cutoff's rise with the resonance (`HERA_RSH`, added
to the cutoff in `hera_render` from the smoothed RES: +17, +56, +138 cents, and the tone at 100 % 236 cents over RES 0's
cutoff), and the bass it takes (`HERA_KIN`, the input gain that leaves the passband at -3.7, -5.7, -7.4, -7.9 dB at 25 ..
100 %; the old one made up half the ideal ladder's fall). The VCF page's graph draws the same. `hera_test` checks the
response at 25, 50, 75 % against the measured model (third-octave bands 100 Hz .. 3 kHz: 0.5 .. 0.8 dB rms) and the bass
(within 0.5 dB). The tone at 100 % is a clean sine in both (DCO-106's 2nd harmonic -55 dB, 3rd -73; HERA's -87, -63).
Patch format 3: `hera_migrate` (in `duo_sanitize`) takes a sound of format 1 (v0.1.0, v0.2.0) or 2 (v0.3.0) to the
RESONANCE with the same k (`HERA_RES_V2`) and the FREQ that puts its cutoff, lifted by that resonance, where it was
(`HERA_CUT_V1` holds format 1's law). The factory sounds moved the same way; WHISTLE (singing at RES 127 now) is 68 cents
higher than before, the nearest FREQ step.

**The VCF** (the IR3109): four TPT one-poles (G = g / (1 + g), g = tan(pi fc / FS): `HERA_G`, a MIDI note a row, sixteenths
between), the fourth's output fed back by k (`HERA_K`, k = 4 sings) and solved without a delay in the loop (the output predicted
from the states: y4 = G^4 u + G^3 (1 - G) s0 + G^2 (1 - G) s1 + G (1 - G) s2 + (1 - G) s3, u = (x - k S) / (1 + k G^4)); a tanh
(`softclip`) at the input holds the self-oscillation. 32-bit per sample (the states are the signal x 256, `hera_mulr`); the
coefficients once a block. The passband's fall with k is made up by half (`HERA_KIN`).

**The envelope** (`hera_env`, once a block) is measured (v0.5.0) from the owner's recordings of DCO-106 (`tools/hera_env_fit.py
ATTACK.wav DECAY.wav RELEASE.wav SUSTAIN.wav`: a C6 saw, the filter open, each slider at 0 25 50 75 100 %). The attack is a
phase that rises in a straight line (`HERA_ENVA`, the whole attack 1.6 ms .. 3.46 s) and its level that phase on a curve,
(t / T)^1.49 (`HERA_ENVAP`). The decay and the release are one measured curve (`HERA_ENVG`, `hera_g`: the way left at a time,
re its -20 dB time; -6 / -20 / -40 / -60 dB at 0.343 / 1 / 1.72 / 2.24 of it, ending at -72 dB), its time a block by the
slider (`HERA_ENVDU`, `HERA_ENVRU`: the two differ only at 0, 2.5 ms and 46 ms to -20 dB): the decay over the way from the
peak to SUSTAIN (the whole curve over the gap, as the SUSTAIN recording shows), the release from the level let go to 0.
SUSTAIN is linear, 0.937 of the peak at 127 (`HERA_SUSK`). The state: `v->s[4]` the stage and the level (in the release, the
level it started from), `v->ph[2]` the place in the stage (the attack's phase, Q24; the time on the curve, Q22): the level
is always read off the curve, so a long tail does not lose its small steps. A key struck again attacks from where the
envelope is: `hera_note_on` marks the stage (0x81) and `hera_env` finds the attack's phase for that level (`HERA_ENVAI`)
on the next block (the host puts `ph[2]` back after a retrigger's `note_on`). The VCA ramps across the block. The voice
ends when its VCA has closed (`engine_t.ownenv`, `hera_done`). The ENV page draws the same curves (`HERA_ENVSA`,
`HERA_ENVSD`, release on its own row of `HERA_ENVW` / `HERA_ENVMS4`) and places the playhead from `ph[2]`. Patch format 4:
a sound of format 1 .. 3 keeps its times (`HERA_A_V3`: ATTACK's whole time; `HERA_D_V3`, `HERA_R_V3`: the time to -40 dB);
the factory sounds moved the same way. RELEASE 0 is itself a 46 ms fade (DCO-106's), so the old short releases land on 0.
`duo_seq_test`'s ACCENT check sets HERA's own DECAY and FREQ (DUO's P_E4 is not HERA's).

**The LFO**: the track's (RATE = `P_LRATE`, so CLOCK LFO clocks the sequencer), a triangle, times the DELAY's fade
(`hera_fade`, reset in `hera_note_on` when no other key is held, risen by `HERA_LFOD` a block).

**The chorus**: a 512-sample line per track, the two sides tapped at the centre delay plus and minus the triangle's swing,
through a 15 kHz low pass, each side 1.2 x (0.4 dry + 0.6 wet); `hera_post` returns the middle and the half difference, and
`fx.c mix_part` mixes them to left and right. With the chorus off the track stays mono (and the SPREAD path, when set,
bypasses `hera_post`).

**Cost.** On the host a HERA voice costs 0.45 of a DUO voice (`tests/hera_test.c` has none of this; a quick bench: 26 ns
against 58 ns a voice-sample), so six voices are about 1.35 x DUO's two-voice POLY. DUO's POLY track measured 29 % / 46 %
(average / peak) on an FM-1; HERA's has not been measured. `fx.c ENG_VCOST` has an estimate (100). Add `hera_render`,
`hera_block`, `hera_post` to `tests/target_budget.py` after the first chip build.

## 5. The model and its numbers

`tools/hera_model.py` writes `eng_hera_tables.h`; its header says where each number comes from. Roland's published
specifications give the panel's ranges: LFO RATE 0.1 .. 30 Hz (HERA uses the track's LFO, 0.05 .. 40 Hz), DELAY 0 .. 3 s,
KYBD 0 .. 100 %, the HPF's four positions, the chorus's OFF / I / II (ATTACK 1.5 ms .. 3 s, DECAY and RELEASE 1.5 ms .. 12 s:
the measured envelope runs longer, to 3.46 s and about 37 s to -60 dB). The rest are estimates: ENV's and LFO's depths, the
VCA's range; the HPF's corners, the chorus's centre, depths and rates, the PWM's span and the voices' spread are the figures of
kayrock's KR-106 model. The DCO's shape, its levels, its fall up the keyboard, PWM 0's width, FREQ's law, the resonance and
the envelope are measured from Cherry Audio's DCO-106 (above): a real Juno-106's replace them.

**To calibrate against a real Juno-106**: measure the cutoff at several FREQ positions (RES high enough to sing, KYBD 0),
where RES starts to sing at a low, middle and high cutoff, the envelope's times at a few slider positions, the HPF's response
at each position, the chorus (its delay's swing and rate: a click through it, left and right), the PWM's width at its ends;
change the constants at the top of `tools/hera_model.py`; run it; run `tests/hera_test.c` and move the numbers it checks against.

## 6. UI and stored values

**UI** (`duo_app.c`, `ui_panel.c`): nine pages, laid out as the Pro-One's panel (v0.6.0): a strip of the panel's sections
on top (CTRL, A, B, MIX, FILT, F.ENV, A.ENV, MOD, FX; the page's lit), the page one ruled box with its name in the top rule
(`da_dbox`), four knobs with their scale printed round them as ticks (an octave's positions as the panel's 0 .. 3), each name
and value under it, the cursor a red ring round the cap (a rocker's or a slide's: a red frame), a grey rule with a name
between the knobs and what is under them (`da_srule`), switches as the panel's white rockers (`da_rocker`). Text stays the
palette's grey (red cues are shapes). (v0.6.1, the mockup's spacing) the knobs larger and lower (`DA_KY`, `DA_KR`), their
values in the small grey type (`DA_KV`); the graphs taller, one geometry for the box, the curves, the playhead and the
cutoff's text (`DA_GT`, `DA_GH`, `DA_GY0`, `DA_GA`). MOD: three knobs (F.ENV, OSC B and LFO AMT), the routing's slides, and
under them an LFO section with the LFO's three waves (the same `DP_LFOW` switches as CTRL's, places 9-11) and RATE as a small
knob (still KNOB 4); SELECT reaches RATE last (v0.6.2, `DA_MOD_ORDER`: the knobs, the routing, the waves, RATE). Each page's controls are a table of
`pnlf_t` (label, kind `FK_BYTE` / `FK_PAR` / `FK_SW` / `FK_SW3` / ..., the patch byte or parameter, icon). KNOB 1..4 edit the page's
knobs; SELECT moves a cursor over every control including the switches; ALGORITHM changes the control under it. The drawing
is the Pro-One's panel (`da_dbox`, `da_dknob_col`, `da_dsw`, `da_graph`); `da_scene` composes a page. The FILT page's graph is
`DUO_GRAPH` (17 resonance rows x 73 columns of dB x 8) shifted to the cutoff, the CUTOFF knob's frequency written over its
dotted line (v0.5.4, `da_cut_text`: at the keyboard's C, before the envelope); the F.ENV / A.ENV CONTOUR is the CEM 3310
model's envelope (`da_contour`: the curves `DUO_ENVSA` / `DUO_ENVSD`, each segment as wide as its time on a log scale,
`DUO_ENVW[segment]`, and the times as text, `DUO_ENVMS4[segment]`, each segment its own law since v0.8.1; all generated by `tools/duo_filter.py` with the envelope's own law). A red
playhead (v0.5.3, `da_env_pos`) follows the instrument's newest sounding voice along it: its stage and level read back to a
time on the drawn segment through the same curves, a dot at its level; in the SUSTAIN hold while the key is down. It is in
the page's signature at most every 33 ms, so a sounding envelope redraws the page about 30 times a second. GLO > MIDI CC maps 60 controls to CCs (`DA_CTL`;
the settings live in `favorites.factory` rows 7..9 with DUO's own tag: MIDI IN, CHANNEL, the CCs, PITCH BEND, the FX
settings, and CLOCK at `DA_CFG_CLK`, byte 77, which settings from before v0.2.0 hold as 0: LFO).

**The clock** is the Pro-One's: CLOCK LFO (the default) makes a 1/16 step one cycle of track 1's LFO. `seq.c`
`lfo_clk_block` turns RATE into the cycle in samples (`lfo_clk_step`) and the LFO's phase step for exactly that cycle
(`lfo_clk_inc`, as LFO SYNC's), so the steps and the LFO's edges never drift apart; `fx.c` `beat_samples` returns four
cycles, so everything timed in note values follows. Track 1's LFO runs free (no TRIG NOTE restart, SYNC ignored). When RATE
moves, positions under way are rescaled to keep their place in the cycle; the arp's first note plays at once and the next
falls on the next edge (its leftover samples are kept from step to step); PLAY restarts the LFO with step 0. TEMPO, in
this mode, is LFO RATE (the factory arpeggios D9 and D10 set RATE 96: 7.82 Hz, 117 BPM). (v0.3.0 stored values: SLOT stays 10 for OWN, so D11 and D12 are SLOT 11 and 12 (`duo_slot_of`, `duo_fac`);
the ARP MODE OCTAVE is a new last value; SEQ > SETUP's KEYS and TRANSPOSE are settings bytes 78 and 79, 0 in older settings:
TRANSPOSE and LATCH; pattern B is steps 17..32, which the autosave already kept.) CLOCK MIDI is Felucca's external
clock (`G_CLOCK` 1), taking the clock from the inputs MIDI IN takes (`fm_src_ok`). v0.2.0 changed TEMPO's CC 77 from BPM
to LFO RATE (and nothing under CLOCK MIDI). **CLOCK INT** (v0.5.0, settings byte 77 = 2, appended: 0 LFO and 1 MIDI keep
their meaning) is Felucca's internal clock (`G_CLOCK` 0, `lfo_clk_on` 0): a fixed tempo, `G_BPM` (40..240, kept with the
music as before), which TEMPO and its CC set; the LFO runs free. **CLK OUT** (settings byte 80, `DA_CFG_CLKOUT`: 1 OFF,
else ON, so older settings read ON): `seq.c` `clk_out_block` sends MIDI clock on USB (`midi_out_event`, a CIN F packet)
with CLOCK LFO or INT, 24 a `beat_samples()`, always (a receiver keeps the tempo while stopped); `seq_start` sends START
and the first clock in its block, `seq_stop` STOP. Never under CLOCK MIDI (no clock back where it came from). The ticks
leave at their block's start (0.7 ms jitter at most); the FM-1's TRS MIDI has no output.

**Four tracks and SONG** (v0.9.0). The FM-1 runs four DUO tracks: Felucca's four parts, each its own DUO sound
(`duo_patch[k]`, the SLOT it plays), voices (MONO: one each; the eight voices are shared), sequence and arpeggiator. The
pages, the knobs, the keys, MIDI IN (`seq.c midi_track`: the selected track on every channel the GLO setting takes),
PRESETS and SAVE work on the selected track (`song.sel`, `TSEL`). HOME held (`da_hm`): after 250 ms the TRACKS overlay
(`da_tracks_draw`); the keys are a layer meanwhile (`kb_mask` = HOME's bit: `seq.c keyboard_block` sounds none of them,
`fm1_input_note_edges` hands them to `da_home_keys`): the lowest four white keys, F G A B, select track 1..4
(`da_trk_select`), the next four, C D E F, mute or unmute that track's sequence (`duo_mute`: `seq_steps` gives it
`chain_silent`; the keys still play a muted track, and `P_MUTE` is no longer set: before v0.9.0 `da_init` reset tracks
2..4 to D1 and muted them at every power-on). A tap of HOME still goes HOME, as it is let go. (v0.9.1) The layer is four groups of the 16 white keys
(`da_home_keys`): F G A B select, C D E F mute, G A B C solo (`duo_solo`: any soloed, the others' sequences are silent,
`duo_silenced`), D E F G ask for the selected track's pattern A..D live (`da_live_pattern`: from the pattern's next start,
at once when stopped; during a song it turns MODE to PATTERN, each track going on with the pattern it plays and a "-" one
muted). The overlay shows each track's four patterns (playing filled, asked for outlined) and its M and S. The solos are
kept in the chain record's rsv[1] bits 4..7 (0 before v0.9.1). The foot shows the track
as a badge before the sound (red: its sequence muted); a name too long for the room left by the badge (D12 OCTAVE BASS)
is drawn a size smaller. Each track's 64 steps are four patterns of 16, A..D (`song_chain.c` `duo_pat[k]` asked for,
`duo_pat_play[k]` playing; v0.4..v0.8: track 1 alone, A and B in steps 1..32, so an older autosave's track 1 plays as
before and its C and D hold whatever steps 33..64 held). The SEQ pop-up edits the selected track's (its title "T2 C");
EDIT goes STEPS, SETUP, SONG. SETUP > PATTERN turns A..D. The keyboard's transposition (`duo_trn[k]`) moves the track it
is played on. **SONG** (`da_sq` 3, `da_song_dialog`): MODE (PATTERN / SONG, ALGORITHM), then the sections, each a pattern
per track (KNOB 1..4: A B C D, "-" silent) and its repeats (ALGORITHM x1..x16; left past x1 ends the song before that
line), and an END line where ALGORITHM right adds a section (a copy of the last). With MODE SONG and a section, PLAY
plays them in turn and starts again after the last (`duo_seq_step`): a section lasts its repeats of its first playing
track's pattern; on that track's last step of the last repeat the next section's patterns are asked for, and each track
takes its own as its pattern starts again, so tracks of one LENGTH change on the same step. The page marks the section
playing and its repeats left. **Stored:** the sections are Felucca's song chain (`chain_config`, saved with every session
and the autosave), a row's `slot[k]` read as track k's pattern (0..3, 4 "-") instead of a PROJECT slot (Felucca's chain
never runs in DUO: nothing arms it); MODE, the mutes and each track's pattern are the chain record's three reserved bytes
(`da_song_store` / `da_song_restore`: rsv[0] 0x80 | SONG, rsv[1] mutes, rsv[2] 2 bits a track), 0 in sessions from before
v0.9.0: PATTERN, nothing muted, A. (v0.9.2) The USB editor works on the device's selected track: its T1..T4 buttons select it there (ED_TRACK with a
track: in DUO `da_trk_select`), and when HOME + a key selects another on the device the editor follows (the DUO_GET push
of the new track's patch). Its steps are the track's 64 (patterns A..D); a sequence file holds four patterns (version 2;
a version 1 file, A and B, still opens into A and B); MIDI files take or give A, B, C, D, A then B, or all four.
`editor.c ed_steps`: in DUO the editor reads, writes and watches a track's own steps by number; before, its replies and
pushes went through `seq_steps`, the pattern playing (offset while B, C or D played, or empty while muted), and the
write of step i came back as another step. Load: a
host timing of `mix_block` puts four mono DUO tracks at about 1.6x one POLY track with effects (about 45-50 % average,
75 % peak on an FM-1 on V16 at 320 MHz, from the 29 % / 46 % measured there with one); four POLY tracks would not fit.

**Stored values.** A user preset (SAVE) and the autosaved session keep the track's parameters and DUO's patch (in the place
Felucca keeps an FM6 patch), and the presets the tempo, octave and FX settings (`UP_*_AT` in `upreset.c`). (v0.7.0) The USB
editor reaches all of it: the patch with DUO_GET / DUO_PUT / DUO_LIST (cmds 82-84, `firmware/src/editor_duo.c`), the track
parameters and steps with Felucca's commands (`web/EDITOR_PROTOCOL.md` "DUO patches"). The page is `web/duo_editor.js`, in DUO
Editor (`web/duo_editor.html`, Web MIDI) and in the emulator page's "Sound and sequence editor" (`felucca_web.c` `web_sysex`:
the editor without USB); `build_pages.py` also writes the one-file `extras/emulator/DUO_Editor.html`. (v0.7.1) The editor also exports the patterns
as MIDI files and imports MIDI files into them, in the page (EDITOR_PROTOCOL.md "DUO patches", MIDI files).

## 7. Tests

`tests/run_tests.sh` after `./build.sh`, with the toolchain variables set. It takes 20 to 30 minutes; run it in the background
and read the log. The parts that matter most for DUO:

| Test | What it guards |
| --- | --- |
| `duo_test.c` | every factory sound plays and stops, band-limited sync, pulse width, LO FREQ, stress with random patches; the v0.4.0 oscillators (SAW + PULSE a blend, PULSE W silent at the ends, FREQ +-1 octave, LFO AMT without a wheel, an old patch converted) |
| `duo_cem_test.c` | the chip models against the datasheets and the manual: cutoff law, resonance onset, tracking, envelope times, 2nd harmonic, the resonance's passband loss |
| `duo_app_test.c` | every knob and switch of every page, the page buttons, PRESETS, the factory sounds' arpeggiator |
| `duo_seq_test.c` | the SEQ pop-up: every knob of the step editor, step entry, the pattern played as written (rests, a tie, accents, a ratchet), ACCENT on DUO (louder, brighter), KEYS TRANSPOSE (LATCH, HOLD, STOP, PLAY), PATTERN A / B (at the pattern's end), ARP OCTAVE, SETUP; its screens |
| `duo_clock_test.c` | CLOCK: LFO (the arp and the sequencer on the LFO's edges, through RATE changes; TEMPO and its CC turn RATE), INT (a fixed BPM, TEMPO and its CC), MIDI (the clock from the right inputs, its tempo, the stop), the settings kept; CLK OUT (24 clocks a beat at the LFO's and INT's tempo, START, STOP, none under MIDI or OFF) |
| `app_test.c` | the splash, SAVE (an edited sound too), power-on, HOME, GLO and every control's CC, the buttons, the FX pop-ups, the battery |
| `fx_test.c` | the effects: reverb, delay and chorus types, the DRIVE's SOFT, TUBE and DIST (DIST: as loud as SOFT, a symmetric clip, its gain rising with frequency and closed by the op-amp's bandwidth, its FILTER), bypass at 0 |
| `ui_test.c`, `ui_render.c` | Felucca's whole UI, DUO's panel pages in it; every screen in every palette |
| `regress.c` + `golden.txt`, `cpu_baseline.txt`, `target_budget.*` | render hashes of every engine and preset; level, DC, voices; CPU, and the **static loop-instruction count** of the render functions in the chip's disassembly |
| the rest | storage, projects, MIDI, USB, update loader, other engines (Felucca's) |

`tests/hostsim.c` renders any engine and preset to a WAV (`build/host/hostsim ENGINE PRESET MONO OUT.wav`; `DUO=idx:value,...`
sets DUO patch bytes; its header lists the rest) and is the quickest way to listen to a change. For sound work, write the
measurement first (a test with the number to hit), then the code.

Known failures that are not DUO's: 76 golden hashes of Felucca's other engines differ (the shared engines folder is a newer
copy than the one FMini-1 pinned); a few sections inherited from FMini-1 failed before DUO too (CLAUDE.md lists them). DUO's
render functions are not yet in `tests/target_budget.txt`: add them (`duo_render`, `duo_block` in `tests/target_budget.py`
FUNCS, then `BUDGET_UPDATE=1`) after the first build with the chip's toolchain.

## 8. Emulator, installer, release

- The browser emulator: `web/emu/felucca_web.c` compiles the firmware's sources against a simulated FM-1;
  `web/emu/build_wasi.sh` (wasi-sdk 25, no Emscripten) writes `docs/emu/`. `extras/build_pages.py` turns that into the
  one-file Chrome page `extras/emulator/DUO.html`.
- `web/make_installer.py build/felucca.fwsc OUT.html VERSION` makes the install page (`web/installer.html` with the package
  and the splash embedded).
- `.github/workflows/installer.yml` builds the firmware on GitHub and publishes the install page and the emulator to GitHub
  Pages. It runs only by hand (Actions tab), once Pages is set up (Settings > Pages: Source = GitHub Actions).
- `.github/workflows/tests.yml` builds the firmware on GitHub and runs the whole suite there, with the steps a sandbox
  without the chip's toolchain cannot run (the update loader, M-UPGRADE, the render loops' cost on the chip, the installer
  CLI). By hand (Actions tab); the run's summary lists the failed sections, the artifact `duo-tests` keeps the log and the
  build. `tests/run_tests.sh` names each failed section (`!!! FAILED: ...`) and lists them at the end.
- **Release checklist:** bump `DUO_VERSION` in `duo_app.c`; build; run the tests; regenerate `docs/emu` and the extras;
  refresh the screen pictures if screens changed; commit; push `main`. Unless the owner says otherwise, nothing has been
  tested on a real FM-1: say so.
- Installing is at the owner's risk; recovery of an FM-1 that no longer starts needs FM-1-transporter (BUILDING.md).

## 9. Gotchas collected

- `build/` is not checked in; `build/gen` appears after `./build.sh`. A host test fails to compile without it.
- `tests/run_tests.sh` compiles with `-w`: warnings are hidden. Compile a test with `-Wall` now and then.
- A failing test that prints nothing is a `return 1` with no message: run the binary alone and look at the last line.
- The firmware is integer-only by design; the wasm build adds `-ffp-contract=off` so the emulator matches the host renders.
- The editor's reply buffer (`ed_out` in `editor.c`, 1408 bytes) cuts a longer reply silently; a command whose reply can
  grow needs a check in `tests/editor_test.c` (`names_complete` is the pattern).
- `voice.c` adds work to every engine's `vmod_t` before `e->render`. A host behaviour that reaches the cutoff, pitch or
  shape reaches DUO too: check `tests/duo_cem_test.c` and the DUO goldens.
- (v0.8.8) DRIVE > DIST (`fx.c track_rat`, `song.g[G_INFO] == 2`): the classic black op-amp distortion pedal's circuit
  in place of the orange one's (v0.3.3, `track_ds1`). The LM308 stage is solved implicitly each sample against its
  feedback (Rd over the 560R and 47R legs, their capacitors charged from the inverting input), with its gain-bandwidth
  (~316 kHz), slew rate and rails; then C7 (4.7 uF into 1k, ~34 Hz: v0.8.10, without it the rails' lopsided swing reached
  the diodes off centre, a DC of ~-18 dBFS on a driven bass), the 1N914 pair, the FILTER low pass (TONE: 0 dark, 127 bright, the pot turned
  back), OUTPUT. The stored values keep their meaning (GAIN, TONE, OUTPUT, the type number): a sound saved with DIST
  plays the new circuit. No factory sound uses DIST (the DUO goldens did not change). `tests/target_budget.py` lists
  `track_rat` with no budget line yet: the Tests workflow's chip build gives its cost.
- (v0.9.10) **The EQ's red dots.** `duo_app.c da_eq_dot_x` puts each frequency (LOW CUT, FREQ 1, HIGH CUT, FREQ 2) on
  the graph's log axis (`da_log2f_q16`, 20 Hz .. 20 kHz in 200 px), on the curve there; the selected row's dots ringed in
  white; a cut set to OFF has none. Drawing only: nothing stored changes.
- (v0.9.9) **MIXER and master EQ.** The mix record `fx.c duo_mix` (the mixer's MUTE and SOLO, bits 0..3, and the EQ's
  eight knob values), kept with the session and projects in the tail of track 1's patch area (`project.c
  proj_duo_mix_put / _get`: a mark 0x5D, then the record; every byte of that area must be 0..127, `proj_pack`; a
  project without the mark is flat, nothing muted or soloed) and hashed by the autosave. **MUTE / SOLO** silence the
  track's sound, keys included, sends too: its LEVEL in the mix times `duo_mxg` (Q12), moved 512 a block (~6 ms) by
  `duo_mx_step` in the part's own `mix_part` (either core). The TRACKS overlay's mute stays the sequence's. **LEVEL, PAN**
  are the track's (`ui.c param_kept` already kept them over a sound's load; the editor's sound files no longer carry
  LEVEL, and a LEVEL in an older file is not applied). **EQ** (`master_eq`, `duo_eq_update`): LOW CUT (12 dB/oct, OFF
  then 20..500 Hz), BAND 1 and 2 (peaking, 30 Hz..16 kHz, +-15 dB, Q 0.5..8), HIGH CUT (12 dB/oct, 1..20 kHz then OFF):
  RBJ biquads, direct form I, Q28 coefficients, 64-bit sums, the output state 8 bits finer than a sample and each
  rounding's remainder carried (a cut's poles near 1 built a sample's rounding into a drift: the first try measured 6 dB
  off at 40 Hz and never fell silent). Coefficients in the main loop with integers only (CORDIC sine and cosine,
  `exp2_neg`, `eq_div`: the chip has no signed 64-bit division), into the set the ISR is not reading, then published. It
  runs after the effects, before the scope, MASTER, the limiter and USB; a band at 0 dB or a cut OFF is not run (a flat
  EQ costs nothing). UI (`duo_app.c`): the MIXER, a second HOME on CTRL (`da_mx`: K1..K4 tracks 1..4 on the row SELECT
  picks: LEVEL, PAN, MUTE, SOLO; meters from `t->peak`); the EQ, FX after DRIVE's pop-up (`da_eq`: two rows of four,
  SELECT the row, the response drawn from the coefficients in play). Not yet in the editor (no protocol for them).
  `tests/fx_cases.h eq_cases` (each band against the RBJ formulas, within 0.07 dB; bypass; the extremes; the cost),
  `tests/duo_tracks_test.c` 7. `master_eq` is in `tests/target_budget.py` (no budget line yet: the chip build's count).
- (v0.9.8) **PROJECTS** on the FM-1: EDIT in the SAVE dialog opens them (`duo_app.c da_pj_*`, `da_sv` 2): the four project
  slots of the flash (`project.c`, P1..P4, Felucca's), each the whole music (the four tracks' sounds, every pattern, the
  sequencer settings, the SONG and DUO's bytes of it, the effects). PRESETS picks the slot, SELECT / ALGORITHM name it (12
  letters), SAVE writes (stopped: `project_save_as`, after `da_song_store`), EDIT twice loads (`project_load`, then
  `da_song_restore`; the first press asks), a page button closes. `tests/duo_tracks_test.c` 5b.
  **Back up / Restore everything** in the editor (DEVICE): Felucca's archive (`web/fm1backup.js`, `editor_backup.c`): the
  music now, the settings, P1..P4, the saved sounds (U01..U32 and their DUO patches), as one JSON file, checked byte by byte
  before anything is written. `web/emu/build_wasi.sh` puts a classic copy of `fm1backup.js` before `duo_editor.js` (the
  editor stays one classic script: `root.FM1Backup`). DUO's song bytes are stored before a backup's capture and restored
  after its live music (`editor_backup.c`). `fm1backup.js` no longer erases a sample slot empty in the file and on the
  device (DUO has none; the emulator refused the erase). `web/test_duo_editor.mjs` (a round trip: a step, a saved sound, the
  projects; a damaged file refused).
- (v0.9.7) **Copy and paste a pattern**, in the TRACKS overlay (`duo_app.c da_copy_paste`, `da_paste_undo`): HOME held, SAVE
  copies the selected track's pattern (its 16 `step_t`: notes, ties, rests, accents, slides, ratchets, velocities; not LENGTH,
  GATE or SWING, the track's), the keys pick the track and pattern, SAVE pastes (again: again, anywhere), REC takes the last
  paste back (one level). SAVE lights while a pattern is copied; the overlay's last line says what happened. HOME let go
  forgets the copy. The editor: SEQUENCER > COPY PATTERN, the pattern shown to any track's pattern (`copyPattern`, asks before
  replacing steps). `tests/duo_tracks_test.c` 3b.
- (v0.9.6) The TRACKS overlay (HOME held) lights its keys (`duo_app.c da_leds`): only its 16 white keys, the rest dark;
  the selected track's key (F..B) flashes (~2 Hz: lit, then the glow), the other track keys and the MUTE, SOLO and PATTERN
  keys glow; a track muted or soloed, its key lit; PATTERN, the selected track's playing pattern lit, the one asked for
  breathing. `tests/duo_tracks_test.c` (with the FM-1's LED places: the host's key map is a stub).
- (v0.9.5) **DRIVE per track:** its TYPE, TONE and OUTPUT are bytes of the sound (`eng_duo.c` `DP_DTYPE`, `DP_DTONE`, `DP_DOUT`,
  bytes 25..27, patch format 5), each track its own; `fx.c track_dist` / `track_rat` read them through `drv_p` (the patch the ISR
  plays). The DRIVE pop-up writes them (`ui_panel.c`: FK_NAME FN_DRV, FK_BYTE), the editor shows them (EFFECTS: DRV TYPE, DRV
  TONE, DRV OUT), and they travel with saved sounds, sound files and the autosave. **Stored values:** a patch of format 4 (every
  sound before v0.9.5) takes the shared `G_INFO`, `G_DRLVL`, `G_MIDI` it played with (`duo_migrate`); a saved sound restores
  them first (`upreset.c`: its FX settings now before its patch), a session before its patches (`project.c`); a sound file
  opened in the editor takes the device's. The factory sounds are SOFT, TONE 64, OUTPUT 64 (the defaults: the DUO goldens did
  not change). `G_INFO`, `G_DRLVL` and `G_MIDI` are still saved but no longer heard.
  **GATED's KEY** (`G_SYNC` in DUO, its placeholder until now: sessions of before hold 0, ALL): what opens the gate. ALL, the
  reverb send (every track's REVERB, as v0.9.3); TRACK 1..4, that track's own sound after its DRIVE and LEVEL, whatever its
  REVERB (a sidechain: `mix_part` hands it to `gate_key_take`, `rev_gate` reads and clears it). The REVERB pop-up's fifth
  control: SELECT reaches it while TYPE is GATED (`duo_app.c da_fx_n`), drawn under the knobs. `tests/fx_cases.h`
  (`gated_key_cases`, the DRIVE per track), `tests/app_test.c`, `web/test_duo_editor.mjs`.
- (v0.9.3, v0.9.4) REVERB > TYPE GATED (`G_RTYPE` 5, `fx.c rev_gate`): PLATE (`pl.gated`, its DECAY 56 + SIZE * 3 / 8: RT60 ~1.5 .. 3.5 s)
  behind a noise gate keyed by the reverb send. The reference was the owner's: a snare patched on DUO through a DAW's plate into
  a gate (threshold -14.5 dB, attack 3 ms, release 605 ms): the plate as it is for ~0.45 s, then a fade of ~15 dB a 100 ms.
  DUO's PLATE at SIZE 80 matched that plate's decay (within 1 dB at -20, -30, -40 dB); GATED at SIZE 100 matches the gated one
  (-20 dB at 520 ms in both, -40 at 610 / 620, -50 at 650 / 680), fed the same dry snare. The key is the send's peak through
  a ~6 ms envelope against its own ~0.37 s peak: the gate opens (3 ms) while the key is within 18 dB of that peak and above
  about -52 dB, holds 50 ms * 2^(SIZE / 36) (50 .. 580 ms), then its gain falls exponentially, 60 dB in 0.9 of the hold
  (45 .. 520 ms: snapped at 0, a long smooth fade near 100). The gain rounds towards zero (a quiet tail ends in silence).
  TONE is PLATE's damping (v0.9.3 had HALL behind the gate and a 6 ms cut). `tests/fx_cases.h gated_cases`. **Stored value:** `G_RTYPE` 5 was clamped to CLOUD (an FMini-1
  project saved while it had SHIMMER); it is now GATED. DUO itself never stored a 5. `rev_gate` is not in
  `tests/target_budget.py` (it runs only with GATED, out of line from `rev_plate`).
- (v0.8.7) GLO > USB AUDIO (`da_usb_fixed`): Felucca's MENU > USB LEVEL, which DUO had no row for. MASTER: USB audio
  follows the MASTER knob, as the speaker does. FIXED: USB takes the full level and the knob sets only the speaker and the
  headphones (`fx.c usb_fixed_dac`), to record or mix on a computer with the FM-1 turned down. It sets `ui_prefs`'
  `PREF_USB_FIXED` (which `ui_input` copies to `fx_usb_fixed` every frame) and is kept in DUO's settings bytes,
  `DA_CFG_USB` (a new byte: 0, its value in settings saved before v0.8.7, is MASTER, as before). GLO's rows are 18 px apart.
- (v0.8.2) GLO > SYSTEM (`da_sys_page`): the flash header DUO boots through, read once at power-on (`da_sys_boot`,
  `da_head_read`: the JLFS head's scrambled entries, uboot.boot's CRC-32 against V15's and V16's, isd_config's
  `SYS_CLK`), the CPU clock measured before any interrupt (`hal/fm1_time.h` `fm1_cpu_mhz_measure`, called from main.c: 2048 x 256 dependent additions timed
  on TIMER4; it reads the clock if an addition takes a cycle, which a V15 FM-1 at 360 MHz confirms), and the audio's
  load (`song.cpu_q8`), peak (`felucca_dbg.max_us`), late halves and shed voices since power-on or ALGORITHM. In the
  emulator it says EMULATOR. (v0.8.3) Under UNREAD a line tells why, for a report: `ID` and the flash's JEDEC id (DUO
  stores on any 1 MiB SPI NOR from v0.8.4, `fl_id_ok`; before it only on Puya's 856014), then F no flash, R a read failed, C an entry's CRC did not match, N no
  uboot.boot entry, O its offset outside the head, and the directory entry (hex) it stopped at. The first FM-1 on V16
  said UNREAD with v0.8.2. BUILDING.md, "An FM-1 on official V16", has what V16 changes.
- The battery icon has never been calibrated on a device: its levels are the stock ADC thresholds 531 / 561 / 591
  (`ui_draw.c`), red is the stock "empty" (`DA_BATT_LOW`), and "charging" is only USB power. Read `batt_raw` on the console
  at known charge levels and move the constants.
- The sandbox of a Claude session is reclaimed after a while: keep scratch work in the session's scratchpad and commit what
  matters.
