# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

## [1.7.0] - 2026-12-17

### Changed

- **Piano Soundboard Spatial Diffusion** — add a side-only diffusion stage after the whole-body bus. It keeps the mid channel unchanged and injects a short-delay decorrelated copy of mid into side (7.3/13.1/19.7 ms taps, gain 0.45), restoring stereo width that was lost when same-partial strings were aligned in phase. The 21-anchor probe moves side/mid from -11.5 to -6.8 dB, L/R correlation from 0.985 to 0.801, 8–16 kHz side/mid from -15.6 to -6.6 dB, with +0.85 dB mean peak and no mid/LUFS change.

- **Faster Playback State Restore** — keep per-channel controller checkpoints every 2048 events and scan only the tail after a seek or loop wrap, so recovery resets untouched channels once instead of emitting the previous full 16-channel controller burst.

- **Debounced Preset Autosave** — coalesce rapid group switches into one deferred preset write after 250 ms instead of saving and scanning the preset directory on every step; a SafePointer and serial guard drop callbacks from teardown or a newer switch.

- **Asynchronous First-Start Scan** — begin the first-start VST3 scan from an `AsyncUpdater` session instead of blocking the MainWindow constructor, refresh the scanning panel at most every 100 ms, persist incremental results at most every 250 ms, and commit the final list when the scan completes.

- **Default UI Language** — first launch now starts in Simplified Chinese (`zh-CN`). The setting remains switchable at runtime, and previously stored language codes keep their values; no migration is performed.

- **Default Keyboard Partition** — first launch now uses `mainAndNumpad` partition mode, so the numeric keypad is playable while NumLock is on and the QWERTY board shows the numpad by default. Main-keyboard pitch and channel routing stay unchanged because the region defaults are identity, and previously stored partition modes keep their values.

- **Clang Static Warning Gate** — add `./scripts/dev.sh clang-check`, which replays `build-wsl-clang/compile_commands.json` with `-fsyntax-only` under the Clang `-Werror` configuration (ADR-018), and restore the Clang `-Werror` build gate. Clang-only diagnostics such as unused static functions, sign conversion and float equality are now covered alongside the MSVC `/WX` gate.

- **Narrow UI Controller Hosts** — decouple the recording, plugin and preset controllers from `MainComponent` through narrow host interfaces, keeping lifecycle and callback wiring local without changing user-facing behavior.

### Fixed

- **Playback Seek and Recording Admission** — a paused seek now resumes at the requested target. Seek recovery sends CC64/66/67 Off, CC120 and CC123 before restoring channel state, then re-emits only values that differ from the CC121 reset defaults, including explicit `CC7`/`CC10`/`CC11` zeros, so a seek matches sequential playback without a full controller burst. Playback and saved files admit the recorder's reserved capacity (`kMaxRecordedTakeEvents`, `2 * 100000 + 48` events), so a take recorded past the regular event budget still replays and reloads; MIDI import keeps the stricter `kMaxPerformanceEvents` budget.

- **Recording and File Budgets** — performance files cap embedded presets (1024), events and decoded MIDI bytes (4 MiB) before reserving, catch allocation failure, and read a file once to produce the take and metadata from the same snapshot. Recording reservations, playback MIDI capacity and oversized takes are clamped or rejected against the shared budgets.

- **Preset Data Admission** — non-finite preset numbers keep safe defaults, missing channel-matrix fields inherit identity and follow-key defaults, and duplicate or invalid bindings reject the preset. A failed preset deletion keeps the active session, duplicate import UUIDs are rejected, and duplicate UUID files are dropped from the cache in deterministic full-path order.

- **MIDI Import Channel Assignment** — `autoAssignIfSingleChannel` remaps only tracks that contain notes, so controller-only tracks keep their original channel.

- **Plugin Scan Reporting and Loading** — scan summaries include the blacklist count and retry guidance, mono-input plugins retry with an output-only or native bus layout, dead-man's pedal directory failures fall back to the temporary directory, the latest scan list is saved on controller teardown, and the bounded plugin delay line grows after `prepareToPlay` reports latency.

- **Settings Persistence** — non-finite or out-of-range sample rates and buffer sizes are ignored while loading, so the model keeps its defaults; channel transpose uses one shared -48..48 range across settings and presets, and window resizing writes only the two size fields under its own debounce.

- **Key Signature Display** — the settings selector and status bar resolve -7..+7 key signatures through the same pitch class, so persisted -6/-7/+7 values no longer display as C.

- **User Preset Names** — preset and layout names supplied by users are shown verbatim instead of passing through `TRANS`, and the status bar shows the cached display name rather than the raw identifier.

- **UI Lifetimes and Repaints** — settings and plugin-editor closes reconcile held keys and pedals from real-time OS state, a queued settings close cannot hide a newer window, modal confirmation is idempotent, `CustomKeyboard` releases a mouse-held note on teardown, and the timeline skips repaints when its snapshot is unchanged.

- **Settings Column Alignment After Language Switch** — reserve the vertical scrollbar width when measuring the settings content. The constructor and `refreshTexts()` previously measured the viewport 8 px apart because the scrollbar appears only after `fitToContent`, shifting the right-aligned controls. A geometry regression now compares the partition combo position before and after `refreshTexts`.

- **Virtual Keyboard Binding Labels** — split multiple bindings onto separate lines, abbreviate numpad labels to `N1`-style tokens, and stack labels up to the available label area. Three bindings such as `Q / K / Num 8` now show as three vertically centred lines instead of `K+1`; when a custom layout exceeds capacity, a dedicated `+N` line reports the folded count. The QWERTY map still shows the full labels.

- **WAV Export Progress Dialog** — show the destination file name beside the percentage (`Exporting Take.wav ... 40%`) and widen/centre the progress bar, so the dialog identifies its target and the bar no longer sits in a short left-aligned strip.

## [1.6.0] - 2026-12-01

### Fixed

- **Reversed Flex Ideal-Size Measurement** — normalize row-reverse, column-reverse and wrap-reverse in the dummy layout used for intrinsic sizing, so reversed items measure their content instead of the maximal constraint. Covered by an in-memory geometry regression comparing forward and reversed directions.

- **Settings Save Button Visibility** — measure the settings panel content height through JIVE instead of the fixed 1980px constant. Adding the Polyphony row had pushed the final save-action row to zero height and hid the Save button; future settings rows now expand the scroll content automatically.

- **Acoustic Probe Re-run Isolation** — phase-experiment WAVs are written through a temporary file and atomically replace the target, and write failures now abort the run. Previously JUCE `FileOutputStream` opened an existing file at its end, so reruns appended a new WAV after the old one and consumers read stale audio.
- **Acoustic Probe Option Validation** — numeric options require complete integer or finite parsing, MIDI ranges are checked before expansion, and block size, duration and tail are bounded. `NaN`, partial numbers and huge ranges can no longer bypass validation or exhaust memory.
- **Same-Note Retrigger Sound Scope** — reuse only a held voice that can play the current synthesiser sound and at most once per NoteOn, so layered sounds keep separate voices and are not struck twice.
- **Phase Experiment Empty Table** — a non-null table with zero rows now falls back to the production phase table instead of being treated as one row.

### Changed

- **Piano Acoustic Parameter Descriptor Table** — route the 16 acoustic parameters through one metadata table carrying storage keys, defaults, ranges, locale keys and display units. Settings, presets, Takes, WAV export and the acoustic probe now share the same clamp and display conversion, so out-of-range or non-finite values collapse to the descriptor bounds and percent sliders keep the historic half-step rounding. Committed key names and preset file shape are unchanged; invalid enum or anchor values are still rejected.

- **Dual-Platform Zero-Warning Gate** — eliminate all project-source compiler warnings on Clang and MSVC and enable `-Werror` / `/WX` with `external:W0` for submodule headers. The gate is scoped to `source/`; third-party headers keep their own diagnostics.

- **JUCE 9.0.6 Upgrade** — move the JUCE submodule from 9.0.4 to 9.0.6. The release adds malformed-input limits for JSON, XML, ValueTree, ZIP, PNG, GIF, WAV and AIFF data; fixes a VST3 `IContextMenu` null dereference, plug-in initiated editor resizes and VST3 scaling; repairs X11 window ordering, Direct2D rendering and Windows file path handling; and updates HarfBuzz to 15.0.0. The breaking APIs in this range (native message boxes, `createNewPeer`, `DropShadower`, `AlertWindow` overrides) have no consumers here, so no project source changed. Layout golden geometry and the full test suite pass unchanged.

- **Configurable Piano Polyphony** — add a global piano voice budget with 12/16/20/24 options and default 16; 24 is opt-in for high-headroom systems. `Audio/PianoVoiceCount.h` is the single source of truth; `SettingsModel`/`SettingsStore` persist the value with invalid/missing fallback to 16; Piano uses a fixed 24-slot pool; `AudioEngine` publishes an atomic active limit at the audio block boundary, so 12/16/20/24 hot-switch without rebuilding voices or restarting the device. Free/steal scans use only the active range while NoteOff, pedals, all-notes-off and rendering traverse all 24 slots for natural drain. Realtime, WAV export, plugin offline rendering and the acoustic probe share the same pool and limit. No per-note DSP or soundboard ownership change. Release low-register room measurements keep p99 at or below 2.94 ms for 24 voices; isolated scheduling outliers were observed under concurrent tool load, so 20/24 remain opt-in. A 24-note bass chord at v70 measures 12/16/20/24 True Peak 0.677/0.869/0.981/0.981 with about 0/17/155/209 limiter-active samples, so the settings tooltip recommends 12/16 on low-end CPUs or at 96 kHz. Windows Debug/Release CTest, full tidy, format and the settings surface were verified.

- **Acoustic Probe Benchmark Matrix** — extend `devpiano_tests --acoustic-probe` with `--benchmark-only`, configurable `--benchmark-polyphony` (1–24) and `--benchmark-notes`, `--bass-stress`, `--benchmark-warmup`, `--benchmark-repeats`, `--benchmark-room`, and `--wet`. The benchmark rebuilds the synth per repeat, discards the note-on transient, and excludes WAV I/O and `buffer.clear()`; the optional Room path adds `RoomReverbEngine::processStereo`. Development-only; not in the product package.

- **Phase 46-4 Release Performance Evidence** — on Windows MSVC Release, AMD Ryzen 5 5600X, Ultimate Performance, 48 kHz/512-block, 5 s × 3 repeats × 5 processes: 12/16 voices × mid/bass × Room off/on all keep median p99 ≤ 1.97 ms and max ≤ 5.94 ms against the 10.67 ms period. Room adds about 0.02–0.04 ms p50; 16 voices have ample Release headroom, though Phase 46-4 itself kept the then-current 12-voice default, which Phase 48 later raises to 16. No SoA/SIMD change; the performance line is closed. Evidence: `build-win-msvc-release/acoustic-probe/phase46-4`.

- **Piano 8-Line Householder Room FDN** — replace the 4×4 Hadamard room feedback network with an 8-line Householder network (`A = I - (2/N)11^T`) fed by eight pairwise-coprime prime delays at 48 kHz. Early reflection taps, equal-power dry/wet mixing, feedback and damping parameters are unchanged; each sample adds one sum and one multiply for the rank-one correction. The 48 kHz Schroeder T30 is about 1.22/4.36/7.77 s versus the old 4-line 1.15/3.98/6.99 s (roughly +7–11%), user listening A/B on 2026-11-27 found no obvious tail-length or spatial issues; accepted. The 120-case no-Room baseline remains PASS (0.628 dB range, 0.283 dB adjacent, 0.235 true peak); Room tests pass across 44.1/48/96 kHz, an O2 single-stereo-stream microbenchmark is about 64 ns/sample versus 52 ns/sample for four lines, and the Debug no-Room 12-voice probe is 4.90/7.34 ms p50/p99.

- **Piano Per-Register Bridge Drive Weights** — scale the shared soundboard/sympathetic/longitudinal drive with a continuous A0/C4/C8 bridge weight of 1.10/1.00/0.94. Dry stereo, partial-order weights, register output gain and panning are unchanged. The 120-case v70 reference remains within tolerance (0.628 dB range, 0.283 dB adjacent, 0.235 true peak); per-key LUFS shifts by at most 0.028 dB, with low-register average +0.018 dB and high-register −0.010 dB, while HF/centroid and the late/early tail proxy stay essentially flat. Debug 12-voice p50/p99 is 5.08/7.40 ms. This is a conservative engineering bridge-coupling proxy, not a measured per-key bridge admittance.

- **Piano 24-Mode Soundboard Bank** — expand the shared whole-body bus from 16 to 24 soundboard modes while keeping the Phase 19 Bank/Chabassier anchors and adding eight interpolated 300–1940 Hz fill modes (below 250 Hz remains six modes; mid/high becomes 18). Frequency, Q and stereo weights interpolate adjacent anchors and remain normalized per side; this is an engineering density fill, not a new measured modal claim. The 120-case v70 reference remains within tolerance (0.656 dB range, 0.280 dB adjacent, 0.235 true peak); total-output LUFS changes by at most 0.081 dB per key, HF/centroid stay nearly flat, and the body-only response fills the ~300 Hz gap. Debug 12-voice p50/p99 rises 4.55/5.99 to 5.31/7.43 ms, still inside the 10.67 ms block period; not a Release SLA.

- **Piano Same-Note Retrigger** — reuse the held voice for a repeated NoteOn on the same note/channel instead of releasing it and allocating again. Preserve the Magic Circle oscillator phase and residual string energy, absorb the old energy by 50%, and retrigger the hammer, contact, diffusion, glide and ADSR paths; NoteOff identity and the whole-body key count stay on the same voice. An 8-strike v41/v70/v98 probe stays bounded (full true peak 0.0871/0.1599/0.2301, below the single-strike 0.236 baseline), the 120-case Phase 40 baseline is unchanged, and Windows Debug CTest passes.

- **Piano Velocity-Dependent Two-Stage Decay** — scale `slowWeight` +15% at v41 and −15% at v98, linearly across 41–98, while L1 normalization keeps the strike total unchanged. The 120-case v70 baseline remains within reference tolerance (0.649 dB range, 0.276 dB maximum adjacent step, 0.235 true peak); the 1.1–1.3 s / 0.1–0.3 s RMS ratio rises 7.3% on average at v41 and falls 7.5% at v98, with v70 essentially unchanged (−0.15%). No per-key tables or `fastDecayRatio` changes.

- **JUCE 9.0.4 Upgrade** — pin the JUCE submodule to the 9.0.4 patch release. It brings Windows MIDI disconnection fixes, WASAPI and MessageManager/Timer corrections, VST3 hosting fixes, high-DPI window placement fixes, and the malformed String security patch. The MP3, Opus, and WebP codecs that JUCE enables by default from 9.0.2/9.0.3 are disabled because Devpiano only exports WAV and ships no WebP assets.

- **Piano Same-Partial Phase and String-Count Scale** — start all strings of a partial in phase while keeping cross-partial phase dispersion, retire the 80–100 phase taper and `unisonScale`, and use a fixed `1/N` average string-count scale selected from the 35/36 and 47/48 boundary audit. The 42-1b baseline narrows the full-key v70 K-weighted range from 11.95 dB to 8.07 dB, removes the C3/C4 late/early bloom, and attributes the 96–108 adjacent-semitone zigzag to the fixed three-tap lid.

- **Piano Lid Allpass Diffusion** — replace the fixed three-tap feedforward lid comb with a two-stage series Schroeder allpass diffuser (141/48000 and 507/48000 s) plus a 10% unitary stereo scatter. Full-open remains magnitude-flat; half-stick and closed keep 6.5/2.6 kHz low-pass and higher feedback. The 96–108 maximum adjacent K-weighted step drops from 2.52 dB to 0.12 dB, the full-key v70 range narrows from 8.07 dB to 7.00 dB, and the delay line now covers up to 384 kHz under the whole-body bus tail budget.

- **Piano High-Note Hammer and Soundboard** — add a hardness-scaled hammer cutoff floor `max(2.5/Tc, (1.8 + 2.6 h_contact^2) f1)` and raise the wet spruce-soundboard low-pass from 4.2 kHz to 8 kHz. C7/C8 `feltFilter(f1)` recovers to 0.773/0.794/0.820 at v41/70/98 while staying monotonic; the 96–108 maximum adjacent K-weighted step remains 0.17 dB and no limiter or soft-clamp hit occurs. The L1 partial normalization and final register curve remain for 42-4/42-5.

- **Piano Low-Register Spectrum** — raise `maxPartials` to 36 and split the low partial budget into 36/28/18/14/8/6 bands, add the stateless radiation efficiency `f/sqrt(f^2+70^2)`, soften the A0 rolloff from 1.20 to 0.90 with a smoothstep return by `keyPos=0.45`, and tighten the low `tcBase` from 3.0 to 2.2 ms. The full-key v70 K-weighted range narrows from 7.03 dB to 5.75 dB; 35/36, 47/48, 59/60 and 71/72 boundaries stay within 0.68 dB, 96–108 stays at 0.17 dB, and no limiter or soft-clamp hit occurs. The 8-voice Debug dense sequence rises from 2.26 to 2.51 ms/block average (6.42 ms max); the low-bass stress probe is 3.40 ms average / 8.42 ms max.

- **Piano Equal-Power Stereo Pan** — replace the linear `sqrt2` pan gains with equal-power `cos/sin` of `directPan * pi/2`, computed once in `startNote` through `boundedSinCos`. The center stays at 0.7071 and the A0/C8 endpoints lose the old +1.73 dB power bulge (A0 -1.68 dB, C1 -1.48 dB, C8 -1.74 dB at v70). A small L1/L2 comparison retained L1: L2 raised LUFS by up to 10.9 dB, reached True Peak 0.98 and produced 892 limiter hits; L1 + equal-power stays at True Peak 0.383 with no limiter hits. The existing anchors are intentionally left for the following 42-5 recalibration.

- **Piano Register Voicing Recalibration** — recompute the eight K-weighted register anchors from the 42-4 88-key baseline to `+5.8/+3.0/+1.2/0.0/+0.2/-0.2/-3.0/-2.5 dB` at A0/C2/C3/C4/C5/C6/C7/C8. Final 42-5 objective acceptance: full-key v70 range 0.619 dB, C2–C7 core range 0.541 dB, all 87 adjacent semitones within 0.210 dB, 96–108 within 0.112 dB, 16 representative keys at v41/70/98 within 0.622/0.570/0.544 dB, True Peak 0.236 and zero soft-saturation/limiter hits. Phase 42 objective acceptance is complete and awaits user listening sign-off.

- **Piano Whole-Body Bus** — move the 16-peak soundboard, 8 kHz spruce filter, 12-class sympathetic pool, lid, perspective and their tail budget from every `PianoSynthVoice` and `PianoPedalAcoustics` into one heap-owned `PianoWholeBodyBus` on `BuiltinSynthesiser`. All voices add dry stereo and a wet body/sympathetic drive into a preallocated 3-channel scratch; note-key open/close events feed the single pool, enabling cross-note sympathetic resonance. Single-voice stopNote no longer resets the bus; only Panic, hard all-notes-off, per-channel CC120 with no other active voice, sample-rate reprepare and rebuild clear it. The 43-1 88-key baseline is unchanged from 42-5 (0.619 dB range, 0.210 dB maximum adjacent step, 0.236 True Peak); the 8-voice Debug standard sequence drops from 2.51/6.42 ms to 1.69/3.66 ms and the low-bass stress from 3.40/8.42 ms to 2.44/5.35 ms. `PianoSynthVoice` shrinks from 38,752 to 4,696 bytes; the unique bus is 34,112 bytes.

- **Piano 12-Voice Polyphony** — raise realtime and offline Piano voice counts from 8 to 12 while Sine keeps its existing configuration. The same 32-NoteOn dense sequence now reaches 12 active voices and reduces steals from 24 to 20; MSVC Debug standard timing is 2.37/6.71 ms average/max and the low-bass stress is 3.11/7.83 ms. A 16-voice probe reached 9.73 ms maximum on the low-bass stress (about 91% of the 10.67 ms block period), so it was not adopted. Tests and docs now use the 12-voice configuration.

- **Room Reverb Stereo Early Reflections and FDN** — replace the mono-input 8-comb/4-allpass Schroeder-Moorer room with stereo early-reflection taps (7.1/11.3/17.9/23.3 ms) and a 4x4 normalized Hadamard feedback delay network with per-branch one-pole damping. Delay and tap lengths scale with sample rate; the dry/wet mix uses boundedSinCos constant-power gains and exact wet=0 bypass. Measured 48 kHz relative -60 dB tails are about 0.58/1.50/2.63 s for Studio/Chamber/Concert Hall, the left-only impulse retains a non-zero right reflection with correlation near zero, and the silence gate reaches exact zero without denormals.

- **NY Steinway D Classical Style** — add a parameterized style with a non-zero three-anchor HammerVoicing (pp darker, ff brighter), full-open lid, and Concert Hall at 0.18 wet. Phase 44-3 later refined the wet to 0.09 to keep the room-inclusive high-treble register smooth. The calibrated C4 HF power at v41/70/98 is -61.85/-39.91/-29.69 dB versus the reference observation of -60.04/-40.73/-28.24 dB; the measured v41-to-v98 span is 32.16 dB versus 31.8 dB. Sixteen representative keys at v70 span 0.955 LUFS, v98 true peak is 0.235 with no limiter hits, and Standard remains the neutral default. Style identity now includes reverb space/wet so manual room changes show Custom.

- **Wood Knock Modes, Shared-Bus Precursor, and High-Treble Residual** — replace the 3 ms white-noise crack and dual-sine click with three key-position-modulated damped wood modes (about 1.6–5.4 kHz, 4–10 ms, table sine only, no allocation). Route the low-bass longitudinal precursor into the shared `PianoWholeBodyBus` drive instead of the dry signal, at 0.65 gain. Add a 0.00030 fundamental-only residual detune at MIDI 100–108 with a residual string-sum scale of 0.38; notes 96–99 keep the previously approved detune trend. Standard now spans 0.65 LUFS over all 88 keys at v70; NY spans 0.917 LUFS. The maximum 96–108 adjacent step is 0.275 dB Standard and 0.467 dB NY, C4 HF span is 5.79/32.24 dB, and True Peak stays at 0.236/0.242 with zero limiter hits. Debug 12-voice plus FDN timing is 2.70/3.43 ms average and 7.05/9.41 ms maximum, about 8% above the 44-1 average with no policy change.

### Fixed

- **Keyboard Playback During Window Move/Resize** — poll physical key state from a dedicated 16 ms timer while the Windows native move/size modal loop is active. Windows dispatches no `WM_KEYDOWN`/`WM_KEYUP` inside that loop, so notes started during a drag were lost and keys released during a drag stayed held. The sizing poll uses the same identity-locked binding path, also covers the pedals and real-time modifier keys, reconciles once more when the loop ends, and works for both edge resizing and title-bar moving.

- **Piano High-Treble Release, Lid Timing and Dead Code** — skip the ADSR release gate for undamped MIDI > 88 keys so C8 and above decay naturally and release their voice slots, while `allowTailOff=false` keeps hard-stop/Panic behavior. Normalize piano-lid reflection taps from 141/344/507 at 48 kHz to the active sample rate, raise the delay line to 4096 samples for 384 kHz, and remove unused piano note-parameter fields and test-only helpers.

- **Piano Mechanical Transient Gain** — decouple hammer and damper transients from `unisonScale` and the string register curve; a shallow independent mechanical curve keeps A0/C8 action noise present while removing the C3/C4 click boost.

### Removed

- **PR-Agent AI Review Workflow** — PR review now happens locally before a branch is pushed, so the GitHub-side reviewer no longer earns its API cost. Delete `.github/workflows/pr-agent.yml`, the repository-level `.pr_agent.toml` that only that workflow read, and `docs/guides/pr-agent.md`; drop the corresponding index and roadmap references. The repository secret `KIOSAPI_API_KEY` and any required-check entry must be removed from the GitHub repository settings separately. Historical release notes below keep their original wording.

## [1.5.0] - 2026-10-25

### Added

- **Finite Configurable WAV Export Tail** — export now appends a default 6.0-second tail, configurable through `WavExportOptions::tailSeconds` in the closed 0–30 second range for built-in, plugin and dual-layer paths. Zero disables the tail while file length remains deterministic. The current UI uses the default and has no duration control.

- **Windows Mirror Test Entry** — `./scripts/dev.sh win-test` syncs the Windows mirror, configures `BUILD_TESTS=ON`, builds `devpiano_tests` and runs CTest. `--name` / `--category` target suites, and `--` forwards CTest arguments. The Linux/WSL `./scripts/dev.sh test` path is unchanged.

### Changed

- **Piano DSP Component Extraction** — move main-string, mechanical-transient, pedal, lid, resonance and note-setup logic into dedicated components while the voice retains note identity, ADSR and overall output ownership. Algorithm, parameters, voice count and tail policy are unchanged.

- **Piano Register Loudness Rebalance** — raise low-register anchors and make C5/C6 neutral to better match the measured loudness contour; C7/C8 anchors remain unchanged.

- **JIVE v2 Selective Port and Runtime Pruning** — adopt the retained v2 value/property/object, layout and text behavior; remove unused View, Label, Event and ComboBox option paths; organize core sources into `values/`, `geometry/`, `style/` and `layout/`.

- **JIVE Layout Convergence and Caching** — add build-time layout guards, container dirty/constraint tracking, bounded Flex/Grid item caches and TextLayout caching. Flex `gap` now applies only between adjacent items, including the binding palette.

- **JIVE Static Analysis Fixes** — qualify dependent transition calls, snapshot transition state before owner replacement, collapse duplicated text reflow and remove redundant float casts.

### Fixed

- **JIVE Review Regressions** — keep transition owners alive during progress callbacks, detach destroyed nested objects, notify consumers when a transition is removed, invalidate caches on animated box-model inputs, normalize padding constraints, remeasure shrunken containers, reflow on word-wrap or reading-direction changes, and preserve style state during live mutation.

- **WAV Take-End Release** — replace the automatic All Sound Off panic with identity-tracked NoteOffs and CC64/66/67 pedal release at the take end. Explicit in-take panic and layer/endpoint hard stops remain unchanged.

- **Whole-Piano Pedal Lifecycle** — keep pedal ownership and rendering valid across whole-piano and double-buffer paths, including perspective and offline rendering.

### Known Issues

- Third-party VST3 plugins run in-process; vendor crashes or permanent `processBlock` hangs are not isolated, and cooperative cancellation can complete only after the call returns.

- Third-party JUCE VST3 hosting retains its framework SpinLock/CriticalSection behavior and 2048-event per-block limit.

- Linux/X11 still cannot reliably lock window size through `setResizable(false)` plus resize limits because the JUCE backend overwrites size hints.

- The 8-voice single-core CPU ≤0.7% figure remains an SLA target; this release does not certify it on all hardware, commercial plugins, or physical audio devices.

## [1.4.0] - 2026-10-21

Performance practice tools, fixed dual-instrument layers, keyboard zones and three-pedal control, calibrated piano tuning and voicing, and current-format persistence hardening.

### Added

- **Qwerty Performance Workspace** — add a five-row performance visualizer, fixed layout-group switching with note-off identity preservation, 12-TET pitch-class harmony color projection across QWERTY and piano views, transient-modifier HUD feedback, typing-cadence dynamics and velocity humanization, and sample-accurate syncopated legato pedal scheduling.
- **Practice Timeline and Chord Guidance** — add a sample-accurate metronome with visual beat pulse and Tap Tempo integration, real-time chord recognition with a fading HUD badge, MIDI A-B loop practice, and routed MIDI note identity through playback and capture.
- **Crash-Safe Instrument Scan Persistence** — persist instrument scan state and expose stable instrument endpoints across restarts while preventing partial or corrupt state from replacing the previous cache.

- **Windows GUI Automation and Evidence Governance** — register the verified windows-mcp server (v1.3.28, stdio, pinned cwd) for native Windows GUI verification with a per-tool approval matrix, document its WSL2 cwd constraint, failure handling, and upgrade/rollback path, and archive Phase 38/39 and Windows-MCP batches into a per-file SHA-256 indexed evidence root outside the mirror tree.

- **Calibrated Piano Tuning and Passive Duplex** — anchor the actual first partial to A4, add switchable model-specific octave stretch and bounded main-string-driven non-speaking resonators, and preserve the original note/channel through passive tails.
- **Saved Acoustic Piano Styles** — provide Standard, Bright, Warm, Intimate, and Vintage settings, derive Custom from actual values, and persist tone, stretch, and Duplex controls across current presets, settings, Takes, and builtin WAV rendering without changing keyboard or plugin domains.
- **Three-Velocity Hammer Voicing State Integration** — persist the 41/70/98 anchor deltas through settings, presets, Takes, realtime snapshots, and builtin/offline WAV rendering, with strict malformed-data rejection and lock-free snapshot publication. Factory anchors are neutral following accepted timbre recovery; raw anchor controls are not added to the main surface, and explicitly stored non-neutral values retain their current semantics without migration.
- **Realtime Callback Probe and Controlled Listening** — add an import-hook probe with positive-call self-checks covering attack, snapshots, dense input, polyphony, stealing, Panic, sample-rate re-prepare, and recorded playback; across tested test-harness scenarios the callback closure remains allocation-, lock-, and library-trig-free, with timing variance exceeding any anchor overhead without claiming an absolute zero-cost guarantee. Ship a same-MIDI listening package and UI playback/export verification without claiming a Release CPU SLA.
- **Keyboard Zones and Three-Pedal Performance** — add fixed main-keyboard and main-plus-keypad layouts, independent keypad identities and binding capture, saved musical regions, and CapsLock sostenuto with original-channel pedal release.
- **Fixed Piano + VST3 Layers** — share canonical input across two fixed instrument endpoints, save layer switches/gains, align actual reported sample latency, and mix before one master/reverb chain in real-time and independent offline rendering. Missing required plugins fail without replacing existing WAV targets.

### Changed

- **Continuous Register Loudness Voicing** — add a fixed eight-anchor dB curve (A0 +6 dB through C8 -4 dB) at the piano voice output stage so bass, middle and treble share a continuous register balance without per-key gain tables, physical parameter changes or velocity-curve changes. The curve applies to note-driven body/resonance/Duplex output but not to pedal mechanical noise; it is an engineering voicing target, and the anchor direction was confirmed by the user's controlled listening on 2026-10-20.

- **Repository-Wide LF Enforcement** — require LF for every tracked text file, remove the Windows-only CRLF exceptions for solution and batch files, and gate CI on a fail-closed line-ending check.
- **Current-Code Documentation Alignment** — reconcile piano parameter provenance, neutral three-velocity voicing, fixed-layer/processed-mono diagrams, current-format state handling, build recipes and ADR boundaries; remove volatile engineering metrics while preserving physical/protocol constants, historical failures and unverified hardware/CPU limits.

- **Piano Timbre Recovery and Neutral Factory Voicing** — restore independent low/mid-register phases, converge treble phase differences continuously across the existing detune range, and constrain each note-wide excitation with an analytic unison power estimate so strings and hammer transients share one scale. Switch the factory three-velocity voicing to neutral anchors, drop the retired factory calibration values without a compatibility layer, and retain the repaired 95/96 transition. The user confirmed the recovered timbre by listening and smoke testing, and separately confirmed that the neutral default's 41/55/70/85/98 relative loudness hierarchy is sufficient; the Brightness default and file formats are unchanged.

- **Verified v3 Method Evidence Binding** — bind the consumed post-repair qualification and its registration to the active draft, and verify current-source matching through the real PCM-free native Windows `--check-plan`. Preserve blocked reference/formal gates, sealed inputs and historical verdicts without new measurement, fitting, role execution or seals.

- **Qualified Post-Repair Synthetic Method** — complete the separately approved finite qualification once with consumed controls and same-seal evaluator regression. Verify real admission, expected refusal/abstention, exact frame-end boundaries and comparison/repeat obligations; preserve raw PCM, window records and immutable source/seal/consumption evidence. Qualification is limited to the registered synthetic domain and does not release reference-origin or formal-validation gates.

- **PCM-Free Native Preparation Gates** — verify real registration acceptance against pinned source and Windows dependency identities, preserve lossless Unicode stdout/stderr capture, and exercise unauthorized qualification/development entry refusal without role output, PCM or seals. Keep the registered scientific inputs and historical verdicts unchanged; require separate approval for the complete one-shot qualification.

- **Prospective Post-Repair Qualification Coverage** — register fresh finite coverage for the observer-window input contract, including exact-end and one-sample-overrun boundaries. Exclude consumed qualification, developer and regression inputs without treating seeds, gain, origin or phase alone as fresh tonal evidence; preserve the original budgets and keep static review, actual preparation and one-shot execution approval separate.

- **Registered Observer Window Refusal** — distinguish preregistered out-of-frame input refusal from acoustic abstention before candidate extraction. Preserve requested bounds without clipping or padding, enforce complete window records and real input sizes, and keep valid-window observer errors as hard failures. Verify the real developer paths without changing the shared observer, numeric budgets or consumed qualification verdicts.

- **UTF-8-Gated Finite Qualification** — verify native Windows Unicode stdout/stderr capture before consuming the exact input seal, then execute the separately approved full synthetic qualification once. Preserve failed frame-boundary observer results despite correct PPA refusal, raw PCM and complete accounting without rescoring, replay, parameter changes or release of reference/formal gates.

- **Bounded Candidate and Structural Family Guards** — cover low-note fundamentals without changing higher-note candidate bands, and share whole-family refusal of resolved components and explicit coherent/multicomponent ambiguity even when those partials are excluded. Preserve ordinary information abstention, original numeric/timing budgets and comparison policy; verify registered development paths without replaying qualification, changing historical verdicts or granting current-method qualification.

- **Single-Use Changed-Method Qualification** — execute the separately approved complete A5 synthetic role, consumed controls and same-seal evaluator regression once after recording the authorized registration identity. Preserve the failed qualification, all raw PCM/observations, exact source seal and consumed marker; retain low-note admission misses and extra-mode false admissions without tuning, replay or replacement, while keeping baseline evidence, production parameters and reference/formal gates unchanged.

- **Runner Preparation and Exact Comparison Obligations** — separate boolean development permission validation from actual role authorization, require complete unique pair/member declarations, and enforce preregistered base/comparable/nonbase counts against the existing comparator output. Preserve real comparison results while blocking qualification on mismatches; verify old regression controls, actual preparation acceptance and unauthorized-entry rejection without generating new role data or granting an execution seal.

- **Prospective Changed-Method Qualification Coverage** — preregister fresh bounded synthetic conditions with all execution permissions false, audit role/recipe separation without generating or inspecting PCM, and distinguish positive independent pairs from consumed regression controls. Preserve the real preparation CLI rejection and require separately approved runner permission/output-contract closure before any one-shot qualification approval; keep baseline evidence, production parameters and reference/formal gates unchanged.

- **Layered Method Evidence and Monochord Comparison** — authenticate completed qualification artifacts, consumed markers and original source snapshots in the existing evaluator; distinguish valid baseline evidence, changed current dependencies and v3 readiness without replaying qualification. Admit low-partial candidates for the frozen monochord design only after both complete families pass, while preserving multistring exclusions, mixed-family rejection, numeric budgets and timing. Verify separately registered development/regression paths; retain the original proposal in its verified archive and keep reference capture and formal execution blocked.

- **NoteOn-Relative Metrology and Independent Qualification** — require explicit, WAV-bound event coordinates, preserve exact sample windows and per-window failures without relabelling absolute diagnostics, and execute one explicitly approved complete synthetic-method qualification under an exact registration-plus-five-source seal. Retain the consumed seal, all raw outcomes, mandatory evaluator regressions and complete read-only review; qualify only the registered synthetic domain, preserve historical failures, and keep reference-origin certification, capture, production B changes and v3 execution separate and blocked.

- **Comparable Frequency and Event-Timed Render Preparation** — separate stationary-line admission from conditional carrier diagnostics, render the authenticated MIDI timeline with sample-offset note release through the unchanged Windows Debug synth, reject stimulus/output overwrites, and inspect a blocked v3 protocol draft without capturing references, freezing acceptance or changing production B.

- **Independent AM Envelope Study** — preregister disjoint synthetic development and qualification roles, fit conditional AM envelopes on an early segment and predict untouched raw samples, and preserve static single-component gates. Verify the observational equivalence of AM and coherent triplets without promoting envelope/carrier estimates to physical B evidence, changing prior verdicts, capturing references or freezing v3.

- **Sampled Partial Observer and Independent Qualification** — correct low-order matching initialization, retain per-window/stage failures and raw candidates, and share a bounded damped-component observer across research consumers. Separate synthetic development and qualification roles, measure conditional frequency intervals and false admissions, and preserve the static B objective, production parameters and historical verdicts; method implementation alone does not authorize v3 capture or certify source identity.

- **Bounded Reference Metrology Qualification** — enforce observed reference-family prediction gates and complete disjoint unit accounting in the research evaluator, protect frozen tool identities and prior outputs, and exercise independent synthetic dynamic-range, decay and unresolved-mixture controls. Retain failed qualification and consumed-data diagnostics without adopting candidate SNR/window defaults, retuning production B, capturing new references or revising historical verdicts.

- **Independent Tuning and Safety Acceptance** — verify the frozen piano baseline through actual Windows Debug rendering: A4 and interval tuning, full-key pitch order, held-note ownership, the nominal zero-stiffness harmonic limit, three-rate numerical safety, passive Duplex bypass and sampled sympathetic tuning/decay. Keep production parameters and the inconclusive external-reference verdict unchanged; no new reference capture, physical-piano equivalence or hardware/CPU certification is implied.

- **Bounded Inharmonicity Acceptance** — freeze the current B table at 17 measured anchors plus two literature-extrapolated nodes, stop adding training anchors, and limit further work to one explicitly authorized independent validation batch. Failed or inconclusive acceptance preserves the table and thresholds without automatic retuning or replacement capture; historical verdicts remain unchanged. Correct the generic evaluator's already-registered comparable-partial boundary for MIDI 72-95 without changing B or error thresholds.

- **Interp-Training Anchor Expansion** — admit notes 26/52/57 as measured B anchors (26 under the v41 weak-velocity policy matching the 21/24/28 low-region precedent; 52/57 as all-passing-family medians from the 36-unit interp-training capture; dual-rate within 0.112%), resolving the 24-28 section's V-shaped measured profile (D1 lowest) and subdividing 48-60 into 48-52-57-60. The 24-28 segment bias against consumed comparisons collapses from +7.7%/+7.9% to -0.45%/-0.19% and 48-60 narrows from +7.6% to +3.9% max, while the stretch chain moves at most 0.303 cents on 21-68 and stays bit-identical above. Full-key regression recovers the non-beating B within 0.17% and the stretched f1 within 0.043 cents at both rates; full CTest passed with no failures. Subsequent consumed validation and the inconclusive external-reference closure are recorded in the current iteration.

- **Trial-Constrained Reference Validation** — close the unavailable 96 kHz treble96 capture route under the Standard Trial-only resource boundary; register 48 kHz midfill for notes 25/27/49/51/64/74, while keeping the treble literature extrapolation explicitly unverified and all acoustic acceptance thresholds unchanged.

- **Literature-Anchored Treble Stiffness Bounds** — replace the unsourced 85-108 model upper bounds with the high-bridge slope extrapolation from the measured C6 anchor (ln B 0.0926 per key = 3.04x per octave; Young 1952 / Rigaud-David-Daudet 2013), giving B(96) = 9.614857e-3 and B(108) = 2.920995e-2; recalibrate the duplex coherent-band edge cases to note 102's last partial and record the corrected C8 stretch at +35.9 cents (previous +106.0). Full CTest passed with no failures, and the full-key regression recovers the corrected chain within 0.005 cents (table-fixed f1) and 0.07% (non-beating B). Regression does not certify successful external-reference calibration.

- **Measured Inharmonicity Anchor Table** — replace the two-segment model B table with 14 measured anchor keys (21/24/28/33/36/40/43/45/47/48/60/69/72/84, official-reference partial-ratio medians, family spread <=0.87%), interpolate in log space with the retained model upper bounds above C6, and drop the G#2 +43% bridge step falsified by measurement. Full-key recovery is backed by landed data (anchor non-beating-subset B within 0.1077% across 12 keys x 2 rates, dual-rate within 0.0044%, independent holdout within 2.912 cents). The consumed sealed validation was re-evaluated once with the corrected method (independent holdout split and a frozen normalised partial-ratio criterion, amendments 1-2): 12/34 units pass — notes 39/63 exact, 26/50/77 small deviations, 86 (no-measurement model-upper segment) large; constants retained, criteria not relaxed, and new validation data must be registered before re-review. The closure also archived the still-temporary originals (full-key renders, recipes, CTest logs, first-pilot failure scene) with a missing-corroboration register.

- **Approved Evidence-Tree Cleanup** — delete batch originals and rebuildable third-party runtimes only after per-file SHA-256 re-verification against the evidence index, in three human-approved batches (8782 files / 2.91 GB, matching the survey total); return `build-win-msvc` to a pure build workspace that `win_clean_guard` now passes, and migrate the sole unarchived asset (Task 39-2 official trial installer with its extraction records) into the pianoteq9 research archive before removing the last `G:\` root directory.

- **Constrained Inharmonicity Calibration Preflight** — exercise independent Windows spectral fixtures and actual production tuning/identity/low-rate consumers, preserve new controlled reference observations and runtime-state limitations, and reject unsupported anchors without changing B, octave stretch, file formats, or the unopened validation set.

- **Sealed Acoustic Evidence and Research Feedback** — preserve original MIDI/WAV and reconstruction inputs in ignored local pianoteq9 archives, deposit portable reference results and provenance, and reconcile upstream claims with the Task 39-1 evidence. Exercise a read-only reference recomputation entrypoint while preserving production DSP and file-format boundaries.

- **Traceable Piano Acoustic Baseline** — record a Windows Debug production-export baseline, fixed spectral/envelope definitions, decoded MIDI and artifact hashes, held-out observations, and conditional reference admission. Distinguish mixed unison peaks, amplitude/power fits, and unknown historical rendering settings without changing DSP, tuning constants, or file formats.

- **Phase 37/38 Archive and Phase 39 Planning** — preserve completed tasks, acoustic baselines, consumer evidence, verification limits, and follow-on fixes; switch the active iteration to evidence admission, constrained inharmonicity calibration, three-velocity voicing, state/render integration, and realtime verification. Outline Phases 40–42 and repair historical evidence links without implementing new DSP or changing file formats.

- **Current-Format Development Cutover** — require integer v2 presets and integer v4 native performance files, including metadata reads. Takes store final sounding identities; native playback and WAV/MIDI export no longer reapply input transposition or routing. Reject old event semantics without migration while preserving files and sessions.
- **Lean Development Policy** — establish KISS/DRY/LOD/YAGNI, clean cutovers, risk-driven testing, minimal documentation updates, and proportionate Windows Debug verification in `AGENTS.md`.
- **Risk-Driven Test Pruning** — remove declaration/copywriting snapshots, setter/getter and option-forwarding echoes, misleading allocation/render self-oracles, and duplicate round-trips. Retain performance identity/timing, current-format admission, numeric bounds, lifecycle, transactional file/session protection, and real audio/WAV behavior; keep allocation measurement separate from event-count assertions.

- **AUDIT-004 Review and Localization Policy** — archive the completed software remediation phases with reproducible consumer inputs; reconcile the audit against recorded evidence without erasing the initial baseline or claiming hardware certification. Accept ADR-015 for complete localized messages and category-specific punctuation; schedule the existing-call migration as a small iteration, not an implemented formatter.

- **Complete Localized Message Templates** — adopt full sentence templates with `{0}` placeholders across preset delete/overwrite confirmations, save/rename/delete status toasts, count-in counters, export notifications, key bindings, and plugin statuses; clean up obsolete string fragments in `zh_CN.loc` and enforce single-pass parameter substitution without recursive expansion.
- **Synchronized Active Feature Documentation and Compatibility Statements** — align current feature contracts with integer v2 presets and integer v4 performance files, trimmed non-empty UUIDs, canonical reverb identifiers (`concert_hall`), localized message templates, fixed 2.0s WAV export tails, and VST3 host boundaries while preserving historical audits and archives.
- **Documentation Maintenance Surface Streamlining & Deduplication** — enforce the anti-drift policy across active reference documentation and ADRs; replace volatile engineering metrics (specific assertion counts, test case quantities, source line counts, and build durations) with stable qualitative invariants. Consolidate duplicate current status recitals across feature documents to single source of truth references in `roadmap.md`, while preserving historical audit reports and archives unchanged.
- **Header Include Decoupling & Regex Elimination** — replace `std::regex` in `jive_TimeParser.h` with a zero-dependency deterministic string scanner and remove `#include <regex>`, eliminating recursive template instantiation overhead across JIVE UI compilation units.
- **Phase 36 Archive and Phase 37/38 Planning** — preserve the completed Phase 36 task and verification record, and revise the follow-on tasks, dependency schedule, and acceptance for piano tuning/passive resonance, keyboard zones, three-pedal control, and fixed dual-layer performance. This is a documentation-only change, not a runtime feature implementation.

### Fixed

- **Acoustic Work-State Restoration Across Restarts** — restore the last active preset's identity, mapping and display while retaining the persisted acoustic work state for brightness, hammer, resonance and the remaining preset acoustics. Explicit preset loading still applies its full acoustic configuration, and startup never rewrites preset files.

- **Register-Independent Pedal Resonance Shock** — apply register voicing to the note drive before it enters the shared sympathetic pool, leaving CC64 mechanical shock unscaled in active and idle rendering. Preserve note-body and Duplex voicing, and cover mono/stereo pedal output after immediate stops and natural releases.

- **Bass Longitudinal Precursor Level and Boundary** — stop applying the unison-string phase-compensation gain to the independently generated longitudinal precursor, which made low-note attacks dominate as a pitched high-frequency ping, and fade that precursor continuously from MIDI 48 through 55, reaching zero at MIDI 56 instead of switching it off between adjacent semitones. Hammer and crack excitation keep their existing source scale; the new fade is an engineering voicing boundary rather than a measured physical cutoff.

- **Safe MCP Server Disable Procedure** — document `"enabled": false` or complete entry removal instead of JSON comments, which invalidate the entire configuration and hide its other servers.

- **Complete Deferred Settings Snapshots** — preserve hammer voicing in model copies so first and replacement debounced saves retain non-neutral anchors independently of later source edits.

- **Evidence-Safe Windows Build Cleanup** — classify files and directories separately, allow only explicitly named generated state files instead of generic data suffixes, and refuse standalone evidence, user CMake presets, and linked entries unless explicitly overridden.

- **Bounded Realtime Hammer Voicing Reads** — try each pending atomic voicing snapshot once, retain the previous complete audio value and retry on a later block when publication is in progress, and keep message-thread recording captures independent of audio-owned state.

- **Mixed-Family Metrology Admission** — preserve detected companion-component evidence when a partial is excluded, stop static-subset fitting for mixed families, and independently reject all observed mixed candidates at the family gate. Keep missing/ambiguous-only positives and the registered budgets intact; verify the complete development matrix without consuming independent qualification or revising prior verdicts.

- **Windows Build Directory Cleanup Guard** — require a fail-closed pre-delete guard before `--clean-win-build` removes the mirror build directory: resolved path identity under `/mnt/<drive>/...`, exact direct-child build root names, symlink rejection, and known-build-artifact-only contents; evidence or unknown entries block deletion unless `--allow-non-build-assets` is given explicitly. Isolated regressions in `scripts/tests/win_clean_guard_test.sh` cover path rejection and evidence protection.

- **Consistent Piano Oscillator and Excitation Contracts** — admit partials against the highest detuned frequency and the Magic Circle epsilon ceiling, initialize fixed-frequency components at unit amplitude, and advance the string-only contact-release envelope. Retain the full nominal L1 excitation budget without redistributing pruned weights; seal a separate post-fix production baseline without changing B, octave stretch, or file formats.
- **Processed Mono Audio Consumers** — downmix both processed channels after lid/perspective and shared Room rendering across voices, realtime output, builtin WAV, and plugin/fixed-layer WAV; preserve stereo sources and passive tails instead of dropping the right channel or bypassing acoustics.

- **Stable Keybed Vertical Position** — reserve the horizontal scrollbar thickness in `KeyboardViewport` so the virtual piano keybed no longer shifts up and down while the window width is dragged across the scrollbar threshold.
- **Numpad Double-Height Keys** — draw numpad `Num +` and `Enter` as one vertically-double-height key each (`heightWeight = 2.0`, symmetric with the horizontal `Num 0`), instead of registering the same physical key in two consecutive rows and rendering it as two stacked half-height buttons.
- **Continuous Duplex Release Tails** — retain shared lid and perspective filter state while passive resonance continues after the speaking string stops; prevent rendering-partition-dependent tail truncation while preserving immediate-stop and voice-reuse resets.
- **Matched Offline Reverb Startup** — submit initial wet/space values before preparing both offline paths, removing an audible onset mismatch; retain a production Piano snapshot callback/WAV regression within 16-bit quantization.

- **One-Time Performance Identity and Endpoint Ownership** — remove repeated snapshot transposition; retain original NoteOff/FIFO identities and live/file last-holder semantics per actual endpoint. Clear disabled/replaced layers, restore channel-specific pedals before fresh attacks, and prevent old delay history or disabled notes from reappearing.
- **Keyboard Pedal Documentation** — remove the incorrect claim that switching layout groups resets the soft pedal; retain the Panic reset contract without changing performance behavior.
- **Content-Sized Dialogs and Consistent Footers** — fit preset, binding, metadata, and export dialogs to their rendered content; preserve a 28 logical-pixel bottom inset with full-height actions across scaling. Correct native-titlebar content sizing, wrap long confirmation names without clipping, and retain asynchronous confirmation and cooperative export cancellation.
- **Verified Consumer Contracts** — align active documentation with permanent preset identities, native v3 snapshots and legacy admission, app-global transpose, single-track MIDI export, bounded diagnostics, and cooperative plugin cancellation; retain explicit hardware and vendor verification limits.

- **Bounded Session Diagnostics** — rotate active and single-backup logs within a combined 512 KiB budget; retain UTF-8 boundaries, report file-sink failures, and keep complete debugger output.
- **Raw MIDI Velocity Traces** — report integer velocities without multiplying by 127 and preserve velocity-zero NoteOn-as-NoteOff semantics.
- **Strict Declarative UI Facade** — encapsulate live style refresh and modal initialization/confirmation in ViewHost; remove raw GuiItem escape APIs and use granular modules in the application icon header.
- **Trustworthy Test and Static Gates** — remove translation/callback/assignment self-oracles, retain executed lifecycle regressions, and fix project compiler/static diagnostics without rule suppression or third-party edits.
- **Shared Performance Map Projection** — show the same final Group/modifier/matrix/followKey mapping on QWERTY and piano views; preserve configured input identities for clicks, binding edits, and per-key customization.
- **Mouse Routing and Binding Labels** — prevent observed playback/output channels from changing subsequent mouse routing and retain binding labels through settings, resize, and viewport updates.
- **Silent-Binding Priority and Bounded Fades** — keep zero-velocity bindings silent across physical and mouse input even with Shift or fixed matrix velocity; clamp fade coefficients to 0.50–0.99 and stop timers at the preview floor.
- **Live Corner Paths and Editable Song Notes** — rebuild rounded paths using the current radii and enable multiline Notes through the production ViewHost without making diagnostic lists editable.
- **Tuning and Lowest-Octave Boundaries** — support A4 400–480 Hz consistently across settings, presets, and built-in real-time/offline rendering; fix MIDI 0–11 scientific octave labels and solfege offsets.
- **Permanent Preset Identity and Migration** — assign RFC 4122 v5/v4 UUIDs to PerformancePresets; preserve identity across renames and autosave, migrate unambiguous legacy names, and reject duplicate identities.
- **Embedded Performance Preset Snapshots** — save immutable RecordedPreset tables in v3 .devpiano performance files; execute presets by recorded sample offset, and reject legacy numeric preset formats explicitly.
- **Segmented Offline Acoustic Parity** — apply acoustic snapshots, master gain, and room reverb at exact block-relative sample offsets in both builtin and VST3 offline WAV exporters.
- **Lock-Free Audio-Owned Builtin Synthesiser** — schedule voice allocation, sustain/sostenuto/soft pedals, and pitch bend without JUCE framework locks or dynamic allocation; support zero-length event processing.
- **Zero Real-Time Trigonometry Synthesis** — precalculate metronome beat coefficients in prepareToPlay and replace runtime trigonometric calls with wavetables and bounded polynomials across all owned audio DSP paths.
- **Message-Thread Visual Dispatch** — decouple audio rendering from UI listeners via atomic display bitmasks and bounded SPSC input queues; dispatch keyboard visual updates solely from the message thread.
- **Non-Allocating Geometry Fault Handling** — silence oversized buffers and unnegotiated channel configurations at block boundaries without runtime reallocation while logging atomic diagnostic counters.
- **Metronome Audio-Thread Start Synchronization** — moved phase reset and initial beat triggering into the audio callback, removing message/audio thread races.
- **Bass-Rooted Exact Chord Recognition** — prefer bass-rooted exact matches over higher-priority inverted matches, restoring C6/Cm6 detection.
- **Count-In Transport Cancellation** — cancel pending count-ins on competing transport or Take replacement actions so delayed recording cannot overwrite the current Take.
- **Bounded A-B Loop Cleanup** — disable effective loop ranges shorter than one scaled audio block to prevent repeated all-channel cleanup bursts.
- **NRVO-Safe Audio Test Fixtures** — construct borrowed audio block descriptors only after their owning buffers reach the caller, removing self-referential return values and dependence on optional named return value optimization.
- **Isolated File Test Ownership** — remove production default-path probes and use scoped temporary directories for log, preset, and acoustic settings tests without modifying real user data.
- **Default Chord Test Coverage** — register chord recognition under `DevPiano/Core` so the standard project test run executes the complete chord suite.
- **Transactional Export Replacement** — write MIDI and WAV exports to owned sibling temporary files, close writers before replacement, and preserve existing targets on rejection, cancellation, or I/O failure.
- **Protected Preset Renames and Restored Identity** — confirm independent filename collisions, preserve normalized same-file renames, roll back failed commits, and restore the active preset before immediate binding autosave.
- **Coherent Take File Ownership** — detach stale native-file bindings on recording/import replacement, rebind successful Save As operations, and reject delayed metadata or chooser completions for another Take.
- **Ordered Settings Persistence and Complete Snapshots** — successful synchronous saves supersede older scheduled writes; deep copies preserve practice settings and independent audio-device/plugin-cache XML.
- **Bounded Native Performance Admission** — validate JUCE-encoded MIDI lengths, payloads and frame shapes before decoding; reject invalid sample rates or timelines and stably normalize legacy event order without replacing the current Take.
- **Complete MIDI File Admission** — reject missing tracks, truncated events and malformed fixed-width metadata before JUCE accessors; preserve complete multitrack files with trailing CRLF and validated extension chunks.
- **Checked Export Timelines** — reject unrepresentable sample scaling, final-event and tail additions before opening WAV output; check MIDI writer tick limits and preserve existing targets on numeric rejection.
- **Guarded Instrument Mutation** — close editors and stop active audio callbacks before rescanning or rebuilding builtin voices, then publish the updated runtime UI state.
- **Block-Boundary Transport Commands** — apply playback speed, seek and Stop commands on the audio owner; preserve next-unrendered events across speed rounding and use quiescent structural transitions.
- **Cooperative Export Shutdown** — retain task, plugin and writer ownership until background rendering actually exits; keep cancellation and application quit asynchronous without timed thread termination.
- **Native Offline Plugin Mode** — declare non-realtime operation before preparing independent VST3 instances so offline setup and processing use the same mode.
- **Stable Plugin Description Identity** — select, load and restore plugins by description identifiers instead of display names; preserve duplicate-file discovery and metadata updates, and migrate only unambiguous legacy recovery names.
- **Locked Playback Note Identity** — pair overlapping attacks FIFO and retain final output identities across transpose, mask and device-rate changes; release merged outputs only after their final holder.
- **Paired Capture Pauses and MIDI** — close recorded notes and pedals at frozen capture boundaries, exclude paused performance, and preserve explicit rearticulation/release events during MIDI export and import.
- **Sample-Domain Transport Boundaries** — deliver exact final events before audio-owned completion, rebase active transport on device-rate changes, and restore channel program/bank/controller/pitch state before seek and loop destinations.
- **Full-Period Count-In** — start recording on the audio-owned downbeat after complete one/two-bar periods, including block-aligned boundaries, delayed UI polls, cancellation and device rebuilds.
- **Instrument-Owned Soft Pedal** — apply per-channel analog CC67 state before new builtin voices start, isolate reused voices and channel releases, and share the instrument owner with offline WAV rendering.
- **Consistent Sine Envelope Rates** — recalculate ADSR coefficients when the voice sample rate changes so realtime and offline terminal samples use the same time domain.

### Known Issues

- **Third-Party VST3 and Hardware Boundary** — JUCE's native VST3 adapter retains framework-level locking and bounded event conversion; vendor-specific plugin behavior, physical audio-device hot-plug, and force-kill/power-loss/OOM recovery remain outside certified coverage.
- **Linux/X11 Resizable Lock** — JUCE overwrites `WM_NORMAL_HINTS` during `setBounds`, so `setResizable(false)` cannot lock the window; the corresponding settings option has been removed and the window remains resizable.

## [1.3.0] - 2026-09-21

Modern audio defaults standardization (48000 Hz / 128 samples), Linux desktop integration with embedded application icon, realtime DSP denormal elimination, oscillator numerical stability guarding, status bar height invariant protection, and diagnostics logging infrastructure.

### Added

- **Modern Audio Default Standard (`48000 Hz / 128 samples`)** — aligned global baseline audio configuration across AudioEngine, AppState, SettingsModel, MainComponent, and PluginHost; provides responsive ultra-low latency (2.67 ms) while eliminating system-level fractional resampling jitter with automatic hardware fallback and a "Recommended" settings dropdown badge.
- **Linux Desktop & Application Icon Integration** — embedded multi-resolution PNG branding assets directly into `BinaryData` with runtime X11 `_NET_WM_ICON` property injection, FreeDesktop `devpiano.desktop` launcher specification, and automated desktop registration scripts for Ubuntu Dock and Alt+Tab legibility.
- **Diagnostics Infrastructure & File Logging (Phase 33)** — introduced `DevPianoLogger` dual-sink rolling file logger, dedicated settings diagnostics card with real-time log path inspection, and one-click "Open Log Folder" action across platforms.
- **Offline Room Reverb Parity** — wired algorithmic stereo room reverberation into the offline WAV rendering pipeline alongside a test event loop drain phase for bit-accurate offline export parity.

### Changed

- **Realtime DSP Performance & Denormal Elimination** — activated `juce::ScopedNoDenormals` across audio processing and voice rendering pipelines to eliminate x86 microcode traps; cached resonator channel weights, pruned inactive sympathetic resonance pool states, and clamped decaying envelopes below -140 dBFS.
- **MainComponent Solid Token Background** — simplified `MainComponent::paint` by eliminating obscured radial gradient computations in favor of a solid design token background.
- **AppState Architectural Decoupling (AUDIT-003 Phase B)** — decoupled `AppState` from `SettingsModel`, optimizing state snapshot construction and unit test isolation.

### Fixed

- **Magic Circle Oscillator Stability & Nyquist Limiting** — clamped oscillator step coefficients (`effEps`) to `[-1.995, 1.995]` and tuned partial cutoff threshold to 0.48x sample rate, eliminating numerical divergence on A#6, A#7, and F#7 while ensuring fundamental note generation for extreme high notes (B7/C8) at low sample rates (8000 Hz).
- **Sympathetic Resonance Pool Double Damping** — resolved unintended 0.81x double decay per sample when the sustain pedal is released and notes are inactive, restoring the designed 0.90x single decay rate and bypassing redundant loop passes.
- **Status Bar Window Height Compression Invariant** — locked status bar height invariant to 24px (`flex-shrink: 0.0`) and activated flexible virtual keyboard height shrinking, preventing status bar information clipping upon vertical window reduction.
- **CustomKeyboard Centered Felt Strip Leak** — eliminated dead crimson felt strip drawing in `CustomKeyboard` that previously leaked red horizontal lines into margin gutters upon window maximization.
- **Cross-Platform MIDI Metadata Text Decoding** — introduced `MidiTextDecoder` to cleanly decode GBK/Latin-1 metadata, rejected single-byte title misinterpretations, and tolerated trailing CRLF bytes after final MIDI chunks.

## [1.2.0] - 2026-09-14

Physical modeling piano engine depth expansion, historical microtonal tuning temperaments, dual sound perspective spatial imaging, algorithmic room reverberation, micro-mechanical action dynamics, inharmonicity jitter, and declarative acoustics voicing integration.

### Added

- **Historical Temperaments & Microtonal Tuning Engine (`TemperamentEngine`)** — introduced dedicated classical temperament system supporting Equal, 1/4 Meantone, Werckmeister III, Kirnberger III, and Just intonations, alongside continuous A4 reference pitch calibration (400.0 to 480.0 Hz).
- **Dual Sound Perspective Imaging (`PerspectiveProcessor`)** — added player-perspective (wide stereo field, left-to-right piano soundboard projection) and audience-perspective (mirrored stereo imaging with gentle high-frequency distance absorption) acoustic imaging modes.
- **Algorithmic Room Reverb Engine (`RoomReverbEngine`)** — integrated lightweight, zero-sample algorithmic stereo reverberation network with Chamber (1.5 s), Concert Hall (2.4 s), and Studio (0.6 s) acoustic presets and smooth dry/wet level blending.
- **Physical Acoustic Lid & Una Corda Modeling** — implemented 3-state lid acoustic transfer functions (Full Open, Half Stick, Closed Lid) and physical una corda soft pedal modeling (strike position shift, duplex unison reduction, and MIDI CC 67 mapping).
- **Micro-Mechanical Action Dynamics & Transient Physics** — simulated sustain pedal mechanical whoosh and full-string resonance shock pulses (CC 64 pedalNoiseLevel), velocity-sensitive damper wood thumps and key release friction, and dynamic key release ADSR damping.
- **Inharmonicity Jitter & Per-Key Felt Ageing** — added deterministic per-key string stiffness jitter (±4.5%) and key-strike felt compaction aging dynamics (`feltAgeingAmount`) for enhanced micro-organic realism.
- **Acoustics & Voicing Settings Card (`SettingsLayoutModel`)** — introduced dedicated 9-row acoustics configuration card in the JIVE declarative settings interface.
- **Performance Preset Schema Extension (`PerformancePreset`)** — expanded `.devpiano.preset` JSON format with nested `"acoustics"` block, ensuring backward and forward compatibility with numerical clamping guards.
- **Offline WAV Export Acoustic Parity (`WavFileExporter`)** — wired all physical modeling parameters, historical temperaments, perspective imaging, and room reverberation into offline export pipeline for bit-accurate realtime parity.

### Changed

- **Documentation Consistency & Anti-Drift Governance** — overhauled all active Markdown documentation against current C++ codebase, institutionalizing anti-drift guidelines by abstracting empirical metrics while preserving physical/architectural constants.
- **Skill Infrastructure Versioning** — tracked project-tailored Oh My Pi skills (`devpiano-audit`, `devpiano-doc-sync`, `devpiano-release`) under `.omp/skills/` via selective `.gitignore` rules.
- **JIVE UI Infrastructure Internalization (ADR-014)** — internalized declarative UI runtime into `source/UI/jive/core/` with ViewHost facade and frozen API surface.

### Fixed

- **Idle Sustain Pedal Mono Downmix & Resonance Truncation** — eliminated premature decay cutoff in idle sympathetic resonance pool and fixed mono output buffer pedal noise accumulation.
- **Dynamic Release Damping ADSR Override Leak** — preserved baseline ADSR parameters in `PianoSynthVoice::configuredAdsr` and re-applied them on `startNote` to prevent high-velocity release settings from leaking across note lifecycles.
- **Kirnberger III Temperament Scale Calibration** — corrected accidental cent offsets across black keys for authentic historical temperaments.
- **Non-ASCII Unicode Symbol Compatibility** — replaced raw multibyte characters with strict 7-bit ASCII Unicode scalar representations across UI and status bar elements to prevent MSVC Latin-1 assertion failures.

## [1.1.0] - 2026-09-04

Comprehensive brand identity system introduction, zero-dependency pure geometric vector logo lockups, native multi-scale application icon pipeline with Windows ICO packaging, dual-blue color hierarchy, and brand guidelines documentation.

### Added

- **Brand Identity Visual Assets** (`assets/branding/`) — established complete geometric modernist brand identity system with 7 master and optical-variant SVGs (symbol-master, symbol-micro, symbol-mono, horizontal/vertical lockups in dark and monochrome, and 1280x640 social preview hero-cover).
- **Native Multi-Resolution Application Icons** (`assets/branding/app-icon/`) — generated high-precision multi-scale icons (16, 24, 32, 48, 64, 128, 256px PNGs) and assembled standard Windows `devpiano.ico` containing all 7 resolutions with dedicated micro-optical size tuning for sub-24px taskbar legibility.
- **CMake Icon Integration** (`CMakeLists.txt`) — integrated `ICON_BIG` and `ICON_SMALL` directly into `juce_add_gui_app(devpiano ...)` for native Windows `.exe` resource injection and cross-platform icon embedding.
- **Brand Guidelines & Design System Specification** ([`docs/reference/brand-guidelines.md`](docs/reference/brand-guidelines.md)) — documented design philosophy, 64x64 geometric symbol grid semantics, Inter SemiBold wordmark typography, lockup proportions, dual-blue boundary rules, and graphic language constraints.

### Changed

- **Project Version Bump** — advanced project version to `v1.1.0` in `CMakeLists.txt` and updated changelog.
- **Branded README Header** — upgraded both Chinese and English README header sections with high-contrast, centered horizontal dark logo artwork.

## [1.0.2] - 2026-08-31

Full code quality audit closure (AUDIT-002), realtime thread safety and plugin lifecycle hardening, SettingsComponent modularization, headless WAV export testing support, Direct2D test rendering stabilization, obsolete submodule cleanup (ADR-013), and MSVC Release build polish.

### Added

- **PR-Agent AI Code Review Workflow** (`.github/workflows/pr-agent.yml`) — automated Gemini 3.7 Flash powered PR review, description generation, and interactive on-demand commands.
- **Headless WAV Audio Export Mode** (`WavExportTask`) — headless execution support for batch and test runs, eliminating GUI progress dialog creation in non-interactive environments.
- **Expanded Deterministic Test Suite** — comprehensive unit tests covering physical modeling parameters, settings persistence, performance presets, and serialization flows.

### Changed

- **SettingsComponent Architecture Modularization** — extracted the monolithic inline header into dedicated `SettingsComponent.cpp`, cleanly decoupling audio, display, and channel matrix view builders.
- **Submodule Tree Lean Optimization (ADR-013)** — removed obsolete `melatonin_inspector` submodule and cleaned up repository build configuration and documentation references.
- **MSVC Release Linker & Concurrency Tuning** — enabled `/CGTHREADS:8` for multi-threaded link-time code generation and unbuffered stdout in test runners under Windows.

### Fixed

- **Realtime Thread Safety & Plugin Lifecycle Hardening** — reinforced destruction order and state guards in `PluginHost` and `MainComponent` to eliminate potential race conditions during audio device reconfiguration and app teardown.
- **Audio Device Diagnostics Robustness** — hardened `AudioDeviceDiagnostics` against null device states and hardware disconnections.
- **Direct2D Off-Screen Render Test Stability** — scoped `juce::Graphics` contexts with RAII blocks across `KeyboardHitMappingTest` and `StyleCatalogTest`, ensuring Direct2D flushes before pixel sampling assertions.
- **MSVC Release Compiler Warning C4505** — suppressed harmless unreferenced static function removal warnings for third-party C translation units (SheenBidi) in Release builds.

## [1.0.1] - 2026-08-31

Multi-track MIDI timeline merge engine, flexible multi-channel routing strategies, dynamically-colored virtual keyboard playback, physical modeling synth gain staging refinement with master soft-knee limiter, Linux native windowing and CJK typography polish, robust test fixture path resolution, and modern compiler cache build acceleration pipeline.

### Added

- **Multi-Track MIDI Timeline Merge Engine** (`MidiTrackMergeEngine`) — robust absolute-timestamp timeline merging across all tracks in multi-track MIDI files with nanosecond precision, deterministic same-tick event priority ordering (Tempo/TimeSig > SysEx > CC > NoteOff > NoteOn), and cross-track global metadata extraction.
- **Flexible Channel Mapping Strategies** — 4 distinct channel strategies (`preserveOriginalChannels`, `autoAssignIfSingleChannel`, `remapSequential`, `mergeToSingleChannel`) adapting seamlessly to single-channel multi-track, multi-channel polyphonic, and live-merge playback scenarios.
- **Multi-Channel Playback Keyboard Visualisation** (`CustomKeyboard`) — virtual keyboard keys dynamically adapt to active MIDI event channel colors during multi-track playback, fully decoupled from physical keyboard and mouse click interactions.
- **Multi-Track Offline WAV Audio Rendering** (`RenderPipeline`) — full multi-track timeline mixing support for offline WAV audio rendering.
- **Physical Modeling Piano Gain Staging & Master Soft-Knee Limiter** (`PianoSynthVoice`) — recalibrated 7-subsystem acoustic gain staging and hammer transient balance, paired with an integrated master soft-knee dynamic limiter to prevent clipping on extreme dynamics.
- **PR-Agent AI Code Review Workflow** (`.github/workflows/pr-agent.yml`) — automated DeepSeek v4 Flash powered PR review, description generation, and interactive on-demand commands.

### Changed

- **Compiler Cache & Modern Build Acceleration Pipeline (ADR-011 / ADR-012)** — integrated STL precompiled headers (PCH), mold/lld high-speed linker auto-detection, MSVC `/Z7` (Embedded) + `/FS` flags, and ccache/sccache configuration to reuse compilation work without promising environment-specific rebuild times.
- **Automated Dual-Platform Release Packaging** (`scripts/dev.sh package`) — unified packaging command producing Windows x64 zip and Linux x64 tar.gz archives with SHA256 checksums.

### Fixed

- **Linux Native Windowing & CJK Typography Polish** — eliminated initial frame black artifacts, ensured sharp CJK font rendering via Noto Sans CJK SC / Source Han Sans fallback chains, and enabled atomic window mapping.
- **Linux Focus-Loss Panic & Hanging Notes** — resolved focus-loss panic interrupting MIDI playback and causing hanging notes, smoothing internal window switching key states.
- **Test Fixture Path Resolution Robustness** — implemented multi-tier repository root resolution (`findRepoRoot`) in `TestHelpers.h`, resolving relative `__FILE__` issues under compiler caching (`CCACHE_BASEDIR`) and eliminating potential null optional dereferences.

## [1.0.0] - 2026-08-23

Official v1.0.0 milestone release of devpiano — modern computer keyboard piano application featuring high-fidelity physical modeling piano synthesis, VST3 instrument hosting, full 88-key grand piano keybed with wide-window dynamic centering, 16-channel MIDI key signature & transposition pipeline, JIVE declarative UI modernization, and robust multi-track performance recording & playback.

### Added

- **Standard 88-Key Grand Piano Range (A0–C8 / MIDI 21–108)** — full 88-key piano keyboard layout mapping seamlessly across physical keyboard, virtual keyboard mouse interaction, and MIDI file playback.
- **Wide-Window Dynamic Centering** (`CustomKeyboard`) — mathematical symmetrical centering for 88-key piano bed on wide screens and maximized windows with preserved 100% viewport vertical height fill ($170\text{ px}$) and full viewport felt strip rendering.
- **Real-Time 3-Column Status Bar** (`MainComponent`) — active display showing live MIDI activity indicator, active plugin/preset name, audio engine metrics (sample rate, buffer size, latency, CPU usage), and active key signature/layout mode.
- **Virtual Keyboard Dirty Rectangle Optimization** — fast-path clipped dirty rectangle repainting (`repaintKey()`) eliminating UI lag during virtuosic piano playback.
- **Performance Preset Overwrite Confirmation Dialog** (`PresetConfirmDialog`) — safeguards user preset library against unintended file overwrites.
- **Enhanced Modal Piano Synthesizer v3** (`PianoSynthVoice`) — coupled-form recursive oscillators, stiff-string inharmonicity across 4 register zones, soundboard modal resonator bank, and two-stage decay envelope.
- **16-Channel Follow Key Transposition Matrix** — real-time transposition engine with GM Channel 10 percussion bypass.

### Changed

- Default keyboard layout converged to standard 88-key grand piano range (MIDI 21 to 108).
- LookAndFeel ComboBox outlines aligned with `cardBorder` to eliminate 4-corner highlight artifacts.
- PopupMenu checkmarks right-aligned with proper label margins to prevent text clipping.
- Text input editors (`PathEditor`, `ListEditor`, `MetadataEditor`) across modal dialogs granted explicit focusability and standard text cursors.
- Button row heights adjusted to eliminate rounded corner clipping on preset and setting cards.

### Fixed

- Virtual keyboard height clipping fixed, ensuring 100% vertical viewport fill without shrinking.
- App title "devpiano" 'p' descender clipping in window header resolved.
- Keyboard hit detection geometry updated to accurately handle symmetrical horizontal centering offsets.

## [0.4.0] - 2026-08-20

Enhanced physical modeling piano synthesizer (Enhanced Modal Piano v3), real-time global key signature and playback transposition pipeline, virtual keyboard dirty rectangle optimization, preset overwrite confirmation, 16-channel routing matrix, dual tone engine switching, and comprehensive UI/visual polish.

### Added

- **Enhanced Modal Piano Synthesizer v3** (`PianoSynthVoice`) — a high-fidelity physical modeling modal synthesizer as the default fallback instrument without external plugins.
  - **Magic Circle coupled-form recursive oscillators** — zero per-sample `std::sin()` calls with strict amplitude bounds and exact frequency tracking.
  - **Stiff-string inharmonicity modeling** ($f_m = m \cdot f_0 \cdot \sqrt{1 + B \cdot m^2}$) across 4 distinct keyboard acoustic regions.
  - **Two-stage modal decay envelope** (fast strike radiation vs long-tailed polarization tail) with high-frequency modal damping slopes.
  - **Triple-string unison beating doublet** with microscopic detuning ($0.10\%\sim 0.20\%$) on bass/midrange partials.
  - **Soundboard modal resonator bank** (8 resonant modal poles from $75\text{ Hz}$ to $950\text{ Hz}$) with wet/dry body coupling.
  - **Dual-mapping velocity response** ($v^{1.5}$ loudness curve + progressive high-frequency strike brightness).
- **Real-time Global Key Signature & Transposition Pipeline** — seamless real-time pitch shifting across live keyboard playing, virtual piano mouse clicks, and imported multi-track MIDI file playback with full $[0, 127]$ safe clamping.
- **General MIDI (GM) Channel 10 Percussion Bypass** — hardware-workstation-grade drum channel protection ensuring rhythm kits remain completely unshifted during transposition.
- **16-Channel Follow Key Matrix Unification** — independent per-channel transpose masks allowing fine-grained control over which MIDI channels follow global key signature changes.
- **Virtual Keyboard Dirty Rectangle Repainting** (`CustomKeyboard`) — localized `repaintKey()` and `clip.intersects()` bounding box checks eliminating full-component redraw overhead during high-speed playback and chord play.
- **Performance Preset Overwrite Confirmation** (`PresetConfirmDialog`) — safeguards user preset files from accidental overwrites during rename or save operations.
- **Dual built-in tone switching** — seamless switching between Physical Piano and Sine synth fallbacks via UI dropdown, CLI flags (`--piano`, `--sine`), and persisted configuration.
- **4x4 symmetrical controls panel layout** — redesigned ControlsPanel with an upper Piano tone row (Volume, Brightness, Hammer, Resonance) and a lower ADSR envelope row (Attack, Decay, Sustain, Release).
- **Offline WAV export tone fidelity** — WAV export options propagate built-in tone selection and physical piano parameters to offline rendering.
- **Expanded deterministic test suite** (`PianoSynthVoiceTest`, `AudioEnginePlaybackTransposeTest`, `MidiChannelMapperTest`) — comprehensive unit tests covering partial frequencies, inharmonicity, decay slopes, playback transposition, and channel 10 bypass.

### Changed

- Default built-in fallback instrument changed from Sine synth to Enhanced Modal Piano v3.
- `SettingsModel` and `SettingsStore` extended with `builtinTone` and piano physical parameters with backwards-compatible migration and value clamping.
- Dialog typography enlarged to 15pt/16pt (`KeyBindingEditDialog`, `PerformanceMetadataDialog`, `PresetDialogs`, `DevPianoLookAndFeel`) for improved high-DPI legibility.
- Settings dialog content wrapped in a scrollable Viewport container with dedicated row spacing.
- Status bar redesigned as a symmetrical 3-column layout (left: MIDI activity & plugin/preset; centre: audio engine info; right: key signature & layout) mathematically centered at 50% window width.
- ComboBox outline color mapped to `cardBorder` to eliminate 4-corner highlight artifacts.
- PopupMenu checkmarks moved to the right edge with aligned label padding to prevent text overlap.

### Fixed

- Text input editors (`PathEditor`, `ListEditor`, `MetadataEditor`) in JIVE modal dialogs and panels now properly grab focus and respond to keyboard input.
- File button row rounded corner clipping in preset card resolved.
- App title "devpiano" 'p' descender clipping in window header resolved by expanding line height.
- Numerical safety guards in synth voices against non-positive sample rates and unconstrained Nyquist frequencies.
- Voice retrigger transient clicks eliminated by resetting resonator filter states.
- Custom key label editor 32-character length restriction restored.
- Live settings reconfiguration hooks added for instant auditioning of key signature and channel matrix changes.

## [0.3.0] - 2026-08-16

Performance presets, per-key personalization, dark UI modernization, JIVE declarative UI migration, and the first full code-quality audit closure.

### Added

- **Performance Preset system** — data model, CRUD orchestration, F1–F12 shortcuts, and preset-change events recorded into performances.
- **Per-key customisation** — per-key labels and colours with a dialog-based editor.
- **Key signature with MIDI transpose** and per-channel follow-key mode.
- **Song metadata editing** dialog.
- **Dark visual theme** (`DevPianoLookAndFeel`) with rotary knobs for ADSR/volume and realistic piano keyboard rendering (gradients, rounded corners, shadows).
- **Collapsible plugin panel** with persisted expand/collapse state.
- **Transport button icons, bottom status bar**, and dynamic layout sizing rules.
- **Declarative UI migration** — five panels rebuilt on JIVE (`juce::ValueTree` layout + JSON style sheets + Flex/Grid), with `design_tokens.json` as the single colour source of truth shared by JIVE and native components.
- **Live style hot reload** (`Ctrl+R` and file-watch) in Debug builds.
- **Runtime component inspector** (melatonin_inspector) in Debug builds.
- **Industry-standard play/pause transport semantics**.
- **Auto-load of the first plugin** after a user-initiated scan completes.
- **Unified submodule layout** (`submodules/JIVE`, `submodules/melatonin_inspector`).

### Changed

- Key binding editor opens on **right-click** instead of double-click.
- Preset dialogs replaced with dark-themed native dialogs; button order and alignment unified.
- Speed slider made horizontal with labelled tick marks; speed readout rounding corrected.
- Audio callback no longer allocates or defers `prepareToPlay` (audit fix).
- PluginHost gained a documented thread-safety contract with assertions (audit fix).
- Recording engine fields narrowed to atomics; async lambdas guarded by an alive-flag (audit fix).
- clang-tidy integrated (bugprone/performance/readability/modernize) with zero-diagnostic gate.
- Documentation numbering unified (AUDIT-XXX audit reports, ADR-XXX decisions).

### Fixed

- Keyboard glow not syncing from white keys to black keys.
- Smooth pitch bend data race on stop.
- Preset switch use-after-free; combo requiring double-click.
- Key signature / MIDI transpose not persisting.
- JIVE combo blank labels, greyed options, recursion loops, and status text overflow.
- Plugin panel collapse breaking layout and overlapping content.
- Tooltip background and JIVE panel border rendering.
- Text editor context menu not localised.
- Various JIVE layout/style regressions across the migration.

### Known Issues

- Official release artifact is Windows x64 only.
- Linux package is not provided yet.
- External MIDI hardware remains unsupported (removed in v0.2.0).

## [0.2.0] - 2026-07-19

VST3 offline rendering, internationalization, drag-and-drop, and architecture hardening.

### Added

- **VST3 plugin offline rendering** for WAV export — plugins process recorded takes during export, resolving the deferred item from v0.1.0.
- **Internationalization (i18n)**: locale switching infrastructure, language selector in Settings, and Chinese (`zh`) UI localization across all panels (PluginPanel, ControlsPanel, HeaderPanel, KeyBindingEditDialog, Layout/Recording/Editor dialogs).
- **Drag-and-drop file support** — MIDI (`.mid`) and performance (`.devpiano`) files can be dropped onto the main window to open them.
- **Playback speed Slider + TextBox** replacing coarse step buttons for precise tempo control.
- **WAV export progress dialog** with cancel support during offline rendering.
- **Instrument filter ComboBox** in PluginPanel, replacing the show/hide toggle for finer plugin browsing.
- **Recent files list UI** via `juce::RecentlyOpenedFilesList` with auto-persistence.
- **Keyboard display settings UI** controls (note labels, highlight colours, key size).
- **Plugin scan count display** (`scanPluginCount` / `scanFailedCount`) in the data layer.
- **Developer tooling**: `.clang-format` (WebKit-based, 120 col), `.clang-tidy` (bugprone/performance/readability/modernize), unit test framework (`KeyMapTypesTest`, `MidiFileImporterTest`), `./scripts/dev.sh test` one-shot command.

### Changed

- **External MIDI hardware support removed** — `MidiRouter` class deleted, MIDI status display removed from HeaderPanel, related AppState fields and documentation references cleaned up.
- **Diagnostics logging** migrated from custom `DebugLog.h`/`.cpp` macros to `juce::Logger` + `DevPianoLogger` subclass.
- **PerformanceFile MIDI serialization** switched from manual int-array encoding to `MemoryBlock::toBase64Encoding()` for smaller JSON.
- **`WavExportOptions`** extracted to standalone `Export/WavExportOptions.h`, eliminating cross-module dependency on `WavFileExporter.h`.
- **SettingsComponent callbacks** migrated from manual `onChange` lambdas to `ValueTree::Listener` declarative binding; fixed a missing `setDirty(true)` on fade speed slider.
- **`MainComponent` assembly boundary** — extracted settings-window orchestration from `showSettingsDialog()` into `SettingsWindowManager::showFor()`, keeping the main component focused on assembly and callback wiring.
- **JUCE submodule** updated to latest develop branch.
- **`-Wall -Wextra`** enabled for Clang; all warnings eliminated from project source.
- **All source code** formatted with `clang-format`.

### Fixed

- Settings window i18n labels now refresh in real time on language switch.
- Window foreground, keyboard focus, and virtual-keyboard playback issues resolved.
- Settings button crash when `state->window` is null in `show()`.
- Main window no longer calls `toFront()` on every Settings ComboBox change.
- Deprecated `Font` constructors migrated to `FontOptions` API for JUCE 8 compatibility.
- Missing `setText()` call for `playbackSpeedLabel` on init.
- Music note symbols in recent files menu fixed with `fromUTF8()`.

### Removed

- External MIDI hardware support (`MidiRouter`, status display, related AppState fields and documentation).

## [0.1.1] - 2025-05-06

License-compliance patch release. No functional changes from v0.1.0.

### Changed

- Project license upgraded from **GPLv3** to **AGPLv3** to align with JUCE's open-source licensing requirements (JUCE is dual-licensed under AGPLv3 and a commercial licence).
- Added `THIRD-PARTY-NOTICES.md` documenting third-party code attribution (JUCE framework, FreePiano reference code).
- Added BSD 3-Clause license for the FreePiano reference source under `freepiano-src/LICENSE`.
- Removed Steinberg proprietary ASIO and VST2 SDK headers from `freepiano-src/` (reference-only directory).

## [0.1.0] - 2025-05-06

First planned Windows x64 release candidate for the JUCE-based DevPiano rewrite.

### Added

- JUCE-based Windows desktop application shell.
- Computer keyboard to MIDI note performance path.
- Built-in fallback synth output for basic sound validation.
- VST3 plugin scan, load, unload and editor lifecycle support.
- Recording and playback workflow.
- MIDI export and MIDI file import support.
- `.devpiano` performance save/open support.
- Layout preset support.
- Windows MSVC Release build and manual release checklist.

### Known Issues

- Official release artifact is Windows x64 only.
- Linux package is not provided yet; Linux remains a future validation target.
- External MIDI hardware validation is pending.
- VST3 offline rendering remains deferred.
