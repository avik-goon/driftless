# Changelog

All notable changes to **Driftless** are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).
Release versioning rules for contributors and AI agents are defined in [`AGENTS.md`](AGENTS.md).

## [Unreleased]

## [1.4.0] - 2027-01-02

### Added
- **Windows 10/11 PC Solution (`windows/`, `.github/workflows/ci.yml`):**
  - Native C++20 `driftless-pc.exe` engine using **WASAPI Loopback** (`AUTOCONVERTPCM | SRC_DEFAULT_QUALITY` to `48 kHz` stereo `S16LE`), **MMCSS `"Pro Audio"`** thread priority, safe `IAudioEndpointVolume` mute/restore, **Winsock2** transport with Tailscale `100.64.0.0/10` detection, persistent `%APPDATA%\driftless\token`, and optional **VB-Audio Virtual Cable** Phone Mic → Windows rendering with a `30 ms` hard-capped ring buffer.
  - Frameless Win32 + **WebView2** desktop app (`driftless-win.exe`) featuring the floating glassmorphic **3D-shaded monkey mascot dashboard** (`windows/ui/`), live outgoing RMS audio energy reactivity, offline ISO/IEC 18004 QR code generator (`qrcode.js`), system tray icon using the Android launcher icon (`driftless.ico`), and optional startup registry toggle.
  - **Inno Setup 6 Installer & Portable ZIP:** Added `windows/packaging/installer.iss` (`Driftless-Setup-1.4.0-x64.exe`), `driftless.rc` metadata, `build_windows.ps1`, and a `windows-build` GitHub Actions CI job.
- **Cross-Platform SEO & Website (`README.md`, `docs/`):** Updated `README.md`, `docs/index.html`, `docs/llms.txt`, `docs/sitemap.xml`, and `CONTRIBUTING.md` to cover **Windows 10/11 + Linux (Ubuntu/Debian) + Android** (with macOS noted on the roadmap), plus Windows `.exe` download links.
- **Project Website & GitHub Pages Deployment (`docs/`, `.github/workflows/pages.yml`):** Added a zero-dependency landing page (`docs/index.html`) matching Driftless's obsidian-periwinkle theme and app icon, with SEO/GEO structured data (`SoftwareApplication` + `FAQPage` JSON-LD, `docs/llms.txt`, `docs/robots.txt`, `docs/sitemap.xml`, IndexNow key + deploy ping), `favicon.svg`, `og-card.png`, and automated GitHub Pages deployment.

### Fixed
- **Windows High-Resolution `10.0 ms` Audio Pacer (`windows/src/wasapi_capture.cpp`):** Replaced `sleep_for(2ms)` (which hit Windows' `15.6 ms` default tick during silence and allowed bursty loopback sends) with a steady monotonic `CREATE_WAITABLE_TIMER_HIGH_RESOLUTION` waitable timer (`timeBeginPeriod(1)` fallback), eliminating artificial LAN jitter and `4–48 ms` buffer swings.
- **Animated Use-Case Diagrams & SEO Refinements (`docs/assets/`, `README.md`):** Added three pure SMIL animated SVGs (`usecase-a2dp-mic.svg`, `usecase-drop-over-delay.svg`, `usecase-rescue-dac.svg`) and expanded `README.md` around real-world use cases (A2DP stereo + Phone Mic, Drop-Over-Delay over Tailscale, ASHA/LE Audio hearing-aid relay, and hardware rescue).

## [1.3.0] - 2026-12-30

### Added
- **Community & CI Infrastructure:** Added `CONTRIBUTING.md`, `SECURITY.md`, GitHub issue/PR templates (`.github/ISSUE_TEMPLATE/`, `.github/PULL_REQUEST_TEMPLATE.md`), and GitHub Actions CI (`.github/workflows/ci.yml`) building both Linux PC (`.deb`) and Android targets.
- **README SEO & Feature Comparison:** Added CI badge, comparison table, bidirectional Phone Mic → PC (`Driftless_Phone_Mic`) highlights, and contributor links.

### Changed
- **Android UI/UX Revamp & Adaptive Launcher Icon (`android/`):**
  - Updated `Theme.kt`, `HomeScreen.kt`, `OnboardingChecklist.kt`, and added `AudioVisualizers.kt` with an obsidian-violet tonal palette, fixed top header (with animated equalizer and expandable readiness drawer), fixed bottom `"Connect Audio Bridge"` capsule CTA dock, unified PC cards with inline `LAN`/`TS` route switching, live-mode endpoint collapsing, borderless tonal input wells, latency micro-copy, and reactive `Canvas` mic VU spectrum.
  - Replaced legacy square launcher icon with API 26+ adaptive icon (`mipmap-anydpi-v26/ic_launcher.xml`, `ic_launcher_round.xml`, `ic_launcher_background.xml`, `ic_launcher_monochrome.xml`, and `66dp`-safe `ic_launcher_foreground.xml`) so launchers no longer pad the icon with a white background.

## [1.2.1] - 2026-12-29

### Added
- **Real-Time Vocal Boost DSP Pipeline (`android/app/src/main/cpp/voice_dsp.hpp`):**
  - Added a 5-stage zero-latency C++20 vocal processor on `48 kHz` mono phone-mic frames: `95 Hz` 2nd-order Butterworth high-pass filter, `3 kHz` presence boost EQ, `-44 dBFS` downward expander noise gate, speech-gated adaptive AGC + broadcast compressor, and `-1.0 dBFS` brickwall limiter.
  - Added live-switchable **Natural**, **Clear** (default), and **Far-Field** vocal boost chips in the Android **Phone Mic → PC** card (persisted in `HostStore`).
- **PC Mic Gain Trim (`pc/`):** Added `--mic-gain <pct>` (`50..250%`, default `100%`) CLI option to adjust `Driftless_Mic` PulseAudio/PipeWire source volume directly.

### Changed
- **Android Mic Input Preset (`mic_capture.cpp`):** Switched from `InputPreset::Unprocessed` to `InputPreset::VoiceRecognition` (with `Generic` fallback and explicit `TYPE_BUILTIN_MIC` device binding) so desk-distance speech gets clean hardware preamp/AGC while Bluetooth headphones remain in **A2DP stereo**.
- **Post-DSP Input Meter:** Updated `level_pct_` to reflect post-DSP vocal output amplitude.

## [1.2.0] - 2026-12-28

### Added
- **Phone Built-in Mic → PC Virtual Mic (`Driftless_Phone_Mic`):**
  - Android captures 48 kHz mono audio explicitly from `TYPE_BUILTIN_MIC` via Oboe (`Unprocessed` / `Generic`, never `VoiceCommunication`/SCO) so Bluetooth headphones remain in high-quality **A2DP stereo** mode.
  - Compresses mic audio using Opus VOIP (`40 kbps`, 10 ms mono frames with In-Band FEC) over UDP port `48500` (`kFlagMicUplink` / `kAudioProfileMono10ms`).
  - Added **Phone Mic → PC** toggle, **Mute / Unmute** control (in-app and lock-screen notification), live RMS/peak input meter, `RECORD_AUDIO` + dynamic Android 14/15 `FOREGROUND_SERVICE_TYPE_MICROPHONE` handling, and speaker-echo prevention guard.
  - PC (`pc/src/pulse_mic.cpp`) exposes `Driftless_Phone_Mic` via PipeWire/PulseAudio `module-null-sink` + `module-remap-source` with a hard-capped `30 ms` Drop-Over-Delay ring buffer, `--no-mic`, `--mic-default`, and tray menu toggles.

## [1.1.1] - 2026-12-28

### Changed
- **Silent PC Tray Signal Handling (`pc/src/tray_ui.py`):** Removed repeated `Driftless: Poor Connection` desktop notification popups (keeping link status inside the tray menu) and reused a single notification instance for connection state changes.
- **Adaptive Jitter Buffer & Signal Hysteresis (`android/`, `pc/src/opus_codec.cpp`):** Added automatic jitter-buffer headroom scaling (up to `45 ms` during jitter/underruns, smoothly decaying back to user baseline via zero-crossing drift compensation when clean), startup grace + hysteresis for `POOR_SIGNAL`, and frame-accurate `2 s` (`200`-frame) recovery window in `AdaptiveOpusEncoder`.

## [1.1.0] - 2026-12-28

### Added
- **Unified Wire Protocol (`common/protocol.hpp`):** Shared single-source-of-truth header referenced by both PC and Android NDK CMake builds.
- **PC Persistent Tokens & Private Discovery (`pc/`):**
  - Persistent 64-bit session token stored in `~/.config/driftless/token` (`0600`) across reboots and tray restarts.
  - `--rotate-token` CLI option and **Rotate Pairing Token** tray action.
  - `--private` CLI option and **Private Mode (Hide Token on LAN)** tray toggle to omit the session token from LAN UDP broadcasts.
  - **Copy Tailscale IP** button inside the tray QR pairing dialog.
- **Android UX & Bluetooth Polish (`android/`):**
  - Runtime `BLUETOOTH_CONNECT` permission prompt on Android 12+, dark edge-to-edge system bars, Tailscale Unrestricted-Battery onboarding tip, and surfaced LAN discovery bind errors.

### Changed
- **PC Background Network Thread:** Decoupled `NetSender` control/telemetry polling, LAN discovery beacons, and a 1-second keepalive heartbeat onto a dedicated thread so PipeWire sink silence cannot cause client timeouts.
- **Unified Poor-Signal Detection:** Synchronized `POOR_SIGNAL` state from Android to PC via `TelemetryPacket` based on real packet loss (`>= 2.5%`), jitter (`>= 15 ms`), or repeated buffer underruns rather than normal Bluetooth A2DP burst trims.
- **Click-Free Clock-Drift Compensation:** Updated `SpscPcmRingBuffer` to locate the quietest sample / nearest zero-crossing before skipping or duplicating a frame.
- **Notification Rate-Limiting:** Throttled `AudioBridgeService` foreground notification updates to every 2.5 seconds (or immediately on state change).

### Fixed
- **Phone-Call AudioFocus Resume:** Tracked `pausedByAudioFocus` explicitly in `AudioBridgeService` so playback resumes reliably after `AUDIOFOCUS_LOSS_TRANSIENT`.
- **Tray Pipe & Window Hygiene:** Drained `driftless-pc` `stderr` on a background thread and raised existing `PairingWindow` instances instead of opening duplicates.

### Security
- Rejected zero (`0`) session tokens on both `NetSender` and `NetReceiver` so unauthenticated audio/control packets are never accepted.

## [1.0.0] - 2026-12-28

### Added
- **PC Sender (`pc/`):**
  - C++20 daemon (`driftless-pc`) capturing Ubuntu/Debian PipeWire/PulseAudio audio via a dedicated virtual sink (or `--no-virtual-sink` monitor tap).
  - Adaptive Opus encoder (`192 → 128 → 96 → 64 kbps`, 10 ms stereo 48 kHz frames) with In-Band FEC and UDP sender capped at 1,230-byte datagrams for Tailscale/IPv6 1,280-byte MTU compatibility.
  - GTK3 system tray companion (`tray_ui.py` / `driftless-tray`) with live connection notifications, virtual sink toggle, and `driftless://` QR pairing window.
  - Debian `.deb` packaging script (`pc/packaging/build_deb.sh`), desktop entry, SVG icon, and `systemd` user service (`driftless-pc.service`).
- **Android Receiver (`android/`):**
  - Kotlin + Jetpack Compose Material 3 app (`com.driftless.audio`, `minSdk 26`, `targetSdk 35`, `versionCode 1`).
  - NDK C++20 low-latency playback engine using Google Oboe (`AAudio`) and Xiph Opus (`v1.5.2`) with Packet Loss Concealment (PLC) and Drop-Over-Delay ring buffer (`10–30 ms` target ceiling).
  - Foreground playback service (`AudioBridgeService`), Wi-Fi/wake locks, offline ZXing QR scanner, LAN UDP auto-discovery (`48501`), and onboarding permissions/battery checklist.
- **Protocol & Documentation:**
  - Binary UDP Wire Protocol v1 specification (`PROTOCOL.md`).
  - MIT License (`LICENSE`, Copyright © 2026 Avik Goon), Usage Policy (`USAGE_POLICY.md`), SEO-friendly `README.md`, and `AGENTS.md`.

[Unreleased]: https://github.com/avik-goon/driftless/compare/v1.4.0...HEAD
[1.4.0]: https://github.com/avik-goon/driftless/compare/v1.3.0...v1.4.0
[1.3.0]: https://github.com/avik-goon/driftless/compare/v1.2.1...v1.3.0
[1.2.1]: https://github.com/avik-goon/driftless/compare/v1.2.0...v1.2.1
[1.2.0]: https://github.com/avik-goon/driftless/compare/v1.1.1...v1.2.0
[1.1.1]: https://github.com/avik-goon/driftless/compare/v1.1.0...v1.1.1
[1.1.0]: https://github.com/avik-goon/driftless/compare/v1.0.0...v1.1.0
[1.0.0]: https://github.com/avik-goon/driftless/releases/tag/v1.0.0
