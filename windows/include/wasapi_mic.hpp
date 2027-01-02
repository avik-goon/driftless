#pragma once

#include "protocol.hpp"

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

struct OpusDecoder;
struct IMMDeviceEnumerator;
struct IMMDevice;
struct IAudioClient;
struct IAudioRenderClient;

namespace driftless {

// Renders decoded 48 kHz mono phone-mic Opus frames into a user-installed virtual
// audio cable render endpoint (e.g., VB-Audio "CABLE Input") with a hard-capped
// 30 ms Drop-Over-Delay ring buffer.
class WasapiMic {
public:
    WasapiMic() = default;
    ~WasapiMic();

    WasapiMic(const WasapiMic&) = delete;
    WasapiMic& operator=(const WasapiMic&) = delete;

    // endpoint_id: optional explicit WASAPI render endpoint ID. If empty, auto-detects VB-Cable.
    bool start(const std::string& endpoint_id, int mic_gain_pct, std::string& error_out);
    void stop();

    void set_gain_pct(int mic_gain_pct);
    void push_opus_frame(uint32_t seq_num, uint8_t flags, const uint8_t* opus_data, uint16_t len);

    bool is_active() const { return running_.load(std::memory_order_acquire); }
    bool is_vb_cable_detected() const { return vb_cable_detected_; }
    bool is_receiving_audio() const;
    std::string device_name() const { return device_name_; }
    uint32_t mic_level_pct() const { return mic_level_pct_.load(std::memory_order_relaxed); }

private:
    void play_loop();
    void push_mono_samples(const int16_t* samples, uint32_t count);
    uint32_t pop_mono_samples(int16_t* out_samples, uint32_t count);
    void release_com();

    OpusDecoder* decoder_ = nullptr;
    bool com_initialized_ = false;
    IMMDeviceEnumerator* enumerator_ = nullptr;
    IMMDevice* device_ = nullptr;
    IAudioClient* audio_client_ = nullptr;
    IAudioRenderClient* render_client_ = nullptr;
    uint32_t buffer_frames_ = 0;

    bool vb_cable_detected_ = false;
    std::string device_name_;
    std::atomic<int> gain_pct_{100};
    std::atomic<uint32_t> mic_level_pct_{0};

    std::atomic<bool> running_{false};
    std::thread play_thread_;
    std::atomic<uint64_t> last_rx_us_{0};

    uint32_t expected_seq_ = 0;
    bool have_seq_ = false;

    static constexpr uint32_t kCapacity = 4096;
    static constexpr uint32_t kMask = kCapacity - 1;
    static constexpr uint32_t kTargetSamples = (kSampleRate * 15) / 1000;  // 15 ms
    static constexpr uint32_t kHardCapSamples = (kSampleRate * 30) / 1000; // 30 ms
    int16_t ring_buf_[kCapacity]{};
    alignas(64) std::atomic<uint64_t> read_pos_{0};
    alignas(64) std::atomic<uint64_t> write_pos_{0};
    std::atomic<bool> prebuffering_{true};
};

} // namespace driftless
