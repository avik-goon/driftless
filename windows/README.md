# Driftless for Windows (`windows/`)

Native **Windows 10/11 (`x64`)** sender and floating glassmorphic mascot desktop app for **Driftless**, wire-compatible with the existing Android receiver (`v1.3.0+`) over Wi-Fi LAN and Tailscale.

## Components

- **`driftless-pc.exe` (C++20 Core Engine):**
  - **WASAPI Loopback Capture** (`AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | SRC_DEFAULT_QUALITY`) outputting exact `48 kHz` stereo `S16LE` 10 ms frames under **MMCSS `"Pro Audio"`** thread priority.
  - **Auto-Mute PC Speakers** via `IAudioEndpointVolume` (saves and restores your original mute state cleanly on exit, Ctrl+C, or tray quit).
  - **Adaptive Opus Encoder** reused directly from `pc/src/opus_codec.cpp` and `common/protocol.hpp` (`192 → 112 → 64 kbps` + In-Band FEC).
  - **Winsock2 Transport** with LAN broadcast discovery (`UDP :48501`), Tailscale `100.64.0.0/10` detection, and persistent token storage at `%APPDATA%\driftless\token`.
  - **Phone Mic → Windows** via optional **VB-Audio Virtual Cable** (`CABLE Input`) with a hard-capped `30 ms` Drop-Over-Delay SPSC ring buffer.
- **`driftless-win.exe` (Win32 + WebView2 Floating Mascot Shell):**
  - Hosts the floating glassmorphic **3D-shaded monkey mascot dashboard** (`windows/ui/`) inside Windows' built-in Edge WebView2 Runtime.
  - Real offline scannable QR code (`windows/ui/qrcode.js`), live outgoing RMS audio energy driving the mascot's dance, system tray icon, and optional Windows startup toggle.

## Quick Start

1. Allow UDP ports `48500` and `48501` in **Windows Defender Firewall** (Run PowerShell/CMD as Administrator):
   ```powershell
   netsh advfirewall firewall add rule name="Driftless Audio UDP" dir=in action=allow protocol=UDP localport=48500,48501
   ```
2. *(Optional, for Phone Mic → Windows)* Install **VB-Audio Virtual Cable** (`CABLE Input` / `CABLE Output`). Driftless auto-detects it.
3. Launch **`driftless-win.exe`** (or run **`driftless-pc.exe`** headlessly in a terminal).
4. Scan the pairing QR code from the **Driftless Android app** (or pick your Windows PC from LAN auto-discovery).

## CLI Reference (`driftless-pc.exe`)

```text
Usage: driftless-pc.exe [options]
  --port <port>         UDP port to listen/stream (default: 48500)
  --target <ip>         Optional direct phone IP (LAN or Tailscale 100.x.y.z)
  --token <hex>         Explicit non-zero 64-bit hex session token
  --rotate-token        Generate and persist a new pairing token
  --private             Omit pairing token from LAN discovery beacons
  --bitrate <bps>       Initial Opus bitrate 48000..320000 (default: 192000)
  --device <id>         WASAPI render endpoint ID to loopback-capture
  --mic-device <id>     WASAPI render endpoint ID for Phone Mic (default: auto VB-Cable)
  --list-devices        Print active Windows audio render endpoints as JSON and exit
  --no-virtual-sink     Do not mute Windows speakers (dual-listen mode)
  --no-mic              Disable Phone Mic -> VB-Cable output
  --mic-gain <pct>      Virtual mic gain trim 50..250% (default: 100)
  --no-fec              Disable Opus In-Band FEC on poor connections
  --json-status         Emit machine-readable JSON telemetry & accept stdin commands
  --help                Show this help
```

## Build from Source (Windows)

Requires **Visual Studio 2022 Build Tools** (C++ workload) and **CMake 3.20+**:

```powershell
cd windows
.\packaging\build_windows.ps1
```

This fetches Xiph Opus `v1.5.2` and the official Microsoft WebView2 NuGet SDK automatically and writes `windows/dist/driftless-win-x64.zip`.
