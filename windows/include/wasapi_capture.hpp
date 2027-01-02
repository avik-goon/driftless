#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

struct IMMDevice;
struct IMMDeviceEnumerator;
struct IAudioClient;
struct IAudioCaptureClient;
struct IAudioEndpointVolume;

namespace driftless {

struct AudioEndpointInfo {
    std::string id;
    std::string name;
    bool is_default = false;
    bool is_vb_cable = false;
};

class WasapiCapture {
public:
    WasapiCapture() = default;
    ~WasapiCapture();

    WasapiCapture(const WasapiCapture&) = delete;
    WasapiCapture& operator=(const WasapiCapture&) = delete;

    // Enumerates all active Windows render endpoints (for loopback and VB-Cable selection).
    static std::vector<AudioEndpointInfo> list_render_endpoints();

    // Starts WASAPI loopback capture on the specified endpoint ID (or default if empty).
    // If mute_pc_speakers is true, saves original mute state and mutes endpoint until stop().
    bool start(bool mute_pc_speakers, const std::string& endpoint_id, std::string& error_out);
    void stop();

    // Blocks up to a short period until exactly one 10 ms 48kHz stereo S16LE frame is ready.
    // Returns false when stopping or on fatal device error.
    bool read_frame(int16_t* out_pcm, std::atomic<bool>& keep_running, std::string& error_out);

    void set_speaker_muted(bool muted);
    bool is_speaker_muted() const { return muted_by_us_.load(std::memory_order_relaxed); }
    std::string active_device_name() const { return device_name_; }
    uint32_t energy_pct() const { return energy_pct_.load(std::memory_order_relaxed); }

private:
    bool open_endpoint(const std::string& endpoint_id, std::string& error_out);
    void restore_and_release_volume();
    void release_com_objects();

    bool com_initialized_ = false;
    IMMDeviceEnumerator* enumerator_ = nullptr;
    IMMDevice* device_ = nullptr;
    IAudioClient* audio_client_ = nullptr;
    IAudioCaptureClient* capture_client_ = nullptr;
    IAudioEndpointVolume* endpoint_volume_ = nullptr;

    bool have_saved_mute_ = false;
    int saved_mute_state_ = 0;
    std::atomic<bool> muted_by_us_{false};
    std::atomic<uint32_t> energy_pct_{0};
    std::string device_name_;

    // Accumulator buffer for exact 10 ms stereo frames (960 int16 samples = 480 frames)
    static constexpr size_t kFrameSampleCount = 480 * 2;
    std::vector<int16_t> accum_buf_;
    size_t accum_pos_ = 0;
    void* mmcss_handle_ = nullptr;
    void* pace_timer_ = nullptr;
    bool timer_period_active_ = false;
    uint64_t next_frame_us_ = 0;
};

} // namespace driftless
