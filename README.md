# HARMONIX-32 — Kawai K5000-Style 32-Harmonic Additive Synth for M-VAVE FM-1

**HARMONIX-32** is a true **32-harmonic additive synthesizer** for the **M-VAVE FM-1** (JieLi AC791N / WL82), inspired by the legendary **Kawai K5000** — sculpting all 32 individual harmonic partials in real time with a live 32-bar animated spectrum analyzer, spectral formant filtering, harmonic comb ripples, real-time inharmonic stretch, and cathedral shimmer reverb.

## Screenshots

| Home & Live 32-Harmonic Prism | Spectrum Morph (`GLASS > BELL`) | Spectral Formant Filter | Save User Patch (`U00..U63`) |
| :---: | :---: | :---: | :---: |
| ![Home](docs/img/screen-home.png) | ![Spec](docs/img/screen-spec.png) | ![Formant](docs/img/screen-fmt.png) | ![Save](docs/img/screen-save.png) |

## Features

- **32-Harmonic Additive Engine (`dsp/hx_dsp.c`)**:
  - **12 Base 32-Harmonic Spectra**: `ORGAN`, `SAW`, `SQUARE`, `BELL`, `CHOIR`, `BRASS`, `CELLO`, `GLASS`, `PIPE`, `MARIMB`, `PRIME`, `FRACTL` — with continuous **Spectrum A ↔ Spectrum B Morph** (`MORPH`) modulated by LFO and polyphonic aftertouch.
  - **Direct Spectral Sculpting**: **Odd / Even Harmonic Balance (`-50..+50`)**, **Spectral Tilt** (brightness slope across H1–H32), **Spectral Comb** (carves moving harmonic ripples directly out of the 32 bars), and a **Kawai K5000-style Spectral Formant Filter** (`FREQ`, `RES`, `MIX`, `LFO`).
  - **Real-Time Inharmonic Stretch (`STRETCH`)**: Adds 4 live frequency-stretched inharmonic bell/stiffness partials per voice, morphing warm organs into shimmering glass celestas, singing bowls, and tubular bells.
  - **Dual Envelopes + Stereo Lushness**: Independent **Amp ADSR** and **Harmonic Brilliance ADSR**, detuned stereo harmonic layer, **3-Phase Stereo Chorus** (`OFF` / `SILK` / `ENSEM`), **Stereo Ping-Pong Delay**, and **Cathedral Octave Shimmer Reverb**.
- **104 Preset Slots**: **40 Factory ROM Presets (`P00–P39`)** + **64 Saveable User Slots (`U00–U63`)** in flash.

## Controls

| Control | Function |
| --- | --- |
| **PRESET** encoder | Browse all 104 slots (`P00..P39` Factory + `U00..U63` User) |
| **SEQ** button | Instant Bank Toggle: `PRESET (P00..P39)` ↔ `USER (U00..U63)` |
| **ALGO** encoder | Directly switch **Spectrum A** (`ORGAN` .. `FRACTL`) from any screen |
| **ARP** button | A/B Compare (`ORIG` ↔ `EDIT`) |
| **HOME** (Sapphire) | Live 32-Bar Harmonic Analyzer + `K1 Morph`, `K2 Formant`, `K3 Stretch`, `K4 Reverb` |
| **EDIT** (Cyan) | Toggle `SPEC 1/2` (Spec A/B, Morph, Odd/Even) ↔ `SPEC 2/2` (Tilt, Comb, Stretch, Detune) |
| **SEL** (Violet) | Spectral Formant Filter (`Freq`, `Res`, `Mix`, `LFO`) |
| **ENV** (Gold) | Toggle `AMP ENV` (ADSR) ↔ `HRM ENV` (Harmonic Attack/Decay/Sustain/Depth) |
| **FX** (Emerald) | Toggle `FX 1/2` (Chorus, Reverb, Size, Shimmer) ↔ `FX 2/2` (Delay Mix/Time, Voice, Spread) |
| **LFO** / **GLO** | Mod/Vibrato/Glide and MIDI/Global settings |
| **PLAY** | Built-in shimmering K5000 audition demo |
| **SAVE** | 2-step Save to User Bank (`U00..U63`) |

## Flashing & Safety

> Always back up your FM-1 flash first with **M-Flasher**. Hold **REC** while powering on to enter USB download/recovery mode, then flash `harmonix32-1.0.0.fwsc` (BLE + USB) or `harmonix32-usb-1.0.0.fwsc` (USB-only).

## License

MPL-2.0
