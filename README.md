# Swell Comp

All-in-one compressor by Swell Audio: VST3 / AU, built with JUCE 8 for macOS (Apple Silicon, macOS 11+).
Six characters, Auto Threshold, Auto Release, Analyze, 56 factory presets.

![Swell Comp](docs/images/swell-comp-100.png)

## Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target SwellComp_VST3 SwellComp_AU
```

`third_party/JUCE` is a symlink to `../../Swell-Balance/third_party/JUCE` (JUCE 8.0.10); point it at a JUCE checkout if Swell-Balance is not next to this folder.
Bundles: `build/SwellComp_artefacts/Release/VST3/Swell Comp.vst3` and `build/SwellComp_artefacts/Release/AU/Swell Comp.component`
(the build also copies them to `~/Library/Audio/Plug-Ins/VST3` and `~/Library/Audio/Plug-Ins/Components`).

IDs: manufacturer `Swel`, plug-in `Scmp`, bundle `fr.swell-audio.comp`. Buses: stereo in/out (mono works) + stereo sidechain.

## Screen

Design space 1040 × 585, zoom 75 / 100 / 125 % (780 × 439, 1040 × 585, 1300 × 731), remembered per machine
(`~/Library/Application Support/Swell-audio/Swell Comp.settings`, never in presets or sessions). Navy charter shared with Balance, Doubler and Spatial (`Source/ui/SwellNavyUi.h`, unchanged copy).

- **Header**: Swell S mark + "Comp", compressor type (Clean, FET, Opto, VCA, Vari-Mu, Custom), preset browser with chevrons, **Analyze**, **A / B** slots, gear (copy A↔B, presets folder, version), zoom.
- **History graph** (centre, scrolling ~8 s): input as a slate fill, lit above the threshold; output as a white line; gain reduction in cyan from the top with its own dB scale (right, "GR dB"); level scale in dBFS on the left. The threshold is a dashed line you drag (Shift = fine, double-click = reset); with Auto Threshold it turns solid cyan and reads "AUTO −19.1 dB" (the applied value). External key drawn amber when used. Status line for EXTERNAL KEY / LOOKAHEAD / DETECTOR LISTEN.
- **Bottom bar**: big Threshold knob (becomes **TARGET GR** with its AUTO pill), Ratio, Attack, Release (AUTO pill), Mix, Output, `•••` (Advanced), power (bypass). Values show in the centre while you hover or drag, with units.
- **Advanced** (`•••`): Knee, Makeup, Drive, Lookahead (latency reported to the host), Stereo Link, sidechain High-Pass / Low-Pass, EXT (external sidechain), LISTEN (detector listen); Custom model: detector Peak/RMS, RMS window, curve Hard/Soft/Progressive/Rising, release law Smooth/Linear/Fast-first/Program, character colour; "Customise <model>" copies the active model into Custom.
- **Analyze**: pick Level / Punch / Glue / Peak Control, play 8–12 s of the part (progress + Cancel), read Threshold / Ratio / Attack / Release, typical and max GR and one sentence, then Preview (level-matched), Apply or Cancel (exact restore, Auto modes included).
- **Presets**: search, categories, "when to use it", input level rule, sidechain flag; Init, Save (never overwrites silently), Folder. User presets live in `~/Library/Audio/Presets/Swell Audio/Swell Comp/` and are never touched by updates.

| 75 % | Analyze | Advanced | Presets |
|---|---|---|---|
| ![](docs/images/swell-comp-75.png) | ![](docs/images/swell-comp-analyze.png) | ![](docs/images/swell-comp-advanced.png) | ![](docs/images/swell-comp-browser.png) |

Captures made by `SwellCompUISnapshot` with your FL Studio vocal takes playing through the SM7B · Energetic Peaks preset.

## The six characters

| Type | Detector | Curve | Release | Use |
|---|---|---|---|---|
| Clean | peak | soft knee | smooth exponential | transparent control |
| FET | peak | hard | fast first, then slower | fast grab, bite, Drive adds odd harmonics |
| Opto | RMS 12 ms | progressive (ratio grows over the knee) | program-dependent memory: short peaks recover fast, long notes slowly | vocals, bass, smooth levelling |
| VCA | peak | hard | linear in dB | punch, drums, buses |
| Vari-Mu | RMS 25 ms | ratio rises with level | smooth | glue, buses, gentle thickening |
| Custom | your choice | your choice | your choice | start from any model, save it in a preset |

Auto Release (independent of Auto Threshold): a single hit recovers fast, a held 808 or long vowel stays steady (the reduction is held over one cycle of the key, so a 30–50 Hz sub does not ripple).
Auto Threshold: moves the threshold at ≤ 2.5 dB/s towards the Target GR, measured only while the part sounds (within 20 dB of its recent peak), frozen in silence; switch it off and the applied value becomes the manual threshold.

## Tests

| Tool | Result |
|---|---|
| `SwellCompTests` (offline, 15 sections) | 75 / 75 passed — `docs/test-report-offline.txt` |
| `SwellCompHostTest` (built VST3 + AU in a JUCE host) | 31 / 31 passed before the licence (`docs/test-report-host.txt`); with the licence and no key on the machine, 29 / 29 (the two audio checks become "output is silent") |
| pluginval, strictness 10, VST3 | SUCCESS — `docs/pluginval-vst3.txt` |
| pluginval, strictness 10, AU | SUCCESS (2 warnings: "Current program is -1" from the AU host side, "Disabling non-main buses failed" because the sidechain bus stays) — `docs/pluginval-au.txt` |
| `auval -v aufx Scmp Swel` | AU VALIDATION SUCCEEDED — `docs/auval.txt` |
| `SwellCompUISnapshot` | 5 captures in `docs/images`, temporary settings removed |

```bash
./build/SwellCompTests_artefacts/Release/SwellCompTests ~/Movies/Montage "<FL Studio>/Audio/Rendered" report.txt
./build/SwellCompHostTest_artefacts/Release/SwellCompHostTest "<Swell Comp.vst3>" "<Swell Comp.component>" host.txt
./build/SwellCompUISnapshot_artefacts/Release/SwellCompUISnapshot docs/images <vocal.wav> [more.wav]
```

Covered: static curve (threshold, ratio, knee), attack / release times at the 63 % point, Opto memory, Vari-Mu rising ratio, silence, held 808 and 35 Hz sub, fast transients with and without lookahead, six characters compared at matched output level, Auto Threshold convergence / speed / level independence / handover, Auto Release isolated hit vs held note, Mix 0 % exact null against the aligned input, latency report (0 / 144 / 240 / 221 / 480 samples), mono, 44.1 / 48 / 96 kHz, zero allocations in the audio callback, session recall and A/B, Analyze proposals per intent and the "Play a louder or longer passage" cases, Preview / Cancel (exact undo) / Apply with Auto modes, factory bank content, identical program loading in AU and VST3, user preset round trip in a temporary folder.

Tests write nothing in your settings or preset folders (temporary folders, removed at the end).

The vocal tests use your FL Studio renders `LEAD VOCAL (consolidated)_17…_22.wav`. The microphone of those takes is not identified, so no preset is labelled "tested on SM7B".

## Factory presets (56)

Vocals 12, Bass & 808 8, Guitar 7, Melody & Keys 14, Drums & Percussion 9, Buses & Mix 6. Each has a sentence on when to use it and the control to touch first.
52 presets use Auto Threshold (they follow your input level); 4 use a fixed threshold. Only **Kick Duck Bass (SC)** needs an external sidechain (route the kick to the sidechain input in FL Studio).
Typical / max GR measured after 12 s on the calibration source (each source also replayed 10 dB lower: all Auto Threshold presets land within 1.5 dB of the same reduction).

| Preset | Level rule | Calibrated on | Typical / max GR | Audition on a real take |
|---|---|---|---|---|
| Rap Upfront | Auto Threshold, target 5.0 dB | your FL vocal takes | 5.9 / 17.0 dB | tested on your takes |
| R&B Intimate | Auto Threshold, target 3.0 dB | vocal stem (track) | 3.2 / 6.2 dB | check |
| Pop Dynamic Vocal | Auto Threshold, target 4.0 dB | vocal stem (track) | 5.1 / 10.1 dB | check |
| Consonant Peaks | fixed threshold −12 dB | your FL vocal takes | 0.0 / 5.4 dB | tested on your takes |
| Irregular Phrases | Auto Threshold, target 6.0 dB | your FL vocal takes | 7.0 / 13.4 dB | tested on your takes |
| Vocal Doubles | Auto Threshold, target 6.0 dB | your FL vocal takes | 6.8 / 18.6 dB | tested on your takes |
| Backing Vocals | Auto Threshold, target 5.0 dB | vocal stem (track) | 5.8 / 10.1 dB | check |
| Harmony Stack | Auto Threshold, target 3.0 dB | vocal stem (track) | 3.7 / 6.6 dB | check |
| Ad-Libs Punch | Auto Threshold, target 6.0 dB | your FL vocal takes | 6.9 / 19.8 dB | tested on your takes |
| Spoken Voice | Auto Threshold, target 5.0 dB | your FL vocal takes | 6.0 / 12.1 dB | tested on your takes |
| SM7B · Close Take | Auto Threshold, target 3.5 dB | your FL vocal takes | 4.0 / 10.1 dB | tested on your takes |
| SM7B · Energetic Peaks | Auto Threshold, target 4.0 dB | your FL vocal takes | 5.0 / 15.9 dB | tested on your takes |
| 808 Long Sub | Auto Threshold, target 3.0 dB | 808 sample | 4.8 / 7.2 dB | yes (sample only) |
| 808 Short Punch | Auto Threshold, target 4.0 dB | 808 sample | 4.5 / 5.4 dB | yes (sample only) |
| Uneven Bass Notes | Auto Threshold, target 6.0 dB | bass stem | 5.9 / 13.3 dB | check |
| DI Bass Even | Auto Threshold, target 4.0 dB | synthetic source | 4.8 / 8.2 dB | yes (synthetic only) |
| Slap Bass Control | Auto Threshold, target 5.0 dB | synthetic source | 5.5 / 11.2 dB | yes (synthetic only) |
| Picked Bass Drive | Auto Threshold, target 4.0 dB | synthetic source | 4.7 / 7.9 dB | yes (synthetic only) |
| Synth Bass Glue | Auto Threshold, target 3.0 dB | synthetic source | 3.0 / 4.7 dB | yes (synthetic only) |
| Kick Duck Bass (SC) | fixed threshold −24 dB, **needs external sidechain (kick)** | bass stem | 8.0 / 14.9 dB | check |
| Acoustic Arpeggio | Auto Threshold, target 3.0 dB | synthetic source | 3.0 / 5.2 dB | yes (synthetic only) |
| Strumming Even | Auto Threshold, target 5.0 dB | synthetic source | 5.4 / 8.5 dB | yes (synthetic only) |
| Funk Clean Snap | Auto Threshold, target 5.0 dB | synthetic source | 5.3 / 8.7 dB | yes (synthetic only) |
| Picked Electric | Auto Threshold, target 3.0 dB | synthetic source | 3.5 / 6.4 dB | yes (synthetic only) |
| Sustained Lead | Auto Threshold, target 7.0 dB | synthetic source | 8.5 / 13.6 dB | yes (synthetic only) |
| Distorted Guitar Tight | Auto Threshold, target 2.0 dB | synthetic source | 2.2 / 5.1 dB | yes (synthetic only) |
| Guitar Bus Glue | Auto Threshold, target 2.0 dB | synthetic source | 2.0 / 3.3 dB | yes (synthetic only) |
| Pad Chord Steady | Auto Threshold, target 3.0 dB | synthetic source | 3.0 / 7.0 dB | yes (synthetic only) |
| Pad Movement Tamer | Auto Threshold, target 2.5 dB | synthetic source | 2.9 / 5.8 dB | yes (synthetic only) |
| Bell Keep the Ting | Auto Threshold, target 4.0 dB | synthetic source | 4.6 / 8.9 dB | yes (synthetic only) |
| Bell Tail Lift | Auto Threshold, target 10.0 dB | synthetic source | 10.9 / 13.0 dB | yes (synthetic only) |
| Pluck Snap | Auto Threshold, target 4.0 dB | synthetic source | 4.4 / 10.8 dB | yes (synthetic only) |
| Pluck Tail Sustain | Auto Threshold, target 8.0 dB | synthetic source | 8.5 / 15.6 dB | yes (synthetic only) |
| Synth Lead Upfront | Auto Threshold, target 4.0 dB | synthetic source | 5.8 / 14.3 dB | yes (synthetic only) |
| Arp Even Steps | Auto Threshold, target 5.0 dB | synthetic source | 5.0 / 11.0 dB | yes (synthetic only) |
| Brass Stab Tamer | fixed threshold −12 dB | synthetic source | 0.0 / 5.0 dB | yes (synthetic only) |
| Brass Pad Swell | Auto Threshold, target 3.0 dB | synthetic source | 3.1 / 4.5 dB | yes (synthetic only) |
| Piano Natural | Auto Threshold, target 2.5 dB | synthetic source | 2.9 / 5.6 dB | yes (synthetic only) |
| Piano Pop Bright | Auto Threshold, target 5.0 dB | synthetic source | 5.6 / 9.9 dB | yes (synthetic only) |
| Rhodes Warm | Auto Threshold, target 3.0 dB | synthetic source | 3.3 / 4.9 dB | yes (synthetic only) |
| Rhodes Bark Control | Auto Threshold, target 4.0 dB | synthetic source | 4.9 / 9.4 dB | yes (synthetic only) |
| Kick Punch | Auto Threshold, target 4.0 dB | kick sample | 4.8 / 11.4 dB | yes (sample only) |
| Snare Crack | Auto Threshold, target 5.0 dB | snare sample | 6.0 / 17.9 dB | yes (sample only) |
| Clap Snap | Auto Threshold, target 4.0 dB | clap sample | 4.9 / 16.7 dB | yes (sample only) |
| Hats Smooth | Auto Threshold, target 3.0 dB | hat sample | 3.1 / 13.4 dB | yes (sample only) |
| Toms Body | Auto Threshold, target 4.0 dB | perc sample | 4.4 / 10.3 dB | yes (sample only) |
| Overheads Glue | Auto Threshold, target 2.0 dB | drum stem | 2.5 / 5.7 dB | check |
| Room Crush | Auto Threshold, target 12.0 dB | drum stem | 12.8 / 27.1 dB | check |
| Drum Bus Punch | Auto Threshold, target 3.0 dB | drum stem | 3.4 / 8.3 dB | check |
| Parallel Drums | Auto Threshold, target 10.0 dB | sample pattern | 10.7 / 20.6 dB | yes (sample only) |
| Vocal Bus Glue | Auto Threshold, target 2.0 dB | vocal stem (track) | 2.1 / 3.9 dB | check |
| Melodic Bus | Auto Threshold, target 2.0 dB | instrument stem | 2.0 / 5.1 dB | check |
| Synth Bus | Auto Threshold, target 2.5 dB | Swell-Tide raw.wav | 3.3 / 8.2 dB | check |
| Subtle Glue | Auto Threshold, target 1.5 dB | Swell-Tide raw.wav | 1.7 / 4.8 dB | check |
| Mix Peak Control | fixed threshold −8 dB | Swell-Tide raw.wav | 0.7 / 7.9 dB | check |
| Group Parallel | Auto Threshold, target 8.0 dB | Swell-Tide raw.wav | 8.8 / 17.4 dB | check |

"Audition" = calibrated only on synthetic signals or single samples: listen on a real take before trusting it (all Guitar and Melody & Keys presets, single-drum presets, Brass Stab Tamer). Presets marked "check" were calibrated on stems of a released track used locally only.

## First test in FL Studio

1. Insert Swell Comp on the SM7B vocal track (Mixer slot), pick **Vocals → SM7B · Close Take** or **SM7B · Energetic Peaks**.
2. Click **Analyze**, choose **Level**, press Start and play a verse (8–12 s of voice).
3. Read the proposal, press **Preview** and switch Preview on/off to compare at a close perceived level.
4. **Apply** keeps it (Auto modes switch to manual with those values), **Cancel** restores exactly what you had.

## Layout

```
Source/dsp/CompEngine.*        engine: detectors, curves, release laws, Auto Threshold / Release, lookahead, Mix, colour
Source/analysis/Capture.h      lock-free capture of the useful signal for Analyze
Source/analysis/Analyzer.*     passage statistics, offline search with the real engine, ranking per intent
Source/presets/FactoryPresets.* the 56 factory presets
Source/ui/                     navy kit, CompLook, history graph, panels (Advanced, Analyze, browser), zoom prefs
Source/PluginProcessor.*       parameters, state, A/B, presets, Analyze session
Source/PluginEditor.*          main screen
tests/                         OfflineTests, HostTest, UISnapshot, Signals
```

## Licence and shop

Swell Comp uses the shared Swell licence module (`Source/Licence`, slug `swell-comp` in `Source/LicenceConfig.h`):
without an activated key, trial or pass, it outputs silence and shows the activation screen. The offline tests
and the UI snapshot tool unlock it in-process. Sold on swell-audio.fr/boutique/swell-comp (6.99 €, Vocal Pass).
Windows (VST3) and universal Mac builds come from GitHub Actions (`.github/workflows/build.yml`).
