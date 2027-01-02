#pragma once

#include "protocol.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace driftless {

struct NetworkInterfaceInfo {
    std::string name;
    std::string ipv4;
    std::string broadcast_ipv4;
    bool is_tailscale = false;
};

struct ClientTelemetryState {
    bool connected = false;
    std::string client_ip;
    uint16_t client_port = 0;
    bool via_tailscale = false;
    uint64_t last_heard_us = 0;
    uint32_t rtt_us = 0;
    uint16_t loss_permille = 0;
    uint16_t jitter_us = 0;
    uint16_t buffer_fill_ms = 0;
    uint16_t late_drops_total = 0;
    uint8_t target_buffer_ms = 15;
    bool poor_signal = false;
};

class NetSenderWin {
public:
    NetSenderWin() = default;
    ~NetSenderWin();

    NetSenderWin(const NetSenderWin&) = delete;
    NetSenderWin& operator=(const NetSenderWin&) = delete;

    using MicPacketCallback =
        std::function<void(uint32_t seq, uint8_t flags, const uint8_t* data, uint16_t len)>;

    bool init(uint16_t listen_port, uint64_t session_token, const std::string& fixed_target_ip,
              bool private_discovery, std::string& error_out);
    void set_mic_callback(MicPacketCallback cb);
    void close_sockets();

    bool send_audio_packet(uint32_t seq_num, uint64_t tx_us, uint8_t flags,
                           const uint8_t* payload, uint16_t payload_len);

    ClientTelemetryState telemetry() const;
    std::string primary_lan_ip() const;
    std::string tailscale_ip() const;
    std::string hostname() const { return hostname_; }
    uint16_t port() const { return listen_port_; }
    uint64_t session_token() const { return session_token_; }

    static bool is_tailscale_ipv4(const std::string& ip);

private:
    void ctrl_loop();
    void poll_incoming(uint64_t now_us);
    void maybe_send_discovery(uint64_t now_us);
    void maybe_send_keepalive(uint64_t now_us);
    void refresh_interfaces();
    void handle_telemetry_packet(const TelemetryPacket& pkt, const sockaddr_in& from, uint64_t now_us);
    void send_server_ack(const sockaddr_in& to, uint64_t echo_client_ts);

    bool wsa_initialized_ = false;
    SOCKET sock_fd_ = INVALID_SOCKET;
    SOCKET disc_fd_ = INVALID_SOCKET;
    uint16_t listen_port_ = kDefaultStreamPort;
    uint64_t session_token_ = 0;
    bool private_discovery_ = false;
    std::string hostname_;

    mutable std::mutex state_mutex_;
    std::vector<NetworkInterfaceInfo> interfaces_;
    sockaddr_in peer_addr_{};
    bool has_peer_ = false;
    uint64_t last_beacon_us_ = 0;
    uint64_t last_outbound_us_ = 0;
    ClientTelemetryState telemetry_{};

    std::atomic<bool> running_{false};
    std::thread ctrl_thread_;
    std::mutex mic_cb_mutex_;
    MicPacketCallback mic_cb_;
};

} // namespace driftless
