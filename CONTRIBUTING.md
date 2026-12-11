# Contributing to DUO

Bugs and ideas: [issues on LCFInd/DUO](https://github.com/LCFInd/DUO/issues). Please include the DUO version (GLO > ABOUT), what
you did, what you expected and what happened; for the emulator, your browser.

Problems in what DUO inherits may belong upstream: [FMini-1](https://github.com/ruppert/fmini-1) (the app it grew from) and
[Felucca](https://github.com/hugelton/Felucca) (the sound core, MIDI, USB, storage, the update loader).

## Pull requests

Pull requests are welcome, including AI-assisted ones, with the same bar for all:

- keep it small and focused on one thing;
- make sure you understand the change and can explain it;
- test it on a real FM-1;
- run `tests/run_tests.sh` (see [BUILDING.md](BUILDING.md));
- new files carry the GPL-3.0-only SPDX header.

By contributing you agree that your contribution is licensed under GPL-3.0-only.

The ANALOG, LOFI, TRIO, WHEEL and NOISE engines and the code they share (`firmware/engines/`) come from
[Felucca-Engines](https://github.com/hugelton/Felucca-Engines), under the MIT licence: changes to them belong there.
