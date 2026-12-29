# PNAM Player

**[PNAM File Specification](PNAM_FILE_SPECIFICATION.md)** — Technical reference for the `.pnam` model format, architectures, weights, controls, and Linear Volume.

**The Tone Scientist · Version 0.5.6**

PNAM Player is an open-source JUCE-based Neural Amp Modeler player for static
NAM and parametric NAM models. Parametric models expose the captured gear's
knobs and switches directly in the plugin, rather than limiting playback to
a single captured setting.

Available as VST3 and Standalone on Windows, macOS and Linux, and as AU on macOS.
The player shares its native optimized parametric inference core with the
Compare page of [ParaNAM Trainer](https://github.com/DLC86/ParaNAM-Trainer).

[Downloads](https://github.com/DLC86/PNAM-Player/releases) · [0.5.8 release notes](docs/release-0.5.8.md) · [Credits](#credits)

## Features

- Load static .nam models and parametric .pnam models, including legacy parametric .nam files.
- Automatically generated continuous knobs and multi-position switches, preserving model defaults and control ordering.
- Full/Lite model-size selection for supported dual-size A2 models.
- Native HyperA2 and FiLMA2 Linear/Neural playback with an optimized SIMD A2 runtime.
- Native Faverooo ParametricNAM v1 playback (A1 WaveNet with per-layer FiLM).
- Mono and independent dual-mono stereo processing.
- Smooth parametric control changes and separate, smoothed Linear Volume control when present in the model.
- Static NAM export at the current control settings, for supported parametric architectures.
- Optional cabinet IR loading and bypass, input/output level calibration, and automatic sample-rate conversion.
- Session recall of model and IR paths, control values, model size, stereo mode and playback settings.
- A discreet red update indicator beside the version number for newer published releases.

## Supported models

| Model type | Playback | Size selection | Static NAM export |
| --- | --- | --- | --- |
| Standard NAM (supported upstream NAM architectures) | Yes | Where a supported dual-size A2 container is present | Already static |
| Static A2 SlimmableContainer | Yes | Full / Lite | Already static |
| ConcatWaveNet / ConcatLSTM | Yes, for supported core schemas | Fixed | No |
| HyperWaveNet | Yes | Fixed | Yes |
| HyperA2 / ParametricSlimmableContainer (HyperA2) | Yes | Full / Lite for dual-size models | Yes |
| FiLMA2 Linear / Neural | Yes | Full / Lite for supported dual-size models; fixed for single-size models | Yes |
| Faverooo ParametricNAM v1 | Yes | Fixed | No |

Legacy ParametricOutputGain models and models with extensions.linear_volume
are also supported. The file extension alone does not determine the architecture;
the loader reads the model's contents.

Full is the default for new dual-size instances. Lite uses the smaller network
to reduce CPU use. Only the selected size runs per audio channel. Changing
sizes loads the replacement off the audio thread and preserves the controls;
the selected size is saved in the session.

### Faverooo ParametricNAM v1

Version 0.5.6 loads format: "pnam", version: 1 files from
[ParametricNAM-Training](https://github.com/Faverooo/ParametricNAM-Training)
directly, without conversion or retraining. The original A1 WaveNet uses
per-layer linear FiLM conditioning. Physical control ranges, defaults and
model-domain mappings are retained.

Auto output mode honors the optional output_trim_db value. Raw bypasses
that trim; explicit Normalized and Calibrated modes use their ordinary
metadata-based behavior. The model has one fixed size and does not support
static NAM export. Controls update at audio-block boundaries rather than
using the HyperWaveNet weight ramp.

## DSP and performance

The 0.5.6 shared A2 runtime uses optimized stationary and moving-weight
kernels, including AVX2/FMA on supported x86 CPUs and NEON on supported
ARM CPUs. Runtime dispatch retains a fallback when the SIMD path is not
available. The implementation uses frame tiling and time-lane SIMD ideas from
[nam-runtime-x86-turbo (namturbo)](https://github.com/MihirShrivastav/nam-runtime-x86-turbo)
by Mihir Shrivastava, as well as multi-frame convolution work from NeuralAudio
by Mike Oliphant.

For supported HyperWaveNet/HyperA2 control changes, weight generation is
rate-limited to 100 ms of model time and weights interpolate linearly over
100 ms, sample by sample inside a single running neural network per
audio channel. There is no user-selectable crossfade or Eco mode. FiLMA2
conditioning uses the shared native A2 implementation. Linear Volume is a
separate post-model gain with independent smoothing.

Performance depends on the model, selected size, CPU, host sample rate and
buffer size. Stereo runs two independent model histories and therefore
requires more CPU than mono. No fixed speedup is promised.

See [shared Compare core](docs/compare-shared-core.md) and
[A2 SIMD implementation notes](docs/a2_simd_experimental.md) for technical
background.

## Downloads and installation

Download the package for your operating system and plugin format from the
[Releases page](https://github.com/DLC86/PNAM-Player/releases).
Package names below use the 0.5.6 naming convention; a version is available
to ordinary users once its release is published.

| Platform | Architecture | Formats |
| --- | --- | --- |
| Windows | x86_64 | VST3, Standalone |
| macOS 12 Monterey or later | Universal (Intel x86_64 + Apple Silicon arm64) | VST3, AU, Standalone |
| Linux | x86_64 | VST3, Standalone |

### Windows

Extract PNAM-Player-0.5.8-Windows-VST3.zip and copy the complete
PNAM Player.vst3 bundle to:

```text
C:\Program Files\Common Files\VST3\
```

For standalone use, extract PNAM-Player-0.5.8-Windows-Standalone.zip and
run PNAM Player.exe. Keep accompanying package files together. Rescan
plugins in your DAW if required.

The builds are unsigned; Windows SmartScreen may show a warning. Verify
that the package came from the official release before allowing it to run.
Standalone supports ASIO, WASAPI and DirectSound. For ASIO, install the
audio interface manufacturer's compatible 64-bit driver and select it in
the audio settings.

### macOS

Extract the desired PNAM-Player-0.5.8-macOS-*.zip package.

- VST3: copy PNAM Player.vst3 to ~/Library/Audio/Plug-Ins/VST3/
- AU: copy PNAM Player.component to ~/Library/Audio/Plug-Ins/Components/
- Standalone: move PNAM Player.app to Applications or another suitable folder.

The builds are unsigned and not notarized. macOS Gatekeeper may block the
first launch. After verifying the origin of the package, use the relevant
Open Anyway option in System Settings > Privacy & Security if available.
For a trusted downloaded package, the quarantine attribute can also be
removed from that individual bundle:

```bash
xattr -cr "/Applications/PNAM Player.app"
xattr -cr "$HOME/Library/Audio/Plug-Ins/VST3/PNAM Player.vst3"
xattr -cr "$HOME/Library/Audio/Plug-Ins/Components/PNAM Player.component"
```

The standalone starts with audio input muted to prevent feedback. Configure
the device and channels in audio settings, allow microphone/instrument input
access under System Settings > Privacy & Security > Microphone if requested,
then unmute input when your monitoring setup is safe. Restart the application
after granting a previously denied permission if needed.

### Linux

Extract PNAM-Player-0.5.8-Linux-x86_64-VST3.tar.gz into the VST3 directory
(usually ~/.vst3/), preserving the full PNAM Player.vst3 bundle. Rescan
plugins in the DAW. For standalone, extract the corresponding
Standalone.tar.gz and run the PNAM Player executable.

Linux packages are built on Ubuntu 22.04; compatible X11/XWayland, system
audio and graphics/font libraries are required. ALSA and JACK are supported
by the standalone.

## Usage

1. Open PNAM Player in your DAW or launch the standalone app.
2. Click **Select Model** and choose a .nam or .pnam file.
3. For parametric models, adjust the knobs and switches displayed in the model parameter area.
4. Choose Full or Lite when a size selector is available.
5. Optionally select a WAV cabinet impulse response with **Select IR**.
6. Set the Input and Output gains and configure calibration in Settings.

### Mono and stereo

The button next to Output Gain switches between mono (one ring) and stereo
(two overlapping rings). Mono is the default, including older sessions.

- **Mono:** processes the left/mono input once and sends the same result to both outputs.
- **Stereo:** processes the left and right inputs independently using the same model,
  IR and shared control settings, with separate DSP histories for both channels.

Stereo requires two input channels. The plugin supports mono or stereo input
with stereo output. Stereo mode does not turn a mono NAM capture into a
learned stereo model.

### Model controls and metadata

Controls appear automatically from the selected model, with the original
ranges, defaults and switch options. The optional display index and switch
option index_sw metadata determine visual order without changing neural
parameter indices or the actual numeric switch values. Legacy enum_names
metadata remains supported.

Model settings and size are restored with the session. Dynamic neural
controls are not individually exposed as DAW automation parameters.
The fixed host parameters include Input Gain, Output Gain, IR Enabled,
Calibrate Input, Input Calibration, Output Mode and Stereo.

### Input and output calibration

Input and Output knobs provide independent manual trims from -12 to +12 dB.

Open **Settings** to configure Calibrate input, Input calibration and Output
mode. Input calibration is the analog dBu level corresponding to 0 dBFS at
your interface's current input gain, not the level of the guitar signal.
The field supports -60 to +60 dBu with 0.001 dBu resolution and defaults
to +12 dBu. Input calibration is applied only when enabled and model input
metadata is present.

| Output mode | Automatic gain correction |
| --- | --- |
| Raw | None |
| Normalized | Targets -18 dBFS using the model loudness metadata |
| Calibrated | Uses model output level and the playback interface reference |
| Auto (default) | Normalized for amp-type gear, Calibrated otherwise; uses Faverooo's exported trim when present |

Missing metadata does not create an invented correction. Input/output
calibration and gear type come from the outer model; loudness follows the
active Full/Lite branch with fallback to outer metadata. Changing input
calibration alone does not recompute the current output trim.

### Impulse responses

Load a cabinet IR in WAV format using Select IR, and enable or bypass the IR
independently of the neural model. The IR stage follows the model and uses
the same normalization approach as ParaNAM Trainer's Compare page:
compensation for AudioDSPTools' built-in -18 dB gain and 64 log-spaced
band-power measurements between 100 and 5000 Hz, targeting 0 dB mean
spectral gain. This is not a guarantee of identical perceived loudness.
IR normalization is calculated outside the real-time audio callback and
updated when the sample rate changes.

### Export static NAM

For supported HyperWaveNet, HyperA2 and FiLMA2 models, set the controls and
click **Export NAM...**. The plugin bakes the selected settings into a
static .nam file without retraining. Dual-size A2 exports retain Full and
Lite in a static SlimmableContainer; single-size exports retain the
supported baked size. Loading a dual-size static file requires a compatible
player.

The export includes the model's own Linear Volume curve evaluated at the
chosen setting where applicable. External IR, manual Input/Output gains and
playback calibration are not baked into the model. The export runs in the
background using a snapshot of the current settings; it does not overwrite
the original parametric file. Faverooo PNAM v1 and Concat models do not
offer static export.

### Updates and DAW migration

The version LED blinks when a newer published release is detected. Clicking
it opens the release page. Update checks run outside audio processing and
do not download or install updates automatically.

PNAM Player uses manufacturer The Tone Scientist (TTSc) and plugin code
PnPl. Sessions made with older NAM Parametric Plugin identifiers may treat
it as a different plugin. Keep backups before migrating.

## Related projects and models

- [ParaNAM Trainer](https://github.com/DLC86/ParaNAM-Trainer) — capture and train static NAM and parametric models, with the shared native Compare runtime.
- [Shared inference core](https://github.com/DLC86/NeuralAmpModelerCore/tree/feature/a2-simd-parametric-core) — the pinned native parametric inference core.
- [Phillip Self's parametric trainer](https://github.com/phillipmself/neural-amp-modeler-parametric) — original parametric model training foundations.
- [Faverooo ParametricNAM-Training](https://github.com/Faverooo/ParametricNAM-Training) — the reference trainer for PNAM v1.
- [Upstream example models](https://github.com/phillipmself/NamParametricPlugin/releases/tag/models-5153-v1) — example 5153 100W ConcatWaveNet and HyperWaveNet captures.

## Credits

This fork is based on **[Phillip Self](https://github.com/phillipmself)**'s
[NAM Parametric Plugin](https://github.com/phillipmself/NamParametricPlugin) and
[NeuralAmpModelerCoreParametric](https://github.com/phillipmself/NeuralAmpModelerCoreParametric),
which introduced its parametric plugin and inference foundations. The underlying
NAM ecosystem and AudioDSPTools were created by **Steven Atkinson** and contributors.
The current HyperA2 fast path also incorporates work derived from **Mike Oliphant**'s
NeuralAudio. The A2 SIMD optimizations introduced in version 0.5.6 are inspired by
**[Mihir Shrivastava](https://github.com/MihirShrivastav)**'s
[nam-runtime-x86-turbo (namturbo)](https://github.com/MihirShrivastav/nam-runtime-x86-turbo)
(MIT), particularly its frame tiling and time-lane SIMD layout, adapted to the
shared parametric HyperA2/FiLMA2 runtime. The latest A2 optimizations in version 0.6.0 build on **[TONE3000](https://github.com/tone-3000)**'s MIT-licensed [nam-a2-engine](https://github.com/tone-3000/nam-a2-engine), especially its planar time-lane SIMD kernels and explicit register tiling, adapted to the shared static and parametric A2 runtime. Native ParametricNAM v1 support builds on **[Faverooo](https://github.com/Faverooo)**'s
[reference trainer](https://github.com/Faverooo/ParametricNAM-Training) and
[reference inference core](https://github.com/Faverooo/ParametricNeuralAmpModelerCore)
(MIT). DLC86 maintains this fork and its extensions.

See [CREDITS.md](CREDITS.md) for the full attribution overview and
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) for license notices. Current release
sources are maintained on [main](https://github.com/DLC86/PNAM-Player/tree/main).

## Development

Clone the repository with its pinned submodules:

```bash
git clone --recurse-submodules https://github.com/DLC86/PNAM-Player.git
cd NamParametricPlugin
git submodule update --init --recursive
```

Requirements: CMake (at least 3.22; use a version supporting the checked-in
presets), Ninja and a C++ toolchain. On macOS use Xcode command line tools.
On Windows use Visual Studio 2022 with the Desktop development with C++
workload and MSVC v143 (the release workflow pins toolset 14.44).
Run Windows commands in the x64 developer command prompt.

Linux uses Clang/LLD and the dependencies listed in the
[Linux build workflow](.github/workflows/linux-build.yml).

```bash
# macOS
cmake --preset mac-release
cmake --build --preset mac-release --parallel 3

# Windows
cmake --preset windows-release
cmake --build --preset windows-release --parallel 3

# Linux
cmake --preset linux-release
cmake --build --preset linux-release --parallel 3
```

Debug presets are also provided for each platform. Artifacts appear in
`build/<preset>/NamParametricPlugin_artefacts/<configuration>/`, in the
VST3, AU (macOS), and Standalone directories.

### Regression tests

Configure the desired preset with NAM_PARAMETRIC_BUILD_TESTS=ON.
For example, on macOS:

```bash
cmake --preset mac-release -DNAM_PARAMETRIC_BUILD_TESTS=ON
cmake --build --preset mac-release --parallel 3 --target nam_model_smoke_test static_export_test hyper_a2_engine_test ir_normalization_test
ctest --test-dir build/mac-release --output-on-failure --no-tests=error -R '^(static_export|hyper_a2_engine|ir_normalization|favero_pnam)$'
```

Use the corresponding preset and build directory on Windows or Linux
(and xvfb-run -a for headless Linux GUI tests). The release build
workflow verifies these tests on all three platforms before packaging.

Additional HyperA2 processor/switch-combination tests and model fixtures are
available under [Tests](Tests/). The original multi-switch integration
fixtures can be generated with Tests/generate_switch_fixture.py using the
appropriate trainer repository.

### Repository layout

- Source/: JUCE processor, editor, DSP integration and UI.
- external/nam_core_parametric/: shared native parametric NAM inference core.
- external/JUCE/: plugin and desktop framework.
- external/AudioDSPTools/: resampling and IR infrastructure.
- Tests/: model, DSP, export, calibration and UI regression tests.

## License

See [LICENSE](LICENSE), [CREDITS.md](CREDITS.md) and
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md). The open-source JUCE
builds use AGPLv3; component licenses and notices are retained. The Tone
Scientist branding is separate from the software licenses.

### Oversampling (0.6.1)

Choose OFF, 2x, 4x, 8x, 16x or 32x from the main panel. Settings offers the same Minimum Phase, Linear Phase Short and Linear Phase Long filters as NAM On Steroids and an Oversampling multicore toggle (enabled by default). The same configuration applies to realtime and offline rendering. Both static and parametric models are supported, including Full/Lite, HyperA2, FiLMA2 and Favero PNAM v1.

The engine aligns its rendering rate to an integer multiple of the model's native rate, as in NAM On Steroids. Independent native-rate phase histories preserve neural timing; moving parameters are propagated to all phases at the existing native-rate update cadence. With multicore disabled those phases are processed serially. Worker creation and model preparation happen outside the audio callback. At high factors, CPU and memory requirements increase. Filter latency is reported to the host; changing oversampling settings rebuilds the model state asynchronously and may cause a brief transition. OFF retains the previous Lanczos sample-rate conversion path.
