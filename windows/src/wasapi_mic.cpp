#include "wasapi_mic.hpp"
#include "wasapi_capture.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <opus.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace driftless {

namespace {

std::wstring utf8_to_wide(const std::string& str) {
    if (str.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, nullptr, 0);
    if (needed <= 1) return {};
    std::wstring out(static_cast<size_t>(needed - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, out.data(), needed);
    return out;
}

} // namespace

WasapiMic::~WasapiMic() {
    stop();
}

void WasapiMic::set_gain_pct(int mic_gain_pct) {
    gain_pct_.store(std::clamp(mic_gain_pct, 50, 250), std::memory_order_relaxed);
}

bool WasapiMic::start(const std::string& endpoint_id, int mic_gain_pct, std::string& error_out) {
    stop();
    set_gain_pct(mic_gain_pct);
    vb_cable_detected_ = false;
    device_name_.clear();

    // Locate explicit device or auto-detect VB-Audio Virtual Cable ("CABLE Input")
    std::string target_id = endpoint_id;
    auto endpoints = WasapiCapture::list_render_endpoints();
    for (const auto& ep : endpoints) {
        if (!target_id.empty() && ep.id == target_id) {
            device_name_ = ep.name;
            vb_cable_detected_ = true;
            break;
        }
        if (target_id.empty() && ep.is_vb_cable) {
            target_id = ep.id;
            device_name_ = ep.name;
            vb_cable_detected_ = true;
            break;
        }
    }

    if (target_id.empty()) {
        error_out = "No VB-Audio Virtual Cable ('CABLE Input') render endpoint detected";
        return false;
    }

    int opus_err = OPUS_OK;
    decoder_ = opus_decoder_create(static_cast<opus_int32>(kSampleRate), kMicChannels, &opus_err);
    if (opus_err != OPUS_OK || !decoder_) {
        error_out = std::string("Opus mono decoder init failed: ") + opus_strerror(opus_err);
        stop();
        return false;
    }

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr)) com_initialized_ = true;

    hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                          __uuidof(IMMDeviceEnumerator),
                          reinterpret_cast<void**>(&enumerator_));
    if (FAILED(hr) || !enumerator_) {
        error_out = "Failed to create MMDeviceEnumerator for virtual mic";
        stop();
        return false;
    }

    std::wstring wid = utf8_to_wide(target_id);
    hr = enumerator_->GetDevice(wid.c_str(), &device_);
    if (FAILED(hr) || !device_) {
        error_out = "Failed to open virtual cable endpoint";
        stop();
        return false;
    }

    hr = device_->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                           reinterpret_cast<void**>(&audio_client_));
    if (FAILED(hr) || !audio_client_) {
        error_out = "Failed to activate virtual cable IAudioClient";
        stop();
        return false;
    }

    WAVEFORMATEX wfx{};
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = kMicChannels;
    wfx.nSamplesPerSec = kSampleRate;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = 2;
    wfx.nAvgBytesPerSec = kSampleRate * 2;

    DWORD flags = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    REFERENCE_TIME buf_dur = 30 * 10000; // 30 ms cap
    hr = audio_client_->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, buf_dur, 0, &wfx, nullptr);
    if (FAILED(hr)) {
        error_out = "Failed to initialize virtual cable renderer";
        stop();
        return false;
    }

    audio_client_->GetBufferSize(&buffer_frames_);
    hr = audio_client_->GetService(__uuidof(IAudioRenderClient),
                                   reinterpret_cast<void**>(&render_client_));
    if (FAILED(hr) || !render_client_) {
        error_out = "Failed to get IAudioRenderClient for virtual cable";
        stop();
        return false;
    }

    if (FAILED(audio_client_->Start())) {
        error_out = "Failed to start virtual cable playback";
        stop();
        return false;
    }

    read_pos_.store(0, std::memory_order_relaxed);
    write_pos_.store(0, std::memory_order_relaxed);
    prebuffering_.store(true, std::memory_order_release);
    have_seq_ = false;
    expected_seq_ = 0;
    last_rx_us_.store(0, std::memory_order_relaxed);
    mic_level_pct_.store(0, std::memory_order_relaxed);

    running_.store(true, std::memory_order_release);
    play_thread_ = std::thread(&WasapiMic::play_loop, this);
    return true;
}

void WasapiMic::release_com() {
    if (audio_client_) audio_client_->Stop();
    if (render_client_) { render_client_->Release(); render_client_ = nullptr; }
    if (audio_client_) { audio_client_->Release(); audio_client_ = nullptr; }
    if (device_) { device_->Release(); device_ = nullptr; }
    if (enumerator_) { enumerator_->Release(); enumerator_ = nullptr; }
    if (com_initialized_) { CoUninitialize(); com_initialized_ = false; }
}

void WasapiMic::stop() {
    running_.store(false, std::memory_order_release);
    if (play_thread_.joinable()) {
        play_thread_.join();
    }
    release_com();
    if (decoder_) {
        opus_decoder_destroy(decoder_);
        decoder_ = nullptr;
    }
    mic_level_pct_.store(0, std::memory_order_relaxed);
}

bool WasapiMic::is_receiving_audio() const {
    uint64_t last = last_rx_us_.load(std::memory_order_relaxed);
    if (last == 0) return false;
    return (monotonic_now_us() - last) < 1'500'000ULL;
}

void WasapiMic::push_mono_samples(const int16_t* samples, uint32_t count) {
    uint64_t w = write_pos_.load(std::memory_order_relaxed);
    uint64_t r = read_pos_.load(std::memory_order_acquire);
    uint32_t used = (w >= r) ? static_cast<uint32_t>(w - r) : 0;

    if (used + count > kHardCapSamples) {
        uint32_t overflow = (used + count) - kHardCapSamples;
        if (overflow > used) overflow = used;
        read_pos_.store(r + overflow, std::memory_order_release);
    }

    int gain = gain_pct_.load(std::memory_order_relaxed);
    int32_t peak = 0;
    for (uint32_t i = 0; i < count; ++i) {
        int32_t val = (static_cast<int32_t>(samples[i]) * gain) / 100;
        val = std::clamp(val, -32768, 32767);
        ring_buf_[(w + i) & kMask] = static_cast<int16_t>(val);
        int32_t a = std::abs(val);
        if (a > peak) peak = a;
    }
    mic_level_pct_.store(static_cast<uint32_t>(std::min(100, (peak * 100) / 28000)),
                         std::memory_order_relaxed);
    write_pos_.store(w + count, std::memory_order_release);
}

uint32_t WasapiMic::pop_mono_samples(int16_t* out_samples, uint32_t count) {
    uint64_t w = write_pos_.load(std::memory_order_acquire);
    uint64_t r = read_pos_.load(std::memory_order_relaxed);
    uint32_t avail = (w >= r) ? static_cast<uint32_t>(w - r) : 0;

    if (avail > kHardCapSamples && avail > kTargetSamples) {
        uint32_t skip = avail - kTargetSamples;
        r += skip;
        read_pos_.store(r, std::memory_order_release);
        avail = kTargetSamples;
    }

    if (prebuffering_.load(std::memory_order_acquire)) {
        if (avail < kTargetSamples) {
            std::memset(out_samples, 0, count * sizeof(int16_t));
            return 0;
        }
        prebuffering_.store(false, std::memory_order_release);
    }

    if (avail < count) {
        for (uint32_t i = 0; i < avail; ++i) {
            out_samples[i] = ring_buf_[(r + i) & kMask];
        }
        std::memset(out_samples + avail, 0, (count - avail) * sizeof(int16_t));
        read_pos_.store(r + avail, std::memory_order_release);
        prebuffering_.store(true, std::memory_order_release);
        return avail;
    }

    for (uint32_t i = 0; i < count; ++i) {
        out_samples[i] = ring_buf_[(r + i) & kMask];
    }
    read_pos_.store(r + count, std::memory_order_release);
    return count;
}

void WasapiMic::push_opus_frame(uint32_t seq_num, uint8_t flags, const uint8_t* opus_data,
                                uint16_t len) {
    if (!running_.load(std::memory_order_acquire) || !decoder_) return;
    last_rx_us_.store(monotonic_now_us(), std::memory_order_relaxed);

    if (!have_seq_ || (flags & kFlagDiscontinuity)) {
        have_seq_ = true;
        expected_seq_ = seq_num;
    }

    if (seq_num < expected_seq_) return;

    int16_t pcm[kFrameSamples];
    if (seq_num > expected_seq_) {
        uint32_t gap = seq_num - expected_seq_;
        if (gap <= 2) {
            for (uint32_t g = 0; g < gap; ++g) {
                int dec = (g == gap - 1 && (flags & kFlagFec))
                              ? opus_decode(decoder_, opus_data, len, pcm, kFrameSamples, 1)
                              : opus_decode(decoder_, nullptr, 0, pcm, kFrameSamples, 0);
                if (dec == static_cast<int>(kFrameSamples)) {
                    push_mono_samples(pcm, kFrameSamples);
                }
            }
        } else {
            opus_decoder_ctl(decoder_, OPUS_RESET_STATE);
            read_pos_.store(write_pos_.load(std::memory_order_relaxed), std::memory_order_release);
            prebuffering_.store(true, std::memory_order_release);
        }
    }

    int dec = opus_decode(decoder_, opus_data, len, pcm, kFrameSamples, 0);
    if (dec == static_cast<int>(kFrameSamples)) {
        push_mono_samples(pcm, kFrameSamples);
    }
    expected_seq_ = seq_num + 1;
}

void WasapiMic::play_loop() {
    while (running_.load(std::memory_order_acquire)) {
        UINT32 padding = 0;
        if (FAILED(audio_client_->GetCurrentPadding(&padding))) break;
        UINT32 avail = (buffer_frames_ > padding) ? (buffer_frames_ - padding) : 0;

        if (avail < kFrameSamples) {
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
            continue;
        }

        BYTE* data = nullptr;
        if (SUCCEEDED(render_client_->GetBuffer(kFrameSamples, &data)) && data) {
            pop_mono_samples(reinterpret_cast<int16_t*>(data), kFrameSamples);
            render_client_->ReleaseBuffer(kFrameSamples, 0);
        }
    }
}

} // namespace driftless
