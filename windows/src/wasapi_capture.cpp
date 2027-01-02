#include "wasapi_capture.hpp"
#include "protocol.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <audioclient.h>
#include <avrt.h>
#include <endpointvolume.h>
#include <initguid.h>
#include <propkeydef.h>
#include <functiondiscoverykeys_devpkey.h>
#include <mmdeviceapi.h>
#include <mmsystem.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>

namespace driftless {

namespace {

std::string wide_to_utf8(const wchar_t* wstr) {
    if (!wstr || !*wstr) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1) return {};
    std::string out(static_cast<size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr, -1, out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring utf8_to_wide(const std::string& str) {
    if (str.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, nullptr, 0);
    if (needed <= 1) return {};
    std::wstring out(static_cast<size_t>(needed - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, out.data(), needed);
    return out;
}

std::string to_lower_ascii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

std::string get_device_friendly_name(IMMDevice* dev) {
    if (!dev) return "Unknown Audio Device";
    IPropertyStore* props = nullptr;
    if (FAILED(dev->OpenPropertyStore(STGM_READ, &props)) || !props) {
        return "Audio Device";
    }
    PROPVARIANT var{};
    PropVariantInit(&var);
    std::string name = "Audio Device";
    if (SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &var)) && var.vt == VT_LPWSTR) {
        name = wide_to_utf8(var.pwszVal);
    }
    PropVariantClear(&var);
    props->Release();
    return name;
}

std::string get_device_id(IMMDevice* dev) {
    if (!dev) return {};
    LPWSTR raw_id = nullptr;
    if (FAILED(dev->GetId(&raw_id)) || !raw_id) return {};
    std::string id = wide_to_utf8(raw_id);
    CoTaskMemFree(raw_id);
    return id;
}

std::string hresult_msg(const char* prefix, HRESULT hr) {
    char buf[64]{};
    snprintf(buf, sizeof(buf), " (HRESULT 0x%08lX)", static_cast<unsigned long>(hr));
    return std::string(prefix) + buf;
}

} // namespace

WasapiCapture::~WasapiCapture() {
    stop();
}

std::vector<AudioEndpointInfo> WasapiCapture::list_render_endpoints() {
    std::vector<AudioEndpointInfo> out;
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool did_init = SUCCEEDED(hr);

    IMMDeviceEnumerator* en = nullptr;
    hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                          __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&en));
    if (SUCCEEDED(hr) && en) {
        std::string default_id;
        IMMDevice* def_dev = nullptr;
        if (SUCCEEDED(en->GetDefaultAudioEndpoint(eRender, eConsole, &def_dev)) && def_dev) {
            default_id = get_device_id(def_dev);
            def_dev->Release();
        }

        IMMDeviceCollection* col = nullptr;
        if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &col)) && col) {
            UINT count = 0;
            col->GetCount(&count);
            for (UINT i = 0; i < count; ++i) {
                IMMDevice* dev = nullptr;
                if (SUCCEEDED(col->Item(i, &dev)) && dev) {
                    AudioEndpointInfo info;
                    info.id = get_device_id(dev);
                    info.name = get_device_friendly_name(dev);
                    info.is_default = (!default_id.empty() && info.id == default_id);
                    std::string lower = to_lower_ascii(info.name);
                    info.is_vb_cable = (lower.find("cable input") != std::string::npos) ||
                                       (lower.find("vb-audio") != std::string::npos) ||
                                       (lower.find("voicemeeter") != std::string::npos);
                    out.push_back(std::move(info));
                    dev->Release();
                }
            }
            col->Release();
        }
        en->Release();
    }

    if (did_init) CoUninitialize();
    return out;
}

bool WasapiCapture::open_endpoint(const std::string& endpoint_id, std::string& error_out) {
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                  __uuidof(IMMDeviceEnumerator),
                                  reinterpret_cast<void**>(&enumerator_));
    if (FAILED(hr) || !enumerator_) {
        error_out = hresult_msg("Failed to create MMDeviceEnumerator", hr);
        return false;
    }

    if (!endpoint_id.empty()) {
        std::wstring wid = utf8_to_wide(endpoint_id);
        hr = enumerator_->GetDevice(wid.c_str(), &device_);
        if (FAILED(hr) || !device_) {
            // Fallback gracefully to default render device
            hr = enumerator_->GetDefaultAudioEndpoint(eRender, eConsole, &device_);
        }
    } else {
        hr = enumerator_->GetDefaultAudioEndpoint(eRender, eConsole, &device_);
    }

    if (FAILED(hr) || !device_) {
        error_out = hresult_msg("Failed to get Windows audio render endpoint", hr);
        return false;
    }

    device_name_ = get_device_friendly_name(device_);

    hr = device_->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                           reinterpret_cast<void**>(&audio_client_));
    if (FAILED(hr) || !audio_client_) {
        error_out = hresult_msg("Failed to activate IAudioClient", hr);
        return false;
    }

    WAVEFORMATEX wfx{};
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = kChannels;
    wfx.nSamplesPerSec = kSampleRate;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = static_cast<WORD>((wfx.nChannels * wfx.wBitsPerSample) / 8);
    wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;
    wfx.cbSize = 0;

    // Request 48kHz stereo S16LE with Windows automatic sample-rate/format conversion
    DWORD stream_flags = AUDCLNT_STREAMFLAGS_LOOPBACK |
                         AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                         AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    REFERENCE_TIME buffer_duration = 40 * 10000; // 40 ms ring cap in OS (100ns units)

    hr = audio_client_->Initialize(AUDCLNT_SHAREMODE_SHARED, stream_flags, buffer_duration, 0,
                                   &wfx, nullptr);
    if (FAILED(hr)) {
        error_out = hresult_msg("IAudioClient::Initialize loopback failed", hr);
        return false;
    }

    hr = audio_client_->GetService(__uuidof(IAudioCaptureClient),
                                   reinterpret_cast<void**>(&capture_client_));
    if (FAILED(hr) || !capture_client_) {
        error_out = hresult_msg("Failed to get IAudioCaptureClient", hr);
        return false;
    }

    // Activate endpoint volume control for safe mute/restore
    hr = device_->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                           reinterpret_cast<void**>(&endpoint_volume_));
    if (SUCCEEDED(hr) && endpoint_volume_) {
        BOOL cur_mute = FALSE;
        if (SUCCEEDED(endpoint_volume_->GetMute(&cur_mute))) {
            saved_mute_state_ = cur_mute ? 1 : 0;
            have_saved_mute_ = true;
        }
    }

    hr = audio_client_->Start();
    if (FAILED(hr)) {
        error_out = hresult_msg("IAudioClient::Start failed", hr);
        return false;
    }
    return true;
}

bool WasapiCapture::start(bool mute_pc_speakers, const std::string& endpoint_id,
                          std::string& error_out) {
    stop();

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr)) {
        com_initialized_ = true;
    } else if (hr != RPC_E_CHANGED_MODE) {
        error_out = hresult_msg("CoInitializeEx failed", hr);
        return false;
    }

    if (!open_endpoint(endpoint_id, error_out)) {
        stop();
        return false;
    }

    if (mute_pc_speakers) {
        set_speaker_muted(true);
    }

    accum_buf_.assign(kFrameSampleCount * 4, 0);
    accum_pos_ = 0;

    // Request 1 ms system timer resolution as fallback and create a high-res waitable timer
    // so 10 ms audio frames are paced smoothly instead of hitting Windows' 15.6 ms tick.
    if (timeBeginPeriod(1) == TIMERR_NOERROR) {
        timer_period_active_ = true;
    }
    HANDLE h_timer = CreateWaitableTimerExW(
        nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!h_timer) {
        h_timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    }
    pace_timer_ = h_timer;
    next_frame_us_ = monotonic_now_us() + (kFrameMs * 1000ULL);

    DWORD task_idx = 0;
    mmcss_handle_ = AvSetMmThreadCharacteristicsW(L"Pro Audio", &task_idx);
    return true;
}

void WasapiCapture::set_speaker_muted(bool muted) {
    if (!endpoint_volume_) return;
    if (muted) {
        if (!have_saved_mute_) {
            BOOL cur_mute = FALSE;
            if (SUCCEEDED(endpoint_volume_->GetMute(&cur_mute))) {
                saved_mute_state_ = cur_mute ? 1 : 0;
                have_saved_mute_ = true;
            }
        }
        if (SUCCEEDED(endpoint_volume_->SetMute(TRUE, nullptr))) {
            muted_by_us_.store(true, std::memory_order_relaxed);
        }
    } else {
        BOOL restore = have_saved_mute_ ? (saved_mute_state_ ? TRUE : FALSE) : FALSE;
        endpoint_volume_->SetMute(restore, nullptr);
        muted_by_us_.store(false, std::memory_order_relaxed);
    }
}

void WasapiCapture::restore_and_release_volume() {
    if (endpoint_volume_) {
        if (muted_by_us_.load(std::memory_order_relaxed) && have_saved_mute_) {
            endpoint_volume_->SetMute(saved_mute_state_ ? TRUE : FALSE, nullptr);
        }
        muted_by_us_.store(false, std::memory_order_relaxed);
        have_saved_mute_ = false;
        endpoint_volume_->Release();
        endpoint_volume_ = nullptr;
    }
}

void WasapiCapture::release_com_objects() {
    if (audio_client_) {
        audio_client_->Stop();
    }
    if (capture_client_) {
        capture_client_->Release();
        capture_client_ = nullptr;
    }
    if (audio_client_) {
        audio_client_->Release();
        audio_client_ = nullptr;
    }
    restore_and_release_volume();
    if (device_) {
        device_->Release();
        device_ = nullptr;
    }
    if (enumerator_) {
        enumerator_->Release();
        enumerator_ = nullptr;
    }
}

void WasapiCapture::stop() {
    if (mmcss_handle_) {
        AvRevertMmThreadCharacteristics(static_cast<HANDLE>(mmcss_handle_));
        mmcss_handle_ = nullptr;
    }
    if (pace_timer_) {
        CloseHandle(static_cast<HANDLE>(pace_timer_));
        pace_timer_ = nullptr;
    }
    if (timer_period_active_) {
        timeEndPeriod(1);
        timer_period_active_ = false;
    }
    next_frame_us_ = 0;
    release_com_objects();
    if (com_initialized_) {
        CoUninitialize();
        com_initialized_ = false;
    }
    energy_pct_.store(0, std::memory_order_relaxed);
    accum_pos_ = 0;
}

bool WasapiCapture::read_frame(int16_t* out_pcm, std::atomic<bool>& keep_running,
                               std::string& error_out) {
    if (!capture_client_) {
        error_out = "WASAPI capture not started";
        return false;
    }

    auto drain_available = [&]() -> bool {
        while (true) {
            UINT32 packet_frames = 0;
            HRESULT hr = capture_client_->GetNextPacketSize(&packet_frames);
            if (FAILED(hr)) {
                error_out = hresult_msg("GetNextPacketSize failed", hr);
                return false;
            }
            if (packet_frames == 0) return true;

            BYTE* data = nullptr;
            UINT32 frames_avail = 0;
            DWORD flags = 0;
            hr = capture_client_->GetBuffer(&data, &frames_avail, &flags, nullptr, nullptr);
            if (FAILED(hr)) {
                error_out = hresult_msg("GetBuffer failed", hr);
                return false;
            }

            size_t samples = static_cast<size_t>(frames_avail) * kChannels;
            if (accum_pos_ + samples > accum_buf_.size()) {
                // Drop oldest samples to prevent latency drift (Drop-Over-Delay)
                size_t overflow = (accum_pos_ + samples) - accum_buf_.size();
                if (overflow >= accum_pos_) {
                    accum_pos_ = 0;
                } else {
                    std::memmove(accum_buf_.data(), accum_buf_.data() + overflow,
                                 (accum_pos_ - overflow) * sizeof(int16_t));
                    accum_pos_ -= overflow;
                }
            }

            if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || !data) {
                std::memset(accum_buf_.data() + accum_pos_, 0, samples * sizeof(int16_t));
            } else {
                std::memcpy(accum_buf_.data() + accum_pos_, data, samples * sizeof(int16_t));
            }
            accum_pos_ += samples;
            capture_client_->ReleaseBuffer(frames_avail);
        }
    };

    if (!keep_running.load(std::memory_order_relaxed)) return false;

    // 1. Drain anything already queued before sleeping
    if (!drain_available()) return false;

    // 2. Pace cleanly to exact 10.0 ms cadence (prevents both 15.6 ms silence drift & burst sends)
    constexpr uint64_t kFrameIntervalUs = kFrameMs * 1000ULL;
    uint64_t now_us = monotonic_now_us();
    if (next_frame_us_ == 0 || (now_us > next_frame_us_ + 30'000ULL)) {
        // Resync smoothly after sleep/stall instead of burst-sending stale catch-up frames
        next_frame_us_ = now_us + kFrameIntervalUs;
    }

    if (now_us < next_frame_us_) {
        uint64_t wait_us = next_frame_us_ - now_us;
        if (pace_timer_) {
            LARGE_INTEGER due{};
            // Negative relative time in 100-nanosecond units
            due.QuadPart = -static_cast<LONGLONG>(wait_us * 10ULL);
            if (SetWaitableTimer(static_cast<HANDLE>(pace_timer_), &due, 0, nullptr, nullptr, FALSE)) {
                WaitForSingleObject(static_cast<HANDLE>(pace_timer_), 50);
            } else {
                std::this_thread::sleep_for(std::chrono::microseconds(wait_us));
            }
        } else {
            std::this_thread::sleep_for(std::chrono::microseconds(wait_us));
        }
    }
    next_frame_us_ += kFrameIntervalUs;

    if (!keep_running.load(std::memory_order_relaxed)) return false;

    // 3. Drain newly arrived loopback packets right on the 10 ms tick
    if (!drain_available()) return false;

    if (accum_pos_ >= kFrameSampleCount) {
        std::memcpy(out_pcm, accum_buf_.data(), kFrameSampleCount * sizeof(int16_t));
        size_t rem = accum_pos_ - kFrameSampleCount;
        if (rem > 0) {
            std::memmove(accum_buf_.data(), accum_buf_.data() + kFrameSampleCount,
                         rem * sizeof(int16_t));
        }
        accum_pos_ = rem;

        double sum_sq = 0.0;
        for (size_t i = 0; i < kFrameSampleCount; ++i) {
            double s = static_cast<double>(out_pcm[i]) / 32768.0;
            sum_sq += s * s;
        }
        double rms = std::sqrt(sum_sq / static_cast<double>(kFrameSampleCount));
        uint32_t pct = static_cast<uint32_t>(std::min(100.0, rms * 310.0));
        energy_pct_.store(pct, std::memory_order_relaxed);
    } else {
        // Silence in Windows loopback produces no packets; emit clean silent frame on exact tick
        std::memset(out_pcm, 0, kFrameSampleCount * sizeof(int16_t));
        energy_pct_.store(0, std::memory_order_relaxed);
    }
    return true;
}

} // namespace driftless
