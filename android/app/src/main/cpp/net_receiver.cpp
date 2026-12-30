#include "net_receiver.hpp"
#include "packet_gap.hpp"

#include <algorithm>
#include <android/log.h>
#include <arpa/inet.h>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <netdb.h>
#include <netinet/ip.h>
#include <opus.h>
#include <poll.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <unistd.h>

#define LOG_TAG "DriftlessNet"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace driftless {

NetReceiver::~NetReceiver() {
    stop();
}

bool NetReceiver::start(const std::string& host_or_ip, uint16_t port, uint64_t session_token,
                        int target_buffer_ms, std::string& error_out) {
    stop();

    if (session_token == 0) {
        error_out = "Session token is required (scan PC QR code or enter 16-char hex token)";
        last_error_ = error_out;
        return false;
    }

    host_or_ip_ = host_or_ip;
    port_ = port;
    session_token_ = session_token;
    last_error_.clear();

    int opus_err = OPUS_OK;
    decoder_ = opus_decoder_create(static_cast<opus_int32>(kSampleRate), kChannels, &opus_err);
    if (opus_err != OPUS_OK || !decoder_) {
        error_out = std::string("Opus decoder init failed: ") + opus_strerror(opus_err);
        last_error_ = error_out;
        return false;
    }

    // Resolve IPv4 or Tailscale MagicDNS hostname
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    std::string port_str = std::to_string(port_);
    int gai = getaddrinfo(host_or_ip_.c_str(), port_str.c_str(), &hints, &res);
    if (gai != 0 || !res) {
        error_out = std::string("Cannot resolve host '") + host_or_ip_ + "': " + gai_strerror(gai);
        last_error_ = error_out;
        opus_decoder_destroy(decoder_);
        decoder_ = nullptr;
        return false;
    }

    sock_fd_ = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock_fd_ < 0) {
        error_out = std::string("UDP socket failed: ") + strerror(errno);
        last_error_ = error_out;
        freeaddrinfo(res);
        opus_decoder_destroy(decoder_);
        decoder_ = nullptr;
        return false;
    }

    int tos = 0xB8;
    setsockopt(sock_fd_, IPPROTO_IP, IP_TOS, &tos, sizeof(tos));

    // Keep kernel receive buffer small so stale bursts don't queue up in OS
    int rcvbuf = 32 * 1024;
    setsockopt(sock_fd_, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof(rcvbuf));

    if (connect(sock_fd_, res->ai_addr, res->ai_addrlen) < 0) {
        error_out = std::string("UDP connect failed: ") + strerror(errno);
        last_error_ = error_out;
        close(sock_fd_);
        sock_fd_ = -1;
        freeaddrinfo(res);
        opus_decoder_destroy(decoder_);
        decoder_ = nullptr;
        return false;
    }
    freeaddrinfo(res);

    if (!audio_engine_.start(target_buffer_ms, error_out)) {
        last_error_ = error_out;
        close(sock_fd_);
        sock_fd_ = -1;
        opus_decoder_destroy(decoder_);
        decoder_ = nullptr;
        return false;
    }

    connected_.store(false, std::memory_order_relaxed);
    poor_signal_.store(false, std::memory_order_relaxed);
    rtt_ms_x10_.store(0, std::memory_order_relaxed);
    jitter_ms_x10_.store(0, std::memory_order_relaxed);
    loss_permille_.store(0, std::memory_order_relaxed);
    late_drops_total_.store(0, std::memory_order_relaxed);
    packets_rx_total_.store(0, std::memory_order_relaxed);
    effective_target_ms_.store(static_cast<uint32_t>(audio_engine_.target_buffer_ms()),
                               std::memory_order_relaxed);

    running_.store(true, std::memory_order_release);
    rx_thread_ = std::thread(&NetReceiver::rx_loop, this);
    return true;
}

void NetReceiver::stop() {
    mic_capture_.stop();
    if (running_.exchange(false, std::memory_order_acq_rel)) {
        if (sock_fd_ >= 0) {
            send_control(kMsgGoodbye, 0, 0, 0, 0, 0);
            shutdown(sock_fd_, SHUT_RDWR);
        }
        if (rx_thread_.joinable()) {
            rx_thread_.join();
        }
    }
    audio_engine_.stop();
    if (sock_fd_ >= 0) {
        close(sock_fd_);
        sock_fd_ = -1;
    }
    if (decoder_) {
        opus_decoder_destroy(decoder_);
        decoder_ = nullptr;
    }
    connected_.store(false, std::memory_order_relaxed);
    poor_signal_.store(false, std::memory_order_relaxed);
}

void NetReceiver::set_target_buffer_ms(int ms) {
    audio_engine_.set_target_buffer_ms(ms);
    effective_target_ms_.store(static_cast<uint32_t>(audio_engine_.target_buffer_ms()),
                               std::memory_order_relaxed);
}

bool NetReceiver::set_mic_enabled(bool enabled, int builtin_mic_device_id, std::string& error_out) {
    if (!enabled) {
        mic_capture_.stop();
        return true;
    }
    if (!running_.load(std::memory_order_acquire) || sock_fd_ < 0) {
        error_out = "Connect audio bridge before enabling phone mic";
        return false;
    }
    return mic_capture_.start(sock_fd_, session_token_, builtin_mic_device_id, error_out);
}

void NetReceiver::set_mic_muted(bool muted) {
    mic_capture_.set_muted(muted);
}

void NetReceiver::set_mic_boost_mode(int mode) {
    mic_capture_.set_boost_mode(mode);
}

void NetReceiver::send_control(uint8_t msg_type, uint32_t last_seq, uint64_t echo_tx_ts,
                               uint16_t loss_permille, uint16_t jitter_us_div10,
                               uint16_t late_drops) {
    if (sock_fd_ < 0) return;
    TelemetryPacket pkt{};
    pkt.magic = kProtocolMagic;
    pkt.msg_type = msg_type;
    uint8_t buf_bits = static_cast<uint8_t>(audio_engine_.target_buffer_ms()) & kTelBufferMask;
    uint8_t flag_bits = poor_signal_.load(std::memory_order_relaxed) ? kTelFlagPoorSignal : 0;
    pkt.target_buffer_ms = static_cast<uint8_t>(buf_bits | flag_bits);
    pkt.last_seq_num = last_seq;
    pkt.echo_tx_timestamp_us = echo_tx_ts;
    pkt.client_timestamp_us = monotonic_now_us();
    pkt.session_token = session_token_;
    pkt.loss_permille = loss_permille;
    pkt.jitter_us_div10 = jitter_us_div10;
    pkt.buffer_fill_ms = static_cast<uint16_t>(audio_engine_.buffer_fill_ms());
    pkt.late_drops = late_drops;
    send(sock_fd_, &pkt, sizeof(pkt), MSG_DONTWAIT);
}

void NetReceiver::rx_loop() {
    setpriority(PRIO_PROCESS, 0, -16);

    uint8_t rx_buf[sizeof(AudioPacketHeader) + kMaxPayloadBytes + 64];
    int16_t pcm_out[kFrameSamples * kChannels];

    uint32_t expected_seq = 0;
    bool have_seq = false;
    uint64_t last_tx_ts = 0;
    uint64_t last_arrival_us = 0;
    int64_t last_transit_delta = 0;
    double jitter_us = 0.0;

    uint32_t win_received = 0;
    uint32_t win_lost = 0;
    uint16_t cur_loss_permille = 0;
    uint32_t late_drops_window = 0;
    uint32_t prev_underruns = 0;

    uint64_t last_hello_us = 0;
    uint64_t last_telemetry_us = monotonic_now_us();
    uint64_t last_packet_us = 0;
    uint64_t connected_since_us = 0;
    uint64_t last_bonus_up_us = 0;
    uint32_t clean_windows = 0;
    uint32_t bad_signal_streak = 0;
    uint32_t good_signal_streak = 0;

    // Immediate HELLO on connect
    send_control(kMsgHello, 0, 0, 0, 0, 0);
    last_hello_us = monotonic_now_us();

    pollfd pfd{};
    pfd.fd = sock_fd_;
    pfd.events = POLLIN;

    while (running_.load(std::memory_order_acquire)) {
        int pr = poll(&pfd, 1, 20);
        uint64_t now_us = monotonic_now_us();

        if (pr > 0 && (pfd.revents & POLLIN)) {
            while (running_.load(std::memory_order_acquire)) {
                ssize_t n = recv(sock_fd_, rx_buf, sizeof(rx_buf), MSG_DONTWAIT);
                if (n < 0) break;
                now_us = monotonic_now_us();

                if (n == static_cast<ssize_t>(sizeof(TelemetryPacket))) {
                    TelemetryPacket tp{};
                    std::memcpy(&tp, rx_buf, sizeof(tp));
                    if (tp.magic == kProtocolMagic && tp.msg_type == kMsgServerAck &&
                        tp.session_token != 0 && tp.session_token == session_token_) {
                        if (!connected_.exchange(true, std::memory_order_relaxed)) {
                            connected_since_us = now_us;
                        }
                        last_packet_us = now_us;
                        if (tp.echo_tx_timestamp_us > 0 && now_us >= tp.echo_tx_timestamp_us) {
                            uint64_t rtt = now_us - tp.echo_tx_timestamp_us;
                            if (rtt < 5000000) {
                                rtt_ms_x10_.store(static_cast<uint32_t>(rtt / 100),
                                                  std::memory_order_relaxed);
                            }
                        }
                    }
                    continue;
                }

                if (n < static_cast<ssize_t>(sizeof(AudioPacketHeader))) continue;

                AudioPacketHeader hdr{};
                std::memcpy(&hdr, rx_buf, sizeof(hdr));
                if (hdr.magic != kProtocolMagic) continue;
                if (hdr.session_token == 0 || hdr.session_token != session_token_) continue;
                if (hdr.payload_len > kMaxPayloadBytes ||
                    n < static_cast<ssize_t>(sizeof(AudioPacketHeader) + hdr.payload_len)) {
                    continue;
                }

                if (!connected_.exchange(true, std::memory_order_relaxed)) {
                    connected_since_us = now_us;
                }
                last_packet_us = now_us;
                last_tx_ts = hdr.tx_timestamp_us;
                packets_rx_total_.fetch_add(1, std::memory_order_relaxed);

                // RFC 3550 inter-arrival jitter estimator (microseconds)
                if (last_arrival_us != 0) {
                    int64_t transit = static_cast<int64_t>(now_us) - static_cast<int64_t>(hdr.tx_timestamp_us);
                    int64_t d = transit - last_transit_delta;
                    if (d < 0) d = -d;
                    jitter_us += (static_cast<double>(d) - jitter_us) / 16.0;
                    last_transit_delta = transit;
                } else {
                    last_transit_delta = static_cast<int64_t>(now_us) - static_cast<int64_t>(hdr.tx_timestamp_us);
                }
                last_arrival_us = now_us;

                const uint8_t* payload = rx_buf + sizeof(AudioPacketHeader);

                if (!have_seq || (hdr.version_flags & kFlagDiscontinuity)) {
                    have_seq = true;
                    expected_seq = hdr.seq_num;
                }

                const auto gap = classify_gap(expected_seq, hdr.seq_num);
                if (gap.late) {
                    // Too late — Drop-Over-Delay policy refuses to queue old audio
                    late_drops_window++;
                    late_drops_total_.fetch_add(1, std::memory_order_relaxed);
                    continue;
                }

                uint32_t hard_cap = audio_engine_.effective_hard_cap_frames();
                if (gap.missing) {
                    win_lost += gap.missing;
                    if (!gap.reset_decoder()) {
                        // Recover 1-2 missing 10ms frames cleanly via Opus FEC / PLC
                        for (uint32_t g = 0; g < gap.missing; ++g) {
                            int decoded = gap.use_fec(g, hdr.version_flags & kFlagFec)
                                              ? opus_decode(decoder_, payload, hdr.payload_len,
                                                            pcm_out, kFrameSamples, 1)
                                              : opus_decode(decoder_, nullptr, 0, pcm_out,
                                                            kFrameSamples, 0);
                            if (decoded == static_cast<int>(kFrameSamples) &&
                                audio_engine_.is_stream_started()) {
                                audio_engine_.ring_buffer().push(pcm_out, kFrameSamples, hard_cap);
                            }
                        }
                    } else {
                        // Large stall: reset decoder state and jump straight to live edge (zero lag!)
                        opus_decoder_ctl(decoder_, OPUS_RESET_STATE);
                        audio_engine_.ring_buffer().reset();
                        late_drops_window += gap.missing;
                        late_drops_total_.fetch_add(gap.missing, std::memory_order_relaxed);
                    }
                }

                int decoded = opus_decode(decoder_, payload, hdr.payload_len, pcm_out,
                                          kFrameSamples, 0);
                if (decoded == static_cast<int>(kFrameSamples) &&
                    audio_engine_.is_stream_started()) {
                    uint32_t buf_dropped =
                        audio_engine_.ring_buffer().push(pcm_out, kFrameSamples, hard_cap);
                    if (buf_dropped > 0) {
                        uint32_t frames_dropped = (buf_dropped + kFrameSamples - 1) / kFrameSamples;
                        late_drops_window += frames_dropped;
                        late_drops_total_.fetch_add(frames_dropped, std::memory_order_relaxed);
                    }
                }

                win_received++;
                expected_seq = hdr.seq_num + 1;
            }
        }

        // Pull late drops triggered inside the Oboe audio thread
        uint32_t engine_dropped_samples = audio_engine_.consume_late_drops_frames();
        if (engine_dropped_samples > 0) {
            uint32_t fdrop = std::max(1U, engine_dropped_samples / kFrameSamples);
            late_drops_window += fdrop;
            late_drops_total_.fetch_add(fdrop, std::memory_order_relaxed);
        }

        // Send periodic HELLO while waiting, or TELEMETRY every 250ms while streaming
        if (!connected_.load(std::memory_order_relaxed)) {
            if (now_us - last_hello_us >= 500'000ULL) {
                send_control(kMsgHello, 0, 0, 0, 0, 0);
                last_hello_us = now_us;
            }
        } else {
            if (last_packet_us != 0 && (now_us - last_packet_us) > 5'000'000ULL) {
                connected_.store(false, std::memory_order_relaxed);
                poor_signal_.store(false, std::memory_order_relaxed);
                audio_engine_.set_adaptive_bonus_ms(0);
                effective_target_ms_.store(static_cast<uint32_t>(audio_engine_.target_buffer_ms()),
                                           std::memory_order_relaxed);
                connected_since_us = 0;
                clean_windows = 0;
                bad_signal_streak = 0;
                good_signal_streak = 0;
                have_seq = false;
                send_control(kMsgHello, 0, 0, 0, 0, 0);
                last_hello_us = now_us;
            } else if (now_us - last_telemetry_us >= 250'000ULL) {
                uint32_t total = win_received + win_lost;
                cur_loss_permille = (total > 0)
                                        ? static_cast<uint16_t>(std::min(1000U, (win_lost * 1000U) / total))
                                        : 0;
                uint16_t jit_div10 = static_cast<uint16_t>(
                    std::min(65535.0, jitter_us / 10.0));
                uint16_t drops_u16 = static_cast<uint16_t>(std::min(65535U, late_drops_window));

                uint32_t cur_underruns = audio_engine_.underrun_count();
                uint32_t underruns_window = (cur_underruns >= prev_underruns)
                                                ? (cur_underruns - prev_underruns)
                                                : 0;
                prev_underruns = cur_underruns;

                loss_permille_.store(cur_loss_permille, std::memory_order_relaxed);
                jitter_ms_x10_.store(static_cast<uint32_t>(jitter_us / 100.0),
                                     std::memory_order_relaxed);

                // Ignore initial ~1.5s startup stabilization before adapting or flagging poor link
                bool past_grace = (connected_since_us != 0) &&
                                  (now_us - connected_since_us >= 1'500'000ULL);
                int cur_bonus = audio_engine_.adaptive_bonus_ms();
                int max_bonus = audio_engine_.max_adaptive_bonus_ms();
                int eff_target = audio_engine_.target_buffer_ms();

                if (past_grace) {
                    double jitter_threshold_us = std::max(10000.0, static_cast<double>(eff_target) * 750.0);
                    if (underruns_window > 0 || jitter_us >= jitter_threshold_us) {
                        clean_windows = 0;
                        if (cur_bonus < max_bonus && (now_us - last_bonus_up_us >= 500'000ULL)) {
                            cur_bonus = std::min(max_bonus, cur_bonus + 5);
                            audio_engine_.set_adaptive_bonus_ms(cur_bonus);
                            last_bonus_up_us = now_us;
                        }
                    } else if (underruns_window == 0 && cur_loss_permille < 5 && jitter_us < 7000.0) {
                        clean_windows++;
                        if (cur_bonus > 0 && clean_windows >= 40 && ((clean_windows - 40) % 8 == 0)) {
                            cur_bonus = std::max(0, cur_bonus - 1);
                            audio_engine_.set_adaptive_bonus_ms(cur_bonus);
                        }
                    } else {
                        clean_windows = 0;
                    }
                }
                effective_target_ms_.store(static_cast<uint32_t>(audio_engine_.target_buffer_ms()),
                                           std::memory_order_relaxed);

                // Hysteresis: only raise poor_signal on sustained degradation (1s+), clear after 3s clean
                bool bad_window = past_grace &&
                                  ((cur_loss_permille >= 25) ||
                                   (jitter_us >= 20000.0) ||
                                   (underruns_window >= 2 && cur_bonus >= std::min(max_bonus, 15)));
                if (bad_window) {
                    bad_signal_streak++;
                    good_signal_streak = 0;
                    if (bad_signal_streak >= 4) {
                        poor_signal_.store(true, std::memory_order_relaxed);
                    }
                } else {
                    bad_signal_streak = 0;
                    good_signal_streak++;
                    if (good_signal_streak >= 12) {
                        poor_signal_.store(false, std::memory_order_relaxed);
                    }
                }

                send_control(kMsgTelemetry, expected_seq > 0 ? expected_seq - 1 : 0, last_tx_ts,
                             cur_loss_permille, jit_div10, drops_u16);

                win_received = 0;
                win_lost = 0;
                late_drops_window = 0;
                last_telemetry_us = now_us;
            }
        }
    }
}

LiveTelemetrySnapshot NetReceiver::snapshot() const {
    LiveTelemetrySnapshot s;
    s.connected = connected_.load(std::memory_order_relaxed);
    s.poor_signal = poor_signal_.load(std::memory_order_relaxed);
    s.rtt_ms_x10 = rtt_ms_x10_.load(std::memory_order_relaxed);
    s.jitter_ms_x10 = jitter_ms_x10_.load(std::memory_order_relaxed);
    s.loss_permille = loss_permille_.load(std::memory_order_relaxed);
    s.buffer_fill_ms = audio_engine_.buffer_fill_ms();
    s.late_drops = late_drops_total_.load(std::memory_order_relaxed);
    s.underruns = audio_engine_.underrun_count();
    s.packets_rx = packets_rx_total_.load(std::memory_order_relaxed);
    s.output_latency_ms_x10 = static_cast<uint32_t>(audio_engine_.output_latency_ms() * 10.0);
    s.target_buffer_ms = effective_target_ms_.load(std::memory_order_relaxed);
    s.mic_active = mic_capture_.is_running();
    s.mic_muted = mic_capture_.is_muted();
    s.mic_level_pct = mic_capture_.level_pct();
    return s;
}

} // namespace driftless
