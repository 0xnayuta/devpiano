<p align="center">
  <a href="https://github.com/0xnayuta/devpiano"><img src="assets/branding/logo-horizontal-dark.svg" alt="devpiano" width="480"></a>
</p>

<p align="center">
  <b>Physical Modeling Acoustic Piano · Modern Keyboard Instrument · VST3 Host</b><br>
  <a href="README.md">中文</a> | English
</p>

devpiano is a computer-keyboard piano application built on JUCE 9.0.6: the default sound source is a self-developed, pure C++ physical modeling piano covering 7 acoustic subsystems, and it doubles as a VST3 instrument host. It focuses on software keyboard performance, practice support, and MIDI file processing, covering the full loop from playing through recording, presets, and offline rendering.

- **Performance**: QWERTY performance map, 88-key virtual bed, layout groups, three pedals, chord detection
- **Sound**: physical modeling piano (12/16/20/24 voices), VST3 hosting, Piano + VST3 dual-layer rendering
- **Workflow**: sample-accurate metronome, recording with A-B loops, MIDI import/export, offline WAV export
- **Experience**: internalized declarative UI, dark theme, Chinese/English switching, single-file distribution

> For project scope and explicit non-goals see [`docs/reference/project-scope.md`](docs/reference/project-scope.md); for current status see [`docs/roadmap/roadmap.md`](docs/roadmap/roadmap.md).

## Core Capabilities

### Physical Modeling Piano

Pure C++ with no sample dependency, covering Hammer / String / Bridge / Soundboard / Cabinet / Air / Room acoustics.

- 88-key continuous parameter mapping with three-velocity voicing (`HammerVoicing`); 6 styles: Standard / Bright / Warm / Intimate / Vintage / NY Steinway D Classical
- 6 historical temperaments, A4 reference 400–480 Hz (default 440), switchable stretch tuning and Duplex resonance
- Soundboard modal bank, bridge stereo radiation, Player/Audience perspective, Studio / Chamber / Concert Hall room reverb
- 12/16/20/24 voices hot-switchable (default 16); lock-free, allocation-free realtime path

See [built-in synthesis](docs/reference/features/builtin-piano-synthesis.md).

### Performance & Input

- QWERTY performance map: 50fps phosphor afterglow, 4 color modes, live chord and inversion feedback
- 88-key bed: 3 note display modes, dirty-rectangle repainting, stable key-code routing
- 4 layout groups with instant switching and note-off identity snapshots; per-key labels and colors
- Sample-accurate Sync Pedal; Shift velocity boost and Alt octave shift modifiers

See [keyboard mapping](docs/reference/features/keyboard-mapping.md).

### Plugin Hosting

- Multi-directory scanning, asynchronous chunked progress, XML cache restore, failed-file tracking
- Crash-safe incremental persistence; loads by identifier, hosts editors independently
- Built-in piano and VST3 share `InstrumentEndpoint` for realtime and offline routing

See [plugin hosting](docs/reference/features/plugin-hosting.md).

### Recording, Playback & Export

- Lock-free capture on the audio thread; 0.50x–2.00x speed, pause/resume, A-B loops
- `.devpiano` v4 and Performance Preset v2 (UUID, F1-F12, overwrite confirmation)
- MIDI import Type 0/1, export Type 1 at 960 PPQ
- Asynchronous WAV export: single layer or Piano + VST3 dual layer, 6-second default tail, cooperative cancel
- Drop `.devpiano` / `.mid` / `.devpiano.preset` / `.vst3` files to load

See [recording & playback](docs/reference/features/recording-playback.md) · [presets](docs/reference/features/performance-presets.md) · [offline rendering](docs/reference/features/plugin-offline-rendering.md).

### UI & Internationalization

- Internalized declarative UI (`source/UI/jive/core/`): `ValueTree` + JSON styles + Flex/CSS Grid, accessed through `ViewHost`
- Design tokens, style sheets, and Chinese localization embedded at compile time for single-file distribution
- Instant Chinese/English switching; the settings panel is driven by 16 acoustic parameter descriptors

See [declarative UI](docs/reference/features/declarative-ui-and-theming.md) · [i18n](docs/reference/features/internationalization.md).

## Audio Topology

```mermaid
flowchart LR
    K[Keyboard Input] --> R[16-Channel MIDI Matrix]
    R --> I[InstrumentEndpoint]
    I --> P[Physical Modeling Piano]
    I --> V[VST3 Plugin]
    P --> M[Master + Room Reverb]
    V --> M
    M --> O[Output / Recording / WAV Export]
```

The topology is fixed to `Performance Input -> Instrument -> Master -> Output`. The built-in piano and VST3 instruments share one instrument endpoint; there is no arbitrary patchbay or multi-track timeline.

## Code Layout

| Directory | Responsibility |
|---|---|
| `Audio/` | Audio engine, physical modeling, metronome, Sync Pedal, InstrumentEndpoint |
| `Input/` | Stable key mapping, cadence velocity, QWERTY snapshots |
| `Midi/` | 16-channel routing and real-time transposition |
| `Plugin/` | VST3 scanning, loading, lifecycle, editor hosting |
| `Recording/` | Recording, A-B loop/seek, MIDI I/O, offline render pipeline |
| `Export/` | WAV export background task and options builder |
| `Layout/` | Performance Preset data model and CRUD |
| `Settings/` | Settings model, persistence, window and JIVE panel |
| `UI/` | Declarative UI, transport timeline, chord HUD, design tokens |
| `Locale/` | Locale manager and compile-time embedded tables |
| `Diagnostics/` | Structured logging and MIDI trace |
| `Core/` | Core data structures and strong types |

## Development

Target setup: **WSL primary working tree + Windows mirror tree + CMake + Ninja + Windows/MSVC validation**. WSL only edits sources and refreshes the compilation database; builds and tests run on Windows.

```bash
./scripts/dev.sh self-check                 # Environment self-check
./scripts/dev.sh format                     # Format .cpp/.h files under source/
./scripts/dev.sh wsl-build --configure-only # Refresh the clangd compilation database
./scripts/dev.sh win-build                  # Windows Debug build (syncs the mirror)
./scripts/dev.sh win-test                   # Windows Debug CTest
./scripts/dev.sh tidy --all                 # Full clang-tidy (iteration boundary)
./scripts/dev.sh clang-check                # Clang -Werror static warning gate (ADR-018)
./scripts/dev.sh package                    # Release packaging (Windows x64 zip + SHA256)
```

Close an iteration by passing `format --check`, `clang-check`, `win-test`, and `win-build` in order; the static warning gate enforces Clang `-Werror` under ADR-018. For the full command set and troubleshooting see the [development guide](docs/guides/development.md) and the [hybrid workflow](docs/guides/wsl-windows-msvc-workflow.md).

## Build Artifacts

- **Windows Debug**: `<WIN_MIRROR_DIR>\build-win-msvc\devpiano_artefacts\Debug\DevPiano.exe`
- **Windows Release**: `<WIN_MIRROR_DIR>\build-win-msvc-release\devpiano_artefacts\Release\DevPiano.exe`
- **Distribution Package**: `<WIN_MIRROR_DIR>\dist\v<VERSION>\DevPiano-v<VERSION>-win-x64.zip`

## Submodules

- `submodules/JUCE/`: JUCE 9.0.6 (AGPLv3 / commercial license). Do not modify code inside it.
- The declarative UI runtime was internalized into `source/UI/jive/` under ADR-014 and is no longer an external submodule.

## Documentation

- Full index: [`docs/README.md`](docs/README.md)
- [Quickstart](docs/guides/quickstart.md) · [Project Scope](docs/reference/project-scope.md) · [Architecture](docs/reference/architecture.md)
- [Feature Guides](docs/reference/features/) · [Known Issues](docs/issues/known-issues.md) · [Release Workflow](docs/guides/release-workflow.md)

## License

This project is licensed under the **AGPLv3** license. For third-party notices and attribution, see [`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md).
