# starlight — Parameter Map & Data Schema

## Creative-to-Technical Mapping

| Creative Concept | Technical Parameter | Host ID | Range / Default | Notes |
|---|---|---|---|---|
| Collision | Global Reroll | action | — | Advances deterministic `globalSeed` unless Seed Locked |
| Source Collision | Per-Lane Reroll | action | — | Advances `laneSeedOffset` unless lane Frozen |
| Freeze | Lock (Seed / Lane / Step) | state | bool / `false` | Independent lock scopes |
| Gravity | Pool-Weighted Selection Weight | spatial | `0.05–1.0` | Derived deterministically from distance to canvas center; applies ONLY in `Pool-Weighted` mode |
| Relay Mode | Exclusive Arbiter Enable | `relay_enabled` | bool / `true` | Max 1 lane per step when enabled |
| Routing Mode | Arbiter Selection Mode | `routing_mode` | `0..2` / `Pool-Weighted` | Round-Robin, Seeded Random, Pool-Weighted |
| Relay Rate | Extended Musical Division | `relay_rate` | 22 divisions / `1/8` | Straight, Triplet, Dotted (rational beat math) |
| Anti-Repeat | Avoid Immediate Lane Repeat | `anti_repeat` | bool / `true` | Single-pass bounded exclusion when `eligible > 1` |
| Fusion / Fade | Transition Policy & Crossfade | `transition_policy`, `crossfade_ms` | Choke / Micro-XFade (`3–10 ms`, default `6 ms`) | Choke = 0 overlap; Micro-XFade = bounded 2-voice transition |
| Gate Length | Slice Playback Gate | `gate_length` | `1–100%` / `85%` | Independent of Slice Length and Relay Rate |
| Swing | Odd-Step Delay | `swing` | `0–100%` / `0%` | Straight subdivisions (`1/2`..`1/64`) only |
| Chaos | Deterministic Slice Jump Intensity | `chaos` | `0–100%` / `35%` | Probability of deterministic slice-index jump per step |
| Target Key | Melodic Pitch Reference | `target_key` | `C..B` / `C` | Transposes `Melodic` pool only; never affects `Drum` pool |
| Surface Texture | Texture Stereo Drift | per-lane | `0–100%` / `0%` | Active on `Texture` pool lanes |
| Source Gain / Pan / Cutoff | Lane DSP Controls | per-lane | `-24..+6 dB`, `-1..+1`, `80–20000 Hz` | Independent from Gravity position |

## LFO Modulation Matrix (2 Orbital LFOs, up to 8 Routes each)

- **Primary Creative Destinations**: `Relay Rate` (discrete quantized with hysteresis at step boundaries), `Source Weight`, `Slice Position`, `Gate Length`, `Trigger Prob`.
- **Secondary Audio Destinations**: `Filter Cutoff`, `Lane Gain`, `Lane Pan`, `Pitch (Chromatic)` (opt-in, strictly blocked for `Drum` category).
