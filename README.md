# VEXEL (by DQ Labs)

A polyphonic wavetable synthesizer plugin (**VST3** and **Standalone**, with macOS **AU** support via CMake) built from scratch in **C++20** and **JUCE 8.0.6**. Vexel pairs a zero-allocation real-time synthesis core (`vexel_core`) with a resolution-independent vector interface (`75%`–`250%` scaling), band-limited FFT wavetables, a Cytomic TPT filter, 16-slot modulation matrix, master FX rack, and a built-in sound-design preset browser.

![Vexel Main Synth View](.github/images/vexel-synth.png)

<details>
<summary>More Screenshots (FX Rack, Modulation Matrix, Preset Browser, About)</summary>

| FX Rack | Modulation Matrix |
|---|---|
| ![FX Page](.github/images/vexel-fx.png) | ![Matrix Page](.github/images/vexel-matrix.png) |

| Preset Browser | About & System Health |
|---|---|
| ![Preset Browser](.github/images/vexel-browser.png) | ![About Pane](.github/images/vexel-about.png) |

</details>

## Features

- **Dual Band-Limited Wavetable Oscillators (`OSC A` / `OSC B`)**: 64 frames × 2048 samples across 10 FFT-filtered octave mip-map levels shared across plugin instances via `juce::SharedResourcePointer`, plus lazy custom `.wav` drag-and-drop / file-dialog import (`User WAV A` & `User WAV B`) with portable gzip-compressed PCM embedding in both host project state and `.vexel` presets.
- **Unison & Warp**: Up to 8 stereo-spread unison voices per oscillator with cached detune/pan tables and real-time phase warp (`Bend`, Hann-windowed `Sync`, `PWM`, through-zero `FM`).
- **Sub & Noise**: PolyBLEP band-limited `Sub` oscillator (`Sine`, `Triangle`, `Saw`, `Square`, `-2/-1` octaves) and sample-rate-independent `Noise` generator (`White`, `Pink`, `Digital`).
- **Cytomic TPT State-Variable Filter**: 12/24 dB Low-Pass, High-Pass, Band-Pass, and Notch modes with smooth Padé-tanh `Drive`, exponential `Keytrack`, interactive magnitude curve, and clickable per-source routing toggles (`S / A / B / N`).
- **Modulation Engine**:
  - 3 × AHDSR envelopes with Hold stage, curve tension, logarithmic time display, and animated playheads.
  - 3 × multi-node spline LFOs with segment curvature handles, BPM tempo sync across 13 divisions (`4/1` to `1/32`), and `Trigger` (per-voice), `Free` (global), and `Envelope` (per-voice one-shot) modes.
  - 4 × smoothed Macros with dynamic target labels (`CUTOFF`, `A WARP`, `MULTI`, etc.), draggable `VEL` / `AT` / `MW` Mod Rack badges (including per-voice **Channel & Polyphonic Aftertouch**), click-to-highlight modulation source badges, drag-and-drop assignment onto knobs, Alt+drag depth editing, right-click clear menu, live outer modulation rings, and a 16-slot `MATRIX` page.
- **Hardware Control & MIDI Learn**: Wait-free right-click **MIDI Learn** on any rotary knob, `Absolute`, `Relative 2's Complement`, and `Relative Offset Binary` encoder modes, `.vexelmidimap` XML save/load/default persistence, built-in controller profiles (**Factory Default**, **Akai MPK Mini Mk3** Absolute/Relative/Prog 1, **PreSonus ATOM**, and combined **MPK Mini Mk3 + PreSonus ATOM**), and toggleable **MIDI Program Change** preset switching.
- **Voicing & Performance**: Up to 16-voice polyphony with configurable polyphony limit, `Mono` / `Legato` (last-note priority), portamento, configurable pitch-bend range (`1..24` semitones), CC64 sustain hold, 61-key virtual keyboard, QWERTY keyboard note entry (`Z`/`X` octave shift), and header **Panic (`!`)** voice/FX reset.
- **Master FX Rack**: `Distortion` (`Soft Clip`, `Hard Clip`, `Wavefold`, `Tape Sat`), stereo `Chorus`, true cross-routed `Ping-Pong Delay`, `Reverb` with clickless enable/disable fade-outs and stale-buffer clearing, plus a soft-knee output safety clipper above `0.90` (`-0.9 dBFS`).
- **Real-Time Safety**: 16-sample control-rate sub-blocks with sample-accurate MIDI splitting, `SmoothedValue` anti-zipper ramps (including 8 ms macro & aftertouch smoothing), wait-free triple buffers (`TripleBuffer<T>`), pre-allocated oversized-block chunking, and **0 audio-thread heap allocations** verified by test.
- **Workflow, Export & Sound Design Hub (`BROWSER`)**: 14 factory presets with full M1–M4 routing, category/tag/keyword filtering, persistent **Favorites**, non-destructive audition playback (automatically restoring unsaved edits), modified-patch tracking with discard confirmations, atomic `.vexel` save/delete, scanned user presets exposed as DAW host programs, **100-step Patch Undo/Redo** (`Ctrl+Z` / `Ctrl+Shift+Z`), and offline **24-bit stereo `.wav` one-shot export** (`WAV` button) with full release and FX tail.

## Building from Source (Windows / MSVC)

Requires **CMake 3.22+** and **Visual Studio 2022 Build Tools** (C++20). JUCE 8.0.6 is fetched automatically via `FetchContent`, and the MSVC runtime is statically linked (`/MT`) so binaries run cleanly without external VC++ redistributable DLLs.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
```

Outputs:
- **GUI-Free Core Library:** `build/Release/vexel_core.lib`
- **VST3 Plugin:** `build/Vexel_artefacts/Release/VST3/Vexel.vst3`
- **Standalone App:** `build/Vexel_artefacts/Release/Standalone/Vexel.exe`
- **Headless Core Test Suite:** `build/Release/VexelCoreTests.exe`
- **GUI & Render Test Suite:** `build/Release/VexelGuiTests.exe`

### Packaging the Windows Installer

With **Inno Setup 6** installed, compile the installer (places `Vexel.vst3` in `C:\Program Files\Common Files\VST3` and `Vexel.exe` in `C:\Program Files\DQ Labs\Vexel` with Start Menu shortcuts and an uninstaller):

```powershell
iscc /DBuildDir="..\build" installer\Vexel.iss
```

## Testing & DAW Validation

Run both automated suites (headless `VexelCoreTests` + `VexelGuiTests`) via CTest:

```powershell
ctest --test-dir build -C Release --output-on-failure
```

Validate the VST3 bundle with **pluginval** (strictness level 10):

```powershell
pluginval --strictness-level 10 --validate-in-process --validate build/Vexel_artefacts/Release/VST3/Vexel.vst3
```

## Credits

- **Vexel** is developed by **DQ Labs**.
- Built with **[JUCE 8.0.6](https://juce.com/)** (licensed under GNU AGPLv3).
- Filter topology based on Andrew Simper's (Cytomic) zero-delay feedback Trapezoidal State Variable Filter (TPT SVF).

## License

Vexel is free and open-source software licensed under the **GNU Affero General Public License v3.0 (AGPLv3)**. See [LICENSE](LICENSE) for the full text.
