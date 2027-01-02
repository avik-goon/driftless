#include "net_sender_win.hpp"

#include <iphlpapi.h>

#include <algorithm>
#include <cstring>
#include <sstream>

namespace driftless {

namespace {

bool set_nonblocking(SOCKET s) {
    u_long mode = 1;
    return ioctlsocket(s, FIONBIO, &mode) == 0;
}

std::string format_wsa_error(int err) {
    char* buf = nullptr;
    DWORD len = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, static_cast<DWORD>(err), MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPSTR>(&buf), 0, nullptr);
    std::string msg;
    if (len && buf) {
        msg.assign(buf, len);
        while (!msg.empty() && (msg.back() == '\r' || msg.back() == '\n' || msg.back() == ' ')) {
            msg.pop_back();
        }
        LocalFree(buf);
    } else {
        msg = "WSA error " + std::to_string(err);
    }
    return msg;
}

std::string wide_to_utf8(const wchar_t* wstr) {
    if (!wstr || !*wstr) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1) return {};
    std::string out(static_cast<size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr, -1, out.data(), needed, nullptr, nullptr);
    return out;
}

} // namespace

NetSenderWin::~NetSenderWin() {
    close_sockets();
}

bool NetSenderWin::is_tailscale_ipv4(const std::string& ip) {
    in_addr addr{};
    if (inet_pton(AF_INET, ip.c_str(), &addr) != 1) return false;
    uint32_t host = ntohl(addr.s_addr);
    // Tailscale CGNAT range: 100.64.0.0/10 (0x64400000 .. 0x647FFFFF)
    return (host & 0xFFC00000u) == 0x64400000u;
}

void NetSenderWin::refresh_interfaces() {
    ULONG buf_len = 16384;
    std::vector<uint8_t> buffer(buf_len);
    auto* adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());

    ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG ret = GetAdaptersAddresses(AF_INET, flags, nullptr, adapters, &buf_len);
    if (ret == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(buf_len);
        adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
        ret = GetAdaptersAddresses(AF_INET, flags, nullptr, adapters, &buf_len);
    }
    if (ret != NO_ERROR) return;

    std::vector<NetworkInterfaceInfo> scanned;
    for (auto* it = adapters; it != nullptr; it = it->Next) {
        if (it->OperStatus != IfOperStatusUp) continue;
        if (it->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;

        std::string friendly = wide_to_utf8(it->FriendlyName);
        std::string desc = wide_to_utf8(it->Description);
        bool adapter_is_ts =
            (friendly.find("Tailscale") != std::string::npos) ||
            (desc.find("Tailscale") != std::string::npos);

        for (auto* ua = it->FirstUnicastAddress; ua != nullptr; ua = ua->Next) {
            if (!ua->Address.lpSockaddr || ua->Address.lpSockaddr->sa_family != AF_INET) continue;
            auto* sin = reinterpret_cast<sockaddr_in*>(ua->Address.lpSockaddr);
            char ip_buf[INET_ADDRSTRLEN]{};
            if (!inet_ntop(AF_INET, &sin->sin_addr, ip_buf, sizeof(ip_buf))) continue;

            NetworkInterfaceInfo info;
            info.name = friendly;
            info.ipv4 = ip_buf;
            info.is_tailscale = adapter_is_ts || is_tailscale_ipv4(info.ipv4);

            // Compute IPv4 subnet broadcast address from prefix length
            ULONG prefix = ua->OnLinkPrefixLength;
            if (prefix > 0 && prefix <= 32) {
                uint32_t ip_h = ntohl(sin->sin_addr.s_addr);
                uint32_t mask_h = (prefix == 32) ? 0xFFFFFFFFu : (0xFFFFFFFFu << (32 - prefix));
                uint32_t bcast_h = ip_h | ~mask_h;
                in_addr baddr{};
                baddr.s_addr = htonl(bcast_h);
                char b_buf[INET_ADDRSTRLEN]{};
                if (inet_ntop(AF_INET, &baddr, b_buf, sizeof(b_buf))) {
                    info.broadcast_ipv4 = b_buf;
                }
            }
            scanned.push_back(std::move(info));
        }
    }

    std::lock_guard<std::mutex> lock(state_mutex_);
    interfaces_ = std::move(scanned);
}

std::string NetSenderWin::primary_lan_ip() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    // Prefer RFC1918 private LAN addresses (skip link-local 169.254.x.x if possible)
    for (const auto& iface : interfaces_) {
        if (!iface.is_tailscale && iface.ipv4.rfind("169.254.", 0) != 0) {
            return iface.ipv4;
        }
    }
    for (const auto& iface : interfaces_) {
        if (!iface.is_tailscale) return iface.ipv4;
    }
    return interfaces_.empty() ? "127.0.0.1" : interfaces_.front().ipv4;
}

std::string NetSenderWin::tailscale_ip() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    for (const auto& iface : interfaces_) {
        if (iface.is_tailscale) return iface.ipv4;
    }
    return {};
}

ClientTelemetryState NetSenderWin::telemetry() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return telemetry_;
}

bool NetSenderWin::init(uint16_t listen_port, uint64_t session_token,
                        const std::string& fixed_target_ip, bool private_discovery,
                        std::string& error_out) {
    close_sockets();
    if (session_token == 0) {
        error_out = "Session token must be non-zero";
        return false;
    }

    WSADATA wsa{};
    int wrc = WSAStartup(MAKEWORD(2, 2), &wsa);
    if (wrc != 0) {
        error_out = "WSAStartup failed: " + format_wsa_error(wrc);
        return false;
    }
    wsa_initialized_ = true;

    listen_port_ = listen_port;
    session_token_ = session_token;
    private_discovery_ = private_discovery;

    char host_buf[64]{};
    if (gethostname(host_buf, sizeof(host_buf) - 1) == 0) {
        hostname_ = host_buf;
    } else {
        hostname_ = "windows-pc";
    }

    refresh_interfaces();

    sock_fd_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock_fd_ == INVALID_SOCKET) {
        error_out = "Failed to create UDP socket: " + format_wsa_error(WSAGetLastError());
        close_sockets();
        return false;
    }

    BOOL reuse = TRUE;
    setsockopt(sock_fd_, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse),
               sizeof(reuse));

    // Attempt DSCP Expedited Forwarding (0xB8) for Wi-Fi WMM priority (best-effort on Windows)
    int tos = 0xB8;
    setsockopt(sock_fd_, IPPROTO_IP, IP_TOS, reinterpret_cast<const char*>(&tos), sizeof(tos));

    // Keep OS send buffer tight so stale frames never pile up
    int sndbuf = 32 * 1024;
    setsockopt(sock_fd_, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&sndbuf),
               sizeof(sndbuf));

    set_nonblocking(sock_fd_);

    sockaddr_in bind_addr{};
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    bind_addr.sin_port = htons(listen_port_);

    if (bind(sock_fd_, reinterpret_cast<sockaddr*>(&bind_addr), sizeof(bind_addr)) == SOCKET_ERROR) {
        error_out = "Failed to bind UDP port " + std::to_string(listen_port_) + ": " +
                    format_wsa_error(WSAGetLastError());
        close_sockets();
        return false;
    }

    disc_fd_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (disc_fd_ != INVALID_SOCKET) {
        BOOL bcast = TRUE;
        setsockopt(disc_fd_, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&bcast),
                   sizeof(bcast));
        set_nonblocking(disc_fd_);
    }

    if (!fixed_target_ip.empty()) {
        sockaddr_in target{};
        target.sin_family = AF_INET;
        target.sin_port = htons(listen_port_);
        if (inet_pton(AF_INET, fixed_target_ip.c_str(), &target.sin_addr) != 1) {
            error_out = "Invalid target IP address: " + fixed_target_ip;
            close_sockets();
            return false;
        }
        std::lock_guard<std::mutex> lock(state_mutex_);
        peer_addr_ = target;
        has_peer_ = true;
        telemetry_.connected = true;
        telemetry_.client_ip = fixed_target_ip;
        telemetry_.client_port = listen_port_;
        telemetry_.via_tailscale = is_tailscale_ipv4(fixed_target_ip);
        telemetry_.last_heard_us = monotonic_now_us();
    }

    running_.store(true, std::memory_order_release);
    ctrl_thread_ = std::thread(&NetSenderWin::ctrl_loop, this);
    return true;
}

void NetSenderWin::set_mic_callback(MicPacketCallback cb) {
    std::lock_guard<std::mutex> lock(mic_cb_mutex_);
    mic_cb_ = std::move(cb);
}

void NetSenderWin::close_sockets() {
    running_.store(false, std::memory_order_release);
    if (ctrl_thread_.joinable()) {
        ctrl_thread_.join();
    }
    if (sock_fd_ != INVALID_SOCKET) {
        closesocket(sock_fd_);
        sock_fd_ = INVALID_SOCKET;
    }
    if (disc_fd_ != INVALID_SOCKET) {
        closesocket(disc_fd_);
        disc_fd_ = INVALID_SOCKET;
    }
    if (wsa_initialized_) {
        WSACleanup();
        wsa_initialized_ = false;
    }
    std::lock_guard<std::mutex> lock(state_mutex_);
    has_peer_ = false;
    telemetry_ = ClientTelemetryState{};
}

void NetSenderWin::ctrl_loop() {
    WSAPOLLFD pfd{};
    pfd.fd = sock_fd_;
    pfd.events = POLLRDNORM;

    while (running_.load(std::memory_order_acquire)) {
        WSAPoll(&pfd, 1, 50);
        if (!running_.load(std::memory_order_acquire)) break;

        uint64_t now_us = monotonic_now_us();
        poll_incoming(now_us);
        maybe_send_discovery(now_us);
        maybe_send_keepalive(now_us);
    }
}

void NetSenderWin::send_server_ack(const sockaddr_in& to, uint64_t echo_client_ts) {
    if (sock_fd_ == INVALID_SOCKET) return;
    TelemetryPacket ack{};
    ack.magic = kProtocolMagic;
    ack.msg_type = kMsgServerAck;
    ack.echo_tx_timestamp_us = echo_client_ts;
    ack.client_timestamp_us = monotonic_now_us();
    ack.session_token = session_token_;
    sendto(sock_fd_, reinterpret_cast<const char*>(&ack), sizeof(ack), 0,
           reinterpret_cast<const sockaddr*>(&to), sizeof(to));
}

void NetSenderWin::handle_telemetry_packet(const TelemetryPacket& pkt, const sockaddr_in& from,
                                           uint64_t now_us) {
    if (pkt.magic != kProtocolMagic) return;
    if (pkt.session_token == 0 || pkt.session_token != session_token_) return;

    char ip_buf[INET_ADDRSTRLEN]{};
    inet_ntop(AF_INET, &from.sin_addr, ip_buf, sizeof(ip_buf));
    std::string from_ip(ip_buf);

    if (pkt.msg_type == kMsgGoodbye) {
        std::lock_guard<std::mutex> lock(state_mutex_);
        if (has_peer_ && from_ip == telemetry_.client_ip) {
            has_peer_ = false;
            telemetry_.connected = false;
        }
        return;
    }

    if (pkt.msg_type == kMsgHello || pkt.msg_type == kMsgTelemetry) {
        bool send_ack = (pkt.msg_type == kMsgHello);
        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            peer_addr_ = from;
            has_peer_ = true;
            telemetry_.connected = true;
            telemetry_.client_ip = from_ip;
            telemetry_.client_port = ntohs(from.sin_port);
            telemetry_.via_tailscale = is_tailscale_ipv4(from_ip);
            telemetry_.last_heard_us = now_us;
            telemetry_.target_buffer_ms = static_cast<uint8_t>(pkt.target_buffer_ms & kTelBufferMask);

            if (!send_ack) {
                if (pkt.echo_tx_timestamp_us > 0 && now_us >= pkt.echo_tx_timestamp_us) {
                    uint64_t rtt = now_us - pkt.echo_tx_timestamp_us;
                    if (rtt < 5'000'000ULL) {
                        telemetry_.rtt_us = static_cast<uint32_t>(rtt);
                    }
                }
                telemetry_.loss_permille = pkt.loss_permille;
                telemetry_.jitter_us = static_cast<uint16_t>(pkt.jitter_us_div10 * 10);
                telemetry_.buffer_fill_ms = pkt.buffer_fill_ms;
                telemetry_.late_drops_total += pkt.late_drops;
                telemetry_.poor_signal = (pkt.target_buffer_ms & kTelFlagPoorSignal) != 0;
            }
        }
        if (send_ack) {
            send_server_ack(from, pkt.client_timestamp_us);
        }
    }
}

void NetSenderWin::poll_incoming(uint64_t now_us) {
    if (sock_fd_ == INVALID_SOCKET) return;
    uint8_t buf[sizeof(AudioPacketHeader) + kMaxPayloadBytes + 64];
    sockaddr_in from{};
    int from_len = sizeof(from);

    while (true) {
        from_len = sizeof(from);
        int n = recvfrom(sock_fd_, reinterpret_cast<char*>(buf), sizeof(buf), 0,
                         reinterpret_cast<sockaddr*>(&from), &from_len);
        if (n <= 0) break;

        if (n == static_cast<int>(sizeof(TelemetryPacket))) {
            TelemetryPacket pkt{};
            std::memcpy(&pkt, buf, sizeof(pkt));
            if (pkt.magic == kProtocolMagic && pkt.msg_type >= kMsgHello &&
                pkt.msg_type <= kMsgServerAck) {
                handle_telemetry_packet(pkt, from, now_us);
                continue;
            }
        }
        if (n >= static_cast<int>(sizeof(AudioPacketHeader))) {
            AudioPacketHeader hdr{};
            std::memcpy(&hdr, buf, sizeof(hdr));
            if (hdr.magic == kProtocolMagic &&
                (hdr.version_flags & kFlagMicUplink) != 0 &&
                hdr.audio_profile == kAudioProfileMono10ms &&
                hdr.session_token != 0 && hdr.session_token == session_token_ &&
                hdr.payload_len <= kMaxPayloadBytes &&
                n >= static_cast<int>(sizeof(AudioPacketHeader) + hdr.payload_len)) {
                {
                    std::lock_guard<std::mutex> lock(state_mutex_);
                    if (has_peer_) telemetry_.last_heard_us = now_us;
                }
                MicPacketCallback cb;
                {
                    std::lock_guard<std::mutex> lock(mic_cb_mutex_);
                    cb = mic_cb_;
                }
                if (cb) {
                    cb(hdr.seq_num, hdr.version_flags, buf + sizeof(AudioPacketHeader),
                       hdr.payload_len);
                }
            }
        }
    }

    std::lock_guard<std::mutex> lock(state_mutex_);
    if (has_peer_ && (now_us - telemetry_.last_heard_us) > 10'000'000ULL) {
        has_peer_ = false;
        telemetry_.connected = false;
    }
}

void NetSenderWin::maybe_send_discovery(uint64_t now_us) {
    if (disc_fd_ == INVALID_SOCKET) return;
    if (now_us - last_beacon_us_ < 2'000'000ULL) return;
    last_beacon_us_ = now_us;

    refresh_interfaces();

    DiscoveryBeacon beacon{};
    beacon.magic = kProtocolMagic;
    beacon.msg_type = 0x10;
    beacon.stream_port = listen_port_;
    beacon.session_token = private_discovery_ ? 0ULL : session_token_;
    std::strncpy(beacon.hostname, hostname_.c_str(), sizeof(beacon.hostname) - 1);
    std::string ts_ip = tailscale_ip();
    std::strncpy(beacon.tailscale_ip, ts_ip.c_str(), sizeof(beacon.tailscale_ip) - 1);

    std::vector<NetworkInterfaceInfo> snapshot;
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        snapshot = interfaces_;
    }

    for (const auto& iface : snapshot) {
        if (iface.is_tailscale || iface.broadcast_ipv4.empty()) continue;
        sockaddr_in dst{};
        dst.sin_family = AF_INET;
        dst.sin_port = htons(kDefaultDiscoveryPort);
        if (inet_pton(AF_INET, iface.broadcast_ipv4.c_str(), &dst.sin_addr) == 1) {
            sendto(disc_fd_, reinterpret_cast<const char*>(&beacon), sizeof(beacon), 0,
                   reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
        }
    }
}

void NetSenderWin::maybe_send_keepalive(uint64_t now_us) {
    if (sock_fd_ == INVALID_SOCKET) return;
    sockaddr_in target{};
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        if (!has_peer_) return;
        if (now_us - last_outbound_us_ < 1'000'000ULL) return;
        last_outbound_us_ = now_us;
        target = peer_addr_;
    }
    send_server_ack(target, 0);
}

bool NetSenderWin::send_audio_packet(uint32_t seq_num, uint64_t tx_us, uint8_t flags,
                                     const uint8_t* payload, uint16_t payload_len) {
    if (sock_fd_ == INVALID_SOCKET || payload_len > kMaxPayloadBytes) return false;

    sockaddr_in target{};
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        if (!has_peer_) return false;
        target = peer_addr_;
        last_outbound_us_ = tx_us;
    }

    uint8_t packet[sizeof(AudioPacketHeader) + kMaxPayloadBytes];
    AudioPacketHeader hdr{};
    hdr.magic = kProtocolMagic;
    hdr.version_flags = static_cast<uint8_t>((kProtocolVersion & 0x0F) | flags);
    hdr.audio_profile = kAudioProfileStereo10ms;
    hdr.seq_num = seq_num;
    hdr.tx_timestamp_us = tx_us;
    hdr.payload_len = payload_len;
    hdr.session_token = session_token_;

    std::memcpy(packet, &hdr, sizeof(hdr));
    std::memcpy(packet + sizeof(hdr), payload, payload_len);

    int sent = sendto(sock_fd_, reinterpret_cast<const char*>(packet),
                      static_cast<int>(sizeof(hdr) + payload_len), 0,
                      reinterpret_cast<const sockaddr*>(&target), sizeof(target));
    return sent > 0;
}

} // namespace driftless
