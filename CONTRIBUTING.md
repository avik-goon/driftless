# Contributing to Driftless

Thank you for helping improve **Driftless**! Whether you are fixing a bug, adding support for another Linux distro or desktop platform, tuning Opus/Oboe audio behavior, or improving docs, contributions are welcome.

---

## Ways to Contribute

- **Report bugs & hardware quirks:** Open a [Bug Report](https://github.com/avik-goon/driftless/issues/new?template=bug_report.yml) with your OS (`Windows 10/11` or Linux `PipeWire` / `PulseAudio`), Android version/device, and whether you are using LAN Wi-Fi or Tailscale.
- **Suggest features or platform ports:** Open a [Feature Request](https://github.com/avik-goon/driftless/issues/new?template=feature_request.yml) or start a thread in Discussions.
- **Pick up starter tasks:** Look for issues labeled [`good first issue`](https://github.com/avik-goon/driftless/labels/good%20first%20issue) or [`help wanted`](https://github.com/avik-goon/driftless/labels/help%20wanted).

---

## Repository Layout

- [`common/protocol.hpp`](common/protocol.hpp) — Shared binary UDP wire protocol header used by both PC and Android CMake builds.
- [`PROTOCOL.md`](PROTOCOL.md) — Human-readable wire protocol v1 & adaptive latency specification.
- [`pc/`](pc/) — C++20 PipeWire/PulseAudio virtual sink & mic daemon (`driftless-pc`), GTK3 system tray (`tray_ui.py`), and `.deb` packaging (`pc/packaging/`).
- [`windows/`](windows/) — C++20 WASAPI loopback & VB-Cable mic engine (`driftless-pc.exe`), frameless Win32 + WebView2 floating mascot shell (`driftless-win.exe`), and Inno Setup installer (`windows/packaging/`).
- [`android/`](android/) — Kotlin + Jetpack Compose app and NDK C++20 (`Oboe`/`AAudio` + `Opus` + `voice_dsp.hpp`) audio engine.
- [`AGENTS.md`](AGENTS.md) — Release versioning policy (applies to human maintainers and AI coding agents).

---

## Local Development Setup

### 1. Linux PC Sender (`pc/`)

Install build and tray dependencies on Ubuntu/Debian:

```bash
sudo apt update
sudo apt install -y build-essential cmake pkg-config libopus-dev libpulse-dev \
  pulseaudio-utils python3-gi gir1.2-gtk-3.0 gir1.2-ayatanaappindicator3-0.1 \
  gir1.2-notify-0.7 python3-qrcode python3-pil
```

Build and run tests / `.deb` packaging:

```bash
cd pc
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
python3 -m py_compile src/tray_ui.py

# Build and inspect the .deb package:
./packaging/build_deb.sh
dpkg-deb -I dist/driftless-pc_*.deb
```

### 2. Windows PC Sender & App (`windows/`)

Requirements:
- **Visual Studio 2022 Build Tools** (Desktop development with C++ workload)
- **CMake 3.20+**
- **Inno Setup 6** (optional, for `Driftless-Setup-X.Y.Z-x64.exe`)

```powershell
cd windows
.\packaging\build_windows.ps1
```

### 3. Android App (`android/`)

Requirements:
- **JDK 17**
- **Android SDK** (`compileSdk 35`, `minSdk 26`)
- **Android NDK** `27.2.12479018` and **CMake** `3.22.1`

```bash
cd android
./gradlew assembleDebug
```

---

## Pull Request Guidelines

1. **Fork & branch from `main`:** Use clear branch names like `feat/aur-pkgbuild`, `fix/tray-wayland`, or `docs/kde-setup`.
2. **Keep `common/protocol.hpp` and `PROTOCOL.md` in lockstep:** Any change to packet headers, flags, ports (`48500`/`48501`), or `static_assert` sizes must update both files cleanly.
3. **Do not bump release versions in feature/fix PRs:** Leave `pc/packaging/build_deb.sh` (`VERSION`), `android/app/build.gradle.kts` (`versionName`/`versionCode`), `windows/packaging/driftless.rc`, `windows/packaging/installer.iss`, and git tags untouched unless cutting a release per [`AGENTS.md`](AGENTS.md).
4. **Update `CHANGELOG.md`:** Add a concise bullet under `## [Unreleased]` for user-visible changes.
5. **Respect licensing & privacy:** All contributions are licensed under the [MIT License](LICENSE) and must uphold Driftless's zero-telemetry commitment in [`USAGE_POLICY.md`](USAGE_POLICY.md).
