#include "net_sender_win.hpp"
#include "opus_codec.hpp"
#include "protocol.hpp"
#include "wasapi_capture.hpp"
#include "wasapi_mic.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>

#include <atomic>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

std::atomic<bool> g_running{true};

void handle_signal(int) {
    g_running.store(false, std::memory_order_relaxed);
}

BOOL WINAPI console_ctrl_handler(DWORD ctrl_type) {
    switch (ctrl_type) {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
        case CTRL_CLOSE_EVENT:
        case CTRL_SHUTDOWN_EVENT:
            g_running.store(false, std::memory_order_relaxed);
            return TRUE;
        default:
            return FALSE;
    }
}

uint64_t generate_random_token() {
    std::random_device rd;
    uint64_t hi = static_cast<uint64_t>(rd());
    uint64_t lo = static_cast<uint64_t>(rd());
    uint64_t tok = (hi << 32) ^ lo;
    return tok == 0 ? 0x44524946544C4553ULL : tok;
}

std::string to_hex_token(uint64_t token) {
    std::ostringstream oss;
    oss << std::hex << std::setw(16) << std::setfill('0') << token;
    return oss.str();
}

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned char>(c));
                    out += buf;
                } else {
                    out += c;
                }
        }
    }
    return out;
}

std::filesystem::path get_token_file_path() {
    char* appdata = nullptr;
    size_t len = 0;
    if (_dupenv_s(&appdata, &len, "APPDATA") == 0 && appdata && *appdata) {
        std::filesystem::path dir = std::filesystem::path(appdata) / "driftless";
        free(appdata);
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        return dir / "token";
    }
    if (appdata) free(appdata);
    return {};
}

uint64_t load_or_create_persistent_token(bool rotate) {
    auto path = get_token_file_path();
    if (!rotate && !path.empty()) {
        std::ifstream in(path);
        std::string hex;
        if (in >> hex && !hex.empty()) {
            try {
                uint64_t parsed = std::stoull(hex, nullptr, 16);
                if (parsed != 0) return parsed;
            } catch (...) {
            }
        }
    }

    uint64_t tok = generate_random_token();
    if (!path.empty()) {
        std::ofstream out(path, std::ios::trunc);
        if (out) {
            out << to_hex_token(tok) << "\n";
        }
    }
    return tok;
}

void print_devices_json() {
    auto list = driftless::WasapiCapture::list_render_endpoints();
    std::cout << "{\"event\":\"devices\",\"endpoints\":[";
    for (size_t i = 0; i < list.size(); ++i) {
        if (i > 0) std::cout << ",";
        std::cout << "{\"id\":\"" << json_escape(list[i].id)
                  << "\",\"name\":\"" << json_escape(list[i].name)
                  << "\",\"is_default\":" << (list[i].is_default ? "true" : "false")
                  << ",\"is_vb_cable\":" << (list[i].is_vb_cable ? "true" : "false") << "}";
    }
    std::cout << "]}" << std::endl;
}

void print_usage() {
    std::cout << "Usage: driftless-pc.exe [options]\n"
              << "  --port <port>         UDP port to listen/stream (default: 48500)\n"
              << "  --target <ip>         Optional direct phone IP (LAN or Tailscale 100.x.y.z)\n"
              << "  --token <hex>         Explicit non-zero 64-bit hex session token\n"
              << "  --rotate-token        Generate and persist a new pairing token\n"
              << "  --private             Omit pairing token from LAN discovery beacons\n"
              << "  --bitrate <bps>       Initial Opus bitrate 48000..320000 (default: 192000)\n"
              << "  --device <id>         WASAPI render endpoint ID to loopback-capture\n"
              << "  --mic-device <id>     WASAPI render endpoint ID for Phone Mic (default: auto VB-Cable)\n"
              << "  --list-devices        Print active Windows audio render endpoints as JSON and exit\n"
              << "  --no-virtual-sink     Do not mute Windows speakers (dual-listen mode)\n"
              << "  --no-mic              Disable Phone Mic -> VB-Cable output\n"
              << "  --mic-gain <pct>      Virtual mic gain trim 50..250% (default: 100)\n"
              << "  --no-fec              Disable Opus In-Band FEC on poor connections\n"
              << "  --json-status         Emit machine-readable JSON telemetry & accept stdin commands\n"
              << "  --help                Show this help\n";
}

} // namespace

int main(int argc, char** argv) {
    uint16_t port = driftless::kDefaultStreamPort;
    std::string fixed_target;
    std::string capture_device_id;
    std::string mic_device_id;
    bool has_explicit_token = false;
    uint64_t explicit_token = 0;
    bool rotate_token = false;
    bool private_discovery = false;
    int bitrate = 192000;
    bool mute_pc_speakers = true;
    bool enable_mic = true;
    int mic_gain_pct = 100;
    bool allow_fec = true;
    bool json_status = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            port = static_cast<uint16_t>(std::stoi(argv[++i]));
        } else if (arg == "--target" && i + 1 < argc) {
            fixed_target = argv[++i];
        } else if (arg == "--token" && i + 1 < argc) {
            explicit_token = std::stoull(argv[++i], nullptr, 16);
            has_explicit_token = true;
        } else if (arg == "--rotate-token") {
            rotate_token = true;
        } else if (arg == "--private") {
            private_discovery = true;
        } else if (arg == "--bitrate" && i + 1 < argc) {
            bitrate = std::stoi(argv[++i]);
        } else if (arg == "--device" && i + 1 < argc) {
            capture_device_id = argv[++i];
        } else if (arg == "--mic-device" && i + 1 < argc) {
            mic_device_id = argv[++i];
        } else if (arg == "--list-devices") {
            print_devices_json();
            return 0;
        } else if (arg == "--no-virtual-sink") {
            mute_pc_speakers = false;
        } else if (arg == "--no-mic") {
            enable_mic = false;
        } else if (arg == "--mic-gain" && i + 1 < argc) {
            mic_gain_pct = std::stoi(argv[++i]);
        } else if (arg == "--no-fec") {
            allow_fec = false;
        } else if (arg == "--json-status") {
            json_status = true;
        } else if (arg == "--help" || arg == "-h") {
            print_usage();
            return 0;
        } else {
            std::cerr << "Unknown option: " << arg << "\n";
            print_usage();
            return 1;
        }
    }

    if (has_explicit_token && explicit_token == 0) {
        std::cerr << "Error: --token cannot be zero.\n";
        return 1;
    }

    uint64_t token = has_explicit_token
                         ? explicit_token
                         : load_or_create_persistent_token(rotate_token);

    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);
    SetConsoleCtrlHandler(console_ctrl_handler, TRUE);

    driftless::NetSenderWin sender;
    std::string err;
    if (!sender.init(port, token, fixed_target, private_discovery, err)) {
        std::cerr << "Network init error: " << err << "\n";
        return 1;
    }

    driftless::AdaptiveOpusEncoder encoder;
    if (!encoder.init(bitrate, allow_fec, err)) {
        std::cerr << "Opus init error: " << err << "\n";
        return 1;
    }

    driftless::WasapiCapture capture;
    if (!capture.start(mute_pc_speakers, capture_device_id, err)) {
        std::cerr << "WASAPI capture error: " << err << "\n";
        return 1;
    }

    driftless::WasapiMic virtual_mic;
    bool mic_started = false;
    if (enable_mic) {
        if (virtual_mic.start(mic_device_id, mic_gain_pct, err)) {
            mic_started = true;
            sender.set_mic_callback([&virtual_mic](uint32_t seq, uint8_t flags,
                                                   const uint8_t* data, uint16_t len) {
                virtual_mic.push_opus_frame(seq, flags, data, len);
            });
        } else if (!json_status) {
            std::cerr << "Note: virtual mic unavailable: " << err << "\n";
        }
    }

    std::atomic<bool> mic_forwarding{mic_started};
    std::thread stdin_thread;
    if (json_status) {
        stdin_thread = std::thread([&]() {
            std::string line;
            while (g_running.load(std::memory_order_relaxed) && std::getline(std::cin, line)) {
                while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
                if (line == "stop" || line == "quit") {
                    g_running.store(false, std::memory_order_relaxed);
                    break;
                } else if (line == "mute on") {
                    capture.set_speaker_muted(true);
                } else if (line == "mute off") {
                    capture.set_speaker_muted(false);
                } else if (line == "mic on" && mic_started) {
                    mic_forwarding.store(true, std::memory_order_relaxed);
                    sender.set_mic_callback([&virtual_mic](uint32_t seq, uint8_t flags,
                                                           const uint8_t* data, uint16_t len) {
                        virtual_mic.push_opus_frame(seq, flags, data, len);
                    });
                } else if (line == "mic off") {
                    mic_forwarding.store(false, std::memory_order_relaxed);
                    sender.set_mic_callback(nullptr);
                } else if (line.rfind("gain ", 0) == 0) {
                    try {
                        virtual_mic.set_gain_pct(std::stoi(line.substr(5)));
                    } catch (...) {
                    }
                }
            }
        });
        stdin_thread.detach();
    }

    std::string lan_ip = sender.primary_lan_ip();
    std::string ts_ip = sender.tailscale_ip();
    std::string hex_tok = to_hex_token(token);

    std::ostringstream uri;
    uri << "driftless://" << lan_ip << ":" << port << "?token=" << hex_tok
        << "&name=" << sender.hostname();
    if (!ts_ip.empty()) uri << "&ts=" << ts_ip;

    if (json_status) {
        std::cout << "{\"event\":\"started\",\"platform\":\"windows\",\"lan_ip\":\""
                  << json_escape(lan_ip) << "\",\"tailscale_ip\":\"" << json_escape(ts_ip)
                  << "\",\"port\":" << port << ",\"token\":\"" << hex_tok
                  << "\",\"hostname\":\"" << json_escape(sender.hostname())
                  << "\",\"uri\":\"" << json_escape(uri.str())
                  << "\",\"device_name\":\"" << json_escape(capture.active_device_name())
                  << "\",\"virtual_sink\":" << (capture.is_speaker_muted() ? "true" : "false")
                  << ",\"virtual_mic\":" << (virtual_mic.is_active() ? "true" : "false")
                  << ",\"vb_cable\":" << (virtual_mic.is_vb_cable_detected() ? "true" : "false")
                  << ",\"mic_device\":\"" << json_escape(virtual_mic.device_name())
                  << "\",\"private\":" << (private_discovery ? "true" : "false") << "}"
                  << std::endl;
    } else {
        std::cout << "=====================================================\n"
                  << " Driftless Windows Audio Bridge (WASAPI Zero-Lag)\n"
                  << "=====================================================\n"
                  << " Audio Source : " << capture.active_device_name() << "\n"
                  << " PC Speakers  : " << (capture.is_speaker_muted() ? "Muted (auto-restores on exit)" : "Unmuted (dual-listen)") << "\n"
                  << " Virtual Mic  : " << (virtual_mic.is_active() ? virtual_mic.device_name() : "(VB-Cable not detected or disabled)") << "\n"
                  << " LAN IP       : " << lan_ip << ":" << port << "\n"
                  << " Tailscale IP : " << (ts_ip.empty() ? "(not detected)" : ts_ip + ":" + std::to_string(port)) << "\n"
                  << " Session Token: " << hex_tok
                  << (private_discovery ? " (private: hidden from LAN broadcast)" : "") << "\n"
                  << " Pairing URI  : " << uri.str() << "\n"
                  << "=====================================================\n"
                  << " Waiting for Android app connection (Ctrl+C to quit & restore mute)...\n";
    }

    std::vector<int16_t> pcm_buf(driftless::kFrameSamples * driftless::kChannels);
    uint8_t opus_buf[driftless::kMaxPayloadBytes];
    uint32_t seq_num = 1;
    uint64_t last_status_us = driftless::monotonic_now_us();
    bool was_connected = false;

    while (g_running.load(std::memory_order_relaxed)) {
        if (!capture.read_frame(pcm_buf.data(), g_running, err)) {
            if (g_running.load(std::memory_order_relaxed)) {
                std::cerr << "Capture stopped: " << err << "\n";
            }
            break;
        }

        uint64_t now_us = driftless::monotonic_now_us();
        auto tel = sender.telemetry();
        if (tel.connected) {
            encoder.adapt_to_network(tel.loss_permille, tel.jitter_us);
            int encoded_len = encoder.encode_frame(pcm_buf.data(), opus_buf, sizeof(opus_buf));
            if (encoded_len > 0) {
                uint8_t flags = driftless::kFlagOpus;
                if (encoder.fec_enabled()) flags |= driftless::kFlagFec;
                if (!was_connected) flags |= driftless::kFlagDiscontinuity;
                sender.send_audio_packet(seq_num++, now_us, flags, opus_buf,
                                         static_cast<uint16_t>(encoded_len));
            }
            was_connected = true;
        } else {
            was_connected = false;
        }

        uint64_t interval_us = json_status ? 250'000ULL : 500'000ULL;
        if (now_us - last_status_us >= interval_us) {
            last_status_us = now_us;
            double loss_pct = static_cast<double>(tel.loss_permille) / 10.0;
            double rtt_ms = static_cast<double>(tel.rtt_us) / 1000.0;
            double jit_ms = static_cast<double>(tel.jitter_us) / 1000.0;

            if (json_status) {
                std::cout << "{\"event\":\"telemetry\",\"connected\":"
                          << (tel.connected ? "true" : "false") << ",\"client_ip\":\""
                          << json_escape(tel.client_ip) << "\",\"tailscale\":"
                          << (tel.via_tailscale ? "true" : "false") << ",\"rtt_ms\":"
                          << std::fixed << std::setprecision(1) << rtt_ms << ",\"jitter_ms\":"
                          << jit_ms << ",\"loss_pct\":" << loss_pct << ",\"bitrate_kbps\":"
                          << (encoder.current_bitrate_bps() / 1000) << ",\"fec\":"
                          << (encoder.fec_enabled() ? "true" : "false") << ",\"poor_signal\":"
                          << (tel.poor_signal ? "true" : "false") << ",\"buffer_ms\":"
                          << tel.buffer_fill_ms << ",\"late_drops\":" << tel.late_drops_total
                          << ",\"energy_pct\":" << capture.energy_pct()
                          << ",\"muted_pc\":" << (capture.is_speaker_muted() ? "true" : "false")
                          << ",\"mic_rx\":" << (mic_forwarding.load() && virtual_mic.is_receiving_audio() ? "true" : "false")
                          << ",\"mic_level_pct\":" << virtual_mic.mic_level_pct()
                          << ",\"vb_cable\":" << (virtual_mic.is_vb_cable_detected() ? "true" : "false")
                          << "}" << std::endl;
            } else if (tel.connected) {
                std::cout << "\r[" << (tel.via_tailscale ? "Tailscale" : "LAN") << " "
                          << tel.client_ip << "] RTT: " << std::fixed << std::setprecision(1)
                          << rtt_ms << "ms | Jitter: " << jit_ms << "ms | Loss: " << loss_pct
                          << "% | Opus: " << (encoder.current_bitrate_bps() / 1000) << "kbps"
                          << (encoder.fec_enabled() ? "+FEC" : "")
                          << (virtual_mic.is_receiving_audio() ? " | Mic:RX" : "")
                          << (tel.poor_signal ? "  [POOR SIGNAL!]" : "                ")
                          << std::flush;
            }
        }
    }

    capture.stop();
    sender.set_mic_callback(nullptr);
    sender.close_sockets();
    virtual_mic.stop();
    if (!json_status) {
        std::cout << "\nRestored Windows audio mute state. Goodbye!\n";
    }
    return 0;
}
