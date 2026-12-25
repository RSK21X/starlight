# starlight

**A living playground for sound collage.**

`starlight` is a native Apple Silicon (ARM64) macOS VST3 instrument built with C++17, JUCE 8, and CMake. It combines multi-lane offline loop slicing, key-aware background time-stretch/pitch-shift caching, deterministic randomization, an exclusive Relay playback arbiter, two tempo-synchronized creative LFOs, and the **Sonic Organism** interactive interface.

## V1 Capabilities

- **Native ARM64 VST3** (macOS 14+, Apple Silicon) + Standalone auditioning app.
- **1–8 Active Source Lanes**: Drop local `WAV`, `AIFF`, or `FLAC` files or sample folders directly onto the canvas.
- **Sonic Organism Canvas**:
  - Organic audio-reactive sound objects with real internal waveforms and orbiting slice fragments.
  - **Gravity**: Spatial distance to the central Collision Nucleus controls selection weight in `Pool-Weighted` Relay mode (never alters Gain, Pan, Round-Robin, or Seeded Random).
  - **Collision**: Central nucleus triggers deterministic sequence generation while preserving frozen elements.
  - **Freeze**: Independent lock scopes for Global Seed, Source Lanes, and Sequence Steps.
  - **Orbital LFOs (LFO 1 & LFO 2)**: Drag from an LFO handle onto any Sound Object (`Source Weight`) or the Collision Nucleus (`Relay Rate`), or click to open the compact contextual inspector.
- **Extended Musical Subdivision System**: All 22 Straight (`2 Bars`..`1/64`), Triplet (`1/1T`..`1/64T`), and Dotted (`1/1D`..`1/64D`) divisions represented with rational beat math, plus independent Slice Length, Relay Rate, Gate Length (`1–100%`), Slice Start, and Swing (straight subdivisions only).
- **Exclusive Relay Arbiter**:
  - Enabled by default (toggleable to Polyphonic mode).
  - `Round-Robin`, `Seeded Random`, and `Pool-Weighted` routing modes with bounded `Anti-Repeat`.
  - Strict `Choke/Cut` (0 sample overlap) and bounded `Micro-XFade` (`3–10 ms`, max 1 outgoing + 1 incoming voice).
- **Collage Flow, Variations (A–D), Precision Mode & Export**:
  - Continuous 16-step real-waveform Collage Flow with 4 miniature visual Variation cards (`A`, `B`, `C`, `D`).
  - Expandable linear **Precision Mode** sharing the exact same processor state.
  - Offline 24-bit WAV rendering and slice-event MIDI export (`Note = 36 + Lane * 8 + (Slice % 8)`).

## Building from Source (macOS ARM64)

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target starlight_VST3 starlight_Standalone starlight_tests -j$(sysctl -n hw.ncpu)
ctest --test-dir build --output-on-failure
```

## Installation

Copy the built VST3 bundle to the standard macOS VST3 directory:

```bash
cp -R build/starlight_artefacts/Release/VST3/starlight.vst3 ~/Library/Audio/Plug-Ins/VST3/
```

### Code Signing Notes (macOS Apple Silicon)

Apple Silicon macOS requires valid code signatures (at minimum ad-hoc signing for local use). If a host rejects an unsigned bundle, apply an ad-hoc signature:

```bash
codesign --force --deep --sign - ~/Library/Audio/Plug-Ins/VST3/starlight.vst3
```

For public distribution outside your development machine, sign with an Apple Developer ID certificate and notarize via `notarytool`.

## Known V1 Limitations

- V1 targets **macOS 14+ Apple Silicon ARM64 VST3** only (no AU, CLAP, AAX, Intel, or Windows builds).
- Time-stretch/pitch-shift caching uses an internal lightweight WSOLA + Catmull-Rom cubic resampler (zero external GPL dependencies) rather than commercial formant-preserving engines like élastique or Rubber Band.
- Scale-constrained harmonic pitch modulation is not yet implemented; LFO pitch modulation is explicitly labeled **Chromatic Pitch Mod (Non-Drum)** and is opt-in only.
- DAW drag-and-drop audio export uses a Save dialog in V1 rather than live OS file-promise dragging out of the plugin window.

## Documentation

- [Architecture & Threading Model](docs/ARCHITECTURE.md)
- [Parameters & Creative Mapping](docs/PARAMETERS.md)
