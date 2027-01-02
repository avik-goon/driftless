# Driftless — Zero-Lag Wi-Fi & Tailscale PC-to-Android Audio Bridge (Windows & Linux)

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Website](https://img.shields.io/badge/Website-Live-BEB5FF)](https://avik-goon.github.io/driftless/)
[![CI](https://github.com/avik-goon/driftless/actions/workflows/ci.yml/badge.svg)](https://github.com/avik-goon/driftless/actions/workflows/ci.yml)
[![Release: v1.4.0](https://img.shields.io/badge/Release-v1.4.0-0EA5E9)](https://github.com/avik-goon/driftless/releases)
[![Platform: Windows 10/11](https://img.shields.io/badge/Windows-10%2F11%20x64%20%7C%20WASAPI-0078D6?logo=windows&logoColor=white)](windows/)
[![Platform: Ubuntu & Debian](https://img.shields.io/badge/Linux-Ubuntu%20%7C%20Debian-E95420?logo=ubuntu&logoColor=white)](pc/)
[![Platform: Android 8.0+](https://img.shields.io/badge/Android-8.0%2B%20(API%2026%E2%80%9335)-3DDC84?logo=android&logoColor=white)](android/)
[![Audio: Opus 48kHz](https://img.shields.io/badge/Audio-Opus%2010ms%20%7C%20Drop--Over--Delay-6C47FF)](PROTOCOL.md)
[![Author: Avik Goon](https://img.shields.io/badge/Author-Avik%20Goon-1F2937)](https://github.com/avik-goon/driftless)

**An open-source AudioRelay alternative for Windows & Linux: stream Windows 10/11 (WASAPI) and Ubuntu/Debian (PipeWire/PulseAudio) sound to your Android phone over Wi-Fi or Tailscale with sub-25 ms latency—and use your phone as a wireless microphone without dropping Bluetooth headphones into mono HFP.** *(macOS sender support is planned next.)*

Driftless replaces flaky PC Bluetooth stacks, broken audio jacks, and range limits with a custom **C++20 + Opus + Oboe/AAudio** binary UDP bridge built around a strict **Drop-Over-Delay** policy: stale packets are dropped immediately instead of building up audio lag.

> **Website:** Visit [**avik-goon.github.io/driftless**](https://avik-goon.github.io/driftless/) for the visual overview, quick-start installer commands, and comparison guide.

---

## Download Latest Release (`v1.4.0`)

Grab the prebuilt installers directly from [**GitHub Releases (`v1.4.0`)**](https://github.com/avik-goon/driftless/releases/tag/v1.4.0):

| Platform | Package | Direct Download |
| :--- | :--- | :--- |
| **Windows 10/11 (64-bit `x64`)** | Installer + Floating WebView2 App (`.exe`) | [**Download `Driftless-Setup-1.4.0-x64.exe`**](https://github.com/avik-goon/driftless/releases/download/v1.4.0/Driftless-Setup-1.4.0-x64.exe) |
| **Windows 10/11 (64-bit `x64`)** | Portable Bundle (`.zip`) | [**Download `driftless-win-x64.zip`**](https://github.com/avik-goon/driftless/releases/download/v1.4.0/driftless-win-x64.zip) |
| **Ubuntu / Debian (64-bit `amd64`)** | PC Daemon + GTK3 Tray (`.deb`) | [**Download `driftless-pc_1.4.0_amd64.deb`**](https://github.com/avik-goon/driftless/releases/download/v1.4.0/driftless-pc_1.4.0_amd64.deb) |
| **Android 8.0+ (API 26–35)** | Signed Release App (`.apk`, `v1.3.0` compatible) | [**Download `driftless-android-1.3.0.apk`**](https://github.com/avik-goon/driftless/releases/download/v1.4.0/driftless-android-1.3.0.apk) |
| **macOS** | CoreAudio Sender | *Planned (Roadmap)* |

> **Tip:** Browse all versions and checksums/notes on the [Releases page](https://github.com/avik-goon/driftless/releases).

---

## Table of Contents

- [Download Latest Release (`v1.4.0`)](#download-latest-release-v140)
- [Why Driftless?](#why-driftless)
- [Use Cases & Problems Solved](#use-cases--problems-solved)
- [How Driftless Compares](#how-driftless-compares)
- [Key Features](#key-features)
- [How It Works (Architecture & Protocol)](#how-it-works-architecture--protocol)
- [Quick Start](#quick-start)
  - [1. Install on Windows 10/11 (`windows/`)](#1-install-on-windows-1011-windows)
  - [2. Install on Ubuntu / Debian (`pc/`)](#2-install-on-ubuntu--debian-pc)
  - [3. Install or Build on Android (`android/`)](#3-install-or-build-on-android-android)
- [Pairing & Everyday Usage](#pairing--everyday-usage)
- [CLI Reference (`driftless-pc`)](#cli-reference-driftless-pc)
- [Project Structure](#project-structure)
- [Contributing & Community](#contributing--community)
- [Open Source License, Releases & Usage Policy](#open-source-license-releases--usage-policy)
- [FAQ & Troubleshooting](#faq--troubleshooting)
- [Author & Acknowledgments](#author--acknowledgments)

---

## Why Driftless?

- **Fix Linux Bluetooth headaches:** Skip Linux BlueZ codec dropouts, profile switching bugs, and short PC Bluetooth range by letting your Android phone handle Bluetooth / BLE headphone output.
- **Bidirectional audio without mono HFP degradation:** Stream your phone's built-in microphone back to Linux as a PipeWire/PulseAudio virtual mic (`Driftless_Phone_Mic`) with a 5-stage **Vocal Boost DSP** pipeline (`Natural` / `Clear` / `Far-Field`) while your Bluetooth headphones stay in high-quality **A2DP stereo**.
- **No audio drift over time:** Traditional TCP or large-buffer audio streamers accumulate seconds of delay after a Wi-Fi hiccup. Driftless enforces a **hard latency ceiling (`target_buffer_ms + 10 ms`)** and discards late packets so voice, gaming, and video stay in sync.
- **Works anywhere with Tailscale:** Every UDP datagram is capped at **1,230 bytes** to fit cleanly inside a standard **1,280-byte Tailscale / IPv6 MTU** with zero IP fragmentation.
- **Zero cloud, zero telemetry:** Pure peer-to-peer local UDP audio with no accounts, no cloud relays, and no Google Play Services required.

---

## Use Cases & Problems Solved

### Fix Linux Bluetooth Mono HFP Audio on Discord, Meet, Zoom & OBS

On Linux, activating a Bluetooth headset mic forces **A2DP stereo** down into muffled **mono HFP/SCO**. Driftless solves this by keeping your headphones locked to **A2DP stereo** on your Android phone while streaming your phone's built-in microphone back to Linux as `Driftless_Phone_Mic` with a 5-stage **Vocal Boost DSP** (`Natural`, `Clear`, `Far-Field`)—ideal as a low-latency wireless mic for **OBS Studio**, **Discord**, **Google Meet**, or **co-op gaming**.

![Bidirectional A2DP Stereo and Phone Mic Animation](docs/assets/usecase-a2dp-mic.svg)

### Lip-Sync Movies, Gaming, Tailscale Remote Audio & Hearing Aids (ASHA / LE Audio)

- **Sub-25 ms lip-sync:** Unlike TCP streams that fall seconds behind after a Wi-Fi blip, Driftless caps its jitter buffer (`10–30 ms`) and drops late frames immediately with **Opus PLC**.
- **Tailscale & remote Linux boxes:** Datagrams stay `<= 1,230` bytes to fit cleanly inside Tailscale's `1,280`-byte WireGuard MTU with zero fragmentation.
- **Hearing-aid bridge:** Route Ubuntu/Debian audio through your Android phone's native **ASHA** or **LE Audio** hearing-aid pipeline without experimental Linux BlueZ tweaks.

![Drop-Over-Delay and Tailscale MTU Animation](docs/assets/usecase-drop-over-delay.svg)

### Rescue Broken Audio Jacks, Quiet Rooms & Spare Android Phones

- **Broken 3.5 mm jack or no-Bluetooth desktop:** Offload audio digitally over Wi-Fi to your phone's DAC, USB-C dongle, or Bluetooth earbuds—and stop re-pairing earbuds between PC and phone.
- **Late-night listening:** The default virtual sink mutes PC speakers automatically (or pass `--no-virtual-sink` to listen on PC + phone together).
- **Zero-Play-Services wireless DAC:** Repurpose any spare **Android 8.0+** phone via offline QR pairing to drive wired IEMs, studio headphones, or bookshelf speakers.

![Hardware Rescue, Virtual Sink, and Spare-Phone Wireless DAC Animation](docs/assets/usecase-rescue-dac.svg)

---

## How Driftless Compares

| Capability | **Driftless** | Linux BlueZ (Direct BT) | AudioRelay | PulseDroid (Raw TCP) |
| :--- | :--- | :--- | :--- | :--- |
| **Open Source (MIT) & Zero Telemetry** | Yes | Yes | Closed-source | Yes |
| **Drop-Over-Delay (`<= 25 ms` cap)** | Yes (Opus PLC + ring buffer) | Codec/distance dependent | Adaptive | Accumulates TCP lag |
| **Tailscale / WireGuard MTU-Safe (`<= 1,230 B`)** | Yes (zero fragmentation) | N/A (BT radio range) | Manual IP | Unbounded TCP |
| **Phone Mic → PC while keeping A2DP Stereo** | Yes (`Driftless_Phone_Mic` + DSP) | Drops to mono HFP/SCO | Paid / Pro tier | No |
| **Linux Virtual Sink + `.deb` + System Tray** | Yes (`pipewire-pulse` / PulseAudio) | Native OS | Desktop app | Manual `pactl` |

---

## Key Features

### Windows 10/11 PC Sender & App (`windows/`)
- **C++20 WASAPI Loopback Engine (`driftless-pc.exe`):** Captures desktop audio with `AUTOCONVERTPCM | SRC_DEFAULT_QUALITY` to exact `48 kHz` stereo `S16LE` frames, paced by a **high-resolution `10.0 ms` waitable timer** under **MMCSS `"Pro Audio"`** priority.
- **Auto-Mute & Device Picker:** Saves and restores original Windows speaker mute state via `IAudioEndpointVolume` on exit, with live capture endpoint selection and dual-listen mode.
- **Floating Glassmorphic Mascot App (`driftless-win.exe`):** Lightweight native **Win32 + WebView2** shell featuring a reactive 3D-shaded monkey mascot driven by real RMS audio energy, offline ISO/IEC 18004 QR pairing, and system tray controls.
- **Optional Phone Mic → Windows:** Auto-detects **VB-Audio Virtual Cable** (`CABLE Input`) to expose your phone mic to Discord, Zoom, and OBS with a hard-capped `30 ms` ring buffer.

### Linux PC Sender (`pc/`)
- **C++20 Low-Latency Audio Engine:** Captures desktop audio via **PipeWire / PulseAudio** (`libpulse-simple` with dynamic `dlopen` fallback) using a dedicated virtual sink (auto-mutes PC speakers) or `--no-virtual-sink` monitor tap.
- **Adaptive Opus Bitrate & FEC:** Streams 48 kHz stereo audio in **10 ms frames** and automatically scales between **192 → 128 → 96 → 64 kbps** with **In-Band FEC** based on live receiver telemetry.
- **GTK3 System Tray & QR Pairing (`driftless-tray`):** One-click start/stop, virtual sink toggle, live connection status notifications, and instant QR code generation for `driftless://` URIs.
- **Debian Packaging & Systemd User Service:** Includes [`build_deb.sh`](pc/packaging/build_deb.sh) and [`driftless-pc.service`](pc/packaging/driftless-pc.service) for native Ubuntu/Debian integration.

### Android Receiver (`android/`)
- **NDK C++20 + Google Oboe (`AAudio`):** Real-time native audio playback with `-O3` optimization even in debug builds, plus **Opus PLC (Packet Loss Concealment)** for short 1–2 frame gaps.
- **Drop-Over-Delay Ring Buffer:** Configurable `10–30 ms` target buffer ceiling; late or excess frames are discarded immediately to snap latency back to target.
- **Jetpack Compose Material 3 UI:** Live signal/latency status, built-in **Onboarding Checklist** (Battery Optimization exclusion, Wi-Fi Low-Latency lock, notifications, Bluetooth permissions), and **offline ZXing QR scanner**.
- **Media Playback Foreground Service:** Keeps audio streaming reliably in the background with `WAKE_LOCK` and Wi-Fi locks active.

---

## How It Works (Architecture & Protocol)

```mermaid
flowchart LR
    PCApp["Linux Apps / Desktop Audio"] -->|"PCM 48 kHz Stereo"| VirtualSink["PipeWire / PulseAudio Virtual Sink"]
    VirtualSink -->|"10 ms Frames"| Encoder["C++20 Adaptive Opus Encoder (64-192 kbps + FEC)"]
    Encoder -->|"UDP :48500 (<= 1230 B)"| Net["Wi-Fi LAN or Tailscale (100.x.y.z)"]
    Net -->|"Audio Datagrams"| Receiver["Android NDK Receiver & Ring Buffer"]
    Receiver -->|"Opus Decode + Drop-Over-Delay"| Oboe["Google Oboe / AAudio Engine"]
    Oboe -->|"Bluetooth / BLE"| Headphones["Headphones / Earbuds"]
    Receiver -.->|"UDP :48500 Telemetry (Loss, Jitter, RTT)"| Encoder
```

### Adaptive Bitrate & Drop-Over-Delay Policy

| Network Condition | Opus Bitrate | In-Band FEC | Behavior |
| :--- | :--- | :--- | :--- |
| **Good Link** (`loss < 0.5%`, `jitter < 5 ms`) | `192 kbps` | Off | Full-quality 10 ms stereo streaming |
| **Moderate Congestion** (`loss 0.5–2.5%` or `jitter 5–12 ms`) | `128 → 96 kbps` | **On** | Zero added frame delay with forward error recovery |
| **Poor Link** (`loss > 2.5%` or `jitter > 12 ms`) | `64 kbps` | **On** | Surfaces `POOR_SIGNAL` warning in UI |
| **Late / Overfill Frames** (`fill > target + 10 ms` or old `seq_num`) | — | — | **Dropped immediately** to preserve real-time sync |

For full binary packet layouts (`AudioPacketHeader`, `TelemetryPacket`, `DiscoveryBeacon`), see [`PROTOCOL.md`](PROTOCOL.md).

---

## Quick Start

Clone the repository or download prebuilt binaries from [GitHub Releases](https://github.com/avik-goon/driftless/releases):

```bash
git clone https://github.com/avik-goon/driftless.git
cd driftless
```

### 1. Install on Windows 10/11 (`windows/`)

#### Option A: Install Prebuilt `.exe` or Portable `.zip` (Recommended)

Download [**`Driftless-Setup-1.4.0-x64.exe`**](https://github.com/avik-goon/driftless/releases/download/v1.4.0/Driftless-Setup-1.4.0-x64.exe) (or the portable [`driftless-win-x64.zip`](https://github.com/avik-goon/driftless/releases/download/v1.4.0/driftless-win-x64.zip)) and launch **Driftless**.

- **Firewall (if prompted or blocked):** Check the firewall option during setup, or run once in Administrator PowerShell/CMD:
  ```powershell
  netsh advfirewall firewall add rule name="Driftless Audio UDP" dir=in action=allow protocol=UDP localport=48500,48501
  ```
- **Phone Mic → Windows (Optional):** Install **VB-Audio Virtual Cable** (`CABLE Input` / `CABLE Output`) — Driftless auto-detects it.

#### Option B: Build from Source on Windows

Requires **Visual Studio 2022 Build Tools** (C++ workload), **CMake 3.20+**, and optionally **Inno Setup 6**:

```powershell
cd windows
.\packaging\build_windows.ps1
```

See [`windows/README.md`](windows/README.md) for Windows-specific CLI flags (`--device`, `--mic-device`, `--list-devices`).

---

### 2. Install on Ubuntu / Debian (`pc/`)

#### Option A: Install the Prebuilt `.deb` Package (Recommended)

Use **`apt install ./`** (rather than `dpkg -i`) so Ubuntu/Debian automatically downloads and configures all required audio, GTK3 tray, and QR dependencies in one command:

```bash
wget https://github.com/avik-goon/driftless/releases/download/v1.4.0/driftless-pc_1.4.0_amd64.deb
sudo apt update
sudo apt install -y ./driftless-pc_1.4.0_amd64.deb
```

Launch **Driftless Audio Bridge** from your desktop application menu or run `driftless-tray` in a terminal.

#### Linux PC Dependencies (for `.deb` / `dpkg -i` / Manual Setup)

If you prefer installing via `sudo dpkg -i driftless-pc_1.4.0_amd64.deb` or want to pre-install all runtime dependencies manually, install:

```bash
sudo apt update
sudo apt install -y \
  libc6 libstdc++6 libpulse0 pulseaudio-utils pipewire-pulse \
  python3 python3-gi gir1.2-gtk-3.0 gir1.2-ayatanaappindicator3-0.1 \
  gir1.2-notify-0.7 python3-qrcode python3-pil
```

- **Audio backend:** `pipewire-pulse` (modern Ubuntu/Debian) or `pulseaudio` (`libpulse0` + `pulseaudio-utils` for virtual sink & `pactl` routing).
- **System tray & QR pairing UI:** `python3`, `python3-gi`, `gir1.2-gtk-3.0`, `gir1.2-ayatanaappindicator3-0.1`, `gir1.2-notify-0.7`, `python3-qrcode`, `python3-pil`.
- **Opus codec:** Statically compiled into `driftless-pc` inside the `.deb`, so no extra `libopus` package is required for the prebuilt `.deb`.
- **Fixing `dpkg -i` dependency errors:** If `sudo dpkg -i driftless-pc_1.4.0_amd64.deb` reports missing packages, run:
  ```bash
  sudo apt-get install -f -y
  ```

#### Option B: Build the `.deb` Package or Binary from Source

**Build Prerequisites (Ubuntu/Debian):**
```bash
sudo apt update
sudo apt install -y build-essential cmake pkg-config libopus-dev libpulse-dev \
  pulseaudio-utils python3-gi gir1.2-gtk-3.0 gir1.2-ayatanaappindicator3-0.1 \
  gir1.2-notify-0.7 python3-qrcode python3-pil
```
*(Note: If `libopus-dev` is not installed, CMake automatically fetches Xiph Opus `v1.5.2` via `FetchContent`.)*

**Build `.deb` locally or compile directly:**
```bash
# Build local .deb package:
cd pc
./packaging/build_deb.sh
sudo apt install -y ./dist/driftless-pc_1.4.0_amd64.deb

# Or compile and run without installing system-wide:
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"

# Run the System Tray UI (recommended):
./src/tray_ui.py

# Or run the headless CLI daemon directly:
./build/driftless-pc
```

---

### 3. Install or Build on Android (`android/`)

#### Option A: Install Prebuilt APK (Recommended)

Download [**`driftless-android-1.3.0.apk`**](https://github.com/avik-goon/driftless/releases/download/v1.4.0/driftless-android-1.3.0.apk) directly on your Android 8.0+ phone and open it to install, or install via ADB:

```bash
adb install -r driftless-android-1.3.0.apk
```

#### Option B: Build from Source

**Requirements:**
- Android Studio / Android SDK (`compileSdk 35`, `minSdk 26` / Android 8.0+)
- Android NDK `27.2.12479018` & CMake `3.22.1`
- JDK 17

```bash
cd android
./gradlew assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

For signed release builds, provide `DRIFTLESS_KEYSTORE`, `DRIFTLESS_KEYSTORE_PASS`, `DRIFTLESS_KEY_ALIAS`, and `DRIFTLESS_KEY_PASS` environment variables before running `./gradlew assembleRelease`.

---

## Pairing & Everyday Usage

1. **Start the PC Bridge:** Launch `driftless-tray` (or `driftless-pc`). By default, Driftless creates a virtual audio sink so desktop audio routes exclusively to your phone without playing on PC speakers.
2. **Pair Your Phone:**
   - **Auto-Discovery (Same Wi-Fi LAN):** Driftless broadcasts a lightweight discovery beacon on UDP port `48501` every 2 seconds—tap the discovered host in the Android app.
   - **QR Code Pairing (LAN & Tailscale):** Click **Show Pairing QR & Tailscale IP...** in the tray menu and scan it with the Android app's offline QR scanner (`driftless://<ip>:<port>?ts=<tailscale_ip>&token=<hex>&name=<host>`).
   - **Direct IP / Tailscale:** Run `driftless-pc --target 100.x.y.z` to stream directly to your phone's Tailscale IP across networks.
3. **Complete Android Onboarding:** Grant battery optimization exemption and Bluetooth permissions in the in-app checklist so Android never throttles background UDP audio playback.

---

## CLI Reference (`driftless-pc`)

```text
Usage: driftless-pc [options]
  --port <port>         UDP port to listen/stream (default: 48500)
  --target <ip>         Optional direct phone IP (LAN or Tailscale 100.x.y.z)
  --token <hex>         Explicit non-zero 64-bit hex session token
  --rotate-token        Generate and persist a new pairing token
  --private             Omit pairing token from LAN discovery beacons
  --bitrate <bps>       Initial Opus bitrate 48000..320000 (default: 192000)
  --no-virtual-sink     Tap current speaker monitor instead of muting PC speakers
  --no-mic              Disable virtual PC microphone (Driftless_Phone_Mic)
  --mic-default         Set Driftless_Phone_Mic as system default input source
  --mic-gain <pct>      Virtual mic source volume 50..250% (default: 100)
  --no-fec              Disable Opus In-Band FEC on poor connections
  --json-status         Emit machine-readable JSON telemetry every 500 ms
  --help                Show this help
```

---

## Project Structure

```text
driftless/
├── common/                     # Shared binary UDP wire protocol header (protocol.hpp)
├── docs/assets/                # Animated SMIL SVG use-case diagrams for README
├── windows/                    # Windows 10/11 sender (C++20 WASAPI + WebView2 floating app)
│   ├── include/                # WASAPI capture, VB-Cable mic, Winsock2 sender headers
│   ├── src/                    # Daemon (main_win.cpp), high-res 10ms pacer, Winsock2 transport
│   ├── shell/                  # Native Win32 + WebView2 shell & system tray (main_shell.cpp)
│   ├── ui/                     # Floating glassmorphic mascot dashboard & offline QR encoder
│   └── packaging/              # driftless.ico, driftless.rc, Inno Setup script & build_windows.ps1
├── pc/                         # Linux PC sender (C++20 + GTK3 tray)
│   ├── include/                # Opus encoder, PulseAudio capture, UDP sender headers
│   ├── src/                    # Daemon (main.cpp) and GTK3 system tray (tray_ui.py)
│   ├── packaging/              # .deb builder, .desktop entry, SVG icon, systemd user service
│   └── CMakeLists.txt
├── android/                    # Android receiver (Kotlin + Jetpack Compose + NDK C++20)
│   └── app/src/main/
│       ├── cpp/                # Oboe/AAudio engine, Opus decoder, ring buffer, UDP receiver, JNI
│       └── java/com/driftless/audio/  # Compose UI, Foreground Service, QR pairing, permissions
├── PROTOCOL.md                 # Binary UDP wire protocol v1 & adaptive latency specification
├── CONTRIBUTING.md             # Contributor setup, PR checklist & starter areas
├── SECURITY.md                 # Vulnerability reporting & UDP/Tailscale security model
├── LICENSE                     # MIT License (Copyright © 2026 Avik Goon)
├── USAGE_POLICY.md             # Responsible use, security, privacy & third-party policy
├── CHANGELOG.md                # Release history (Semantic Versioning)
├── AGENTS.md                   # AI agent instructions & release version maintenance rules
└── README.md                   # Project documentation
```

---

## Contributing & Community

Contributions of all sizes are welcome—from bug reports and Wayland/KDE testing to Arch/Fedora packaging, Windows/macOS sender ports, and Compose UI enhancements:

- **Developer Guide:** Read [`CONTRIBUTING.md`](CONTRIBUTING.md) for PC/Android build steps and PR guidelines.
- **Starter Tasks:** Browse [`good first issue`](https://github.com/avik-goon/driftless/labels/good%20first%20issue) and [`help wanted`](https://github.com/avik-goon/driftless/labels/help%20wanted) issues.
- **Bug Reports & Ideas:** Open an issue using our [Issue Templates](https://github.com/avik-goon/driftless/issues/new/choose).
- **Security:** See [`SECURITY.md`](SECURITY.md) before disclosing protocol or token-handling vulnerabilities.

---

## Open Source License, Releases & Usage Policy

- **License:** Driftless is open-source software released under the [**MIT License**](LICENSE) (`Copyright (c) 2026 Avik Goon`). You are free to use, modify, and distribute this software in personal or commercial projects under the terms of the MIT License.
- **Usage Policy:** Operational guidelines, network safety practices, zero-telemetry commitments, third-party attributions, and branding expectations are documented in [**USAGE_POLICY.md**](USAGE_POLICY.md).
- **Releases & Contributors:** Version history is tracked in [**CHANGELOG.md**](CHANGELOG.md), and release versioning rules for contributors and AI agents are defined in [**AGENTS.md**](AGENTS.md).

---

## FAQ & Troubleshooting

<details>
<summary><strong>Which firewall ports do I need to open on Windows?</strong></summary>

Run once in Administrator PowerShell or Command Prompt (or check the firewall option in `Driftless-Setup-1.4.0-x64.exe`):
```powershell
netsh advfirewall firewall add rule name="Driftless Audio UDP" dir=in action=allow protocol=UDP localport=48500,48501
```
</details>

<details>
<summary><strong>How do I use Phone Mic → Windows?</strong></summary>

Install the free **VB-Audio Virtual Cable** driver (`CABLE Input` / `CABLE Output`). Driftless auto-detects `CABLE Input`, decodes your phone's mono Opus uplink with a `30 ms` hard-capped ring buffer, and lets you pick `CABLE Output` as your mic in Discord, Zoom, Meet, or OBS while Bluetooth headphones stay in **A2DP stereo**.
</details>

<details>
<summary><strong>Which firewall ports do I need to open on Ubuntu/Debian?</strong></summary>

Allow UDP port `48500` (audio stream and reverse telemetry) and optionally UDP port `48501` (LAN auto-discovery):
```bash
sudo ufw allow 48500/udp
sudo ufw allow 48501/udp
```
If you only stream over Tailscale (`tailscale0`), you can restrict these rules to your Tailscale interface.
</details>

<details>
<summary><strong>Does Driftless work with both PipeWire and PulseAudio?</strong></summary>

Yes. `driftless-pc` uses `libpulse-simple` and `pulseaudio-utils` (`pactl`), which work natively on both modern Ubuntu/Debian **PipeWire (`pipewire-pulse`)** setups and legacy **PulseAudio** systems.
</details>

<details>
<summary><strong>Can I hear audio on both my PC speakers and my phone?</strong></summary>

Yes. Pass `--no-virtual-sink` to `driftless-pc` or uncheck **Mute PC Speakers (Virtual Sink)** in the `driftless-tray` system tray menu.
</details>

<details>
<summary><strong>Why does audio sometimes drop briefly instead of lagging behind?</strong></summary>

That is intentional (**Drop-Over-Delay**). Whenever Wi-Fi interference pushes the Android jitter buffer past `target_buffer_ms + 10 ms`, Driftless discards aged frames and uses Opus PLC so your headphones stay synchronized with live PC audio.
</details>

---

## Author & Acknowledgments

- **Author & Maintainer:** **Avik Goon**
- **Powered by Open Source:** [Xiph Opus](https://opus-codec.org/), [Google Oboe](https://github.com/google/oboe), [PipeWire](https://pipewire.org/) / [PulseAudio](https://www.freedesktop.org/wiki/Software/PulseAudio/), [Jetpack Compose](https://developer.android.com/compose), and [ZXing Android Embedded](https://github.com/journeyapps/zxing-android-embedded).
